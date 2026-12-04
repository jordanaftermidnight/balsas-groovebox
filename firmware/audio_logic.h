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

// HOME: tap = change view; held with one of the first 8 white keys = a slot. Released before SLOT_SAVE_MS the key
// loads it; held that long it saves. Loading waits for the release, so that saving never loads over the sound first.
#define SLOT_SAVE_MS 1500u
#define HOME_TAP_MS 400u
enum { HOME_NONE, HOME_VIEW, HOME_LOAD, HOME_SAVE };
typedef struct { uint8_t held, used, fired; int8_t key; uint32_t t_home, t_key, before; } home_t;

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
// Returns HOME_*; *slot set for LOAD and SAVE.
static int home_step(home_t *h, int down, uint32_t notes, uint32_t now, int *slot) {
    uint32_t slot_keys;
    int i;
    if (!down) {
        int tap = h->held && !h->used && now - h->t_home < HOME_TAP_MS;
        h->held = 0;
        return tap ? HOME_VIEW : HOME_NONE;
    }
    if (!h->held) {
        h->held = 1;
        h->used = h->fired = 0;
        h->key = -1;
        h->t_home = now;
        h->before = notes;
    }
    h->before &= notes;                          // released once, it may be chosen
    slot_keys = slot_bits(notes & ~h->before);
    if (h->key < 0) {
        for (i = 0; i < 8; i++) {
            if (slot_keys & (1u << i)) {
                h->key = (int8_t)i;
                h->t_key = now;
                h->used = 1;
                h->fired = 0;
                break;
            }
        }
        return HOME_NONE;
    }
    if (!(slot_keys & (1u << h->key))) {
        int load = !h->fired;
        if (load)
            *slot = h->key;
        h->key = -1;
        return load ? HOME_LOAD : HOME_NONE;
    }
    if (!h->fired && now - h->t_key >= SLOT_SAVE_MS) {
        h->fired = 1;
        *slot = h->key;
        return HOME_SAVE;
    }
    return HOME_NONE;
}

// A drum lane's settings. 0..2 are stored in lane[], 3..7 in shape[], in this order.
enum { D_LEVEL, D_TUNE, D_DECAY, D_SWEEP, D_FILTER, D_DRIVE, D_CRUNCH, D_SEND };

// Drum screen: encoder -> setting. K1..K4 are encoders 2..5; sel = SEL held.
static int drum_route(uint32_t encoder, int sel) {
    static const int8_t map[2][4] = {{D_LEVEL, D_SWEEP, D_DECAY, D_FILTER}, {D_DRIVE, D_TUNE, D_CRUNCH, D_SEND}};
    return encoder >= 2u && encoder <= 5u ? map[sel != 0][encoder - 2u] : P_NONE;
}

// The keys pressed since the last call (returned) and released since then.
static uint32_t keys_changed(keys_t *k, uint32_t mask, uint32_t *released) {
    uint32_t pressed = mask & ~k->held;
    *released = k->held & ~mask;
    k->held = mask;
    return pressed;
}

#endif
