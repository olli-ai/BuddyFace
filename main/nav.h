#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Driving directions, as the Buddy Nav phone app sends them: the next turn off Google Maps,
 * and the speed, the speed limit and the warning that Waze has on the phone's screen.
 *
 * The packets for a turn and its arrow are those of github.com/fbiego/chronos-esp32 (MIT,
 * v1.9.1), a library for home-made watches; the one for Waze is our own. docs/navigation.md
 * has them all as tables. An app that does not say Buddy Nav's hello is not listened to.
 *
 * Nothing in here touches Bluetooth, LVGL or a clock — the time is passed in — so
 * tools/nav_check.sh can run every rule in this file on a laptop.
 *
 * Any text can be missing at any moment: it is a notification being read, not a feed.
 */

/* The map app's own arrow: a 1-bit mask, most significant bit first, rows not padded. */
#define NAV_ICON_PX      48
#define NAV_ICON_BYTES   (NAV_ICON_PX * NAV_ICON_PX / 8)
#define NAV_ICON_PARTS   3
/* What that library allows a packet. A longer one is not directions. */
#define NAV_PACKET_MAX   512

typedef enum {
    NAV_WAITING,                   /* no trip */
    NAV_ROUTE,
    NAV_LOST,                      /* on a trip and the phone has gone */
    NAV_DRIVE,                     /* Waze: speed and warnings, no directions */
    NAV_HIDDEN,                    /* Waze has left the phone's screen, which is where it is read */
} nav_phase_t;

/* What Waze warns of. The numbers are the app's (Sign in WazeParser.kt). */
typedef enum {
    NAV_SIGN_NONE,
    NAV_SIGN_OTHER,                /* something, and `words` say what */
    NAV_SIGN_CAMERA,
    NAV_SIGN_POLICE,
    NAV_SIGN_ACCIDENT,
    NAV_SIGN_TRAFFIC,
    NAV_SIGN_WORKS,
    NAV_SIGN_CLOSED,
    NAV_SIGN_BUMP,
    NAV_SIGN_CURVE,
    NAV_SIGN_JUNCTION,
    NAV_SIGN_PEOPLE,
    NAV_SIGN_RAILWAY,
    NAV_SIGN_LIGHT,
    NAV_SIGN_CAR,
    NAV_SIGN_COUNT,
} nav_sign_t;

typedef struct {
    int speed;                     /* -1: Waze shows none, as when it has no GPS */
    int limit;                     /* 0: Waze shows none */
    bool mph;
    nav_sign_t sign;
    char far[24];                  /* "300 m", or empty */
    char words[96];
} nav_drive_t;

/* A speed nobody has repeated for this long is not the speed any more. */
#define NAV_DRIVE_STALE_MS 8000

/* UTF-8, on one line, never cut inside a character. */
typedef struct {
    char title[48];                /* usually the distance to the turn: "350 m" */
    char directions[160];          /* the street, or the map app's sentence */
    char eta[32];                  /* arrival: a time, maybe ", " and a date */
    char duration[32];             /* time left */
    char distance[32];             /* distance left */
} nav_route_t;

typedef struct {
    nav_phase_t phase;
    bool linked;                   /* a phone is connected */
    bool buddy;                    /* and it is Buddy Nav that is talking */
    nav_route_t route;
    nav_drive_t drive;
    bool icon_ready;               /* `icon` is the arrow for `route` */
    uint8_t icon[NAV_ICON_BYTES];

    /* The rest is nav.c's own. */
    int64_t lost_at, lost_after;   /* ms */
    int64_t drive_at;              /* ms, of the last word about Waze */
    bool drive_heard;              /* one came in since nav_tick() last looked */
    bool wants_icon;
    uint32_t route_crc, icon_crc;
    uint8_t icon_parts;            /* bit per part received of icon_crc */
    bool icon_fresh;               /* it finished arriving after route_crc last changed */
    uint8_t rx[NAV_PACKET_MAX];
    size_t rx_len, rx_want;        /* rx_want 0: no packet open */
} nav_t;

typedef enum {
    NAV_GOT_NOTHING,               /* half a packet, or one that is not about directions */
    NAV_GOT_STRANGER,              /* something from an app that is not Buddy Nav */
    NAV_GOT_NEWS,                  /* `nav_t` may have changed */
} nav_got_t;

void nav_init(nav_t *n, int64_t lost_after_ms);

/** One Bluetooth write from the phone. */
nav_got_t nav_feed(nav_t *n, const uint8_t *data, size_t len);

/** The phone connected or went away. */
void nav_link(nav_t *n, bool up, int64_t now_ms);

/** Let time pass: a phone that stays away ends the trip, and an old speed is dropped. */
void nav_tick(nav_t *n, int64_t now_ms);

/** True for a title that is a distance of 100 m or less. */
bool nav_is_near(const char *title);
