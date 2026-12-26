#!/usr/bin/env python3
"""A replay of a bot's game, from its recording (CIV2BOT_RECORD), as one HTML page:
the map turn by turn (the land as the bot had seen it, the cities, its units and
the others' it saw), the figures, the other civilizations and what happened (the
game's messages, the questions answered, the bot's own notes: Bot.note).

    python3 tools/bots/replay.py run/session.jsonl replay.html [--title TITLE]

The page is tools/bots/replay_page.html, the data put in it.  Standard library only.
"""
import argparse
import html
import json
from collections import Counter
from pathlib import Path
import sys

ROUTINE = ('research', 'research_goal', 'city_name', 'take_advance')   # (not in the log)


def unit_class(t):
    if t['domain'] == 2 or t['domain'] == 1:
        return 3
    if t['role'] == 5:
        return 2
    if t['role'] == 6:
        return 4
    if t['role'] == 1 or (0 < t['attack'] <= t['defense']):
        return 1
    if t['attack'] > 0:
        return 0
    return 5


def build(path, *, scenario_summary=False, omit_text=False, targets=()):
    with open(path, encoding='utf-8') as record:
        return read_record(record, path, scenario_summary, omit_text or scenario_summary,
                           {name.casefold() for name in targets})


def read_record(record, path, scenario_summary, omit_text, targets):
    hello = current = ending = None
    turns, events = [], []
    names, seen_first, terrain = {}, {}, {}
    orders = Counter()
    for line in record:
        rec = json.loads(line)
        if rec['from'] == 'note':
            if current is not None and not omit_text:
                events.append([current, 'note', 'Live note · ' + rec['text']])
            continue
        m = rec['message']
        kind = m.get('type')
        if rec['from'] == 'game' and kind == 'hello':
            hello = m
        elif rec['from'] == 'game' and kind == 'turn':
            current = m['turn']
            ut = hello['unit_types']
            for o in m['others']:
                names[o['civ']] = o['name']
            if not scenario_summary:
                for s in m['squares']:
                    p = (s[0], s[1])
                    terrain[p] = s[2]
                    seen_first.setdefault(p, current)
            civ = m['civ']
            if turns and turns[-1]['gov'] != civ['government']:
                events.append([current, 'review', 'Government changed to ' +
                               hello['governments'][civ['government']]])
            if turns and turns[-1]['a'] < len(civ['advances']):
                events.append([current, 'review', f"Known advances increased to {len(civ['advances'])}"])
            if len(m['cities']) in (1, 5, 10, 25, 50, 100) and (not turns or
                    turns[-1]['nc'] < len(m['cities'])):
                events.append([current, 'review', 'Cities under control %d' % len(m['cities'])])
            turns.append({
                't': current, 'y': m['year'], 'g': civ['gold'], 'gov': civ['government'],
                'r': [civ['tax'], civ['science'], civ['luxury']], 'a': len(civ['advances']),
                'res': civ['researching'],
                'c': [[c['x'], c['y'], c['size'], c['name']] for c in m['cities']],
                'e': [[c['x'], c['y'], c['owner'], c['size'], c['name']] for c in m['seen_cities']],
                'u': [] if scenario_summary else [v for u in m['units']
                                                  for v in (u['x'], u['y'], unit_class(ut[u['type']]))],
                's': [] if scenario_summary else [v for u in m['seen_units']
                                                  for v in (u['x'], u['y'], u['owner'], unit_class(ut[u['type']]))],
                'o': [[o['civ'], 'war' if o['war'] else 'peace' if o['peace'] else 'cease-fire' if o['ceasefire']
                       else 'contact'] for o in m['others']],
                'n': len(m['units']), 'nc': len(m['cities']),
            })
            if targets:
                turns[-1]['heldTargets'] = sum(c['name'].casefold() in targets for c in m['cities'])
        elif rec['from'] == 'game' and kind == 'result' and current is not None:
            if m.get('ok') and m.get('action') in ('move', 'goto', 'build', 'fortify', 'talk'):
                orders[current, m['action']] += 1
            if omit_text:
                continue
            for item in m.get('messages', []):
                text = ' '.join(item.get('text', [])).strip()
                if text and (' capture ' in text or 'wiped out' in text or item.get('victory')):
                    events.append([current, 'message', text])
        elif rec['from'] == 'game' and kind == 'message' and current is not None:
            if not omit_text:
                text = ' '.join(m.get('text', [])).strip()
                if text:
                    events.append([current, 'victory' if m.get('victory') else 'message', text])
        elif rec['from'] == 'game' and kind == 'question' and current is not None and m.get('ask') \
                and m['ask'] not in ROUTINE:
            events.append([current, 'ask', m['ask'] + (' (%s)' % names.get(m['civ'], m['civ'])
                                                      if m.get('civ') is not None else '')])
        elif rec['from'] == 'game' and kind == 'game_over':
            ending = {key: m[key] for key in ('reason', 'tier', 'outcome', 'score', 'turn', 'year',
                       'seat_points', 'objective_civ', 'objective_points', 'thresholds') if key in m}
    if hello is None or not turns:
        sys.exit(f'replay: no hello or no turns in {path}')
    if scenario_summary:
        contested = set()
        for before, after in zip(turns, turns[1:]):
            ours = {(c[0], c[1]) for c in before['c']}
            theirs = {(c[0], c[1]) for c in before['e']}
            later = {(c[0], c[1]) for c in after['c']}
            contested.update((ours - later) | ((later - ours) & theirs))
        for turn in turns:
            turn['c'] = [c for c in turn['c'] if tuple(c[:2]) in contested]
            turn['e'] = [c for c in turn['e'] if tuple(c[:2]) in contested]
    if omit_text:
        for (turn, action), count in orders.items():
            events.append([turn, 'note', f'Recorded orders · {action} × {count}'])
    W, H = hello['map']['width'], hello['map']['height']
    cols = W // 2
    ter = [255] * (cols * H)
    first = [0] * (cols * H)
    for (x, y), k in terrain.items():
        i = y * cols + x // 2
        ter[i] = k
        first[i] = seen_first[(x, y)]
    me = hello['civ']
    return {
        'cols': cols, 'rows': H, 'me': me, 'ter': [] if scenario_summary else ter,
        'first': [] if scenario_summary else first, 'turns': turns, 'events': events,
        'civs': {str(k): v for k, v in names.items()},
        'gov': hello['governments'], 'ending': ending, 'scenarioSummary': scenario_summary,
    }


def write_html(record, out, *, title, scenario_summary=False, omit_text=False, provenance=None,
               annotations=()):
    metadata = dict(provenance or {})
    targets = metadata.pop('targets', [])
    data = build(record, scenario_summary=scenario_summary, omit_text=omit_text, targets=targets)
    data['provenance'] = metadata
    observed_turns = {turn['t'] for turn in data['turns']}
    for turn, comment in annotations:
        if turn not in observed_turns:
            raise ValueError(f'Walkthrough annotation has no observation for turn {turn}')
        data['events'].append([turn, 'review', comment])
    template = Path(__file__).with_name('replay_page.html').read_text(encoding='utf-8')
    js = json.dumps(data, separators=(',', ':')).replace('</', '<\\/')
    page = template.replace('__DATA__', js).replace('<title>__TITLE__</title>',
        f'<title>{html.escape(title)}</title>').replace('<h1>__TITLE__</h1>',
        f'<h1>{html.escape(title)}</h1>')
    Path(out).write_text(page, encoding='utf-8')
    print('replay: %d turns, %d events, %d KB -> %s' % (len(data['turns']), len(data['events']),
                                                         len(page) // 1024, out))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('record')
    ap.add_argument('out')
    ap.add_argument('--title', default='Bot game replay')
    ap.add_argument('--scenario-summary', action='store_true',
                    help='show contested cities and recorded orders without terrain or scenario text')
    ap.add_argument('--omit-text', action='store_true', help='omit original dialogue and unstructured bot notes')
    a = ap.parse_args()
    write_html(a.record, a.out, title=a.title, scenario_summary=a.scenario_summary, omit_text=a.omit_text)


if __name__ == '__main__':
    main()
