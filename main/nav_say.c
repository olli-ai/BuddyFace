/* What to say on the road. See nav_say.h. */
#include "nav_say.h"

#include <string.h>

#define SAID_KM         1
#define SAID_FAR        2
#define SAID_HERE       4
#define SAID_NEXT       8          /* nobody said how far */

#define FAR_M           350
#define HERE_M          60
#define ICON_WAIT_MS    1500       /* the arrow comes right after the words */
#define TWICE_MS        8000
#define SIGN_GONE_MS    15000
#define FAST_AFTER_MS   2000
#define FAST_AGAIN_MS   60000
#define FAST_OVER       3          /* a needle on the limit is not a driver in a hurry */
#define LOST_AFTER_MS   3000       /* most drops mend themselves */

void nav_say_init(nav_say_t *s)
{
    memset(s, 0, sizeof(*s));
    s->nearest = s->sign_nearest = -1;
}

static void add(nav_phrase_t *p, nav_clip_t c)
{
    if (p->count < NAV_SAY_CLIPS) p->clip[p->count++] = c;
}

/* ---- the next turn ------------------------------------------------------------ */

static uint32_t key_of(const nav_t *n)
{
    uint32_t h = 2166136261u;
    for (const char *p = n->route.directions; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    h = (h ^ n->route_crc) * 16777619u;
    return h ? h : 1;
}

static nav_turn_t turn_of(const nav_t *n, int *exit)
{
    nav_turn_t t = nav_turn_of_words(n->route.directions, exit);
    if (t == NAV_TURN_UNKNOWN) t = nav_turn_of_words(n->route.title, exit);
    if (t == NAV_TURN_UNKNOWN && n->icon_ready) t = nav_turn_of_icon(n->icon);
    return t;
}

static void add_turn(nav_phrase_t *p, nav_turn_t t, int exit, bool here)
{
    switch (t) {
    case NAV_TURN_LEFT:         add(p, NAV_CLIP_LEFT); break;
    case NAV_TURN_RIGHT:        add(p, NAV_CLIP_RIGHT); break;
    case NAV_TURN_SLIGHT_LEFT:  add(p, NAV_CLIP_SLIGHT_LEFT); break;
    case NAV_TURN_SLIGHT_RIGHT: add(p, NAV_CLIP_SLIGHT_RIGHT); break;
    case NAV_TURN_STRAIGHT:     add(p, NAV_CLIP_STRAIGHT); break;
    case NAV_TURN_BACK:         add(p, NAV_CLIP_BACK); break;
    case NAV_TURN_ROUNDABOUT:
        add(p, NAV_CLIP_ROUNDABOUT);
        if (exit >= 1 && exit <= 6) add(p, NAV_CLIP_EXIT_1 + exit - 1);
        break;
    case NAV_TURN_ARRIVE:       add(p, here ? NAV_CLIP_ARRIVING : NAV_CLIP_TO_PLACE); break;
    default:                    add(p, NAV_CLIP_TURN); break;
    }
}

static void see_turn(nav_say_t *s, const nav_t *n, int64_t now)
{
    if (n->phase == NAV_WAITING) { s->turn_key = 0; return; }
    if (n->phase != NAV_ROUTE) return;
    const uint32_t key = key_of(n);
    const int m = nav_metres(n->route.title);
    /* The same words and farther away: the next turn onto a street of the same name, or
     * another way round. A little farther is only the GPS. */
    const int slack = s->nearest / 2 > 60 ? s->nearest / 2 : 60;
    if (key != s->turn_key || (m >= 0 && s->nearest >= 0 && m > s->nearest + slack)) {
        s->turn_key = key;
        s->turn_at = now;
        s->said = 0;
        s->nearest = m;
        if (m >= 0 && m <= 1000) s->said |= SAID_KM;       /* "1 km" is for coming down to it */
    } else if (m >= 0 && (s->nearest < 0 || m < s->nearest)) {
        s->nearest = m;
    }
}

static bool say_turn(nav_say_t *s, const nav_t *n, int64_t now, nav_phrase_t *p)
{
    if (n->phase != NAV_ROUTE) return false;
    const int m = nav_metres(n->route.title);
    int exit;
    const nav_turn_t t = turn_of(n, &exit);
    uint8_t what;
    if (m < 0 && t != NAV_TURN_ARRIVE) {
        /* No distance: the turn may be a kilometre off, so it is only what comes next, and
         * nothing at all when it is not even known which way. */
        if (s->said || t == NAV_TURN_UNKNOWN || t == NAV_TURN_STRAIGHT) return false;
        s->said |= SAID_NEXT;
        add(p, NAV_CLIP_NEXT);
        add_turn(p, t, exit, false);
        return true;
    }
    if (m <= HERE_M) what = SAID_HERE;
    else if (m <= FAR_M) what = SAID_FAR;
    else if (m <= 1000 && m > 850) what = SAID_KM;
    else return false;
    if (s->said & what) return false;

    if (n->wants_icon && !n->icon_ready && now - s->turn_at < ICON_WAIT_MS) {
        int nth;
        if (nav_turn_of_words(n->route.directions, &nth) == NAV_TURN_UNKNOWN) return false;
    }
    if (what == SAID_KM) add(p, NAV_CLIP_FAR_1000);
    if (what == SAID_FAR) add(p, NAV_CLIP_FAR_50 + (m + 25) / 50 - 1);
    const bool on = t == NAV_TURN_STRAIGHT;
    add_turn(p, t, exit, what == SAID_HERE);
    const bool before = s->said & SAID_FAR;
    s->said |= what | (what == SAID_HERE ? SAID_FAR | SAID_KM : SAID_KM);
    /* Straight on needs saying once, and not from far away. */
    if (on && (what == SAID_KM || (what == SAID_HERE && before))) { p->count = 0; return false; }
    return true;
}

/* ---- Waze --------------------------------------------------------------------- */

static void see_waze(nav_say_t *s, const nav_t *n, int64_t now)
{
    if (n->phase == NAV_DRIVE) {
        const nav_drive_t *d = &n->drive;
        const int m = nav_metres(d->far);
        if (d->sign != NAV_SIGN_NONE) {
            if (d->sign != s->sign || now - s->sign_at > SIGN_GONE_MS ||
                (m >= 0 && s->sign_nearest >= 0 && m > s->sign_nearest + 150)) {
                s->sign = d->sign;
                s->sign_said = false;
                s->sign_nearest = m;
            } else if (m >= 0 && (s->sign_nearest < 0 || m < s->sign_nearest)) {
                s->sign_nearest = m;
            }
            s->sign_at = now;
        }
        const bool fast = d->limit && d->speed >= d->limit + FAST_OVER;
        if (!fast) s->fast_since = s->fast_said = 0;
        else if (!s->fast_since) s->fast_since = now;
    } else if (n->phase != NAV_ROUTE) {
        /* With a route it only waits its three seconds; otherwise it is gone. */
        s->fast_since = s->fast_said = 0;
    }
}

static bool say_sign(nav_say_t *s, const nav_t *n, nav_phrase_t *p)
{
    static const uint8_t k_clip[NAV_SIGN_COUNT] = {
        [NAV_SIGN_CAMERA] = NAV_CLIP_CAMERA, [NAV_SIGN_POLICE] = NAV_CLIP_POLICE,
        [NAV_SIGN_ACCIDENT] = NAV_CLIP_ACCIDENT, [NAV_SIGN_TRAFFIC] = NAV_CLIP_TRAFFIC,
        [NAV_SIGN_WORKS] = NAV_CLIP_WORKS, [NAV_SIGN_CLOSED] = NAV_CLIP_CLOSED,
        [NAV_SIGN_BUMP] = NAV_CLIP_BUMP, [NAV_SIGN_CURVE] = NAV_CLIP_CURVE,
        [NAV_SIGN_JUNCTION] = NAV_CLIP_JUNCTION, [NAV_SIGN_PEOPLE] = NAV_CLIP_PEOPLE,
        [NAV_SIGN_RAILWAY] = NAV_CLIP_RAILWAY, [NAV_SIGN_LIGHT] = NAV_CLIP_LIGHT,
        [NAV_SIGN_CAR] = NAV_CLIP_CAR,
    };
    const nav_drive_t *d = &n->drive;
    if (n->phase != NAV_DRIVE || d->sign == NAV_SIGN_NONE || s->sign_said) return false;
    s->sign_said = true;
    if (d->sign == NAV_SIGN_OTHER) { add(p, NAV_CLIP_CAREFUL); return true; }
    const int m = nav_metres(d->far);
    if (m >= 75 && m < 950) add(p, NAV_CLIP_AHEAD_100 + (m + 50) / 100 - 1);
    else if (m >= 950 && m < 1250) add(p, NAV_CLIP_AHEAD_1000);
    else add(p, NAV_CLIP_AHEAD);
    add(p, k_clip[d->sign]);
    return true;
}

static bool say_fast(nav_say_t *s, const nav_t *n, int64_t now, nav_phrase_t *p)
{
    if (n->phase != NAV_DRIVE || !s->fast_since || now - s->fast_since < FAST_AFTER_MS) return false;
    if (s->fast_said && now - s->fast_said < FAST_AGAIN_MS) return false;
    s->fast_said = now;
    add(p, NAV_CLIP_SPEEDING);
    return true;
}

/* ---- the phone ---------------------------------------------------------------- */

static void see_phone(nav_say_t *s, const nav_t *n, int64_t now)
{
    if (n->buddy && !s->was_buddy) s->linked_due = !s->lost_since || s->lost_said;
    if (!n->buddy) s->linked_due = false;
    s->was_buddy = n->buddy;
    if (n->phase != NAV_LOST || n->buddy) {
        if (n->buddy) { s->lost_since = 0; s->lost_said = false; }
    } else if (!s->lost_since) {
        s->lost_since = now;
    }
}

static bool say_phone(nav_say_t *s, const nav_t *n, int64_t now, nav_phrase_t *p)
{
    if (s->linked_due) {
        s->linked_due = false;
        add(p, NAV_CLIP_LINKED);
        return true;
    }
    if (n->phase == NAV_LOST && s->lost_since && !s->lost_said && now - s->lost_since >= LOST_AFTER_MS) {
        s->lost_said = true;
        add(p, NAV_CLIP_LOST);
        return true;
    }
    return false;
}

bool nav_say_next(nav_say_t *s, const nav_t *n, int64_t now, bool idle, nav_phrase_t *out)
{
    see_phone(s, n, now);
    see_turn(s, n, now);
    see_waze(s, n, now);
    memset(out, 0, sizeof(*out));
    if (!idle) return false;
    if (!say_turn(s, n, now, out) && !say_sign(s, n, out) && !say_fast(s, n, now, out) &&
        !say_phone(s, n, now, out)) return false;
    /* Maps sometimes rewords the turn it has just given. */
    if (!memcmp(out, &s->last, sizeof(*out)) && now - s->last_at < TWICE_MS) return false;
    s->last = *out;
    s->last_at = now;
    return true;
}
