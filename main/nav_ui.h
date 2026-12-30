#pragma once
#include "lvgl.h"
#include "nav.h"

/*
 * The directions screen: the next turn, how far, onto what, and when you get there.
 *
 *            .--------.
 *          /    <--.    \        the map app's own arrow
 *         |        |     |
 *         |    350 m     |       amber inside the last 100 m
 *         |  Nguyễn Huệ  |       at most two lines, then "…"
 *          \            /
 *           `10:45 5 km`         arrival time, distance left
 *
 * It stands level on a kit whose case turns the glass (turned.h). LVGL task only.
 */
void nav_ui_create(lv_obj_t *scr);

/** Cheap when nothing changed: each block is rasterised only when its own content is
 *  different. */
void nav_ui_draw(const nav_t *n);

/** The conversation, if there is one to have: `ready` puts the wake word on the waiting
 *  screen from the next nav_ui_draw(), `ring` is a colour round the edge of the glass, 0
 *  for none. */
void nav_ui_talk(bool ready, uint32_t ring);
