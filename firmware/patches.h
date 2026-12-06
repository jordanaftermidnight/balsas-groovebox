// SPDX-License-Identifier: GPL-3.0-or-later
// Each part's sound and its place in the sound list. MIDI changes them from the audio interrupt, so every step the
// main loop takes with them is one stretch with interrupts off. The FM-1's irq_restore always turns interrupts ON
// (it does not put back what was there), so the _locked functions never call it, and nothing inside a stretch may.
// Needs irq_save, irq_restore, gb_part_patch and state_changed from whoever includes it.
#ifndef PATCHES_H
#define PATCHES_H
#include <stdint.h>
#include "gb.h"
#include "parts.h"
#include "sounds.h"

// The sequencer's locks lie over a part's sound: whoever pushes the plain sound to the engine says so, and the locks are
// laid over it again (seqlocks.inc).
#ifndef PATCH_LOCKED
#define PATCH_LOCKED(part) ((void)(part))
#endif
static gb_patch_t patches[GB_PARTS];
static browse_t browse[GB_PARTS];

_Static_assert(sizeof(gb_patch_t) == SP_COUNT * sizeof(int), "one parameter per patch field");
static int *patch_field(int part, int id) { return &((int *)&patches[part])[id]; }

static void patches_init(void) {
    int p, i;
    for (p = 0; p < GB_PARTS; p++) {
        for (i = 0; i < SP_COUNT; i++)
            *patch_field(p, i) = PARAMS[i].def;
        sounds_start(&browse[p]);
    }
}

static void patch_values_locked(int part, uint8_t v[SP_COUNT]) {
    int i;
    for (i = 0; i < SP_COUNT; i++)
        v[i] = (uint8_t)*patch_field(part, i);
}
static void patch_apply_locked(int part, const uint8_t v[SP_COUNT]) {
    int i;
    for (i = 0; i < SP_COUNT; i++)
        *patch_field(part, i) = v[i];
    gb_part_patch(part, &patches[part]);
    PATCH_LOCKED(part);
}
// A knob or a CC moved a setting; a value that stays the same changes nothing. For the audio interrupt as it is.
static void patch_set(int part, int id, int value) {
    if (*patch_field(part, id) == value)
        return;
    *patch_field(part, id) = value;
    gb_part_patch(part, &patches[part]);
    PATCH_LOCKED(part);
    sounds_changed(&browse[part]);
    state_changed = 1;
}

// from the main loop
static void patch_change(int part, int id, int value) {
    uint32_t f = irq_save();
    patch_set(part, id, value);
    irq_restore(f);
}
static void patch_values(int part, uint8_t v[SP_COUNT]) {
    uint32_t f = irq_save();
    patch_values_locked(part, v);
    irq_restore(f);
}
static int part_turn_sound(int part, soundbank_t *bank, int dir) {
    uint8_t v[SP_COUNT];
    int turned;
    const soundlist_t list = sound_list(bank, part);
    uint32_t f = irq_save();
    patch_values_locked(part, v);
    turned = sounds_turn(&browse[part], &list, dir, v);
    if (turned) {
        patch_apply_locked(part, v);
        state_changed = 1;
    }
    irq_restore(f);
    return turned;
}
// to a position of the part's list (sounds_goto)
static int part_goto_sound(int part, soundbank_t *bank, int at) {
    uint8_t v[SP_COUNT];
    int there;
    const soundlist_t list = sound_list(bank, part);
    uint32_t f = irq_save();
    patch_values_locked(part, v);
    there = sounds_goto(&browse[part], &list, at, v);
    if (there) {
        patch_apply_locked(part, v);
        state_changed = 1;
    }
    irq_restore(f);
    return there;
}
// the own place `place` of part's list was emptied: parts on it keep their sound, as a changed one
static void parts_cleared(soundbank_t *bank, int part, int place) {
    const soundlist_t cleared = sound_list(bank, part);
    int p;
    uint32_t f = irq_save();
    for (p = 0; p < GB_PARTS; p++) {
        const soundlist_t list = sound_list(bank, p);
        if (list.user == cleared.user && browse[p].at == list.nfactory + 1 + place) {
            sounds_changed(&browse[p]);
            state_changed = 1;
        }
    }
    irq_restore(f);
}
static void part_save_sound(int part, soundbank_t *bank, int place) {
    uint8_t v[SP_COUNT];
    const soundlist_t list = sound_list(bank, part);
    uint32_t f = irq_save();
    patch_values_locked(part, v);
    sounds_save(&browse[part], &list, place, v);
    irq_restore(f);
}
static void part_stash(int part) {
    uint8_t v[SP_COUNT];
    uint32_t f = irq_save();
    patch_values_locked(part, v);
    sounds_stash(&browse[part], v);
    irq_restore(f);
}
static void part_load(int part, const uint8_t v[SP_COUNT], const browse_t *b) {
    uint32_t f = irq_save();
    patch_apply_locked(part, v);
    browse[part] = *b;
    irq_restore(f);
}
// own sounds could not be written: parts on one count as changed again, so turning away keeps the sound at 00
static void parts_unsaved(void) {
    int p;
    uint32_t f = irq_save();
    for (p = 0; p < GB_PARTS; p++)
        if (browse[p].at > (p >= 3 ? SOUND_FACTORY_5 : SOUND_FACTORY)) {   // on an own sound
            sounds_changed(&browse[p]);
            state_changed = 1;
        }
    irq_restore(f);
}

#endif
