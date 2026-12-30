#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Reads the spoken clips out of generated/nav_voice.bin, which tools/bake_nav_voice.py makes:
 * "NVC1", how many, then for each where it starts and how many samples it has, then 16 kHz
 * mono IMA ADPCM, two samples a byte, the low half first. Little-endian. Every clip starts
 * the decoder afresh.
 */
typedef struct {
    const uint8_t *at;
    uint32_t left;                 /* samples */
    bool high;                     /* the next one is the high half of *at */
    int value, step;
} nav_clip_reader_t;

/** How many clips `bin` holds; 0 if it is not one of ours or is cut short. */
int nav_clip_count(const uint8_t *bin, size_t len);

/** False for a clip that is not there. */
bool nav_clip_open(nav_clip_reader_t *r, const uint8_t *bin, size_t len, int clip);

/** Up to `count` samples; 0 at the end. */
size_t nav_clip_read(nav_clip_reader_t *r, int16_t *out, size_t count);
