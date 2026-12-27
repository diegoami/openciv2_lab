#!/usr/bin/env python3
"""The words of Test of Time's event language, each tried once in a watched game (docs/TOT.md).

    check_events.py GAME_EXE GAME_DIR SCENARIO

GAME_DIR is a private, writable copy of the MGE installation, SCENARIO the Fall of Rome's file in it (FallRome/ROMFALL.scn).
The scenario's folder is copied, its Events.txt replaced by the one below; nothing of the installation is changed.
"""
import collections, os, re, shutil, subprocess, sys

exe, game, scenario = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3].replace('\\', '/')
data = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'data', 'native')
folder, name = os.path.join(game, 'EVTEST'), os.path.basename(scenario)
shutil.rmtree(folder, ignore_errors=True)
shutil.copytree(os.path.join(game, os.path.dirname(scenario)), folder)
os.remove(next(os.path.join(folder, n) for n in os.listdir(folder) if n.lower() == 'events.txt'))


def play(events):
    open(os.path.join(folder, 'Events.txt'), 'w').write('@BEGINEVENTS\n@INITFLAG\n' + events + '@ENDEVENTS\n')
    out = {k: os.path.join(folder, k) for k in ('start', 'end', 'log')}
    env = dict(os.environ, CIV2_WATCH='exit', CIV2_FAST='1', CIV2_SEED='7', CIV2_START='load:EVTEST\\' + name, SDL_VIDEODRIVER='dummy',
               CIV2_DATA=os.path.abspath(data), CIV2_TOT_DUMP=out['start'], CIV2_WATCH_DUMP=out['end'], CIV2_HOOK_LOG=out['log'])
    subprocess.run([exe, '--hd=0'], cwd=game, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=100)
    turn, texts = 1, collections.defaultdict(list)
    for line in open(out['log'], errors='replace'):
        if m := re.match(r'watch: turn (\d+)', line):
            turn = int(m[1])
        elif m := re.match(r'watch: event: (\w+)', line):
            texts[m[1]].append(turn)
    return open(out['start'], encoding='latin1').read(), open(out['end'], encoding='latin1').read(), texts


def event(trigger, *actions):
    return '@IF\n%s\n@THEN\n%s\n@ENDIF\n\n' % (trigger.replace('|', '\n'), '\n'.join(actions).replace('|', '\n'))


say = lambda word: 'TEXT|%s|ENDTEXT' % word
end = event('TURN|turn=6', 'ENDGAME|endscreens=no')
start, _, _ = play(event('TURN|turn=2', 'ENDGAME|endscreens=no'))

# an empty square of Desert (0) and one of Plains (1) that touch no city or unit, for the actions with a place
width = int(re.search(r'^map (\d+)', start, re.M)[1])
tiles = {(int(n) % (width // 2) * 2 + (int(n) // (width // 2) & 1), int(n) // (width // 2)): int(t) & 15
         for n, t in re.findall(r'^tile (\d+) (\d+)', start, re.M)}
taken = {(int(x), int(y)) for x, y in re.findall(r'^(?:unit|city) .*? x (-?\d+) y (-?\d+)', start, re.M)}
free = [p for p in sorted(tiles, key=lambda p: (p[1], p[0])) if p[1] > 5 and p[0] > 4 and p[0] < width - 4 and
        all((p[0] + dx, p[1] + dy) not in taken for dx in range(-4, 5) for dy in range(-4, 5))]
spot = next(p for p in free if tiles[p] == 1)
desert = next(p for p in free if tiles[p] == 0 and abs(p[1] - spot[1]) > 3)
rect = lambda p: 'maprect|%d,%d,%d,%d,%d,%d,%d,%d' % (p[0] - 1, p[1] - 1, p[0] + 1, p[1] - 1, p[0] + 1, p[1] + 1, p[0] - 1, p[1] + 1)
around = [(desert[0] + dx, desert[1] + dy) for dx, dy in ((0, 0), (-1, -1), (1, -1), (-1, 1), (1, 1))]

start, end_board, texts = play(
    event('TURN|turn=1', 'JUSTONCE', 'FLAG|who=West Romans|flag=3|state=on', say('one')) +
    event('CHECKFLAG|who=West Romans|flag=3|state=on', say('passing')) +
    event('TURN|turn=2', 'FLAG|Continuous|who=Huns|mask=0b110000|state=set') +
    event('CHECKFLAG|who=Somebody|flag=4|state=on', say('lasting')) +
    event('CHECKFLAG|who=Huns|mask=0b1110000|threshold=2|state=on', say('two')) +
    event('CHECKFLAG|who=Huns|mask=0b1110000|threshold=3|state=on', say('three')) +
    event('CHECKFLAG|who=Everybody|flag=4|state=off', say('nobody')) +
    event('TURN|turn=4', 'FLAG|who=Huns|flag=4|state=clear') +
    event('TURN|turn=1', 'JUSTONCE', 'DELAY|delay=3', say('late')) +
    event('TURN|turn=3|@AND|TURNINTERVAL|interval=3', say('both')) +
    event('TURN|turn=2|@AND|TURN|turn=3', say('never')) +
    event('TURN|Continuous|turn=2|@AND|TURN|turn=4', say('kept')) +
    event('TURN|turn=every', 'JUSTONCE', say('once')) +
    event('RANDOMTURN|denominator=1', say('sure')) +
    event('RECEIVEDTECHNOLOGY|receiver=West Romans|technology=99', say('known'), 'CHANGEMONEY|receiver=TriggerReceiver|amount=-30000') +
    event('TURN|turn=3', 'GIVETECHNOLOGY|receiver=West Romans|technology=99') +
    event('TURN|turn=5', 'TAKETECHNOLOGY|Collapse|whom=West Romans|technology=99') +
    event('TURN|turn=2', 'BESTOWIMPROVEMENT|race=West Romans|improvement=10|capital=yes|wonders=no') +
    event('TURN|turn=2', 'BESTOWIMPROVEMENT|race=West Romans|improvement=35|capital=yes|wonders=no') +
    event('TURN|turn=5', 'MODIFYREPUTATION|who=Huns|betray=3') +
    event('TURN|turn=5', 'CREATEUNIT|unit=Pers. Defender|Count=3|owner=West Romans|veteran=yes|homecity=none|locations|0,1|%d,%d|endlocations' % spot) +
    event('TURN|turn=5', 'CHANGETERRAIN|terraintype=9|ExceptionMask=0b00000000010|' + rect(desert), 'SOMETHINGELSE|x=1') + end)

seen = lambda word: texts.get(word, [])
city = lambda board, n: re.search(r'^city %d .* built ([\d ]*) making' % n, board, re.M)
civ = lambda board, n, key: int(re.search(r'^civ %d .*?\b%s (-?\d+)' % (n, key), board, re.M)[1])
new = {(int(n) % (width // 2) * 2 + (int(n) // (width // 2) & 1), int(n) // (width // 2)): int(t) & 15
       for n, t in re.findall(r'^tile (\d+) (\d+)', end_board, re.M)}
ten = lambda board: sum(' 10 ' in ' %s ' % b for o, b in re.findall(r'^city .* owner (\d+) .* built ([\d ]*) making', board, re.M) if o == '1')
stood = len(re.findall(r'^unit \d+ x %d y %d .* type 61 owner 1 .* there 1' % spot, end_board, re.M))
checks = [
    ('Turn, JustOnce', seen('one') == [1]),
    ('a flag lasts to the next check', seen('passing') == [1]),
    ('Continuous flag, Somebody, cleared', seen('lasting') == [2, 3]),
    ('Threshold met', seen('two') == [2, 3]),
    ('Threshold not met', seen('three') == []),
    ('Off, Everybody', seen('nobody') == [0, 1, 4, 5, 6]),
    ('Delay', seen('late') == [4]),
    ('@AND in one turn', seen('both') == [3]),
    ('@AND lapses', seen('never') == []),
    ('@AND kept by Continuous', seen('kept') == [4]),
    ('turn=Every with JustOnce', seen('once') == [0]),
    ('RandomTurn, 1 in 1', seen('sure') == [0, 1, 2, 3, 4, 5, 6]),
    ('ReceivedTechnology while it is known', seen('known') == [3, 4]),
    ('BestowImprovement, but no Transporter', ten(end_board) >= ten(start) + 1),
    ('ModifyReputation', civ(end_board, 7, 'reputation') + civ(end_board, 5, 'reputation') + civ(end_board, 6, 'reputation') +
     civ(end_board, 4, 'reputation') + civ(end_board, 3, 'reputation') >= 3),
    ('CreateUnit, Count, the second place', stood == 3),
    ('ChangeTerrain, ExceptionMask', all(new[p] == (tiles[p] if tiles[p] == 1 else 9) for p in around)),
    ('EndGame', 'turn 6 ' in end_board.split('\n')[0]),
]
for what, good in checks:
    print('ok  ' if good else 'FAIL', what)
if not all(good for _, good in checks):
    print({k: v for k, v in texts.items()}, 'stood', stood, 'spot', spot, 'desert', [(tiles[p], new[p]) for p in around])
    sys.exit(1)
shutil.rmtree(folder)
