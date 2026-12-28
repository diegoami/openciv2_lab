# Recorded games: MGE's own AI on Test of Time scenarios

Whole games of the OpenCiv2 lab, the computer in every seat and nobody looking: seeds 1 to 24 of five scenarios (the portable build,
four at once on four cores). Names and numbers only. They say how the AI of Civilization II Multiplayer Gold, as this lab
reconstructs it, plays these boards; not how the original Test of Time does, with which nothing was compared.

**Use these five files:** `roman-civil-wars-3`, `constantine-3`, `fall-of-rome-2`, `bronze-age-1200-bc-2`, `hannibal-2`. The others are
kept beside them and are superseded:

* **Without a number,** commit `46c94e2`: took ToTPP's `CityPopulationLossAttack` and `...Capture` for a number of citizens; they are
  1 none, 2 never the last one. Bronze Age and Constantine also played without ToTPP's rows on railroads, rivers, caravans, Leonardo's
  Workshop and the size of the computer's armies. (The Roman Civil Wars, without rows of ToTPP's, are the same games as their `-2`.)
* **`roman-civil-wars-2` and `constantine-2`,** commit `4fa35f7`: a square with an airbase yielded what a city's does, as in Multiplayer
  Gold and not in Test of Time. All 24 games of both changed; 6,079 squares of the Roman Civil Wars have an airbase, 29 of Constantine.
  The other three scenarios have none: played again with `00c9847`, all 72 games were the same, so their `-2` files stand.

| File | Scenario (Test of Time installation) | Difficulty | Whose objectives decide | Verdicts of 24: decisive victory, marginal victory, draw, marginal defeat, decisive defeat | in the older files |
| --- | --- | --- | --- | --- | --- |
| `fall-of-rome-2.jsonl` | `FallRome/ROMFALL.scn` | 5 | West Romans | 0, 1, 5, 4, 14 | 0, 0, 8, 6, 10 |
| `bronze-age-1200-bc-2.jsonl` | `Scenario/ToT_AE-1200BC/ae-1200b.scn` | 5 | each civ's own | nobody wins; the Assyrians draw 4 times, the Egyptians 5 times | nobody wins, one draw |
| `constantine-3.jsonl` | `Scenario/ToT_Constantine/Const.scn` | 3 | Western Dyarchy | 0, 22, 2, 0, 0 | `-2`: 0, 22, 1, 1, 0; first: 0, 19, 4, 1, 0 |
| `hannibal-2.jsonl` | `Scenario/Hannibal/Hannibal.scn` | 4 | Carthaginians | 0, 0, 0, 21, 3 | 0, 0, 0, 18, 6 |
| `roman-civil-wars-3.jsonl` | `Scenario/Roman Civil Wars/RomCivWars.SCN` | 5 | each civ's own | nobody wins; the Roman Senate draws all 24, the Parthians 2 | the Senate 24, the Parthians 6 |

24 games are few: a difference of two or three verdicts between two such rows may be chance.

Every game reached the scenario's last turn. Difficulty: 0 Chieftain to 5 Deity.

## One of them again

```sh
tools/tot/play.sh --seed 7 FallRome/ROMFALL.scn
tools/tot/play.sh --seed 1 ToT_Constantine/Const.scn              # a victory of the Western Dyarchy
tools/tot/play.sh --seed 1 Hannibal/Hannibal.scn
tools/tot/play.sh --seed 1 ToT_AE-1200BC/ae-1200b.scn
tools/tot/play.sh --seed 1 "Roman Civil Wars/RomCivWars.SCN"
```

The game shown in a window in real time is the recorded one. Tried with the older set: Fall of Rome seed 7, Constantine seed 1 and Roman Civil Wars seed 1 were
played through this script at the highest speed and ended on the same whole board as the blind games. It needs the same commit, the
same scenario files and Multiplayer Gold's files; with another commit a seed can be another game.

## A line

* Lists have eight places: 0 the barbarians, 1 to 7 the civs by their number in the file; `names` are the file's, also of seats nobody holds.
* `start`, `end`: objective points as the game counts them, an ordinary objective 1, a major one (ToTPP's city flag) 3. The Roman Civil
  Wars count each wonder as 1 more, because the scenario says so. `start_cities`, `end_cities`: cities.
* `protagonist`: the civ whose objectives decide; 0: each civ is judged by its own.
* `verdict`: 0 decisive victory, 1 marginal victory, 2 draw, 3 marginal defeat, 4 decisive defeat, null for the barbarians and empty seats.
  By `limits` as the game compares: at least the first, at least the second, at most the fourth, at most the third, else a draw. Where
  there is a protagonist, the game gives **every other civ the mirror image** of its verdict: a "victory" of theirs means only that
  the protagonist lost, allies of the protagonist included.
* `rounds`: the turn it ended on; `deadline`: the scenario's last turn if it was reached, else null.
* `gaps`: words of the events file met in that game that the lab does not know. `rules_left_out`: rows of ToTPP's `@COSMIC2` it does not
  follow. `seconds`: on this machine.

Points, cities, verdict and turn were checked against what the game itself writes in its log, in every game.

## What is not played

In the five files to use every trigger, action and row of `@COSMIC2` met is one the lab follows. That does not make the games the
original's: ToT's pollution rule and several fields of `@UNITS_ADVANCED` are left out in all five ([TOT.md](../TOT.md), Stage 4).

Made with `tools/tot/record_games.py`.
