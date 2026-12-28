/*
 * (lab) Test of Time files in the Multiplayer Gold game (docs/TOT.md,
 * src/game/tot.cpp).  Everything ToT does differently is behind tot.active,
 * which is 0 in every game of MGE's own.
 */
#ifndef CIV2_TOT_H
#define CIV2_TOT_H

#include <stdio.h>

struct TotState {
    int active;             /* the game open is a ToT scenario's, or lies in the folder of one */
    int tall_units;         /* unit_sprites are ToT's, 64 x 64: 16 pixels higher than MGE's */
    u8 may_build[TOT_UNIT_TYPES + 1];       /* @UNITS_ADVANCED A: a bit for each civ that can build the type */
    int unit_flags[TOT_UNIT_TYPES + 1];     /* ... G */
    int closed_terrain;     /* a bit for each @TERRAIN row nobody walks on */
    int no_stack_kills;     /* ToTPP: a beaten defender dies alone */
    int attack_loss;        /* ToTPP, when a city loses a defender, and when it is taken: 0 a citizen, as in MGE; 1 none; 2 never the last */
    int capture_loss;
    int maps;               /* of the file; the first is played, and nobody is on the others */
    int grounds;            /* the kinds of ground: 11, or ToTPP's 16, each with three rows of @TERRAIN */
    int civ_primary[8], civ_mid[8], civ_secondary[8];   /* the civs' colours in ToT's CITIES.BMP */
    int trade_gold, trade_science;      /* ToTPP: percent of a caravan's revenue */
    int keep_veterans;      /* ToTPP: Leonardo's Workshop leaves veterans what they are */
    int carry_over;         /* ToTPP: the shields left when something is built stay */
    int army_limit;         /* ToTPP: a computer's civ with so many military units builds no more (MGE: 512) */
    int barbarian_limit;    /* ToTPP: ... barbarians with more on a continent (MGE: 16) */
    int closed_to_air;      /* ToTPP's ImpassableAir: nobody flies over closed terrain */
};
extern TotState tot;

/* What a step costs, in the parts of a move (cosmic.road_move_mult of them);
   MGE's unless a ToT game's rules say other. */
struct TotCosts {
    int road, rail, river, alpine;      /* 0: nothing; TOT_OWN_COST: what the ground costs */
};
extern TotCosts tot_costs;
enum { TOT_OWN_COST = -1 };
static inline int tot_step(int cost, i8 ground) { return cost == TOT_OWN_COST ? ground * cosmic.road_move_mult : cost; }
/* The same where paths are sought, in quarters; no step is free there. */
static inline int tot_path_step(int cost, i8 ground) { return cost == 0 ? 1 : tot_step(cost, ground) * 4; }

/* A square's improvements where the city's bit means a city's own square, as
   ToT asks (& 0xc2 == 2): an airbase (0x42) and a transporter (0x82) have
   that bit too, and are no city, nor polluted.  MGE takes the bit as it is,
   so its airbases yield what a city's square does; MGE's games keep that. */
int tot_square(int improvements);

/* What helps a defender, in halves of its strength: MGE's numbers, unless
   ToTPP's rows of a ToT game's rules say other. */
struct TotDefence {
    int fortified, fortress, walls, coastal, aegis_air, aegis_missile, sam, sdi;
    int air_no_cover, sea_no_cover;     /* terrain and rivers do not help planes, ships */
};
extern TotDefence tot_defence;
static inline int tot_no_cover(int domain)
{
    return (domain == DOMAIN_AIR && tot_defence.air_no_cover) || (domain == DOMAIN_SEA && tot_defence.sea_no_cover);
}

/* The groups of advances (@CIVILIZE2) and what each leader may do with them
   (@LEADERS2, EnableTechnology); in MGE's games every advance is free. */
enum { TOT_FREE, TOT_NOT_STUDIED, TOT_NOT_HAD };        /* 1: neither studied nor found in a hut; 2: not to be had */
int tot_advance_state(int civ, int advance);
void tot_set_advance_state(int civ, int advance, int state);
/* Whether two civs cannot pass an advance on: ToT asks of both (0x4a2111). */
static inline int tot_advance_kept(int civ, int civ2, int advance)
{
    return tot_advance_state(civ, advance) == TOT_NOT_HAD || tot_advance_state(civ2, advance) == TOT_NOT_HAD;
}
/* The states, a byte for each of 8 groups of 48 leaders, for saved games. */
extern u8 tot_states[48][8];
/* At the end of loading a game: the states a file of ToT's has. */
void tot_after_load(void);

/* A file whose version word (just read) is ToT's: the same game as a file of
   MGE's version 0x2c, standing behind its version word; *version is set to
   that.  The file given is closed.  NULL: it cannot be held (the reason in
   the log), and *version is as it was. */
FILE *tot_open_save(FILE *file, uint *version);
/* Whether the version word is one of ToT's. */
int tot_version(uint version);
/* The switch, as the rules are loaded (rules_load, which every game begins
   with): on after tot_open_save, and for a scenario's folder whose RULES.TXT
   has a section only ToT has; else off. */
void tot_select(void);
/* CIV2_TOT_DUMP=FILE: the loaded game as text, to compare with another
   reader of the same file (tools/tot/compare_load.sh). */
void tot_dump_loaded(void);
void tot_dump(const char *path);

/* A sheet of the scenario's (TERRAIN1.BMP ...) in the game's own layout, its
   palette set; 0: not a ToT game, or no such sheet. */
int tot_load_sheet(DibSurface *surface, const char *filename, GamePalette *palette);
/* How much higher than MGE's a unit's picture stands, in pixels at a zoom. */
static inline int tot_unit_rise(int zoom) { return tot.tall_units ? gfx_zoom_scale(16, zoom) : 0; }

/* The grounds past MGE's eleven, and the pictures over the ground (woods,
   hills ...) that MGE's sheet has no place for (ToTPP's @OVERLAYS). */
struct TotGround {
    Sprite base, resource[2], blend[4];
    Sprite over[16];
    int over_count, over_height;        /* 0: none, or MGE's own sprite */
};
extern TotGround tot_grounds[16];
/* The blends of those grounds into their neighbours, by MGE's mask, on the
   sheet's surface; called where MGE makes its own. */
void tot_ground_blends(Sprite *mask);
void tot_draw_over(DibSurface *surface, int terrain, int variant, int x, int y, int zoom);
static inline Sprite *tot_ground_sprite(int terrain)
{
    return terrain < TERRAIN_COUNT ? &terrain_base_sprites_block.terrain_base_sprites[terrain] : &tot_grounds[terrain].base;
}
static inline Sprite *tot_resource_sprite(int terrain, int which)
{
    return terrain < TERRAIN_COUNT ? &city_down_arrow_sprite_block.terrain_resource_sprites[terrain][which] : &tot_grounds[terrain].resource[which];
}
/* A ground's number by the abbreviation it has when ToTPP adds it (Bbb to
   Fff); -3: none, always in MGE. */
int tot_ground_abbrev(const char *abbrev);
/* map_tiles_valid where there are sixteen grounds. */
int tot_tiles_valid(void);
/* The place in terrain_types of MGE's record (a ground, or 11 and 22 past it
   for its two resources). */
static inline int tot_record(int record)
{
    return tot.grounds == TERRAIN_COUNT || record < TERRAIN_COUNT ? record : record / TERRAIN_COUNT * tot.grounds + record % TERRAIN_COUNT;
}

/* save_read_units_cities for a ToT game: MGE's form with ToT's unit types. */
int tot_read_units_cities(FILE *file);
/* The picture after those of the types, for the barbarians' leader. */
static inline int tot_special_unit(void) { return unit_type_count < 80 ? 80 : unit_type_count; }

/* error_report for a line of the rules; ToT tells it and reads on (its 0x546fe8). */
void tot_rules_error(uint error, int module, const char *line, i32 a, i32 b);

/* What RULES.TXT has only in ToT; after @COSMIC was read, whose
   cosmic.road_move_mult it may raise.  In MGE's games: their own values. */
void tot_load_rules(void);
int tot_may_build(int civ, int unit_type);
/* Whether the terrain is closed to units of the type. */
int tot_closed(int unit_type, int terrain);
/* A unit type's move in the parts of a move, held to what its byte holds. */
int tot_unit_move(int moves, int parts);

/* Citizens a city of a size loses under a rule above (ToTPP's 0x10003e5b). */
static inline int tot_citizens_lost(int size, int rule) { return rule == 1 ? 0 : rule == 2 ? size > 1 : 1; }

#endif
