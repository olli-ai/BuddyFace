#pragma once
#include "lvgl.h"
#include <stdbool.h>

/*
 * Drive mode: a boot in which the kit is a driving display and nothing else. The
 * Buddy Nav phone app writes to it; nav.c takes the packets apart and nav_ui.c draws
 * them. docs/navigation.md is the guide.
 */

/** Is this boot drive mode? BTN2 held at power-on, or held while the kit last ran. Call
 *  early in app_main, once. */
bool nav_ble_wanted(void);

/** Call from the main loop in either mode: BTN2 held for 3 s restarts into the other. */
void nav_ble_poll_button(void);

/** True for the whole of a drive mode boot. Any task. */
bool nav_ble_driving(void);

/** Build the screen and start Bluetooth. Never together with buddy_ble (setup), which
 *  owns the same NimBLE host. */
void nav_ble_start(lv_obj_t *scr);
