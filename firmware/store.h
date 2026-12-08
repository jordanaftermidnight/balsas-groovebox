// SPDX-License-Identifier: GPL-3.0-or-later
// Saving: nine objects (the autosaved state and slots 1..8), each two flash sectors. A save writes the copy that is
// not current, payload first and header last, so a power cut leaves the old one. The owner's 32 sounds are one more
// such pair, below the slots. No hardware access.
#ifndef STORE_H
#define STORE_H
#include "arp.h"
#include "countin.h"
#include "song.h"
#include "custom.h"
#include <stddef.h>
#include <stdint.h>
#include "sounds.h"
#include "fx.h"
#include "kit.h"                                 // the CRC-32, shared with the kits

#define STORE_BASE 0xCE000u                       // 18 sectors up to 0xE0000: nothing outside is ever touched
#define STORE_OBJECTS 9                           // 0 = autosave, 1..8 = slots
#define STORE_SECTOR 4096u
#define STORE_MAGIC 0x31534247u                   // "GBS1"
#define STORE_VERSION 10u
#define STORE_DRUMS 5                             // `selected` for the drums; before version 5 it was 3
#define SOUNDS_BASE 0xCC000u                      // two sectors, up to STORE_BASE
#define STORE_EXT (SP_STORED - 11)                 // the sound settings added after version 3
#define STORE_HEAD 16u
#define STORE_PAYLOAD_MAX (STORE_SECTOR - STORE_HEAD)
#define AUTOSAVE_MS 3000u

// Version 1 ends after rsv; version 2 adds the drums, version 3 their shaping, version 4 the newer sound settings and
// each part's place in the sound list with its EDITED sound, version 5 parts 5 and 6, version 6 shapes and the scale, version 7 sends, effects and tempo. Later versions only append: older firmware reads the part
// it knows.
// the sequencer's sync: its own clock, locked to MIDI clock, or that and Push's start and stop
enum { SYNC_OWN, SYNC_CLOCK, SYNC_START };

typedef struct {
    uint8_t selected, slot;
    uint8_t patch[3][11];                         // gb_patch_t's fields in order
    uint8_t countin, rsv[4];                      // countin (0 off, 1 or 2 bars): the instrument's own, kept where rsv was
    uint8_t kit;
    uint8_t lane[8][3];                           // level, tune, decay
    uint8_t shape[8][5];                          // sweep, filter, drive, crunch, delay send
    uint8_t ext[3][STORE_EXT];                    // settings 11.. of each part's sound
    uint8_t at[3], changed[3], has_edit[3], base[3];      // browse_t, without the edited values
    uint8_t edit[3][SP_STORED];
    uint8_t edit_base[3];
    uint8_t v2[2][SP_STORED];                      // parts 5 and 6: all their settings
    uint8_t at2[2], changed2[2], has_edit2[2], base2[2];
    uint8_t edit2[2][SP_STORED];
    uint8_t edit_base2[2];
    uint8_t shape3[3], edit_shape[3];             // parts 2..4: the shape playing, and of the EDITED sound
    uint8_t key, scale, mode;                     // scaling_t (scale.h); all zero: chromatic
    uint8_t send[5][SENDS], edit_send[5][SENDS];  // each synth part's sends, and its EDITED sound's
    uint8_t fx[FX_COUNT], bpm;                    // the shared effects and the knob's tempo
    uint8_t save_wait;                            // a SAVE press waits for: 0 notes, 1 the effects' echoes too
    uint8_t rec_free, seq_sync;                   // version 8: the sequencer's record mode (seqrec.h) and sync
    uint8_t arp[5][9];                            // version 9: each synth part's arpeggiator (arp_set_t)
    song_t song;                                  // version 10: the song chain (song.h); a set carries its own
    uint8_t custom[CU_LANES][2];                  // version 10: the custom kit's map, (kit, lane) for each lane (custom.h)
} state_t;
_Static_assert(sizeof(arp_set_t) == 9, "an arp setting is nine bytes");

typedef struct {
    int (*read)(uint32_t off, void *dst, uint32_t n);      // 0 = ok
    int (*erase)(uint32_t off);                            // one sector
    int (*prog)(uint32_t off, const void *src, uint32_t n);
} flash_io_t;

typedef struct { uint32_t pending, since, busy; } autosave_t;     // busy: when notes last sounded

// no C library on the device
static inline void st_copy(void *d, const void *s, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++)
        ((uint8_t *)d)[i] = ((const uint8_t *)s)[i];
}
static inline int st_same(const void *a, const void *b, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++)
        if (((const uint8_t *)a)[i] != ((const uint8_t *)b)[i])
            return 0;
    return 1;
}

static void state_drum_defaults(state_t *s) {
    int p, i;
    for (p = 0; p < 8; p++) {
        s->lane[p][0] = 100;
        s->lane[p][1] = 64;
        s->lane[p][2] = 127;
        for (i = 0; i < 5; i++)
            s->shape[p][i] = i < 2 ? 64 : 0;
    }
}

static void state_defaults(state_t *s) {
    static const uint8_t sound[11] = {0, 64, 90, 30, 0, 2, 60, 100, 40, 40, 60};   // gb_default_patch
    int p;
    uint32_t i;
    for (i = 0; i < sizeof *s; i++)
        ((uint8_t *)s)[i] = 0;
    s->selected = 2;
    for (p = 0; p < 3; p++) {
        st_copy(s->patch[p], sound, sizeof sound);
        for (i = 0; i < STORE_EXT; i++)
            s->ext[p][i] = PARAMS[11 + i].def;
        for (i = 0; i < SP_STORED; i++)
            s->edit[p][i] = PARAMS[i].def;
        s->at[p] = 1;
    }
    for (p = 0; p < 2; p++) {
        for (i = 0; i < SP_STORED; i++)
            s->v2[p][i] = s->edit2[p][i] = PARAMS[i].def;
        s->at2[p] = 1;
    }
    state_drum_defaults(s);
    st_copy(s->fx, FX_DEFAULT, FX_COUNT);
    s->bpm = BPM_DEFAULT;
    s->seq_sync = SYNC_CLOCK;
    song_defaults(&s->song);
    custom_identity(s->custom, 0);
    for (p = 0; p < 5; p++) {
        arp_set_t d;
        arp_set_defaults(&d);
        st_copy(s->arp[p], &d, sizeof d);
    }
}

static void state_clamp(state_t *s) {
    int p, i;
    if (s->key >= 12)
        s->key = 0;
    if (s->scale >= 12)
        s->scale = 0;
    if (s->mode > 1)
        s->mode = 0;
    for (p = 0; p < 5; p++)
        for (i = 0; i < SENDS; i++) {
            s->send[p][i] = param_clamp(SP_SEND_DELAY + i, s->send[p][i]);
            s->edit_send[p][i] = param_clamp(SP_SEND_DELAY + i, s->edit_send[p][i]);
        }
    for (i = 0; i < FX_COUNT; i++)
        if (s->fx[i] > FX_MAX[i])
            s->fx[i] = FX_MAX[i];
    s->bpm = (uint8_t)(s->bpm < BPM_MIN ? BPM_MIN : s->bpm > BPM_MAX ? BPM_MAX : s->bpm);
    s->save_wait = s->save_wait != 0;
    if (s->selected > STORE_DRUMS)                // 0..4 the synth parts, 5 the drums
        s->selected = 2;
    for (p = 0; p < 2; p++) {
        for (i = 0; i < SP_STORED; i++) {
            s->v2[p][i] = param_clamp(i, s->v2[p][i]);
            s->edit2[p][i] = param_clamp(i, s->edit2[p][i]);
        }
        if (s->at2[p] > SOUND_FACTORY_5 + SOUND_USER_5)
            s->at2[p] = 1;
        s->changed2[p] = s->changed2[p] != 0;
        s->has_edit2[p] = s->has_edit2[p] != 0;
        if (s->base2[p] >= SOUND_FACTORY_5)
            s->base2[p] = 0;
        if (s->edit_base2[p] >= SOUND_FACTORY_5)
            s->edit_base2[p] = 0;
    }
    if (s->kit >= 8 && s->kit != KIT_CUSTOM)
        s->kit = 0;
    custom_clamp(s->custom);
    for (p = 0; p < 8; p++)
        for (i = 0; i < 3; i++)
            if (s->lane[p][i] > 127)
                s->lane[p][i] = 127;
    for (p = 0; p < 8; p++)
        for (i = 0; i < 5; i++)
            if (s->shape[p][i] > 127)
                s->shape[p][i] = 127;
    if (s->slot >= STORE_OBJECTS)
        s->slot = 0;
    for (p = 0; p < 3; p++) {
        for (i = 0; i < 11; i++)
            if (s->patch[p][i] > 127)
                s->patch[p][i] = 127;
        if (s->patch[p][4] > 2)                   // the filter mode
            s->patch[p][4] = 2;
        for (i = 0; i < STORE_EXT; i++)
            s->ext[p][i] = param_clamp(11 + i, s->ext[p][i]);
        for (i = 0; i < SP_STORED; i++)
            s->edit[p][i] = param_clamp(i, s->edit[p][i]);
        if (s->at[p] > SOUND_FACTORY + SOUND_USER)
            s->at[p] = 1;
        s->changed[p] = s->changed[p] != 0;
        s->has_edit[p] = s->has_edit[p] != 0;
        if (s->base[p] >= SOUND_FACTORY)
            s->base[p] = 0;
        if (s->edit_base[p] >= SOUND_FACTORY)
            s->edit_base[p] = 0;
        s->shape3[p] = param_clamp(SP_SHAPE, s->shape3[p]);
        s->edit_shape[p] = param_clamp(SP_SHAPE, s->edit_shape[p]);
    }
    if (s->countin > CI_MAX_BARS)
        s->countin = 0;
    song_clamp(&s->song);
    if (s->rec_free > 3)                          // the record mode: 0 1/16, 1 free, 2 1/8, 3 1/4
        s->rec_free = 0;
    if (s->seq_sync > SYNC_START)
        s->seq_sync = SYNC_CLOCK;
    for (p = 0; p < 5; p++) {
        arp_set_t a;
        st_copy(&a, s->arp[p], sizeof a);
        arp_set_clamp(&a);
        st_copy(s->arp[p], &a, sizeof a);
    }
}

static uint32_t store_crc(uint32_t c, const uint8_t *p, uint32_t n) { return kit_crc_add(c, p, n); }   // CRC-32

// a pair: the first of two sectors that hold copies of one record
static uint32_t store_pair(int obj) { return STORE_BASE + (uint32_t)obj * 2u * STORE_SECTOR; }

typedef struct { uint32_t magic; uint16_t version, len; uint32_t seq, crc; } store_head_t;

// 1 = a whole, undamaged record; *h filled in
static int store_check(const flash_io_t *io, uint32_t pair, int copy, store_head_t *h) {
    uint8_t chunk[64];
    uint32_t at, n, c, off = pair + (uint32_t)copy * STORE_SECTOR;
    if (io->read(off, h, STORE_HEAD) || h->magic != STORE_MAGIC || h->len > STORE_PAYLOAD_MAX)
        return 0;
    if (h->version > STORE_VERSION)                // written by a newer firmware: its layout is not ours to guess
        return 0;
    c = store_crc(0xFFFFFFFFu, (const uint8_t *)&h->version, 8);        // version, len, seq
    for (at = 0; at < h->len; at += n) {
        n = h->len - at > sizeof chunk ? (uint32_t)sizeof chunk : h->len - at;
        if (io->read(off + STORE_HEAD + at, chunk, n))
            return 0;
        c = store_crc(c, chunk, n);
    }
    return h->crc == ~c;
}

// 1 = a copy with a whole header from a NEWER firmware: this pair is theirs, and is neither read nor written here, or the
// older copy beside it would load as "the last save" and the next save would overwrite the newer record
static int store_foreign(const flash_io_t *io, uint32_t pair) {
    store_head_t h;
    int copy;
    for (copy = 0; copy < 2; copy++)
        if (!io->read(pair + (uint32_t)copy * STORE_SECTOR, &h, STORE_HEAD) && h.magic == STORE_MAGIC &&
            h.len <= STORE_PAYLOAD_MAX && h.version > STORE_VERSION && h.version != 0xFFFFu)
            return 1;
    return 0;
}

// the newer good copy, -1 if neither is good (or the pair is a newer firmware's)
static int store_current(const flash_io_t *io, uint32_t pair, store_head_t *h) {
    store_head_t a, b;
    if (store_foreign(io, pair))
        return -1;
    int ga = store_check(io, pair, 0, &a), gb = store_check(io, pair, 1, &b);
    if (ga && (!gb || (int32_t)(a.seq - b.seq) > 0)) {
        *h = a;
        return 0;
    }
    if (!gb)
        return -1;
    *h = b;
    return 1;
}

static int store_write_record(const flash_io_t *io, uint32_t pair, int copy, uint16_t version, uint32_t seq,
                              const uint8_t *payload, uint32_t len) {
    store_head_t h = {STORE_MAGIC, version, (uint16_t)len, seq, 0}, back;
    uint32_t off = pair + (uint32_t)copy * STORE_SECTOR;
    if (len > STORE_PAYLOAD_MAX)
        return -1;
    h.crc = ~store_crc(store_crc(0xFFFFFFFFu, (const uint8_t *)&h.version, 8), payload, len);
    if (io->erase(off) || io->prog(off + STORE_HEAD, payload, len) || io->prog(off, &h, STORE_HEAD))
        return -2;
    return store_check(io, pair, copy, &back) && back.crc == h.crc ? 0 : -3;
}

// 1 = found a good copy; *out is then complete and in range
static int store_load(const flash_io_t *io, int obj, state_t *out) {
    store_head_t h;
    int copy;
    if (obj < 0 || obj >= STORE_OBJECTS || (copy = store_current(io, store_pair(obj), &h)) < 0)
        return 0;
    state_defaults(out);
    if (io->read(store_pair(obj) + (uint32_t)copy * STORE_SECTOR + STORE_HEAD, out,
                 h.len < sizeof *out ? h.len : (uint32_t)sizeof *out))
        return 0;
    if (h.len <= offsetof(state_t, ext)) {        // from before the sound list: browsing must keep its sounds
        int p;
        for (p = 0; p < 3; p++) {
            out->at[p] = 0;
            out->changed[p] = 1;
        }
    }
    if (h.len <= offsetof(state_t, v2) && out->selected == 3)   // the drums, as numbered then
        out->selected = STORE_DRUMS;
    if (h.len <= offsetof(state_t, send)) {       // a drum SEND turned before there was a delay: it was not heard
        int l;
        for (l = 0; l < 8; l++)
            out->shape[l][4] = 0;
    }
    state_clamp(out);
    return 1;
}

// writes the copy that is not current. 0 = written and read back
static int store_next(const flash_io_t *io, uint32_t pair, uint16_t version, const void *data, uint32_t len) {
    store_head_t h;
    uint32_t seq = 1;
    int copy;
    if (store_foreign(io, pair))
        return -4;                                // a newer firmware's record is there: not ours to overwrite
    copy = store_current(io, pair, &h);
    if (copy >= 0)
        seq = h.seq + 1u;
    return store_write_record(io, pair, copy == 0 ? 1 : 0, version, seq, (const uint8_t *)data, len);
}

static int store_save(const flash_io_t *io, int obj, const state_t *in) {
    if (obj < 0 || obj >= STORE_OBJECTS)
        return -1;
    return store_next(io, store_pair(obj), STORE_VERSION, in, sizeof *in);
}

// One synth part (0..4) into and out of a record: parts 0..2 lie where earlier versions had them.
static void state_set_part(state_t *s, int p, const uint8_t v[SP_COUNT], const browse_t *b) {
    int i;
    for (i = 0; i < SENDS; i++) {
        s->send[p][i] = v[SP_SEND_DELAY + i];
        if (b->has_edit)
            s->edit_send[p][i] = b->edit.send[i];
    }
    if (p < 3) {
        for (i = 0; i < SP_STORED; i++) {
            if (i < 11)
                s->patch[p][i] = v[i];
            else
                s->ext[p][i - 11] = v[i];
        }
        s->at[p] = b->at;
        s->changed[p] = b->changed;
        s->has_edit[p] = b->has_edit;
        s->base[p] = b->base;
        s->shape3[p] = v[SP_SHAPE];
        if (b->has_edit) {
            s->edit_shape[p] = b->edit.shape;
            st_copy(s->edit[p], b->edit.v, SP_STORED);
            s->edit_base[p] = b->edit.base;
        }
    } else {
        p -= 3;
        st_copy(s->v2[p], v, SP_STORED);
        s->at2[p] = b->at;
        s->changed2[p] = b->changed;
        s->has_edit2[p] = b->has_edit;
        s->base2[p] = b->base;
        if (b->has_edit) {
            st_copy(s->edit2[p], b->edit.v, SP_STORED);
            s->edit_base2[p] = b->edit.base;
        }
    }
}
static void state_get_part(const state_t *s, int p, uint8_t v[SP_COUNT], browse_t *b) {
    int i;
    sounds_start(b);
    v[SP_SHAPE] = 0;
    for (i = 0; i < SENDS; i++) {
        v[SP_SEND_DELAY + i] = s->send[p][i];
        b->edit.send[i] = s->edit_send[p][i];
    }
    if (p < 3) {
        for (i = 0; i < SP_STORED; i++)
            v[i] = i < 11 ? s->patch[p][i] : s->ext[p][i - 11];
        b->at = s->at[p];
        b->changed = s->changed[p];
        b->has_edit = s->has_edit[p];
        b->base = s->base[p];
        st_copy(b->edit.v, s->edit[p], SP_STORED);
        b->edit.base = s->edit_base[p];
        b->edit.shape = s->edit_shape[p];
        v[SP_SHAPE] = s->shape3[p];
    } else {
        p -= 3;
        st_copy(v, s->v2[p], SP_STORED);
        b->at = s->at2[p];
        b->changed = s->changed2[p];
        b->has_edit = s->has_edit2[p];
        b->base = s->base2[p];
        st_copy(b->edit.v, s->edit2[p], SP_STORED);
        b->edit.base = s->edit_base2[p];
    }
    b->edit.used = b->has_edit;
}

// A slot load keeps the EDITED sounds of now (only the autosave brings them back), and what it loads counts as
// unchanged: the slot already holds it.
static void state_from_slot(state_t *loaded, const state_t *current) {
    int p;
    st_copy(loaded->edit_send, current->edit_send, sizeof loaded->edit_send);
    loaded->save_wait = current->save_wait;     // how the instrument saves, not part of a set
    loaded->rec_free = current->rec_free;       // nor how it records and syncs
    loaded->countin = current->countin;
    loaded->seq_sync = current->seq_sync;
    for (p = 0; p < 3; p++) {
        loaded->changed[p] = 0;
        loaded->has_edit[p] = current->has_edit[p];
        loaded->edit_base[p] = current->edit_base[p];
        st_copy(loaded->edit[p], current->edit[p], sizeof loaded->edit[p]);
        loaded->edit_shape[p] = current->edit_shape[p];
    }
    for (p = 0; p < 2; p++) {
        loaded->changed2[p] = 0;
        loaded->has_edit2[p] = current->has_edit2[p];
        loaded->edit_base2[p] = current->edit_base2[p];
        st_copy(loaded->edit2[p], current->edit2[p], sizeof loaded->edit2[p]);
    }
}

// The owner's sounds. 1 = found; else the bank is empty. A bank from before parts 5 and 6 holds the first list only.
static int bank_load(const flash_io_t *io, soundbank_t *b) {
    store_head_t h;
    int copy = store_current(io, SOUNDS_BASE, &h), n, i;
    sound_t *all = (sound_t *)b;                      // the three lists, one after another
    for (i = 0; i < (int)sizeof *b; i++)
        ((uint8_t *)b)[i] = 0;
    if (copy < 0 || (h.len != sizeof *b && h.len != sizeof b->user)
        || io->read(SOUNDS_BASE + (uint32_t)copy * STORE_SECTOR + STORE_HEAD, b, h.len))
        return 0;
    for (n = 0; n < (int)(sizeof *b / sizeof *all); n++) {
        sound_t *s = &all[n];
        if (!s->used) {                           // an empty place holds nothing
            for (i = 0; i < (int)sizeof *s; i++)
                ((uint8_t *)s)[i] = 0;
            continue;
        }
        for (i = 0; i < SP_STORED; i++)
            s->v[i] = param_clamp(i, s->v[i]);
        s->shape = param_clamp(SP_SHAPE, s->shape);
        for (i = 0; i < SENDS; i++)
            s->send[i] = param_clamp(SP_SEND_DELAY + i, s->send[i]);
        if (s->base >= (n < SOUND_USER ? SOUND_FACTORY : SOUND_FACTORY_5))
            s->base = 0;
        s->used = 1;
    }
    return 1;
}

// While parts 5 and 6 have no own sounds the record keeps the old size, which the previous build can still read.
static int bank_save(const flash_io_t *io, const soundbank_t *b) {
    uint32_t len = sizeof b->user;
    int i;
    for (i = 0; i < SOUND_USER_5; i++)
        if (b->wave[i].used || b->byte[i].used)
            len = sizeof *b;
    return store_next(io, SOUNDS_BASE, 1, b, len);
}

// An emptied slot. The older copy goes first, so that a power cut leaves the newer one or nothing. 0 = empty.
static int store_clear(const flash_io_t *io, int obj) {
    store_head_t h;
    uint32_t pair;
    int copy, first;
    if (obj < 1 || obj >= STORE_OBJECTS)
        return -1;
    pair = store_pair(obj);
    copy = store_current(io, pair, &h);
    first = copy == 0 ? 1 : 0;
    if (io->erase(pair + (uint32_t)first * STORE_SECTOR) || io->erase(pair + (uint32_t)(1 - first) * STORE_SECTOR))
        return -2;
    return store_current(io, pair, &h) < 0 ? 0 : -3;
}

// The instrument as at first power on: every part on its list's first sound, drums, effects, tempo and scale at their
// defaults. The part on screen, SAVE WAITS and the EDITED sounds stay as in current.
static void state_init(state_t *s, const state_t *current, const soundbank_t *bank) {
    int p, i;
    state_defaults(s);
    for (p = 0; p < 5; p++) {
        const soundlist_t list = sound_list((soundbank_t *)bank, p);
        uint8_t v[SP_COUNT], was_v[SP_COUNT];
        browse_t b, was;
        state_get_part(current, p, was_v, &was);
        sounds_start(&b);
        b.has_edit = was.has_edit;
        st_copy(&b.edit, &was.edit, sizeof b.edit);
        for (i = 0; i < SP_COUNT; i++)
            v[i] = list.factory[0][i];
        state_set_part(s, p, v, &b);
    }
    s->selected = current->selected;
    s->save_wait = current->save_wait;
    s->rec_free = current->rec_free;
    s->countin = current->countin;
    s->seq_sync = current->seq_sync;
    state_clamp(s);
}

static void state_init_drums(state_t *s) {
    state_drum_defaults(s);
    s->fx[FX_DRUM_REVERB] = FX_DEFAULT[FX_DRUM_REVERB];
    s->fx[FX_DRUM_CHORUS] = FX_DEFAULT[FX_DRUM_CHORUS];
}

// A save asked for while notes sound. It keeps its own copy of the state, so a load or a knob turned while it waits
// does not change what goes into the slot.
// clear: empty the slot instead. restore: undo putting back what it held, not a SAVE of the owner's
typedef struct { int slot; uint8_t clear, restore; state_t state; } pending_t;

static void pending_request(pending_t *p, int slot, const state_t *now_state) {
    if (slot < 1 || slot >= STORE_OBJECTS)
        return;
    p->slot = slot;
    p->clear = p->restore = 0;
    st_copy(&p->state, now_state, sizeof p->state);
    p->state.slot = (uint8_t)slot;
}

static void pending_clear_request(pending_t *p, int slot) {
    if (slot < 1 || slot >= STORE_OBJECTS)
        return;
    p->slot = slot;
    p->clear = 1;
    p->restore = 0;
}

// what slot held before: written back, or emptied (now_state 0)
static void pending_restore_request(pending_t *p, int slot, const state_t *now_state) {
    if (slot < 1 || slot >= STORE_OBJECTS)
        return;
    if (now_state)
        pending_request(p, slot, now_state);
    else
        pending_clear_request(p, slot);
    p->restore = 1;
}

// 1 = once written, this set is the one in use
static int pending_makes_current(const pending_t *p) { return !p->clear && !p->restore; }

// The SAVE menu on what (0 sound, 1 set, 2 pattern bank) shows WAIT: STILL SAVING: place is 0.., pending_slot the set that waits to
// be written (1..8, 0 none), bank_slot the bank place that waits (1..16, 0 none). INIT touches no place.
static int menu_blocked(int what, int action, int place, int pending_slot, int bank_slot) {
    if (action == 3)                               // AC_INIT
        return 0;
    if (what == 2)
        return bank_slot != 0 && bank_slot != place + 1;
    if (what == 1)
        return (pending_slot != 0 && pending_slot != place + 1) || (action == 1 && pending_slot == place + 1);
    return 0;
}

// 1 = a write for another slot is waiting: asking for this one now would lose it
static int pending_blocks(const pending_t *p, int slot) { return p->slot && p->slot != slot; }

// the slot to write (and *out) once nothing sounds, else 0
static int pending_take(pending_t *p, int voices, state_t *out) {
    int slot = p->slot;
    if (!slot || voices)
        return 0;
    p->slot = 0;
    st_copy(out, &p->state, sizeof *out);
    return slot;
}

// the slot view: while HOME is held, while a save waits and while a result is flashing
static int slots_visible(int home_down, int waiting_slot, int flashing_slot) {
    return home_down || waiting_slot || flashing_slot;
}

// A SAVE press (a set or a sound) waits for notes; for the effects' echoes only if set to.
static int save_held(int voices, int ringing, int wait_echoes) { return voices || (wait_echoes && ringing); }

// Call often. changed: something to keep has just changed. 1 = write now: no change for AUTOSAVE_MS and no note
// sounding. Echoes (ringing) hold it back too, but after AUTOSAVE_ECHO_MS without notes or changes it is written
// anyway: a delay feeding itself must not hold it for good.
#define AUTOSAVE_ECHO_MS 15000u
static int autosave_due(autosave_t *a, int changed, int voices, int ringing, uint32_t now_ms) {
    if (changed) {
        a->pending = 1;
        a->since = now_ms;
    }
    if (voices)
        a->busy = now_ms;
    if (!a->pending || voices || now_ms - a->since < AUTOSAVE_MS)
        return 0;
    if (ringing && (now_ms - a->since < AUTOSAVE_ECHO_MS || now_ms - a->busy < AUTOSAVE_ECHO_MS))
        return 0;
    a->pending = 0;
    return 1;
}

#endif
