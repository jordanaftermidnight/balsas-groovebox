// SPDX-License-Identifier: GPL-3.0-or-later
// A sound's settings: one table for the knobs, the screen, storage and MIDI. The ids are gb_patch_t's fields in
// order. No hardware access, no C library.
#ifndef PARAMS_H
#define PARAMS_H
#include <stdint.h>

enum { SP_TIMBRE, SP_COLOR, SP_CUTOFF, SP_RESONANCE, SP_MODE, SP_ATTACK, SP_DECAY, SP_SUSTAIN, SP_RELEASE, SP_FENV,
       SP_FDECAY, SP_LFO_WAVE, SP_LFO_SPEED, SP_LFO_DEPTH, SP_LFO_TARGET, SP_OCTAVE, SP_TUNE, SP_GLIDE, SP_BEND,
       SP_MONO, SP_LEVEL, SP_SHAPE, SP_SEND_DELAY, SP_SEND_REVERB, SP_SEND_CHORUS, SP_COUNT, SP_NONE = -1 };
// stored records keep room for the settings up to SP_LEVEL where they have always been; the shape and the sends are
// saved beside them
#define SENDS 3
#define SP_STORED SP_SHAPE

// shown_zero: the stored value shown as 0, for settings shown with a sign
typedef struct { const char *name; uint8_t min, max, step, def; int8_t shown_zero; } param_t;

static const param_t PARAMS[SP_COUNT] = {
    {"TIMBRE", 0, 127, 4, 0, 0},     {"COLOUR", 0, 127, 4, 64, 0},   {"CUTOFF", 0, 127, 4, 90, 0},
    {"RESO", 0, 127, 4, 30, 0},      {"FILTER", 0, 2, 1, 0, 0},      {"ATTACK", 0, 127, 4, 2, 0},
    {"DECAY", 0, 127, 4, 60, 0},     {"SUSTAIN", 0, 127, 4, 100, 0}, {"RELEASE", 0, 127, 4, 40, 0},
    {"ENV AMT", 0, 127, 4, 40, 0},   {"ENV DEC", 0, 127, 4, 60, 0},  {"WAVE", 0, 3, 1, 0, 0},
    {"SPEED", 0, 127, 4, 64, 0},     {"DEPTH", 0, 127, 4, 0, 0},     {"TARGET", 0, 3, 1, 1, 0},
    {"OCTAVE", 0, 6, 1, 3, 3},       {"SEMI", 0, 24, 1, 12, 12},     {"GLIDE", 0, 127, 4, 0, 0},
    {"BEND", 1, 24, 1, 2, 0},        {"VOICE", 0, 1, 1, 0, 0},       {"LEVEL", 0, 127, 4, 64, 0},
    {"SHAPE", 0, 5, 1, 0, 0},
    {"DELAY", 0, 127, 4, 0, 0},      {"REVERB", 0, 127, 4, 0, 0},   {"CHORUS", 0, 127, 4, 0, 0},
};

static uint8_t param_clamp(int id, int v) {
    const param_t *p = &PARAMS[id];
    return (uint8_t)(v < p->min ? p->min : v > p->max ? p->max : v);
}

// Where the steps are coarse, a turn that would jump over the middle rests on it (64 is neutral for some settings).
static int param_apply(int id, int value, int detents) {
    int v = value + detents * PARAMS[id].step;
    if (PARAMS[id].max == 127 && PARAMS[id].step > 1 && detents >= -8 && detents <= 8
        && ((value < 64 && v > 64) || (value > 64 && v < 64)))
        v = 64;
    return param_clamp(id, v);
}

// the words of a setting that is a choice, else 0
static const char *param_word(int id, int value) {
    static const char *const wave[4] = {"TRI", "SAW", "SQUARE", "S+H"};
    static const char *const target[4] = {"PITCH", "CUTOFF", "TIMBRE", "VOLUME"};
    static const char *const mode[3] = {"LOW", "BAND", "HIGH"};
    static const char *const voice[2] = {"POLY", "MONO"};
    static const char *const shape[6] = {"ANALOG", "PM", "FOLD", "WARP", "RESO", "FORMANT"};
    if (id == SP_LFO_WAVE) return wave[value & 3];
    if (id == SP_LFO_TARGET) return target[value & 3];
    if (id == SP_MODE) return mode[value < 0 || value > 2 ? 0 : value];
    if (id == SP_MONO) return voice[value & 1];
    if (id == SP_SHAPE) return shape[value < 0 || value > 5 ? 0 : value];
    return 0;
}

static void param_text(int id, int value, char out[8]) {
    const char *w = param_word(id, value);
    int v = value - PARAMS[id].shown_zero, n = 0, d;
    if (w) {
        while (w[n] && n < 7) { out[n] = w[n]; n++; }
        out[n] = 0;
        return;
    }
    if (v < 0) {
        out[n++] = '-';
        v = -v;
    } else if (PARAMS[id].shown_zero && v > 0) {
        out[n++] = '+';
    }
    for (d = 100; d > 1 && v < d; d /= 10) {}
    for (; d; d /= 10)
        out[n++] = (char)('0' + (v / d) % 10);
    out[n] = 0;
}

#endif
