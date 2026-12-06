// SPDX-License-Identifier: GPL-3.0-or-later
// The parts' sounds are shared with MIDI, which runs in the audio interrupt. On the FM-1 "irq_restore" always turns
// interrupts ON (bsp fm1_flash.h), so a protected step must not call anything that restores inside it.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "gb.h"
#include "../firmware/sounds.h"
#include "../firmware/midi_logic.h"

static int off, restores, applied, applied_unprotected, changed_flag;
static uint32_t irq_save(void) { off = 1; return 0; }
static void irq_restore(uint32_t f) { (void)f; off = 0; restores++; }
static int in_interrupt;
void gb_part_patch(int part, const gb_patch_t *p) {
    (void)part; (void)p; applied++;
    if (!off && !in_interrupt) applied_unprotected++;
}
#define state_changed changed_flag
static int locked_marks;
#define PATCH_LOCKED(part) (locked_marks |= 1 << (part))
#include "../firmware/patches.h"

static soundbank_t own;
static void fresh(void) {
    memset(&own, 0, sizeof own);
    patches_init();
    off = restores = applied = applied_unprotected = changed_flag = in_interrupt = 0;
}
static void one_protected_step(void) { assert(restores == 1 && !off && !applied_unprotected); restores = 0; }

static void turning_save_stash_and_load_are_each_one_protected_step(void) {
    uint8_t v[SP_COUNT];
    fresh();
    assert(part_turn_sound(2, &own, 1) && browse[2].at == 2);
    one_protected_step();
    part_save_sound(2, &own, 3);
    assert(own.user[3].used && browse[2].at == SOUND_FACTORY + 4);
    one_protected_step();
    patch_change(2, SP_CUTOFF, 5);
    one_protected_step();
    part_stash(2);
    assert(browse[2].has_edit && browse[2].edit.v[SP_CUTOFF] == 5);
    one_protected_step();
    patch_values(2, v);
    one_protected_step();
    browse_t b = browse[2];
    v[SP_CUTOFF] = 77;
    part_load(2, v, &b);
    assert(patches[2].cutoff == 77 && !memcmp(&browse[2], &b, sizeof b));
    one_protected_step();
}
// from the audio interrupt: it must not touch the interrupt switch at all
static void a_midi_change_never_switches_interrupts(void) {
    fresh();
    in_interrupt = 1;
    patch_set(2, SP_CUTOFF, 9);
    assert(patches[2].cutoff == 9 && browse[2].changed && changed_flag && restores == 0 && !off);
    changed_flag = 0; browse[2].changed = 0;
    patch_set(2, SP_CUTOFF, 9);                       /* the same value changes nothing */
    assert(!browse[2].changed && !changed_flag);
}
// a SAVE that could not be written must leave the sound recoverable: browsing away keeps it at 00
static void a_failed_write_marks_own_sounds_changed_again(void) {
    fresh();
    part_save_sound(0, &own, 0);
    part_turn_sound(1, &own, 1);
    assert(!browse[0].changed && !browse[1].changed);
    parts_unsaved();
    assert(browse[0].changed);                        /* on own sound U01 */
    assert(!browse[1].changed && !browse[2].changed); /* built-in sounds are not at risk */
}

// sends come and go with the sound; MIDI's controllers do not reach them
static void sends_belong_to_the_sound(void) {
    fresh();
    patch_change(2, SP_SEND_DELAY, 90);
    part_save_sound(2, &own, 0);
    part_turn_sound(2, &own, -1);
    assert(patches[2].send_delay == 0);               /* a built-in sound is dry */
    part_turn_sound(2, &own, 1);
    assert(patches[2].send_delay == 90);
    for (int cc = 0; cc < 128; cc++) {
        const int id = midi_cc_param((uint8_t)cc);
        assert(id != SP_SEND_DELAY && id != SP_SEND_REVERB && id != SP_SEND_CHORUS);
    }
}

// a cleared place: whoever plays it keeps playing, marked changed, and can still browse away and back
static void parts_on_a_cleared_sound_are_marked(void) {
    uint8_t v[SP_COUNT];
    fresh();
    patch_change(0, SP_CUTOFF, 41);
    part_save_sound(0, &own, 4);                      /* parts 0..2 share a list */
    restores = 0;
    assert(part_goto_sound(2, &own, SOUND_FACTORY + 5) && patches[2].cutoff == 41);
    one_protected_step();
    part_save_sound(3, &own, 4);                      /* another list, same place number */
    browse[0].changed = browse[2].changed = browse[3].changed = 0;
    changed_flag = restores = 0;
    sounds_clear(&(soundlist_t){FACTORY, FACTORY_NAME, SOUND_FACTORY, SOUND_USER, own.user}, 4);
    parts_cleared(&own, 0, 4);
    one_protected_step();
    assert(browse[0].changed && browse[2].changed && !browse[1].changed && !browse[3].changed && changed_flag);
    assert(patches[2].cutoff == 41);
    const soundlist_t list = sound_list(&own, 2);
    char name[21];
    sounds_name(&browse[2], &list, name);
    assert(!strncmp(name, "U05 ", 4) && name[strlen(name) - 1] == '*');
    assert(part_turn_sound(2, &own, -1) && part_goto_sound(2, &own, 0));
    patch_values(2, v);
    assert(v[SP_CUTOFF] == 41);
}

static void a_changed_sound_asks_for_its_locks_to_be_laid_over_again(void) {
    uint8_t v[SP_COUNT];
    fresh(); locked_marks = 0;
    patch_set(2, SP_CUTOFF, 33);
    assert(locked_marks == 1 << 2);
    locked_marks = 0; patch_set(2, SP_CUTOFF, 33); assert(!locked_marks);             // unchanged: nothing
    patch_values_locked(1, v); patch_apply_locked(1, v); assert(locked_marks == 1 << 1);
}
int main(void) {
    a_changed_sound_asks_for_its_locks_to_be_laid_over_again();
    parts_on_a_cleared_sound_are_marked();
    sends_belong_to_the_sound();
    turning_save_stash_and_load_are_each_one_protected_step();
    a_midi_change_never_switches_interrupts();
    a_failed_write_marks_own_sounds_changed_again();
    puts("patches: ok");
    return 0;
}
