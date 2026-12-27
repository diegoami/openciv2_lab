// SOURCE src/auto/game_events.cpp ScenarioEvents::action_change_terrain
// A CHANGETERRAIN event sets the squares of its rectangle to a terrain; a
// number that is none (the events file's check takes any) leaves them as
// they are, with their cities and units.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include "native.h"
#include "win32_types.h"
#include "civ2types.h"
typedef unsigned int uint;
typedef unsigned char byte;
#include "civ2classes.h"
#include "enums.h"
static_assert(sizeof(void *) == 4, "run with a 32-bit compiler");

static GameState game;
static MapHeader map;
static City cities[2];
static Unit units[2];
static iptr human_civ[2];
static int game_over_reason;
static Tile tiles[8 * 8];
static int cities_gone, units_gone;

static int map_in_bounds(int x, int y) { return 0 <= x && x < 8 && 0 <= y && y < 8; }
static Tile *tile_at(int x, int y) { return &tiles[y * 8 + x]; }
static int city_at(int x, int y) { return x == 2 && y == 2 && !cities_gone ? 0 : -1; }
static void city_delete(int, int) { cities_gone++; }
static int tile_first_unit(int x, int y) { return x == 3 && y == 3 && !units_gone ? 0 : -1; }
static int unit_next_in_stack(int) { return -1; }
static void unit_delete(int, int) { units_gone++; }
static void tile_update_known(int, int, int) {}
static void map_redraw_tile_all_views(int, int) {}
static void city_refresh_area_tiles(int) {}
static void civ_create(int) {}
static void map_redraw_all_views(int, int) {}

#include "production.inc"

// The event with this number on squares 2 to 4: how many became it.
static int changed(int terrain) {
    static ScenarioEvent event;
    alignas(16) static unsigned char events[sizeof(ScenarioEvents)];
    const int rect[8] = {2, 2, 4, 2, 4, 4, 2, 4};
    int n = 0;
    std::memset(tiles, 0, sizeof tiles);
    for (Tile &t : tiles)
        t.terrain = TERRAIN_OCEAN;
    cities_gone = units_gone = 0;
    event.terrain_type = terrain;
    for (int i = 0; i < 8; i++)
        event.terrain_rect[i] = rect[i];
    int told = reinterpret_cast<ScenarioEvents *>(events)->action_change_terrain(&event);
    for (Tile &t : tiles)
        n += t.terrain == (u8)terrain && terrain != TERRAIN_OCEAN;
    assert(told == n || terrain == TERRAIN_OCEAN);
    return n;
}

int main() {
    for (int t = 0; t < TERRAIN_OCEAN; t++)
        assert(changed(t) == 9 && cities_gone == 1 && units_gone == 1);
    assert(changed(TERRAIN_OCEAN) == 0 && cities_gone == 1);        // (ocean on ocean)
    for (int t : {11, 14, 15, 200, 100000, -1})
        assert(changed(t) == 0 && cities_gone == 0 && units_gone == 0);
    std::puts("CHANGETERRAIN: the eleven terrains, and no other number");
}
