/*
 * (lab) Watching a game play itself (docs/TOT.md): the computer in every
 * seat, by the original's own AI.  game.human_players is empty throughout,
 * so every civ is dealt with as a computer's, and the pop-ups are off as in
 * the original's own autoplay (which only network games have).
 *
 * The show: each civ has a share of the round's time; battles, cities taken
 * and events are brought to the middle of the map until it is used up, a
 * city taken and an event always.  Nothing here calls rand() or changes the
 * game.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "tot.h"
#include "watch.h"

static const char *watch_env;           /* CIV2_WATCH, if it asks for anything */
static int watching;
static int last_round = -1;

/* The four speeds (keys 1 to 4, + and -): how long a round may show what
   happens, how long a box, a battle's place and a city taken stay, all in
   milliseconds, and whether plain steps are drawn. */
static const struct Speed { const char *name; int round, box, battle, taken, steps; } speeds[4] = {
    {"slow", 60000, 6000, 600, 2500, 1}, {"normal", 21000, 4000, 300, 1500, 1}, {"fast", 7000, 2000, 100, 700, 0},
    {"fastest", 0, 1000, 0, 0, 0}};
static int speed = 1;
static int paused, one_round;           /* one_round: pause again when the next one begins */
static int in_menu;                     /* a menu's command runs: its boxes are the watcher's */
static DWORD civ_since;                 /* when the civ's turn began to be shown */
static int spent;                       /* milliseconds of its share used */

static int begins;

void watch_init(void)
{
    const char *file = getenv("CIV2_START");
    watch_env = getenv("CIV2_WATCH");
    if (watch_env && (!*watch_env || !strcmp(watch_env, "0")))
        watch_env = 0;
    watching = watch_env != 0;
    begins = watching && file && 4 < strlen(file) && !strcasecmp(file + strlen(file) - 4, ".scn");
}

int watch_begins(void)
{
    int now = begins;
    begins = 0;
    return now;
}

int watch_on(void) { return watching && game.multiplayer == 0; }
int watch_blind(void) { return watch_on() && watch_env && !strcmp(watch_env, "exit"); }
static int blind(void) { return watch_env && !strcmp(watch_env, "exit"); }
void watch_start(void) { watching = 1; last_round = -1; paused = 0; }

void watch_stop(void)
{
    if (watch_on())
        autoplay.active = 0;
    if (!watch_env)
        watching = 0;
    last_round = -1;
    in_menu = 0;
}

static MapView *main_view(void) { return (MapView *)((i8 *)&map_views_block.map_views); }

static void show_title(void)
{
    if (blind() || !game_session_active)
        return;
    main_view()->update_title();
    main_view()->FrameWindow::draw_caption();
    main_view()->wnd_blit_surface();
}

const char *watch_title(void)
{
    static char title[200];
    char year[80], left[24] = "";
    i8 saved[sizeof textbuf.buf];
    if (!watch_on())
        return 0;
    memcpy(saved, textbuf.buf, sizeof saved);
    text_clear();
    text_append_year((int)game.year);
    snprintf(year, sizeof year, "%s", (const char *)textbuf.buf);
    memcpy(textbuf.buf, saved, sizeof saved);
    if ((game.game_flags & GAME_SCENARIO) && scenario.max_turns > 0)
        snprintf(left, sizeof left, " of %d", scenario.max_turns);
    snprintf(title, sizeof title, "%s, turn %d%s: %s (%s)", year, game.turn, left,
             game.turn_civ ? (const char *)civ_name_plural(game.turn_civ) : "Barbarians", paused ? "paused" : speeds[speed].name);
    return title;
}

/* The messages of the windows taken, so that keys, menus and drawing work. */
static void pump(void)
{
    int n = 0;
    while (win_dispatch_one_message() && ++n < 200)
        ;
}

static void wait_for(int ms)
{
    DWORD start = timeGetTime();
    if (blind())
        return;
    pump();
    while (turn_loop.active && (paused || (int)(timeGetTime() - start) < ms)) {
        pump();
        Sleep(5);
    }
}

/* Whether the civ's share of the round has time left for more of a kind that
   may use part of it (in percent). */
static int time_left(int part)
{
    return !blind() && turn_loop.active && spent < speeds[speed].round / 8 * part / 100;
}

/* The map is brought to a square, if it is not well inside already. */
static void look_at(int x, int y)
{
    MapView *view = main_view();
    RECT *client = (RECT *)&view->client_rect;
    i32 sx, sy;
    int w = rect_width(client), h = rect_height(client);
    if (view->tile_in_view(x, y)) {
        view->tile_to_screen(&sx, &sy, x, y);
        sx -= client->left;
        sy -= client->top;
        if (w / 6 < sx && sx < w - w / 4 && h / 6 < sy && sy < h - h / 4)
            return;
    }
    view->center_on(x, y);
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
        for (type = units_now = lost = 0; type < unit_type_count; type++) {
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
    if (blind())
        return;
    if (one_round) {
        one_round = 0;
        paused = 1;
    }
    map_redraw_all_views((*(i8 *)&human_civ), 1);
    status_draw_info(1);
    show_title();
    wait_for(speed == 3 ? 150 : 400);
}

void watch_civ(int civ)
{
    if (!watch_on())
        return;
    game.human_players = 0;
    autoplay.active = 1;
    spent = 0;
    if (const char *trace = getenv("CIV2_WATCH_TRACE")) {
        /* the board before each civ's turn, to compare two runs */
        char path[600];
        snprintf(path, sizeof path, "%s/%03d-%d", trace, game.turn, civ);
        tot_dump(path);
    }
    if (blind())
        return;
    if (speed != 3)
        map_redraw_all_views((*(i8 *)&human_civ), 1);   /* (what moved without being shown) */
    show_title();
    wait_for(0);
}

/* The slide of a unit to the next square.  Its own square is drawn without
   it, if it stands there alone: by the square's bit "a unit is here", put
   back as it was. */
static void slide(int unit, int x, int y, int dir)
{
    Tile *tile = tile_at(x, y);
    u8 was = tile->improvements;
    if (units[unit].next_in_stack < 0 && units[unit].prev_in_stack < 0)
        tile->improvements &= ~TILE_UNIT;
    map_animate_unit_move(unit, x, y, dir, 0xffffffff, 0xffffffff);
    tile->improvements = was;
}

void watch_move(int unit, int from_x, int from_y, int to_x, int to_y, int dir)
{
    if (!watch_on() || blind() || !speeds[speed].steps || !time_left(speed == 0 ? 70 : 35) ||
        !main_view()->tile_in_view(from_x, from_y) || !main_view()->tile_in_view(to_x, to_y))
        return;
    wait_for(0);
    slide(unit, from_x, from_y, dir);
    spent += 260;                       /* (the slide's sixteen steps) */
}

void watch_moved(int from_x, int from_y, int to_x, int to_y)
{
    if (!watch_on() || blind() || speed == 3)
        return;
    if (main_view()->tile_in_view(from_x, from_y))
        map_redraw_tile_all_views(from_x, from_y);
    if (main_view()->tile_in_view(to_x, to_y))
        map_redraw_tile_all_views(to_x, to_y);
}

int watch_battle(int attacker, int defender, int x, int y, int dir)
{
    if (!watch_on() || !time_left(100))
        return 0;
    (void)defender;
    civ_since = timeGetTime();
    look_at(x, y);
    map_redraw_tile_all_views(units[attacker].x, units[attacker].y);
    map_redraw_tile_all_views(x, y);
    wait_for(speeds[speed].battle);
    if (0 <= dir && dir < 8 && speeds[speed].steps)
        slide(attacker, units[attacker].x, units[attacker].y, dir);
    return turn_loop.active != 0;
}

void watch_battle_over(int x, int y, int from_x, int from_y, int attacker_won, int sound)
{
    if (attacker_won)
        map_animate_explosion(x, y, sound);
    else
        map_animate_explosion(from_x, from_y, sound);
    wait_for(speeds[speed].battle);
    spent += (int)(timeGetTime() - civ_since);
}

/* The dialogs that close by themselves: Dialog::on_modal_poll. */
static DWORD box_since;
static int box_ms;
static i32 poll_box(Dialog *)
{
    pump();
    Sleep(5);
    if (paused)
        box_since = timeGetTime();      /* (the time starts anew when the game goes on) */
    return !turn_loop.active || (!paused && (int)(timeGetTime() - box_since) >= box_ms);
}

int watch_dialog(Dialog *d)
{
    if (!watch_on() || !game_session_active || in_menu)
        return 0;
    if (blind()) {
        plat_log("watch: box: %s\n", d->line_list && d->line_list->text ? d->line_list->text : "");
        d->result_extra = 0;
        d->result_id = d->selected_option ? (u32)d->selected_option->id : 0;
        return 1;
    }
    if (!d->on_modal_poll) {
        box_since = timeGetTime();
        box_ms = speeds[speed].box;
        d->on_modal_poll = poll_box;
    }
    return 0;
}

/* Lines in a box of their own, at the bottom of the screen. */
static void say(const char *const *lines, int count)
{
    Dialog box(0x4000);
    box.init_default();
    box.set_width(0x1e0);
    box.set_position(0xfffffc19, (u32)-2);
    for (int i = 0; i < count && lines[i]; i++)
        box.add_line(lines[i], 0xffffffff, 0xffffffff, 0xffffffff, 0);
    box.show_modal(0);
}

void watch_city_taken(int city, int by)
{
    char text[160];
    const char *line = text;
    if (!watch_on())
        return;
    /* (the names copied: both come from the same place) */
    snprintf(text, sizeof text, "The %s take ", by ? (const char *)civ_name_plural(by) : "Barbarians");
    snprintf(text + strlen(text), sizeof text - strlen(text), "%s from the ", (const char *)cities[city].name);
    snprintf(text + strlen(text), sizeof text - strlen(text), "%s.",
             cities[city].owner ? (const char *)civ_name_plural(cities[city].owner) : "Barbarians");
    plat_log("watch: taken: %s\n", text);
    if (blind() || !speeds[speed].taken || !turn_loop.active)
        return;
    look_at(cities[city].x, cities[city].y);
    if (speed == 2)
        wait_for(speeds[speed].taken);
    else
        say(&line, 1);
}

void watch_event_text(const char *const *lines, int count)
{
    plat_log("watch: event:");
    for (int i = 0; i < count && lines[i]; i++)
        plat_log(" %s", lines[i]);
    plat_log("\n");
    if (!blind() && turn_loop.active)
        say(lines, count);
}

int watch_menu(int cmd)
{
    if (!watch_on() || !game_session_active)
        return 0;
    /* what looks and does not play: options, quit, the view, the world's
       reports, the Civilopedia (a game is not saved in the middle of a turn) */
    if (!((CMD_GAME_OPTIONS <= cmd && cmd <= CMD_PICK_MUSIC && cmd != CMD_MULTIPLAYER_OPTIONS) || cmd == CMD_QUIT || cmd == CMD_FIND_CITY ||
          (CMD_ZOOM_IN <= cmd && cmd <= CMD_CENTER_VIEW) || (CMD_WONDERS <= cmd && cmd <= CMD_SPACESHIPS) ||
          (CMD_PEDIA_ADVANCES <= cmd && cmd <= CMD_ABOUT)))
        return 1;
    in_menu++;
    return 0;
}

void watch_menu_done(void)
{
    if (in_menu > 0)
        in_menu--;
}

int watch_key(int vkey)
{
    if (!watch_on() || !game_session_active || in_menu)
        return 0;
    switch (vkey) {
    case 0x20:                          /* space, P: stop and go on */
    case 'P':
        paused = !paused;
        break;
    case 'N':                           /* one round, then stop */
        paused = 0;
        one_round = 1;
        break;
    case '1': case '2': case '3': case '4':
        speed = vkey - '1';
        break;
    case 0xbb: case 0x6b:               /* + */
        speed += speed < 3;
        break;
    case 0xbd: case 0x6d:               /* - */
        speed -= speed > 0;
        break;
    case 'Z': case 'X': case 0x10: case 0x11: case 0x12: case 0x0d: case 0x1b:
        return 0;                       /* the zoom, and what closes a box */
    default:
        return 1;                       /* (a unit's orders are nobody's here) */
    }
    show_title();
    return 1;
}

void watch_game_over(int reason)
{
    plat_log("watch: the game ends on turn %d (%d)\n", game.turn, reason);
    log_round();
    tot_dump(getenv("CIV2_WATCH_DUMP"));  /* the board at the end, for tools/tot/check_game.py */
    if (blind())
        exit(0);                        /* (a run without anyone to look at it) */
    in_menu++;                          /* the score's windows stay till the watcher closes them */
}
