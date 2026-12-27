/*
 * (lab) The events of a Test of Time scenario (docs/TOT.md,
 * src/game/tot_events.cpp).  In a ToT game they take the place of MGE's
 * ScenarioEvents, whose list then stays empty; MGE's actions do the work.
 */
#ifndef CIV2_TOT_EVENTS_H
#define CIV2_TOT_EVENTS_H

#include <stdio.h>

/* EVENTS.TXT of the current folder; 0: there is none.  Forgets what was. */
int tot_events_load(void);
void tot_events_forget(void);
/* Whether the triggers below are ToT's: a ToT game whose events are read. */
int tot_events_on(void);

/* The start of a turn: ToT's seven phases. */
void tot_events_turn(int turn);
void tot_events_scenario_loaded(void);
void tot_events_unit_killed(int unit_type, int attacker, int defender);
void tot_events_city_taken(const char *city, int attacker, int defender);
/* 1: the two may talk. */
int tot_events_may_talk(int talker, int listener);
/* 1: the civil war may happen. */
int tot_events_schism(int civ);
void tot_events_unit_bribed(int unit_type, int briber, int owner);
/* item: a unit's type, or minus an improvement's (MGE's number) */
void tot_events_city_built(int item, int civ);
void tot_events_city_destroyed(int city, int owner);

/* What a saved game has to keep of them, after MGE's own events. */
int tot_events_write(FILE *file);
int tot_events_read(FILE *file);

/* The EVNT block of a file of ToT's own, found as the file is opened (NULL:
   it has none); whether there is one; and, once EVENTS.TXT is read, what has
   happened by it. */
void tot_events_keep(const u8 *block, size_t size);
int tot_events_saved(void);
void tot_events_resume(void);

/* CHANGETERRAIN's grounds that stay as they are, a bit each (0: none). */
extern int tot_terrain_exceptions;

#endif
