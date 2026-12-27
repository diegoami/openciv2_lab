/*
 * (lab) Watching a game play itself (docs/TOT.md): the computer in every
 * seat, by the original's own AI.  game.human_players is empty throughout,
 * so every civ is dealt with as a computer's, and the pop-ups are off as in
 * the original's own autoplay (which only network games have).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "tot.h"
#include "watch.h"

/* (read as the program starts, as start.cpp reads CIV2_START) */
static const char *const watch_env = getenv("CIV2_WATCH");
static int last_round = -1;

int watch_on(void)
{
    return watch_env && *watch_env && strcmp(watch_env, "0") && game.multiplayer == 0;
}

/* Each civ's cities, citizens, units and what it lost, and the count of the
   scenario's objectives: the watched game's record in the log. */
static void log_round(void)
{
    static const char *const outcomes[5] = {"decisive victory", "marginal victory", "draw", "marginal defeat", "decisive defeat"};
    int civ, type, units_now, lost;
    plat_log("watch: turn %d year %d alive %02x", game.turn, game.year, game.civs_alive);
    if ((game.game_flags & GAME_SCENARIO) && (scenario.flags[0] & 2)) {
        civ_calc_score((int)scenario.objective_civ ? scenario.objective_civ : 1);
        plat_log(" objectives %d of %d: %s", civ_score.objective_civ_value, civ_score.total_objective_value,
                 outcomes[civ_score.objective_outcome]);
    }
    plat_log("\n");
    for (civ = 0; civ < 8; civ++) {
        int cities_now = 0, citizens = 0;
        for (int city = 0; city < game.num_cities; city++) {
            if (cities[city].id && cities[city].owner == civ) {
                cities_now++;
                citizens += cities[city].size;
            }
        }
        for (type = units_now = lost = 0; type < UNIT_TYPE_COUNT; type++) {
            units_now += civs[civ].units_active[type];
            lost += civs[civ].units_lost[type];
        }
        plat_log("watch: civ %d cities %d citizens %d units %d lost %d gold %d advances %d\n", civ, cities_now, citizens,
                 units_now, lost, civs[civ].gold, civs[civ].num_advances);
    }
}

void watch_round(void)
{
    if (!watch_on() || game.turn == last_round)
        return;
    last_round = game.turn;
    log_round();
}

void watch_civ(int civ)
{
    (void)civ;
    if (!watch_on())
        return;
    game.human_players = 0;
    autoplay.active = 1;
}

void watch_event_text(const char *const *lines, int count)
{
    plat_log("watch: event:");
    for (int i = 0; i < count && lines[i]; i++)
        plat_log(" %s", lines[i]);
    plat_log("\n");
}

int watch_dialog(Dialog *d)
{
    if (!watch_on() || !game_session_active || strcmp(watch_env, "exit"))
        return 0;
    plat_log("watch: box: %s\n", d->line_list && d->line_list->text ? d->line_list->text : "");
    d->result_extra = 0;
    d->result_id = d->selected_option ? (u32)d->selected_option->id : 0;
    return 1;
}

int watch_game_over(int reason)
{
    plat_log("watch: the game ends on turn %d (%d)\n", game.turn, reason);
    log_round();
    tot_dump(getenv("CIV2_WATCH_DUMP"));  /* the board at the end, for tools/tot/check_game.py */
    if (watch_env && !strcmp(watch_env, "exit"))
        exit(0);                        /* (a run without anyone to look at it) */
    return 0;
}
