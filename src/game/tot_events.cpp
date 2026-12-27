/*
 * (lab) The event language of Test of Time, as far as scenarios with one map
 * use it (docs/TOT.md).
 *
 * What the words mean is Macro.txt, which comes with the game, and ToTEngine's
 * reading of the original program; the reader, the turn's phases, flags,
 * @AND, delays and the talk clauses follow its files
 * crates/tot-kit/src/events.rs and crates/engine/src/{events,negotiation,
 * no_schism,effects}.rs:
 *
 *   ToTEngine, MIT License, Copyright (c) 2026 Diego Amicabile
 *
 *   Permission is hereby granted, free of charge, to any person obtaining a
 *   copy of this software and associated documentation files (the
 *   "Software"), to deal in the Software without restriction, including
 *   without limitation the rights to use, copy, modify, merge, publish,
 *   distribute, sublicense, and/or sell copies of the Software, and to
 *   permit persons to whom the Software is furnished to do so, subject to
 *   the following conditions:
 *
 *   The above copyright notice and this permission notice shall be included
 *   in all copies or substantial portions of the Software.
 *
 *   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 *   OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 *   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 *   IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 *   CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 *   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 *   SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * The addresses are civ2.bak's, Test of Time 1.1, by way of ToTEngine's
 * docs/evidence.  The original program does not run in the lab.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "game.h"
#include "tot.h"
#include "tot_events.h"
#include "watch.h"

typedef std::string Str;
enum { ANYBODY = -2, NOBODY = -1, TRIGGER_WHO = -3, TRIGGER_WHOM = -4, SOMEBODY = -5, EVERYBODY = -6 };

/* A trigger or an action with its lines. */
struct Command {
    Str word;
    std::vector<std::pair<Str, Str>> params;    /* key=value */
    std::vector<Str> lines;                     /* what has no "=" */
    std::vector<int> points;                    /* x, y of locations, maprect */
    std::vector<int> moveto;
    std::vector<Str> text;

    const char *get(const char *key) const
    {
        for (const auto &p : params)
            if (!strcasecmp(p.first.c_str(), key))
                return p.second.c_str();
        return NULL;
    }
    int number(const char *key, int none) const
    {
        const char *v = get(key);
        return v ? atoi(v) : none;
    }
    bool has(const char *line) const
    {
        for (const auto &l : lines)
            if (!strcasecmp(l.c_str(), line))
                return true;
        return false;
    }
};

/* Whom the event is about: TriggerAttacker and TriggerDefender (or TriggerReceiver). */
struct Parties { int who, whom; };

struct TotEvent {
    Command trigger[2];
    int halves = 1;
    std::vector<Command> actions;
    bool done = false;                  /* a JustOnce that has run */
    bool active[2] = {false, false};    /* the halves of an @AND since the last turn began */
    int town[2] = {-1, -1};             /* CityDestroyed's city */
    int unit[2] = {ANYBODY, ANYBODY};   /* UnitKilled's type, looked up once */
    int words[2][2];                    /* Negotiation: talker and listener of each half, a mask or a civ */
};

struct Waiting { int event, turns; Parties p; };

static std::vector<TotEvent> events;
static std::vector<Waiting> waiting;
static bool loaded, flags_begun;
static u32 civ_flags[8], lasting;
int tot_terrain_exceptions;

static Str trimmed(const char *s)
{
    size_t n;
    while (*s == ' ' || *s == '\t')
        s++;
    n = strlen(s);
    while (n && (u8)s[n - 1] <= ' ')
        n--;
    return Str(s, n);
}

static bool is(const Str &a, const char *b) { return !strcasecmp(a.c_str(), b); }

static bool is_modifier(const Str &w)
{
    static const char *const names[] = {"JUSTONCE", "CONTINUOUS", "RANDOMIZE", "INCAPITAL", "COLLAPSE", "NOCOLLAPSE"};
    for (const char *n : names)
        if (is(w, n))
            return true;
    return false;
}

static bool yes(const char *v)
{
    return v && (!strcasecmp(v, "yes") || !strcasecmp(v, "true") || !strcasecmp(v, "on"));
}

/* On or Set: 1; Off or Clear: 0; else -1. */
static int state_on(const char *v)
{
    return !v ? -1 : !strcasecmp(v, "on") || !strcasecmp(v, "set") ? 1 : !strcasecmp(v, "off") || !strcasecmp(v, "clear") ? 0 : -1;
}

/* A mask: 0b..., 0x... or a number. */
static u32 mask_value(const char *v)
{
    if (v[0] == '0' && (v[1] | 32) == 'b')
        return strtoul(v + 2, NULL, 2);
    if (v[0] == '0' && (v[1] | 32) == 'x')
        return strtoul(v + 2, NULL, 16);
    return strtoul(v, NULL, 10);
}

/* The numbers of a line "x,y,x,y ...". */
static void numbers(const Str &line, std::vector<int> &out)
{
    const char *s = line.c_str();
    char *end;
    while (*s) {
        long v = strtol(s, &end, 10);
        if (end == s) {
            s++;
            continue;
        }
        out.push_back(v);
        s = end;
    }
}

/* ANYBODY is a wildcard, and ANYONE is nobody (0x4d1240). */
static int civ_named(const char *name)
{
    if (!name)
        return NOBODY;
    if (!strcasecmp(name, "SOMEBODY"))
        return SOMEBODY;
    if (!strcasecmp(name, "EVERYBODY"))
        return EVERYBODY;
    return events_parse_civ(name);
}

static int meant(int civ, const Parties &p) { return civ == TRIGGER_WHO ? p.who : civ == TRIGGER_WHOM ? p.whom : civ; }
static bool lives(int civ) { return 0 <= civ && civ < 8 && (game.civs_alive >> civ & 1); }

/* The words nothing is done for, each told once. */
static void not_done(const Str &word, const char *what)
{
    static std::vector<Str> told;
    if (strchr("0123456789", word.c_str()[0]))         /* a place after the tenth */
        return;
    for (const auto &t : told)
        if (is(t, word.c_str()))
            return;
    told.push_back(word);
    plat_log("tot: events: %s %s is not done here\n", what, word.c_str());
}

/* ---- reading ---- */

static void add_line(Command &o, const Str &line)
{
    size_t eq = line.find('=');
    if (eq == Str::npos)
        o.lines.push_back(line);
    else if (!o.get(trimmed(line.substr(0, eq).c_str()).c_str()))       /* the first of two counts */
        o.params.push_back({trimmed(line.substr(0, eq).c_str()), trimmed(line.c_str() + eq + 1)});
}

static bool next_line(FILE *f, Str &line)
{
    char part[512];
    if (!_fgets(part, sizeof part, f))
        return false;
    line = trimmed(part);
    return true;
}

/* Whether a map's number, cut to the file's last map (0x566a30), is not the first map's. */
static bool on_other_map(int map) { return 0 < map && 1 < tot.maps; }

/* The action that lines with "=" belong to: the last that is no modifier. */
static Command *last_action(TotEvent &e)
{
    for (size_t i = e.actions.size(); i-- > 0;)
        if (!is_modifier(e.actions[i].word))
            return &e.actions[i];
    return NULL;
}

/* A line between @THEN and @ENDIF, and what it takes with it. */
static void read_action(FILE *f, TotEvent &e, Str line)
{
    Command *last = last_action(e);
    if (last && last->lines.empty() && (is(last->word, "PLAYAVIFILE") || is(last->word, "PLAYWAVEFILE") || is(last->word, "PLAYCDTRACK"))) {
        last->lines.push_back(line);
        return;
    }
    if (last && is(line, "LOCATIONS")) {
        /* ten lines at the most, whatever they are: without EndLocations it reads on over the next event (0x4d7fc4) */
        std::vector<int> places(20, 0);
        size_t n = 0;
        for (int i = 0; i < 10 && next_line(f, line) && !is(line, "ENDLOCATIONS"); i++) {
            std::vector<int> xy;
            if (!strchr("0123456789+-", line.c_str()[0]) || line.empty())
                continue;
            numbers(line, xy);              /* x,y or x,y,map */
            if (3 <= xy.size() && on_other_map(xy[2]))
                xy[0] = xy[1] = -2;         /* no square of this map */
            xy.resize(2, 0);
            if ((xy[0] ^ xy[1]) & 1)        /* no square is there: 0x4d807c */
                xy[0] &= ~1, xy[1] &= ~1;
            places[2 * i] = xy[0];
            places[2 * i + 1] = xy[1];
            n++;
        }
        places.resize(2 * n);
        last->points = places;
        return;
    }
    if (last && (is(line, "MAPRECT") || is(line, "MOVETO"))) {
        std::vector<int> &to = is(line, "MAPRECT") ? last->points : last->moveto;
        while (next_line(f, line) && (line.empty() || line[0] == ';'))
            ;
        numbers(line, to);
        return;
    }
    if (last && line.find('=') != Str::npos) {
        add_line(*last, line);
        return;
    }
    if (is_modifier(line) && last)
        last->lines.push_back(line);
    Command o;
    o.word = line;
    if (is(line, "TEXT")) {
        char part[512];
        while (_fgets(part, sizeof part, f)) {
            Str t = trimmed(part);
            if (is(t, "ENDTEXT"))
                break;
            if (o.text.empty() && is(t, "No Broadcast") && o.lines.empty())
                o.lines.push_back(t);
            else
                o.text.push_back(t);
        }
    }
    e.actions.push_back(o);
}

/* A side of a talk clause: its mask, or its civ. */
static int talk_word(const Command &t, const char *side)
{
    const char *mask = t.get((Str(side) + "mask").c_str());
    if (mask)
        return strtoul(mask[0] == '0' && (mask[1] | 32) == 'b' ? mask + 2 : mask, NULL, 2);
    int civ = civ_named(t.get(side));
    return civ == ANYBODY || 0 <= civ ? civ : -7;
}

static int city_named(const char *name)
{
    for (int i = 0; name && i < game.num_cities; i++)
        if (cities[i].id != 0 && !__strcmpi(cities[i].name, (char *)name))
            return i;
    return -1;
}

void tot_events_forget(void)
{
    events.clear();
    waiting.clear();
    loaded = flags_begun = false;
    memset(civ_flags, 0, sizeof civ_flags);
    lasting = 0;
}

int tot_events_on(void) { return tot.active && loaded; }

int tot_events_load(void)
{
    static const char *const triggers[] = {"UNITKILLED", "CITYTAKEN", "TURN", "TURNINTERVAL", "NEGOTIATION", "SCENARIOLOADED",
        "RANDOMTURN", "NOSCHISM", "RECEIVEDTECHNOLOGY", "CHECKFLAG", "BRIBEUNIT", "CITYPRODUCTION", "CITYDESTROYED"};
    enum { BETWEEN, TRIGGER, ACTIONS } state = BETWEEN;
    Str line;
    int half = 0;
    FILE *f = _fopen("EVENTS.TXT", "rt");

    tot_events_forget();
    if (!f)
        return 0;
    while (next_line(f, line) && !is(line, "@ENDEVENTS")) {
        if (line.empty() || line[0] == ';')
            continue;
        /* the words with @ count wherever they stand (0x4d3e44): an event is there from its @IF on, though the one before
           it has no @ENDIF, and a second @THEN goes on with the last */
        if (line[0] == '@') {
            if (is(line, "@IF")) {
                events.push_back(TotEvent());
                state = TRIGGER;
                half = 0;
            }
            else if (is(line, "@THEN") && !events.empty())
                state = ACTIONS;
            else if (is(line, "@ENDIF"))
                state = BETWEEN;
            else if (is(line, "@INITFLAG"))
                flags_begun = true;
            else if (is(line, "@AND") && state == TRIGGER && !half) {
                events.back().halves = 2;
                half = 1;
            }
        }
        else if (state == TRIGGER) {
            Command &t = events.back().trigger[half];
            if (t.word.empty())
                t.word = line;
            else
                add_line(t, line);
        }
        else if (state == ACTIONS)
            read_action(f, events.back(), line);
    }
    for (TotEvent &e : events) {
        for (half = 0; half < e.halves; half++) {
            const Command &t = e.trigger[half];
            bool known = false;
            for (const char *n : triggers)
                known |= is(t.word, n);
            if (!known)
                not_done(t.word, "the trigger");
            if (is(t.word, "UNITKILLED") && t.get("unit"))
                e.unit[half] = events_parse_unit_type(t.get("unit"));      /* a name means the first type that bears it (0x4d13ca) */
            if (is(t.word, "CITYDESTROYED"))
                e.town[half] = city_named(t.get("city"));
            if (is(t.word, "NEGOTIATION")) {
                e.words[half][0] = talk_word(t, "talker");
                e.words[half][1] = talk_word(t, "listener");
            }
        }
    }
    _fclose(f);
    loaded = true;
    plat_log("tot: %d events%s\n", (int)events.size(), flags_begun ? ", with flags" : "");
    return 1;
}

/* ---- acting ---- */

/* Whether ToT may put a unit there (0x4d227e): MGE's rule, and ground open to units. */
static bool may_stand(int type, int civ, int x, int y)
{
    int city, owner, terrain;
    if (!map_in_bounds(x, y))
        return false;
    terrain = tile_terrain(x, y);
    if ((tot.closed_terrain >> terrain & 1) && !(tot.unit_flags[type] & 0x10))
        return false;
    city = city_at(x, y);
    if (unit_types[type].domain == DOMAIN_SEA)
        return tile_is_ocean(x, y) || (city != -1 && (cities[city].flags & CITYF_COASTAL) && cities[city].owner == civ);
    if (tile_is_ocean(x, y) && unit_types[type].domain != DOMAIN_AIR)
        return false;
    if (city != -1 && cities[city].owner != civ)
        return false;
    owner = tile_unit_owner(x, y);
    return owner == -1 || owner == civ;
}

/* CREATEUNIT (0x4d2102). */
static void create_unit(const Command &a, const Parties &p)
{
    int type = a.get("unit") ? events_parse_unit_type(a.get("unit")) : -1;
    int civ = meant(civ_named(a.get("owner")), p), count = (i8)a.number("count", 1);
    int places = a.points.size() / 2, home, i, k, unit;
    const char *town = a.get("homecity");
    int capital = -1;

    if (type < 0 || !lives(civ)) {
        if (type < 0)
            plat_log("tot: events: no unit is called %s\n", a.get("unit") ? a.get("unit") : "?");
        return;
    }
    home = town ? city_named(town) : -1;
    if (home != -1 && cities[home].owner != civ)
        home = -1;
    if (a.has("INCAPITAL"))
        for (i = 0; i < game.num_cities && capital == -1; i++)
            if (cities[i].id != 0 && cities[i].owner == civ && city_has_improvement(i, IMP_PALACE))
                capital = i;
    if (capital != -1 && unit_types[type].domain == DOMAIN_SEA && !(cities[capital].flags & CITYF_COASTAL))
        capital = -1;
    if (count == 0 && !a.get("count"))
        count = 1;
    for (i = 0; i < count; i++) {
        k = a.has("RANDOMIZE") && 1 < places ? crt_rand_at("tot_events_create_unit") % places : 0;
        while (k < places && !may_stand(type, civ, a.points[2 * k], a.points[2 * k + 1]))
            k++;
        if (capital == -1 && k >= places)
            return;
        unit = unit_create(type, civ, capital != -1 ? cities[capital].x : a.points[2 * k], capital != -1 ? cities[capital].y : a.points[2 * k + 1]);
        if (unit == -1)
            return;
        if (yes(a.get("veteran")))
            units[unit].flags |= UNITF_VETERAN;
        units[unit].home_city = (i8)home;
    }
}

/* TAKETECHNOLOGY (0x567ab4): the advance's bit only; with Collapse those that rest on it first. */
static void take_advance(int civ, int advance, bool collapse)
{
    if (!civ_has_advance(civ, advance))
        return;
    civs[civ].advances[advance >> 3] &= ~(1 << (advance & 7));          /* (also so that a circle ends) */
    for (int i = 0; collapse && i < ADV_COUNT; i++)
        if (advances[i].preq[0] == advance || advances[i].preq[1] == advance)
            take_advance(civ, i, true);
}

/* BESTOWIMPROVEMENT (0x575159): the best city by size, with three for the
   capital and one a wonder; ToT's numbers, of which 35 is the Transporter. */
static void bestow(const Command &a, const Parties &p)
{
    int item = a.number("improvement", 0), civ = meant(civ_named(a.get("race")), p), i, w, rank;
    std::vector<std::pair<int, int>> rated;
    if (item < 1 || 67 < item || (35 <= item && item < 40) || (civ != ANYBODY && !lives(civ)))
        return;
    if (40 <= item && game.wonder_city[item - 40] != -1)
        return;
    for (i = 0; i < game.num_cities; i++) {
        if (cities[i].id == 0 || (civ != ANYBODY && cities[i].owner != civ))
            continue;
        rank = cities[i].size + (yes(a.get("capital")) && city_has_improvement(i, IMP_PALACE) ? 3 : 0);
        for (w = 0; yes(a.get("wonders")) && w < WONDER_COUNT; w++)
            rank += game.wonder_city[w] == i;
        size_t at = 0;
        while (at < rated.size() && rank <= rated[at].first)
            at++;
        rated.insert(rated.begin() + at, {rank, i});
    }
    size_t place = a.has("RANDOMIZE") ? crt_rand_at("tot_events_bestow") % 10 : 0;
    if (rated.size() <= place)
        return;
    i = rated[place].second;
    if (40 <= item) {
        game.wonder_city[item - 40] = (i16)i;
        return;
    }
    /* where it stands already, the city slots 0 to 9 after it, whosever they are */
    for (w = 0; w < 10 && city_has_improvement(i, item); w++)
        i = (i + 1) % 10;
    if (w == 10 || game.num_cities <= i || cities[i].id == 0)
        return;
    if (item == IMP_PALACE)
        for (w = 0; w < game.num_cities; w++)
            if (cities[w].id != 0 && cities[w].owner == cities[i].owner)
                cities[w].improvements[IMP_PALACE >> 3] &= ~(1 << (IMP_PALACE & 7));
    cities[i].improvements[item >> 3] |= 1 << (item & 7);
}

/* FLAG (0x5757b7). */
static void set_flags(const Command &a, bool continuous, const Parties &p)
{
    int on = state_on(a.get("state")), who = a.get("who") ? meant(civ_named(a.get("who")), p) : EVERYBODY, c;
    u32 bits = a.get("mask") ? mask_value(a.get("mask")) : a.get("flag") ? 1u << (a.number("flag", 0) & 31) : 0;
    if (!flags_begun || on < 0 || !bits)
        return;
    for (c = 0; c < 8; c++) {
        if (c != who && !(who == EVERYBODY && c))
            continue;
        civ_flags[c] = on ? civ_flags[c] | bits : civ_flags[c] & ~bits;
    }
    /* one word for all civs: the flags that outlast the turn */
    lasting = on && continuous ? lasting | bits : lasting & ~bits;
}

/* Negotiator (0x5759da): the bit of the civ's leader in every clause. */
static void negotiator(const Command &a, const Parties &p)
{
    int civ = meant(civ_named(a.get("who")), p), on = state_on(a.get("state"));
    const char *type = a.get("type");
    int side = !type ? -1 : !strcasecmp(type, "talker") ? 0 : !strcasecmp(type, "listener") ? 1 : -1;
    if (civ < 0 || 7 < civ || on < 0 || side < 0)
        return;
    int bit = 1 << (civs[civ].tribe & 31);
    for (TotEvent &e : events)
        for (int half = 0; half < e.halves; half++)
            if (is(e.trigger[half].word, "NEGOTIATION"))
                e.words[half][side] = on ? e.words[half][side] | bit : e.words[half][side] & ~bit;
}

/* MGE's own action, given what it reads of an event's record. */
static void rectangle(const Command &a, i32 *rect)
{
    for (int i = 0; i < 8; i++)
        rect[i] = i < (int)a.points.size() ? a.points[i] : 0;
}

static void show_text(const Command &a, const Parties &p, ScenarioEvent &r, ScenarioEvents *mge)
{
    /* No Broadcast: for the civ that set it off */
    if (a.has("No Broadcast") && p.who != human_civ[0] && !watch_on())
        return;
    /* (what a civ is told each turn, as in the Roman Civil Wars, the watcher is told once) */
    if (a.has("No Broadcast") && watch_on() && !a.text.empty()) {
        static std::vector<Str> told;
        for (const Str &t : told)
            if (t == a.text[0])
                return;
        told.push_back(a.text[0]);
    }
    if (20 < a.text.size())
        plat_log("tot: events: a text of %d lines is cut to 20\n", (int)a.text.size());
    for (int i = 0; i < 20 && i < (int)a.text.size(); i++)
        r.text[i] = (char *)a.text[i].c_str();
    mge->action_text(&r);
}

static void run(size_t index, const Parties &p, bool delayed);

/* An event has fired. */
static void run(size_t index, const Parties &p, bool delayed)
{
    /* the order of an event's actions, whatever theirs in the file (Macro.txt) */
    static const char *const order[] = {"PLAYWAVEFILE", "PLAYAVIFILE", "PLAYCDTRACK", "CREATEUNIT", "MOVEUNIT", "TRANSPORT", "CHANGETERRAIN",
        "MAKEAGGRESSION", "CHANGEMONEY", "DESTROYACIVILIZATION", "GIVETECHNOLOGY", "TAKETECHNOLOGY", "ENABLETECHNOLOGY", "TEXT", "DONTPLAYWONDERS",
        "MODIFYREPUTATION", "BESTOWIMPROVEMENT", "ENDGAMEOVERRIDE", "ENDGAME", "FLAG", "NEGOTIATOR"};
    ScenarioEvents *mge = (ScenarioEvents *)&unit_types_block.scenario_events;
    const Command *found[sizeof order / sizeof *order] = {0};
    bool once = false, continuous = false, collapse = false;
    int delay = 0;

    /* (its record has one place for each kind of action: the last of two counts) */
    for (const Command &a : events[index].actions) {
        /* (MGE writes HasTriggered; ToT's program does not have the word and reads on: Hannibal's 19 such events happen) */
        /* (No Broadcast is read inside Text only, 0x4d7417: a line before it, as in the Roman Civil Wars, does nothing) */
        bool known = is(a.word, "HASTRIGGERED") || is(a.word, "No Broadcast") || is(a.word, "ENDLOCATIONS") || is(a.word, "DELAY") || is(a.word, "DELAYPERFLAG");
        once |= is(a.word, "JUSTONCE");
        continuous |= is(a.word, "CONTINUOUS");
        collapse |= is(a.word, "COLLAPSE");
        if (is(a.word, "DELAY"))
            delay = a.number("delay", 0);
        if (is(a.word, "DELAYPERFLAG")) {       /* Macro.txt; not looked up in the original */
            u32 all = 0;
            for (int c = 0; c < 8; c++)
                all |= civ_flags[c];
            delay = a.number("basedelay", 0) + a.number("perflagdelay", 0) * __builtin_popcount(all & (a.get("mask") ? mask_value(a.get("mask")) : 0));
        }
        for (size_t k = 0; k < sizeof order / sizeof *order; k++)
            if (is(a.word, order[k]))
                found[k] = &a, known = true;
        if (!known && !is_modifier(a.word))
            not_done(a.word, "the action");
    }
    if (!delayed && events[index].done)
        return;
    if (once)
        events[index].done = true;      /* before its actions (0x4d3ae8) */
    if (!delayed && 0 < delay) {
        waiting.push_back({(int)index, delay, p});
        return;
    }
    for (size_t k = 0; k < sizeof order / sizeof *order; k++) {
        if (!found[k])
            continue;
        const Command &a = *found[k];
        const char *w = order[k];
        ScenarioEvent r;
        memset(&r, 0, sizeof r);
        r.who_civ = p.who;
        r.whom_civ = p.whom;
        if (!strcmp(w, "PLAYWAVEFILE")) {
            r.wave_file = a.lines.empty() ? NULL : (char *)a.lines[0].c_str();
            mge->action_play_wave(&r);
        }
        else if (!strcmp(w, "PLAYCDTRACK")) {
            r.cd_track = a.lines.empty() ? 0 : atoi(a.lines[0].c_str());
            mge->action_play_cd(&r);
        }
        else if (!strcmp(w, "CREATEUNIT"))
            create_unit(a, p);
        else if (!strcmp(w, "MOVEUNIT")) {
            const char *n = a.get("numbertomove");
            if (on_other_map(a.number("map", 0)) || !a.get("unit") || a.points.size() < 8 || a.moveto.size() < 2 || !n)
                continue;
            r.move_owner_civ = civ_named(a.get("owner"));
            r.move_unit_type = events_parse_unit_type(a.get("unit"));
            r.move_count = !strcasecmp(n, "all") ? -2 : atoi(n);
            rectangle(a, r.move_rect);
            r.move_to_x = a.moveto[0];
            r.move_to_y = a.moveto[1];
            if (0 <= meant(r.move_owner_civ, p))
                mge->action_move_unit(&r);
        }
        else if (!strcmp(w, "CHANGETERRAIN")) {
            int t = a.number("terraintype", -1);
            if (on_other_map(a.number("map", 0)) || a.points.size() < 8 || t < 0 || tot.grounds <= t)
                continue;
            r.terrain_type = t;
            rectangle(a, r.terrain_rect);
            tot_terrain_exceptions = a.get("exceptionmask") ? mask_value(a.get("exceptionmask")) : 0;
            mge->action_change_terrain(&r);
            tot_terrain_exceptions = 0;
        }
        else if (!strcmp(w, "MAKEAGGRESSION")) {
            r.aggression_who_civ = civ_named(a.get("who"));
            r.aggression_whom_civ = civ_named(a.get("whom"));
            if (meant(r.aggression_who_civ, p) != meant(r.aggression_whom_civ, p))
                mge->action_make_aggression(&r);
        }
        else if (!strcmp(w, "CHANGEMONEY")) {
            r.money_receiver_civ = civ_named(a.get("receiver"));
            r.money_amount = (i16)a.number("amount", 0);        /* a signed word (0x4d1a81) */
            mge->action_change_money(&r);
        }
        else if (!strcmp(w, "DESTROYACIVILIZATION")) {
            r.destroy_civ = civ_named(a.get("whom"));
            mge->action_destroy_civ(&r);
        }
        else if (!strcmp(w, "GIVETECHNOLOGY")) {
            r.give_tech_civ = civ_named(a.get("receiver"));
            r.give_tech = a.number("technology", -1);
            if (0 <= r.give_tech && r.give_tech < ADV_COUNT)
                mge->action_give_tech(&r);
        }
        else if (!strcmp(w, "TAKETECHNOLOGY")) {
            int civ = meant(civ_named(a.get("whom")), p), advance = a.number("technology", -1);
            if (0 < civ && lives(civ) && 0 <= advance && advance < ADV_COUNT && advance != ADV_FUTURE_TECH)
                take_advance(civ, advance, collapse);
        }
        else if (!strcmp(w, "ENABLETECHNOLOGY")) {              /* 0x567ba2: the state of the advance's whole group */
            int civ = meant(civ_named(a.get("whom")), p), state = a.number("value", 0), c;
            for (c = 1; c < 8; c++)
                if ((c == civ || civ == EVERYBODY) && lives(c) && TOT_FREE <= state && state <= TOT_NOT_HAD) {
                    tot_set_advance_state(c, a.number("technology", -1), state);
                    plat_log("tot: events: the group of advance %d is now %d for civ %d\n", a.number("technology", -1), tot_advance_state(c, a.number("technology", -1)), c);
                }
        }
        else if (!strcmp(w, "TEXT"))
            show_text(a, p, r, mge);
        else if (!strcmp(w, "DONTPLAYWONDERS"))
            mge->action_dont_play_wonders(&r);
        else if (!strcmp(w, "MODIFYREPUTATION")) {
            /* added to a byte, though Macro.txt says it is set (0x5755fc) */
            int civ = meant(civ_named(a.get("who")), p), other = meant(civ_named(a.get("whom")), p);
            if (!lives(civ))
                continue;
            if (a.get("whom") && a.get("modifier")) {
                if (lives(other))
                    civs[civ].attitude[other] += a.number("modifier", 0);
            }
            else if (a.get("betray"))
                civs[civ].reputation += a.number("betray", 0);
        }
        else if (!strcmp(w, "BESTOWIMPROVEMENT"))
            bestow(a, p);
        else if (!strcmp(w, "ENDGAME")) {
            game.game_flags |= GAME_WON;
            game_over_reason = 5;
        }
        else if (!strcmp(w, "FLAG"))
            set_flags(a, continuous, p);
        else if (!strcmp(w, "NEGOTIATOR"))
            negotiator(a, p);
        else
            not_done(a.word, "the action");
    }
}

/* ---- firing ---- */

/* One half has come true.  Both halves of an @AND must have, since the
   turn began or by Continuous (0x575cbe). */
static void fire(size_t index, int half, const Parties &p)
{
    TotEvent &e = events[index];
    if (e.done)
        return;
    if (e.halves == 2) {
        e.active[half] = true;
        if (!e.active[1 - half])
            return;
    }
    run(index, p, false);
}

/* Whether a civ is the one a trigger's line names; without the line anyone is. */
static bool party(const Command &t, const char *key, int civ)
{
    int named = t.get(key) ? civ_named(t.get(key)) : ANYBODY;
    return named == ANYBODY || named == civ;
}

template <class F> static void each(const char *word, F f)
{
    for (size_t i = 0; i < events.size(); i++)
        for (int half = 0; half < events[i].halves; half++)
            if (is(events[i].trigger[half].word, word))
                f(i, half, events[i].trigger[half]);
}

static bool just_once(const TotEvent &e)
{
    for (const Command &a : e.actions)
        if (is(a.word, "JUSTONCE"))
            return true;
    return false;
}

/* CHECKFLAG (0x574c3e): as many of the flags asked for as Threshold or Count says, one at least. */
static bool flags_met(const Command &t, u32 word)
{
    u32 mask = t.get("mask") ? mask_value(t.get("mask")) : t.get("flag") && (u32)t.number("flag", -1) < 32 ? 1u << t.number("flag", 0) : 0;
    int all = __builtin_popcount(mask), hits = __builtin_popcount(mask & word);
    int need = t.number(t.get("threshold") ? "threshold" : "count", 1);
    if (!mask)
        return false;
    if (state_on(t.get("state")) != 1)
        hits = all - hits;
    return (need < 1 ? 1 : all < need ? all : need) <= hits;
}

static void check_flags(void)
{
    if (!flags_begun)
        return;
    each("CHECKFLAG", [](size_t i, int half, const Command &t) {
        int who = civ_named(t.get("who")), advance = t.number("technology", -1), c;
        u32 all = 0;
        if (events[i].done)
            return;
        if (who == SOMEBODY) {
            for (c = 1; c < 8; c++)
                if (flags_met(t, civ_flags[c]))
                    fire(i, half, {c, 0});
        }
        else if (who == EVERYBODY) {
            for (c = 1; c < 8; c++)
                all |= civ_flags[c];
            if (flags_met(t, all))
                fire(i, half, {0, 0});
        }
        /* technology= of a civ named: only while it has the advance (Macro.txt) */
        else if (0 < who && (advance < 0 || civ_has_advance(who, advance)) && flags_met(t, civ_flags[who]))
            fire(i, half, {who, 0});
    });
    for (u32 &f : civ_flags)
        f &= lasting;
}

/* The seven phases of a turn's start (0x47451b): @AND lapses, delays count
   down, Turn, TurnInterval, RandomTurn, ReceivedTechnology, CheckFlag. */
void tot_events_turn(int turn)
{
    for (TotEvent &e : events) {
        if (e.halves < 2)
            continue;
        bool second = e.trigger[1].has("CONTINUOUS");
        e.active[0] &= second || e.trigger[0].has("CONTINUOUS");
        e.active[1] &= second;
    }
    for (size_t k = 0; k < waiting.size();) {
        if (0 < --waiting[k].turns) {
            k++;
            continue;
        }
        Waiting w = waiting[k];
        waiting.erase(waiting.begin() + k);
        run(w.event, w.p, true);
    }
    each("TURN", [turn](size_t i, int half, const Command &t) {
        const char *v = t.get("turn");
        int n = !v ? 0 : !strcasecmp(v, "every") ? -1 : atoi(v);
        /* turns 22 and 42 make up for a one-time event that was missed (0x4d2df7) */
        if (v && (n == -1 || n == turn || (n < turn && (t.has("CONTINUOUS") || ((turn == 22 || turn == 42) && just_once(events[i]))))))
            fire(i, half, {0, 0});
    });
    each("TURNINTERVAL", [turn](size_t i, int half, const Command &t) {
        int n = t.number("interval", -1);
        if (n == 0 || (t.get("interval") && turn % n == 0))
            fire(i, half, {0, 0});
    });
    each("RANDOMTURN", [](size_t i, int half, const Command &t) {
        /* (one that has happened draws all the same, 0x4d2fa6) */
        int n = t.number("denominator", 2);
        if (n == (1 < n ? (int)(crt_rand_at("events_check_random_turn") % n) + 1 : 1))
            fire(i, half, {0, 0});
    });
    each("RECEIVEDTECHNOLOGY", [](size_t i, int half, const Command &t) {
        int who = civ_named(t.get("receiver")), advance = t.number("technology", -1), future = t.number("futuretech", -1);
        for (int c = 0; c < 8; c++) {
            if ((who != ANYBODY && who != c) || !lives(c) || events[i].done)
                continue;
            if (t.get("futuretech") ? c != 0 && civs[c].future_techs == future : 0 <= advance && civ_has_advance(c, advance))
                fire(i, half, {0, c});
        }
    });
    check_flags();
}

void tot_events_scenario_loaded(void)
{
    each("SCENARIOLOADED", [](size_t i, int half, const Command &) { fire(i, half, {0, 0}); });
}

void tot_events_unit_killed(int unit_type, int attacker, int defender)
{
    each("UNITKILLED", [=](size_t i, int half, const Command &t) {
        int type = events[i].unit[half];
        if (on_other_map(t.number("map", 0)))
            return;
        if ((type != ANYBODY && type != unit_type) || !party(t, "attacker", attacker) || !party(t, "defender", defender))
            return;
        if (t.has("Defender Only") && game.turn_civ == defender)        /* it died in its own turn (0x4d3333) */
            return;
        fire(i, half, {attacker, defender});
    });
}

void tot_events_city_taken(const char *city, int attacker, int defender)
{
    each("CITYTAKEN", [=](size_t i, int half, const Command &t) {
        const char *name = t.get("city");
        if (name && strcasecmp(name, "ANYCITY") && __strcmpi((char *)name, (char *)city))
            return;
        if (party(t, "attacker", attacker) && party(t, "defender", defender))
            fire(i, half, {attacker, defender});
    });
}

/* A side of a talk clause (0x4d3450). */
static bool talks(const Command &t, const char *side, int word, int civ)
{
    if (t.get((Str(side) + "mask").c_str()))
        return word >> (civs[civ].tribe & 31) & 1;
    const char *kind = t.get((Str(side) + "type").c_str());
    /* it asks whether the clause's civ is a person's, and ANYBODY is none */
    bool human = 0 <= word && word < 8 && (game.human_players >> word & 1);
    return kind && (word == civ || word == ANYBODY) &&
           (!strcasecmp(kind, "HumanOrComputer") || !strcasecmp(kind, human ? "Human" : "Computer"));
}

int tot_events_may_talk(int talker, int listener)
{
    for (size_t i = 0; i < events.size(); i++) {
        for (int half = 0; half < events[i].halves; half++) {
            const TotEvent &e = events[i];
            const Command &t = e.trigger[half];
            if (!is(t.word, "NEGOTIATION") || !talks(t, "talker", e.words[half][0], talker) || !talks(t, "listener", e.words[half][1], listener))
                continue;
            fire(i, half, {talker, listener});          /* forbidden, whether it does something or not */
            return 0;
        }
    }
    return 1;
}

int tot_events_schism(int civ)
{
    /* one that has happened prevents it as well, and @AND is not asked (0x4d38ef) */
    int may = 1;
    each("NOSCHISM", [&may, civ](size_t i, int, const Command &t) {
        int named = civ_named(t.get("defender"));
        if (named != ANYBODY && named != civ)
            return;
        may = 0;
        run(i, {0, named}, false);
    });
    return may;
}

void tot_events_unit_bribed(int unit_type, int briber, int owner)
{
    each("BRIBEUNIT", [=](size_t i, int half, const Command &t) {        /* 0x574aeb */
        if (t.number("unittype", -1) == unit_type && party(t, "who", briber) && party(t, "whom", owner))
            fire(i, half, {briber, owner});
    });
}

void tot_events_city_built(int item, int civ)
{
    each("CITYPRODUCTION", [=](size_t i, int half, const Command &t) {   /* 0x5747e0 */
        int n = t.number("improvement", -1);
        /* ToT's list has the Transporter, number 35, before the later ones */
        int want = t.get("improvement") ? (n == 35 ? -999 : -(n - (35 < n))) : t.get("unit") ? events_parse_unit_type(t.get("unit")) : -999;
        if (want == item && party(t, "builder", civ))
            fire(i, half, {0, civ});
    });
}

void tot_events_city_destroyed(int city, int owner)
{
    each("CITYDESTROYED", [=](size_t i, int half, const Command &t) {    /* 0x5749f5; once without saying so */
        if (events[i].town[half] != city || !party(t, "owner", owner) || events[i].done)
            return;
        fire(i, half, {0, owner});
        if (events[i].halves == 1 || (events[i].active[0] && events[i].active[1]))
            events[i].done = true;
    });
}

/* ---- saved games ---- */

static const char SAVE_MARK[4] = {'T', 'O', 'T', '2'};         /* TOT1: without the states of the advances */

static bool put(FILE *f, const void *p, size_t n) { return _fwrite((void *)p, n, 1, f) != 0; }
static bool take(FILE *f, void *p, size_t n) { return _fread(p, n, 1, f) != 0; }

static void tell(void)
{
    int happened = 0;
    u32 all = 0;
    for (const TotEvent &e : events)
        happened += e.done;
    for (int c = 0; c < 8; c++)
        all = all * 31 + civ_flags[c];
    plat_log("tot: events of the saved game: %d of %d have happened, %d wait, flags %x, lasting %x\n", happened, (int)events.size(), (int)waiting.size(), all, lasting);
}

int tot_events_write(FILE *f)
{
    i32 n = events.size(), w = waiting.size();
    if (!put(f, SAVE_MARK, 4) || !put(f, &n, 4) || !put(f, &w, 4) || !put(f, civ_flags, sizeof civ_flags) || !put(f, &lasting, 4))
        return 0;
    for (const TotEvent &e : events) {
        u8 state = e.done | e.active[0] << 1 | e.active[1] << 2;
        if (!put(f, &state, 1) || !put(f, e.words, sizeof e.words) || !put(f, e.town, sizeof e.town))
            return 0;
    }
    for (const Waiting &x : waiting)
        if (!put(f, &x, sizeof x))
            return 0;
    return put(f, tot_states, sizeof tot_states);
}

/* A file of ToT's own: EVNT, a count, and records of 276 bytes in the order
   of EVENTS.TXT, each half of an @AND its own (ToTEngine's
   docs/evidence/import-event-state.json; the marks of the halves are read
   from the installed saves of Midgard).  Word 0 is the trigger's kind, bit
   0x20000000 of word 1 a JustOnce that has happened, 0x20000000 and
   0x80000000 of word 2 a first and a second half met this turn, 0x800 of
   word 2 the record @INITFLAG makes, with the flags at 136 and the lasting
   ones at 180.  Events that wait for their Delay are not in the file. */
struct SavedRecord { u32 word[69]; };
static std::vector<SavedRecord> kept;

void tot_events_keep(const u8 *block, size_t size)
{
    u32 n;
    kept.clear();
    if (!block || size < 8 || memcmp(block, "EVNT", 4) != 0)
        return;
    memcpy(&n, block + 4, 4);
    if ((size - 8) / sizeof(SavedRecord) < n) {
        plat_log("tot: the file's events are cut short\n");
        return;
    }
    kept.resize(n);
    if (n)
        memcpy(kept.data(), block + 8, n * sizeof(SavedRecord));
}

int tot_events_saved(void) { return tot.active && !kept.empty(); }

/* The trigger's bit in word 0 (parser 0x4d3e44). */
static u32 trigger_bit(const Str &word)
{
    static const char *const names[] = {"UNITKILLED", "CITYTAKEN", "TURN", "TURNINTERVAL", "NEGOTIATION", "SCENARIOLOADED", "RANDOMTURN",
        "NOSCHISM", "RECEIVEDTECHNOLOGY", "CITYPRODUCTION", "ALPHACENTAURIARRIVAL", "CITYDESTROYED", "BRIBEUNIT", "CHECKFLAG"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (is(word, names[i]))
            return 1u << i;
    return 0;
}

void tot_events_resume(void)
{
    std::vector<SavedRecord> records;
    const SavedRecord *flags = NULL;
    size_t at = 0;
    bool fits = true;

    if (kept.empty() || !loaded) {
        kept.clear();
        return;
    }
    for (const SavedRecord &r : kept) {
        if (r.word[2] & 0x800 && !r.word[0])
            flags = &r;
        else
            records.push_back(r);
    }
    for (const TotEvent &e : events)
        for (int half = 0; half < e.halves; half++, at++)
            fits = fits && at < records.size() && records[at].word[0] == trigger_bit(e.trigger[half].word);
    if (!fits || at != records.size()) {
        plat_log("tot: the file's own %d events are not those of EVENTS.TXT: they begin anew\n", (int)records.size());
        kept.clear();
        return;
    }
    at = 0;
    for (TotEvent &e : events) {
        for (int half = 0; half < e.halves; half++, at++) {
            const u32 *w = records[at].word;
            e.done |= (w[1] & 0x20000000) != 0;
            e.active[half] = e.halves == 2 && (w[2] & (half ? 0x80000000 : 0x20000000)) != 0;
            if (is(e.trigger[half].word, "NEGOTIATION")) {      /* as Negotiator has left them */
                e.words[half][0] = (int)w[7];
                e.words[half][1] = (int)w[8];
            }
        }
    }
    if (flags) {
        memcpy(civ_flags, &flags->word[34], sizeof civ_flags);
        lasting = flags->word[45];
    }
    kept.clear();
    tell();
}

/* The events themselves come from the scenario's file again. */
int tot_events_read(FILE *f)
{
    char mark[4], dir[260];
    i32 n = 0, w = 0;
    bool good, states;
    __getcwd(dir, sizeof dir);
    __chdir((i8 *)&net_map_lock_slots_block.scenario_dir_path);
    good = tot_events_load();
    __chdir(dir);
    if (!take(f, mark, 4) || memcmp(mark, SAVE_MARK, 3) || (mark[3] != '1' && mark[3] != '2'))
        return good;                    /* saved before the lab had them */
    states = mark[3] == '2';
    if (!good || !take(f, &n, 4) || !take(f, &w, 4) || n != (i32)events.size() || w < 0 || 10000 < w) {
        plat_log("tot: the saved game's events are not those of EVENTS.TXT\n");
        return 0;
    }
    if (!take(f, civ_flags, sizeof civ_flags) || !take(f, &lasting, 4))
        return 0;
    for (TotEvent &e : events) {
        u8 state;
        if (!take(f, &state, 1) || !take(f, e.words, sizeof e.words) || !take(f, e.town, sizeof e.town))
            return 0;
        e.done = state & 1;
        e.active[0] = state >> 1 & 1;
        e.active[1] = state >> 2 & 1;
    }
    while (w-- > 0) {
        Waiting x;
        if (!take(f, &x, sizeof x) || x.event < 0 || n <= x.event)
            return 0;
        waiting.push_back(x);
    }
    if (states && !take(f, tot_states, sizeof tot_states))
        return 0;
    for (auto &leader : tot_states)
        for (u8 &s : leader)
            s = TOT_NOT_HAD < s ? (u8)TOT_FREE : s;
    tell();
    return 1;
}
