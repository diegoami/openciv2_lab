"""Integration check for single-player MGE objective deadlines using a local autosave."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('save', type=Path, help='ordinary version 44 single-player autosave with at least two living civilizations')
parser.add_argument('--exe', type=Path, default=root / 'build/OpenCiv2')
args = parser.parse_args()
data = bytearray(args.save.read_bytes())
seat = data[39]
turn, = struct.unpack_from('<h', data, 28)
if (data[10:12] != b'\x2c\0' or data[38] or data[20] & 0xc2
        or not 1 <= seat <= 7 or turn > 500):
    parser.error('expected an unfinished ordinary single-player MGE save')
# See save_write_game and ScenarioHeader. No objective cities are added.
# Zero points should be a defeat even though the game sets GAME_WON.
data[20] |= 0x80
data[-338:-338] = struct.pack('<H80s9h', 2, b'Synthetic boundary', 10, 0, 0,
                               turn + 2, seat, 8, 6, 4, 2)
with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp)
    files = folder / 'input'
    files.mkdir()
    (files / 'start.sav').write_bytes(data)
    trigger = f'@BEGINEVENTS\r\n@IF\r\nTURN\r\nturn={turn+1}\r\n@THEN\r\nTEXT\r\nLAB EVENT\r\nENDTEXT\r\n@ENDIF\r\n@ENDEVENTS\r\n'
    (files / 'EVENTS.TXT').write_bytes(trigger.encode())
    subprocess.run([sys.executable, root / 'tools/bots/lab.py', files, folder / 'out',
                    '--exe', args.exe, '--strategy', 'objectives', '--seat', str(seat),
                    '--target', 'Synthetic', '--save', 'start.sav', '--timeout', '90'], check=True)
    results = json.loads((folder / 'out/results.json').read_text())
    row, = results['attempts']
    print(row)
    assert row['status'] == 'verified' and not results['wins']
    assert row['result']['turn'] == turn + 2 and row['result']['reason'] == 'deadline'
    assert row['result']['tier'] == 'decisive_defeat' and row['outcome'] == 'loss'
    record = (folder / 'out/objectives-1/session.jsonl').read_text()
    assert record.count('LAB EVENT') == 1
    # Convert the temporary position to a scenario and exercise the real seat dialog.
    data[20] = (data[20] & 127) | 64
    for civ in range(1, 8):
        for j, name in enumerate(('Leader', 'Tribe', 'People')):
            offset = 12 + 330 + 242*civ + 2 + 24*j
            data[offset:offset+8] = (name + str(civ)).encode().ljust(8, b'\0')
    (files / 'test.scn').write_bytes(data)
    other = next(i for i in range(1, 8) if i != seat and data[46] & (1 << i))
    for player in (seat, other):
        out = folder / str(player)
        subprocess.run([sys.executable, root / 'tools/bots/lab.py', files, out,
                        '--exe', args.exe, '--strategy', 'objectives', '--seat', str(player),
                        '--target', 'Synthetic', '--scenario', 'test.scn', '--timeout', '90'], check=True)
        row, = json.loads((out / 'results.json').read_text())['attempts']
        print(row)
        assert row['status'] == 'verified' and row['seat'] == player
        assert row['result']['turn'] == turn + 2 and row['result']['reason'] == 'deadline'
        assert row['outcome'] == ('loss' if player == seat else 'win')
        assert (out / 'objectives-1/session.jsonl').read_text().count('LAB EVENT') == 1
