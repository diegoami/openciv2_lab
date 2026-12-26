"""Small prepared-save policy. Pursue named objectives only after discovery."""
import json
import os

from civ2bot import Ask, Bot, BuildUnit, Goto, Role, answer_role


class Objectives(Bot):
    def on_hello(self, hello):
        if hello['civ'] != int(os.environ['LAB_SEAT']):
            raise ValueError('wrong scenario seat')
        self.targets = {name.casefold() for name in json.loads(os.environ['LAB_TARGETS'])}
        self.types = {t['id']: t for t in hello['unit_types']}
        self.held = set()

    def on_question(self, q):
        if q.get('ask') in (Ask.DECLARE_WAR, Ask.BREAK_CEASEFIRE, Ask.BREAK_PEACE, Ask.ATTACK_RECENT_ALLY):
            return answer_role(q, Role.DECLARE if q['ask'] == Ask.DECLARE_WAR else Role.BREAK)
        return {}

    def on_turn(self, turn):
        held = {c['name'] for c in turn['cities'] if c['name'].casefold() in self.targets}
        if held != self.held:
            self.note('Controlled objectives: ' + (', '.join(sorted(held)) or 'none'))
            self.held = held
        targets = [c for c in turn['seen_cities'] if c['name'].casefold() in self.targets
                   and c['owner'] != self.hello['civ']]
        if not targets:
            return
        defenders = {(c['x'], c['y']) for c in turn['cities']}
        for city in turn['cities']:
            choices = [self.types[i] for i in city['can_build']['units']
                       if self.types[i]['domain'] == 0 and self.types[i]['attack'] > 0]
            if choices and not city['shield_box']:
                best = max(choices, key=lambda t: t['attack'] / max(1, t['cost']))
                if city['building'].get('unit_type') != best['id']:
                    self.act(BuildUnit(city['index'], best['id']))
        for unit in turn['units']:
            kind = self.types[unit['type']]
            if kind['domain'] or not kind['attack'] or unit['orders'] != -1 or not unit['moves_left']:
                continue
            pos = unit['x'], unit['y']
            if pos in defenders:
                defenders.remove(pos)
                continue
            target = min(targets, key=lambda t: abs(pos[0]-t['x']) + abs(pos[1]-t['y']))
            if self.act(Goto(unit['index'], (target['x'], target['y'])))['ok']:
                self.note(f"Unit {unit['id']} ordered towards {target['name']}")


if __name__ == '__main__':
    Objectives().run()
