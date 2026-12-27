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
    int civ_primary[8], civ_mid[8], civ_secondary[8];   /* the civs' colours in ToT's CITIES.BMP */
};
extern TotState tot;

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

/* A sheet of the scenario's (TERRAIN1.BMP ...) in the game's own layout, its
   palette set; 0: not a ToT game, or no such sheet. */
int tot_load_sheet(DibSurface *surface, const char *filename, GamePalette *palette);
/* How much higher than MGE's a unit's picture stands, in pixels at a zoom. */
static inline int tot_unit_rise(int zoom) { return tot.tall_units ? gfx_zoom_scale(16, zoom) : 0; }

#endif
