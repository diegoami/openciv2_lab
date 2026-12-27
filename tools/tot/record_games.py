#!/usr/bin/env python3
"""Whole games of Test of Time scenarios, the computer in every seat and nobody looking, as JSON lines (docs/tot-games).

    record_games.py GAME_EXE GAME_DIR COMMIT OUT_DIR FIRST-LAST NAME=FOLDER/FILE.scn ...

GAME_DIR is a private copy of the MGE installation (never written: each worker plays in a copy of its own); the
scenarios' folders are looked for in it.  OUT_DIR/NAME.jsonl is written anew, a line a seed.
"""
import json, os, re, shutil, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor
from queue import Queue

exe, game, commit, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3], sys.argv[4]
first, last = map(int, sys.argv[5].split('-'))
data = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'data', 'native')
ORDINARY, MAJOR, WORKERS, LIMIT = 0x4000000, 0x10000000, 4, 600


def board(path):
    text = open(path, encoding='cp1252', errors='replace').read()
    number = lambda pattern: [int(x) for x in re.search(pattern, text, re.M).groups()]
    flags, turns, seat, *limits = number(r'^scenario flags (\d+) increment \S+ start \S+ turns (-?\d+) civ (\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)')
    points, towns, owners = [0] * 8, [0] * 8, {}
    gone = set(re.search(r'^gone(.*)', text, re.M)[1].split())
    for slot, owner, bits in re.findall(r'^city (\d+) .*? owner (\d+) size \d+ first \d+ flags (\d+) .* built ', text, re.M):
        if slot in gone:
            continue
        owner, bits = int(owner), int(bits)
        owners[int(slot)] = owner
        towns[owner] += 1
        points[owner] += 1 if bits & ORDINARY else 3 if bits & MAJOR else 0
    if flags & 4:           # the scenario counts wonders too, one each
        for city in map(int, re.search(r'^wonders (.*)', text, re.M)[1].split()):
            if city in owners:
                points[owners[city]] += 1
    alive = number(r'^game .* alive (\d+)')[0]
    names = ['Barbarians'] + [''] * 7
    for civ, name in re.findall(r'^civ (\d) .*?region_flags \w+ [^|\n]*\|([^|\n]*)\|', text, re.M):
        names[int(civ)] = name
    return dict(counted=flags & 2, turns=turns, seat=seat, limits=limits, points=points, cities=towns, alive=alive, names=names,
                turn=number(r'^game turn (-?\d+)')[0], difficulty=number(r'^game .* difficulty (\d+)')[0])


def left_out(folder):
    """The rows of the scenario's @COSMIC2 (ToTPP) that the lab does not follow."""
    name = next(n for n in os.listdir(folder) if n.lower() == 'rules.txt')
    rules = open(os.path.join(folder, name), encoding='cp1252', errors='replace').read()
    rows = re.search(r'^@COSMIC2\s*$(.*?)(?=^@)', rules, re.M | re.S)
    names = []
    for line in rows[1].splitlines() if rows else []:
        row = [x.strip() for x in line.split(',')]
        if not re.match(r'[A-Za-z]\w*$', row[0]) or len(row) < 2:
            continue
        if row[0] not in ('MovementMultipliers', 'RoadMultiplier', 'RailroadMultiplier', 'RiverMultiplier', 'AlpineMultiplier',
                          'FortifyDefense', 'FortressDefense', 'CityWallsDefense', 'CoastalFortressDefense', 'SAMDefense', 'SDIDefense',
                          'AegisVSAirDefense', 'AegisVSMissileDefense', 'TerrainDefenseForAir', 'TerrainDefenseForSea', 'ImpassableAir',
                          'TradeGoldMultiplier', 'TradeScienceMultiplier', 'LWPreserveVeterancy', 'ProductionCarryOver', 'AICapitalizationLimit',
                          'BarbOffensiveUnitLimit', 'NoIncrementalRushBuy',  # (the last: what a person may do in the city window)
                          'NoStackKills', 'CityPopulationLossAttack', 'CityPopulationLossCapture', 'EventHeapSize', 'NumberOfUnitTypes',
                          'NumberOfTerrainTypes', 'UnitShieldColor', 'MountainHeight', 'PlayableTribes'):  # (the last three: looks, and menus)
            names.append(row[0])
    return names


def outcome(points, limits):
    """0 decisive victory .. 4 decisive defeat, as the game compares (civ_calc_score)."""
    win, some, less, none = limits
    return 0 if points >= win else 1 if points >= some else 4 if points <= none else 3 if points <= less else 2


def play(job):
    name, file, seed = job
    folder = places.get()
    try:
        files = {k: os.path.join(folder, 'record.' + k) for k in ('start', 'end', 'log')}
        for f in files.values():
            if os.path.exists(f):
                os.remove(f)
        env = {k: v for k, v in os.environ.items() if not k.startswith('CIV2_')}
        env.update(CIV2_WATCH='exit', CIV2_FAST='1', CIV2_SEED=str(seed), CIV2_START='load:' + file.replace('/', '\\'),
                   SDL_VIDEODRIVER='dummy', CIV2_DATA=os.path.abspath(data), CIV2_TOT_DUMP=files['start'], CIV2_WATCH_DUMP=files['end'],
                   CIV2_HOOK_LOG=files['log'])
        begun = time.time()
        subprocess.run([exe, folder, '--hd=0'] if exe.endswith('OpenCiv2') else [exe, '--hd=0'], cwd=folder, env=env,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=LIMIT, check=True)
        seconds = round(time.time() - begun, 1)
        a, b, log = board(files['start']), board(files['end']), open(files['log'], errors='replace').read()
        seat = a['seat']
        there = [c for c in range(1, 8) if a['alive'] >> c & 1]
        own = outcome(b['points'][seat], a['limits']) if seat else None
        verdict = [None] * 8
        for c in there:
            verdict[c] = outcome(b['points'][c], a['limits']) if not seat else own if c == seat else 4 - own
        # what the game itself says, against what is counted here
        said = re.findall(r'^watch: turn (\d+) .*? objectives (\d+) of (\d+): (.*)', log, re.M)[-1]
        words = ['decisive victory', 'marginal victory', 'draw', 'marginal defeat', 'decisive defeat']
        civ = seat or 1
        assert (int(said[0]), int(said[1]), int(said[2]), words.index(said[3])) == \
            (b['turn'], b['points'][civ], sum(b['points']), outcome(b['points'][civ], a['limits'])), (said, b)
        said = [int(n) for n in re.findall(r'^watch: civ \d cities (\d+)', log, re.M)[-8:]]
        assert said == b['cities'], (said, b)
        return dict(application='OpenCiv2 lab', commit=commit, lineup='mge-ai', ai="MGE's own", scenario=file.split('/')[-1], seed=seed,
                    protagonist=seat, rounds=b['turn'], deadline=a['turns'] if b['turn'] == a['turns'] else None, names=a['names'],
                    start=a['points'], start_cities=a['cities'], end=b['points'], end_cities=b['cities'], verdict=verdict,
                    limits=a['limits'], difficulty=a['difficulty'], gaps=len(set(re.findall(r'^tot: events: (.*) is not done here', log, re.M))),
                    rules_left_out=left_out(os.path.join(folder, os.path.dirname(file))), seconds=seconds)
    finally:
        places.put(folder)


work, places = tempfile.mkdtemp(prefix='tot-games-'), Queue()
try:
    for n in range(WORKERS):
        shutil.copytree(game, '%s/%d' % (work, n), ignore=lambda d, names: [x for x in names if x.upper().endswith('.SAV')])
        places.put('%s/%d' % (work, n))
    wanted = [a.split('=', 1) for a in sys.argv[6:]]
    with ThreadPoolExecutor(WORKERS) as pool:
        games = [(name, pool.map(play, [(name, file, s) for s in range(first, last + 1)])) for name, file in wanted]
        for name, lines in games:
            with open(os.path.join(out, name + '.jsonl'), 'w', encoding='utf-8') as f:
                for line in lines:
                    f.write(json.dumps(line, ensure_ascii=False, separators=(',', ':')) + '\n')
                    f.flush()
            print(name, 'done', flush=True)
finally:
    shutil.rmtree(work, ignore_errors=True)
