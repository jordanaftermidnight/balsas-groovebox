// SPDX-License-Identifier: GPL-3.0-or-later
// The sounds of a synth part: 32 built in, 32 of the owner's, and "00 EDITED", where a sound that was changed and
// turned away from waits. No hardware access, no C library.
#ifndef SOUNDS_H
#define SOUNDS_H
#include <stdint.h>
#include "params.h"
#include "factory.h"
#include "factory_wave.h"
#include "factory_byte.h"

#define SOUND_FACTORY 32
#define SOUND_USER 32
#define SOUND_FACTORY_5 16                      // parts 5 and 6: their own lists, this long
#define SOUND_USER_5 16

// 48 bytes. v: the settings up to SP_LEVEL; shape and sends lie in what was spare (zero in older sounds: Analog, dry)
typedef struct { uint8_t v[SP_STORED]; uint8_t base, used, shape, send[SENDS], rsv[45 - SP_STORED - SENDS]; } sound_t;
// the owner's sounds: of parts 2 to 4 (shared), of part 5, of part 6. New lists only ever go at the end.
typedef struct { sound_t user[SOUND_USER], wave[SOUND_USER_5], byte[SOUND_USER_5]; } soundbank_t;
// one part's list: the built-in sounds and the owner's places
typedef struct {
    const uint8_t (*factory)[SP_COUNT];
    const char (*names)[12];
    int nfactory, nuser;
    sound_t *user;
} soundlist_t;
// at: 0 EDITED, 1..32 built in, 33..64 own. base: the built-in sound (0..31) the name comes from.
typedef struct { uint8_t at, changed, has_edit, base; sound_t edit; } browse_t;

// part 0..2 parts 2 to 4, 3 part 5 (wavetable), 4 part 6 (Bytebeat)
static soundlist_t sound_list(soundbank_t *bank, int part) {
    soundlist_t l = {FACTORY, FACTORY_NAME, SOUND_FACTORY, SOUND_USER, bank->user};
    if (part == 3) {
        l.factory = FACTORY_WAVE;
        l.names = WAVE_NAME;
        l.nfactory = SOUND_FACTORY_5;
        l.nuser = SOUND_USER_5;
        l.user = bank->wave;
    } else if (part == 4) {
        l.factory = FACTORY_BYTE;
        l.names = BYTE_NAME;
        l.nfactory = SOUND_FACTORY_5;
        l.nuser = SOUND_USER_5;
        l.user = bank->byte;
    }
    return l;
}

static void sound_values(uint8_t *to, const uint8_t *from) {
    int i;
    for (i = 0; i < SP_COUNT; i++)
        to[i] = from[i];
}
static void sound_put(sound_t *s, const uint8_t v[SP_COUNT]) {
    int i;
    for (i = 0; i < SP_STORED; i++)
        s->v[i] = v[i];
    s->shape = v[SP_SHAPE];
    for (i = 0; i < SENDS; i++)
        s->send[i] = v[SP_SEND_DELAY + i];
}
static void sound_get(const sound_t *s, uint8_t v[SP_COUNT]) {
    int i;
    for (i = 0; i < SP_STORED; i++)
        v[i] = s->v[i];
    v[SP_SHAPE] = s->shape;
    for (i = 0; i < SENDS; i++)
        v[SP_SEND_DELAY + i] = s->send[i];
}

static void sounds_start(browse_t *b) {
    uint32_t i;
    for (i = 0; i < sizeof *b; i++)
        ((uint8_t *)b)[i] = 0;
    b->at = 1;
}

static void sounds_changed(browse_t *b) { b->changed = 1; }

// call before anything else replaces the part's values
static void sounds_stash(browse_t *b, const uint8_t v[SP_COUNT]) {
    if (!b->changed)
        return;
    sound_put(&b->edit, v);
    b->edit.base = b->base;
    b->edit.used = 1;
    b->has_edit = 1;
    b->changed = 0;
}

static int sounds_there(const browse_t *b, const soundlist_t *l, int at) {
    if (at == 0)
        return b->has_edit || b->changed;
    return at <= l->nfactory || l->user[at - l->nfactory - 1].used;
}

// Position at: 0 EDITED, then the built-in sounds, then the own places. A changed sound is kept at 00 first, also
// when at is where it is now. 1 = v holds that sound; 0 = nothing there.
static int sounds_goto(browse_t *b, const soundlist_t *l, int at, uint8_t v[SP_COUNT]) {
    if (at < 0 || at > l->nfactory + l->nuser || !sounds_there(b, l, at))
        return 0;
    sounds_stash(b, v);
    b->at = (uint8_t)at;
    if (at == 0) {
        sound_get(&b->edit, v);
        b->base = b->edit.base;
    } else if (at <= l->nfactory) {
        sound_values(v, l->factory[at - 1]);
        b->base = (uint8_t)(at - 1);
    } else {
        sound_get(&l->user[at - l->nfactory - 1], v);
        b->base = l->user[at - l->nfactory - 1].base;
    }
    return 1;
}

// One step along those positions, over empty ones; stops at the ends. 1 = v now holds another sound.
static int sounds_turn(browse_t *b, const soundlist_t *l, int dir, uint8_t v[SP_COUNT]) {
    int next = b->at, step = dir > 0 ? 1 : -1, last = l->nfactory + l->nuser;
    do
        next += step;
    while (next >= 0 && next <= last && !sounds_there(b, l, next));
    return sounds_goto(b, l, next, v);
}

static void sounds_clear(const soundlist_t *l, int place) {
    uint32_t i;
    if (place < 0 || place >= l->nuser)
        return;
    for (i = 0; i < sizeof(sound_t); i++)
        ((uint8_t *)&l->user[place])[i] = 0;
}

static void sounds_save(browse_t *b, const soundlist_t *l, int place, const uint8_t v[SP_COUNT]) {
    sound_t *s;
    uint32_t i;
    if (place < 0 || place >= l->nuser)
        return;
    s = &l->user[place];
    for (i = 0; i < sizeof *s; i++)
        ((uint8_t *)s)[i] = 0;
    sound_put(s, v);
    s->base = b->base;
    s->used = 1;
    b->at = (uint8_t)(l->nfactory + 1 + place);
    b->changed = 0;
}

// "07 SOFT PAD *", "U05 SOFT PAD", "00 EDITED"
static void sounds_name(const browse_t *b, const soundlist_t *l, char out[21]) {
    const char *name = b->at ? l->names[b->base < l->nfactory ? b->base : 0] : "EDITED";
    int n = 0, i, number = b->at > l->nfactory ? b->at - l->nfactory : b->at;
    if (b->at > l->nfactory)
        out[n++] = 'U';
    out[n++] = (char)('0' + number / 10);
    out[n++] = (char)('0' + number % 10);
    out[n++] = ' ';
    for (i = 0; i < 11 && name[i]; i++)
        out[n++] = name[i];
    if (b->changed && b->at) {
        out[n++] = ' ';
        out[n++] = '*';
    }
    out[n] = 0;
}

#endif
