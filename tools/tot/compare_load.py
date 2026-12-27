#!/usr/bin/env python3
"""Test of Time files as the game holds them after loading, against ToTEngine's own reader of the same files.

    compare_load.py TOTENGINE_CHECKOUT GAME_DIR FILE...

GAME_DIR is a private, writable copy of the MGE installation with CIV2.DAT and CIV.INI of harness/ in it; the FILEs are
ToT saves and scenarios anywhere (each folder is copied into GAME_DIR for the run).  Every unit, city, civ, square, region,
wonder and scenario parameter is written as text by both sides and compared line by line.  Needs cargo.
"""
import os, shutil, signal, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXE = os.environ.get('EXE', os.path.join(ROOT, 'build', 'civ2-linux32'))


def reader(totengine, work):
    crate = os.path.join(work, 'reader')
    shutil.copytree(os.path.join(ROOT, 'tools', 'tot', 'reader'), crate)
    with open(os.path.join(crate, 'Cargo.toml'), 'w') as f:
        f.write('[package]\nname="reader"\nversion="0.0.0"\nedition="2021"\n[dependencies]\ntot-kit={path="%s"}\n[workspace]\n'
                % os.path.join(os.path.abspath(totengine), 'crates', 'tot-kit'))
    subprocess.run(['cargo', 'build', '-q', '--release'], cwd=crate, check=True)
    return os.path.join(crate, 'target', 'release', 'reader')


def one(tool, game, path, work, n):
    folder = os.path.join(work, 'game%d' % n)
    subprocess.run(['cp', '-rL', game, folder], check=True)
    subprocess.run(['cp', '-rL', os.path.dirname(os.path.abspath(path)), os.path.join(folder, 'TOTFILES')], check=True)
    ours, theirs, log = (os.path.join(work, '%s%d' % (k, n)) for k in ('ours', 'theirs', 'log'))
    env = dict(os.environ, CIV2_DATA=os.path.join(ROOT, 'data', 'native'), CIV2_FAST='1', CIV2_SEED='7', CIV2_HOOK_LOG=log,
               CIV2_TOT_DUMP=ours + '.part', CIV2_START='load:TOTFILES\\' + os.path.basename(path), SDL_VIDEODRIVER='dummy')
    p = subprocess.Popen([EXE, '--hd=0'], cwd=folder, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end = time.time() + 20
    why = 'no answer in 20 s'
    try:
        while time.time() < end and p.poll() is None:
            text = open(log, errors='replace').read() if os.path.exists(log) else ''
            if 'tot: loaded' in text:
                why = ''
                break
            refused = [line for line in text.splitlines() if 'cannot be opened' in line]
            if refused:
                why = refused[0]
                break
            time.sleep(0.1)
    finally:
        p.send_signal(signal.SIGKILL)
        p.wait()
        shutil.rmtree(folder)
    if why:
        return False, why
    subprocess.run([tool, path, theirs], check=True)
    a, b = (open(f, 'rb').read().split(b'\n') for f in (ours + '.part', theirs))
    bad = [(x, y) for x, y in zip(a, b) if x != y]
    if bad or len(a) != len(b):
        return False, '%d lines against %d, %d differ, the first:\n  %s\n  %s' % (
            (len(a), len(b), len(bad)) + tuple(t.decode('latin1')[:300] for t in (bad[0] if bad else (b'', b''))))
    count = lambda word: sum(line.startswith(word) for line in a)
    return True, '%d lines the same: %d units, %d cities, %d squares' % (len(a), count(b'unit '), count(b'city '), count(b'tile '))


def main():
    with tempfile.TemporaryDirectory() as work:
        tool = reader(sys.argv[1], work)
        files = sys.argv[3:]
        with ThreadPoolExecutor(4) as pool:
            results = list(pool.map(lambda k: one(tool, sys.argv[2], files[k], work, k), range(len(files))))
    for path, (ok, text) in zip(files, results):
        print('%-9s %s: %s' % ('same' if ok else 'NOT', os.path.join(*path.split(os.sep)[-3:]), text))
    return 0 if all(ok for ok, _ in results) else 1


if __name__ == '__main__':
    sys.exit(main())
