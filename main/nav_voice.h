#pragma once
#include "nav_say.h"

/* Drive mode's mouth: plays the phrases nav_say.c picks, from the clips in the firmware.
 * Nothing is fetched. */

/** Bring up the speaker and the task that feeds it. False, and silent from then on, if
 *  either is not to be had. */
bool nav_voice_start(void);

/** True when a phrase would be heard at once. */
bool nav_voice_idle(void);

/** True while a phrase is coming out of the speaker. Any task. */
bool nav_voice_speaking(void);

/** Say it. Returns at once; ignored while another is being said. */
void nav_voice_say(const nav_phrase_t *p);
