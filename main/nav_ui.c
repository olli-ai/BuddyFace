/* The directions screen. See nav_ui.h. */
#include "nav_ui.h"
#include "board_pins.h"
#include "face_rot.h"
#include "prov.h"
#include "turned.h"
#include "generated/nav_buddy.h"
#include "generated/nav_font.h"

#include <math.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "nav";

/* The distance is the number a driver glances for, so it gets the biggest font the
 * build has. ASCII only, which is all "1.5 km" needs. */
#if LV_FONT_MONTSERRAT_40
#define DIST_FONT (&lv_font_montserrat_40)
#elif LV_FONT_MONTSERRAT_28
#define DIST_FONT (&lv_font_montserrat_28)
#else
#define DIST_FONT (&nav_font_20)
#endif
#if LV_FONT_MONTSERRAT_28
#define LIMIT_3_FONT (&lv_font_montserrat_28)     /* three digits inside the ring */
#else
#define LIMIT_3_FONT (&nav_font_20)
#endif
#define STREET_FONT (&nav_font_20)
#define FOOT_FONT   (&nav_font_16)

#define WHITE  0xffffff
#define GREY   0x9e9e9e
#define AMBER  0xffb300
#define RED    0xe53935
#define HOT    0xff5252               /* red, bright enough for thin strokes */
#define GREEN  0x43a047

/* Laid out for the GC9A01's 240 px circle, from its centre, before the glass's angle.
 * The widths are what the circle leaves at each height, not what the words would like. */
#define ARROW_PX   90
#define ARROW_Y    (-62)
#define DIST_Y     4
#define DIST_W     220
#define STREET_Y   30                /* the TOP of the street, one line or two */
#define STREET_W   178
#define NOTE_Y     (-2)              /* words with no distance over them: higher, so wider */
#define NOTE_W     196
#define NOTE_LINES 3
#define FOOT_Y     95
#define FOOT_W     116

/* With Waze: the warning where the arrow goes, the speed and the limit side by side, and the
 * warning's words at the bottom. Nothing moves when a warning comes or goes, so that the
 * speed is always where the eye last found it. */
#define SPEED_FONT (&nav_digits_68)
#define SPEED_X    (-42)
#define SPEED_Y    12
#define SPEED_W    128
#define UNIT_Y     49
#define LIMIT_PX   76
#define LIMIT_X    66
#define FAR_Y      72
#define WHAT_Y     92
#define WHAT_W     134
#define RING_W     5

/* ---- text blocks ----------------------------------------------------------- */

typedef struct {
    turned_t t;
    char shown[224];
    const lv_font_t *font;
    uint32_t rgb;
    int32_t y;
    int32_t x;                           /* set once */
} block_t;

static lv_obj_t *s_box, *s_ring;
static bool s_ready;                     /* to be talked to */
static block_t s_dist, s_street, s_note, s_foot;
static block_t s_speed = { .x = SPEED_X }, s_unit = { .x = SPEED_X }, s_limit_no = { .x = LIMIT_X };
static block_t s_far, s_what;

static void say(block_t *b, const char *text, const lv_font_t *font, uint32_t rgb, int32_t y)
{
    if (!strcmp(b->shown, text) && b->font == font && b->rgb == rgb && b->y == y) return;
    lv_snprintf(b->shown, sizeof(b->shown), "%s", text);
    b->font = font;
    b->rgb = rgb;
    b->y = y;
    if (!text[0]) { turned_show(&b->t, false); return; }
    const turned_line_t l = { text, font, rgb };
    turned_set(&b->t, &l, 1, b->x, y);
}

static int32_t height_of(const char *text, const lv_font_t *font, int32_t w)
{
    lv_point_t p;
    lv_text_get_size(&p, text, font, 0, 0, w, LV_TEXT_FLAG_NONE);
    return p.y;
}

/* As many lines as there is room for. turned_set would clip the rest, and a street name
 * that simply stops reads as the whole name; "…" says there was more. */
static void fit(char *text, size_t size, const char *from, const lv_font_t *font,
                int32_t w, int lines)
{
    const int32_t max = lines * lv_font_get_line_height(font);
    lv_snprintf(text, size, "%s", from);
    size_t len = strlen(text);
    if (len + 4 > size) len = size - 4;
    while (height_of(text, font, w) > max && len) {
        do len--; while (len && ((unsigned char)text[len] & 0xc0) == 0x80);
        while (len && text[len - 1] == ' ') len--;
        strcpy(text + len, "…");
    }
}

/* ---- the picture ------------------------------------------------------------
 *
 * The map app's arrow, or a sign of the kit's own. All of them are worked out
 * pixel by pixel with the glass's angle in the arithmetic, so each is smoothed exactly
 * once: turning a finished bitmap would soften it a second time. It runs once per turn,
 * not per frame. Coordinates are the picture's own, 0,0 in the middle, y down.
 */
typedef struct { float x, y; } pt_t;
typedef enum { PIC_ICON, PIC_RING,
               PIC_BUDDY,               /* in a helmet: waiting for the phone or a trip */
               PIC_ROAD,                /* and a nav_sign_t on top: a road sign, in colours */
               PIC_NONE = PIC_ROAD + NAV_SIGN_COUNT } pic_t;

/* Below the line from a to b, by how much. */
static float past(pt_t p, pt_t a, pt_t b)
{
    float dx = b.x - a.x, dy = b.y - a.y;
    return ((p.y - a.y) * dx - (p.x - a.x) * dy) / hypotf(dx, dy);
}

/* A line from a to b. */
static float line(pt_t p, pt_t a, pt_t b)
{
    const float dx = b.x - a.x, dy = b.y - a.y;
    float k = ((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    return hypotf(p.x - a.x - k * dx, p.y - a.y - k * dy) - 5;
}

/* An arrow head: its tip, and the way it points (a unit vector). */
static float head_of(pt_t p, pt_t tip, float ux, float uy, float len, float half)
{
    const float back = (tip.x - p.x) * ux + (tip.y - p.y) * uy;
    const float side = fabsf((tip.x - p.x) * uy - (tip.y - p.y) * ux);
    return fmaxf(back - len, (side - back * half / len) * len / hypotf(len, half));
}

/* In place of an arrow there is none of: how far outside it a point is, negative inside.
 * Nothing like an arrow: a driver would follow it. */
static float ring(pt_t p)
{
    const float r = hypotf(p.x, p.y);
    return fminf(fabsf(r - 26) - 4, r - 8);
}

/* The map app's mask, smoothed: 48 dots across 84 px is a staircase if each dot is
 * copied, and a clean edge if the dots are blended and cut again at the half-way line. */
static float mask_at(const uint8_t *icon, pt_t p)
{
    const float k = NAV_ICON_PX / 84.0f;
    float u = (p.x + 42) * k - 0.5f, v = (p.y + 42) * k - 0.5f;
    int x = (int)floorf(u), y = (int)floorf(v);
    float fx = u - x, fy = v - y, sum = 0;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            int xx = x + i, yy = y + j;
            if (xx < 0 || yy < 0 || xx >= NAV_ICON_PX || yy >= NAV_ICON_PX) continue;
            int bit = yy * NAV_ICON_PX + xx;
            if (icon[bit >> 3] & (0x80 >> (bit & 7)))
                sum += (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
        }
    float a = (sum - 0.5f) * 1.75f + 0.5f;
    return a < 0 ? 0 : a > 1 ? 1 : a;
}

/* ---- road signs --------------------------------------------------------------
 *
 * What Waze warns of, as the signs beside a road in Vietnam: yellow triangle, red edge, black
 * picture. A camera, the police and a closed road have shapes of their own, to be told
 * apart without reading. Each is a stack of shapes, painted one over the other.
 */
typedef struct { float r, g, b, a; } ink_t;

#define YELLOW 0xffd600
#define BLACK  0x111111
#define SIGNBLUE 0x1565c0

static void paint(ink_t *k, float d, uint32_t rgb)
{
    float o = 0.5f - d;
    if (o <= 0) return;
    if (o > 1) o = 1;
    const float a = o + k->a * (1 - o), was = k->a * (1 - o);
    k->r = ((rgb >> 16 & 255) * o + k->r * was) / a;
    k->g = ((rgb >> 8 & 255) * o + k->g * was) / a;
    k->b = ((rgb & 255) * o + k->b * was) / a;
    k->a = a;
}

static float spot(pt_t p, float x, float y, float r) { return hypotf(p.x - x, p.y - y) - r; }

static float bar(pt_t p, float x0, float y0, float x1, float y1, float half)
{
    return line(p, (pt_t){ x0, y0 }, (pt_t){ x1, y1 }) + 5 - half;
}

/* A box around x,y: half its width, half its height, and how round its corners are. */
static float box(pt_t p, float x, float y, float w, float h, float round)
{
    const float dx = fabsf(p.x - x) - w + round, dy = fabsf(p.y - y) - h + round;
    return hypotf(fmaxf(dx, 0), fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0) - round;
}

static float triangle(pt_t p)
{
    const float side = (fabsf(p.x) * 74 - (p.y + 42) * 43) / 85.6f;
    return fmaxf(fmaxf(side, p.y - 32), hypotf(p.x, p.y - 8) - 45);
}

/* A car from behind. */
static float car(pt_t p, float x, float y, float k)
{
    const pt_t q = { (p.x - x) / k, (p.y - y) / k };
    const float d = fminf(fminf(box(q, 0, 2, 11, 5, 2), box(q, 0, -4, 7.5f, 5, 2)),
                          fminf(box(q, -7.5f, 8, 2.5f, 3, 1), box(q, 7.5f, 8, 2.5f, 3, 1)));
    return fmaxf(d, -box(q, 0, -4, 5, 2.4f, 0.5f)) * k;
}

static ink_t road(nav_sign_t s, pt_t p)
{
    ink_t k = { 0 };
    float d;
    switch (s) {
    case NAV_SIGN_CAMERA:
        paint(&k, box(p, 0, 0, 38, 30, 9), WHITE);
        paint(&k, box(p, 0, 0, 35, 27, 7), SIGNBLUE);
        paint(&k, fminf(box(p, 0, 3, 25, 16, 4), box(p, 0, -14, 10, 5, 2)), WHITE);
        paint(&k, spot(p, 0, 3, 12), SIGNBLUE);
        paint(&k, spot(p, 0, 3, 7), WHITE);
        paint(&k, spot(p, 20, -7, 2.5f), SIGNBLUE);
        return k;
    case NAV_SIGN_POLICE: {
        /* A shield with a star. */
        const float shield = fmaxf(fmaxf(fabsf(p.x) - 30, -32 - p.y),
                                   fmaxf(spot(p, 26, -22, 60), spot(p, -26, -22, 60)));
        paint(&k, shield, WHITE);
        paint(&k, shield + 4, SIGNBLUE);
        const float fifth = 1.2566f;
        float a = atan2f(p.x, -(p.y + 4)) / fifth;
        a = fabsf(a - roundf(a)) * fifth;
        const float r = hypotf(p.x, p.y + 4);
        /* Its edge from a point at 20 to a notch at 8. */
        const pt_t q = { r * sinf(a), -r * cosf(a) };
        d = past(q, (pt_t){ 8 * 0.5878f, -8 * 0.8090f }, (pt_t){ 0, -20 });
        paint(&k, d, YELLOW);
        return k;
    }
    case NAV_SIGN_CLOSED:
        paint(&k, spot(p, 0, 0, 41), WHITE);
        paint(&k, spot(p, 0, 0, 38), RED);
        paint(&k, box(p, 0, 0, 26, 7, 1), WHITE);
        return k;
    case NAV_SIGN_LIGHT:
        paint(&k, box(p, 0, 0, 19, 42, 9), WHITE);
        paint(&k, box(p, 0, 0, 16, 39, 7), 0x212121);
        paint(&k, spot(p, 0, -24, 10), RED);
        paint(&k, spot(p, 0, 0, 10), AMBER);
        paint(&k, spot(p, 0, 24, 10), GREEN);
        return k;
    default: break;
    }

    paint(&k, triangle(p), RED);
    paint(&k, triangle(p) + 6, YELLOW);
    switch (s) {
    case NAV_SIGN_ACCIDENT: {
        d = fminf(car(p, -12, 14, 0.95f), car(p, 12, 14, 0.95f));
        const float a = atan2f(p.y + 9, p.x), r = hypotf(p.x, p.y + 9);
        paint(&k, (r - 9 - 4 * cosf(8 * a)) * 0.6f, RED);
        break;
    }
    case NAV_SIGN_TRAFFIC:
        d = fminf(car(p, 0, -7, 0.75f), fminf(car(p, -13, 15, 0.9f), car(p, 13, 15, 0.9f)));
        break;
    case NAV_SIGN_CAR:
        d = car(p, 0, 9, 1.5f);
        break;
    case NAV_SIGN_WORKS:
        /* Somebody with a shovel, and what they have dug up. */
        d = fminf(fminf(spot(p, -3, -12, 5), bar(p, -4, -2, -9, 8, 3.5f)),
                  fminf(bar(p, -9, 8, -15, 22, 2.8f), bar(p, -9, 8, -3, 22, 2.8f)));
        d = fminf(d, fminf(bar(p, -8, 1, 9, 13, 1.8f), fmaxf(spot(p, 14, 24, 9), p.y - 24.5f)));
        break;
    case NAV_SIGN_BUMP:
        d = fminf(fmaxf(fminf(spot(p, -11, 21, 10), spot(p, 11, 21, 10)), p.y - 18),
                  box(p, 0, 19.5f, 25, 2.5f, 1));
        break;
    case NAV_SIGN_CURVE:
        d = fminf(fminf(bar(p, -7, 23, -7, 9, 3.6f), bar(p, -7, 9, 3, 0, 3.6f)),
                  head_of(p, (pt_t){ 13, -9 }, 0.743f, -0.669f, 14, 10));
        break;
    case NAV_SIGN_JUNCTION:
        d = fminf(bar(p, 0, -13, 0, 23, 4), bar(p, -16, 10, 16, 10, 4));
        break;
    case NAV_SIGN_PEOPLE:
        d = fminf(fminf(spot(p, 1, -14, 5), bar(p, 1, -4, 0, 8, 3.8f)),
                  fminf(bar(p, 0, 8, -8, 23, 2.8f), bar(p, 0, 8, 8, 23, 2.8f)));
        d = fminf(d, fminf(bar(p, 1, -4, -9, 5, 2.2f), bar(p, 1, -4, 11, 4, 2.2f)));
        break;
    case NAV_SIGN_RAILWAY:
        d = fmaxf(box(p, 0, 3, 11, 14, 4), -box(p, 0, -3, 7, 4, 1));
        d = fmaxf(d, -fminf(spot(p, -6, 10, 2), spot(p, 6, 10, 2)));
        d = fminf(d, fminf(bar(p, -8, 18, -14, 24, 1.8f), bar(p, 8, 18, 14, 24, 1.8f)));
        break;
    default:
        d = fminf(bar(p, 0, -14, 0, 9, 4.2f), spot(p, 0, 20, 4.8f));
        break;
    }
    paint(&k, d, BLACK);
    return k;
}

/* The Buddy in a helmet, baked at twice its size by tools/bake_nav_buddy.py, over the black
 * it is shown on. One dot of it, between four of the baked ones. */
static ink_t buddy_dot(pt_t p)
{
    ink_t k = { .a = 1 };
    const float x = p.x * 2 + (NAV_BUDDY_PX - 1) / 2.0f, y = p.y * 2 + (NAV_BUDDY_PX - 1) / 2.0f;
    const int x0 = (int)floorf(x), y0 = (int)floorf(y);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            const int xx = x0 + i, yy = y0 + j;
            if (xx < 0 || yy < 0 || xx >= NAV_BUDDY_PX || yy >= NAV_BUDDY_PX) continue;
            const uint16_t c = nav_buddy[yy * NAV_BUDDY_PX + xx];
            const float w = (i ? x - x0 : 1 - x + x0) * (j ? y - y0 : 1 - y + y0);
            k.r += w * (c >> 11) * 255 / 31;
            k.g += w * (c >> 5 & 63) * 255 / 63;
            k.b += w * (c & 31) * 255 / 31;
        }
    return k;
}

static ink_t buddy(pt_t p)
{
    ink_t k = { .a = 1 };
    for (int i = 0; i < 4; i++) {
        const ink_t d = buddy_dot((pt_t){ p.x + (i & 1 ? .25f : -.25f), p.y + (i & 2 ? .25f : -.25f) });
        k.r += d.r / 4;
        k.g += d.g / 4;
        k.b += d.b / 4;
    }
    return k;
}

static lv_obj_t *s_arrow;
static uint8_t *s_px;                    /* PSRAM, ARGB8888 */

static void draw_picture(pic_t pic, const uint8_t *icon, uint32_t rgb)
{
    static pic_t was_pic = PIC_NONE;
    static uint32_t was_rgb;
    static uint8_t was[NAV_ICON_BYTES];
    if (!s_px) return;
    if (pic == was_pic && rgb == was_rgb &&
        (pic != PIC_ICON || !memcmp(icon, was, sizeof(was)))) return;
    was_pic = pic;
    was_rgb = rgb;
    if (pic == PIC_NONE) { lv_obj_add_flag(s_arrow, LV_OBJ_FLAG_HIDDEN); return; }
    lv_obj_remove_flag(s_arrow, LV_OBJ_FLAG_HIDDEN);
    if (pic == PIC_ICON) memcpy(was, icon, sizeof(was));

    const float a = (float)face_rot_deg() * (float)M_PI / 180.0f, s = sinf(a), c = cosf(a);
    const uint32_t stride = lv_draw_buf_width_to_stride(ARROW_PX, LV_COLOR_FORMAT_ARGB8888);
    const lv_color_t col = lv_color_hex(rgb);
    for (int y = 0; y < ARROW_PX; y++) {
        lv_color32_t *row = (lv_color32_t *)(s_px + y * stride);
        for (int x = 0; x < ARROW_PX; x++) {
            /* Back through the glass's angle to the picture's own upright axes. */
            const float gx = x - (ARROW_PX - 1) / 2.0f, gy = y - (ARROW_PX - 1) / 2.0f;
            const pt_t p = { gx * c + gy * s, gy * c - gx * s };
            if (pic >= PIC_BUDDY) {
                const ink_t k = pic == PIC_BUDDY ? buddy(p) : road((nav_sign_t)(pic - PIC_ROAD), p);
                row[x] = (lv_color32_t){ .red = (uint8_t)k.r, .green = (uint8_t)k.g, .blue = (uint8_t)k.b,
                                         .alpha = (uint8_t)(k.a * 255) };
                continue;
            }
            float o = pic == PIC_ICON ? mask_at(icon, p) : 0.5f - ring(p);
            o = o < 0 ? 0 : o > 1 ? 1 : o;
            row[x] = (lv_color32_t){ .red = col.red, .green = col.green, .blue = col.blue,
                                     .alpha = (uint8_t)(o * 255) };
        }
    }
    lv_obj_invalidate(s_arrow);
}

/* The speed limit sign without its number, which changes and is laid over it. The same at
 * every angle, so it is drawn once. */
static lv_obj_t *s_limit;

static void limit_create(void)
{
    const uint32_t stride = lv_draw_buf_width_to_stride(LIMIT_PX, LV_COLOR_FORMAT_ARGB8888);
    uint8_t *px = heap_caps_aligned_alloc(64, (stride * LIMIT_PX + 63) & ~(size_t)63,
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!px) { ESP_LOGW(TAG, "no PSRAM for the speed limit sign"); return; }
    for (int y = 0; y < LIMIT_PX; y++)
        for (int x = 0; x < LIMIT_PX; x++) {
            const float c = (LIMIT_PX - 1) / 2.0f, r = hypotf(x - c, y - c);
            ink_t k = { 0 };
            paint(&k, r - 37, RED);
            paint(&k, r - 30, WHITE);
            ((lv_color32_t *)(px + y * stride))[x] = (lv_color32_t){
                .red = (uint8_t)k.r, .green = (uint8_t)k.g, .blue = (uint8_t)k.b, .alpha = (uint8_t)(k.a * 255) };
        }
    s_limit = lv_canvas_create(s_box);
    lv_canvas_set_buffer(s_limit, px, LIMIT_PX, LIMIT_PX, LV_COLOR_FORMAT_ARGB8888);
    int32_t x, y;
    turned_point(LIMIT_X, SPEED_Y, &x, &y);
    lv_obj_align(s_limit, LV_ALIGN_CENTER, x, y);
    lv_obj_add_flag(s_limit, LV_OBJ_FLAG_HIDDEN);
}

/* ---- the screen ------------------------------------------------------------ */

void nav_ui_create(lv_obj_t *scr)
{
    s_box = lv_obj_create(scr);
    lv_obj_remove_style_all(s_box);
    lv_obj_set_size(s_box, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_box, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_box, LV_OPA_COVER, 0);
    lv_obj_remove_flag(s_box, LV_OBJ_FLAG_SCROLLABLE);

    turned_create(&s_dist.t,   s_box, BOARD_LCD_W, lv_font_get_line_height(DIST_FONT), 0);
    turned_create(&s_street.t, s_box, STREET_W, 2 * lv_font_get_line_height(STREET_FONT), 0);
    turned_create(&s_note.t,   s_box, NOTE_W, NOTE_LINES * lv_font_get_line_height(STREET_FONT), 0);
    turned_create(&s_foot.t,   s_box, FOOT_W, lv_font_get_line_height(FOOT_FONT), 0);
    limit_create();                      /* before the number that goes on it */
    turned_create(&s_speed.t,    s_box, SPEED_W, lv_font_get_line_height(SPEED_FONT), 0);
    turned_create(&s_unit.t,     s_box, 60, lv_font_get_line_height(FOOT_FONT), 0);
    turned_create(&s_limit_no.t, s_box, LIMIT_PX, 40, 0);
    turned_create(&s_far.t,      s_box, WHAT_W, lv_font_get_line_height(STREET_FONT), 0);
    turned_create(&s_what.t,     s_box, WHAT_W, lv_font_get_line_height(FOOT_FONT), 0);

    s_ring = lv_obj_create(s_box);
    lv_obj_remove_style_all(s_ring);
    lv_obj_set_size(s_ring, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_radius(s_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_ring, RING_W, 0);
    lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN);

    const size_t need = (size_t)lv_draw_buf_width_to_stride(ARROW_PX, LV_COLOR_FORMAT_ARGB8888) * ARROW_PX;
    s_px = heap_caps_aligned_alloc(64, (need + 63) & ~(size_t)63, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_px) { ESP_LOGW(TAG, "no PSRAM for the picture; words only"); return; }
    memset(s_px, 0, need);
    s_arrow = lv_canvas_create(s_box);
    lv_canvas_set_buffer(s_arrow, s_px, ARROW_PX, ARROW_PX, LV_COLOR_FORMAT_ARGB8888);
    int32_t x, y;
    turned_point(0, ARROW_Y, &x, &y);
    lv_obj_align(s_arrow, LV_ALIGN_CENTER, x, y);
}

void nav_ui_talk(bool ready, uint32_t ring)
{
    static uint32_t was;
    s_ready = ready;
    if (!s_ring || ring == was) return;
    was = ring;
    if (!ring) { lv_obj_add_flag(s_ring, LV_OBJ_FLAG_HIDDEN); return; }
    lv_obj_set_style_border_color(s_ring, lv_color_hex(ring), 0);
    lv_obj_remove_flag(s_ring, LV_OBJ_FLAG_HIDDEN);
}

static void words(const char *big, const char *street, uint32_t street_rgb,
                  const char *foot, uint32_t dist_rgb)
{
    char text[sizeof(s_street.shown)];
    say(&s_dist, big, DIST_FONT, dist_rgb, DIST_Y);
    if (big[0]) {
        /* A long name gets smaller before it gets cut: its end is what tells one
         * "Nguyen ..." from the next. */
        const lv_font_t *font = STREET_FONT;
        if (height_of(street, font, STREET_W) > 2 * lv_font_get_line_height(font)) font = FOOT_FONT;
        fit(text, sizeof(text), street, font, STREET_W, 2);
        say(&s_street, text, font, street_rgb, STREET_Y + height_of(text, font, STREET_W) / 2);
        say(&s_note, "", STREET_FONT, street_rgb, 0);
    } else {
        fit(text, sizeof(text), street, STREET_FONT, NOTE_W, NOTE_LINES);
        say(&s_note, text, STREET_FONT, street_rgb, NOTE_Y + height_of(text, STREET_FONT, NOTE_W) / 2);
        say(&s_street, "", STREET_FONT, street_rgb, 0);
    }
    say(&s_foot, foot, FOOT_FONT, GREY, FOOT_Y);
}

static int32_t width_of(const char *text, const lv_font_t *font)
{
    lv_point_t p;
    lv_text_get_size(&p, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return p.x;
}

static void draw_route(const nav_t *n)
{
    const nav_route_t *r = &n->route;

    /* The time without its date, and the distance only if the circle has room for both.
     * An app that gives no distance left may still give the time left. */
    char foot[72], eta[sizeof(r->eta)];
    lv_snprintf(eta, sizeof(eta), "%s", r->eta);
    eta[strcspn(eta, ",")] = '\0';
    const char *when = eta[0] ? eta : r->duration;
    const char *left = r->distance[0] || !eta[0] ? r->distance : r->duration;
    lv_snprintf(foot, sizeof(foot), "%s%s%s", when, when[0] && left[0] ? "  " : "", left);
    if (width_of(foot, FOOT_FONT) > FOOT_W) lv_snprintf(foot, sizeof(foot), "%s", when);
    if (width_of(foot, FOOT_FONT) > FOOT_W) foot[0] = '\0';

    const uint32_t rgb = nav_is_near(r->title) ? AMBER : WHITE;
    draw_picture(n->icon_ready ? PIC_ICON : PIC_RING, n->icon, rgb);

    /* Not every title is a distance: Maps says "Arriving" there, and it may be in
     * Vietnamese, which the big font has no letters for. Those join the words below. */
    if (r->title[0] >= '0' && r->title[0] <= '9' && width_of(r->title, DIST_FONT) <= DIST_W) {
        words(r->title, r->directions, WHITE, foot, rgb);
    } else {
        char both[sizeof(r->title) + sizeof(r->directions) + 1];
        lv_snprintf(both, sizeof(both), "%s%s%s", r->title,
                    r->title[0] && r->directions[0] ? "\n" : "", r->directions);
        words("", both, WHITE, foot, rgb);
    }
}

static void draw_drive(const nav_drive_t *d)
{
    char no[8], text[sizeof(s_what.shown)];
    words("", "", WHITE, "", WHITE);
    draw_picture(d->sign == NAV_SIGN_NONE ? PIC_NONE : (pic_t)(PIC_ROAD + d->sign), NULL, WHITE);

    if (d->speed >= 0) lv_snprintf(no, sizeof(no), "%d", d->speed);
    else strcpy(no, "--");               /* not 0: Waze says nothing */
    const bool over = d->limit && d->speed > d->limit;
    say(&s_speed, no, SPEED_FONT, d->speed < 0 ? GREY : over ? HOT : WHITE, SPEED_Y);
    say(&s_unit, d->mph ? "mph" : "km/h", FOOT_FONT, GREY, UNIT_Y);

    if (d->limit) lv_snprintf(no, sizeof(no), "%d", d->limit);
    else no[0] = '\0';
    say(&s_limit_no, no, d->limit < 100 ? &nav_digits_32 : LIMIT_3_FONT, BLACK, SPEED_Y);
    if (s_limit) {
        if (d->limit) lv_obj_remove_flag(s_limit, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(s_limit, LV_OBJ_FLAG_HIDDEN);
    }

    say(&s_far, d->sign ? d->far : "", STREET_FONT, nav_is_near(d->far) ? AMBER : WHITE, FAR_Y);
    fit(text, sizeof(text), d->sign ? d->words : "", FOOT_FONT, WHAT_W, 1);
    say(&s_what, text, FOOT_FONT, WHITE, d->far[0] ? WHAT_Y : FAR_Y + 6);
}

static void hide_drive(void)
{
    say(&s_speed, "", SPEED_FONT, WHITE, 0);
    say(&s_unit, "", FOOT_FONT, WHITE, 0);
    say(&s_limit_no, "", SPEED_FONT, WHITE, 0);
    say(&s_far, "", FOOT_FONT, WHITE, 0);
    say(&s_what, "", FOOT_FONT, WHITE, 0);
    if (s_limit) lv_obj_add_flag(s_limit, LV_OBJ_FLAG_HIDDEN);
}

void nav_ui_draw(const nav_t *n)
{
    if (!s_box) return;
    char text[64];
    if (n->phase == NAV_DRIVE) { draw_drive(&n->drive); return; }
    hide_drive();
    switch (n->phase) {
    case NAV_WAITING:
        draw_picture(PIC_BUDDY, NULL, WHITE);
        if (n->linked) lv_snprintf(text, sizeof(text), "Phone connected\n%s",
                                   n->buddy ? "Open Waze or Maps" : "");
        else lv_snprintf(text, sizeof(text), "Open Buddy Nav\n%s", prov_serial());
        words("", text, WHITE, s_ready ? "Say \"Jarvis\"" : "Drive mode", WHITE);
        break;
    case NAV_ROUTE:
        draw_route(n);
        break;
    case NAV_DRIVE:
        break;
    case NAV_HIDDEN:
        draw_picture(PIC_RING, NULL, AMBER);
        words("", "Open Waze again\non the phone", AMBER, "", WHITE);
        break;
    case NAV_LOST:
        /* No arrow and no distance: the last ones are for a place the car has left. */
        draw_picture(PIC_RING, NULL, RED);
        words("", "Phone disconnected", RED, "", WHITE);
        break;
    }
}
