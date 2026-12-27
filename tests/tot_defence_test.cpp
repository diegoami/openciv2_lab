// SOURCE src/auto/unit_combat.cpp unit_defense_strength
// (lab) What helps a defender: MGE's numbers (half as much again when
// fortified, twice in a fortress, thrice behind walls), and those that
// ToTPP's rows of a Test of Time scenario put in their place, in halves
// (docs/TOT.md).
#include <cassert>
#include <cstdio>
#include <cstring>
#include "native.h"
#include "win32_types.h"
#include "civ2types.h"
typedef unsigned int uint;
typedef unsigned char byte;
#include "civ2classes.h"
#include "enums.h"

static Unit units[2];
static UnitType unit_types[4];
static Terrain terrain_types[11];
static struct {
    uptr unit_defense_terrain;
    int combat_defender_city;
    int combat_defense_bonus_halves;
} sprite_picker_sprite_block;
struct TotDefence {
    int fortified, fortress, walls;
};
static TotDefence tot_defence = {3, 4, 6};
static int no_cover = -1;               // the domain without cover
static int tot_no_cover(int domain) { return domain == no_cover; }

static byte square;
static int improvements_there, city_there, walls_there;
static byte tile_terrain(int, int) { return square & 15; }
static int city_at(int, int) { return city_there; }
static byte *tile_at(int, int) { return &square; }
static i32 tile_improvements(int, int) { return improvements_there; }
static int city_has_improvement(int, int which) { return which == IMP_CITY_WALLS && walls_there; }
static int civ_has_wonder(int, int) { return 0; }

#include "production.inc"

enum { LAND, PLANE, SHIP, BESIEGER };

static int strength(int type, int orders, int terrain, int attacker = -1) {
    units[0].type = type;
    units[0].orders = orders;
    units[1].type = attacker < 0 ? LAND : attacker;
    square = terrain;
    return unit_defense_strength(0, 1, attacker < 0 ? -1 : 1);
}

int main() {
    for (int t = 0; t < 4; t++)
        unit_types[t].defense = 2;
    unit_types[LAND].domain = unit_types[BESIEGER].domain = DOMAIN_LAND;
    unit_types[PLANE].domain = DOMAIN_AIR;
    unit_types[SHIP].domain = DOMAIN_SEA;
    unit_types[BESIEGER].flags = UTYPE_IGNORE_WALLS;
    terrain_types[TERRAIN_PLAINS].defense = 2;
    terrain_types[TERRAIN_MOUNTAINS].defense = 6;
    city_there = -1;

    // MGE: 2 x 2 x 4 on open ground
    const int open = 16;
    assert(strength(LAND, ORDER_NONE, TERRAIN_PLAINS) == open);
    assert(strength(LAND, ORDER_NONE, TERRAIN_MOUNTAINS) == 3 * open);
    assert(strength(LAND, ORDER_NONE, TERRAIN_PLAINS | 0x80) == open * 3 / 2);  // a river
    assert(strength(LAND, ORDER_FORTIFIED, TERRAIN_PLAINS) == open * 3 / 2);
    assert(strength(PLANE, ORDER_FORTIFIED, TERRAIN_MOUNTAINS) == 3 * open);
    improvements_there = TILE_FORTRESS;
    assert(strength(LAND, ORDER_FORTIFIED, TERRAIN_PLAINS, LAND) == 2 * open);
    improvements_there = 0;
    city_there = 0;
    walls_there = 1;
    assert(strength(LAND, ORDER_FORTIFIED, TERRAIN_PLAINS, LAND) == 3 * open);
    assert(strength(LAND, ORDER_FORTIFIED, TERRAIN_PLAINS, BESIEGER) == open * 3 / 2);

    // Korea of the Scenario League: FortifyDefense 1, FortressDefense 2, CityWallsDefense 3
    tot_defence = {1, 2, 3};
    assert(strength(LAND, ORDER_FORTIFIED, TERRAIN_PLAINS, LAND) == open * 3 / 2);
    city_there = -1;
    assert(strength(LAND, ORDER_FORTIFIED, TERRAIN_PLAINS) == open / 2);
    improvements_there = TILE_FORTRESS;
    assert(strength(LAND, ORDER_FORTIFIED, TERRAIN_PLAINS) == open);
    improvements_there = 0;

    // TerrainDefenseForAir 0: a plane has no hills and rivers
    no_cover = DOMAIN_AIR;
    assert(strength(PLANE, ORDER_NONE, TERRAIN_MOUNTAINS | 0x80) == open);
    assert(strength(LAND, ORDER_NONE, TERRAIN_MOUNTAINS) == 3 * open);
    std::puts("ok");
}
