// SPDX-License-Identifier: GPL-3.0-or-later
// Audio and keyboard decisions with no hardware access.
#ifndef AUDIO_LOGIC_H
#define AUDIO_LOGIC_H
#include <stdint.h>

#define SHED_US 2467u            // 85 % of a 128-frame half at 44.1 kHz (2902 us)
#define HALF_US 2902u
#define KEY_BASE_NOTE 53         // MIDI note of the lowest of the 27 keys
#define KEYS_OFF (-1)
#define KEYS_SAME (-2)
#define MAX_GAIN 0.5f            // the loudest output: 6 dB under full scale, into headphones

typedef struct { uint8_t over; } shed_t;
typedef struct { uint32_t held; int sounding; } keys_t;   // sounding: key index, -1 none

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

static int knob_apply(int value, int detents) {
    int v = value + detents * KNOB_STEP;
    return v < 0 ? 0 : v > 127 ? 127 : v;
}

// The sound's knob settings, in the order of the bars on screen.
enum { P_NONE = -1, P_CUTOFF, P_RESONANCE, P_ATTACK, P_RELEASE, P_TIMBRE, P_COLOR, P_FENV, P_COUNT };

// Encoder -> setting. Encoders as found on the unit: 0 SELECT, 1 ALGORITHM, 2..5 K1..K4, 6 PRESETS (kept free).
static int knob_route(uint32_t encoder, int shift) {
    static const int8_t map[6] = {P_FENV, P_TIMBRE, P_CUTOFF, P_RESONANCE, P_ATTACK, P_RELEASE};
    if (encoder >= 6u)
        return P_NONE;
    return encoder == 1u && shift ? P_COLOR : map[encoder];
}

typedef struct { uint8_t held, used; } shift_t;          // the FX button: tap, or hold with a knob

// 1 = it was tapped: released without any knob turned while it was down.
static int shift_step(shift_t *s, int down, int knob_turned) {
    int tap = 0;
    if (down) {
        if (!s->held)
            s->used = 0;
        s->held = 1;
        s->used |= (uint8_t)(knob_turned != 0);
    } else {
        tap = s->held && !s->used;
        s->held = 0;
    }
    return tap;
}

static int highest_bit(uint32_t m) {
    int i = -1;
    while (m) {
        m >>= 1;
        i++;
    }
    return i;
}

// One voice, last key wins. Returns the MIDI note to start, KEYS_OFF to release, or KEYS_SAME.
static int keys_step(keys_t *k, uint32_t mask) {
    uint32_t fresh = mask & ~k->held;
    k->held = mask;
    if (fresh) {
        k->sounding = highest_bit(fresh);
        return KEY_BASE_NOTE + k->sounding;
    }
    if (k->sounding < 0 || (mask & (1u << k->sounding)))
        return KEYS_SAME;
    k->sounding = highest_bit(mask);
    return k->sounding < 0 ? KEYS_OFF : KEY_BASE_NOTE + k->sounding;
}

#endif
