import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import lab


class LabTests(unittest.TestCase):
    def test_replay(self):
        session = ['{"from":"bot","message":{"action":"end_turn"}}',
                   '{"from":"game","message":{"type":"game_over"}}',
                   '{"from":"game","message":{"type":"end"}}']
        messages = '{"type":"game_over"}\n{"type":"end"}\n'
        out = io.StringIO()
        lab.playback(session, io.StringIO(messages), out)
        self.assertEqual(json.loads(out.getvalue()), {'action':'end_turn'})
        with self.assertRaisesRegex(ValueError, 'line 2'):
            lab.playback(session, io.StringIO('{}\n'), out)
        with self.assertRaisesRegex(ValueError, 'incomplete'):
            lab.playback(session[:-1], io.StringIO(messages), out)

    def test_results(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / 'record'
            for reason, outcome in [('retired','unknown'),('deadline','unknown'),
                                    ('spaceship','win'),('conquest','win'),
                                    ('defeat','loss'),('lost','loss')]:
                result = dict(type='game_over', reason=reason, won=True)
                if reason not in ('retired','deadline'):
                    result.update(outcome=outcome)
                messages = [dict(type='hello', civ=2),dict(type='turn'),result,dict(type='end')]
                path.write_text(''.join(json.dumps({'from':'game','message':m})+'\n' for m in messages))
                self.assertEqual(lab.classify(path, 2)['outcome'], outcome)
                with self.assertRaises(ValueError):
                    lab.classify(path, 1)

    def test_parallel_resume(self):
        # A tiny protocol peer drives the real objective bot and verifier without game assets.
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            files = root/'inputs'
            files.mkdir()
            for f in ('game.txt','rules.txt','test.sav'):
                (files/f).touch()
            engine = root/'peer'
            engine.write_text("""#!/usr/bin/env python3
import subprocess,os,json
p=subprocess.Popen(os.environ['CIV2_BOT'],shell=True,stdin=-1,stdout=-1,text=True)
def send(kind,**data):
    print(json.dumps(dict(type=kind,**data)),file=p.stdin,flush=True)
send('hello',civ=1,version=2,unit_types=[],map=dict(width=10,height=10),governments=[],advances=[],terrain=[])
send('turn',turn=1,year=1,units=[],cities=[],others=[],seen_cities=[],seen_units=[],squares=[],
     civ=dict(gold=0,government=0,tax=0,science=0,luxury=0,advances=[],researching=-1))
assert json.loads(p.stdout.readline())['action']=='end_turn'
send('result',ok=True)
send('game_over',reason='conquest',outcome='win',won=True,score=10,year=1,turn=1)
send('end')
p.stdin.close()
raise SystemExit(p.wait())
""")
            engine.chmod(0o700)
            args = [sys.executable, lab.__file__, files, root/'out','--exe',engine,
                    '--strategy','objectives','--seat','1','--save','test.sav','--target','Home',
                    '--seed','2','3','--workers','2','--timeout','10']
            subprocess.run(args, check=True)
            data = (root/'out/results.json').read_text()
            self.assertEqual(len(json.loads(data)['wins']), 2)
            subprocess.run(args, check=True)
            self.assertEqual(data, (root/'out/results.json').read_text())
            self.assertTrue((root/'out/objectives-2/index.html').exists())
            failed = args.copy()
            failed[3] = root/'bad-seat'
            failed[failed.index('--seat')+1] = '2'
            self.assertNotEqual(subprocess.run(failed, capture_output=True).returncode, 0)
            bad = json.loads((root/'bad-seat/results.json').read_text())
            self.assertFalse(bad['wins'])
            self.assertEqual([r['status'] for r in bad['attempts']], ['error', 'error'])
            (files/'rules.txt').write_text('changed')
            self.assertNotEqual(subprocess.run(args, capture_output=True).returncode, 0)

    def test_native_result_boundaries(self):
        # Exercise the actual scoring and protocol fragments with small synthetic inputs.
        score = (lab.ROOT/'src/auto/civ.cpp').read_text()
        score = score[score.index('    civ_score.objective_outcome = 2;'):]
        score = score[:score.index('    outcome = civ_score.objective_outcome;')]
        bot = (lab.ROOT/'src/game/bot.cpp').read_text()
        bot = bot[bot.index('    // Retirement also sets GAME_WON.'):]
        bot = bot[:bot.index('    send(o);')]
        source = r'''
#include <cstdio>
#include <cstring>
#include <string>
struct { int game_flags=1, turn=100, year=2000; } game;
struct { int max_turns=100, flags[1]={2}, objective_civ=1, victory_thresholds[1]={8},
    marginal_victory_score=6, marginal_defeat_score=4, decisive_defeat_score=2; } scenario;
struct { int objective_outcome, objective_civ_value, civ_objective_value; } civ_score;
const int GAME_SCENARIO=1;
int civ_calc_score(int) {
''' + score + r'''
return 42;
}
template<class... A> void put(std::string &o, const char* fmt, A... args) {
    char buf[1024]; snprintf(buf,sizeof buf,fmt,args...); o+=buf;
}
int main() {
    const char* kinds[]={"","spaceship","lost","conquest","defeat","retired"};
    for (int reason=0; reason<=5; ++reason)
    for (int civ=1; civ<=2; ++civ)
    for (int points=0; points<=9; ++points) {
        std::string o;
        game.turn = points ? 100 : 99;
        civ_score.objective_civ_value=points;
''' + bot + r'''
        puts(o.c_str());
    }
}'''
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d)/'check'
            subprocess.run(['c++','-std=c++17','-x','c++','-','-o',exe], input=source, text=True, check=True)
            rows = subprocess.check_output([exe], text=True).splitlines()
        self.assertEqual(len(rows),120)
        for i, line in enumerate(rows):
            reason, r = divmod(i,20)
            opp, value = divmod(r,10)
            msg = json.loads(line)
            expected = ['unknown','win','loss','win','loss','unknown'][reason]
            if reason == 5 and value:
                tier = [4,4,4,3,3,2,1,1,0,0][value]
                expected = ['win','win','draw','loss','loss'][4-tier if opp else tier]
                self.assertEqual(msg['reason'], 'deadline')
            self.assertEqual(msg['outcome'],expected)
            self.assertEqual(msg['won'],expected == 'win')
