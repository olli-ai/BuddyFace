/* Driving directions from Buddy Nav. See nav.h. */
#include "nav.h"

#include <stdlib.h>
#include <string.h>

/* A packet: AB, length of what follows as two bytes, FE (or FF), a command, then its
 * data. Everything about directions is an FE. */
#define HEAD            3
#define CMD_HELLO       0xca       /* 0, 0, 1: Buddy Nav, first thing after connecting */
#define CMD_ICON        0xee       /* -, part, crc x4, 96 bytes */
#define CMD_ROUTE       0xef       /* state, has icon, is a trip, crc x4, six texts */
#define CMD_DRIVE       0xd5       /* Buddy Nav's own: state, speed x2, limit, unit, sign, two texts */
#define DRIVE_ON        0x80
#define DRIVE_HIDDEN    0x40
#define ROUTE_NONE      0x00
#define ROUTE_ACTIVE    0x80

void nav_init(nav_t *n, int64_t lost_after_ms)
{
    memset(n, 0, sizeof(*n));
    n->lost_after = lost_after_ms;
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* The next zero-terminated text of a packet, tidied for the glass. Map apps put a
 * no-break space between a number and its unit (U+00A0, or the thin U+202F), which no
 * font here has and which would hide "350 m" from nav_is_near(); all white space becomes
 * one plain space. */
static const uint8_t *text_of(const uint8_t *p, const uint8_t *end, char *dst, size_t size)
{
    size_t n = 0;
    while (p < end && *p) {
        size_t c = *p < 0x80 ? 1 : *p >= 0xf0 ? 4 : *p >= 0xe0 ? 3 : 2;
        bool space = *p <= ' ';
        for (size_t i = 1; i < c; i++)
            if (p + i >= end || (p[i] & 0xc0) != 0x80) c = 0;      /* cut short: not UTF-8 */
        if (!c) { p++; continue; }
        if (c == 2 && p[0] == 0xc2 && p[1] == 0xa0) space = true;
        if (c == 3 && p[0] == 0xe2 && p[1] == 0x80 && (p[2] == 0xaf || p[2] == 0x89)) space = true;
        if (space) {
            if (n && dst[n - 1] != ' ' && n + 1 < size) dst[n++] = ' ';
        } else {
            if (n + c >= size) break;
            memcpy(dst + n, p, c);
            n += c;
        }
        p += c;
    }
    while (n && dst[n - 1] == ' ') n--;
    dst[n] = '\0';
    while (p < end && *p) p++;     /* past whatever did not fit */
    return p < end ? p + 1 : end;
}

/* The arrow travels apart from the words, in three packets that may come before or after
 * them, and only when it changes. Showing the last one until the new one is here would
 * point a driver down the street they have just passed, so it is hidden instead.
 *
 * The two checksums should be equal and that settles it. No spec says so, though, and
 * a kit that insisted would never show an arrow if they are not; so one that finished
 * arriving after the words changed is believed too. */
static void icon_check(nav_t *n)
{
    n->icon_ready = n->wants_icon && n->icon_parts == (1 << NAV_ICON_PARTS) - 1 &&
                    (n->icon_crc == n->route_crc || n->icon_fresh);
}

static nav_got_t on_icon(nav_t *n, const uint8_t *p, size_t len)
{
    const size_t part = NAV_ICON_BYTES / NAV_ICON_PARTS;
    if (len < 11 + part || p[6] >= NAV_ICON_PARTS) return NAV_GOT_NOTHING;
    const uint32_t crc = be32(p + 7);
    if (crc != n->icon_crc) { n->icon_crc = crc; n->icon_parts = 0; }
    memcpy(n->icon + p[6] * part, p + 11, part);
    n->icon_parts |= 1 << p[6];
    n->icon_fresh = n->icon_parts == (1 << NAV_ICON_PARTS) - 1;
    icon_check(n);
    return NAV_GOT_NEWS;
}

static nav_got_t on_route(nav_t *n, const uint8_t *p, size_t len)
{
    if (len < 6) return NAV_GOT_NOTHING;
    if (p[5] == ROUTE_NONE) { n->phase = NAV_WAITING; return NAV_GOT_NEWS; }
    if (p[5] != ROUTE_ACTIVE || len < 12) return NAV_GOT_NOTHING;

    const uint8_t *end = p + len, *t = p + 12;
    nav_route_t *r = &n->route;
    t = text_of(t, end, r->title, sizeof(r->title));
    t = text_of(t, end, r->duration, sizeof(r->duration));
    t = text_of(t, end, r->distance, sizeof(r->distance));
    t = text_of(t, end, r->eta, sizeof(r->eta));
    t = text_of(t, end, r->directions, sizeof(r->directions));
    /* The sixth text, a speed, is always empty. */
    n->wants_icon = p[6] == 1;
    if (be32(p + 8) != n->route_crc) { n->route_crc = be32(p + 8); n->icon_fresh = false; }
    n->phase = NAV_ROUTE;
    icon_check(n);
    return NAV_GOT_NEWS;
}

static nav_got_t on_drive(nav_t *n, const uint8_t *p, size_t len)
{
    if (len < 11 || (p[5] != DRIVE_ON && p[5] != DRIVE_HIDDEN)) return NAV_GOT_NOTHING;
    nav_drive_t *d = &n->drive;
    n->drive_heard = true;
    if (p[5] == DRIVE_HIDDEN) { n->phase = NAV_HIDDEN; return NAV_GOT_NEWS; }
    const int speed = p[6] << 8 | p[7];
    d->speed = speed <= 999 ? speed : -1;
    d->limit = p[8];
    d->mph = p[9] & 1;
    /* A newer app may know a sign this firmware has no picture of: still a warning. */
    d->sign = p[10] < NAV_SIGN_COUNT ? (nav_sign_t)p[10] : NAV_SIGN_OTHER;
    const uint8_t *end = p + len, *t = text_of(p + 11, end, d->far, sizeof(d->far));
    text_of(t, end, d->words, sizeof(d->words));
    n->phase = NAV_DRIVE;
    return NAV_GOT_NEWS;
}

static nav_got_t on_packet(nav_t *n, const uint8_t *p, size_t len)
{
    if (len < 5 || p[0] != 0xab || p[3] != 0xfe) return NAV_GOT_NOTHING;
    /* The app these packets come from says hello too, with its version after the 1. */
    if (p[4] == CMD_DRIVE || (p[4] == CMD_HELLO && len == 8 && p[6] == 0 && p[7] == 1)) n->buddy = true;
    if (!n->buddy) return NAV_GOT_STRANGER;
    switch (p[4]) {
    case CMD_HELLO: return NAV_GOT_NEWS;
    case CMD_ICON:  return on_icon(n, p, len);
    case CMD_ROUTE: return on_route(n, p, len);
    case CMD_DRIVE: return on_drive(n, p, len);
    default:        return NAV_GOT_NOTHING;
    }
}

/* A packet too long for one write goes on in writes that start with a counter instead of
 * AB: the first write carries 20 bytes, each one after it 19. The counter is what places
 * them. The lengths come from the air, so nothing here believes them. */
nav_got_t nav_feed(nav_t *n, const uint8_t *d, size_t len)
{
    if (len >= 5 && (d[0] == 0xab || d[0] == 0xea) && (d[3] == 0xfe || d[3] == 0xff)) {
        const size_t want = ((size_t)d[1] << 8 | d[2]) + HEAD;
        n->rx_want = 0;
        if (want > sizeof(n->rx)) return NAV_GOT_NOTHING;
        if (len >= want) return on_packet(n, d, want);
        memcpy(n->rx, d, len);
        n->rx_len = len;
        n->rx_want = want;
        return NAV_GOT_NOTHING;
    }
    if (!n->rx_want) return n->buddy ? NAV_GOT_NOTHING : NAV_GOT_STRANGER;
    if (len < 2) return NAV_GOT_NOTHING;
    const size_t at = 20 + (size_t)d[0] * 19;
    if (at != n->rx_len || at + len - 1 > sizeof(n->rx)) {
        /* A piece went missing. Half a street name is worse than the last whole one. */
        n->rx_want = 0;
        return NAV_GOT_NOTHING;
    }
    memcpy(n->rx + at, d + 1, len - 1);
    n->rx_len = at + len - 1;
    if (n->rx_len < n->rx_want) return NAV_GOT_NOTHING;
    const size_t want = n->rx_want;
    n->rx_want = 0;
    return on_packet(n, n->rx, want);
}

void nav_link(nav_t *n, bool up, int64_t now_ms)
{
    n->linked = up;
    n->rx_want = 0;
    n->buddy = false;
    if (up) return;                /* still LOST until the phone says where it is */
    n->drive_heard = false;
    if (n->phase == NAV_ROUTE || n->phase == NAV_DRIVE) { n->phase = NAV_LOST; n->lost_at = now_ms; }
    else if (n->phase == NAV_HIDDEN) n->phase = NAV_WAITING;
}

void nav_tick(nav_t *n, int64_t now_ms)
{
    if (n->drive_heard) { n->drive_heard = false; n->drive_at = now_ms; }
    else if ((n->phase == NAV_DRIVE || n->phase == NAV_HIDDEN) &&
             now_ms - n->drive_at > NAV_DRIVE_STALE_MS) n->phase = NAV_WAITING;
    if (n->phase == NAV_LOST && now_ms - n->lost_at > n->lost_after) n->phase = NAV_WAITING;
}

bool nav_is_near(const char *title)
{
    char *unit;
    if (*title < '0' || *title > '9') return false;
    const long m = strtol(title, &unit, 10);
    while (*unit == ' ') unit++;
    return !strcmp(unit, "m") && m <= 100;
}
