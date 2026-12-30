/* The clips drive mode speaks with. See nav_clip.h. */
#include "nav_clip.h"

#include <string.h>

static const int16_t k_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
    449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
};

static uint32_t u32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int nav_clip_count(const uint8_t *bin, size_t len)
{
    if (len < 8 || memcmp(bin, "NVC1", 4)) return 0;
    const uint32_t n = u32(bin + 4);
    return n <= 1000 && len >= 8 + n * 8 ? (int)n : 0;
}

bool nav_clip_open(nav_clip_reader_t *r, const uint8_t *bin, size_t len, int clip)
{
    memset(r, 0, sizeof(*r));
    if (clip < 0 || clip >= nav_clip_count(bin, len)) return false;
    const uint32_t at = u32(bin + 8 + clip * 8), n = u32(bin + 12 + clip * 8);
    if (at > len || n / 2 + (n & 1) > len - at) return false;
    r->at = bin + at;
    r->left = n;
    return true;
}

size_t nav_clip_read(nav_clip_reader_t *r, int16_t *out, size_t count)
{
    static const int8_t k_move[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    size_t n = 0;
    for (; n < count && r->left; n++, r->left--) {
        const int c = r->high ? *r->at++ >> 4 : *r->at & 15;
        r->high = !r->high;
        const int step = k_step[r->step];
        int d = step >> 3;
        if (c & 4) d += step;
        if (c & 2) d += step >> 1;
        if (c & 1) d += step >> 2;
        r->value += c & 8 ? -d : d;
        if (r->value > 32767) r->value = 32767;
        if (r->value < -32768) r->value = -32768;
        r->step += k_move[c & 7];
        if (r->step < 0) r->step = 0;
        if (r->step > 88) r->step = 88;
        out[n] = (int16_t)r->value;
    }
    return n;
}
