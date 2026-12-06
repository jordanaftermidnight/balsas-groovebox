// SPDX-License-Identifier: GPL-3.0-or-later
// Which lights are on. LED ids as the board code has them: 0..13 the buttons, 14..40 the keys from the lowest F.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/audio_logic.h"
#include "../firmware/scale.h"
#include "../firmware/panel.h"
#include "../firmware/leds.h"

static led_in_t in;
static leds_t out;
static void fresh(void) { memset(&in, 0, sizeof in); in.part_place = 3; in.page = PG_HOME; }
static void run(void) { leds_work(&in, &out); }
static int lit(int id) { return (int)((out.lit >> id) & 1u); }
static int glow(int id) { return (int)((out.glow >> id) & 1u); }
static int dark(int id) { return !lit(id) && !glow(id); }
#define KEY(n) (14 + (n))
static int black(int n) { int s = n % 12; return s == 1 || s == 3 || s == 5 || s == 8 || s == 10; }

static void resting_white_keys_and_buttons_glow_black_keys_dark(void) {
    fresh(); run();
    for (int n = 0; n < 27; n++) assert(black(n) ? dark(KEY(n)) : glow(KEY(n)) && !lit(KEY(n)));
    for (int b = 0; b < 14; b++) assert(b == 12 ? dark(b) : glow(b) && !lit(b));
    assert(glow(LED_PLAY_GREEN) && !lit(LED_PLAY_GREEN));
}
// PLAY/STOP has two lights: it rests and answers in green; its red one is kept for the sequencer
static void play_is_green(void) {
    fresh(); run(); assert(glow(LED_PLAY_GREEN) && dark(12));
    in.buttons = 1u << 12; run(); assert(lit(LED_PLAY_GREEN) && dark(12));
    assert(glow(13) && !lit(13));                              /* REC stays as it was */
}
static void anything_held_is_lit(void) {
    fresh(); in.keys = (1u << 0) | (1u << 1); in.buttons = 1u << BT_HOME; run();
    assert(lit(KEY(0)) && lit(KEY(1)) && lit(BT_HOME));          /* a black key: only while held */
    assert(dark(KEY(3)) && !lit(KEY(2)));
}
static void edit_shows_the_functions_and_the_current_part(void) {
    const int part_key[6] = {1, 3, 5, 8, 10, 13};
    for (int place = 0; place < 6; place++) {
        fresh(); in.buttons = 1u << BT_EDIT; in.part_place = place; run();
        for (int i = 0; i < 6; i++)
            assert(i == place ? lit(KEY(part_key[i])) : glow(KEY(part_key[i])) && !lit(KEY(part_key[i])));
        assert(glow(KEY(15)) && glow(KEY(20)));                   /* PIT, MONO */
        assert(place == 3 ? lit(KEY(22)) : glow(KEY(22)));        /* POLY: lit while part 4 is poly */
        assert(dark(KEY(17)));                                    /* GLO: nothing yet */
        assert(lit(BT_EDIT));
    }
}
static void voice_mode_is_lit_on_part_4_under_edit(void) {
    fresh(); in.buttons = 1u << BT_EDIT; in.mono = 1; run();
    assert(lit(KEY(20)) && !lit(KEY(22)));
    in.mono = 0; run(); assert(lit(KEY(22)) && !lit(KEY(20)));
    in.part_place = 1; run(); assert(!lit(KEY(20)) && !lit(KEY(22)));
}
static void the_open_page_lights_its_button(void) {
    const int page[5] = {PG_ENV_AMP, PG_ENV_FILTER, PG_LFO, PG_SENDS, PG_SAVE};
    const int button[5] = {BT_ENV, BT_ENV, BT_LFO, BT_FX, BT_SAVE};
    for (int i = 0; i < 5; i++) {
        fresh(); in.page = page[i]; run();
        for (int b = 0; b < 14; b++) assert(lit(b) == (b == button[i]));
        assert(!lit(LED_PLAY_GREEN));
    }
    fresh(); in.page = PG_PITCH; in.buttons = 1u << BT_EDIT; run(); assert(lit(KEY(15)));
}
static void a_shifted_octave_lights_its_side(void) {
    fresh(); in.octave = 2; run(); assert(lit(BT_OCT_UP) && !lit(BT_OCT_DOWN));
    in.octave = -1; run(); assert(lit(BT_OCT_DOWN) && !lit(BT_OCT_UP));
}

// HOME held: the eight keys show which sets hold something; the current one blinks; the other keys are dark
static void set_lights_while_home_is_held(void) {
    const int white[8] = {0, 2, 4, 6, 7, 9, 11, 12};
    for (int blink = 0; blink < 2; blink++) {
        fresh(); in.home = 1; in.buttons = 1u << BT_HOME; in.sets = 0x05; in.current = 3; in.blink = blink; run();
        assert(lit(KEY(white[0])) && dark(KEY(white[1])) && (blink ? lit(KEY(white[2])) : dark(KEY(white[2]))));
        for (int i = 3; i < 8; i++) assert(dark(KEY(white[i])));
        for (int n = 13; n < 27; n++) assert(dark(KEY(n)));
        assert(dark(KEY(1)) && lit(BT_HOME));
    }
}
static void scale_lights_root_brighter(void) {
    fresh(); in.scaling.key = 0; in.scaling.scale = 2; in.scaling.mode = SCALE_SNAP; run();       /* C minor */
    for (int n = 0; n < 27; n++) {
        const int note = 53 + n, in_scale = scale_has(&in.scaling, note);
        if (note % 12 == 0) assert(lit(KEY(n)));
        else if (in_scale) assert(glow(KEY(n)) && !lit(KEY(n)));
        else assert(dark(KEY(n)));
    }
    in.scaling.mode = SCALE_FOLD; run();
    for (int n = 0; n < 27; n++) {
        if (black(n)) assert(dark(KEY(n)));
        else if (scale_key(&in.scaling, n, 0) % 12 == 0) assert(lit(KEY(n)));
        else assert(glow(KEY(n)) && !lit(KEY(n)));
    }
}
static void effect_and_filter_pages_light_their_buttons(void) {
    for (int page = PG_SENDS; page <= PG_CHORUS; page++) { fresh(); in.page = page; run(); assert(lit(BT_FX) && !lit(BT_SEL)); }
    fresh(); in.page = PG_FILTER; run(); assert(lit(BT_SEL) && !lit(BT_FX));
}
static void step_view_shows_the_steps(void) {
    const int white[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    const int blk[10] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22};
    fresh(); in.seq = 1; in.steps = 0x8005; in.valid = 0xFFFF; in.playhead = -1; run();
    for (int i = 0; i < 16; i++) assert((in.steps >> i & 1) ? lit(KEY(white[i])) : (glow(KEY(white[i])) && !lit(KEY(white[i]))));
    for (int i = 0; i < 10; i++) assert(dark(KEY(blk[i])));
    in.playhead = 2; in.blink = 0; run();                                          /* the playing step: the opposite of its state */
    assert(!lit(KEY(white[2])) && glow(KEY(white[2])) && !lit(KEY(white[3])));
    in.blink = 1; run();                                                            /* whatever the blink phase */
    assert(!lit(KEY(white[2])) && glow(KEY(white[2])));
    in.playhead = 3; run();
    assert(lit(KEY(white[3])) && lit(KEY(white[0])));
    in.keys = 1u << 4; in.blink = 0; run(); assert(lit(KEY(4)));                   /* a held key is lit as always */
    fresh(); in.seq = 1; in.playhead = -1; in.steps = 0xFFFF; in.valid = 0x00FF; run();      /* steps past the length are dark */
    for (int i = 0; i < 16; i++) assert(i < 8 ? lit(KEY(white[i])) : dark(KEY(white[i])));
    fresh(); in.seq = 1; in.valid = 0xFFFF; in.playhead = -1; in.lane_plus1 = 3; run();               /* the drum lane: its black key */
    assert(lit(KEY(blk[2])) && dark(KEY(blk[1])) && dark(KEY(blk[8])));
    fresh(); in.steps = 0xFFFF; run();                                              /* not in the step view: as ever */
    for (int i = 0; i < 16; i++) assert(!lit(KEY(white[i])));
    fresh(); in.seq = 1; in.home = 1; in.buttons = 1u << BT_HOME; in.sets = 0x01; in.steps = 0xFFFF; in.valid = 0xFFFF; in.playhead = -1; run();
    assert(dark(KEY(white[5])) && lit(KEY(0)));                                     /* HOME held: the sets */
}
static void play_is_green_while_running(void) {
    fresh(); run(); assert(glow(LED_PLAY_GREEN) && !lit(LED_PLAY_GREEN));
    in.running = 1; run(); assert(lit(LED_PLAY_GREEN) && dark(12));
    fresh(); in.page = PG_SEQ; run(); assert(lit(11));                              /* SEQ lit while its page is open */
}
static void rec_is_red_while_armed_and_blinks_in_step_record(void) {
    fresh(); run(); assert(glow(BT_REC) && !lit(BT_REC));
    in.rec = 1; in.blink = 0; run(); assert(lit(BT_REC)); in.blink = 1; run(); assert(lit(BT_REC));
    in.rec = 2; in.blink = 1; run(); assert(lit(BT_REC)); in.blink = 0; run(); assert(!lit(BT_REC) && glow(BT_REC));
}
static void cursor_shows_on_the_step_row_in_step_record(void) {
    const int white[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    fresh(); in.seq = 1; in.valid = 0xFFFF; in.playhead = -1; in.steps = 0x0001; in.rec = 2; in.cursor_plus1 = 4; in.blink = 1; run();
    assert(lit(KEY(white[3])) && glow(KEY(white[1])) && !lit(KEY(white[1])));
    in.blink = 0; run(); assert(!lit(KEY(white[3])) && glow(KEY(white[3])) && lit(KEY(white[0])));
    in.rec = 1; in.blink = 1; run(); assert(!lit(KEY(white[3])));                                  /* only in step record */
}
static void arp_is_lit_while_its_page_is_open_or_this_parts_arp_runs(void) {
    fresh(); run(); assert(glow(BT_ARP) && !lit(BT_ARP));
    for (int page = PG_ARP_1; page <= PG_ARP_3; page++) { fresh(); in.page = page; run(); assert(lit(BT_ARP)); }
    fresh(); in.arp_on = 1; run(); assert(lit(BT_ARP));
}
int main(void) {
    arp_is_lit_while_its_page_is_open_or_this_parts_arp_runs();
    rec_is_red_while_armed_and_blinks_in_step_record();
    cursor_shows_on_the_step_row_in_step_record();
    step_view_shows_the_steps();
    play_is_green_while_running();
    effect_and_filter_pages_light_their_buttons();
    set_lights_while_home_is_held();
    scale_lights_root_brighter();
    resting_white_keys_and_buttons_glow_black_keys_dark();
    play_is_green();
    anything_held_is_lit();
    edit_shows_the_functions_and_the_current_part();
    voice_mode_is_lit_on_part_4_under_edit();
    the_open_page_lights_its_button();
    a_shifted_octave_lights_its_side();
    puts("leds: ok");
    return 0;
}
