// SOURCE src/auto/game_events.cpp ScenarioEvents::check_unit_killed
// SOURCE src/auto/game_events.cpp ScenarioEvents::check_city_taken
// B51: a UNITKILLED or CITYTAKEN event for anybody happens for every pair of
// tribes, its actions knowing which; in the original for the first pair only,
// from then on.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include "native.h"
#include "win32_types.h"
#include "civ2types.h"
typedef unsigned int uint;
typedef unsigned char byte;
#include "civ2classes.h"
#include "enums.h"
static_assert(sizeof(void *) == 4, "run with a 32-bit compiler");
#define __strcmpi strcasecmp

static bool fixed;
static int bugfix_state(int n) {
    assert(n == 51);
    return fixed;
}

static std::string happened;    // "attacker>defender " as the actions see them
i32 ScenarioEvents::run_actions(ScenarioEvent *event) {
    happened += std::to_string(event->who_civ) + ">" + std::to_string(event->whom_civ) + " ";
    return 1;
}

#include "production.inc"

enum { ANYBODY = -2 };
static char town[] = "Atlantis";
static ScenarioEvent event;
alignas(16) static unsigned char events_raw[sizeof(ScenarioEvents)];

static ScenarioEvents *one_event(int trigger, int who, int whom) {
    ScenarioEvents *events = reinterpret_cast<ScenarioEvents *>(events_raw);
    std::memset(&event, 0, sizeof event);
    event.trigger = trigger;
    event.unit_type = 2;
    event.city_name = town;
    event.who_civ = who;
    event.whom_civ = whom;
    events->event_list = &event;
    happened.clear();
    return events;
}

static std::string kills(int who, int whom) {
    ScenarioEvents *e = one_event(1, who, whom);
    e->check_unit_killed(2, 1, 6);
    e->check_unit_killed(2, 3, 5);
    e->check_unit_killed(3, 1, 6);      // another unit
    e->check_unit_killed(2, 1, 5);
    e->check_unit_killed(2, 1, 6);
    return happened;
}

static std::string conquests(int who, int whom) {
    ScenarioEvents *e = one_event(2, who, whom);
    e->check_city_taken("Atlantis", 1, 6);
    e->check_city_taken("Atlantis", 3, 1);
    e->check_city_taken("Memphis", 1, 6);
    e->check_city_taken("Atlantis", 1, 3);
    return happened;
}

int main() {
    // the original: bound to the first
    assert(kills(ANYBODY, ANYBODY) == "1>6 1>6 ");
    assert(kills(ANYBODY, 5) == "3>5 ");
    assert(kills(1, ANYBODY) == "1>6 1>6 ");
    assert(conquests(ANYBODY, ANYBODY) == "1>6 ");

    fixed = true;
    assert(kills(ANYBODY, ANYBODY) == "1>6 3>5 1>5 1>6 ");
    assert(kills(ANYBODY, 5) == "3>5 1>5 ");
    assert(kills(1, ANYBODY) == "1>6 1>5 1>6 ");
    assert(kills(1, 6) == "1>6 1>6 ");
    assert(conquests(ANYBODY, ANYBODY) == "1>6 3>1 1>3 ");
    assert(conquests(ANYBODY, 3) == "1>3 ");
    assert(event.who_civ == ANYBODY && event.whom_civ == 3);
    std::puts("B51: events for anybody");
}
