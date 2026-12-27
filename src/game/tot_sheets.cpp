/*
 * (lab) The picture sheets of a Test of Time scenario (docs/TOT.md): true
 * colour, their cells nearly where the Multiplayer Gold game has them.  Each
 * is laid over MGE's own sheet of that name, which gives the palette and
 * what ToT's lacks, in the numbers of that palette; then the game cuts its
 * sprites from it as always.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "game.h"
#include "tot.h"
#include "watch.h"
#include "../platform/hd.h"

typedef std::vector<u8> Bytes;

/* the colour numbers the game gives a meaning (gif_lzw_decode adds 10) */
enum { MARK_SIZE_BOX = 3, MARK_FLAG = 4, HIDDEN = 7 };
enum { FIRST = 10, COLORS = 0xc0, SHEET_W = 640 };

struct Picture {
    int w, h;
    std::vector<u32> pixels;            /* 0xrrggbb */
    u32 at(int x, int y) const { return x < w && y < h ? pixels[y * w + x] : 0xff00ff; }
};

static int le16(const Bytes &d, size_t at) { return at + 2 <= d.size() ? d[at] | d[at + 1] << 8 : 0; }
static int le32(const Bytes &d, size_t at) { return le16(d, at) | le16(d, at + 2) << 16; }

/* An uncompressed BMP of 8, 16 (five a colour), 24 or 32 bits in the folder the game is in. */
static bool read_bmp(const char *name, Picture &p)
{
    Bytes d;
    u8 part[4096];
    size_t n, at, stride;
    int bits, down, x, y;
    FILE *f = _fopen(name, "rb");
    if (!f)
        return false;
    while ((n = _fread(part, 1, sizeof part, f)) > 0)
        d.insert(d.end(), part, part + n);
    _fclose(f);
    p.w = le32(d, 18);
    p.h = le32(d, 22);
    bits = le16(d, 28);
    down = p.h < 0;
    if (down)
        p.h = -p.h;
    stride = ((size_t)p.w * bits + 31) / 32 * 4;
    if (le16(d, 0) != 0x4d42 || p.w <= 0 || p.h <= 0 || p.w > 4096 || p.h > 4096 || le32(d, 30) != 0 ||
        (bits != 8 && bits != 16 && bits != 24 && bits != 32) || (size_t)le32(d, 10) > d.size() || d.size() - le32(d, 10) < stride * p.h) {
        plat_log("tot: %s cannot be read as a picture\n", name);
        return false;
    }
    p.pixels.resize(p.w * p.h);
    for (y = 0; y < p.h; y++) {
        for (x = 0; x < p.w; x++) {
            at = le32(d, 10) + stride * (down ? y : p.h - 1 - y) + x * (bits / 8);
            if (bits == 8)
                at = 14 + le32(d, 14) + 4 * d[at];
            if (bits == 16) {
                int c = le16(d, at);
                p.pixels[y * p.w + x] = (u32)((c >> 10 & 31) * 255 / 31) << 16 | ((c >> 5 & 31) * 255 / 31) << 8 | (c & 31) * 255 / 31;
                continue;
            }
            p.pixels[y * p.w + x] = at + 3 <= d.size() ? d[at] | d[at + 1] << 8 | d[at + 2] << 16 : 0;
        }
    }
    return true;
}

/* A colour as ToT's 16-bit surfaces hold it, by which it tells the hidden ones. */
static int rgb555(u32 c) { return (c >> 19 & 31) << 10 | (c >> 11 & 31) << 5 | (c >> 3 & 31); }

/* A colour as the eye compares them (CIE L*a*b*, D65). */
struct Lab {
    float l, a, b;
    Lab() : l(0), a(0), b(0) {}
    explicit Lab(u32 c)
    {
        float r = linear(c >> 16 & 255), g = linear(c >> 8 & 255), v = linear(c & 255);
        float x = curve((0.4124f * r + 0.3576f * g + 0.1805f * v) / 0.9505f);
        float y = curve(0.2126f * r + 0.7152f * g + 0.0722f * v);
        float z = curve((0.0193f * r + 0.1192f * g + 0.9505f * v) / 1.089f);
        l = 116 * y - 16;
        a = 500 * (x - y);
        b = 200 * (y - z);
    }
    static float linear(int v)
    {
        float s = v / 255.0f;
        return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
    }
    static float curve(float t) { return t > 0.008856f ? cbrtf(t) : 7.787f * t + 16 / 116.0f; }
};

struct Overlay {
    DibSurface *surface;
    const Picture &from;
    Lab palette[COLORS];
    u8 nearest_to[0x8000];                    /* the palette's nearest to a 15-bit colour, 0: not looked for yet */

    Overlay(DibSurface *s, const Picture &p, GamePalette *pal) : surface(s), from(p)
    {
        u8 rgb[COLORS * 3];
        pal->get_rgb(rgb, FIRST, COLORS);
        for (int i = 0; i < COLORS; i++)
            palette[i] = Lab((u32)rgb[3 * i] << 16 | rgb[3 * i + 1] << 8 | rgb[3 * i + 2]);
        memset(nearest_to, 0, sizeof nearest_to);
    }
    u8 nearest(u32 c)
    {
        u8 &known = nearest_to[rgb555(c)];
        if (!known) {
            Lab want(c);
            float best = 1e30f;
            for (int i = 0; i < COLORS; i++) {
                float dl = palette[i].l - want.l, da = palette[i].a - want.a, db = palette[i].b - want.b;
                float away = dl * dl + da * da + db * db;
                if (away < best) {
                    best = away;
                    known = (u8)(FIRST + i);
                }
            }
        }
        return known;
    }
    /* w x h pixels from (x, y) to (to_x, to_y); hide: the colours ToT does
       not draw (magenta, its dull purple, icons' pink, the cell's first)
       are the hidden one */
    void copy(int x, int y, int w, int h, int to_x, int to_y, int hide)
    {
        int first = rgb555(from.at(x, y));
        std::vector<u32> seen(w * h);
        for (int j = 0; j < h; j++) {
            for (int i = 0; i < w; i++) {
                u32 c = from.at(x + i, y + j);
                int key = rgb555(c);
                int out = hide && (key == 0x7c1f || key == 0x4150 || key == 0x7e74 || (hide > 1 && key == first));
                surface->set_pixel(to_x + i, to_y + j, out ? HIDDEN : nearest(c));
                seen[j * w + i] = out ? 0 : 0xff000000u | c;
            }
        }
        /* and in its own colours, which the sprites taken from here are shown in */
        if (hd_on)
            hd_true_pixels((void *)surface->bits, to_x, to_y, w, h, seen.data());
    }
    /* the lines round a cell: the places of a city's flag and size box, a
       unit's shield */
    void marks(int x, int y, int w, int h, int to_x, int to_y)
    {
        for (int k = 0; k < w + h; k++) {
            int i = k < w ? k : -1, j = k < w ? -1 : k - w;
            u32 c = from.at(x + i, y + j);
            surface->set_pixel(to_x + i, to_y + j, c == 0x0000ff ? MARK_FLAG : c == 0x00ffff ? MARK_SIZE_BOX : 0);
        }
    }
};

TotGround tot_grounds[16];

/* A sprite of the picture's own, by way of a corner of the sheet, which is
   put back. */
static void cut(Overlay &o, Sprite &sprite, int x, int y, int h)
{
    u8 was[64 * 64];
    int i;
    for (i = 0; i < 64 * h; i++)
        was[i] = (u8)o.surface->get_pixel(1 + i % 64, 1 + i / 64);
    o.copy(x, y, 64, h, 1, 1, 2);
    sprite.free();
    sprite.grab_from_surface(o.surface, HIDDEN, 1, 1, 64, h);
    for (i = 0; i < 64 * h; i++)
        o.surface->set_pixel(1 + i % 64, 1 + i / 64, was[i]);
    if (hd_on)
        hd_bits_redrawn((void *)o.surface->bits, 1, 1, 64, h);
}

/* Where each ground's pictures over it stand (static, ToTPP: ToTEngine's
   docs/tracks/fragments/row9-pictures.md): count 1, 3 or 16. */
struct Over { int count, height, y; };

static bool over_is_mge(int ground, const Over &v)
{
    return v.count == 16 && v.height == 32 && (ground == TERRAIN_FOREST || ground == TERRAIN_MOUNTAINS || ground == TERRAIN_HILLS);
}

static std::string trimmed(std::string s)
{
    size_t from = s.find_first_not_of(" \t\r\n;"), to = s.find_last_not_of(" \t\r\n");
    return from == std::string::npos ? "" : s.substr(from, to + 1 - from);
}

static void read_overs(Over over[16])
{
    static const Over usual[3] = {{16, 32, 133}, {16, 32, 199}, {16, 32, 265}};
    std::vector<std::string> names, abbrevs;
    enum { OTHER, GROUND, OVERS } section = OTHER;
    char line[512], name[64];
    int seen = 0;
    memset(over, 0, 16 * sizeof *over);
    FILE *f = _fopen("RULES.TXT", "rt");
    while (f && _fgets(line, sizeof line, f)) {
        if (line[0] == '@') {
            section = !strncasecmp(line, "@TERRAIN", 8) && (u8)line[8] <= ' ' ? GROUND : !strncasecmp(line, "@OVERLAYS", 9) ? OVERS : OTHER;
            seen |= section == OVERS;
            continue;
        }
        if (line[0] == ';' || (u8)line[0] < ' ')
            continue;
        std::string s = line;
        if (section == GROUND) {
            size_t note = s.find(';');
            names.push_back(trimmed(s.substr(0, s.find(','))));
            abbrevs.push_back(note == std::string::npos ? "" : trimmed(s.substr(note)));
        }
        Over v = {0, 0, 0};
        if (section == OVERS && sscanf(line, "%63[^,],%d,%d,%d", name, &v.count, &v.height, &v.y) == 4) {
            std::string want = trimmed(name);
            int ground = -1;
            for (int i = 0; i < tot.grounds && ground < 0; i++)
                if (want == std::to_string(i) || (i < (int)names.size() && (!strcasecmp(want.c_str(), names[i].c_str()) ||
                                                                         !strcasecmp(want.c_str(), abbrevs[i].c_str()))))
                    ground = i;
            if (v.count != 1 && v.count != 3 && v.count != 16)
                v.count = 1;
            if (v.height != 32 && v.height != 48 && v.height != 64)
                v.height = 32;
            if (0 <= ground && 0 <= v.y && v.y < 4096)
                over[ground] = v;
        }
    }
    if (f)
        _fclose(f);
    if (!seen) {
        over[TERRAIN_FOREST] = usual[0];
        over[TERRAIN_MOUNTAINS] = usual[1];
        over[TERRAIN_HILLS] = usual[2];
    }
}

void tot_draw_over(DibSurface *surface, int terrain, int variant, int x, int y, int zoom)
{
    TotGround &g = tot_grounds[terrain];
    RECT drawn;
    /* (of three pictures the first: which of them ToTPP takes where is not known) */
    g.over[g.over_count == 16 ? variant & 15 : 0].draw(&drawn, surface, x, y - gfx_zoom_scale(g.over_height - 32, zoom));
}

void tot_ground_blends(Sprite *mask)
{
    DibSurface *sheet = &gfx_sheet_surface_block.gfx_sheet_surface;
    RECT drawn;
    for (TotGround &g : tot_grounds)
        g.over_count = 0;                       /* until the next sheet, TERRAIN2, says otherwise */
    for (int t = TERRAIN_COUNT; t < tot.grounds; t++) {
        gfx_fill_rect_xywh(sheet, 0, 0, 64, 32, HIDDEN);
        tot_grounds[t].base.draw(&drawn, sheet, 0, 0);
        mask->draw_keyed(&drawn, sheet, FIRST, 0, 0);
        for (int q = 0; q < 4; q++) {
            tot_grounds[t].blend[q].free();
            sprite_grab_from_sheet(&tot_grounds[t].blend[q], q < 2 ? 32 : 0, q == 1 || q == 2 ? 16 : 0, 32, 16);
        }
    }
}

static void terrain1(Overlay &o)
{
    int row, col, roads = 1 + 33 * tot.grounds;
    for (row = 11; row < tot.grounds; row++) {
        cut(o, tot_grounds[row].base, 1, 1 + 33 * row, 32);
        cut(o, tot_grounds[row].resource[0], 196, 1 + 33 * row, 32);
        cut(o, tot_grounds[row].resource[1], 261, 1 + 33 * row, 32);
    }
    for (row = 0; row < 11; row++) {
        /* three pictures of the ground in ToT, of which the first; then the two resources */
        o.copy(1, 1 + 33 * row, 64, 32, 1, 1 + 33 * row, 2);
        o.copy(196, 1 + 33 * row, 64, 32, 131, 1 + 33 * row, 2);
        o.copy(261, 1 + 33 * row, 64, 32, 196, 1 + 33 * row, 2);
    }
    for (row = 0; row < 6; row++)       /* irrigation, farmland, mine, pollution, shield, hut */
        o.copy(456, 100 + 33 * row, 64, 32, 456, 100 + 33 * row, 2);
    for (row = 0; row < 2; row++)       /* roads, railroads */
        for (col = 0; col < 9; col++)
            o.copy(1 + 65 * col, roads + 33 * row, 64, 32, 1 + 65 * col, 364 + 33 * row, 2);
    o.copy(196, roads + 83, 64, 32, 196, 447, 2);
}

static void terrain2(Overlay &o)
{
    static const int home[16] = {0, 0, 0, 133, 265, 199};       /* forests, hills, mountains in MGE's sheet */
    Over over[16];
    int row, col, ground, n, mouths = 133, lowest = -1;
    read_overs(over);
    for (row = 0; row < 2; row++)       /* rivers */
        for (col = 0; col < 8; col++)
            o.copy(1 + 65 * col, 67 + 33 * row, 64, 32, 1 + 65 * col, 67 + 33 * row, 2);
    for (ground = 0; ground < 16; ground++) {
        const Over &v = over[ground];
        TotGround &g = tot_grounds[ground];
        g.over_count = over_is_mge(ground, v) ? 0 : v.count;
        g.over_height = v.height;
        for (n = 0; n < v.count; n++) {
            int x = 1 + 65 * (n % 8), y = v.y + n / 8 * (v.height + 1);
            if (g.over_count)
                cut(o, g.over[n], x, y, v.height);
            else
                o.copy(x, y, 64, 32, x, home[ground] + 33 * (n / 8), 2);
        }
        /* the river mouths follow the picture furthest down, the coast 98 lower */
        if (v.count && lowest <= v.y) {
            lowest = v.y;
            mouths = v.y + (v.count == 16 ? 2 : 1) * (v.height + 1);
        }
    }
    for (col = 0; col < 4; col++)
        o.copy(1 + 65 * col, mouths, 64, 32, 1 + 65 * col, 331, 2);
    for (col = 0; col < 8; col++) {     /* the coast's quarters */
        for (row = 0; row < 3; row++)
            o.copy(1 + 66 * col, mouths + 98 + 17 * row, 32, 16, 1 + 66 * col, 429 + 17 * row, 1);
        o.copy(34 + 66 * col, mouths + 132, 32, 16, 34 + 66 * col, 463, 1);
    }
}

static void cities_sheet(Overlay &o)
{
    int row, col, half, k;
    for (row = 0; row < 6; row++) {
        for (half = 0; half < 2; half++) {
            for (col = 0; col < 4; col++) {
                int x = (half ? 334 : 1) + 65 * col, y = 39 + 49 * row;
                o.copy(x, y, 64, 48, x, y, 2);
                o.marks(x, y, 64, 48, x, y);
            }
        }
    }
    for (k = 0; k < 8; k++) {
        o.copy(1 + 15 * k, 425, 14, 22, 1 + 15 * k, 425, 1);
        o.copy(1 + 15 * k, 448, 14, 22, 1 + 15 * k, 448, 1);
        /* the colours of ToT's civs: the dot over the flag, and it darker */
        u32 c = o.from.at(2 + 15 * k, 423);
        tot.civ_primary[k] = tot.civ_secondary[k] = o.nearest(c);
        tot.civ_mid[k] = o.nearest((c >> 1 & 0x7f7f7f) + (c >> 3 & 0x1f1f1f));
    }
    for (k = 0; k < 4; k++)             /* fortified, fortress, airbase, airbase in use */
        o.copy(143 + 65 * k, 423, 64, 48, 143 + 65 * k, 423, 2);
}

static void icons(Overlay &o)
{
    int k, id, row;
    o.copy(67, 223, 32, 32, 67, 223, 1);        /* pollution, disorder */
    o.copy(166, 223, 30, 30, 166, 223, 1);
    o.copy(199, 256, 64, 32, 199, 256, 1);      /* the cursor, the grid, the city radius */
    o.copy(199, 289, 64, 32, 199, 289, 1);
    o.copy(248, 430, 64, 32, 248, 430, 1);
    for (row = 0; row < 3; row++)               /* food, shields and trade; taxes; flasks; suns; the small ones */
        for (k = 0; k < 3; k++)
            o.copy(1 + 15 * k, (row == 2 ? 320 : 290 + 15 * row), 14, 14, 1 + 15 * k, (row == 2 ? 320 : 290 + 15 * row), 1);
    for (k = 0; k < 4; k++) {
        o.copy(49 + 15 * k, 290, 14, 14, 49 + 15 * k, 290, 1);
        o.copy(49 + 15 * k, 305, 14, 14, 49 + 15 * k, 305, 1);
        o.copy(49 + 11 * k, 334, 10, 10, 49 + 11 * k, 334, 1);
        o.copy(49 + 11 * k, 345, 10, 10, 49 + 11 * k, 345, 1);
    }
    for (k = 0; k < 8; k++)                     /* a battle's flashes */
        o.copy(1 + 33 * k, 356, 32, 32, 1 + 33 * k, 356, 1);
    for (k = 1; k < IMP_FIRST_WONDER; k++) {
        /* ToT has a place for "Nothing" and for the Transporter, number 35 */
        id = k < 35 ? k : k + 1;
        o.copy(343 + 37 * (id % 8), 1 + 21 * (id / 8), 36, 20, 343 + 37 * ((k - 1) % 8), 1 + 21 * ((k - 1) / 8), 0);
    }
    for (k = 0; k < WONDER_COUNT; k++)
        o.copy(343 + 37 * (k % 7), 106 + 21 * (k / 7), 36, 20, 343 + 37 * (k % 7), 106 + 21 * (k / 7), 0);
    for (k = 0; k < 20; k++)                    /* the advances' four times and five kinds */
        o.copy(343 + 37 * (k % 5), 211 + 21 * (k / 5), 36, 20, 343 + 37 * (k % 5), 211 + 21 * (k / 5), 0);
}

static void people(Overlay &o)
{
    int row, k;
    for (row = 0; row < 4; row++)
        for (k = 0; k < 11; k++)
            o.copy(2 + 28 * k, 6 + 31 * row, 27, 30, 2 + 28 * k, 6 + 31 * row, 1);
    for (k = 0; k < 11; k++)
        o.copy(2 + 16 * k, 137, 15, 26, 2 + 16 * k, 137, 1);
}

/* Units are 64 x 64, where MGE's are 64 x 48: the sheet is as high as ToT's,
   with MGE's shield where it is. */
static void units_sheet(Overlay &o)
{
    enum { SHIELD_X = 0x24a, SHIELD_W = 12, SHIELD_H = 20 };
    u8 shield[SHIELD_W * SHIELD_H];
    int k, x, y, rows = (tot_special_unit() + 9) / 9;
    for (k = 0; k < SHIELD_W * SHIELD_H; k++)
        shield[k] = (u8)o.surface->get_pixel(SHIELD_X + k % SHIELD_W, 1 + k / SHIELD_W);
    o.surface->DibSurface::create(SHEET_W, 1 + 65 * rows);
    gfx_fill_rect_xywh(o.surface, 0, 0, SHEET_W, 1 + 65 * rows, HIDDEN);
    for (k = 0; k < SHIELD_W * SHIELD_H; k++)
        o.surface->set_pixel(SHIELD_X + k % SHIELD_W, 1 + k / SHIELD_W, shield[k]);
    for (k = 0; k < 9 * rows; k++) {
        x = 1 + 65 * (k % 9);
        y = 1 + 65 * (k / 9);
        o.copy(x, y, 64, 64, x, y, 2);
        o.marks(x, y, 64, 64, x, y);
    }
    tot.tall_units = 1;
}

int tot_load_sheet(DibSurface *surface, const char *filename, GamePalette *palette)
{
    static const struct { const char *name; void (*lay)(Overlay &); } sheets[] = {
        {"TERRAIN1", terrain1}, {"TERRAIN2", terrain2}, {"CITIES", cities_sheet}, {"ICONS", icons}, {"PEOPLE", people}, {"UNITS", units_sheet}};
    char gif[16], dir[260];
    Picture p;
    int loaded;

    if (!tot.active || !palette)
        return 0;
    for (const auto &s : sheets) {
        if (strncasecmp(filename, s.name, strlen(s.name)))
            continue;
        if (!read_bmp(filename, p))
            return 0;
        snprintf(gif, sizeof gif, "%s.GIF", s.name);
        __getcwd(dir, sizeof dir);
        __chdir((i8 *)&game_dirs.home);
        loaded = surface->load_gif_file(gif, FIRST, COLORS, palette);
        __chdir(dir);
        if (!loaded)
            return 0;
        if (!watch_blind() && hd_true_colours())
            hd_sheet_clear((void *)surface->bits);
        Overlay o(surface, p, palette);
        s.lay(o);
        return 1;
    }
    return 0;
}
