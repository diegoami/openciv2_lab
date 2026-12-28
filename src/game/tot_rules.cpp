/*
 * (lab) What a Test of Time RULES.TXT says more than the Multiplayer Gold
 * game reads (docs/TOT.md): ToT's @UNITS_ADVANCED and closed terrain, and
 * ToTPP's rows of @COSMIC2.  The original program does not run in the lab:
 * what a rule does is ToTEngine's evidence where it has any (its
 * docs/evidence), else this file says so.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "tot.h"

/* The step costs of MGE: a part of a move on roads and rivers, and for a
   unit that treats all squares as road, nothing on railroads. */
TotCosts tot_costs = {1, 0, 1, 1};

/* MGE's: half as much again for a fortified unit, twice in a fortress, thrice behind walls ... */
static const TotDefence MGE_DEFENCE = {3, 4, 6, 4, 6, 10, 4, 4, 0, 0};
TotDefence tot_defence = MGE_DEFENCE;

static i8 advance_group[ADV_COUNT];
u8 tot_states[48][8];

/* civ2.bak 0x4a2098 and 0x4a2111: an advance of no group (-1) is free. */
int tot_advance_state(int civ, int advance)
{
    if (!tot.active || advance < 0 || ADV_COUNT <= advance || advance_group[advance] < 0 || (u32)civs[civ & 7].tribe >= 48)
        return TOT_FREE;
    return tot_states[civs[civ & 7].tribe][advance_group[advance]];
}

void tot_set_advance_state(int civ, int advance, int state)
{
    if (0 <= advance && advance < ADV_COUNT && 0 <= advance_group[advance] && (u32)civs[civ & 7].tribe < 48)
        tot_states[civs[civ & 7].tribe][advance_group[advance]] = (u8)state;
}

static int gcd(int a, int b) { return b ? gcd(b, a % b) : a; }

/* The number after the comma'th comma of the line, -1: none. */
static int field(const char *line, int comma)
{
    while (comma-- > 0) {
        line = strchr(line, ',');
        if (!line)
            return -1;
        line++;
    }
    while (*line == ' ' || *line == '\t')
        line++;
    return *line == '-' || (*line >= '0' && *line <= '9') ? atoi(line) : -1;
}

/* A field of binary digits. */
static int binary_field(const char *line, int comma)
{
    int bits = 0;
    while (comma-- > 0) {
        line = strchr(line, ',');
        if (!line)
            return 0;
        line++;
    }
    while (*line == ' ' || *line == '\t')
        line++;
    for (; *line == '0' || *line == '1'; line++)
        bits = bits << 1 | (*line - '0');
    return bits;
}

/* The word at the comma'th comma. */
static int field_is(const char *line, int comma, const char *want)
{
    while (comma-- > 0) {
        line = strchr(line, ',');
        if (!line)
            return 0;
        line++;
    }
    while (*line == ' ' || *line == '\t')
        line++;
    return !strncasecmp(line, want, strlen(want));
}

void tot_rules_error(uint error, int module, const char *line, i32 a, i32 b)
{
    if (tot.active)
        plat_log("tot: rules: an abbreviation is not known: %s\n", line ? line : "");
    else
        error_report(error, module, line, a, b);
}

void tot_load_rules(void)
{
    enum { OTHER, COSMIC2, ADVANCED, TERRAIN, GROUPS, LEADERS } section = OTHER;
    char dir[260], line[512];
    int row = 0, i, unit, k, multipliers = 0;
    /* ToTPP's steps to a move, by TOTPP.dll 0x10018290 of the installed patch: Name, 1, N for each; with
       MovementMultipliers also Name, N for railroads and rivers.  N 0: the ground's own cost */
    struct { bool said, alone; int n; } parts[4] = {{false, false, 0}, {false, false, 0}, {false, false, 0}, {false, false, 0}};
    static const char *const names[4] = {"RoadMultiplier", "RailroadMultiplier", "RiverMultiplier", "AlpineMultiplier"};
    /* the rows of "Configurable defensive bonuses" (0x10004dd9), each in halves */
    static const struct { const char *name; int TotDefence::*at; } defences[8] = {
        {"FortifyDefense", &TotDefence::fortified}, {"FortressDefense", &TotDefence::fortress}, {"CityWallsDefense", &TotDefence::walls},
        {"CoastalFortressDefense", &TotDefence::coastal}, {"AegisVSAirDefense", &TotDefence::aegis_air},
        {"AegisVSMissileDefense", &TotDefence::aegis_missile}, {"SAMDefense", &TotDefence::sam}, {"SDIDefense", &TotDefence::sdi}};
    static const struct { const char *name; int TotState::*at; } numbers[6] = {
        {"TradeGoldMultiplier", &TotState::trade_gold}, {"TradeScienceMultiplier", &TotState::trade_science},
        {"LWPreserveVeterancy", &TotState::keep_veterans}, {"ProductionCarryOver", &TotState::carry_over},
        {"AICapitalizationLimit", &TotState::army_limit}, {"BarbOffensiveUnitLimit", &TotState::barbarian_limit}};
    FILE *f;

    tot_costs.road = tot_costs.river = tot_costs.alpine = 1;
    tot_costs.rail = 0;
    tot.no_stack_kills = 0;
    tot.attack_loss = tot.capture_loss = 0;
    tot.trade_gold = tot.trade_science = 100;
    tot.keep_veterans = tot.carry_over = 0;
    tot.army_limit = 0x200;
    tot.barbarian_limit = 0x10;
    tot.closed_terrain = tot.closed_to_air = 0;
    tot_defence = MGE_DEFENCE;
    memset(advance_group, -1, sizeof advance_group);
    memset(tot_states, 0, sizeof tot_states);
    for (i = 0; i < unit_type_count; i++) {
        tot.may_build[i] = 0xff;
        tot.unit_flags[i] = 0;
    }
    if (!tot.active)
        return;
    __getcwd(dir, sizeof dir);
    __chdir((i8 *)&net_map_lock_slots_block.scenario_dir_path);
    f = _fopen("RULES.TXT", "rt");
    __chdir(dir);
    if (!f)
        return;
    while (_fgets(line, sizeof line, f)) {
        if (line[0] == '@') {
            section = !strncasecmp(line, "@COSMIC2", 8) ? COSMIC2 : !strncasecmp(line, "@UNITS_ADVANCED", 15) ? ADVANCED :
                      !strncasecmp(line, "@TERRAIN", 8) && (u8)line[8] <= ' ' ? TERRAIN : !strncasecmp(line, "@CIVILIZE2", 10) ? GROUPS :
                      !strncasecmp(line, "@LEADERS2", 9) ? LEADERS : OTHER;
            row = 0;
            continue;
        }
        if (line[0] == ';' || (u8)line[0] < ' ')
            continue;
        if (section == COSMIC2) {
            for (i = 0; i < 4; i++) {
                if (strncasecmp(line, names[i], strlen(names[i])) != 0)
                    continue;
                bool two = strchr(line, ',') && strcspn(strchr(line, ',') + 1, ",") < strcspn(strchr(line, ',') + 1, ";\r\n");
                parts[i].alone = !two;
                parts[i].n = field(line, two ? 2 : 1);
                parts[i].said = two ? field(line, 1) != 0 : true;
            }
            if (!strncasecmp(line, "MovementMultipliers", 19))
                multipliers = field(line, 1) != 0;
            for (i = 0; i < 6; i++)
                if (!strncasecmp(line, numbers[i].name, strlen(numbers[i].name)) && 0 <= field(line, 1))
                    tot.*numbers[i].at = field(line, 1);
            for (i = 0; i < 8; i++)
                if (!strncasecmp(line, defences[i].name, strlen(defences[i].name)) && 0 <= field(line, 1))
                    tot_defence.*defences[i].at = field(line, 1);
            if (!strncasecmp(line, "TerrainDefenseForAir", 20))
                tot_defence.air_no_cover = field(line, 1) == 0;
            else if (!strncasecmp(line, "TerrainDefenseForSea", 20))
                tot_defence.sea_no_cover = field(line, 1) == 0;
            else if (!strncasecmp(line, "ImpassableAir", 13))
                tot.closed_to_air = field(line, 1) != 0;
            if (!strncasecmp(line, "NoStackKills", 12))
                tot.no_stack_kills = field(line, 1) == 1;
            else if (!strncasecmp(line, "CityPopulationLossAttack", 24) && 0 <= field(line, 1))
                tot.attack_loss = field(line, 1);
            else if (!strncasecmp(line, "CityPopulationLossCapture", 25) && 0 <= field(line, 1))
                tot.capture_loss = field(line, 1);
        }
        else if (section == ADVANCED && row < unit_type_count) {
            tot.may_build[row] = (u8)binary_field(line, 0);
            tot.unit_flags[row] = binary_field(line, 6);
        }
        else if (section == TERRAIN && row < 16) {
            if (field_is(line, 15, "yes"))
                tot.closed_terrain |= 1 << row;
        }
        else if (section == GROUPS && row < ADV_COUNT) {
            i = field(line, 0);
            advance_group[row] = (i8)(0 <= i && i < 8 ? i : -1);
        }
        else if (section == LEADERS && row < 48) {
            for (k = 0; k < 8 && '0' <= line[k] && line[k] <= '2'; k++)
                tot_states[row][k] = line[k] - '0';
        }
        row++;
    }
    _fclose(f);
    if (multipliers)
        parts[0] = {true, false, cosmic.road_move_mult};
    for (i = 0; i < 4; i++)
        parts[i].said &= !parts[i].alone || (multipliers && (i == 1 || i == 2));
    /* ToTPP counts a move in the least number of parts that all of them divide
       (15 in the Fall of Rome, where a road step costs 5 of them) */
    if (parts[0].said || parts[1].said || parts[2].said || parts[3].said) {
        unit = 1;
        for (i = 0; i < 4; i++)
            if (parts[i].said && 0 < parts[i].n)
                unit = unit / gcd(unit, parts[i].n) * parts[i].n;
        if (unit <= 60) {
            int *const costs[4] = {&tot_costs.road, &tot_costs.rail, &tot_costs.river, &tot_costs.alpine};
            for (i = 0; i < 4; i++)
                *costs[i] = !parts[i].said ? (i == 1 ? 0 : unit / cosmic.road_move_mult) : parts[i].n < 0 ? 0 :
                            parts[i].n == 0 ? TOT_OWN_COST : unit / parts[i].n;
            cosmic.road_move_mult = (u8)unit;
        }
    }
    if (memcmp(&tot_defence, &MGE_DEFENCE, sizeof tot_defence) != 0)
        plat_log("tot: rules: in halves: fortified %d, fortress %d, walls %d, coastal %d, SAM %d, SDI %d; cover for planes %d, ships %d\n",
                 tot_defence.fortified, tot_defence.fortress, tot_defence.walls, tot_defence.coastal, tot_defence.sam, tot_defence.sdi,
                 !tot_defence.air_no_cover, !tot_defence.sea_no_cover);
    static const char *const losses[3] = {"always", "never", "but not its last"};
    plat_log("tot: rules: a move is %d parts, a step costs %d by road, %d by rail, %d by river, %d alpine; closed terrain %x;"
             " stacks %s; a city loses a citizen attacked %s, captured %s\n", cosmic.road_move_mult, tot_costs.road, tot_costs.rail,
             tot_costs.river, tot_costs.alpine, tot.closed_terrain, tot.no_stack_kills ? "live" : "die", losses[tot.attack_loss == 1 || tot.attack_loss == 2 ? tot.attack_loss : 0],
             losses[tot.capture_loss == 1 || tot.capture_loss == 2 ? tot.capture_loss : 0]);
}

int tot_may_build(int civ, int unit_type)
{
    return !tot.active || (tot.may_build[unit_type] >> (civ & 7) & 1);
}

int tot_square(int improvements)
{
    if (tot.active && (improvements & TILE_CITY) && (improvements & (TILE_FORTRESS | TILE_POLLUTION)))
        improvements &= ~(TILE_CITY | TILE_POLLUTION);
    return improvements;
}

int tot_closed(int unit_type, int terrain)
{
    /* ToT 0x54cc29: closed to whatever does not fly (ToTPP's ImpassableAir: nor
       that), but for the types that stand anywhere (field G, 0x10) */
    return tot.active && 0 <= unit_type && (tot.closed_terrain >> (terrain & 15) & 1) && (tot.closed_to_air || unit_types[unit_type].domain != DOMAIN_AIR) &&
           !(tot.unit_flags[unit_type] & 0x10);
}

int tot_unit_move(int moves, int parts)
{
    /* (a unit type's move is a signed byte: as many whole moves as it holds) */
    return moves * parts <= 127 ? moves * parts : 127 / parts * parts;
}
