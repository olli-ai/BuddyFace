/* What drive mode makes of a turn, and what it says and when: main/nav_turn.c, nav_say.c and
 * nav_clip.c on a laptop. Run by tools/nav_check.sh.
 *
 *   nav_say_check main/generated/nav_voice.bin [the folder bake_nav_voice.py --wav filled]
 *
 * The arrows here are the ones BuddyNav draws (Arrow.kt, copied) and some in the manner of a
 * map app. Google's own pictures are not here: they are only known from a phone. */
#include "nav_clip.h"
#include "nav_say.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_bad;
#define CHECK(x) do { if (!(x)) { s_bad++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

/* ---- words ------------------------------------------------------------------- */

static void words(void)
{
    static const struct { const char *s; nav_turn_t t; int exit; } k[] = {
        /* BuddyNav's MapsParserTest */
        { "Turn left onto Elm", NAV_TURN_LEFT, 0 }, { "Turn right", NAV_TURN_RIGHT, 0 },
        { "Sharp right onto 5th", NAV_TURN_RIGHT, 0 }, { "Slight right", NAV_TURN_SLIGHT_RIGHT, 0 },
        { "Keep left at the fork", NAV_TURN_SLIGHT_LEFT, 0 }, { "Make a U-turn", NAV_TURN_BACK, 0 },
        { "At the roundabout, take the 2nd exit", NAV_TURN_ROUNDABOUT, 2 },
        { "Head north on Market St", NAV_TURN_STRAIGHT, 0 },
        { "Your destination is on the right", NAV_TURN_ARRIVE, 0 }, { "Arriving at Home", NAV_TURN_ARRIVE, 0 },
        { "Rẽ trái", NAV_TURN_LEFT, 0 }, { "Rẽ phải vào Lê Lợi", NAV_TURN_RIGHT, 0 },
        { "Quẹo trái", NAV_TURN_LEFT, 0 }, { "Rẽ ngoặt sang phải", NAV_TURN_RIGHT, 0 },
        { "Chếch sang trái", NAV_TURN_SLIGHT_LEFT, 0 }, { "Rẽ nhẹ sang phải", NAV_TURN_SLIGHT_RIGHT, 0 },
        { "Đi về bên phải", NAV_TURN_SLIGHT_RIGHT, 0 }, { "Quay đầu tại Cầu Kiệu", NAV_TURN_BACK, 0 },
        { "Đi thẳng", NAV_TURN_STRAIGHT, 0 }, { "Tiếp tục theo QL1A", NAV_TURN_STRAIGHT, 0 },
        { "Bạn đã đến nơi", NAV_TURN_ARRIVE, 0 }, { "Nguyễn Huệ", NAV_TURN_UNKNOWN, 0 },
        { "Main St", NAV_TURN_UNKNOWN, 0 },
        { "Turn right towards Jl. Ahmad", NAV_TURN_RIGHT, 0 }, { "RẼ TRÁI vào ĐƯỜNG Láng", NAV_TURN_LEFT, 0 },
        { "Rẽ phải vào Đường 3 Tháng 2", NAV_TURN_RIGHT, 0 }, { "Head northwest on Jl. X", NAV_TURN_STRAIGHT, 0 },
        { "Continue on I-5 N", NAV_TURN_STRAIGHT, 0 }, { "Slight left onto Oak Ave", NAV_TURN_SLIGHT_LEFT, 0 },
        { "Tại vòng xoay, đi theo lối ra thứ 2", NAV_TURN_ROUNDABOUT, 2 },
        { "Quốc lộ 1A", NAV_TURN_UNKNOWN, 0 }, { "Đường 30 Tháng 4 - Hẻm 12", NAV_TURN_UNKNOWN, 0 },
        /* Waze, in the parser's words */
        { "Ra lối thứ 3", NAV_TURN_ROUNDABOUT, 3 }, { "Ra lối thứ nhất", NAV_TURN_ROUNDABOUT, 1 },
        /* More of the same */
        { "Sắp đến nơi", NAV_TURN_ARRIVE, 0 }, { "Tại vòng xuyến, rẽ phải", NAV_TURN_ROUNDABOUT, 0 },
        { "Rẽ phải tại Cây xăng số 7 rồi rẽ trái", NAV_TURN_RIGHT, 0 },
        { "Đi bên trái để vào Võ Văn Kiệt", NAV_TURN_SLIGHT_LEFT, 0 },
        { "Rẽ phải để đến điểm đến", NAV_TURN_RIGHT, 0 }, { "Điểm đến nằm ở bên phải", NAV_TURN_ARRIVE, 0 },
        { "Rẽ vào Đường Trái Cây", NAV_TURN_UNKNOWN, 0 }, { "Wright Street", NAV_TURN_UNKNOWN, 0 },
        { "Left Bank Road", NAV_TURN_UNKNOWN, 0 }, { "Ấp Phải Đông", NAV_TURN_UNKNOWN, 0 },
        { "Turn onto Leftwich Ave", NAV_TURN_UNKNOWN, 0 }, { "", NAV_TURN_UNKNOWN, 0 },
        { "- . -", NAV_TURN_UNKNOWN, 0 }, { "ĐI THẲNG", NAV_TURN_STRAIGHT, 0 },
        { "CHẾCH SANG PHẢI", NAV_TURN_SLIGHT_RIGHT, 0 }, { "QUAY ĐẦU", NAV_TURN_BACK, 0 },
    };
    for (size_t i = 0; i < sizeof(k) / sizeof(*k); i++) {
        int e;
        const nav_turn_t t = nav_turn_of_words(k[i].s, &e);
        if (t != k[i].t || e != k[i].exit) {
            s_bad++;
            printf("FAILED \"%s\": %d exit %d, not %d exit %d\n", k[i].s, t, e, k[i].t, k[i].exit);
        }
    }
    static const struct { const char *s; int m; } d[] = {
        { "350 m", 350 }, { "50m", 50 }, { "0 m", 0 }, { "1 km", 1000 }, { "1,2 km", 1200 }, { "1.5 km", 1500 },
        { "1.200 m", 1200 }, { "1,200 m", 1200 }, { "12 km", 12000 }, { "0.3 mi", 483 }, { "500 ft", 152 },
        { "1,000 ft", 305 }, { "300 mét", 300 }, { "0,5 dặm", 805 }, { "Sắp đến nơi", -1 }, { "", -1 },
        { "10 min", -1 }, { "3", -1 }, { "300 m Lê Lợi", -1 }, { "999999999999 m", -1 },
    };
    for (size_t i = 0; i < sizeof(d) / sizeof(*d); i++)
        if (nav_metres(d[i].s) != d[i].m) {
            s_bad++;
            printf("FAILED \"%s\": %d m, not %d\n", d[i].s, nav_metres(d[i].s), d[i].m);
        }
    /* Whatever a phone may send. */
    unsigned r = 7;
    static const char *const bits[] = { "rẽ ", "Trái", "\xe1", "\xe1\xba", "\xc3", "thứ ", "lối ", "9", ",", "km", " exit", "Đ" };
    for (int i = 0; i < 300000; i++) {
        char s[200] = "";
        for (int j = (r = r * 1103515245u + 12345u) >> 16 & 15; j; j--)
            strcat(s, bits[((r = r * 1103515245u + 12345u) >> 16) % 12]);
        int e;
        nav_turn_of_words(s, &e);
        nav_metres(s);
        CHECK(e >= 0 && e <= 20);
    }
}

/* ---- pictures ---------------------------------------------------------------- */

typedef struct { double x, y; } P;

static double to_line(double x, double y, P a, P b)
{
    const double dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy;
    double t = l == 0 ? 0 : ((x - a.x) * dx + (y - a.y) * dy) / l;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypot(x - a.x - t * dx, y - a.y - t * dy);
}

/* Arrow.kt's stroke(): a line, and a head on the end of it. */
static void stroke(uint8_t *out, const P *p, int n, double half, double head, double flare, bool mirror)
{
    memset(out, 0, NAV_ICON_BYTES);
    const P a = p[n - 2], b = p[n - 1];
    const double l = hypot(b.x - a.x, b.y - a.y), ux = (b.x - a.x) / l, uy = (b.y - a.y) / l;
    for (int py = 0; py < 48; py++) for (int px = 0; px < 48; px++) {
        const double x = mirror ? 47 - px + .5 : px + .5, y = py + .5;
        const double along = (x - b.x) * ux + (y - b.y) * uy, across = fabs((x - b.x) * -uy + (y - b.y) * ux);
        bool ink = along >= -2 && along <= head - 2 && across <= (head - 2 - along) * flare;
        for (int i = 0; i + 1 < n; i++) ink |= to_line(x, y, p[i], p[i + 1]) <= half;
        if (ink) out[(py * 48 + px) >> 3] |= 0x80 >> (px & 7);
    }
}

static int arc(P *p, double cx, double cy, double r, int from, int to)
{
    for (int i = 0; i <= 24; i++) {
        const double a = (from + (to - from) * i / 24.0) * M_PI / 180;
        p[i] = (P) { cx + r * cos(a), cy + r * sin(a) };
    }
    return 25;
}

static void show(const uint8_t *b)
{
    for (int y = 0; y < 48; y += 2) {
        for (int x = 0; x < 48; x++) putchar(b[(y * 48 + x) >> 3] & (0x80 >> (x & 7)) ? '#' : '.');
        putchar('\n');
    }
}

static void picture(const char *name, const uint8_t *b, nav_turn_t want)
{
    const nav_turn_t t = nav_turn_of_icon(b);
    if (t == want) return;
    s_bad++;
    printf("FAILED picture %s: %d, not %d\n", name, t, want);
    show(b);
}

/* Taller than it is wide or the other way, the app centres it: so may the tail be lifted. */
static void pictures(void)
{
    uint8_t b[NAV_ICON_BYTES];
    const P up[] = { { 24, 45 }, { 24, 16 } }, turn[] = { { 13, 45 }, { 13, 18 }, { 32, 18 } },
            slight[] = { { 15, 45 }, { 15, 27 }, { 29, 13 } };
    stroke(b, up, 2, 3.4, 15, .8, false);
    picture("straight", b, NAV_TURN_STRAIGHT);
    for (int m = 0; m < 2; m++) {
        stroke(b, turn, 3, 3.4, 15, .8, m);
        picture("turn", b, m ? NAV_TURN_LEFT : NAV_TURN_RIGHT);
        stroke(b, slight, 3, 3.4, 15, .8, m);
        picture("slight", b, m ? NAV_TURN_SLIGHT_LEFT : NAV_TURN_SLIGHT_RIGHT);
        /* Thinner and thicker, a round corner, a flat head, and a sharp turn. */
        for (double half = 1.6; half <= 4; half += .8) {
            P c[30];
            c[0] = (P) { 12, 45 };
            const int n = arc(c + 1, 22, 26, 10, 180, 270) + 1;
            c[n] = (P) { 33, 16 };
            stroke(b, c, n + 1, half, 12, 1, m);
            picture("round turn", b, m ? NAV_TURN_LEFT : NAV_TURN_RIGHT);
            stroke(b, turn, 3, half, 13, 1, m);
            picture("turn, other line", b, m ? NAV_TURN_LEFT : NAV_TURN_RIGHT);
            stroke(b, slight, 3, half, 13, 1, m);
            picture("slight, other line", b, m ? NAV_TURN_SLIGHT_LEFT : NAV_TURN_SLIGHT_RIGHT);
        }
        /* Every angle: 20 to 55 degrees off is slight, 80 to 120 is a turn,
         * and one that points back down more than that may be left unsaid, but is not made up. */
        for (int deg = 20; deg <= 140; deg += 5) {
            if (deg > 55 && deg < 80) continue;
            const double g = deg * M_PI / 180, up = deg < 60 ? 13 : 3, len = deg < 60 ? 16 : 17;
            const P v[] = { { 13, 45 }, { 13, up + 15 }, { 13 + len * sin(g), up + 15 - len * cos(g) } };
            stroke(b, v, 3, 3, 13, .8, m);
            char name[24];
            snprintf(name, sizeof(name), "%d degrees", deg);
            const nav_turn_t t = nav_turn_of_icon(b);
            if (deg > 120 && t == NAV_TURN_UNKNOWN) continue;
            picture(name, b, deg < 60 ? (m ? NAV_TURN_SLIGHT_LEFT : NAV_TURN_SLIGHT_RIGHT)
                                      : (m ? NAV_TURN_LEFT : NAV_TURN_RIGHT));
        }
        /* Two bare strokes for a head, as in Google's own icon set: across, and up and across. */
        static const struct { P line[3], tip[3]; bool slight; } k_open[] = {
            { { { 10, 45 }, { 10, 20 }, { 40, 20 } }, { { 30, 8 }, { 42, 20 }, { 30, 32 } }, false },
            { { { 12, 45 }, { 12, 28 }, { 34, 7 } }, { { 20, 5 }, { 37, 5 }, { 37, 21 } }, true },
        };
        for (int i = 0; i < 2; i++) {
            memset(b, 0, sizeof(b));
            for (int py = 0; py < 48; py++) for (int px = 0; px < 48; px++) {
                const double x = m ? 47 - px + .5 : px + .5, y = py + .5;
                if (to_line(x, y, k_open[i].line[0], k_open[i].line[1]) <= 2.6 ||
                    to_line(x, y, k_open[i].line[1], k_open[i].line[2]) <= 2.6 ||
                    to_line(x, y, k_open[i].tip[0], k_open[i].tip[1]) <= 2.6 ||
                    to_line(x, y, k_open[i].tip[1], k_open[i].tip[2]) <= 2.6)
                    b[(py * 48 + px) >> 3] |= 0x80 >> (px & 7);
            }
            picture("open head", b, k_open[i].slight ? (m ? NAV_TURN_SLIGHT_LEFT : NAV_TURN_SLIGHT_RIGHT)
                                                     : (m ? NAV_TURN_LEFT : NAV_TURN_RIGHT));
        }
        P u[28] = { { 36, 45 } };
        const int n = arc(u + 1, 25, 16, 11, 0, -180) + 1;
        u[n] = (P) { 14, 30 };
        stroke(b, u, n + 1, 3.4, 15, .8, m);
        picture("back", b, NAV_TURN_BACK);
    }
    /* The pin; a ring to be left alone; nothing at all; everything; noise. */
    memset(b, 0, sizeof(b));
    for (int py = 0; py < 48; py++) for (int px = 0; px < 48; px++) {
        const double x = px + .5, y = py + .5, r = hypot(x - 24, y - 18);
        if ((r <= 15 && r >= 6) || (y > 25 && y < 46 && fabs(x - 24) <= (46 - y) * .6 && r >= 6))
            b[(py * 48 + px) >> 3] |= 0x80 >> (px & 7);
    }
    picture("pin", b, NAV_TURN_ARRIVE);
    P ring[25];
    stroke(b, ring, arc(ring, 24, 24, 15, 140, 400), 3.4, 13, .8, false);
    const nav_turn_t t = nav_turn_of_icon(b);
    CHECK(t == NAV_TURN_UNKNOWN || t == NAV_TURN_ROUNDABOUT);
    memset(b, 0, sizeof(b));
    CHECK(nav_turn_of_icon(b) == NAV_TURN_UNKNOWN);
    memset(b, 0xff, sizeof(b));
    CHECK(nav_turn_of_icon(b) == NAV_TURN_UNKNOWN);
    unsigned r = 5;
    int said = 0;
    for (int i = 0; i < 3000; i++) {
        for (int j = 0; j < NAV_ICON_BYTES; j++) b[j] = (r = r * 1103515245u + 12345u) >> 16;
        said += nav_turn_of_icon(b) != NAV_TURN_UNKNOWN;
    }
    CHECK(!said);
}

/* ---- a drive ----------------------------------------------------------------- */

static const char *const k_name[] = {
#define N(x) [NAV_CLIP_##x] = #x
    N(FAR_50), N(FAR_100), N(FAR_150), N(FAR_200), N(FAR_250), N(FAR_300), N(FAR_350), N(FAR_1000),
    N(LEFT), N(RIGHT), N(SLIGHT_LEFT), N(SLIGHT_RIGHT), N(STRAIGHT), N(BACK), N(ROUNDABOUT),
    N(EXIT_1), N(EXIT_2), N(EXIT_3), N(EXIT_4), N(EXIT_5), N(EXIT_6), N(TO_PLACE), N(ARRIVING), N(TURN), N(NEXT),
    N(AHEAD), N(AHEAD_100), N(AHEAD_200), N(AHEAD_300), N(AHEAD_400), N(AHEAD_500), N(AHEAD_600),
    N(AHEAD_700), N(AHEAD_800), N(AHEAD_900), N(AHEAD_1000), N(CAMERA), N(POLICE), N(ACCIDENT), N(TRAFFIC),
    N(WORKS), N(CLOSED), N(BUMP), N(CURVE), N(JUNCTION), N(PEOPLE), N(RAILWAY), N(LIGHT), N(CAR), N(CAREFUL),
    N(SPEEDING), N(LINKED), N(LOST),
#undef N
};
_Static_assert(sizeof(k_name) / sizeof(*k_name) == NAV_CLIP_COUNT, "a clip without a name here");

static nav_t n;
static nav_say_t s;
static int64_t now, busy_till;
static char heard[2000];

static void start(void)
{
    nav_init(&n, 60000);
    nav_say_init(&s);
    now = busy_till = 0;
    heard[0] = 0;
}

/* `ms` go by; a phrase takes a second and a half of it. */
static void wait(int ms)
{
    for (int i = 0; i < ms; i += 100, now += 100) {
        nav_phrase_t p;
        nav_tick(&n, now);
        if (!nav_say_next(&s, &n, now, now >= busy_till, &p)) continue;
        CHECK(now >= busy_till && p.count >= 1 && p.count <= NAV_SAY_CLIPS);
        busy_till = now + 1500;
        for (int c = 0; c < p.count; c++) {
            CHECK(p.clip[c] < NAV_CLIP_COUNT);
            strcat(heard, k_name[p.clip[c]]);
            strcat(heard, c + 1 < p.count ? "+" : " ");
        }
    }
}

static void expect(int line, const char *what)
{
    if (strcmp(heard, what)) { s_bad++; printf("FAILED line %d: heard \"%s\"\n                 not \"%s\"\n", line, heard, what); }
    heard[0] = 0;
}
#define HEARD(x) expect(__LINE__, x)

static void hello(void)
{
    const uint8_t b[8] = { 0xab, 0, 5, 0xfe, 0xca, 0, 0, 1 };
    nav_link(&n, true, now);
    nav_feed(&n, b, 8);
}

static void route(const char *far, const char *street, uint32_t crc)
{
    uint8_t p[512] = { 0xab, 0, 0, 0xfe, 0xef, 0x80, crc != 0, 1, crc >> 24, crc >> 16, crc >> 8, crc };
    const char *const t[6] = { far, "", "", "", street, "" };
    size_t k = 12;
    for (int i = 0; i < 6; i++) { strcpy((char *)p + k, t[i]); k += strlen(t[i]) + 1; }
    p[1] = (k - 3) >> 8; p[2] = k - 3;
    CHECK(nav_feed(&n, p, k) == NAV_GOT_NEWS);
}

static void arrow(uint32_t crc, bool left)
{
    uint8_t b[NAV_ICON_BYTES];
    const P turn[] = { { 13, 45 }, { 13, 18 }, { 32, 18 } };
    stroke(b, turn, 3, 3.4, 15, .8, left);
    for (int i = 0; i < 3; i++) {
        uint8_t p[107] = { 0xab, 0, 104, 0xfe, 0xee, 0, i, crc >> 24, crc >> 16, crc >> 8, crc };
        memcpy(p + 11, b + i * 96, 96);
        CHECK(nav_feed(&n, p, 107) == NAV_GOT_NEWS);
    }
}

static void waze(int speed, int limit, int sign, const char *far)
{
    uint8_t p[64] = { 0xab, 0, 0, 0xfe, 0xd5, 0x80, speed >> 8, speed, limit, 0, sign };
    strcpy((char *)p + 11, far);
    const size_t k = 11 + strlen(far) + 2;
    p[2] = k - 3;
    CHECK(nav_feed(&n, p, k) == NAV_GOT_NEWS);
}

static void drive(void)
{
    start();
    wait(3000);
    HEARD("");
    hello();
    wait(3000);
    HEARD("LINKED ");

    /* Down to a turn, a hundred metres in five seconds, said again every second. */
    for (int m = 1300; m >= 0; m -= 50) {
        char t[16];
        if (m >= 1000) snprintf(t, sizeof(t), "%d,%d km", m / 1000, m % 1000 / 100);
        else snprintf(t, sizeof(t), "%d m", m);
        for (int i = 0; i < 3; i++) { route(t, "Rẽ phải vào Lê Lợi", 0); wait(800); }
    }
    HEARD("FAR_1000+RIGHT FAR_350+RIGHT RIGHT ");
    /* The same words for the next turn, already near; and the GPS wobbles. */
    route("250 m", "Rẽ phải vào Lê Lợi", 0); wait(3000);
    route("200 m", "Rẽ phải vào Lê Lợi", 0); wait(3000);
    route("240 m", "Rẽ phải vào Lê Lợi", 0); wait(3000);
    route("40 m", "Rẽ phải vào Lê Lợi", 0); wait(3000);
    route("70 m", "Rẽ phải vào Lê Lợi", 0); wait(3000);
    HEARD("FAR_250+RIGHT RIGHT ");
    /* A street alone, and the arrow a little later. */
    route("300 m", "Nguyễn Huệ", 9); wait(500);
    HEARD("");
    arrow(9, true); wait(2000);
    HEARD("FAR_300+LEFT ");
    route("50 m", "Nguyễn Huệ", 9); wait(3000);
    HEARD("LEFT ");
    /* No arrow comes, or none is promised: a turn, but no side made up. */
    route("200 m", "Pasteur", 10); wait(3000);
    HEARD("FAR_200+TURN ");
    route("30 m", "Hai Bà Trưng", 0); wait(3000);
    HEARD("TURN ");
    /* Without a distance it is only what comes next, once; without a side either, nothing.
     * A distance that turns up later is used. */
    route("Rẽ phải", "Rẽ phải vào Lê Lợi", 0); wait(20000);
    HEARD("NEXT+RIGHT ");
    route("300 m", "Rẽ phải vào Lê Lợi", 0); wait(3000);
    route("Rẽ phải", "Rẽ phải vào Lê Lợi", 0); wait(20000);
    HEARD("FAR_300+RIGHT ");
    route("", "Võ Thị Sáu", 0); wait(20000);
    route("", "Đi thẳng", 0); wait(20000);
    HEARD("");
    route("", "Điện Biên Phủ", 12); wait(3000);
    HEARD("");
    arrow(12, true); wait(3000);
    HEARD("NEXT+LEFT ");
    /* Straight on: once. The roundabout: with its way out. */
    route("1,2 km", "Đi thẳng", 0); wait(2000);
    route("1 km", "Đi thẳng", 0); wait(2000);
    HEARD("");
    route("300 m", "Đi thẳng", 0); wait(2000);
    route("20 m", "Đi thẳng", 0); wait(2000);
    HEARD("FAR_300+STRAIGHT ");
    route("300 m", "Tại vòng xoay, đi theo lối ra thứ 2", 0); wait(3000);
    route("50 m", "Tại vòng xoay, đi theo lối ra thứ 2", 0); wait(3000);
    HEARD("FAR_300+ROUNDABOUT+EXIT_2 ROUNDABOUT+EXIT_2 ");

    /* The two in turns, three seconds each, as the app does it. The camera once, the turn
     * twice, too fast after two seconds of it and again after a minute. */
    for (int i = 0; i < 30; i++) {
        char t[16];
        snprintf(t, sizeof(t), "%d m", 1500 - i * 50);
        route(t, "Rẽ trái", 0); wait(3000);
        snprintf(t, sizeof(t), "%d m", 600 - i * 50);
        if (i < 12) waze(48, 50, NAV_SIGN_CAMERA, t); else waze(56, 50, NAV_SIGN_NONE, "");
        wait(3000);
    }
    HEARD("AHEAD_600+CAMERA FAR_1000+LEFT SPEEDING SPEEDING FAR_350+LEFT LEFT ");
    /* A needle on the limit is let be. The next camera is another one, and so is a policeman. */
    for (int i = 0; i < 20; i++) { waze(52, 50, NAV_SIGN_NONE, ""); wait(2000); }
    HEARD("");
    waze(40, 50, NAV_SIGN_CAMERA, "300 m"); wait(2000);
    waze(40, 50, NAV_SIGN_CAMERA, "50 m"); wait(2000);
    waze(40, 50, NAV_SIGN_CAMERA, "800 m"); wait(2000);
    waze(40, 50, NAV_SIGN_POLICE, ""); wait(2000);
    waze(40, 50, NAV_SIGN_OTHER, "1 km"); wait(2000);
    HEARD("AHEAD_300+CAMERA AHEAD_800+CAMERA AHEAD+POLICE CAREFUL ");
    /* Every sign has a clip. */
    for (int i = NAV_SIGN_CAMERA; i < NAV_SIGN_COUNT; i++) {
        waze(40, 50, i, "1,1 km"); wait(3000);
        CHECK(!strncmp(heard, "AHEAD_1000+", 11) && strlen(heard) > 13);
        heard[0] = 0;
    }
    /* Too fast for a moment. */
    waze(70, 50, 0, ""); wait(1500);
    waze(50, 50, 0, ""); wait(5000);
    HEARD("");

    /* The phone: a short drop is not worth a word, a long one is. */
    route("900 m", "Rẽ trái", 0); wait(2000);
    nav_link(&n, false, now); wait(2000);
    hello(); route("900 m", "Rẽ trái", 0); wait(3000);
    HEARD("");
    nav_link(&n, false, now); wait(20000);
    HEARD("LOST ");
    hello(); wait(3000);
    HEARD("LINKED ");
    route("Sắp đến nơi", "Trường Đại học Bách khoa", 0); wait(20000);
    HEARD("ARRIVING ");
    route("300 m", "Bạn đã đến nơi", 0); wait(3000);
    HEARD("FAR_300+TO_PLACE ");

    /* Anything in any order: it never talks over itself (see wait) and never on end. */
    static const char *const far[] = { "", "20 m", "90 m", "350 m", "1 km", "4 km", "Đang tải" };
    static const char *const st[] = { "", "Rẽ trái", "Lê Lợi", "Đi thẳng", "Ra lối thứ 4", "Đến nơi" };
    unsigned r = 11;
    for (int i = 0; i < 200000; i++) {
        r = r * 1103515245u + 12345u;
        const unsigned v = r >> 16;
        switch (v % 9) {
        case 0: nav_link(&n, false, now); break;
        case 1: hello(); break;
        case 2: case 3: case 4: if (n.buddy) route(far[v / 9 % 7], st[v / 63 % 6], v / 378 % 3); break;
        case 5: case 6: if (n.buddy) waze(v / 9 % 120, v / 9 % 2 * 50, v / 18 % NAV_SIGN_COUNT, far[v / 270 % 7]); break;
        default: break;
        }
        wait(v % 5 * 300);
        heard[0] = 0;
    }
}

/* ---- the clips --------------------------------------------------------------- */

static uint8_t *load(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *b = malloc(4000000);
    *len = fread(b, 1, 4000000, f);
    fclose(f);
    return b;
}

static void clips(const char *path, const char *wavs)
{
    size_t len;
    uint8_t *b = load(path, &len);
    if (!b) { printf("FAILED no %s\n", path); s_bad++; return; }
    CHECK(nav_clip_count(b, len) == NAV_CLIP_COUNT);
    static int16_t pcm[16000 * 6];
    nav_clip_reader_t r;
    double longest = 0, all = 0;
    int compared = 0;
    for (int c = 0; c < NAV_CLIP_COUNT; c++) {
        CHECK(nav_clip_open(&r, b, len, c));
        size_t k = 0, got;
        while (k < 16000 * 6 && (got = nav_clip_read(&r, pcm + k, 320))) k += got;
        double sum = 0;
        int peak = 0;
        for (size_t i = 0; i < k; i++) { sum += (double)pcm[i] * pcm[i]; if (abs(pcm[i]) > peak) peak = abs(pcm[i]); }
        const double secs = k / 16000.0, rms = sqrt(sum / k);
        if (secs < .3 || secs > 3 || rms < 1000 || peak < 8000) {
            s_bad++;
            printf("FAILED clip %s: %.2f s, rms %.0f, peak %d\n", k_name[c], secs, rms, peak);
        }
        all += secs;
        if (secs > longest) longest = secs;
        if (!wavs) continue;
        char name[300];
        size_t wl;
        snprintf(name, sizeof(name), "%s/%s.wav", wavs, k_name[c]);
        uint8_t *w = load(name, &wl);
        if (!w) continue;
        /* The Python decoder's idea of the same clip. */
        if (wl != 44 + k * 2 || memcmp(w + 44, pcm, k * 2)) { s_bad++; printf("FAILED clip %s is not its wav\n", k_name[c]); }
        else compared++;
        free(w);
    }
    CHECK(!nav_clip_open(&r, b, len, NAV_CLIP_COUNT) && !nav_clip_open(&r, b, len, -1));
    CHECK(!nav_clip_open(&r, b, len - 1, NAV_CLIP_COUNT - 1) && !nav_clip_count(b, 7) && !nav_clip_count(b, 100));
    printf("%d clips, %.0f s, the longest %.1f s", NAV_CLIP_COUNT, all, longest);
    if (wavs) printf(", %d the same as their wav", compared);
    puts("");
    free(b);
}

int main(int argc, char **argv)
{
    words();
    pictures();
    drive();
    if (argc > 1) clips(argv[1], argc > 2 ? argv[2] : NULL);
    puts(s_bad ? "nav_say: FAILED" : "nav_say: all good");
    return s_bad != 0;
}
