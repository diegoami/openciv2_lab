# MGE experiment lab

This fork follows the C++ reconstruction. The baseline advances 8b446f5 to c43fdcb for upstream bot setup, player views, hot-seat fixes and isolated game folders. It leaves the separate ToTEngine research pin unchanged. See [the bot protocol](BOTS.md).

Build the native executable per the repository README. Use Python 3.11+ on Linux. For a replacement-data run build the optional HD pack and use an empty folder. Otherwise supply your own complete MGE installation including RULES.TXT, GAME.TXT and the original resources. Keep outputs outside the input tree.

```sh
python3 -m unittest discover -s tools/bots -p test_lab.py
python3 tools/build_hd_pack.py --local
mkdir -p /tmp/mge-input
python3 tools/bots/lab.py /tmp/mge-input /tmp/paired --workers 2 --seed 3 --strategy expand elephants
python3 tools/bots/lab.py /tmp/mge-input /tmp/serial --workers 1 --seed 3 --strategy expand elephants
python3 tools/bots/benchmark.py ../Civ2-clone_Lab/Core.Tests/TestFiles/test_classic.sav /tmp/prefix --seat 1
```

The default batch uses expand, elephants, turtle and space. Generated play uses conqueror's small world, three civilizations, villages only and level zero. The harness pins CIV2.DAT, dummy SDL, virtual time and seed. Each job has isolated play and verification folders. Only use trusted files. Restart the same command with unchanged inputs and one writer per output directory. Finished attempts including errors persist. Unfinished directories are retained for diagnosis. Timeout applies separately to play and verification. Inspect console.log for a bot exit, menu fallback or stalled prompt.

Replay feeds the recorded orders and answers to a fresh engine. It compares all game messages and requires one result and an end. This checks the player protocol. It cannot certify hidden state equality or original AI parity. A legacy won flag, a retirement or a deadline without a tier cannot qualify a win. The fastest verified wins by turn count appear first in results.json. Review the standalone index.html and live notes before manual publication. Keep the rest of the folder private.

## Scenarios

```sh
python3 tools/bots/lab.py "$MGE" /tmp/scenario --save start.sav --seat 1 --strategy objectives --target Rome
python3 tools/bots/lab.py "$MGE" /tmp/direct --scenario Custom/Example.scn --seat 3 --strategy objectives --target Rome
```

Prepare the first playable save interactively for the desired side. Use the same resources and check turn, overrides, event state and difficulty. With a save the seat argument asserts the saved civilization. With a scenario it selects a living civilization through the standard setup dialog. The other setup dialogs take defaults, including the scenario difficulty. The runner checks the actual seat in both cases. The native entry is `CIV2_START=scenario:3:Custom/Example.scn`. The policy pursues named cities after discovery and chooses land units from buildable types. Synthetic tests exercise both sides and exact boundaries. The restored-fixture runs below give separate evidence on captures, historical objectives and continuation.

Classic runs pin the startup INI so the herald warning cannot block the unattended game before the bot connects. The policy reserves a garrison, favors defense in uncovered cities and wakes spare fortified, sentried or fortifying attackers. The published-scenario layout shows only locations with observed changes in city control. The original terrain grid, raw scripted text and unstructured bot notes stay in the private run. The ordinary generated-world layout can show the player's observed terrain. Standalone HTML records build, input and policy hashes, seed, seat and result. The runner checks the transcript again after an order-only replay before writing a winning page.

## Original MGE installation results

OpenCiv2 `d37b83b`, binary `95a545a30d70`, with the original 5.4.0f Patch 3 resources. Each test used a writable run directory with the original resources exposed through the read-only search path. The resource tree digest was `64ad7778c11e` before and after the trials. The installed Windows executable could not reach an interactive start under Wine in this environment. These are replay-verified results in the lab engine.

| Workload | Seat and seeds | Observed result |
|---|---|---|
| Ordinary small game, Chieftain, elephants | Roman, 7, three runs | Conquest, AD 900, turn 246, score 998 in all three. Two concurrent repeats took 81.24–81.74 s to play, 59.69–60.08 s to verify and 1.12–1.24 s to export. The earlier heavily contended run took 237.11 s to play and 364.25 s overall. All three 37,432,484-byte transcripts matched. |
| Alexander, supplied scenario | Persian, 3, 7, 11 | Three decisive wins at turn 150. The designated Macedonian side held one objective point against thresholds 28 / 21 / 16 / 10. First policy revision, 15.91–30.35 s play and 14.49–43.64 s verification. Waking spare reserves also gave three decisive wins, with Macedonian points 5, 3 and 1. |
| American Civil War, supplied scenario | Confederate, 7 | Marginal victory at turn 84. The Union held 39 objective points against thresholds 53 / 46 / 40 / 33. Confederate score 830. A scripted dispatch matched the installed event at turn 28. The reserve-waking run with the same seed drew. |
| WWII, original campaign | Axis, 3, 7, 11 | Four verified losses across the two policy variants. Seed 7 captured Paris and later lost it in the first baseline. Three Allied seeds drew under each of two variants. One French seed drew. The Soviet seat stalled before the first turn view. |
| Rome, original campaign | Seat 7, 7 | Captured and lost Massilia, then eliminated at turn 99. Four runs for seat 1 timed out before the transcript opened. |
| Alexander, American Civil War and Napoleon, designated sides | Seats 1, 5 and 3, respectively, seed 7 | Three verified losses. Macedon captured Sardis. Napoleon captured Munich twice. |

The first Alexander and Civil War wins were deadline results that came from the designated side missing its threshold. Neither winning transcript showed the player taking an enemy city. The WWII and Rome captures came from separate runs. WWII turns reported all 9,000 tiles as known to the selected player because of the fixture's starting state as read by this engine. Original-executable visibility remains open.

In a separate WWII resume probe the bot saved on turn 4 and started a fresh process from that save. At the first turn observation both had 23 player cities, 133 player units and 9,000 known tiles. The first difference was a regenerated protocol unit ID on slot 14. Gameplay observations diverged on turn 5. Continuing the saved game works through turn 7, with exact trajectory parity still open.

The shared MGE version-44 save, seat 1, seed 7 and original resource tree produced the same 243,294-byte prefix across three 100-transition runs. Wall time was 5.50–5.66 s under concurrent load. Use `benchmark.py --files "$CIVMGE_HOME"` to reproduce this variant. The prefix digest was `fcd879193a48bf0cbec309cc7651aa6043df2ceaf5fbf96df34968493aa6b239`.

## Native Test of Time feasibility

Inspect the little-endian word at byte 10. The shared MGE test save is 44 and the bundled WWII, Rome and Alexander scenarios use 39. In `src/auto/game_save.cpp`, `save_load_gpk` starts the MGE payload at byte 12. The version-44 map starts at byte 13702 and the writer emits 0x2c. `Original/Ph_Auto2.SAV` and `FallRome/ROMFALL.scn` are 0x32, and `Scenario/china/deiQin.sav` is 0x33. The independent ToTEngine decoder in `crates/tot-kit/src/sav.rs` identifies the transport table at byte 12, menu data at 652, game data at 668 and a map offset of 29900 plus 14 bytes per transporter. The first incompatible block precedes any tile. The current lab has no native ToT runner.

A single-map pilot needs edition-specific rules, record sizes, unit and city identity, event state, scoring and save round trips. Budget 20–40 person-days. Multi-map work adds map identity to tile_at in src/auto/map.cpp, pathfinding, AI targets, unit stacks, fog and the x/y-only bot and replay interfaces. Budget another 40–90 days including transporter and passenger tests. Allow at least 30–80 more for selected ToTPP callbacks, event persistence and scripted endings. These are uncertain planning ranges for pilots. Changes to shared coordinates and save offsets risk every ordinary MGE replay. Keep the editions separate and use ToTEngine for native tests.

## Local evidence

With the replacement HD pack, Linux on shared AMD EPYC 9V74, binary 9647214bca98 and data a09095140e9c, the fixed-prefix command above produced identical 247,049-byte logs on three fresh runs. Seed 7, seat 1, saved difficulty, first city then hold. Play from turn 1 through the start of 101 took 6.48–6.98 seconds including startup and logging under load. One city and eight units belonged to the player at the cap. Prefix digest 00f0e060905bb18064aa7c9e61c11baf64680936ce40f9140c5fa5182c196acb. See diegoami/totengine#860 for comparison limits.

A synthetic two-turn deadline from a generated autosave at turn 90 first ran past the result because there was no keep-playing prompt. With the bot exit fix, binary 247a57d18507 reported decisive defeat on turn 92 with zero points, exited and reproduced the result in a fresh process. To repeat with a local ordinary autosave from the replacement-data game, run the following command. The regression changes a temporary copy only. Its fabricated deadline is excluded from gameplay statistics.

```sh
python3 tests/lab_deadline.py /path/to/Ca_Auto.SAV
```

## Full runs

These examples use Chieftain and replacement data on the same host as the prefix test. Play includes engine startup, bot decisions and recording. Total adds verification and HTML rendering for wins. Other builds and runs shared the CPUs. A fast seed is a selected example and conveys no win rate.

| Policy | Seed | Result | Play | Total | Transcript |
|---|---|---|---|---|---|
| elephants | 7 | Roman conquest, 640 AD, turn 233, score 1019 | 253 s | 408 s | 29,377,894 bytes |
| expand | 3 | Roman conquest, 1360 AD, turn 287, score 932 | 450 s | 569 s | 57,059,069 bytes |
| elephants | 3 | Roman conquest, 1665 AD, turn 334, score 857 | 578 s | 743 s | 73,783,096 bytes |
| elephants | 1 | timeout after 750 s under load | incomplete | 750 s | excluded |
| space | 7 | Rival spaceship, 1988, turn 539, score 195 | 131 s | 203 s | 24,239,505 bytes |

All four completed games reproduced the observed game including the final result with the original policy disconnected. The first row has SHA-256 d2a266c931fa4123aebf08c4b2beef0e3bdda1562505e3bf9a820af141266634. Replay shows government and city milestones as review notes and labels live notes separately. In src/game/bot.cpp, put_square checks tile visibility and remembered improvements. put_seen_units also checks the unit visibility bit. The replay map uses these observations. This does not certify every possible scenario script or information leak.

```sh
python3 tools/bots/lab.py /tmp/mge-input /tmp/rush --strategy elephants --seed 1 7 --workers 2
python3 tools/bots/lab.py /tmp/mge-input /tmp/space --strategy space --seed 7
```

Seed 3 is a useful paired comparison. The rush captured Delhi on turn 141, 64 turns earlier than expansion. Expansion eliminated its last opponent 47 turns earlier. The two-worker run completed both games and verified both in about 743 seconds. A separate single-worker expansion attempt reproduced the 57,059,069-byte transcript exactly, including all observations, actions and final score, in 440 seconds plus 116 seconds to verify and render. The benchmarks overlapped each other and builds. They measure feasibility under contention.

The paired strategies received identical first turn observations on seeds 3 and 7. The seed 3 rush also produced a byte-identical repeat. The seed 1 timeout is counted in the five unique attempts. There is no estimate of the probability of winning from this sample.

The direct SCN regression uses binary 5c33d4139fef. It adds a temporary event file and tests a save and the standard scenario dialog. Starting at turn 90, seats 1 and 3 each received the event once on turn 91. On turn 92 the designated side lost decisively and the opposing seat won decisively. Both replays verified. No objective changed hands in this test. A real historical run still needs a capture and comparison with the original game.

The same regression also passed with test_classic.sav, seats 1 and 2, turn 3 deadline. The final scenario-enabled build reproduced the ordinary seed 7 prefix digest in 6.30 seconds. The full ordinary runs used the earlier binary recorded above.

The second single-worker game, elephants on seed 3, took 345 seconds to play and 454 seconds including replay and export. The serial pair took 1,010 seconds versus 743 seconds with two workers, about 1.36 times the throughput in this measurement. Different background loads make that ratio unsuitable as a scaling guarantee.
