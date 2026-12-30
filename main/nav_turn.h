#pragma once
#include <stdint.h>
#include "nav.h"

/*
 * Which way the next turn goes, to say it out loud.
 *
 * The phone sends no such thing: Google Maps gives a sentence ("Rẽ phải vào Lê Lợi"), or only
 * the street and a picture. The words are believed first, then the picture, and one that is
 * not plainly one thing stays NAV_TURN_UNKNOWN: a wrong turn spoken is worse than none.
 */
typedef enum {
    NAV_TURN_UNKNOWN,
    NAV_TURN_LEFT,
    NAV_TURN_RIGHT,
    NAV_TURN_SLIGHT_LEFT,
    NAV_TURN_SLIGHT_RIGHT,
    NAV_TURN_STRAIGHT,
    NAV_TURN_BACK,
    NAV_TURN_ROUNDABOUT,
    NAV_TURN_ARRIVE,
} nav_turn_t;

/** From a sentence in Vietnamese or English. `exit`: a roundabout's, 0 when it is not said. */
nav_turn_t nav_turn_of_words(const char *words, int *exit);

/** From the map app's arrow, NAV_ICON_BYTES of it. */
nav_turn_t nav_turn_of_icon(const uint8_t *icon);

/** "350 m", "1,2 km", "0.3 mi", "500 ft" in metres; -1 for anything else. */
int nav_metres(const char *text);
