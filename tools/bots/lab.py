"""Bounded POSIX experiment runner. Run from a checkout, see docs/LAB.md."""
import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time

import replay

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
STRATEGIES = ('expand', 'elephants', 'turtle', 'space', 'objectives')
STARTUP_INI = '[Civilization Gold]\nHerald Warning Shown=1\n'


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def input_version(path):
    with path.open('rb') as stream:
        header = stream.read(12)
    if len(header) != 12 or not header.startswith(b'CIVILIZE\x00\x1a'):
        raise ValueError('expected a Civilization II save or scenario header')
    version = int.from_bytes(header[10:12], 'little')
    if not 0x26 <= version <= 0x2c:
        raise ValueError(f'unsupported input version 0x{version:02x} for the MGE lab')
    return version


def identity(root):
    # Include scenario overrides, INIs and original resources, but never export them.
    h = hashlib.sha256()
    for path in sorted(root.rglob('*')):
        if path.is_file():
            h.update(json.dumps([str(path.relative_to(root)), digest(path)]).encode())
    return h.hexdigest()


def write(path, data):
    tmp = path.with_suffix('.tmp')
    tmp.write_text(json.dumps(data, sort_keys=True, indent=2) + '\n')
    tmp.replace(path)


def playback(records, incoming, outgoing):
    count = 0
    ended = False
    for i, line in enumerate(records, 1):
        row = json.loads(line)
        if row['from'] == 'note':
            continue
        if ended:
            raise ValueError(f'line {i} after end')
        msg = row['message']
        if row['from'] == 'game':
            actual = incoming.readline()
            if not actual or json.loads(actual) != msg:
                raise ValueError(f'first divergence at line {i}, expected {msg.get("type")}')
            ended = msg.get('type') == 'end'
            count += msg.get('type') == 'game_over'
        elif row['from'] == 'bot':
            print(json.dumps(msg), file=outgoing, flush=True)
        else:
            raise ValueError(f'unknown source at line {i}')
    if not ended or count != 1:
        raise ValueError('incomplete or multiple games')


def classify(record, seat):
    result = hello = None
    turns = 0
    last = None
    with record.open() as f:
        for line in f:
            row = json.loads(line)
            if row['from'] != 'game':
                continue
            msg = row['message']
            last = msg['type']
            if last == 'hello':
                hello = msg['civ']
            if last == 'turn':
                turns += 1
            if last == 'game_over':
                if result:
                    raise ValueError('multiple endings')
                result = msg
    if not result or not turns or last != 'end' or not hello or (seat and seat != hello):
        raise ValueError('incomplete session or wrong seat')
    outcome = result.get('outcome', 'unknown')
    if result['reason'] == 'deadline':
        expected = {'decisive_victory': 'win', 'marginal_victory': 'win', 'draw': 'draw',
                    'decisive_defeat': 'loss', 'marginal_defeat': 'loss'}.get(result.get('tier'))
        if expected != outcome:
            outcome = 'unknown'
    if outcome == 'win' and (result.get('won') is not True or
            result['reason'] not in ('deadline', 'conquest', 'spaceship')):
        outcome = 'unknown'
    return dict(seat=hello, turns=turns, result=result, outcome=outcome)


def launch(args, folder, strategy, seed, verify):
    game = folder / ('verify' if verify else 'play')
    game.mkdir()
    shutil.copyfile(ROOT / 'harness/CIV2.DAT', game / 'CIV2.DAT')
    # Classic installs show the herald prompt before the bot protocol starts.
    (game / 'CIV.INI').write_text(STARTUP_INI, encoding='ascii')
    record = folder / 'session.jsonl'
    ok = folder / 'verified'
    command = [sys.executable, HERE / ('objectives.py' if strategy == 'objectives' else 'conqueror.py')]
    if verify:
        command = [sys.executable, Path(__file__).resolve(), '_play', record, ok]
    env = {k: v for k, v in os.environ.items() if not k.startswith(('CIV2', 'CONQ_', 'SDL_'))}
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', CIV2_FAST='1',
               CIV2_GAME_FILES=str(args.files), CIV2_DATA=str(ROOT / 'data/native'),
               CIV2_SEED=str(seed), CIV2_BOT=shlex.join(map(str, command)),
               CIV2_HOOK_LOG=os.devnull, CIV2BOT_RECORD=str(record),
               CONQ_LEVEL=str(args.level), CONQ_STRATEGY=strategy,
               LAB_TARGETS=json.dumps(args.target), LAB_SEAT=str(args.seat))
    if args.scenario:
        env['CIV2_START'] = f'scenario:{args.seat}:{args.scenario}'
        start = []
    else:
        start = ['--load=' + args.save if args.save else '--new']
    if args.classic:
        start.append('--hd=0')
    with (game / 'console.log').open('wb') as log:
        proc = subprocess.Popen([args.exe, game, *start], cwd=game, env=env,
                                stdout=log, stderr=log, start_new_session=True)
        try:
            code = proc.wait(args.timeout)
        except BaseException:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            proc.wait()
            raise
    if code or (verify and not ok.exists()):
        raise ValueError(f'{game.name} failed ({code}), see console.log')


def run(args, config, job):
    strategy, seed = job
    dest = args.out / f'{strategy}-{seed}'
    if dest.exists():
        summary = json.loads((dest / 'summary.json').read_text())
        if summary['status'] == 'verified' and digest(dest / 'session.jsonl') != summary['digest']:
            raise ValueError('changed transcript')
        return summary
    folder = Path(tempfile.mkdtemp(dir=args.out, prefix='.partial-'))
    summary = dict(strategy=strategy, seed=seed, status='error', outcome='unknown')
    started = time.monotonic()
    try:
        launch(args, folder, strategy, seed, False)
        summary['play_seconds'] = time.monotonic() - started
        record = folder / 'session.jsonl'
        details = classify(record, args.seat)
        summary['digest'] = digest(record)
        summary['recording_bytes'] = record.stat().st_size
        verifying = time.monotonic()
        launch(args, folder, strategy, seed, True)
        summary['verify_seconds'] = time.monotonic() - verifying
        if digest(record) != summary['digest']:
            raise ValueError('record changed during verification')
        if details['outcome'] == 'win':
            title = args.title or f"MGE · {strategy} · seat {details['seat']}"
            exporting = time.monotonic()
            replay.write_html(record, folder / 'index.html', title=title,
                              scenario_summary=bool(args.save or args.scenario),
                              omit_text=args.classic,
                              provenance={'Strategy': strategy, 'Seed': seed, 'Seat': details['seat'],
                                          'Difficulty': config['difficulty'], 'Runs in batch': config['count'],
                                          'Reloads during play': 0, 'Engine SHA-256': config['binary'],
                                          'Policy SHA-256': config['scripts']['objectives.py' if strategy == 'objectives' else 'conqueror.py'],
                                          'Input tree SHA-256': config['inputs'],
                                          'Transcript SHA-256': summary['digest'],
                                          'Verification': 'Recorded orders replayed in a fresh engine process',
                                          'targets': args.target})
            summary['export_seconds'] = time.monotonic() - exporting
        summary.update(**details, status='verified')
    except subprocess.TimeoutExpired:
        summary['status'] = 'timeout'
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as e:
        summary['error'] = str(e)
    summary['seconds'] = time.monotonic() - started
    write(folder / 'summary.json', summary)
    folder.rename(dest)
    return summary


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('files', type=Path)
    p.add_argument('out', type=Path)
    p.add_argument('--exe', type=Path, default=ROOT / 'build/OpenCiv2')
    p.add_argument('--strategy', nargs='+', choices=STRATEGIES, default=list(STRATEGIES[:-1]))
    p.add_argument('--seed', nargs='+', type=int, default=[1])
    p.add_argument('--level', type=int, choices=range(6), default=0)
    source = p.add_mutually_exclusive_group()
    source.add_argument('--scenario', help='MGE SCN relative to files, use saved difficulty')
    source.add_argument('--save', help='prepared initial SAV relative to files')
    p.add_argument('--seat', type=int, choices=range(1, 8))
    p.add_argument('--target', action='append', default=[], help='known objective city name')
    p.add_argument('--title', help='title for an exported winning walkthrough')
    p.add_argument('--timeout', type=int, default=1200)
    p.add_argument('--workers', type=int, choices=range(1, 33), default=1)
    args = p.parse_args()
    args.files, args.out, args.exe = (x.resolve() for x in (args.files, args.out, args.exe))
    if args.out.is_relative_to(args.files) or not args.exe.is_file() or not args.files.is_dir():
        p.error('supply engine and private MGE directory, with output outside it')
    input_names = {f.name.lower() for f in args.files.iterdir()}
    args.classic = {'rules.txt', 'game.txt'} <= input_names
    if input_names.isdisjoint({'rules.txt', 'game.txt'}):
        if not (ROOT / 'data/native/hd').is_dir():
            p.error('empty input requires the OpenCiv2 HD pack')
    elif not args.classic:
        p.error('MGE rules or game text missing')
    initial = args.scenario or args.save
    version = None
    if initial:
        path = (args.files / initial).resolve()
        if not (args.seat and path.is_relative_to(args.files) and path.is_file()
                and path.suffix.lower() == ('.scn' if args.scenario else '.sav') and not Path(initial).is_absolute()):
            p.error('use --seat with an existing relative SAV or SCN')
        try:
            version = input_version(path)
        except ValueError as exc:
            p.error(str(exc))
    if 'objectives' in args.strategy and not (initial and args.target):
        p.error('objectives requires --save or --scenario, and --target')
    jobs = [(s, seed) for seed in args.seed for s in args.strategy]
    if len(set(jobs)) != len(jobs) or args.timeout <= 0:
        p.error('duplicate jobs or invalid timeout')
    config = dict(binary=digest(args.exe), inputs=identity(args.files), scripts=identity_py(),
                  resources=identity(ROOT / 'data/native'),
                  options=digest(ROOT / 'harness/CIV2.DAT'), classic=args.classic,
                  save=args.save, scenario=args.scenario, seat=args.seat, input_version=version,
                  difficulty='from input' if initial else f'level {args.level}', level=args.level,
                  target=args.target, title=args.title, seeds=args.seed, strategies=args.strategy, count=len(jobs))
    args.out.mkdir(parents=True, exist_ok=True)
    manifest = args.out / 'manifest.json'
    if manifest.exists():
        if json.loads(manifest.read_text()) != config:
            p.error('manifest changed, choose another directory')
    else:
        write(manifest, config)
    with concurrent.futures.ThreadPoolExecutor(args.workers) as pool:
        rows = list(pool.map(lambda job: run(args, config, job), jobs))
    wins = [r for r in rows if r['status'] == 'verified' and r['outcome'] == 'win']
    write(args.out / 'results.json', dict(attempts=rows, wins=sorted(wins, key=lambda r: r['turns'])))
    return int(any(r['status'] != 'verified' for r in rows))


def identity_py():
    return {str(p.relative_to(HERE)): digest(p) for p in HERE.rglob('*.py')}


if __name__ == '__main__':
    if sys.argv[1:2] == ['_play']:
        with open(sys.argv[2]) as f:
            playback(f, sys.stdin, sys.stdout)
        Path(sys.argv[3]).touch()
    else:
        sys.exit(main())
