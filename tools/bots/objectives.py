"""Pursue named scenario objectives through the player observation protocol."""
from collections import defaultdict
import json
import os

from civ2bot import Ask, Bot, BuildUnit, Fortify, Goto, Move, Role, UnitOrder, answer_role


class Objectives(Bot):
    def on_hello(self, hello):
        if hello['civ'] != int(os.environ['LAB_SEAT']):
            raise ValueError('wrong scenario seat')
        self.targets = {name.casefold() for name in json.loads(os.environ['LAB_TARGETS'])}
        self.types = {t['id']: t for t in hello['unit_types']}
        self.width, self.height = hello['map']['width'], hello['map']['height']
        self.flat = hello['map'].get('flat', True)
        self.directions = hello.get('directions', [])
        self.held = set()

    def on_question(self, q):
        if q.get('ask') in (Ask.DECLARE_WAR, Ask.BREAK_CEASEFIRE, Ask.BREAK_PEACE, Ask.ATTACK_RECENT_ALLY):
            return answer_role(q, Role.DECLARE if q['ask'] == Ask.DECLARE_WAR else Role.BREAK)
        return {}

    def distance(self, origin, destination):
        dx = abs(origin[0] - destination[0])
        if not self.flat:
            dx = min(dx, self.width - dx)
        return (dx + abs(origin[1] - destination[1])) // 2

    def neighbors(self, x, y):
        for dx, dy in self.directions:
            nx, ny = x + dx, y + dy
            if not self.flat:
                nx %= self.width
            if 0 <= nx < self.width and 0 <= ny < self.height:
                yield nx, ny

    def on_turn(self, turn):
        held = {c['name'] for c in turn['cities'] if c['name'].casefold() in self.targets}
        if held != self.held:
            self.note('Controlled objectives: ' + (', '.join(sorted(held)) or 'none'))
            self.held = held
        targets = [c for c in turn['seen_cities'] if c['name'].casefold() in self.targets
                   and c['owner'] != self.hello['civ']]
        positions = [(c['x'], c['y']) for c in targets]
        visible = {(s[0], s[1]) for s in turn['squares']}
        enemies = {o['civ'] for o in turn['others'] if o['war']}
        threats = [(u['x'], u['y']) for u in turn['seen_units'] if u['owner'] in enemies]
        garrisons = defaultdict(list)
        for unit in turn['units']:
            if self.types[unit['type']]['domain'] == 0:
                garrisons[unit['x'], unit['y']].append(unit)
        guards = set()
        for city in turn['cities']:
            position = city['x'], city['y']
            threatened = any(self.distance(position, tile) <= 3 for tile in threats)
            desired = 2 if threatened and city['name'] in held else 1
            troops = sorted(garrisons[position], key=lambda u: (
                self.types[u['type']]['defense'] * u['hp'], -u['index']), reverse=True)
            for unit in troops[:desired]:
                guards.add(unit['index'])
                if unit['orders'] == -1 and unit['moves_left']:
                    self.act(Fortify(unit['index']))
            choices = [self.types[i] for i in city['can_build']['units']
                       if self.types[i]['domain'] == 0 and self.types[i]['attack'] > 0
                       and self.types[i]['role'] != 5]
            if choices and not city['shield_box']:
                strength = 'defense' if len(troops) < desired else 'attack'
                best = max(choices, key=lambda t: (
                    t[strength] * t['hp'] * t['firepower'] / max(1, t['cost']), t[strength]))
                if city['building'].get('unit_type') != best['id']:
                    self.act(BuildUnit(city['index'], best['id']))
        units = sorted(turn['units'], key=lambda u: (
            -self.types[u['type']]['attack'] * u['hp'], u['index']))
        for unit in units:
            kind = self.types[unit['type']]
            if unit['index'] in guards or kind['domain'] or not kind['attack'] or not unit['moves_left']:
                continue
            if unit['orders'] in (1, 2, 3) and targets:
                if not self.act(UnitOrder('wake', unit['index']))['ok']:
                    continue
            elif unit['orders'] != -1:
                continue
            pos = unit['x'], unit['y']
            if not targets:
                if self.targets - {name.casefold() for name in held}:
                    for tile in self.neighbors(*pos):
                        if tile not in visible and self.act(Move(unit['index'], tile))['ok']:
                            break
                continue
            index = min(range(len(targets)), key=lambda i: self.distance(pos, positions[i]))
            target, tile = targets[index], positions[index]
            order = Move if tile in self.neighbors(*pos) else Goto
            if self.act(order(unit['index'], tile))['ok']:
                self.note(f"Unit {unit['id']} ordered towards {target['name']}")


if __name__ == '__main__':
    Objectives().run()
