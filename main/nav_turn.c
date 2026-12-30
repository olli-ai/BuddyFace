/* Left or right. See nav_turn.h. */
#include "nav_turn.h"

#include <stdlib.h>
#include <string.h>

/* ---- words ------------------------------------------------------------------ */

#define WORDS_MAX 32

/* Small letters for the ones Vietnamese is written with, a letter at a time (NFC). None of
 * them changes its length. */
static void fold(char *s)
{
    for (unsigned char *p = (unsigned char *)s; *p; p++) {
        if (*p >= 'A' && *p <= 'Z') { *p += 32; continue; }
        if (*p >= 0xc3 && *p <= 0xc6 && p[1]) {
            unsigned c = (*p & 0x1fu) << 6 | (p[1] & 0x3f);
            if (c >= 0xc0 && c <= 0xde && c != 0xd7) c += 32;               /* À to Ý */
            else if (c == 0x102 || c == 0x110 || c == 0x128 || c == 0x168 ||
                     c == 0x1a0 || c == 0x1af) c++;                         /* Ă Đ Ĩ Ũ Ơ Ư */
            *p++ = 0xc0 | c >> 6;
            *p = 0x80 | (c & 0x3f);
        } else if (*p == 0xe1 && p[1] >= 0xba && p[1] <= 0xbb && p[2]) {    /* Ạ to Ỹ */
            if (p[1] == 0xbb || p[2] >= 0xa0) p[2] |= 1;
            p += 2;
        }
    }
}

static int split(char *s, char *w[WORDS_MAX])
{
    int n = 0;
    while (n < WORDS_MAX) {
        while (*s && (unsigned char)*s < 0x80 && !((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9'))) s++;
        if (!*s) break;
        w[n++] = s;
        while ((unsigned char)*s >= 0x80 || (*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9')) s++;
        if (!*s) break;
        *s++ = '\0';
    }
    return n;
}

/* `list` is words with a space on either side of each. */
static bool among(const char *w, const char *list)
{
    const size_t k = strlen(w);
    for (const char *p = list; (p = strstr(p, w)); p++)
        if (p[-1] == ' ' && p[k] == ' ') return true;
    return false;
}

/* Two words, one after the other, anywhere. */
static bool pair(char *w[], int n, const char *a, const char *b)
{
    for (int i = 0; i + 1 < n; i++) if (!strcmp(w[i], a) && !strcmp(w[i + 1], b)) return true;
    return false;
}

static int number_of(const char *w)
{
    static const char *const k_vi[] = { "nhất", "hai", "ba", "tư", "năm", "sáu" };
    static const char *const k_en[] = { "first", "second", "third", "fourth", "fifth", "sixth" };
    for (int i = 0; i < 6; i++) if (!strcmp(w, k_vi[i]) || !strcmp(w, k_en[i])) return i + 1;
    char *end;
    const long v = strtol(w, &end, 10);
    return end != w && v >= 1 && v <= 20 && (!*end || among(end, " st nd rd th ")) ? (int)v : 0;
}

/* "thứ 2" with "lối" before it, or "2nd exit". */
static int exit_of(char *w[], int n)
{
    for (int i = 0; i < n; i++) {
        if (!strcmp(w[i], "exit") && i && number_of(w[i - 1])) return number_of(w[i - 1]);
        if (strcmp(w[i], "lối")) continue;
        for (int j = i + 1; j < n && j <= i + 3; j++)
            if (!strcmp(w[j - 1], "thứ") && number_of(w[j])) return number_of(w[j]);
    }
    return 0;
}

nav_turn_t nav_turn_of_words(const char *words, int *exit)
{
    char s[160], *w[WORDS_MAX];
    *exit = 0;
    if (strlen(words) >= sizeof(s)) return NAV_TURN_UNKNOWN;
    strcpy(s, words);
    fold(s);
    const int n = split(s, w);
    if (!n) return NAV_TURN_UNKNOWN;

    const int nth = exit_of(w, n);
    for (int i = 0; i < n; i++)
        if (among(w[i], " roundabout rotary ")) { *exit = nth; return NAV_TURN_ROUNDABOUT; }
    if (nth || pair(w, n, "vòng", "xuyến") || pair(w, n, "vòng", "xoay") || pair(w, n, "bùng", "binh") ||
        pair(w, n, "traffic", "circle")) { *exit = nth; return NAV_TURN_ROUNDABOUT; }
    if (pair(w, n, "u", "turn") || pair(w, n, "quay", "đầu") || pair(w, n, "quay", "lại") ||
        pair(w, n, "vòng", "lại")) return NAV_TURN_BACK;

    /* A verb and a side, with nothing but small words between them: a street may be called
     * anything, "trái" and "right" included. */
    for (int i = 0; i < n; i++) {
        bool slight = among(w[i], " slight bear keep stay veer chếch hơi nhẹ đi giữ ");
        if (!slight && !among(w[i], " turn sharp exit rẽ quẹo ngoặt cua ")) continue;
        for (int j = i + 1; j < n; j++) {
            if (among(w[j], " trái left ")) return slight ? NAV_TURN_SLIGHT_LEFT : NAV_TURN_LEFT;
            if (among(w[j], " phải right ")) return slight ? NAV_TURN_SLIGHT_RIGHT : NAV_TURN_RIGHT;
            if (among(w[j], " nhẹ hơi chếch slight slightly ")) slight = true;
            else if (!among(w[j], " về sang phía bên hướng gấp ngoặt lái xe to the on sharp ")) break;
        }
    }
    /* After the turns: "rẽ phải để đến điểm đến" is one. */
    if (!strcmp(w[0], "arriving") || !strcmp(w[0], "arrived") || pair(w, n, "have", "arrived") ||
        pair(w, n, "your", "destination") || pair(w, n, "đến", "nơi") || pair(w, n, "đích", "đến") ||
        pair(w, n, "điểm", "đến") || (n > 1 && (!strcmp(w[0], "đã") || !strcmp(w[0], "sắp")) &&
        !strcmp(w[1], "đến"))) return NAV_TURN_ARRIVE;
    if (pair(w, n, "đi", "thẳng") || pair(w, n, "đi", "theo") || pair(w, n, "đi", "về") ||
        pair(w, n, "go", "straight") || !strcmp(w[0], "head") || !strcmp(w[0], "continue") ||
        (n > 1 && !strcmp(w[0], "tiếp") && !strcmp(w[1], "tục"))) return NAV_TURN_STRAIGHT;
    return NAV_TURN_UNKNOWN;
}

/* ---- the picture ------------------------------------------------------------- */

#define PX NAV_ICON_PX

static bool dot(const uint8_t *b, int x, int y)
{
    const int i = y * PX + x;
    return b[i >> 3] & (0x80 >> (i & 7));
}

/* Is there a patch of nothing with ink all round it, larger than a speck? A ring, a pin. */
static bool has_hole(const uint8_t *b)
{
    static uint8_t seen[PX][PX];
    static uint16_t todo[PX * PX];
    memset(seen, 0, sizeof(seen));
    for (int start = 0; start < PX * PX; start++) {
        if (dot(b, start % PX, start / PX) || seen[start / PX][start % PX]) continue;
        int n = 0, size = 0;
        bool edge = false;
        todo[n++] = start;
        seen[start / PX][start % PX] = 1;
        while (n) {
            const int x = todo[--n] % PX, y = todo[n] / PX;
            static const int8_t k_step[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            size++;
            for (int i = 0; i < 4; i++) {
                const int u = x + k_step[i][0], v = y + k_step[i][1];
                if (u < 0 || v < 0 || u >= PX || v >= PX) { edge = true; continue; }
                if (dot(b, u, v) || seen[v][u]) continue;
                seen[v][u] = 1;
                todo[n++] = v * PX + u;
            }
        }
        if (!edge && size > 12) return true;
    }
    return false;
}

/* The stretches of ink in a row; the first and last dot of the first one. */
static int runs(const uint8_t *b, int y, int *from, int *to)
{
    int n = 0;
    for (int x = 0; x < PX; x++) {
        if (!dot(b, x, y) || (x && dot(b, x - 1, y))) continue;
        int e = x;
        while (e + 1 < PX && dot(b, e + 1, y)) e++;
        if (!n++) { *from = x; *to = e; }
    }
    return n;
}

/* Every such arrow starts at the bottom, where the car is. So: where that tail is, whether
 * the rest lies all to one side of it, and where the far end is. */
nav_turn_t nav_turn_of_icon(const uint8_t *b)
{
    int bottom = PX - 1, from = 0, to = 0;
    while (bottom > PX / 2 && !runs(b, bottom, &from, &to)) bottom--;
    if (bottom < PX * 3 / 4 || runs(b, bottom - 1, &from, &to) != 1) return NAV_TURN_UNKNOWN;
    const int wide = to - from + 1, tail = (from + to) / 2;
    if (wide > 14) return NAV_TURN_UNKNOWN;

    int left = 0, right = 0, all = 0, forked = 0;
    for (int y = 0; y < PX; y++) {
        int a, e;
        if (runs(b, y, &a, &e) > 1) forked = y;
        for (int x = 0; x < PX; x++) {
            if (!dot(b, x, y)) continue;
            all++;
            if (x < from - 1) left++;
            if (x > to + 1) right++;
        }
    }
    if (has_hole(b)) {
        /* The pin of a map: it comes to a point, and is the same on both sides. */
        int a, e;
        const bool point = wide <= 6 && runs(b, bottom - 8, &a, &e) == 1 && e - a + 1 >= wide + 6;
        return point && abs(left - right) * 4 < left + right ? NAV_TURN_ARRIVE : NAV_TURN_UNKNOWN;
    }
    if (left + right < all / 8) return NAV_TURN_UNKNOWN;
    if (abs(left - right) * 6 < left + right) return forked ? NAV_TURN_UNKNOWN : NAV_TURN_STRAIGHT;
    const bool to_left = left > right;
    if ((to_left ? right : left) * 8 > (to_left ? left : right)) return NAV_TURN_UNKNOWN;

    /* What lies on that side: its top, its lowest row, and the column farthest out. */
    const int x0 = to_left ? 0 : to + 2, x1 = to_left ? from - 2 : PX - 1;
    int top = PX, low = 0, x = -1, y = 0, y_sum = 0, ys = 0, low_sum = 0, lows = 0;
    for (int i = x0; i <= x1; i++) for (int j = 0; j < PX; j++) {
        if (!dot(b, i, j)) continue;
        if (j < top) top = j;
        if (j > low) { low = j; low_sum = lows = 0; }
        if (j == low) { low_sum += i; lows++; }
        if (x < 0 || (!to_left && i > x)) { x = i; y = j; y_sum = ys = 0; }
        if (i == x) { y_sum += j; ys++; }
    }

    /* An arrow coming back beside its own tail ends below in a point, the same on both sides.
     * So may the lower corner of a head that points across, but then its tip is half-way
     * between top and bottom. */
    if (low > PX / 2 && lows <= 8 && abs(y_sum / ys - (top + low) / 2) > 3) {
        const int mid = low_sum / lows;
        int l = 0, r = 0;
        for (int j = low - 8; j < low; j++) for (int i = x0; i <= x1; i++) {
            if (!dot(b, i, j)) continue;
            if (mid - i > l) l = mid - i;
            if (i - mid > r) r = i - mid;
        }
        if (l >= 5 && r >= 5 && l <= r + 3 && r <= l + 3) return NAV_TURN_BACK;
    }

    /* An arrow that points across has half its head above the tip; one that points up and
     * across has nothing higher, or is a lot taller than it is wide. */
    const bool slight = y - top <= 5 || abs(x - tail) * 10 < (bottom - y) * 6;
    if (to_left) return slight ? NAV_TURN_SLIGHT_LEFT : NAV_TURN_LEFT;
    return slight ? NAV_TURN_SLIGHT_RIGHT : NAV_TURN_RIGHT;
}

/* ---- the distance ------------------------------------------------------------ */

int nav_metres(const char *t)
{
    if (*t < '0' || *t > '9') return -1;
    /* A comma or a dot: decimals in one language, thousands in the other. Three figures
     * after it are thousands of metres, and the tenths of a kilometre are one or two. */
    long whole = 0, part = 0, scale = 1;
    int after = -1;
    for (; (*t >= '0' && *t <= '9') || ((*t == '.' || *t == ',') && after < 0); t++) {
        if (*t == '.' || *t == ',') { after = 0; continue; }
        if (whole > 99999) return -1;
        if (after < 0) whole = whole * 10 + (*t - '0');
        else if (after++ < 3) { part = part * 10 + (*t - '0'); scale *= 10; }
    }
    while (*t == ' ') t++;
    char u[12];
    if (strlen(t) >= sizeof(u)) return -1;
    strcpy(u, t);
    fold(u);
    float unit;
    if (!strcmp(u, "m") || !strcmp(u, "mét")) unit = 1;
    else if (!strcmp(u, "km")) unit = 1000;
    else if (!strcmp(u, "ft") || !strcmp(u, "feet")) unit = 0.3048f;
    else if (!strcmp(u, "mi") || !strcmp(u, "mile") || !strcmp(u, "miles") || !strcmp(u, "dặm")) unit = 1609.3f;
    else if (!strcmp(u, "yd") || !strcmp(u, "yards")) unit = 0.9144f;
    else return -1;
    if (after == 3 && unit < 2) { whole = whole * 1000 + part; part = 0; }
    return (int)((whole + (float)part / scale) * unit + 0.5f);
}
