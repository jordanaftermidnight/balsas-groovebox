// SPDX-License-Identifier: GPL-3.0-or-later
// What the buttons, knobs and keys mean. Buttons, encoders and key indices as found on the unit (docs/panel.md).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/audio_logic.h"
#include "../firmware/panel.h"

static panel_t home(void) { panel_t p = {PG_HOME, 0, 0}; return p; }
static int is(route_t r, int kind, int id) { return r.kind == kind && r.id == id; }

static void page_buttons_open_and_close(void) {
    const int button[3] = {BT_ENV, BT_LFO, BT_FX}, page[3] = {PG_ENV_AMP, PG_LFO, PG_FX};
    for (int i = 0; i < 3; i++) {
        panel_t p = home();
        assert(panel_press(&p, button[i], 0) == PA_DRAW && p.page == page[i]);
        assert(panel_press(&p, button[i], 0) == PA_DRAW && p.page == PG_HOME);
    }
    panel_t p = home();
    panel_press(&p, BT_ENV, 0); panel_press(&p, BT_LFO, 0);
    assert(p.page == PG_LFO);                                   /* straight from one page to another */
    assert(panel_press(&p, BT_SEL, 0) == PA_NONE && p.page == PG_LFO);
}
static void env_has_two_pages_on_select(void) {
    panel_t p = home();
    panel_press(&p, BT_ENV, 0);
    assert(is(panel_route(&p, 0, 0, 0), R_PAGE, 0));
    panel_turn_page(&p, 1); assert(p.page == PG_ENV_FILTER);
    panel_turn_page(&p, 1); assert(p.page == PG_ENV_FILTER);
    panel_press(&p, BT_ENV, 0); assert(p.page == PG_HOME);      /* ENV leaves from page 2 too */
    panel_press(&p, BT_ENV, 0); panel_turn_page(&p, 1); panel_turn_page(&p, -1); assert(p.page == PG_ENV_AMP);
}
static void home_leaves_any_page(void) {
    for (int page = PG_HOME; page <= PG_GLO; page++) {
        panel_t p = {(uint8_t)page, 0, 0};
        panel_home(&p);
        assert(p.page == PG_HOME);
    }
}
static void routes_match_the_spec(void) {
    panel_t p = home();
    const int k_home[4] = {SP_CUTOFF, SP_RESONANCE, SP_TIMBRE, SP_COLOR};
    const int k_amp[4] = {SP_ATTACK, SP_DECAY, SP_SUSTAIN, SP_RELEASE};
    const int k_lfo[4] = {SP_LFO_WAVE, SP_LFO_SPEED, SP_LFO_DEPTH, SP_LFO_TARGET};
    const int k_pitch[4] = {SP_OCTAVE, SP_TUNE, SP_GLIDE, SP_BEND};
    for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_PARAM, k_home[k]));
    assert(is(panel_route(&p, 0, 0, 0), R_PARAM, SP_FENV));
    assert(panel_route(&p, 1, 0, 0).kind == R_SHAPE);
    assert(panel_route(&p, 6, 0, 0).kind == R_SOUND);
    p.page = PG_ENV_AMP;
    for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_PARAM, k_amp[k]));
    p.page = PG_ENV_FILTER;
    assert(is(panel_route(&p, 2, 0, 0), R_PARAM, SP_FENV) && is(panel_route(&p, 3, 0, 0), R_PARAM, SP_FDECAY));
    assert(panel_route(&p, 4, 0, 0).kind == R_NONE && panel_route(&p, 5, 0, 0).kind == R_NONE);
    p.page = PG_LFO;
    for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_PARAM, k_lfo[k]));
    assert(panel_route(&p, 0, 0, 0).kind == R_NONE);
    p.page = PG_FX;
    assert(is(panel_route(&p, 2, 0, 0), R_PARAM, SP_MODE) && is(panel_route(&p, 3, 0, 0), R_PARAM, SP_LEVEL));
    assert(panel_route(&p, 4, 0, 0).kind == R_NONE);
    p.page = PG_PITCH;
    for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_PARAM, k_pitch[k]));
    for (int page = PG_HOME; page < PG_SAVE; page++) { p.page = (uint8_t)page; assert(panel_route(&p, 6, 0, 0).kind == R_SOUND); }
    p.page = PG_SAVE;
    assert(panel_route(&p, 6, 0, 0).kind == R_PLACE && panel_route(&p, 0, 0, 0).kind == R_KIND);
    for (int e = 1; e < 6; e++) assert(panel_route(&p, e, 0, 0).kind == R_NONE);
    assert(panel_route(&p, 6, 1, 0).kind == R_PLACE && panel_route(&p, 0, 1, 0).kind == R_KIND);   /* on the drums too */
    assert(panel_route(&p, 7, 0, 0).kind == R_NONE && panel_route(&p, -1, 0, 0).kind == R_NONE);

    p = home();                                                 /* the drums */
    const int d0[4] = {D_LEVEL, D_TUNE, D_DECAY, D_FILTER}, d1[4] = {D_DRIVE, D_SWEEP, D_CRUNCH, D_SEND};
    for (int k = 0; k < 4; k++) {
        assert(is(panel_route(&p, 2 + k, 1, 0), R_DRUM, d0[k]));
        assert(is(panel_route(&p, 2 + k, 1, 1), R_DRUM, d1[k]));
    }
    assert(panel_route(&p, 6, 1, 0).kind == R_KIT);
    assert(panel_route(&p, 0, 1, 0).kind == R_NONE && panel_route(&p, 1, 1, 0).kind == R_NONE);
}
static void drums_have_no_env_lfo_or_fx(void) {
    panel_t p = home();
    const int b[3] = {BT_ENV, BT_LFO, BT_FX};
    for (int i = 0; i < 3; i++) assert(panel_press(&p, b[i], 1) == PA_NONE && p.page == PG_HOME);
}
static void save_needs_two_presses(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE && p.page == PG_SAVE);
    p.place = 9;
    assert(panel_press(&p, BT_SAVE, 0) == PA_SAVE && p.page == PG_HOME && p.place == 9);
    panel_press(&p, BT_SAVE, 0); panel_turn_place(&p, -100, 32); assert(p.place == 0);
    panel_turn_place(&p, 100, 32); assert(p.place == 31);
    panel_turn_place(&p, 100, 16); assert(p.place == 15);                 /* save places stop at the list's size */
}
static void home_and_page_buttons_cancel_save(void) {
    panel_t p = home();
    panel_press(&p, BT_SAVE, 0); panel_home(&p);
    assert(p.page == PG_HOME && panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE);
    panel_press(&p, BT_ENV, 0); assert(p.page == PG_ENV_AMP);
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE);        /* asks again, does not write */
}
static void save_starts_on_the_own_place_or_the_first_empty(void) {
    browse_t b; soundbank_t bank;
    memset(&bank, 0, sizeof bank);
    const soundlist_t l = sound_list(&bank, 0);
    sounds_start(&b);
    assert(save_place(&b, &l) == 0);
    bank.user[0].used = bank.user[1].used = 1;
    assert(save_place(&b, &l) == 2);
    b.at = SOUND_FACTORY + 1 + 1; assert(save_place(&b, &l) == 1);      /* on U02 */
    b.at = 3;
    for (int i = 0; i < SOUND_USER; i++) bank.user[i].used = 1;
    assert(save_place(&b, &l) == 0);
}
static void edit_keys_follow_the_unit(void) {
    for (int k = 0; k < 27; k++) {
        const int want = k == 1 ? EK_DRUMS : k == 3 ? EK_PART2 : k == 5 ? EK_PART3 : k == 8 ? EK_PART4
                       : k == 10 ? EK_PART5 : k == 13 ? EK_PART6 : k == 15 ? EK_PITCH : k == 20 ? EK_MONO : k == 22 ? EK_POLY : EK_NONE;
        assert(edit_key(k) == want);                            /* GLO (17): free */
    }
    assert(edit_key(-1) == EK_NONE && edit_key(27) == EK_NONE);
}
static void pitch_page_opens_and_closes_on_its_key(void) {
    panel_t p = home();
    panel_pitch(&p, 0); assert(p.page == PG_PITCH);
    panel_pitch(&p, 0); assert(p.page == PG_HOME);
    panel_pitch(&p, 1); assert(p.page == PG_HOME);              /* not on the drums */
}
static void octave_moves_on_release(void) {
    oct_t o = {0, 0, 0};
    assert(!oct_step(&o, 1, 0) && !oct_step(&o, 1, 0) && o.octave == 0);
    assert(oct_step(&o, 0, 0) && o.octave == -1);
    assert(!oct_step(&o, 0, 1) && oct_step(&o, 0, 0) && o.octave == 0);
}
static void octave_stops_at_three(void) {
    oct_t o = {0, 0, 0};
    for (int i = 0; i < 6; i++) { oct_step(&o, 0, 1); oct_step(&o, 0, 0); }
    assert(o.octave == 3);
    oct_step(&o, 0, 1); assert(!oct_step(&o, 0, 0));            /* no change to report */
    for (int i = 0; i < 9; i++) { oct_step(&o, 1, 0); oct_step(&o, 0, 0); }
    assert(o.octave == -3);
}
static void both_buttons_reset_to_zero_and_never_shift_first(void) {
    oct_t o = {0, 0, 0};
    oct_step(&o, 0, 1); oct_step(&o, 0, 0); oct_step(&o, 0, 1); oct_step(&o, 0, 0);
    assert(o.octave == 2);
    assert(!oct_step(&o, 1, 0));                                /* one goes down a frame before the other */
    assert(!oct_step(&o, 1, 1) && o.octave == 2);               /* held for update mode: nothing moves */
    assert(!oct_step(&o, 0, 1));                                /* and comes up a frame before it */
    assert(oct_step(&o, 0, 0) && o.octave == 0);
}
static void key_releases_the_note_it_started_after_octave_change(void) {
    keynotes_t k;
    keynotes_reset(&k);
    assert(key_on(&k, 4, 0) == KEY_BASE_NOTE + 4);
    assert(key_on(&k, 6, 2) == KEY_BASE_NOTE + 6 + 24);
    assert(key_off(&k, 4) == KEY_BASE_NOTE + 4);                /* whatever the octave is now */
    assert(key_off(&k, 6) == KEY_BASE_NOTE + 30);
    assert(key_on(&k, 0, -3) == KEY_BASE_NOTE - 36 && key_on(&k, 26, 3) == KEY_BASE_NOTE + 62);
}
static void key_that_started_nothing_releases_nothing(void) {
    keynotes_t k;
    keynotes_reset(&k);
    assert(key_off(&k, 3) == -1);
    key_on(&k, 3, 0); key_off(&k, 3);
    assert(key_off(&k, 3) == -1 && key_off(&k, -1) == -1 && key_off(&k, 27) == -1);
}

static void glo_opens_and_routes_key_scale_mode(void) {
    for (int drums = 0; drums < 2; drums++) {
        panel_t p = home();
        assert(panel_press(&p, BT_GLO, drums) == PA_DRAW && p.page == PG_GLO);
        for (int k = 0; k < 3; k++) assert(is(panel_route(&p, 2 + k, drums, 0), R_GLOBAL, k));
        assert(panel_route(&p, 5, drums, 0).kind == R_NONE && panel_route(&p, 0, drums, 0).kind == R_NONE);
        assert(panel_route(&p, 6, drums, 0).kind == (drums ? R_KIT : R_SOUND));
        assert(panel_press(&p, BT_GLO, drums) == PA_DRAW && p.page == PG_HOME);
    }
}
static void algorithm_picks_the_shape_on_every_synth_page(void) {
    panel_t p = home();
    for (int page = PG_HOME; page <= PG_PITCH; page++) { p.page = (uint8_t)page; assert(panel_route(&p, 1, 0, 0).kind == R_SHAPE); }
    p.page = PG_SAVE; assert(panel_route(&p, 1, 0, 0).kind == R_NONE);
}
static void save_chooses_sound_or_set(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE && p.set == 0);
    assert(panel_turn_kind(&p, 1, 0) && p.set == 1);
    assert(!panel_turn_kind(&p, 1, 0));
    assert(panel_turn_kind(&p, -1, 0) && p.set == 0);
    panel_turn_kind(&p, 1, 0); p.place = 5;
    assert(panel_press(&p, BT_SAVE, 0) == PA_SAVE && p.set == 1 && p.place == 5 && p.page == PG_HOME);
}
static void drums_save_offers_only_set(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SAVE, 1) == PA_OPEN_SAVE && p.set == 1);
    assert(!panel_turn_kind(&p, -1, 1) && p.set == 1);
    panel_home(&p);
    assert(p.page == PG_HOME && panel_press(&p, BT_SAVE, 1) == PA_OPEN_SAVE);   /* cancelled, nothing written */
}
int main(void) {
    glo_opens_and_routes_key_scale_mode();
    algorithm_picks_the_shape_on_every_synth_page();
    save_chooses_sound_or_set();
    drums_save_offers_only_set();
    page_buttons_open_and_close();
    env_has_two_pages_on_select();
    home_leaves_any_page();
    routes_match_the_spec();
    drums_have_no_env_lfo_or_fx();
    save_needs_two_presses();
    home_and_page_buttons_cancel_save();
    save_starts_on_the_own_place_or_the_first_empty();
    edit_keys_follow_the_unit();
    pitch_page_opens_and_closes_on_its_key();
    octave_moves_on_release();
    octave_stops_at_three();
    both_buttons_reset_to_zero_and_never_shift_first();
    key_releases_the_note_it_started_after_octave_change();
    key_that_started_nothing_releases_nothing();
    puts("panel: ok");
    return 0;
}
