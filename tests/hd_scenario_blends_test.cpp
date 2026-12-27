// SOURCE src/game/hd_graphics.cpp hd_bind_terrain
// HD graphics: the blends of the terrains into their neighbours are the
// pack's only where the ground is.  A scenario with a TERRAIN1 of its own
// keeps its ground (docs/HD-GRAPHICS.md), but got the pack's grass and ocean
// along its tiles' edges.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include "native.h"
#include "win32_types.h"
#include "civ2types.h"
#include "enums.h"

struct Sprite {
    int data_handle;
};
static struct {
    Sprite terrain_base_sprites[TERRAIN_COUNT];
} terrain_base_sprites_block;
static struct {
    Sprite terrain_dither_sprites[13][4];
} map_cursor_sprite_block;
static struct {
    Sprite coast_quarter_sprites[8][4];
} tutorial_icon_sprite_block;
static Sprite unexplored_tile_sprite;

static bool own_ground;     // the scenario's TERRAIN1
static std::string bound[13][4];
static int quarter_of[13][4];

static Sprite *blend(int t, int q) { return &map_cursor_sprite_block.terrain_dither_sprites[t][q]; }
static void hd_sprite_opaque(const void *, unsigned) {}
static int hd_sprite_pictured(const void *s, unsigned handle) {
    assert((unsigned)((const Sprite *)s)->data_handle == handle);
    return !own_ground;
}
static void find(const void *s, int *t, int *q) {
    int n = (int)((const Sprite *)s - blend(0, 0));
    assert(n >= 0 && n < 13 * 4);
    *t = n / 4;
    *q = n % 4;
}
static void hd_sprite_bind(const void *s, unsigned handle, const char *key, int opaque_tile) {
    int t, q;
    assert((unsigned)((const Sprite *)s)->data_handle == handle);
    find(s, &t, &q);
    bound[t][q] = key;
    quarter_of[t][q] = opaque_tile;
}
static void hd_sprite_forget(const void *s) {
    int t, q;
    find(s, &t, &q);
    bound[t][q].clear();
}

#include "production.inc"

int main() {
    char key[32];
    for (int t = 0; t < 13; t++)
        for (int q = 0; q < 4; q++)
            blend(t, q)->data_handle = 100 + t * 4 + q;

    // the game's own terrain: the pack's blends, each in its quarter
    hd_bind_terrain();
    for (int t = 0; t < 13; t++)
        for (int q = 0; q < 4; q++) {
            std::snprintf(key, sizeof key, "dither/%d/%d", t, q);
            assert(bound[t][q] == key && quarter_of[t][q] == 3 + q);
        }

    // then a scenario with its own: none of them, those before forgotten
    own_ground = true;
    hd_bind_terrain();
    for (int t = 0; t < 13; t++)
        for (int q = 0; q < 4; q++)
            assert(bound[t][q].empty());

    // and the game's again
    own_ground = false;
    hd_bind_terrain();
    assert(bound[2][1] == "dither/2/1");
    std::puts("HD graphics: a scenario's own terrain keeps its own blends");
}
