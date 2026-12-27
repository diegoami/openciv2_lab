/*
 * (lab) A game that plays itself, to be watched (docs/TOT.md, Watching;
 * src/game/watch.cpp): --watch (CIV2_WATCH=1) or the last choice of a Test
 * of Time scenario's list of civilizations.  Single player.  The computer
 * has every seat and nobody is a human's civ.
 *
 * What is shown changes nothing that is played: this only draws, waits and
 * closes boxes.  A watched game and one played blind (CIV2_WATCH=exit) with
 * the same seed end the same.
 */
#ifndef CIV2_WATCH_H
#define CIV2_WATCH_H

struct Dialog;

void watch_init(void);                  /* before the first menu: CIV2_WATCH, which --watch sets */
int watch_on(void);
int watch_blind(void);                  /* nobody looks: CIV2_WATCH=exit */
int watch_begins(void);                 /* the file that is watched from the command line is a scenario, not a game under way */
void watch_start(void);                 /* from now on, till the game is left */
void watch_stop(void);
/* game_play_loop: a round begins (after the turn's number went up, before
   its events). */
void watch_round(void);
/* ... before a civ's turn: nobody is human, no pop-ups. */
void watch_civ(int civ);
/* A unit's step, before and after the unit is on its new square; a battle at
   (x, y), 1 if it is shown, and its end, the attacker's square (from_x,
   from_y).  Drawn here, not by the original's own ways of showing them: those
   mark units as seen and take them off the map, which the game then plays
   by.  A city taken; what a scenario's event says. */
void watch_move(int unit, int from_x, int from_y, int to_x, int to_y, int dir);
void watch_moved(int from_x, int from_y, int to_x, int to_y);
int watch_battle(int attacker, int defender, int x, int y, int dir);
void watch_battle_over(int x, int y, int from_x, int from_y, int attacker_won, int sound);
void watch_city_taken(int city, int by);
void watch_event_text(const char *const *lines, int count);
/* A box in a watched game: 1, answered with its default without being shown;
   else it closes by itself after a while, unless the watcher opened it. */
int watch_dialog(Dialog *dialog);
/* A menu's command begins (1: not one for a watcher) and ends. */
int watch_menu(int cmd);
void watch_menu_done(void);
/* A key pressed (a virtual key code): 1 if it was the watcher's. */
int watch_key(int vkey);
/* The map's title in a watched game, or NULL. */
const char *watch_title(void);
/* The scenario's end or another: before the windows of the score, which wait
   for the watcher; then the game is left. */
void watch_game_over(int reason);

#endif
