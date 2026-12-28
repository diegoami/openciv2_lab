# Test of Time scenarios in the lab

## Try it

On Ubuntu in WSL 2 (Windows 11, or Windows 10 with the Store's WSL: the window needs WSLg; `echo $DISPLAY` must say
something). Nothing is written into your game folders: the game runs in a copy, `~/civ2-tot`.

1. What the build needs:

   ```sh
   sudo apt update && sudo apt install -y git make gcc curl python3 libsdl2-dev
   ```

2. The code and the program (about a minute, and some 120 MB of tools from GitHub the first time):

   ```sh
   git clone -b claude/tot-support https://github.com/diegoami/openciv2_lab ~/openciv2_lab
   cd ~/openciv2_lab
   make build HD_ART= OWN_ASSETS=
   ```

3. Your folders. `CIVTOT_HOME` is Test of Time, with `FallRome` in it. `CIVMGE_HOME` is an installed Multiplayer Gold
   (`RULES.TXT`, `TERRAIN1.GIF`, `Tiles.dll`, `GAME.TXT` in it), for its windows, texts and palette; one on the Windows side is
   `/mnt/c/...`. Without one see below.

   ```sh
   export CIVTOT_HOME=/home/diego/totengine-private/CIVTOT
   export CIVMGE_HOME=/path/to/your/MGE
   ```

4. Watch the Fall of Rome play itself:

   ```sh
   tools/tot/play.sh
   ```

   Space stops and goes on, N plays one turn, 1 to 4 are slow, normal, fast and fastest. Game > Quit leaves.

Others: `tools/tot/play.sh ToT_AE-1200BC/ae-1200b.scn`, `tools/tot/play.sh ToT_Constantine/Const.scn` (looked for in
`CIVTOT_HOME` and its `Scenario`). To play a civilization yourself: `tools/tot/play.sh --play`, then Begin Scenario, the folder
`FallRome`, `ROMFALL.scn`. To begin afresh, delete `~/civ2-tot`.

The script says first which pictures it uses. Both variables can stand in `~/.bashrc`. If `~/civ2-tot` was made before `CIVMGE_HOME`
was set, it is made anew with Multiplayer Gold's files, and the old folder stays as `~/civ2-tot.old` with its saved games.

One game again, by its seed: `tools/tot/play.sh --seed 7 FallRome/ROMFALL.scn` (recorded games: [tot-games](tot-games/README.md)).

**Without Multiplayer Gold:** it works too, with OpenCiv2's own pictures and texts for the windows (the scenario's own for
the map). Leave `CIVMGE_HOME` unset and make the art once, before step 4 (some two minutes and 1.2 GB in `~/.cache/openciv2`):

```sh
sudo apt install -y webp python3-pil python3-numpy
make hd-art
```

If that stops at `could not fetch ... from promisor remote`, fetch the art whole and repeat it:

```sh
git --git-dir ~/.cache/openciv2/openciv2-assets.git fetch --refetch --no-filter --depth 1 \
    https://github.com/openciv2/openciv2-assets c6ed7a0cc00fea08ea174d0848c2d3e508916596
make hd-art
```

The Test of Time folder itself cannot stand in for it: started in it the program stops with an error.

*Tested* from a fresh clone in an empty folder on Ubuntu 24.04: steps 2 to 4 with an MGE folder and without one, the second
scenario, on a virtual display. A plain `make build` stops at once unless Docker runs or `cwebp` is installed (it makes the HD art
first), hence `HD_ART=`. *Not tested*: WSL itself, sound, the package list on a system without anything, and `hd-art` with
Ubuntu's own Pillow (here it was 13.0.0). Here `hd-art` needed the second fetch.

Goal: this lab copy opens, shows and plays one-map scenarios of Civilization II: Test of Time (ToT), first the Fall
of Rome, with the computer in every seat. The Multiplayer Gold game (MGE) stays byte for byte what it is.
Knowledge of the formats comes from [ToTEngine](https://github.com/diegoami/totengine) (MIT, same owner). No game file is
in this repository, and the original program was not run for anything below.

## What was there (stage 1, measured)

* `save_read_game` (`src/game/retvals.cpp`) stops at the version word: anything above `0x2c` is answered with
  `LOADNEWSAVE`. ToT files say `0x32` (ToTPP: `0x33`). Without that check the game record would already be read from the
  wrong place: ToT has its 640 bytes of transport settings at byte 12.
* Installed one-map scenarios and what they need of MGE's tables:

| Scenario | Map (limit 32,767 squares) | Units (2,048) | Cities (256) | Highest unit type (61) | Highest region (63) |
| --- | --- | --- | --- | --- | --- |
| Fall of Rome | 9,000 | 710 | 146 | 61 | 47 |
| Bronze Age 1200 BC | 9,976 | 453 | 131 | 59 | 45 |
| Hannibal | 9,000 | 478 | 102 | 61 | 46 |
| Constantine | 7,500 | 680 | 86 | 60 | 47 |
| Roman Civil Wars | 9,100 | 618 | 159 | **62** | 24 |
| Midgard (4 maps) | 9,943 a map | 75 | 8 | **79** | **255** |
| Warring States (2 maps, `0x33`) | 28,000 | 1,441 | 120 | **188** | **83** |

* The events of the Fall of Rome (64) use only triggers and actions that MGE's machine has.
* The road multiplier is a rule of MGE already (`cosmic.road_move_mult`, 70 places in 17 files). ToTPP's four separate
  multipliers need another cost for road, rail, river and alpine steps in three places only.
* The sheets have nearly the same grid: cities the same, units in cells of 65 x 65 instead of 65 x 49, terrain with three
  pictures of a kind instead of two. They are 24-bit BMP, the game draws in 8 bits.

## The way taken

**The file is converted in memory into the form `0x2c` when it is opened**, and the game's own loader reads the result. The
first four scenarios fit MGE's tables as they are, so no record grows and no index changes meaning in the 846 uses of
`unit_types[]`, the 464 of the improvement numbers or the save format. Native ToT records would touch every one of them and
every ordinary replay. The price: 80 unit types, more than 64 regions and several maps need wider tables, later.

What changes, by file:

| Where | What |
| --- | --- |
| `src/game/tot.cpp` (new) | the converter, the switch, ToT's own rules, the sheets |
| `src/game/retvals.cpp` | one call, where the version is read |
| `src/auto/civ.cpp` | the improvement and the order that MGE does not have are skipped; `@COSMIC2`, `@UNITS_ADVANCED` |
| `src/auto/graphics.cpp` | the sheets' cells |
| `src/auto/unit_move.cpp`, `map.cpp` | step costs |
| `src/auto/game_events.cpp` | what a ToT event says more than an MGE one |

The switch is `tot_active`: set when the file opened is a ToT file, or lies in a folder whose `Rules.txt` has a section only
ToT has. Everything else is behind it.

## How MGE is kept the same

There is no Docker and no recording of the original here, so three things are run before and after:

* `make test` with a stand-in for `tools/dk`: 11,095 recorded calls and all source probes.
* All 44 scripts of `harness/scripts` on the untouched build of `4a0a270` and on the new one, compared by every screenshot,
  the `rand()` trace and the sound log. Two runs of the old build agree in all 44 (733 screenshots, 107,825 lines of trace).
  `actions` and `conquest` end in a crash in both: they name units and cities of a save that is not installed here.
* The fixed prefix of `LAB.md` with the original resources: three runs give its digest `fcd87919...`, 243,294 bytes.
* Not run: `native-suite` (needs the original's recordings) and the browser tests.

## Stage 2: the file opens

`tot_open_save` (`src/game/tot.cpp`) converts `0x31`, `0x32` and `0x33` files with one map. `tools/tot/compare_load.py` loads a
file in the real game and compares what stands in its memory with ToTEngine's own reader: every unit, city, civ, square,
region, wonder and scenario parameter, line by line.

* Same: `ROMFALL.scn` (710 units, 146 cities, 9,000 squares, 9,933 lines), its seven variants, eight saves played on from it,
  `ae-1200b.scn` and its autosave, `Const.scn`, `Original/*.SAV`, `Hannibal.scn` and its three saves,
  `RomCivWars.SCN`.
* Refused, with the reason in the log: Midgard and Warring States (units or cities on more than one map).
* Left out of the comparison on purpose, on both sides: bit `0x10` of a unit's owner (ToT marks some leaders with it, MGE has
  no place for it) and the "cheated" flag, which MGE's loader clears in every scenario. Building 35 (Transporter) is dropped.
* A saved game of ToT's own (`EVNT`): which events have happened, the halves of `@AND` met, the flags and Negotiator's clauses are
  taken from the file, if its events are those of `Events.txt` in number and kind of trigger; else they begin anew, and the log says so.
  Events that wait for their `Delay` are not in the file: in the 19 installed saves with events it ends with their texts. Of those, the
  Bronze Age's and one of the Fall of Rome were opened and resumed; `Ha_Auto2.SAV` belongs to another version of Hannibal's `Events.txt`;
  Midgard's and Fantasy's have several maps.

## Stage 3: it looks right

`tot_load_sheet` (`src/game/tot_sheets.cpp`) lays the scenario's `Terrain1`, `Terrain2`, `Cities`, `Icons`, `People` and
`Units.bmp` over MGE's own sheets, in the numbers of MGE's palette; the game then cuts its sprites as always. Hidden are the
colours ToT leaves out (magenta, its dull purple, a cell's first pixel, compared in 15 bits). Units are 64 x 64, so the map
draws and redraws half a square higher (`tot.tall_units`). The civs' colours are the dots over the flags in `Cities.bmp`.
Looked at in our own screenshots: map at two zooms, city window, build list, Civilopedia's units, advisors.

**True colours.** The game's own surfaces have 256 colours, and of MGE's palette 192 are for such pictures: deserts came out pink. The
project has planes in true colour beside those surfaces, for sharp text and its HD art (`src/platform/hd.h`). A ToT sheet is laid
into both: the nearest numbers into the surface, its own colours onto the plane (`hd_true_pixels`), and the sprites cut from it are
drawn from there. The planes are switched on when the first ToT sheet is loaded, if they were not; a replay, a unit test and a game
nobody looks at do without. It works with sharp text at two pixels per pixel and with the HD art switched on, too. MGE's own
pictures are never given true pixels: its 44 replays are the same, also with the planes on (`CIV2_TEST_SHARP=2`, 1,466 pictures).
Still in MGE's 192 colours: the civs' colours of names and of shields, and what is MGE's own.

Not ToT's: one picture of each ground instead of three; window textures, the caption buttons, the shield, `City.bmp`,
`Improvements.bmp`, and HD graphics.

## Stage 4: it plays

`tot_load_rules` (`src/game/tot_rules.cpp`) reads what only a ToT `Rules.txt` has; `rules_load` sets the switch.

| Rule | What was done | How well it is known |
| --- | --- | --- |
| Building 35, order 11 ("Transporter") | skipped, so that the later ones keep MGE's numbers | ToTEngine, `item-numbering` |
| `@UNITS_ADVANCED` A, who may build | asked where MGE asks whether a civ can build a unit, and for upgrades | the file's own comment; ToTEngine |
| `@TERRAIN`, last column "yes" | closed to all that do not fly (but field G `0x10`), also to path finding | the step: ToTEngine, native; path finding: our choice |
| `RoadMultiplier` and the three others (ToTPP): `Name, 1, N`, and with `MovementMultipliers` also `Name, N` for railroads and rivers | N steps to a move, 0: the ground's own cost; a move is the least number of parts all of them divide, 15 in the Fall of Rome | read in the installed ToTPP (`0x10018290`); 15 also in saved games |
| `FortifyDefense`, `FortressDefense`, `CityWallsDefense`, `CoastalFortressDefense`, `SAMDefense`, `SDIDefense`, `AegisVS...` (ToTPP) | in halves of the defender's strength, MGE's 3, 4, 6, 4, 4, 4, 6 and 10 if not said. A 1 or 2 is less than it seems: `FortifyDefense, 1` halves the strength (Korea) | read in ToTPP (`0x10004dd9`), in the places of `0x53f78c` to `0x5419eb` it patches |
| `TerrainDefenseForAir`, `...ForSea` 0 (ToTPP) | a plane, a ship defends as on open ground without a river | read in ToTPP (`0x10004f23`) |
| `ImpassableAir` 1 (ToTPP) | closed ground is closed to planes too | read in ToTPP (`0x10005d53`) |
| `@CIVILIZE2`, `@LEADERS2`, EnableTechnology | what a leader may do with a group of advances: 1 not studied or found in a hut; 2 nor traded, stolen or taken with a city (asked of both civs) | the two questions: ToTEngine, native. Where they are asked: the places in MGE that match the original's callers. A file's own states (168 bytes behind the civs, from version 0x32 on) go before `Rules.txt`: the original's loader, `0x4614e7`; in 9 files they are those of `Rules.txt`, in 9 others not |
| An airbase (`0x42`) and a transporter (`0x82`) have the city's bit and are no city (`tot_square`): for roads, for what a square yields, for the settlers' choice to irrigate or mine, for whose city a square is, and for the roads drawn. MGE takes the bit as it is, and keeps that | done | read in the original (`0x54e9ab`, `0x4c22a7`, `0x517f1a`, `0x518164`, `0x570473`, `0x465cd6`: `& 0xc2 == 2`); roads and yields also native, by ToTEngine |
| `NoStackKills` (ToTPP) | a beaten defender dies alone | the name, and ToTEngine's reading of the installed patch |
| `CityPopulationLossAttack`, `...Capture` (ToTPP), when a city without walls loses a defender, and when it is taken | 0, or no row: a citizen, as in MGE; 1: none; 2: one, but not the last. **Until commit 15b7812 this was a wrong guess from the name:** so many citizens | read in ToTPP (`0x10003e5b`) |
| `TradeGoldMultiplier`, `TradeScienceMultiplier` (ToTPP) | percent of what a caravan brings | read in ToTPP (`0x1001dd57`) |
| `LWPreserveVeterancy` (ToTPP) | Leonardo's Workshop leaves veterans what they are | read in ToTPP (`0x10013e36`) |
| `ProductionCarryOver` (ToTPP) | the shields left when something is built stay; with three numbers only the first is read here | read in ToTPP (`0x10016a4b`) |
| `AICapitalizationLimit`, `BarbOffensiveUnitLimit` (ToTPP) | the computer's civs build no more units above so many military ones (MGE: 512); barbarians' cities above so many on a continent (MGE: 16); -1, no limit, is not read | read in ToTPP (`0x100022ec`, `0x100022f3`) |
| Major objectives, city flag `0x10000000` (ToTPP) | count three | 35 of 100 at the opening, as on the native panel in ToTEngine's lab report |
| Events | an engine of its own, below | ToTEngine, most of it native |
| More than 62 unit types, up to ToT's 80 | below | ToTEngine: ToT reads 80 rows |
| ToTPP's 12 to 16 grounds: `NumberOfTerrainTypes`, or 48 rows in `@TERRAIN`, `Terrain1` with sixteen rows, `@OVERLAYS` | `tot.grounds`; a table of 48 records in place of MGE's 33, which stays where it is; abbreviations `Bbb` to `Fff` for the five | ToTEngine, read in ToTPP (`row9-pictures.md`) |

Not done: ToT's pollution rule (W05), fields B, C, E and F of `@UNITS_ADVANCED`, `UnitShieldColor`,
`PlayableTribes`, `NoIncrementalRushBuy` (what a person may do in the city window), `@SOUNDS`, the seven further score rows of `@COSMIC`. Types with a fourth domain (Theodosian Walls) are
treated as neither land, air nor sea.

`CIV2_WATCH=exit` plays a game with the computer in every seat and leaves at its end; `tools/tot/check_game.py` looks at the
board it ends with. `ROMFALL.scn`, 111 turns, about eight seconds each:

| Seed | Objectives of West Rome | Verdict | ToTEngine's bot, same seed |
| --- | --- | --- | --- |
| 7 | 32 of 96 | draw | 13 of 86, decisive defeat |
| 1 | 20 of 97 | decisive defeat | 16 of 87, decisive defeat |
| 23 | 33 of 97 | draw | 8 of 83, decisive defeat |

The same seed gives the same game (whole board and log). No unit stands on closed ground, no stack is broken, and no city
completed a unit its civ may not build: in seed 7 all 78 such units came from events or from partisans. These games say how
the original's MGE rules and AI play this board in the lab; they say nothing about the original Test of Time.

A scenario begins with the events of its first turn, as from the menu (ToTEngine: `scenario-opening`). Until the event engine
came, `--load` left them out, and until commit 4fa35f7 the citizens lost were counted wrongly, so earlier reports have other
numbers.

### The event language

`src/game/tot_events.cpp` reads and runs the events of every ToT game; MGE's machine stays as it is and does the actions both
games have. With the same first turn, the Fall of Rome ended on the same whole board under both machines (seeds 7 and 1).

* **Triggers:** UnitKilled (`Defender Only`), CityTaken, Turn (`Every`, `Continuous`, the catching up at turns 22 and 42),
  TurnInterval, RandomTurn, ReceivedTechnology (`FutureTech`), CheckFlag, Negotiation (names and masks), NoSchism, ScenarioLoaded,
  BribeUnit, CityProduction, CityDestroyed; `@AND`, `@INITFLAG`, ANYBODY, ANYUNIT, ANYCITY, SOMEBODY, EVERYBODY.
* **Actions:** all of MGE's, CreateUnit with `Count`, `Randomize` and `InCapital`, ChangeTerrain with `ExceptionMask`,
  TakeTechnology (`Collapse`), EnableTechnology, Flag (`Continuous`), Negotiator, BestowImprovement, ModifyReputation, EndGame; `Delay`, `DelayPerFlag`,
  `JustOnce`; `No Broadcast`.
* **From Macro.txt only,** not looked up in the original: `DelayPerFlag`, CheckFlag's `technology`.
* **Not done,** and said once in the log: AlphaCentauriArrival, Transport,
  EndGameOverride, videos; `Map=` other than 0. EndGame shows the end windows whatever `endscreens` says.
* A saved game keeps what has happened, flags, delays, clauses and the states of the advances behind MGE's own part (`TOT2`; `TOT1`,
  without the last, is still read); the events come from the scenario's file again.
* The watcher is told a `No Broadcast` text once, not every turn.

`tools/tot/check_events.py` plays a file of its own with twenty-two checks of these words, all met. BribeUnit, CityProduction,
CityDestroyed, Negotiator, MoveUnit and `InCapital` are not among them; Negotiator and `InCapital` stand in the Roman Civil Wars.

### More than 62 unit types

MGE's three counts by type in each civ's record, its table of types, its pictures and its shields' places stay where they are;
types from 62 on stand beside them, reached by the same `[]` (`src/include/tot_tables.h`). `unit_type_count` is 62, or the rows of a ToT
`@UNITS`, at most 80. A game saved here keeps its units; the numbers of lost units above the 62nd type are not kept. The
Civilopedia lists the first 62 types, and the editors know no more.

**ToTPP's more than 80:** `NumberOfUnitTypes` up to 127 is read, and seven files of the Scenario League that say 127 play. The
numbers of lost units of the types past the 80th start at none: where such a file keeps them was not looked at. Above 127 the byte
that says what a city builds runs into the improvements, which are the negative numbers: a wider field in the city's record, in all
places that read it, and in the saved form. Warring States has 189.

## Stage 5: watching

**From the menu:** Begin Scenario, a ToT scenario, and the last choice of its list, "Watch: the computer plays every
civilization". **From the command line:** `build/OpenCiv2 --watch '--load=FallRome\ROMFALL.scn'` (`CIV2_WATCH=1`), which
also works with a saved game and with MGE's own scenarios. The scenario's folder stands in the MGE game folder.

| Key | |
| --- | --- |
| Space, P | stop, and go on |
| N | one more turn, then stop |
| 1 to 4, + and - | slow, normal, fast, fastest |
| Z, X and the menus View, World, Civilopedia, Game Options, Quit | as always; what would play is locked |

The title says date, turn, whose turn it is and the speed. The whole map is shown. The map goes to battles, to cities that are
taken and to nothing else; steps are drawn where one is already looking (slow and normal). Each civ has a share of the
turn's time, so that not all of a hundred battles are shown; a city taken and what an event says always are, in a box that
closes by itself. At the end come the power graph and the score, and nothing goes into the Hall of Fame. Measured in a
window at the first turns: normal 35 s a turn, fast 13 s, fastest 3 s.

`src/game/watch.cpp` only draws, waits and closes boxes. **A game that is shown ends like the same game played blind**: whole
board equal for seeds 7, 1 and 23, 111 turns, at normal speed (`CIV2_WATCH_DUMP`, and `CIV2_WATCH_TRACE=DIR` for the board
before every civ's turn). The original's own way of showing a battle could not be used for that: it marks the attacker as
seen and takes it off the map, and the AI plays by both.

A watched game cannot be saved.

## Other scenarios

Four more play to their own deadline, seeds 7 and 1, ten seconds to a minute a game. The first two needed no change, Hannibal
the grounds past MGE's eleven, the Roman Civil Wars the event language and 80 unit types:

| Scenario | Turns | Seat that counts | Seed 7 | Seed 1 |
| --- | --- | --- | --- | --- |
| Bronze Age 1200 BC | 150 | none named; counted for the first civ | 1 of 44, decisive defeat | 5 of 40, decisive defeat |
| Constantine | 189, ends in 337 | civ 5 | 15 of 50, marginal victory | 17 of 50, marginal victory |
| Hannibal | 204 | civ 6, Carthage | 22 of 45, marginal defeat | 19 of 45, marginal defeat |
| Roman Civil Wars | 164 | none named; counted for the first civ | 14 of 52, draw | 14 of 53, draw |

`check_game.py` finds nothing odd in the boards. Bronze Age was also looked at on the screen (its first turn says 4000 B.C.
because the file does), is clean under AddressSanitizer, and ends the same shown and blind.

**Hannibal** has 61 squares of Appenines, the twelfth ground, closed to all that walk. Checked: the loaded board against ToTEngine's
reader; shown and blind end with the same whole board for seeds 7 and 1; the portable build ends as the 32-bit one;
AddressSanitizer finds nothing but windows not given back at the end; no land or sea unit stands on the Appenines at the end; the
mountains look right on the screen (sixteen pictures, 48 high). Not done: the Civilopedia shows MGE's eleven grounds only, and
of an overlay with three pictures the first is drawn.

**The Roman Civil Wars** (80 types, 258 events, flags, `@AND`, delays): loaded board the same as ToTEngine's reader has it; shown and blind
equal for seeds 7 and 1; portable build equal; AddressSanitizer clean but for windows not given back; a game saved at turn 40 and
loaded again has the same board and the same event state. Units of types a civ may not build came from events only (seed
7); later they change hands by capture, bribery and gifts.

What the others need, by number of uses in `src/auto` and `src/game`:

| Scenario | Missing | Size |
| --- | --- | --- |
| Midgard | 255 regions, four maps | below |
| Warring States | two maps, 189 types, and about 5,500 lines of Lua without which its war does not happen (ToTEngine's `plan-several-maps.md`) | not a next step |

The scenarios of the Scenario League: [TOT-SCENARIOS.md](TOT-SCENARIOS.md).

### Several maps

Every square is reached by x and y alone: 1,374 calls of 41 tile functions in 31 files, 1,100 readings of a unit's or city's
x and y, 435 uses of the regions, 354 of the map's size, 297 of distances and paths.

1. **A current map**, as the original has one (`0x6762f8`, ToTEngine): `map`, `map_data`, the coarse grids and the regions are swapped
   when a unit's or city's work begins. Then the 1,374 calls stay as they are, and a game with one map runs the same code.
   A unit's and a city's map stand in tables beside the records, so MGE's saved form does not change.
2. **What compares two places** must ask for the map too: `city_at`, stacks, distances, nearest city, zones, path finding. These
   are found one by one, and a forgotten one reads the wrong map without a word. This is the risk of the whole thing.
3. **Regions**: 256 instead of 64, in seven tables of each civ's record and in the AI's choices.
4. **Crossing**: transporters, the links, types that cross by themselves (fields B, D, E, F). ToTEngine has these checked against the
   original. The AI of MGE knows nothing of other maps: without ToT's own routines it would not send anybody across.
5. **The view**: a map to choose, the overview, and for watching a camera that changes maps.

Midgard is the case for it. It needs the types and the events above first, and I expect it to be several times the work of the
five stages here, most of it in 2 and 4. An ordinary replay of MGE cannot be harmed by 1 if the swap is not reached with one map.
