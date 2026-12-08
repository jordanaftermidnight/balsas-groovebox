// SPDX-License-Identifier: GPL-3.0-or-later
// What the buttons, knobs and keys mean. Buttons, encoders and key indices as found on the unit (docs/panel.md).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/audio_logic.h"
#include "../firmware/stepdetail.h"
#include "../firmware/panel.h"

static panel_t home(void) { panel_t p = {PG_HOME, 0, 0, 0}; return p; }
static int is(route_t r, int kind, int id) { return r.kind == kind && r.id == id; }

static void page_buttons_open_and_close(void) {
    const int button[3] = {BT_ENV, BT_LFO, BT_SEL}, page[3] = {PG_ENV_AMP, PG_LFO, PG_FILTER};
    for (int i = 0; i < 3; i++) {
        panel_t p = home();
        assert(panel_press(&p, button[i], 0) == PA_DRAW && p.page == page[i]);
        assert(panel_press(&p, button[i], 0) == PA_DRAW && p.page == PG_HOME);
    }
    panel_t p = home();
    panel_press(&p, BT_ENV, 0); panel_press(&p, BT_LFO, 0);
    assert(p.page == PG_LFO);                                   /* straight from one page to another */
    assert(panel_press(&p, 10 /* ARP */, 0) == PA_DRAW && p.page == PG_ARP_1);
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
    p.page = PG_FILTER;
    assert(is(panel_route(&p, 2, 0, 0), R_PARAM, SP_MODE) && is(panel_route(&p, 3, 0, 0), R_PARAM, SP_LEVEL));
    assert(panel_route(&p, 4, 0, 0).kind == R_NONE);
    p.page = PG_PITCH;
    for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_PARAM, k_pitch[k]));
    for (int page = PG_HOME; page < PG_SAVE; page++) { p.page = (uint8_t)page; assert(panel_route(&p, 6, 0, 0).kind == R_SOUND); }
    p.page = PG_SAVE;
    assert(panel_route(&p, 6, 0, 0).kind == R_PLACE && panel_route(&p, 0, 0, 0).kind == R_KIND);
    assert(panel_route(&p, 1, 0, 0).kind == R_ACTION);
    for (int e = 2; e < 6; e++) assert(panel_route(&p, e, 0, 0).kind == R_NONE);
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
static void drums_have_no_env_lfo_or_filter_page(void) {
    panel_t p = home();
    const int b[3] = {BT_ENV, BT_LFO, BT_SEL};
    for (int i = 0; i < 3; i++) assert(panel_press(&p, b[i], 1) == PA_NONE && p.page == PG_HOME);
}
static void save_needs_two_presses(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE && p.page == PG_SAVE);
    p.place = 9;
    assert(panel_press(&p, BT_SAVE, 0) == PA_DO && p.page == PG_HOME && p.place == 9);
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

static void glo_opens_and_routes_key_scale_mode(void) {
    for (int drums = 0; drums < 2; drums++) {
        panel_t p = home();
        assert(panel_press(&p, BT_GLO, drums) == PA_DRAW && p.page == PG_GLO);
        for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, drums, 0), R_GLOBAL, k));
        assert(is(panel_route(&p, 0, drums, 0), R_GLOBAL, GL_WAIT) && panel_route(&p, 1, drums, 0).kind == R_NONE);
        assert(panel_route(&p, 6, drums, 0).kind == (drums ? R_KIT : R_SOUND));
        assert(panel_press(&p, BT_GLO, drums) == PA_DRAW && p.page == PG_HOME);
    }
}
static void algorithm_picks_the_shape_on_every_synth_page(void) {
    panel_t p = home();
    for (int page = PG_HOME; page <= PG_CHORUS; page++) { p.page = (uint8_t)page; assert(panel_route(&p, 1, 0, 0).kind == R_SHAPE); }
    p.page = PG_SAVE; assert(panel_route(&p, 1, 0, 0).kind == R_ACTION);
}
static void save_chooses_sound_or_set(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE && p.what == WHAT_SOUND);
    assert(panel_turn_kind(&p, 1, 0) && p.what == WHAT_SET);
    assert(panel_turn_kind(&p, 1, 0) && p.what == WHAT_PATTERN);       // the pattern bank is the third kind
    assert(panel_turn_kind(&p, -1, 0) && p.what == WHAT_SET);
    assert(panel_turn_kind(&p, -1, 0) && p.what == WHAT_SOUND);
    panel_turn_kind(&p, 1, 0); p.place = 5;
    assert(panel_press(&p, BT_SAVE, 0) == PA_DO && p.what == WHAT_SET && p.place == 5 && p.page == PG_HOME);
}
static void drums_sound_offers_only_init(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SAVE, 1) == PA_OPEN_SAVE && p.what == WHAT_SET && p.action == AC_SAVE);
    assert(panel_turn_kind(&p, -1, 1) && p.what == WHAT_SOUND && p.action == AC_INIT);
    assert(!panel_turn_action(&p, -1, 1) && !panel_turn_action(&p, 1, 1) && p.action == AC_INIT);
    assert(panel_turn_kind(&p, 1, 1) && p.what == WHAT_SET && p.action == AC_SAVE);
    assert(panel_turn_action(&p, 1, 1) && p.action == AC_LOAD);
    panel_home(&p);
    assert(p.page == PG_HOME && panel_press(&p, BT_SAVE, 1) == PA_OPEN_SAVE && p.action == AC_SAVE);   /* cancelled */
}
static void algorithm_walks_the_actions(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE && p.action == AC_SAVE);
    assert(!panel_turn_action(&p, -1, 0));
    const int want[3] = {AC_LOAD, AC_CLEAR, AC_INIT};
    for (int i = 0; i < 3; i++) assert(panel_turn_action(&p, 1, 0) && p.action == want[i]);
    assert(!panel_turn_action(&p, 1, 0) && p.action == AC_INIT);
    assert(panel_turn_kind(&p, 1, 0) && p.action == AC_INIT);                  /* kept across SOUND / SET */
    assert(panel_press(&p, BT_SAVE, 0) == PA_DO && p.action == AC_INIT && p.page == PG_HOME);
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE && p.action == AC_SAVE);   /* always opens on SAVE */
}
static void glo_sel_and_env_undo_and_redo(void) {
    for (int drums = 0; drums < 2; drums++) {
        panel_t p = home();
        panel_press(&p, BT_GLO, drums);
        assert(panel_press(&p, BT_SEL, drums) == PA_UNDO && p.page == PG_GLO);
        assert(panel_press(&p, BT_ENV, drums) == PA_REDO && p.page == PG_GLO);
        assert(panel_press(&p, BT_GLO, drums) == PA_DRAW && p.page == PG_HOME);
    }
    panel_t p = home();
    assert(panel_press(&p, BT_ENV, 0) == PA_DRAW && p.page == PG_ENV_AMP);
}

// however long HOME is held, and whatever it loads, an open SAVE is gone: the next SAVE press asks again
static void holding_home_closes_save(void) {
    panel_t p = home();
    panel_press(&p, BT_SAVE, 0); panel_turn_kind(&p, 1, 0); p.place = 2;
    assert(panel_home_held(&p) == 1 && p.page == PG_HOME);
    assert(panel_home_held(&p) == 0);                          /* still held: nothing more */
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE);       /* asks, does not write */
    for (int page = PG_HOME; page <= PG_GLO; page++) {
        if (page == PG_SAVE) continue;
        panel_t q = {(uint8_t)page, 0, 0, 0};
        assert(!panel_home_held(&q) && q.page == page);        /* other pages stay: HOME held is the set view */
    }
}
static void sel_opens_the_filter_page(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_SEL, 0) == PA_DRAW && p.page == PG_FILTER);
    assert(panel_route(&p, 0, 0, 0).kind == R_NONE);             /* SELECT does nothing there */
    panel_turn_page(&p, 1); assert(p.page == PG_FILTER);
    assert(panel_press(&p, BT_SEL, 0) == PA_DRAW && p.page == PG_HOME);
    assert(panel_press(&p, BT_SEL, 1) == PA_NONE && p.page == PG_HOME);      /* the drums' second layer */
}
static void fx_opens_the_sends_and_select_walks_the_pages(void) {
    for (int drums = 0; drums < 2; drums++) {
        panel_t p = home();
        assert(panel_press(&p, BT_FX, drums) == PA_DRAW && p.page == PG_SENDS);
        assert(is(panel_route(&p, 0, drums, 0), R_PAGE, 0));
        panel_turn_page(&p, -1); assert(p.page == PG_SENDS);
        const int pages[3] = {PG_DELAY, PG_REVERB, PG_CHORUS};
        for (int i = 0; i < 3; i++) { panel_turn_page(&p, 1); assert(p.page == pages[i]); }
        panel_turn_page(&p, 1); assert(p.page == PG_CHORUS);
        assert(panel_press(&p, BT_FX, drums) == PA_DRAW && p.page == PG_HOME);     /* from any of them */
        panel_press(&p, BT_FX, drums); panel_turn_page(&p, 1); panel_home(&p);
        assert(panel_press(&p, BT_FX, drums) == PA_DRAW && p.page == PG_SENDS);    /* always page 1 */
    }
}
static void fx_knobs(void) {
    const int fx[3][4] = {{FX_TIME, FX_FEEDBACK, FX_TONE, FX_DELAY_LEVEL},
                          {FX_SIZE, FX_DAMP, FX_FROM_DELAY, FX_REVERB_LEVEL},
                          {FX_SPEED, FX_DEPTH, -1, FX_CHORUS_LEVEL}};
    const int page[3] = {PG_DELAY, PG_REVERB, PG_CHORUS};
    panel_t p = home();
    for (int drums = 0; drums < 2; drums++)
        for (int sel = 0; sel < 2; sel++)
            for (int n = 0; n < 3; n++) {
                p.page = (uint8_t)page[n];
                for (int k = 0; k < 4; k++) {
                    const route_t r = panel_route(&p, 2 + k, drums, sel);
                    assert(fx[n][k] < 0 ? r.kind == R_NONE : is(r, R_FX, fx[n][k]));
                }
                assert(panel_route(&p, 6, drums, 0).kind == (drums ? R_KIT : R_SOUND));
                assert(panel_route(&p, 1, drums, 0).kind == (drums ? R_NONE : R_SHAPE));
            }
    p.page = PG_SENDS;
    const int send[3] = {SP_SEND_DELAY, SP_SEND_REVERB, SP_SEND_CHORUS};
    for (int k = 0; k < 3; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_PARAM, send[k]));
    assert(panel_route(&p, 5, 0, 0).kind == R_NONE);
    assert(panel_route(&p, 2, 1, 0).kind == R_NONE && is(panel_route(&p, 3, 1, 0), R_FX, FX_DRUM_REVERB)
           && is(panel_route(&p, 4, 1, 0), R_FX, FX_DRUM_CHORUS) && panel_route(&p, 5, 1, 0).kind == R_NONE);
    p.page = PG_HOME;
    assert(is(panel_route(&p, 5, 1, 1), R_DRUM, D_SEND));
}

// INIT has no place: PRESETS does nothing there, and the place offered stays for the other actions
static void presets_rests_on_init(void) {
    panel_t p = home();
    panel_press(&p, BT_SAVE, 0);
    assert(panel_route(&p, 6, 0, 0).kind == R_PLACE);
    p.action = AC_INIT;
    assert(panel_route(&p, 6, 0, 0).kind == R_NONE && panel_route(&p, 6, 1, 0).kind == R_NONE);
    assert(panel_route(&p, 1, 0, 0).kind == R_ACTION && panel_route(&p, 0, 0, 0).kind == R_KIND);
}

static void seq_opens_and_closes_its_page(void) {
    for (int drums = 0; drums < 2; drums++) {
        panel_t p = home();
        assert(panel_press(&p, BT_SEQ, drums) == PA_DRAW && p.page == PG_SEQ);
        assert(panel_press(&p, BT_SEQ, drums) == PA_DRAW && p.page == PG_HOME);
        panel_press(&p, BT_SEQ, drums); panel_home(&p); assert(p.page == PG_HOME);
        panel_press(&p, BT_SEQ, drums);
        assert(panel_press(&p, BT_GLO, drums) == PA_DRAW && p.page == PG_GLO);          /* straight to another page */
    }
    panel_t p = home();
    panel_press(&p, BT_SEQ, 0);
    assert(panel_press(&p, BT_ENV, 0) == PA_DRAW && p.page == PG_ENV_AMP);
    panel_press(&p, BT_SEQ, 0);
    assert(panel_press(&p, BT_SAVE, 0) == PA_OPEN_SAVE && p.page == PG_SAVE);
}
static void play_press_is_play_on_any_page_and_changes_none(void) {
    for (int drums = 0; drums < 2; drums++)
        for (int page = PG_HOME; page <= PG_SEQ; page++) {
            panel_t p = {(uint8_t)page, 3, 1, 2};
            assert(panel_press(&p, BT_PLAY, drums) == PA_PLAY && p.page == page && p.place == 3 && p.what == 1 && p.action == 2);
        }
}
/* the step view: SELECT turns the page, OCT keeps its job as the octave */
static void seq_page_knobs(void) {
    panel_t p = home();
    panel_press(&p, BT_SEQ, 0);
    for (int drums = 0; drums < 2; drums++) {
        assert(is(panel_route(&p, 2, drums, 0), R_SEQ, SQK_LENGTH) && is(panel_route(&p, 3, drums, 0), R_SEQ, SQK_SWING));
        assert(is(panel_route(&p, 4, drums, 0), R_RECMODE, 0) && is(panel_route(&p, 5, drums, 0), R_SYNC, 0));
        assert(is(panel_route(&p, 0, drums, 0), R_SEQPAGE, 0) && is(panel_route(&p, 1, drums, 0), R_SEQRAND, 0));   /* SELECT turns the step page */
        assert(is(panel_route(&p, 6, drums, 0), R_COUNTIN, 0));                  /* PRESETS: the count-in */
    }
}
static void song_page_knobs(void) {
    panel_t p = home();
    p.page = PG_SONG;
    for (int drums = 0; drums < 2; drums++) {
        assert(is(panel_route(&p, EN_SELECT, drums, 0), R_SONGCUR, 0) && is(panel_route(&p, 2, drums, 0), R_SONGPAT, 0));
        assert(is(panel_route(&p, 3, drums, 0), R_SONGREP, 0) && is(panel_route(&p, 4, drums, 0), R_SONGINS, 0));
        assert(is(panel_route(&p, 5, drums, 0), R_SONGON, 0) && panel_route(&p, EN_ALGORITHM, drums, 0).kind == R_NONE);
        assert(panel_route(&p, 6, drums, 0).kind == R_NONE);
    }
}
static void seq_knobs_with_a_step_held(void) {
    panel_t p = home();
    panel_press(&p, BT_SEQ, 0);
    assert(is(panel_route(&p, 4, 0, 0), R_RECMODE, 0) && is(panel_route(&p, 5, 0, 0), R_SYNC, 0));
    assert(p.back == PG_HOME);
    p.held = 1;
    const int8_t home_k[4] = {SP_CUTOFF, SP_RESONANCE, SP_TIMBRE, SP_COLOR};
    for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_LOCK, home_k[k]));
    assert(is(panel_route(&p, 1, 0, 0), R_STEP, SD_VELOCITY) && is(panel_route(&p, 0, 0, 0), R_STEP, SD_LENGTH));
    assert(is(panel_route(&p, 6, 0, 0), R_STEP, SD_CHANCE));
    assert(is(panel_route(&p, 1, 0, 1), R_STEP, SD_RATCHET) && is(panel_route(&p, 0, 0, 1), R_STEP, SD_NUDGE));
    assert(panel_route(&p, 6, 0, 1).kind == R_NONE);
    p = home(); panel_press(&p, BT_ENV, 0); panel_press(&p, BT_SEQ, 0); p.held = 1;      /* back: the amp envelope */
    assert(p.back == PG_ENV_AMP && is(panel_route(&p, 2, 0, 0), R_LOCK, SP_ATTACK) && is(panel_route(&p, 5, 0, 0), R_LOCK, SP_RELEASE));
    p = home(); panel_press(&p, BT_ENV, 0); panel_turn_page(&p, 1); panel_press(&p, BT_SEQ, 0); p.held = 1;
    assert(is(panel_route(&p, 2, 0, 0), R_LOCK, SP_FENV) && panel_route(&p, 4, 0, 0).kind == R_NONE);   /* unmapped knob */
    p = home(); panel_press(&p, BT_GLO, 0); panel_press(&p, BT_SEQ, 0); p.held = 1;      /* back from GLO: HOME's layer */
    assert(p.back == PG_HOME && is(panel_route(&p, 2, 0, 0), R_LOCK, SP_CUTOFF));
    p = home(); panel_press(&p, BT_SAVE, 0); panel_press(&p, BT_SEQ, 0);
    assert(p.back == PG_HOME);
    p = home(); panel_press(&p, BT_FX, 0); panel_press(&p, BT_SEQ, 0);
    assert(p.back == PG_SENDS);                                                           /* the sends are lockable */
    p.held = 1; assert(is(panel_route(&p, 2, 0, 0), R_LOCK, SP_SEND_DELAY));
}
static void drums_lock_ids_follow_sel(void) {
    panel_t p = home();
    panel_press(&p, BT_SEQ, 1); p.held = 1;
    const int d0[4] = {D_LEVEL, D_TUNE, D_DECAY, D_FILTER}, d1[4] = {D_DRIVE, D_SWEEP, D_CRUNCH, D_SEND};
    for (int k = 0; k < 4; k++) { assert(is(panel_route(&p, 2 + k, 1, 0), R_LOCK, d0[k])); assert(is(panel_route(&p, 2 + k, 1, 1), R_LOCK, d1[k])); }
    assert(is(panel_route(&p, 1, 1, 0), R_STEP, SD_VELOCITY));
    p.held = 0; assert(is(panel_route(&p, 2, 1, 0), R_SEQ, SQK_LENGTH));
}
static void rec_press_is_pa_rec_on_every_page(void) {
    for (int drums = 0; drums < 2; drums++)
        for (int page = PG_HOME; page <= PG_SEQ; page++) {
            panel_t p = {(uint8_t)page, 3, 1, 2, 0, 0};
            assert(panel_press(&p, BT_REC, drums) == PA_REC && p.page == page && p.place == 3 && p.what == 1 && p.action == 2);
        }
}
static void arp_is_rest_only_in_step_record(void) {
    for (int drums = 0; drums < 2; drums++) {
        panel_t p = home();
        assert(panel_press(&p, BT_ARP, drums) == (drums ? PA_NONE : PA_DRAW));
        p = home(); p.rec_step = 1;
        assert(panel_press(&p, BT_ARP, drums) == PA_REST && p.page == PG_HOME);
    }
}
static void select_walks_sound_set_pattern_and_back(void) {
    panel_t p = home();
    panel_press(&p, BT_SAVE, 0);
    assert(p.what == WHAT_SOUND);
    assert(panel_turn_kind(&p, 1, 0) && p.what == WHAT_SET);
    assert(panel_turn_kind(&p, 1, 0) && p.what == WHAT_PATTERN);
    assert(!panel_turn_kind(&p, 1, 0) && p.what == WHAT_PATTERN);   // no further
    assert(panel_turn_kind(&p, -1, 0) && p.what == WHAT_SET);
    assert(panel_turn_kind(&p, -1, 0) && p.what == WHAT_SOUND);
    assert(!panel_turn_kind(&p, -1, 0));
    panel_turn_kind(&p, 1, 0); panel_turn_kind(&p, 1, 0);
    assert(is(panel_route(&p, 6, 0, 0), R_PLACE, 0));              // PRESETS picks the place
    p.action = AC_INIT; assert(panel_route(&p, 6, 0, 0).kind == R_NONE);
    panel_press(&p, BT_SAVE, 0); assert(p.page == PG_HOME);
    panel_press(&p, BT_SAVE, 0); assert(p.what == WHAT_SOUND && p.action == AC_SAVE);    // always opens on a sound
}
static void drums_pattern_offers_all_actions(void) {
    panel_t p = home();
    panel_press(&p, BT_SAVE, 1);
    assert(p.what == WHAT_SET);                                  // drums open on SET: they have no sound of their own
    assert(panel_turn_kind(&p, 1, 1) && p.what == WHAT_PATTERN && p.action == AC_SAVE);
    assert(panel_turn_action(&p, 1, 1) && p.action == AC_LOAD && panel_turn_action(&p, 1, 1) && panel_turn_action(&p, 1, 1) && p.action == AC_INIT);
    assert(panel_turn_kind(&p, -1, 1) && p.what == WHAT_SET);
    assert(panel_turn_kind(&p, -1, 1) && p.what == WHAT_SOUND && p.action == AC_INIT);          // SOUND on the drums: INIT only
    assert(!panel_turn_action(&p, -1, 1));
}
static void arp_opens_and_leaves_on_every_synth_part_not_the_drums(void) {
    panel_t p = home();
    assert(panel_press(&p, BT_ARP, 0) == PA_DRAW && p.page == PG_ARP_1);
    assert(panel_press(&p, BT_ARP, 0) == PA_DRAW && p.page == PG_HOME);
    panel_press(&p, BT_ARP, 0); panel_home(&p); assert(p.page == PG_HOME);
    p = home(); assert(panel_press(&p, BT_ARP, 1) == PA_NONE && p.page == PG_HOME);                 /* the drums have no arp */
    p = home(); p.rec_step = 1; assert(panel_press(&p, BT_ARP, 0) == PA_REST && p.page == PG_HOME);  /* the rest wins in step record */
    p = home(); panel_press(&p, BT_ARP, 0); assert(panel_press(&p, BT_ENV, 0) == PA_DRAW && p.page == PG_ENV_AMP);   /* straight to another page */
    p = home(); panel_press(&p, BT_ARP, 0); p.page = PG_ARP_3; assert(panel_press(&p, BT_ARP, 0) == PA_DRAW && p.page == PG_HOME);
    assert(panel_arp_page(PG_ARP_1) && panel_arp_page(PG_ARP_2) && panel_arp_page(PG_ARP_3) && !panel_arp_page(PG_SEQ) && !panel_arp_page(PG_HOME));
}
static void select_turns_the_three_arp_pages(void) {
    panel_t p = home();
    panel_press(&p, BT_ARP, 0);
    assert(is(panel_route(&p, 0, 0, 0), R_PAGE, 0));
    panel_turn_page(&p, 1); assert(p.page == PG_ARP_2);
    panel_turn_page(&p, 1); assert(p.page == PG_ARP_3);
    panel_turn_page(&p, 1); assert(p.page == PG_ARP_3);
    panel_turn_page(&p, -1); panel_turn_page(&p, -1); assert(p.page == PG_ARP_1);
    panel_turn_page(&p, -1); assert(p.page == PG_ARP_1);
}
static void arp_knobs_route_to_the_nine_settings(void) {
    panel_t p = home();
    panel_press(&p, BT_ARP, 0);
    for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_ARP, k));
    p.page = PG_ARP_2; for (int k = 0; k < 4; k++) assert(is(panel_route(&p, 2 + k, 0, 0), R_ARP, 4 + k));
    p.page = PG_ARP_3; assert(is(panel_route(&p, 2, 0, 0), R_ARP, 8));
    for (int k = 1; k < 4; k++) assert(panel_route(&p, 2 + k, 0, 0).kind == R_NONE);
    assert(panel_route(&p, 6, 0, 0).kind == R_SOUND && panel_route(&p, 1, 0, 0).kind == R_SHAPE);
}
int main(void) {
    arp_opens_and_leaves_on_every_synth_part_not_the_drums();
    select_turns_the_three_arp_pages();
    arp_knobs_route_to_the_nine_settings();
    select_walks_sound_set_pattern_and_back();
    drums_pattern_offers_all_actions();
    rec_press_is_pa_rec_on_every_page();
    arp_is_rest_only_in_step_record();
    seq_knobs_with_a_step_held();
    drums_lock_ids_follow_sel();
    seq_opens_and_closes_its_page();
    play_press_is_play_on_any_page_and_changes_none();
    seq_page_knobs();
    song_page_knobs();
    presets_rests_on_init();
    sel_opens_the_filter_page();
    fx_opens_the_sends_and_select_walks_the_pages();
    fx_knobs();
    holding_home_closes_save();
    glo_opens_and_routes_key_scale_mode();
    algorithm_picks_the_shape_on_every_synth_page();
    save_chooses_sound_or_set();
    drums_sound_offers_only_init();
    algorithm_walks_the_actions();
    glo_sel_and_env_undo_and_redo();
    page_buttons_open_and_close();
    env_has_two_pages_on_select();
    home_leaves_any_page();
    routes_match_the_spec();
    drums_have_no_env_lfo_or_filter_page();
    save_needs_two_presses();
    home_and_page_buttons_cancel_save();
    save_starts_on_the_own_place_or_the_first_empty();
    edit_keys_follow_the_unit();
    pitch_page_opens_and_closes_on_its_key();
    octave_moves_on_release();
    octave_stops_at_three();
    both_buttons_reset_to_zero_and_never_shift_first();
    puts("panel: ok");
    return 0;
}
