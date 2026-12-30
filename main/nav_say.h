#pragma once
#include "nav.h"
#include "nav_turn.h"
#include "generated/nav_voice_clips.h"

/*
 * What drive mode says, and when: rules only. nav_voice.c has the sound.
 *
 * A turn is said when it is 350 m away or nearer, with the distance, and again when it is
 * there; from farther off, also at 1 km. A warning of Waze's is said once. Too fast is said
 * after two seconds of it, and again each minute it goes on.
 *
 * It is asked again and again and answers from what is known at that moment, so a phrase
 * that had to wait for another is never old when it comes. Like nav.c it has no clock and no
 * hardware: tools/nav_check.sh runs it.
 */
#define NAV_SAY_CLIPS 3

typedef struct {
    uint8_t count;
    uint8_t clip[NAV_SAY_CLIPS];   /* nav_clip_t */
} nav_phrase_t;

typedef struct {
    /* the turn ahead */
    uint32_t turn_key;             /* names it; 0: none */
    int nearest;                   /* metres, the least seen; -1 */
    int64_t turn_at;
    uint8_t said;                  /* bit per SAID_ in nav_say.c */
    /* Waze */
    nav_sign_t sign;
    int sign_nearest;
    int64_t sign_at;
    bool sign_said;
    int64_t fast_since, fast_said; /* 0: not */
    /* the phone */
    bool was_buddy, linked_due, lost_said;
    int64_t lost_since;
    /* not the same thing twice on end */
    nav_phrase_t last;
    int64_t last_at;
} nav_say_t;

void nav_say_init(nav_say_t *s);

/** Call on every tick. With `idle` (nothing is being said) it may fill `out` and return true;
 *  what it hands over counts as said. */
bool nav_say_next(nav_say_t *s, const nav_t *n, int64_t now_ms, bool idle, nav_phrase_t *out);
