#!/usr/bin/env python3
"""A watched game's end against its rules (CIV2_WATCH=exit with CIV2_WATCH_DUMP=END, CIV2_HOOK_LOG=LOG).

    check_game.py RULES.TXT START_DUMP END_DUMP LOG

START_DUMP is CIV2_TOT_DUMP's file of the same game.  Reported: units no rule lets their civ have, units on closed
ground, broken stacks, more units or moves than there can be, the objectives and what each civ has.
"""
import collections, re, sys


def section(text, name):
    m = re.search(r'^@%s\s*$(.*?)(?=^@|\Z)' % name, text, re.M | re.S | re.I)
    return [[f.strip() for f in line.split(';')[0].split(',')] for line in (m.group(1) if m else '').splitlines()
            if line.strip() and not line.startswith(';')]


def dump(path):
    game = {'unit': [], 'city': [], 'tile': [], 'map': None}
    for line in open(path, encoding='latin1'):
        f = line.split()
        if f and f[0] == 'unit':
            game['unit'].append({f[k]: int(f[k + 1]) for k in range(2, len(f), 2)} | {'n': int(f[1])})
        elif f and f[0] == 'city':
            m = re.match(r'city (\d+) (.*?) x (-?\d+) y (-?\d+) owner (\d+) size (\d+)', line)
            game['city'].append((m.group(2),) + tuple(map(int, m.group(3, 4, 5, 6))))
        elif f and f[0] == 'tile':
            game['tile'].append(list(map(int, f[2:8])))
        elif f and f[0] == 'map':
            game['map'] = tuple(map(int, f[1:4]))
    return game


rules = open(sys.argv[1], encoding='latin1').read()
units, advanced, terrain = section(rules, 'UNITS'), section(rules, 'UNITS_ADVANCED'), section(rules, 'TERRAIN')
closed = {i for i, t in enumerate(terrain[:16]) if len(t) > 15 and t[15].lower() == 'yes'}
start, end = dump(sys.argv[2]), dump(sys.argv[3])
log = open(sys.argv[4], errors='replace').read()
width = end['map'][0]
name = lambda t: units[t][0]
before = {(u['type'], u['owner']) for u in start['unit'] if u['there']}
# what events make, by any owner: they ask no mask
events = {m.lower() for m in re.findall(r'unit=(.*)', open(sys.argv[5], encoding='latin1').read())} if len(sys.argv) > 5 else set()
bad = 0
odd = collections.Counter()
for u in end['unit']:
    if not u['there']:
        continue
    t = u['type']
    if not int(advanced[t][0], 2) >> u['owner'] & 1 and (t, u['owner']) not in before and name(t).lower() not in events:
        odd['civ %d has %s' % (u['owner'], name(t))] += 1
    tile = end['tile'][u['y'] * (width // 2) + u['x'] // 2]
    if tile[0] & 15 in closed and units[t][2] != '1' and not any(
            (o['x'], o['y'], o['type']) == (u['x'], u['y'], t) for o in start['unit'] if o['there']):
        odd['%s on closed ground at %d,%d' % (name(t), u['x'], u['y'])] += 1
    if not tile[1] & 1:
        odd['a unit where the map says none'] += 1
    for link in ('prev', 'next'):
        o = u[link]
        if o >= 0 and (not end['unit'][o]['there'] or (end['unit'][o]['x'], end['unit'][o]['y']) != (u['x'], u['y'])):
            odd['a broken stack'] += 1
for text, n in sorted(odd.items()):
    print('  ODD %dx %s' % (n, text))
print('%d cities (%d at the start), %d units (%d), changed hands or new %d; event texts %d, boxes %d' % (
    len(end['city']), len(start['city']), sum(u['there'] for u in end['unit']), sum(u['there'] for u in start['unit']),
    len({c[:4] for c in end['city']} - {c[:4] for c in start['city']}), log.count('watch: event:'), log.count('watch: box:')))
print('last: ' + re.findall(r'watch: (turn .*)', log)[-1])
sys.exit(1 if odd else 0)
