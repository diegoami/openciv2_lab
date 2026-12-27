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

void tot_load_rules(void)
{
    enum { OTHER, COSMIC2, ADVANCED, TERRAIN } section = OTHER;
    char dir[260], line[512];
    int row = 0, i, unit;
    int parts[4] = {0, 0, 0, 0};        /* ToTPP's road, railroad, river and alpine steps to a move; 0: not said */
    static const char *const names[4] = {"RoadMultiplier", "RailroadMultiplier", "RiverMultiplier", "AlpineMultiplier"};
    FILE *f;

    tot_costs.road = tot_costs.river = tot_costs.alpine = 1;
    tot_costs.rail = 0;
    tot.no_stack_kills = 0;
    tot.attack_loss = tot.capture_loss = 1;
    tot.closed_terrain = 0;
    /* (an event is another length here than in ToT, so the size its rules give is only the least) */
    tot.event_heap = tot.active ? 1000000 : 50000;
    for (i = 0; i < UNIT_TYPE_COUNT; i++) {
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
                      !strncasecmp(line, "@TERRAIN", 8) && (u8)line[8] <= ' ' ? TERRAIN : OTHER;
            row = 0;
            continue;
        }
        if (line[0] == ';' || (u8)line[0] < ' ')
            continue;
        if (section == COSMIC2) {
            for (i = 0; i < 4; i++)
                if (!strncasecmp(line, names[i], strlen(names[i])) && 0 < field(line, 2) && field(line, 2) <= 60)
                    parts[i] = field(line, 2);
            if (!strncasecmp(line, "NoStackKills", 12))
                tot.no_stack_kills = field(line, 1) == 1;
            else if (!strncasecmp(line, "CityPopulationLossAttack", 24) && 0 <= field(line, 1))
                tot.attack_loss = field(line, 1);
            else if (!strncasecmp(line, "CityPopulationLossCapture", 25) && 0 <= field(line, 1))
                tot.capture_loss = field(line, 1);
            else if (!strncasecmp(line, "EventHeapSize", 13) && tot.event_heap < field(line, 1) && field(line, 1) <= 4000000)
                tot.event_heap = field(line, 1);
        }
        else if (section == ADVANCED && row < UNIT_TYPE_COUNT) {
            tot.may_build[row] = (u8)binary_field(line, 0);
            tot.unit_flags[row] = binary_field(line, 6);
        }
        else if (section == TERRAIN && row < 16) {
            if (field_is(line, 15, "yes"))
                tot.closed_terrain |= 1 << row;
        }
        row++;
    }
    _fclose(f);
    /* ToTPP counts a move in the least number of parts that all four divide
       (15 in the Fall of Rome, where a road step costs 5 of them) */
    if (parts[0] | parts[1] | parts[2] | parts[3]) {
        unit = cosmic.road_move_mult;
        for (i = 0; i < 4; i++)
            if (parts[i])
                unit = unit / gcd(unit, parts[i]) * parts[i];
        if (unit <= 60) {
            tot_costs.road = parts[0] ? unit / parts[0] : unit / cosmic.road_move_mult;
            tot_costs.rail = parts[1] ? unit / parts[1] : 0;
            tot_costs.river = parts[2] ? unit / parts[2] : unit / cosmic.road_move_mult;
            tot_costs.alpine = parts[3] ? unit / parts[3] : unit / cosmic.road_move_mult;
            cosmic.road_move_mult = (u8)unit;
        }
    }
    plat_log("tot: rules: a move is %d parts, a step costs %d by road, %d by rail, %d by river, %d alpine; closed terrain %x;"
             " stacks %s; a city loses %d attacked, %d captured\n", cosmic.road_move_mult, tot_costs.road, tot_costs.rail,
             tot_costs.river, tot_costs.alpine, tot.closed_terrain, tot.no_stack_kills ? "live" : "die", tot.attack_loss,
             tot.capture_loss);
}

int tot_may_build(int civ, int unit_type)
{
    return !tot.active || (tot.may_build[unit_type] >> (civ & 7) & 1);
}

int tot_closed(int unit_type, int terrain)
{
    /* ToT 0x54cc29: closed to whatever does not fly, but for the types that
       stand anywhere (field G, 0x10) */
    return tot.active && 0 <= unit_type && (tot.closed_terrain >> (terrain & 15) & 1) && unit_types[unit_type].domain != DOMAIN_AIR &&
           !(tot.unit_flags[unit_type] & 0x10);
}

int tot_unit_move(int moves, int parts)
{
    /* (a unit type's move is a signed byte: as many whole moves as it holds) */
    return moves * parts <= 127 ? moves * parts : 127 / parts * parts;
}
