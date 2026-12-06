// SPDX-License-Identifier: GPL-3.0-or-later
// Audio and keyboard decisions with no hardware access.
#ifndef AUDIO_LOGIC_H
#define AUDIO_LOGIC_H
#include <stdint.h>

#define SHED_US 2467u            // 85 % of a 128-frame half at 44.1 kHz (2902 us)
#define HALF_US 2902u
#define KEY_BASE_NOTE 53         // MIDI note of the lowest of the 27 keys
#define MAX_GAIN 0.5f            // the loudest output: 6 dB under full scale, into headphones

typedef struct { uint8_t over; } shed_t;
typedef struct { uint32_t held; } keys_t;

// 1 = two blocks in a row above SHED_US: drop a voice.
static int shed_step(shed_t *s, uint32_t block_us) {
    s->over = (uint8_t)(((s->over << 1) | (block_us > SHED_US)) & 3u);
    return s->over == 3u;
}

// x is clamped to -1..1 (a NaN is silence) BEFORE the gain, so the gain is the ceiling. The converter takes
// RIGHT-aligned 24-bit samples (full scale +-8388607), whatever fm1_audio.h's "left-justified" suggests.
static int32_t sample_to_dac(float x, float gain) {
    if (!(x > -1.f))
        x = x < 0.f ? -1.f : 0.f;
    if (x > 1.f)
        x = 1.f;
    return (int32_t)(x * gain * 8388607.f);
}

// The volume pot, 0..1023, squared, up to MAX_GAIN; the bottom of its travel is silent.
static float pot_gain(int32_t adc) {
    float v;
    if (adc < 8)
        return 0.f;
    v = adc >= 1023 ? 1.f : (float)adc * (1.f / 1023.f);
    return v * v * MAX_GAIN;
}

#define KNOB_STEP 4                // a click: 4 of 127, full travel in about 32 clicks

#define KNOB_SPIN 8                // more clicks than this at once is a spin: it does not stop at the middle
// A turn that would jump over the middle rests on it: 64 is "off" or "as sampled" for several settings.
static int knob_apply(int value, int detents) {
    int v = value + detents * KNOB_STEP;
    if (detents <= KNOB_SPIN && detents >= -KNOB_SPIN && ((value < 64 && v > 64) || (value > 64 && v < 64)))
        v = 64;
    return v < 0 ? 0 : v > 127 ? 127 : v;
}

// HOME: tap = the home page; held with one of the first 8 white keys = load that set. Loading is all HOME does: no
// holding can write anything (SAVE does the saving).
#define HOME_TAP_MS 400u
enum { HOME_NONE, HOME_TAP, HOME_LOAD };
typedef struct { uint8_t held, used, seen; uint32_t t_home, before; } home_t;

static int slot_of_key(int key) {
    static const int8_t of[13] = {0, -1, 1, -1, 2, -1, 3, 4, -1, 5, -1, 6, 7};     // the lowest key is an F
    return key >= 0 && key < 13 ? of[key] : -1;
}

// the held note keys as one bit a slot
static uint32_t slot_bits(uint32_t keys) {
    uint32_t out = 0;
    int k;
    for (k = 0; k < 13; k++)
        if ((keys & (1u << k)) && slot_of_key(k) >= 0)
            out |= 1u << slot_of_key(k);
    return out;
}

// notes: the note keys down. Keys already down when HOME was pressed are notes, not choices, until released.
// HOME_LOAD, once, as a key goes down; *slot says which.
static int home_step(home_t *h, int down, uint32_t notes, uint32_t now, int *slot) {
    uint32_t keys, fresh;
    int i;
    if (!down) {
        int tap = h->held && !h->used && now - h->t_home < HOME_TAP_MS;
        h->held = 0;
        return tap ? HOME_TAP : HOME_NONE;
    }
    if (!h->held) {
        h->held = 1;
        h->used = 0;
        h->seen = 0;
        h->t_home = now;
        h->before = notes;
    }
    h->before &= notes;                          // released once, it may be chosen
    keys = slot_bits(notes & ~h->before);
    fresh = keys & ~(uint32_t)h->seen;
    h->seen = (uint8_t)keys;
    for (i = 0; i < 8; i++)
        if (fresh & (1u << i)) {
            h->used = 1;
            *slot = i;
            return HOME_LOAD;
        }
    return HOME_NONE;
}

// Whether to show the sets: HOME kept down past a tap, or a set key already used with it. A quick press shows nothing.
static int home_showing(const home_t *h, uint32_t now) {
    return h->held && (h->used || now - h->t_home >= HOME_TAP_MS);
}

// A drum lane's settings. 0..2 are stored in lane[], 3..7 in shape[], in this order.
enum { D_NONE = -1, D_LEVEL, D_TUNE, D_DECAY, D_SWEEP, D_FILTER, D_DRIVE, D_CRUNCH, D_SEND };

// Drum screen: encoder -> setting. K1..K4 are encoders 2..5; sel = SEL held.
static int drum_route(uint32_t encoder, int sel) {
    static const int8_t map[2][4] = {{D_LEVEL, D_TUNE, D_DECAY, D_FILTER}, {D_DRIVE, D_SWEEP, D_CRUNCH, D_SEND}};
    return encoder >= 2u && encoder <= 5u ? map[sel != 0][encoder - 2u] : D_NONE;
}

// The keys pressed since the last call (returned) and released since then.
static uint32_t keys_changed(keys_t *k, uint32_t mask, uint32_t *released) {
    uint32_t pressed = mask & ~k->held;
    *released = k->held & ~mask;
    k->held = mask;
    return pressed;
}

#endif
