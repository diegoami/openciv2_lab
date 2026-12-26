"""Measure a fixed prefix of a prepared MGE save, never count a win."""
import argparse
import hashlib
import json
from pathlib import Path
import resource
import shutil
import signal
import subprocess
import sys
import os
import shlex
import time

import lab
from civ2bot import Bot, FoundCity


class Hold(Bot):
    def on_hello(self, hello):
        if hello['civ'] != int(os.environ['LAB_SEAT']):
            raise ValueError('loaded a different seat')

    def on_turn(self, turn):
        if not hasattr(self, 'first'):
            self.first = turn['turn']
        if turn['turn'] - self.first >= int(os.environ['LAB_TURNS']):
            Path(os.environ['LAB_DONE']).touch()
            raise SystemExit(0)
        if not turn['cities']:
            for u in turn['units']:
                if self.hello['unit_types'][u['type']]['role'] == 5:
                    if self.act(FoundCity(u['index']))['ok']:
                        break


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('save', type=Path)
    parser.add_argument('out', type=Path)
    parser.add_argument('--files', type=Path, help='original MGE resource directory')
    parser.add_argument('--exe', type=Path, default=lab.ROOT / 'build/OpenCiv2')
    parser.add_argument('--seat', type=int, required=True)
    parser.add_argument('--seed', type=int, default=7)
    parser.add_argument('--rounds', type=int, default=100)
    parser.add_argument('--repeat', type=int, default=3)
    parser.add_argument('--timeout', type=int, default=180)
    a = parser.parse_args()
    if a.save.read_bytes()[:12][10:12] != b'\x2c\0':
        parser.error('expected an MGE version 44 save')
    if a.rounds < 1 or a.repeat < 1 or a.timeout < 1 or not 1 <= a.seat <= 7:
        parser.error('invalid measurement bounds or seat')
    a.exe = a.exe.resolve()
    source = {'save': lab.digest(a.save), 'binary': lab.digest(a.exe)}
    if a.files is not None:
        a.files = a.files.resolve()
        if not {'rules.txt', 'game.txt'} <= {p.name.lower() for p in a.files.iterdir()}:
            parser.error('supply the MGE directory containing its rules and game text')
        if a.out.resolve().is_relative_to(a.files):
            parser.error('write benchmarks outside the installed resources')
        source['original_resources'] = lab.identity(a.files)
    for n in range(a.repeat):
        folder = a.out.resolve() / str(n)
        folder.mkdir(parents=True)
        record = folder/'prefix.jsonl'
        done = folder/'limit'
        shutil.copyfile(a.save, folder/'start.sav')
        shutil.copyfile(lab.ROOT/'harness/CIV2.DAT', folder/'CIV2.DAT')
        (folder/'CIV.INI').write_text(lab.STARTUP_INI, encoding='ascii')
        env = {k:v for k,v in os.environ.items() if not k.startswith(('CIV2','SDL_'))}
        env.update(CIV2_DATA=str(lab.ROOT/'data/native'), CIV2_FAST='1', SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   CIV2_SEED=str(a.seed), CIV2BOT_RECORD=str(record), CIV2_HOOK_LOG=os.devnull,
                   CIV2_BOT=shlex.join([sys.executable,str(Path(__file__).resolve()),'_bot']),
                   LAB_DONE=str(done), LAB_SEAT=str(a.seat), LAB_TURNS=str(a.rounds))
        command = [a.exe, folder, '--load=start.sav']
        if a.files is not None:
            env['CIV2_GAME_FILES'] = str(a.files)
            command.append('--hd=0')
        before = resource.getrusage(resource.RUSAGE_CHILDREN)
        start = time.monotonic()
        with (folder/'log').open('wb') as log:
            p = subprocess.Popen(command,
                                 cwd=folder, env=env, stdout=log, stderr=log, start_new_session=True)
            try:
                while not done.exists() and p.poll() is None and time.monotonic()-start < a.timeout:
                    time.sleep(.01)
            finally:
                if p.poll() is None:
                    os.killpg(p.pid,signal.SIGKILL)
                p.wait()
        elapsed = time.monotonic() - start
        after = resource.getrusage(resource.RUSAGE_CHILDREN)
        if not done.exists():
            raise SystemExit(f'failed or stalled, inspect {folder}')
        h = hashlib.sha256()
        with record.open() as f:
            turns = 0
            for line in f:
                h.update(line.encode())
                m = json.loads(line).get('message', {})
                if m.get('type') == 'turn':
                    turns += 1
                    if turns in (1, a.rounds+1):
                        print(n, m['turn'], len(m['cities']), len(m['units']))
        row = dict(seed=a.seed, seat=a.seat, transitions=turns-1, seconds=elapsed,
                   cpu_seconds=after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime,
                   recording_bytes=record.stat().st_size, sources=source,
                   inputs=source['save'], prefix=h.hexdigest(), outcome='unknown')
        lab.write(folder/'summary.json', row)
        print(row, flush=True)


if __name__ == '__main__':
    if sys.argv[1:] == ['_bot']:
        Hold().run()
    else:
        main()
