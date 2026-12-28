/* The rules in main/nav.c, on a laptop. Run by tools/nav_check.sh.
 *
 * The packets are built here from the format in docs/navigation.md, not recorded from a
 * phone; BuddyNav's tools/check_board.sh puts what the app itself makes through this. */
#include "nav.h"
#include <stdio.h>
#include <string.h>

static int s_bad;
#define CHECK(x) do { if (!(x)) { s_bad++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static size_t route(uint8_t *p, int state, int icon, uint32_t crc, const char *title,
                    const char *dur, const char *dist, const char *eta, const char *dir)
{
    const char *const t[6] = { title, dur, dist, eta, dir, "" };
    size_t n = 12;
    memset(p, 0, 12);
    for (int i = 0; i < 6; i++) { strcpy((char *)p + n, t[i]); n += strlen(t[i]) + 1; }
    p[0] = 0xab; p[1] = (n - 3) >> 8; p[2] = n - 3; p[3] = 0xfe; p[4] = 0xef;
    p[5] = state; p[6] = icon; p[7] = 1;
    p[8] = crc >> 24; p[9] = crc >> 16; p[10] = crc >> 8; p[11] = crc;
    return n;
}

/* Buddy Nav connects, and says so first. */
static void buddy_up(nav_t *n, int64_t now)
{
    const uint8_t hello[8] = { 0xab, 0, 5, 0xfe, 0xca, 0, 0, 1 };
    nav_link(n, true, now);
    CHECK(!n->buddy);
    CHECK(nav_feed(n, hello, 8) == NAV_GOT_NEWS && n->buddy);
}

static size_t icon(uint8_t *p, int part, uint32_t crc, int fill)
{
    const uint8_t h[11] = { 0xab, 0, 104, 0xfe, 0xee, 0, part, crc >> 24, crc >> 16, crc >> 8, crc };
    memcpy(p, h, 11);
    memset(p + 11, fill, 96);
    return 107;
}

/* As a phone with the smallest packets sends it: 20 bytes, then a counter and 19. */
static nav_got_t pieces(nav_t *n, const uint8_t *p, size_t len, int drop)
{
    nav_got_t got = nav_feed(n, p, len < 20 ? len : 20);
    for (size_t at = 20, i = 0; at < len; at += 19, i++) {
        uint8_t b[20] = { (uint8_t)i };
        size_t k = len - at < 19 ? len - at : 19;
        memcpy(b + 1, p + at, k);
        if ((int)i != drop) got = nav_feed(n, b, k + 1);
    }
    return got;
}

static size_t drive(uint8_t *p, int state, int speed, int limit, int unit, int sign, const char *far, const char *what)
{
    const uint8_t h[11] = { 0xab, 0, 0, 0xfe, 0xd5, state, speed >> 8, speed, limit, unit, sign };
    size_t n = 11;
    memcpy(p, h, 11);
    strcpy((char *)p + n, far); n += strlen(far) + 1;
    strcpy((char *)p + n, what); n += strlen(what) + 1;
    p[2] = n - 3;
    return n;
}

/* Buddy Nav with Waze: no directions, and numbers that grow old in seconds. */
static void waze(nav_t *n)
{
    uint8_t p[512];
    nav_init(n, 60000);
    buddy_up(n, 0);
    size_t len = drive(p, 0x80, 57, 50, 0, NAV_SIGN_CAMERA, "200\xc2\xa0m", "Camera tốc độ");
    CHECK(pieces(n, p, len, -1) == NAV_GOT_NEWS && n->phase == NAV_DRIVE);
    CHECK(n->drive.speed == 57 && n->drive.limit == 50 && !n->drive.mph && n->drive.sign == NAV_SIGN_CAMERA);
    CHECK(!strcmp(n->drive.far, "200 m") && !strcmp(n->drive.words, "Camera tốc độ"));
    /* A piece lost: the last whole one stays. */
    len = drive(p, 0x80, 99, 80, 0, NAV_SIGN_POLICE, "1 km", "Cảnh sát phía trước");
    CHECK(pieces(n, p, len, 0) == NAV_GOT_NOTHING && n->drive.speed == 57);
    /* Unknown is not zero; a sign from a newer app; the largest limit. */
    len = drive(p, 0x80, 0xffff, 254, 1, 77, "", "Something new");
    CHECK(nav_feed(n, p, len) == NAV_GOT_NEWS && n->drive.speed == -1 && n->drive.limit == 254);
    CHECK(n->drive.mph && n->drive.sign == NAV_SIGN_OTHER && !n->drive.far[0]);
    len = drive(p, 0x80, 0, 0, 0, 0, "", "");
    CHECK(nav_feed(n, p, len) == NAV_GOT_NEWS && n->drive.speed == 0 && !n->drive.limit && !n->drive.sign);
    CHECK(nav_feed(n, p, 10) == NAV_GOT_NOTHING);
    p[5] = 0x13;
    CHECK(nav_feed(n, p, len) == NAV_GOT_NOTHING && n->phase == NAV_DRIVE);
    /* Kept fresh, then not. */
    p[5] = 0x80;
    nav_tick(n, 1000);
    nav_tick(n, 9000);
    CHECK(n->phase == NAV_DRIVE);
    nav_feed(n, p, len);
    nav_tick(n, 9100);
    nav_tick(n, 17100);
    CHECK(n->phase == NAV_DRIVE);
    nav_tick(n, 17101);
    CHECK(n->phase == NAV_WAITING);
    /* Waze put away; Google Maps instead; and Waze again. */
    len = drive(p, 0x40, 0, 0, 0, 0, "", "");
    CHECK(nav_feed(n, p, len) == NAV_GOT_NEWS && n->phase == NAV_HIDDEN);
    len = route(p, 0x80, 0, 1, "1 km", "", "", "", "B");
    CHECK(nav_feed(n, p, len) == NAV_GOT_NEWS && n->phase == NAV_ROUTE && n->buddy);
    nav_tick(n, 900000);
    CHECK(n->phase == NAV_ROUTE);
    len = drive(p, 0x80, 12, 0, 0, 0, "", "");
    nav_feed(n, p, len);
    nav_link(n, false, 900100);
    CHECK(n->phase == NAV_LOST && !n->buddy);
    nav_link(n, true, 900200);
    nav_feed(n, p, len);
    CHECK(n->phase == NAV_DRIVE);
    /* The two in turns, three seconds each: the arrow, sent once, is there each time. */
    len = route(p, 0x80, 1, 40, "300 m", "", "", "", "A");
    nav_feed(n, p, len);
    for (int i = 0; i < 3; i++) { len = icon(p, i, 40, 0x30 + i); nav_feed(n, p, len); }
    CHECK(n->icon_ready);
    for (int i = 0; i < 10; i++) {
        nav_tick(n, 901000 + i * 6000);
        len = drive(p, 0x80, 40 + i, 50, 0, NAV_SIGN_POLICE, "300 m", "B");
        CHECK(nav_feed(n, p, len) == NAV_GOT_NEWS && n->phase == NAV_DRIVE && n->drive.speed == 40 + i);
        nav_tick(n, 904000 + i * 6000);
        CHECK(n->phase == NAV_DRIVE);
        len = route(p, 0x80, 1, 40, "290 m", "", "", "", "A");
        CHECK(nav_feed(n, p, len) == NAV_GOT_NEWS && n->phase == NAV_ROUTE);
        CHECK(n->icon_ready && n->icon[0] == 0x30 && n->icon[287] == 0x32);
    }
    /* Rubbish of every length inside a packet of this kind. */
    unsigned r = 3;
    for (int i = 0; i < 1000000; i++) {
        const size_t k = 11 + ((r = r * 1103515245u + 12345u) >> 16 & 255);
        for (size_t j = 5; j < k; j++) p[j] = (r = r * 1103515245u + 12345u) >> 16;
        p[0] = 0xab; p[1] = (k - 3) >> 8; p[2] = k - 3; p[3] = 0xfe; p[4] = 0xd5; p[5] = 0x80;
        nav_feed(n, p, k);
        CHECK(n->drive.sign < NAV_SIGN_COUNT && strlen(n->drive.far) < sizeof(n->drive.far) &&
              strlen(n->drive.words) < sizeof(n->drive.words));
    }
}

/* `nav_sim.py --dry-run | nav_check -`: what the kit would make of that trip. */
static int follow(void)
{
    static nav_t n;
    char line[1100];
    int arrows = 0;
    nav_init(&n, 60000);
    buddy_up(&n, 0);
    while (fgets(line, sizeof(line), stdin)) {
        uint8_t b[512];
        size_t k = 0;
        for (unsigned v; k < sizeof(b) && sscanf(line + 2 * k, "%2x", &v) == 1; k++) b[k] = v;
        const bool had = n.icon_ready;
        if (nav_feed(&n, b, k) != NAV_GOT_NEWS) continue;
        if (n.phase == NAV_DRIVE) {
            printf("speed %d limit %d %s sign %d | %s | %s\n", n.drive.speed, n.drive.limit,
                   n.drive.mph ? "mph" : "km/h", n.drive.sign, n.drive.far, n.drive.words);
            continue;
        }
        if (n.icon_ready && !had) arrows++;
        if (n.icon_ready != had || !n.wants_icon)
            printf("%-12s arrow:%d | %s | %s | %s | %s\n", n.route.title, n.icon_ready,
                   n.route.directions, n.route.eta, n.route.duration, n.route.distance);
    }
    if (n.phase == NAV_HIDDEN) { puts("ends with Waze hidden"); return 0; }
    printf("%d arrows, %s\n", arrows, n.phase == NAV_ROUTE ? "on a trip" : "NOT on a trip");
    return n.phase != NAV_ROUTE;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-")) return follow();
    static nav_t n;
    uint8_t p[1024];
    size_t len;

    nav_init(&n, 60000);
    CHECK(n.phase == NAV_WAITING && !n.linked);

    /* Another app with the same packets: its hello has a version in it, or it has none.
     * Nothing it sends is shown. */
    nav_link(&n, true, 0);
    const uint8_t other[13] = { 0xab, 0, 10, 0xfe, 0xca, 0, 0, 1, '3', '.', '9', '.', '3' };
    CHECK(nav_feed(&n, other, 13) == NAV_GOT_STRANGER && !n.buddy);
    len = route(p, 0x80, 1, 7, "350 m", "", "", "", "A");
    CHECK(pieces(&n, p, len, -1) == NAV_GOT_STRANGER && n.phase == NAV_WAITING && !n.route.title[0]);
    len = icon(p, 0, 7, 1);
    CHECK(nav_feed(&n, p, len) == NAV_GOT_STRANGER && !n.icon_parts);
    /* Nor an app that sends something else altogether, until Buddy Nav says hello. */
    const uint8_t words[] = "N|4|320 m|Le Loi|34|60|10:45|14 phut|0\n";
    CHECK(nav_feed(&n, words, 20) == NAV_GOT_STRANGER && nav_feed(&n, words + 20, 20) == NAV_GOT_STRANGER);
    CHECK(n.phase == NAV_WAITING && !n.route.title[0]);
    buddy_up(&n, 0);
    CHECK(nav_feed(&n, words, 20) == NAV_GOT_NOTHING && n.phase == NAV_WAITING);
    nav_link(&n, false, 0);
    CHECK(n.phase == NAV_WAITING);
    buddy_up(&n, 0);

    /* Whole, with a no-break space and a newline in it. */
    len = route(p, 0x80, 1, 7, "350\xc2\xa0m", "14 min", "5,2\xe2\x80\xafkm", "10:45, 28 Dec", "Nguyễn Huệ\nQuận 1");
    CHECK(nav_feed(&n, p, len) == NAV_GOT_NEWS);
    CHECK(n.phase == NAV_ROUTE);
    CHECK(!strcmp(n.route.title, "350 m"));
    CHECK(!strcmp(n.route.distance, "5,2 km"));
    CHECK(!strcmp(n.route.duration, "14 min"));
    CHECK(!strcmp(n.route.eta, "10:45, 28 Dec"));
    CHECK(!strcmp(n.route.directions, "Nguyễn Huệ Quận 1"));
    CHECK(!n.icon_ready);

    /* The arrow: only once all of it is here, and the right one. */
    for (int i = 0; i < 3; i++) {
        CHECK(!n.icon_ready);
        len = icon(p, i, 7, 0x10 + i);
        CHECK(pieces(&n, p, len, -1) == NAV_GOT_NEWS);
    }
    CHECK(n.icon_ready && n.icon[0] == 0x10 && n.icon[96] == 0x11 && n.icon[287] == 0x12);
    len = route(p, 0x80, 1, 8, "50 m", "", "", "", "A");
    nav_feed(&n, p, len);
    CHECK(!n.icon_ready);                              /* a new turn, an old arrow */
    len = route(p, 0x80, 1, 7, "50 m", "", "", "", "A");
    nav_feed(&n, p, len);
    CHECK(n.icon_ready);                               /* back to one the kit still has */
    len = route(p, 0x80, 0, 7, "50 m", "", "", "", "A");
    nav_feed(&n, p, len);
    CHECK(!n.icon_ready);
    /* Before the words, and with a checksum of its own. */
    for (int i = 0; i < 3; i++) { len = icon(p, i, 9, 1); nav_feed(&n, p, len); }
    len = route(p, 0x80, 1, 9, "50 m", "", "", "", "A");
    nav_feed(&n, p, len);
    CHECK(n.icon_ready);
    len = route(p, 0x80, 1, 20, "50 m", "", "", "", "A");
    nav_feed(&n, p, len);
    CHECK(!n.icon_ready);
    for (int i = 0; i < 3; i++) { len = icon(p, i, 21, 1); nav_feed(&n, p, len); }
    CHECK(n.icon_ready);

    /* In pieces, and with one missing: the last whole one stays. */
    len = route(p, 0x80, 0, 1, "1.5 km", "9 min", "4 km", "11:02", "Đường Điện Biên Phủ");
    CHECK(pieces(&n, p, len, -1) == NAV_GOT_NEWS && !strcmp(n.route.title, "1.5 km"));
    CHECK(!strcmp(n.route.directions, "Đường Điện Biên Phủ"));
    len = route(p, 0x80, 0, 1, "900 m", "9 min", "4 km", "11:02", "Đường Điện Biên Phủ");
    CHECK(pieces(&n, p, len, 1) == NAV_GOT_NOTHING && !strcmp(n.route.title, "1.5 km"));

    /* A long street is cut between letters. */
    char lng[400] = "";
    for (int i = 0; i < 90; i++) strcat(lng, "ệ");
    len = route(p, 0x80, 0, 1, "1 km", "", "", "", lng);
    nav_feed(&n, p, len);
    CHECK(strlen(n.route.directions) % 3 == 0 && strlen(n.route.directions) >= 156);

    /* The phone goes away: say so, then give up; and come back. */
    nav_link(&n, false, 1000);
    CHECK(n.phase == NAV_LOST);
    nav_tick(&n, 60000);
    CHECK(n.phase == NAV_LOST);
    buddy_up(&n, 60500);
    CHECK(n.phase == NAV_LOST);
    len = route(p, 0x80, 0, 1, "1 km", "", "", "", "B");
    nav_feed(&n, p, len);
    CHECK(n.phase == NAV_ROUTE);
    nav_link(&n, false, 70000);
    nav_tick(&n, 130001);
    CHECK(n.phase == NAV_WAITING);

    /* The end of a trip; and a state nobody has. */
    buddy_up(&n, 140000);
    nav_feed(&n, p, len);
    CHECK(n.phase == NAV_ROUTE);
    p[5] = 0x00;
    CHECK(nav_feed(&n, p, len) == NAV_GOT_NEWS && n.phase == NAV_WAITING);
    const uint8_t off[6] = { 0xab, 0, 3, 0xfe, 0xef, 0xff };
    CHECK(nav_feed(&n, off, 6) == NAV_GOT_NOTHING && n.phase == NAV_WAITING);

    /* Somebody's message is not directions; nor is rubbish, whatever length it claims. */
    const uint8_t sms[10] = { 0xab, 0, 7, 0xff, 0x72, 0x80, 1, 2, 'h', 'i' };
    CHECK(nav_feed(&n, sms, 10) == NAV_GOT_NOTHING);
    unsigned r = 1;
    for (int i = 0; i < 2000000; i++) {
        size_t k = (r = r * 1103515245u + 12345u) >> 16 & 63;
        for (size_t j = 0; j < k; j++) p[j] = (r = r * 1103515245u + 12345u) >> 16;
        if (i % 3 == 0) { p[0] = 0xab; p[1] = i % 7 ? 0 : 1; p[3] = 0xfe; p[4] = i % 2 ? 0xef : 0xee; p[5] = 0x80; }
        else if (i % 3 == 1) p[0] = i / 3 % 4;
        nav_feed(&n, p, k);
    }
    CHECK(strlen(n.route.title) < sizeof(n.route.title));
    CHECK(strlen(n.route.directions) < sizeof(n.route.directions));

    CHECK(nav_is_near("100 m") && nav_is_near("50m") && !nav_is_near("150 m"));
    CHECK(!nav_is_near("1 km") && !nav_is_near("Arriving") && !nav_is_near("") && !nav_is_near("1.5 km"));

    waze(&n);

    puts(s_bad ? "nav: FAILED" : "nav: all good");
    return s_bad != 0;
}
