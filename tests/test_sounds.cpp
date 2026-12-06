// SPDX-License-Identifier: GPL-3.0-or-later
// The parameter table, the built-in sounds and browsing.
#include <assert.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string.h>
#include "gb.h"
#include "../firmware/params.h"
#include "parts.h"
#include "../firmware/sounds.h"

static soundbank_t bank;
static soundlist_t list;
static browse_t b;
static uint8_t v[SP_COUNT];
static void fresh() { memset(&bank, 0, sizeof bank); list = sound_list(&bank, 0); sounds_start(&b); memcpy(v, FACTORY[0], SP_COUNT); }
static int turn(int dir) { return sounds_turn(&b, &list, dir, v); }
static void tweak(int value) { v[SP_CUTOFF] = (uint8_t)value; sounds_changed(&b); }
static const char *name() { static char s[21]; sounds_name(&b, &list, s); return s; }

static void sound_record_is_48_bytes() { static_assert(sizeof(sound_t) == 48, ""); static_assert(sizeof(soundbank_t) == 3072, ""); }
static void table_matches_the_engine() {
    static_assert(sizeof(gb_patch_t) == SP_COUNT * sizeof(int), "one parameter per patch field");
    gb_patch_t p; gb_default_patch(&p);
    const int *f = &p.timbre;
    for (int i = 0; i < SP_COUNT; i++) assert(PARAMS[i].def == f[i] && PARAMS[i].def >= PARAMS[i].min && PARAMS[i].def <= PARAMS[i].max);
}
static void param_apply_steps_and_clamps() {
    assert(param_apply(SP_CUTOFF, 90, 1) == 94 && param_apply(SP_CUTOFF, 126, 3) == 127);
    assert(param_apply(SP_LFO_WAVE, 0, -1) == 0 && param_apply(SP_LFO_WAVE, 0, 2) == 2);
    assert(param_apply(SP_OCTAVE, 3, 5) == 6 && param_apply(SP_BEND, 2, -5) == 1);
}
static void param_text_shows_signed_and_named_values() {
    char s[8];
    param_text(SP_OCTAVE, 3, s); assert(!strcmp(s, "0"));
    param_text(SP_OCTAVE, 5, s); assert(!strcmp(s, "+2"));
    param_text(SP_TUNE, 0, s); assert(!strcmp(s, "-12"));
    param_text(SP_CUTOFF, 127, s); assert(!strcmp(s, "127"));
    param_text(SP_LFO_TARGET, 1, s); assert(!strcmp(s, "CUTOFF"));
    param_text(SP_LFO_WAVE, 0, s); assert(!strcmp(s, "TRI"));
    param_text(SP_MODE, 2, s); assert(!strcmp(s, "HIGH"));
    param_text(SP_MONO, 1, s); assert(!strcmp(s, "MONO"));
}
static void factory_values_are_in_range() {
    for (int n = 0; n < SOUND_FACTORY; n++)
        for (int i = 0; i < SP_COUNT; i++) assert(FACTORY[n][i] >= PARAMS[i].min && FACTORY[n][i] <= PARAMS[i].max);
}
static void factory_names_fit_and_differ() {
    for (int n = 0; n < SOUND_FACTORY; n++) {
        assert(FACTORY_NAME[n][0] && strlen(FACTORY_NAME[n]) <= 11);
        for (int m = 0; m < n; m++) assert(strcmp(FACTORY_NAME[n], FACTORY_NAME[m]));
    }
}
static void factory_one_is_the_default_patch() {
    for (int i = 0; i < SP_COUNT; i++) assert(FACTORY[0][i] == PARAMS[i].def);
    assert(!strcmp(FACTORY_NAME[0], "INIT"));
}
static void every_factory_sound_is_heard_and_bounded() {
    static float out[GB_BLOCK];
    for (int n = 0; n < SOUND_FACTORY; n++) {
        gb_patch_t p; int *f = &p.timbre;
        for (int i = 0; i < SP_COUNT; i++) f[i] = FACTORY[n][i];
        gb_init(); gb_set_patch(&p); gb_voice_on(2, 48, 100);
        float peak = 0.f;
        for (int blk = 0; blk < 1378; blk++) {
            gb_render(out, GB_BLOCK);
            for (int i = 0; i < GB_BLOCK; i++) { assert(std::fabs(out[i]) <= 1.f); peak = std::fabs(out[i]) > peak ? std::fabs(out[i]) : peak; }
        }
        if (peak <= 0.01f) std::printf("quiet: %s %f\n", FACTORY_NAME[n], peak);
        assert(peak > 0.01f);
    }
}
static void turning_loads_the_next_sound() {
    fresh();
    assert(turn(1) && b.at == 2 && !memcmp(v, FACTORY[1], SP_COUNT) && b.base == 1 && !b.changed);
    assert(turn(-1) && b.at == 1);
}
static void ends_do_not_wrap() {
    fresh();
    assert(!turn(-1) && b.at == 1);                       // nothing edited: no 00
    while (turn(1)) {}
    assert(b.at == SOUND_FACTORY);                        // no own sounds
}
static void empty_own_places_are_skipped() {
    fresh();
    bank.user[4] = sound_t(); memcpy(bank.user[4].v, FACTORY[7], SP_STORED); bank.user[4].base = 7; bank.user[4].used = 1;
    while (turn(1)) {}
    assert(b.at == 33 + 4 && !memcmp(v, FACTORY[7], SP_COUNT) && b.base == 7);
    assert(turn(-1) && b.at == SOUND_FACTORY);
}
static void changed_sound_is_kept_at_00() {
    fresh(); turn(1); turn(1); tweak(11);                  // sound 3, changed
    assert(turn(1) && b.at == 4 && v[SP_CUTOFF] == FACTORY[3][SP_CUTOFF]);
    while (turn(-1)) {}
    assert(b.at == 0 && v[SP_CUTOFF] == 11 && b.base == 2);
}
static void changed_first_sound_can_step_back_to_00() {
    fresh(); tweak(12);
    assert(turn(-1) && b.at == 0 && v[SP_CUTOFF] == 12);
}
static void edited_is_kept_until_another_sound_is_changed() {
    fresh(); tweak(13); turn(1); turn(1); turn(1);         // browsing only
    assert(b.has_edit && b.edit.v[SP_CUTOFF] == 13);
    tweak(14); turn(1);
    assert(b.edit.v[SP_CUTOFF] == 14);
}
static void stash_keeps_a_changed_sound_before_a_slot_load() {
    fresh(); tweak(15);
    sounds_stash(&b, v);
    memcpy(v, FACTORY[5], SP_COUNT);                       // the slot replaces the values
    while (turn(-1)) {}
    assert(b.at == 0 && v[SP_CUTOFF] == 15);
    browse_t c; sounds_start(&c); sounds_stash(&c, v);     // unchanged: nothing kept
    assert(!c.has_edit);
}
static void saving_goes_to_the_place_and_clears_changed() {
    fresh(); turn(1); tweak(16);
    sounds_save(&b, &list, 7, v);
    assert(b.at == 33 + 7 && !b.changed && bank.user[7].used && bank.user[7].v[SP_CUTOFF] == 16 && bank.user[7].base == 1);
    sounds_save(&b, &list, 99, v); assert(b.at == 40);     // a place that does not exist: nothing
    sounds_save(&b, &list, -1, v); assert(b.at == 40);
}
static void name_shows_place_base_and_star() {
    fresh(); assert(!strcmp(name(), "01 INIT"));
    tweak(1); assert(!strcmp(name(), "01 INIT *"));
    sounds_save(&b, &list, 4, v); assert(!strcmp(name(), "U05 INIT"));
    turn(-1); assert(!strncmp(name(), "32 ", 3));
    turn(1); tweak(2); sounds_stash(&b, v); while (turn(-1)) {}
    assert(!strcmp(name(), "00 EDITED"));
}

// the loudest 50 ms of each built-in sound: no more than 12 dB between the quietest and the loudest
static void factory_sounds_are_balanced() {
    static float out[GB_BLOCK];
    float lo = 1e9f, hi = 0.f;
    for (int n = 0; n < SOUND_FACTORY; n++) {
        gb_patch_t p; int *f = &p.level - SP_LEVEL;
        for (int i = 0; i < SP_COUNT; i++) f[i] = FACTORY[n][i];
        gb_init(); gb_set_patch(&p); gb_voice_on(2, 55, 100);
        float best = 0.f, sum = 0.f;
        for (int blk = 0, in = 0; blk < 1378; blk++) {
            gb_render(out, GB_BLOCK);
            for (int i = 0; i < GB_BLOCK; i++) sum += out[i] * out[i];
            if (++in == 69) { best = sum > best ? sum : best; sum = 0.f; in = 0; }
        }
        const float rms = std::sqrt(best / (69 * GB_BLOCK));
        if (std::getenv("LEVELS")) std::printf("%d %.5f\n", n, rms);
        lo = rms < lo ? rms : lo; hi = rms > hi ? rms : hi;
    }
    assert(hi < lo * 4.f);
}
// ---- the lists of parts 5 and 6 ----
static void lists_for_the_parts() {
    for (int p = 0; p < 3; p++) {
        const soundlist_t l = sound_list(&bank, p);
        assert(l.nfactory == 32 && l.nuser == 32 && l.user == bank.user && l.factory == FACTORY);
    }
    const soundlist_t w = sound_list(&bank, 3), y = sound_list(&bank, 4);
    assert(w.nfactory == 16 && w.nuser == 16 && w.user == bank.wave);
    assert(y.nfactory == 16 && y.nuser == 16 && y.user == bank.byte);
}
static void browsing_stays_in_its_list() {
    for (int part = 3; part <= 4; part++) {
        memset(&bank, 0, sizeof bank);
        bank.user[0].used = 1;                                  // an own sound of parts 2 to 4
        soundlist_t l = sound_list(&bank, part);
        sounds_start(&b); memcpy(v, l.factory[0], SP_COUNT);
        while (sounds_turn(&b, &l, 1, v)) {}
        assert(b.at == 16 && !memcmp(v, l.factory[15], SP_COUNT));
        char name[21]; sounds_name(&b, &l, name); assert(!strncmp(name, "16 ", 3) && strstr(name, l.names[15]));
    }
}
static void saving_goes_to_the_parts_own_places() {
    memset(&bank, 0, sizeof bank);
    soundlist_t l = sound_list(&bank, 3);
    sounds_start(&b); memcpy(v, l.factory[0], SP_COUNT); v[SP_CUTOFF] = 21; sounds_changed(&b);
    sounds_save(&b, &l, 5, v);
    assert(b.at == 16 + 6 && bank.wave[5].used && bank.wave[5].v[SP_CUTOFF] == 21);
    for (int i = 0; i < 32; i++) assert(!bank.user[i].used);
    for (int i = 0; i < 16; i++) assert(!bank.byte[i].used);
    char name[21]; sounds_name(&b, &l, name); assert(!strcmp(name, "U06 INIT"));
    sounds_save(&b, &l, 16, v);                                 // beyond the list: nothing
    assert(b.at == 22 && !bank.byte[0].used);
}
static void new_factory_values_in_range_names_fit_and_differ() {
    for (int part = 3; part <= 4; part++) {
        const soundlist_t l = sound_list(&bank, part);
        for (int n = 0; n < l.nfactory; n++) {
            assert(l.names[n][0] && strlen(l.names[n]) <= 11);
            for (int m = 0; m < n; m++) assert(strcmp(l.names[n], l.names[m]));
            for (int i = 0; i < SP_COUNT; i++) assert(l.factory[n][i] >= PARAMS[i].min && l.factory[n][i] <= PARAMS[i].max);
        }
        for (int i = 0; i < SP_COUNT; i++) assert(l.factory[0][i] == PARAMS[i].def);
        assert(!strcmp(l.names[0], "INIT"));
    }
}
static void new_factory_sounds_are_heard_bounded_and_balanced() {
    static float out[GB_BLOCK];
    for (int part = 3; part <= 4; part++) {
        const soundlist_t l = sound_list(&bank, part);
        float lo = 1e9f, hi = 0.f;
        for (int n = 0; n < l.nfactory; n++) {
            gb_patch_t p; int *f = &p.timbre;
            for (int i = 0; i < SP_COUNT; i++) f[i] = l.factory[n][i];
            gb_init(); gb_part_patch(part, &p); gb_part_note_on(part, 55, 100);
            float best = 0.f, sum = 0.f;
            for (int blk = 0, in = 0; blk < 2756; blk++) {
                gb_render(out, GB_BLOCK);
                for (int i = 0; i < GB_BLOCK; i++) { assert(std::fabs(out[i]) <= 1.f); sum += out[i] * out[i]; }
                if (++in == 69) { best = sum > best ? sum : best; sum = 0.f; in = 0; }
            }
            const float rms = std::sqrt(best / (69 * GB_BLOCK));
            if (std::getenv("LEVELS")) std::printf("%d %d %.5f\n", part, n, rms);
            lo = rms < lo ? rms : lo; hi = rms > hi ? rms : hi;
        }
        if (!std::getenv("LEVELS")) assert(lo > 0.008f && hi < lo * 4.f);
    }
}
static void a_sound_keeps_its_sends() {
    fresh();
    assert(v[SP_SEND_DELAY] == 0);
    v[SP_SEND_DELAY] = 90; v[SP_SEND_CHORUS] = 12;
    sounds_changed(&b);
    sounds_save(&b, &list, 0, v);
    assert(turn(-1) && !v[SP_SEND_DELAY] && !v[SP_SEND_CHORUS]);          // a built-in sound is dry
    assert(turn(1) && v[SP_SEND_DELAY] == 90 && v[SP_SEND_CHORUS] == 12);
    v[SP_SEND_REVERB] = 44;
    sounds_changed(&b);
    assert(turn(-1));                                                     // the changed one waits at 00
    while (b.at && turn(-1)) {}
    assert(b.at == 0 && v[SP_SEND_REVERB] == 44 && v[SP_SEND_DELAY] == 90);
}
static void goto_loads_and_stashes() {
    fresh(); turn(1); turn(1); tweak(21);                   // position 3, changed
    assert(sounds_goto(&b, &list, 3, v) && b.at == 3 && v[SP_CUTOFF] == FACTORY[2][SP_CUTOFF] && !b.changed);
    assert(sounds_goto(&b, &list, 0, v) && v[SP_CUTOFF] == 21);
    assert(!sounds_goto(&b, &list, SOUND_FACTORY + 5, v) && v[SP_CUTOFF] == 21 && b.at == 0);   // an empty own place
    assert(!sounds_goto(&b, &list, -1, v) && !sounds_goto(&b, &list, 99, v));
    tweak(22);
    assert(sounds_goto(&b, &list, 1, v) && v[SP_CUTOFF] == FACTORY[0][SP_CUTOFF]);            // INIT
    assert(sounds_goto(&b, &list, 0, v) && v[SP_CUTOFF] == 22);
}
static void clear_empties_only_that_place() {
    fresh();
    tweak(31); sounds_save(&b, &list, 3, v); sounds_save(&b, &list, 4, v);
    sounds_clear(&list, 3);
    static const sound_t none = sound_t();
    assert(!memcmp(&bank.user[3], &none, sizeof none) && bank.user[4].used);
    sounds_clear(&list, -1); sounds_clear(&list, 99);
    assert(bank.user[4].used);
}
static void sound_knobs_can_land_on_the_middle() {
    const int ids[3] = {SP_COLOR, SP_CUTOFF, SP_LEVEL};
    for (int id : ids) {
        int v = 127, hit = 0;
        for (int i = 0; i < 40; i++) { v = param_apply(id, v, -1); hit |= v == 64; }
        assert(hit);
    }
    assert(param_apply(SP_OCTAVE, 6, -3) == 3 && param_apply(SP_BEND, 24, -1) == 23);   // others step as before
}
int main() {
    sound_knobs_can_land_on_the_middle();
    goto_loads_and_stashes();
    clear_empties_only_that_place();
    a_sound_keeps_its_sends();
    lists_for_the_parts();
    browsing_stays_in_its_list();
    saving_goes_to_the_parts_own_places();
    new_factory_values_in_range_names_fit_and_differ();
    new_factory_sounds_are_heard_bounded_and_balanced();
    factory_sounds_are_balanced();
    sound_record_is_48_bytes();
    table_matches_the_engine();
    param_apply_steps_and_clamps();
    param_text_shows_signed_and_named_values();
    factory_values_are_in_range();
    factory_names_fit_and_differ();
    factory_one_is_the_default_patch();
    every_factory_sound_is_heard_and_bounded();
    turning_loads_the_next_sound();
    ends_do_not_wrap();
    empty_own_places_are_skipped();
    changed_sound_is_kept_at_00();
    changed_first_sound_can_step_back_to_00();
    edited_is_kept_until_another_sound_is_changed();
    stash_keeps_a_changed_sound_before_a_slot_load();
    saving_goes_to_the_place_and_clears_changed();
    name_shows_place_base_and_star();
    std::puts("sounds: ok");
    return 0;
}
