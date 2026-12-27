/*
 * (lab) Test of Time files in the Multiplayer Gold game (docs/TOT.md).
 *
 * A saved game or scenario of ToT (version 0x31, 0x32, ToTPP's 0x33) is put
 * into the form of MGE's 0x2c in memory, and the game's own loader reads
 * that.  The layouts and their differences are those of ToTEngine's
 * crates/tot-kit/src/old_save.rs and sav.rs, which convert the other way:
 *
 *   ToTEngine, MIT License, Copyright (c) 2026 Diego Amicabile
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a
 *   copy of this software and associated documentation files (the
 *   "Software"), to deal in the Software without restriction, including
 *   without limitation the rights to use, copy, modify, merge, publish,
 *   distribute, sublicense, and/or sell copies of the Software, and to
 *   permit persons to whom the Software is furnished to do so, subject to
 *   the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included
 *   in all copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 *   OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 *   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 *   IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 *   CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 *   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 *   SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "game.h"
#include "tot.h"
#include "tot_events.h"

TotState tot = {0, 0, {0}, {0}, 0, 0, 0, 0, 1, TERRAIN_COUNT, {0}, {0}, {0}, 100, 100, 0, 0, 0x200, 0x10, 0};
static int file_maps = 1;
static u8 file_states[21][8];           /* the leaders' states of the groups of advances in that file */
static int file_had_states;
static int from_tot_file;               /* the file just opened is ToT's: for the next tot_select */

typedef std::vector<u8> Bytes;

/* MGE's sizes (civ2types.h) and ToT's */
enum {
    MGE_VERSION = 0x2c,
    GAME_SIZE = 0x14a, NAMES_SIZE = 0x790, MGE_CIV = 0x594,
    TOT_MENU = 652, TOT_NAMES = 1008, TOT_CIVS = 2944, TOT_CIV = 3348,
    TOT_TRANSPORTERS = 29728,
    TOT_UNIT = 40, TOT_CITY = 92, TOT_REGION = 40, TOT_REGIONS = 256,
    TOT_LEADER = 60, MGE_LEADER = 48,
    TOT_TRANSPORTER_BUILDING = 35       /* the improvement MGE does not have; ToT's later ones are one higher */
};
static_assert(sizeof(GameState) == GAME_SIZE && sizeof(CivNames) * 8 == NAMES_SIZE && sizeof(Civ) == MGE_CIV, "");
static_assert(sizeof(Unit) == 32 && sizeof(City) == 88 && sizeof(Leader) == MGE_LEADER, "");

/* The file as it is read: a place behind its end stops the conversion. */
struct TotFile {
    const Bytes &d;
    const char *why;
    int maps;
    u8 states[21][8];       /* of the groups of advances, for each leader */
    bool has_states;
    size_t events_at;       /* where EVNT stands, if it does */
    explicit TotFile(const Bytes &data) : d(data), why(0), maps(1), states(), has_states(false), events_at(0) {}
    bool has(size_t at, size_t n)
    {
        if (at <= d.size() && n <= d.size() - at)
            return true;
        why = "it is cut short";
        return false;
    }
    int word(size_t at) { return has(at, 2) ? (i16)(d[at] | d[at + 1] << 8) : 0; }
    u32 dword(size_t at) { return has(at, 4) ? d[at] | d[at + 1] << 8 | d[at + 2] << 16 | (u32)d[at + 3] << 24 : 0; }
};

static void put(Bytes &out, const u8 *from, size_t n) { out.insert(out.end(), from, from + n); }
static void put_word(Bytes &out, int value) { out.push_back((u8)value); out.push_back((u8)(value >> 8)); }

int tot_version(uint version) { return 0x31 <= version && version <= 0x33; }

/* An improvement (-n) or unit type being built. */
static u8 item_from_tot(u8 item)
{
    int n = -(int)(signed char)item;
    if (n == TOT_TRANSPORTER_BUILDING)
        return (u8)-IMP_CAPITALIZATION;
    return n > TOT_TRANSPORTER_BUILDING ? (u8)-(n - 1) : item;
}

/* "Build Transporter" stands before "Go to" in ToT: 12 is 11, the AI's own
   go to 28 is 27, and the order itself none. */
static u8 orders_from_tot(u8 orders)
{
    if (orders == 11)
        return (u8)ORDER_NONE;
    return orders == 12 || orders == 28 ? orders - 1 : orders;
}

/* A civ's record: from its treasury on everything lies eight bytes further in
   ToT's; 80 unit types, 256 regions, and a goal names its map. */
static u8 file_lost[8][18];             /* units lost of the types 62 to 79 */

static void put_civ(Bytes &out, const u8 *civ)
{
    static const int region_tables[7] = {2, 2, 1, 1, 1, 1, 1};     /* bytes a region */
    size_t at;
    int i, k;
    put(out, civ, 2);
    put(out, civ + 10, 0xd6);
    for (k = 0; k < 3; k++) {
        /* (the kinds above MGE's 62: counted again from the units; but not the lost ones) */
        put(out, civ + 224 + 80 * k, 62);
    }
    for (k = 0, at = 464; k < 7; k++) {
        put(out, civ + at, 64 * region_tables[k]);
        at += 256 * region_tables[k];
    }
    put(out, civ + at, 0x42);
    at += 0x42;
    for (i = 0; i < 64; i++, at += 8) {
        put(out, civ + at, 4);
        put(out, civ + at + 6, 2);
    }
}

static bool put_unit(TotFile &f, Bytes &out, const u8 *unit)
{
    size_t start = out.size();
    if ((unit[4] | unit[5]) && (unit[30] | unit[31] | unit[32] | unit[33])) {
        f.why = "it has units on more than one map";
        return false;
    }
    if (unit[8] >= TOT_UNIT_TYPES && (unit[30] | unit[31] | unit[32] | unit[33])) {
        f.why = "it has units of more than 127 types";
        return false;
    }
    put(out, unit, 4);
    put(out, unit + 6, 18);
    out[start + 7] &= 7;                /* (bit 0x10 marks some leaders' units; MGE has no such mark) */
    out[start + 15] = orders_from_tot(out[start + 15]);
    put(out, unit + 26, 4);
    put(out, unit + 30, 4);
    put_word(out, 0);
    return true;
}

static bool put_city(TotFile &f, Bytes &out, const u8 *city)
{
    size_t start = out.size();
    u8 *built;
    int i;
    if ((city[4] | city[5]) && (city[86] | city[87] | city[88] | city[89])) {
        f.why = "it has cities on more than one map";
        return false;
    }
    put(out, city, 4);
    put(out, city + 6, 80);
    put(out, city + 86, 4);
    built = &out[start + 0x34];         /* a bit for each improvement: those above the Transporter move down */
    for (i = TOT_TRANSPORTER_BUILDING; i < 40; i++) {
        built[i >> 3] &= ~(1 << (i & 7));
        if (i < 39 && (built[(i + 1) >> 3] >> ((i + 1) & 7) & 1))
            built[i >> 3] |= 1 << (i & 7);
    }
    out[start + 0x39] = item_from_tot(out[start + 0x39]);
    if ((signed char)out[start + 0x39] >= TOT_UNIT_TYPES && (city[86] | city[87] | city[88] | city[89])) {
        f.why = "a city builds a unit of more than 127 types";
        return false;
    }
    return true;
}

/* The whole file.  A map has 13 bytes a square and in ToTPP's 0x33 one more,
   which its older releases leave out of the last map. */
/* Whether cities stand at a place of the file: every name can be read, and one at least is there. */
static bool cities_there(TotFile &f, size_t at, int count)
{
    int named = 0;
    for (int i = 0; i < count; i++, at += TOT_CITY) {
        const u8 *name = &f.d[at + 34];
        int n = 0;
        while (n < 16 && name[n])
            if (name[n] < ' ' || (127 <= name[n] && name[n] < 0xa0))
                return false;
            else
                n++;
        if (n == 1 || n == 16)
            return false;
        named += n != 0;
    }
    return named || !count;
}

static bool convert(TotFile &f, uint version, Bytes &out)
{
    const u8 *d = f.d.data();
    size_t at, area, coarse, map_at, tables, end;
    int i, width, height, maps, units_count, cities_count, extra, scenario_file, humans;

    if (!f.has(0, TOT_TRANSPORTERS))
        return false;
    if (d[TOT_MENU + 0x1a]) {
        f.why = "it is a game of several people";
        return false;
    }
    put(out, d, 10);
    put_word(out, MGE_VERSION);
    put(out, d + TOT_MENU, GAME_SIZE);
    put(out, d + TOT_NAMES, NAMES_SIZE);
    for (i = 0; i < 8; i++) {
        put_civ(out, d + TOT_CIVS + TOT_CIV * i);
        memcpy(file_lost[i], d + TOT_CIVS + TOT_CIV * i + 224 + 80 + 62, 18);
    }

    /* the leaders' states of the groups of advances, which go before those of RULES.TXT (0x4614e7) */
    if (version != 0x31) {
        if (!f.has(TOT_TRANSPORTERS, sizeof f.states))
            return false;
        memcpy(f.states, d + TOT_TRANSPORTERS, sizeof f.states);
        f.has_states = true;
    }
    at = TOT_TRANSPORTERS + (version == 0x31 ? 0 : 168);
    if (f.dword(at) > 0x1000) {
        f.why = "its transporters cannot be read";
        return false;
    }
    at += 4 + 14 * f.dword(at);
    if (!f.has(at, 16))
        return false;
    width = f.word(at);
    height = f.word(at + 2);
    area = (size_t)f.word(at + 4);
    coarse = 2 * (size_t)f.word(at + 10) * f.word(at + 12);
    maps = f.word(at + 14) + 1;
    if (width <= 0 || height <= 0 || f.word(at + 4) <= 0 || (size_t)(width / 2) * height != area ||
        f.word(at + 10) != (width + 3) >> 2 || f.word(at + 12) != (height + 3) >> 2 || maps < 1) {
        f.why = "its map cannot be read";
        return false;
    }
    f.maps = maps;
    units_count = f.word(TOT_MENU + 0x2e);
    cities_count = f.word(TOT_MENU + 0x30);
    if (2048 < units_count || 256 < cities_count) {
        f.why = "it has more than 2048 units or 256 cities";
        return false;
    }
    if (units_count < 0 || cities_count < 0) {
        f.why = "its counts cannot be read";
        return false;
    }
    put(out, d + at, 14);
    map_at = at + 16;
    /* ToTPP's additional byte a square, in older releases not for the last map: the cities say which it is */
    for (extra = version == 0x33 ? maps : 0;; extra--) {
        tables = map_at + (13 * maps + extra) * area + 2 * maps + coarse;
        end = tables + TOT_REGIONS * TOT_REGION + (size_t)units_count * TOT_UNIT + (size_t)cities_count * TOT_CITY;
        if (end <= f.d.size() && (version != 0x33 || cities_there(f, end - (size_t)cities_count * TOT_CITY, cities_count)))
            break;
        if (version != 0x33 || extra < maps) {
            f.why = "its map, units and cities cannot be told apart";
            return false;
        }
    }
    for (i = 0; i < (int)area; i++) {
        if (d[map_at + 7 * area + 6 * i + 3] > 63) {
            f.why = "its map has more than 64 regions";
            return false;
        }
    }
    put(out, d + map_at, 13 * area);
    put(out, d + tables - coarse, coarse);
    for (i = 0; i < 64; i++) {
        /* a region's bits, one for each other region: 32 bytes in ToT, 8 here */
        put(out, d + tables + TOT_REGION * i, 15);
        out.push_back(d[tables + TOT_REGION * i + 39]);
    }
    at = tables + TOT_REGIONS * TOT_REGION;
    for (i = 0; i < units_count; i++, at += TOT_UNIT)
        if (!put_unit(f, out, d + at))
            return false;
    for (i = 0; i < cities_count; i++, at += TOT_CITY)
        if (!put_city(f, out, d + at))
            return false;

    /* the leaders' turns and the cursor; the player's leader; history, windows
       and views; a scenario's parameters; the civs that fell */
    humans = 1;
    scenario_file = (f.word(TOT_MENU + 8) & (GAME_SAVED_AS_SCENARIO | GAME_SCENARIO)) != 0;
    if (!f.has(at, 63 + 4 + TOT_LEADER * humans + 0x4b0 + 0x6a + 80 + (scenario_file ? 100 : 0) + 0x152))
        return false;
    put(out, d + at, 63 + 4);
    at += 63 + 4;
    for (i = 0; i < humans; i++, at += TOT_LEADER)
        put(out, d + at, MGE_LEADER);
    put(out, d + at, 0x4b0 + 0x6a + 80 + (scenario_file ? 100 : 0) + 0x152);
    f.events_at = at + 0x4b0 + 0x6a + 80 + (scenario_file ? 100 : 0) + 340;
    return true;
}

FILE *tot_open_save(FILE *file, uint *version)
{
    static Bytes converted;             /* (fmemopen reads it while the loader does) */
    Bytes data;
    u8 part[4096];
    size_t n;
    FILE *out;

    _fseek(file, 0, 0);
    while ((n = _fread(part, 1, sizeof part, file)) > 0)
        put(data, part, n);
    TotFile f(data);
    converted.clear();
    if (!convert(f, *version & 0xffff, converted)) {
        plat_log("tot: the file cannot be opened: %s\n", f.why ? f.why : "?");
        return 0;
    }
    out = fmemopen(converted.data(), converted.size(), "rb");
    if (!out)
        return 0;
    _fclose(file);
    from_tot_file = 1;
    from_tot_file = 1;
    file_maps = f.maps;
    memcpy(file_states, f.states, sizeof file_states);
    file_had_states = f.has_states;
    tot_events_keep(f.events_at < data.size() ? &data[f.events_at] : NULL, f.events_at < data.size() ? data.size() - f.events_at : 0);
    plat_log("tot: a file of version %x: %d units, %d cities, %d maps\n", *version & 0xffff, f.word(TOT_MENU + 0x2e), f.word(TOT_MENU + 0x30), f.maps);
    _fseek(out, 12, 0);
    *version = MGE_VERSION;
    return out;
}

/* Whether the scenario's folder has a RULES.TXT with one of ToT's sections. */
static int rules_are_tot(void)
{
    char dir[260], line[256];
    int found = 0;
    __getcwd(dir, sizeof dir);
    __chdir((i8 *)&net_map_lock_slots_block.scenario_dir_path);
    FILE *f = _fopen("RULES.TXT", "rt");
    while (f && !found && _fgets(line, sizeof line, f))
        found = !strncasecmp(line, "@UNITS_ADVANCED", 15) || !strncasecmp(line, "@CIVILIZE2", 10) ||
                !strncasecmp(line, "@LEADERS2", 9);
    if (f)
        _fclose(f);
    __chdir(dir);
    return found;
}

/* terrain_records of a game with sixteen grounds: three rows of them. */
static Terrain sixteen[48];
/* What stands past MGE's tables by unit type, where the rules have more than 62. */
static UnitType more_types[TOT_UNIT_TYPES + 1];
static u8 more_counts[8][3][TOT_UNIT_TYPES + 1 - 62];
static Sprite more_sprites[TOT_UNIT_TYPES + 2 - 63];
static i32 more_offsets[2][TOT_UNIT_TYPES + 2 - 64];
int unit_type_count = 62;

unsigned char &tot_type_count_at(void *table, int type)
{
    static u8 nowhere;
    size_t at = (u8 *)table - (u8 *)&civs;
    int which = at % sizeof(Civ) < 278 ? 0 : at % sizeof(Civ) < 340 ? 1 : 2;
    if (8 * sizeof(Civ) <= at || type < 62 || TOT_UNIT_TYPES < type)
        return nowhere = 0;
    return more_counts[at / sizeof(Civ)][which][type - 62];
}
template <> Sprite *tot_more_by_type<Sprite, 63>(void *) { return more_sprites; }
template <> i32 *tot_more_by_type<i32, 64>(void *table)
{
    return more_offsets[table == (void *)&road_sprites_block.unit_shield_x_offsets];
}

/* The records past MGE's: a ToT game's units and cities may be of any type
   its rules have; else as save_records_valid. */
static bool records_valid(void)
{
    int i, k;
    for (i = 0; i < game.num_units; i++) {
        const Unit *u = units + i;
        if (u->id == 0)
            continue;
        if (unit_type_count <= u->type || 7 < (uint)(int)u->owner || u->prev_in_stack < -1 || 0x7ff < u->prev_in_stack ||
            u->next_in_stack < -1 || 0x7ff < u->next_in_stack ||
            ((byte)u->home_city != 0xff && (game.num_cities <= (byte)u->home_city || cities[(byte)u->home_city].id == 0)) ||
            (unit_types[u->type].role == ROLE_TRADE && 0xf < u->counter && u->counter != 0xff) ||
            ((u->orders == ORDER_GOTO || u->orders == ORDER_AI_GOTO) && !map_in_bounds(u->x, u->y))) {
            plat_log("tot: unit %d cannot be right (type %d)\n", i, u->type);
            return false;
        }
    }
    for (i = 0; i < game.num_cities; i++) {
        City *c = cities + i;
        if (c->id == 0)
            continue;
        /* (a file of the League has the commodity 16, of 0 to 15) */
        for (k = 0; k < 3; k++) {
            if (0xf < (i8)c->supplies[k] || (i8)c->supplies[k] < -0xf)
                c->supplies[k] = 0xf;
            if (0xf < (i8)c->demands[k] || (i8)c->demands[k] < -0xf)
                c->demands[k] = 0xf;
        }
        bool good = (uint)(int)c->owner <= 7 && c->trade_routes <= 3 && -0x42 <= c->building && c->building < unit_type_count &&
                    memchr(c->name, 0, sizeof c->name);
        for (k = 0; good && k < 3; k++)
            good = -0xf <= (char)c->supplies[k] && (char)c->supplies[k] <= 0xf && -0xf <= (char)c->demands[k] && (char)c->demands[k] <= 0xf;
        for (k = 0; good && k < c->trade_routes; k++)
            good = 0 <= c->route_partner[k] && c->route_partner[k] <= 0xff && (char)c->route_goods[k] <= 0xf;
        if (!good) {
            plat_log("tot: city %d cannot be right (builds %d)\n", i, c->building);
            return false;
        }
    }
    return true;
}

int tot_read_units_cities(FILE *file)
{
    int i;
    if (game.num_units < 0 || (int)(sizeof power_graph_history_block.units / sizeof(Unit)) < game.num_units || game.num_cities < 0 ||
        (int)(sizeof cities / sizeof(City)) < game.num_cities)
        return 0;
    if ((game.num_units && !_fread(units, game.num_units * sizeof(Unit), 1, file)) ||
        (game.num_cities && !_fread(cities, game.num_cities * sizeof(City), 1, file)))
        return 0;
    for (i = 0; i < game.num_units; i++)
        if (units[i].id != 0)
            units[i].id = next_ids.unit++;
    for (i = 0; i < game.num_cities; i++)
        if (cities[i].id != 0)
            cities[i].id = next_ids.city++;
    return records_valid();
}

Terrain *terrain_types = terrain_records;

/* The rows of a section of the scenario's RULES.TXT. */
static int section_rows(const char *section)
{
    char dir[260], line[256];
    int rows = -1;
    __getcwd(dir, sizeof dir);
    __chdir((i8 *)&net_map_lock_slots_block.scenario_dir_path);
    FILE *f = _fopen("RULES.TXT", "rt");
    while (f && _fgets(line, sizeof line, f)) {
        if (rows < 0) {
            if (!strncasecmp(line, section, strlen(section)) && (u8)line[strlen(section)] <= ' ')
                rows = 0;
        }
        else if (line[0] == '@' || (u8)line[0] < ' ')
            break;
        else if (line[0] != ';')
            rows++;
    }
    if (f)
        _fclose(f);
    __chdir(dir);
    return rows;
}

/* The number behind a name in the scenario's RULES.TXT (ToTPP's rows of @COSMIC2); 0: none. */
static int named_number(const char *name)
{
    char dir[260], line[256];
    int n = 0;
    __getcwd(dir, sizeof dir);
    __chdir((i8 *)&net_map_lock_slots_block.scenario_dir_path);
    FILE *f = _fopen("RULES.TXT", "rt");
    while (f && !n && _fgets(line, sizeof line, f))
        if (!strncasecmp(line, name, strlen(name)) && strchr(line, ','))
            n = atoi(strchr(line, ',') + 1);
    if (f)
        _fclose(f);
    __chdir(dir);
    return n;
}

int tot_ground_abbrev(const char *abbrev)
{
    static const char *const names[] = {"Bbb", "Ccc", "Ddd", "Eee", "Fff"};
    for (int i = 0; i < tot.grounds - TERRAIN_COUNT; i++)
        if (!strcmp(abbrev, names[i]))
            return TERRAIN_COUNT + i;
    return -3;
}

int tot_tiles_valid(void)
{
    const Tile *tile = map_data.tiles;
    for (int i = 0; i < map.area; i++, tile++)
        if (0x3f < tile->landmass || (7 < tile->owner >> 4 && tile->owner >> 4 != 15))
            return 0;
    return 1;
}

void tot_select(void)
{
    int active = from_tot_file || (__strcmpi((i8 *)&net_map_lock_slots_block.scenario_dir_path, (i8 *)&game_dirs.home) != 0 &&
                                   rules_are_tot());
    if (active != tot.active)
        plat_log("tot: %s\n", active ? "a Test of Time game" : "off");
    tot.active = active;
    /* 80 types in ToT; as many as NumberOfUnitTypes says in ToTPP */
    int types = active ? section_rows("@UNITS") : 0, most = active ? named_number("NumberOfUnitTypes") : 0;
    most = most < 80 ? 80 : TOT_UNIT_TYPES < most ? TOT_UNIT_TYPES : most;
    unit_type_count = types <= 62 ? 62 : types < most ? types : most;
    tot.maps = from_tot_file ? file_maps : 1;
    unit_types = unit_types_block.unit_types;
    memset(more_counts, 0, sizeof more_counts);
    for (int i = 0; from_tot_file && i < 8; i++)
        memcpy(more_counts[i][1], file_lost[i], 18);
    if (unit_type_count != 62) {
        memset(more_types, 0, sizeof more_types);
        unit_types = more_types;
    }
    /* 16 grounds, or as many between as ToTPP's NumberOfTerrainTypes says, three rows for each */
    int rows = active ? section_rows("@TERRAIN") : 0, said = active ? named_number("NumberOfTerrainTypes") : 0;
    tot.grounds = TERRAIN_COUNT < said && said <= 16 && 3 * said <= rows ? said : 48 <= rows ? 16 : TERRAIN_COUNT;
    terrain_types = terrain_records;
    if (tot.grounds != TERRAIN_COUNT) {
        memset(sixteen, 0, sizeof sixteen);
        for (int i = 0; i < TERRAIN_COUNT; i++)
            memcpy(sixteen[i].abbrev, terrain_records[i].abbrev, sizeof sixteen[i].abbrev);
        terrain_types = sixteen;
    }
    if (!from_tot_file)
        tot_events_keep(NULL, 0);
    from_tot_file = 0;
}

static u32 fnv(const void *p, size_t n)
{
    u32 h = 2166136261u;
    for (size_t i = 0; i < n; i++)
        h = (h ^ ((const u8 *)p)[i]) * 16777619u;
    return h;
}

void tot_after_load(void)
{
    int leader, i, differ = 0;
    for (leader = 0; tot.active && file_had_states && leader < 21; leader++) {
        for (i = 0; i < 8; i++) {
            u8 state = file_states[leader][i] <= TOT_NOT_HAD ? file_states[leader][i] : (u8)TOT_FREE;
            differ += state != tot_states[leader][i];
            tot_states[leader][i] = state;
        }
    }
    if (differ)
        plat_log("tot: %d states of advances are the file's, not those of RULES.TXT\n", differ);
    file_had_states = 0;
}

void tot_dump_loaded(void) { tot_dump(getenv("CIV2_TOT_DUMP")); }

void tot_dump(const char *path)
{
    FILE *f = path && *path ? fopen(path, "w") : 0;
    int i, k;
    if (!f)
        return;
    fprintf(f, "game turn %d year %d difficulty %d barbarians %d alive %d human %d rivals %d units %d cities %d flags %d rules %d\n",
            game.turn, game.year, game.difficulty, game.barbarian_activity, game.civs_alive, game.human_players,
            game.num_enemies, game.num_units, game.num_cities, game.game_flags, game.rules);
    fprintf(f, "wonders");
    for (i = 0; i < WONDER_COUNT; i++)
        fprintf(f, " %d", game.wonder_city[i]);
    fprintf(f, "\n");
    if (game.game_flags & GAME_SCENARIO)
        fprintf(f, "scenario flags %d increment %d start %d turns %d civ %d %d %d %d %d\n", scenario.flags[0],
            scenario.year_increment, scenario.start_year, scenario.max_turns, scenario.objective_civ,
            scenario.decisive_victory_score, scenario.marginal_victory_score, scenario.marginal_defeat_score,
            scenario.decisive_defeat_score);
    for (i = 0; i < 8; i++) {
        const Civ *c = &civs[i];
        fprintf(f, "civ %d leader %d gold %d gov %d science %d tax %d progress %d target %d acquired %d future %d cities %d"
                   " reputation %d advances %08x attitude %08x treaties %08x", i, c->tribe, c->gold, c->government,
                c->science_rate, c->tax_rate, c->research_progress, c->researching, c->num_advances, c->future_techs, c->num_cities,
                c->reputation, fnv(c->advances, 13), fnv(c->attitude, 8), fnv(c->treaties, 32));
        fprintf(f, " region_cities %08x region_flags %08x", fnv(c->continent_cities, 64), fnv(c->continent_flags, 64));
        if (i)
            fprintf(f, " %s|%s|%s", civ_names[i].leader_name, civ_names[i].tribe_name, civ_names[i].adjective);
        fprintf(f, "\n");
    }
    for (i = 0; i < game.num_units; i++) {
        const Unit *u = &units[i];
        fprintf(f, "unit %d x %d y %d attr %d type %d owner %d spent %d seen %d damage %d orders %d home %d prev %d next %d there %d\n",
                i, u->x, u->y, u->flags, u->type, u->owner, u->moves_used, u->visibility, u->damage, (u8)u->orders,
                (u8)u->home_city, u->prev_in_stack, u->next_in_stack, u->id != 0);
    }
    for (i = 0; i < game.num_cities; i++) {
        const City *c = &cities[i];
        fprintf(f, "city %d %s x %d y %d owner %d size %d first %d flags %u known %d food %d shields %d worked %u specialists %u built",
                i, c->name, c->x, c->y, c->owner, c->size, c->founder, c->flags, c->known_to, c->food_box, c->shield_box, c->worked_tiles,
                c->specialists);
        for (k = 1; k < IMP_FIRST_WONDER; k++)
            if (c->improvements[k >> 3] >> (k & 7) & 1)
                fprintf(f, " %d", k);
        fprintf(f, " making %d routes %d", c->building, c->trade_routes);
        for (k = 0; k < 3; k++)
            fprintf(f, " %d/%d/%d/%d", (i8)c->supplies[k], (i8)c->demands[k], (i8)c->route_goods[k], c->route_partner[k]);
        fprintf(f, " science %d tax %d trade %d\n", c->science, c->tax, c->trade);
    }
    fprintf(f, "gone");                 /* the slots of destroyed cities */
    for (i = 0; i < game.num_cities; i++)
        if (cities[i].id == 0)
            fprintf(f, " %d", i);
    fprintf(f, "\n");
    fprintf(f, "map %d %d %d flat %d seed %d\n", map.width, map.height, map.area, map.flat, map.seed);
    for (i = 0; i < map.area; i++) {
        const Tile *t = &map_data.tiles[i];
        fprintf(f, "tile %d %d %d %d %d %d %d seen", i, t->terrain, t->improvements, t->radius, t->landmass, t->visible, t->owner);
        for (k = 1; k < 8; k++)
            fprintf(f, " %d", map_data.known[k][i]);
        fprintf(f, "\n");
    }
    for (i = 0; i < 64; i++) {
        const Landmass *l = &landmass_table_block.landmass_recs[i];
        fprintf(f, "region %d %d %d %d bits %08x\n", i, l->tiles, l->fertile_tiles, l->water_body_size, fnv(l->border_bits, 8));
    }
    fclose(f);
    plat_log("tot: loaded\n");
}
