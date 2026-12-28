// SOURCE src/auto/city.cpp city_tile_yield
// SOURCE src/game/tot_rules.cpp tot_square
// (lab) What a square with an airbase yields.  An airbase is stored as a
// fortress and a city (0x42).  Multiplayer Gold asks for the city's bit alone,
// so the square counts as irrigated, with a road, and with the railroad when
// it is known; Test of Time (0x4c22a7) asks for a city and no airbase, and
// for pollution without that bit (docs/TOT.md).
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "native.h"
#include "win32_types.h"
#include "civ2types.h"
typedef unsigned int uint;
typedef unsigned char byte;
#include "civ2classes.h"
#include "enums.h"
static_assert(sizeof(void *) == 4, "run with a 32-bit compiler");

static struct {
    int active, grounds;
} tot = {0, TERRAIN_COUNT};
static GameState game;
static Civ civs[8];
static City cities[1];
static Terrain terrain_types[33];
static struct {
    int production;
} mp_doubles;
static struct {
    int yield_tile_worked, tile_job_found, processing;
} city_turn;
static struct {
    int tile_job_priority, tile_job_x, tile_job_y;
} city_calc;
static struct {
    i8 city_tile_dx_table[21], city_tile_dy_table[21];
} dir_dy_table_block;

static int square, ground = TERRAIN_PLAINS, railroad_known, buildings, jobs;
static Tile the_tile;
static int map_wrap_x(int x) { return x; }
static int map_in_bounds(int, int) { return 1; }
static void tile_set_radius_civ(int, int, int, int) {}
static int tile_city_or_unit_owner(int, int) { return 1; }
static void tile_set_owner(int, int, int, int) {}
static byte tile_terrain(int, int) { return (byte)ground; }
static int tile_resource(int, int) { return 0; }
static int tile_improvements(int, int) { return square; }
static Tile *tile_at(int, int) { return &the_tile; }
static int city_has_improvement(int, int) { return buildings; }
static int wonder_get_city(int) { return -1; }
static int civ_has_advance(int, int) { return railroad_known; }
static int tile_grassland_has_shield(int, int) { return 1; }
static void city_note_terraform_job(int, int, int, i32, i32) { jobs++; }
static void city_note_road_job(int, int, i32, i32) { jobs++; }

int tot_square(int improvements);
#include "production.inc"

struct Yield {
    int food, shields, trade;
    bool operator==(const Yield &o) const { return food == o.food && shields == o.shields && trade == o.trade; }
};
static Yield of(int improvements) {
    square = improvements;
    return {city_tile_yield(0, 1, 0), city_tile_yield(0, 1, 1), city_tile_yield(0, 1, 2)};
}

int main() {
    enum { AIRBASE = TILE_AIRBASE, TRANSPORTER = TILE_CITY | TILE_POLLUTION };
    cities[0].owner = 1;
    civs[1].government = GOV_MONARCHY;
    // Plains: 1 food, 2 shields here, so that a half more is seen; irrigation 1
    terrain_types[TERRAIN_PLAINS].food = 1;
    terrain_types[TERRAIN_PLAINS].shields = 2;
    terrain_types[TERRAIN_PLAINS].irrigate_bonus = 1;
    const Yield bare = {1, 2, 0}, town = {2, 2, 1};

    // Multiplayer Gold: an airbase is a city's square
    assert(of(0) == bare && of(TILE_CITY) == town);
    assert(of(AIRBASE) == town);
    railroad_known = 1;
    assert(of(AIRBASE) == (Yield{2, 3, 1}) && of(TILE_CITY) == (Yield{2, 3, 1}));

    // Test of Time: the city's square as ever, the airbase's as without it
    tot.active = 1;
    assert(of(TILE_CITY) == (Yield{2, 3, 1}));
    jobs = 0;
    assert(of(AIRBASE) == bare && jobs == 4);       // (to irrigate, to mine, a road and a railroad)
    for (int improved : {0, (int)TILE_IRRIGATION, (int)TILE_MINE, (int)TILE_ROAD, TILE_ROAD | TILE_RAILROAD, TILE_IRRIGATION | TILE_ROAD})
        assert(of(AIRBASE | improved) == of(improved));
    assert(of(AIRBASE | TILE_IRRIGATION | TILE_ROAD) == (Yield{2, 2, 1}));

    // a transporter is neither a city nor polluted; pollution halves
    assert(of(TRANSPORTER) == bare);
    assert(of(TILE_POLLUTION) == (Yield{1, 1, 0}));
    assert(of(TILE_FORTRESS) == bare);
    tot.active = 0;
    assert(of(TRANSPORTER) == (Yield{1, 2, 1}));    // MGE, which has none: a polluted city's
    std::puts("airbases: MGE's as a city's square, Test of Time's as without");
}
