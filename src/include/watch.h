/*
 * (lab) A game that plays itself, to be watched (docs/TOT.md, Watching;
 * src/game/watch.cpp): CIV2_WATCH=1 or --watch, single player.  The computer
 * has every seat and nobody is a human's civ.
 */
#ifndef CIV2_WATCH_H
#define CIV2_WATCH_H

int watch_on(void);
/* game_play_loop: a round begins (after the turn's number went up, before
   its events). */
void watch_round(void);
/* ... before a civ's turn: nobody is human, no pop-ups. */
void watch_civ(int civ);
/* What a scenario's event says. */
void watch_event_text(const char *const *lines, int count);
/* A box in a watched game that nobody looks at (CIV2_WATCH=exit): 1, answered
   with its default. */
int watch_dialog(struct Dialog *dialog);
/* The scenario's end or another: 1 if the game is to be left. */
int watch_game_over(int reason);

#endif
