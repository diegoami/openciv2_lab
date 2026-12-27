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
    u8 may_build[80];       /* @UNITS_ADVANCED A: a bit for each civ that can build the type */
    int unit_flags[80];     /* ... G */
    int closed_terrain;     /* a bit for each @TERRAIN row nobody walks on */
    int no_stack_kills;     /* ToTPP: a beaten defender dies alone */
    int attack_loss;        /* ToTPP: citizens a city loses with a defender, and when taken */
    int capture_loss;
    int event_heap;         /* bytes for the scenario's events */
    int civ_primary[8], civ_mid[8], civ_secondary[8];   /* the civs' colours in ToT's CITIES.BMP */
};
extern TotState tot;

/* What a step costs, in the parts of a move (cosmic.road_move_mult of them);
   MGE's unless a ToT game's rules say other. */
struct TotCosts {
    int road, rail, river, alpine;
};
extern TotCosts tot_costs;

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

/* What RULES.TXT has only in ToT; after @COSMIC was read, whose
   cosmic.road_move_mult it may raise.  In MGE's games: their own values. */
void tot_load_rules(void);
int tot_may_build(int civ, int unit_type);
/* Whether the terrain is closed to units of the type. */
int tot_closed(int unit_type, int terrain);
/* A unit type's move in the parts of a move, held to what its byte holds. */
int tot_unit_move(int moves, int parts);

/* Citizens a city of a size loses where the rules say loss (1 in MGE): one at
   least stays of those that ToTPP takes besides the first.  How ToTPP treats
   a city smaller than the loss is not known. */
static inline int tot_citizens_lost(int size, int loss) { return loss <= 1 ? loss : size <= 1 ? 1 : size <= loss ? size - 1 : loss; }

#endif
