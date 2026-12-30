/* The directions screen on the host: every state it has, one PPM each.
 *
 *   CC=gcc AR=ar bash sim/nav.sh [dir]        FACE_ROT=-155 for the glass as built
 *
 * The packets go through main/nav.c, so what is drawn is what a phone sending them
 * would get. The arrow is a stand-in drawn here; Buddy Nav sends Google's own. */
#include "lvgl.h"
#include "nav_ui.h"
#include "prov.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 240
#define H 240

static uint16_t fb[W * H], buf1[W * H / 10], buf2[W * H / 10];
static uint32_t s_ms;
static uint32_t tick_cb(void) { return s_ms; }

int face_rot_deg(void) { const char *e = getenv("FACE_ROT"); return e ? atoi(e) : 0; }
const char *prov_serial(void) { return "ESP32-a1b2c3d4e5f6"; }

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    const int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++, px += w * 2) memcpy(&fb[y * W + a->x1], px, w * 2);
    lv_display_flush_ready(d);
}

static nav_t s_nav;
static const char *s_dir;

static void shot(const char *name)
{
    nav_ui_draw(&s_nav);
    for (int i = 0; i < 5; i++) { s_ms += 40; lv_timer_handler(); }
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", s_dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        /* What the round glass does not show, so that words lost there are seen to be. */
        const float dx = i % W - 119.5f, dy = i / W - 119.5f;
        const uint16_t v = fb[i];
        uint8_t c[3] = { (v >> 11) << 3, (v >> 5 & 63) << 2, (v & 31) << 3 };
        if (hypotf(dx, dy) > 120) c[0] = c[1] = c[2] = (c[0] | c[1] | c[2]) ? 255 : 70;
        fwrite(c, 1, 3, f);
    }
    fclose(f);
}

static void route(const char *title, const char *dur, const char *dist, const char *eta,
                  const char *dir, bool arrow)
{
    const char *const t[6] = { title, dur, dist, eta, dir, "" };
    uint8_t p[512] = { 0xab, 0, 0, 0xfe, 0xef, 0x80, arrow, 1, 0, 0, 0, 1 };
    size_t n = 12;
    for (int i = 0; i < 6; i++) { strcpy((char *)p + n, t[i]); n += strlen(t[i]) + 1; }
    p[1] = (n - 3) >> 8; p[2] = n - 3;
    nav_feed(&s_nav, p, n);
}

static void drive(int speed, int limit, int sign, const char *far, const char *what)
{
    uint8_t p[256] = { 0xab, 0, 0, 0xfe, 0xd5, 0x80, speed >> 8, speed, limit, 0, sign };
    size_t n = 11;
    strcpy((char *)p + n, far); n += strlen(far) + 1;
    strcpy((char *)p + n, what); n += strlen(what) + 1;
    p[2] = n - 3;
    nav_feed(&s_nav, p, n);
}

/* Turn right: a stem, a bend, a head. */
static bool dot(int x, int y)
{
    if (x >= 12 && x < 18 && y >= 18 && y < 44) return true;
    if (y >= 14 && y < 20 && x >= 12 && x < 32) return true;
    return x >= 30 && x < 44 && abs(y - 17) <= (44 - x) * 11 / 14;
}

static void arrow(void)
{
    uint8_t p[3][107];
    memset(p, 0, sizeof(p));
    for (int i = 0; i < 3; i++) {
        const uint8_t h[11] = { 0xab, 0, 104, 0xfe, 0xee, 0, i, 0, 0, 0, 1 };
        memcpy(p[i], h, 11);
    }
    for (int b = 0; b < 48 * 48; b++)
        if (dot(b % 48, b / 48)) p[b / 768][11 + b % 768 / 8] |= 0x80 >> (b & 7);
    for (int i = 0; i < 3; i++) nav_feed(&s_nav, p[i], 107);
}

int main(int argc, char **argv)
{
    s_dir = argc > 1 ? argv[1] : "sim/frames";
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(W, H);
    lv_display_set_flush_cb(d, flush_cb);
    lv_display_set_buffers(d, buf1, buf2, sizeof(buf1), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);

    nav_init(&s_nav, 60000);
    nav_ui_create(scr);
    shot("01_waiting");
    nav_ui_talk(true, 0);
    shot("01_waiting_ready");
    nav_link(&s_nav, true, 0);
    shot("02_connected");
    nav_feed(&s_nav, (const uint8_t[]){ 0xab, 0, 5, 0xfe, 0xca, 0, 0, 1 }, 8);
    route("350 m", "14 min", "5,2 km", "10:45, 28 Dec", "Nguyễn Huệ", true);
    shot("03_no_arrow_yet");
    arrow();
    shot("04_turn");
    route("80 m", "14 min", "5 km", "10:45, 28 Dec", "Rẽ phải vào Đường Nguyễn Thị Minh Khai", true);
    shot("05_near");
    nav_ui_talk(true, 0x00e676);
    shot("05_near_listening");
    nav_ui_talk(true, 0);
    route("1.5 km", "1 hr 14 min", "125 km", "10:45 PM", "Xa lộ Hà Nội / Võ Nguyên Giáp hướng về Cao tốc TP.HCM - Long Thành - Dầu Giây", true);
    shot("06_long");
    route("Sắp đến nơi", "1 phút", "50 m", "10:45", "Trường Đại học Bách khoa", true);
    shot("07_arriving");
    route("Đường Điện Biên Phủ", "", "", "", "", false);
    shot("08_words_only");
    route("350 m", "14 min", "5,2 km", "10:45", "Nguyễn Huệ", true);
    nav_link(&s_nav, false, 1000);
    shot("10_lost");

    /* Buddy Nav with Waze. */
    nav_link(&s_nav, false, 0);
    nav_tick(&s_nav, 1000000);
    nav_link(&s_nav, true, 0);
    nav_feed(&s_nav, (const uint8_t[]){ 0xab, 0, 5, 0xfe, 0xca, 0, 0, 1 }, 8);
    shot("30_buddy_connected");
    drive(42, 50, 0, "", "");
    shot("31_no_warning");
    static const char *const k_words[] = { "Vật cản trên đường", "Camera tốc độ", "Cảnh sát", "Tai nạn nghiêm trọng",
        "Kẹt xe", "Công trường", "Đường bị đóng", "Ổ gà", "Khúc cua gấp", "Giao lộ", "Khu vực trường học",
        "Đường sắt cắt ngang", "Đèn giao thông hỏng", "Xe dừng bên đường" };
    static const int k_speed[] = { 38, 57, 8, 105, 120, 80 }, k_limit[] = { 50, 50, 60, 100, 120, 80 };
    static const char *const k_far[] = { "300 m", "1,2 km", "80 m", "" };
    for (int i = 0; i < 14; i++) {
        char name[16];
        drive(k_speed[i % 6], k_limit[i % 6], i + 1, k_far[i % 4], k_words[i]);
        snprintf(name, sizeof(name), "32_waze_%02d", i + 1);
        shot(name);
    }
    drive(-1, 60, 0, "", "");
    shot("33_no_speed");
    drive(-1, 0, 0, "", "");
    shot("34_nothing");
    nav_feed(&s_nav, (const uint8_t[]){ 0xab, 0, 8, 0xfe, 0xd5, 0x40, 0, 0, 0, 0, 0 }, 11);
    shot("35_hidden");
    route("350 m", "14 min", "5,2 km", "10:45", "Nguyễn Huệ", true);
    shot("36_maps_again");
    return 0;
}
