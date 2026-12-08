// SPDX-License-Identifier: GPL-3.0-or-later
// The font and what the screen shows. A redraw paints each pixel once (or it flickers) and only what changed.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/audio_logic.h"
#include "../firmware/scale.h"
#include "../firmware/panel.h"
#include "../firmware/font.h"
#include "../firmware/arp.h"
#include "../firmware/view.h"

static int px[240][240];                     // -1: untouched in this redraw
static int repaints, painted;
static void put(uint32_t x, uint32_t y, int c) {
    if (px[y][x] >= 0 && px[y][x] != c) repaints++;
    if (px[y][x] < 0) painted++;
    px[y][x] = c;
}
static void rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) {
    assert(x + w <= 240 && y + h <= 240 && w && h);
    for (uint32_t j = y; j < y + h; j++) for (uint32_t i = x; i < x + w; i++) put(i, j, c);
}
static void blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p) {
    assert(x + w <= 240 && y + h <= 240 && w && h);
    for (uint32_t j = 0; j < h; j++) for (uint32_t i = 0; i < w; i++) put(x + i, y + j, p[j * w + i]);
}
static void clean(void) { memset(px, 0xFF, sizeof px); repaints = painted = 0; }

static uint8_t val[SP_COUNT];
static void defaults(void) { for (int i = 0; i < SP_COUNT; i++) val[i] = PARAMS[i].def; }
static int has(const view_t *v, const char *s) {
    for (int r = 0; r < VIEW_ROWS; r++) if (strstr(v->row[r].text, s)) return 1;
    return 0;
}
static view_t synth(int page) { view_t v; defaults(); view_synth(&v, 2, page, val, "01 INIT"); return v; }
static void known(const char *s) { for (; *s; s++) assert(font_has(*s)); }

static void every_printable_name_has_glyphs(void) {
    char t[8];
    for (int i = 0; i < SP_COUNT; i++) {
        known(PARAMS[i].name);
        for (int v = PARAMS[i].min; v <= PARAMS[i].max; v++) { param_text(i, v, t); known(t); }
    }
    for (int n = 0; n < SOUND_FACTORY; n++) known(FACTORY_NAME[n]);
    known("00 EDITED * U32 KIT1 KIT2 KIT3 KIT4 1/2 : . ?");
    assert(!font_has('~') && font_glyph('~') == font_glyph(' ') && font_glyph('a') == font_glyph('A'));
}
static void home_view_lists_the_spec_rows(void) {
    view_t v = synth(PG_HOME);
    const char *want[6] = {"CUTOFF", "RESO", "MORPH", "WIDTH", "ENV AMT", "SHAPE"};
    for (int i = 0; i < 6; i++) assert(!strncmp(v.row[2 + i].text, want[i], strlen(want[i])));
    assert(strstr(v.row[0].text, "DR") && strstr(v.row[0].text, "P4"));
    assert(v.row[0].mark_from == 9 && v.row[0].mark_len == 2);        /* part 4 */
    assert(!strncmp(v.row[1].text, "01 INIT", 7));
    assert(v.row[2].bar == 90 && !strcmp(v.row[2].text + 17, " 90"));
    assert(v.row[7].bar < 0 && strstr(v.row[7].text, "ANALOG"));
}
static void pages_show_their_names(void) {
    view_t v = synth(PG_ENV_AMP);
    assert(has(&v, "ATTACK") && has(&v, "SUSTAIN") && has(&v, "1/2"));
    v = synth(PG_ENV_FILTER); assert(has(&v, "ENV AMT") && has(&v, "ENV DEC") && has(&v, "2/2"));
    v = synth(PG_LFO);
    assert(has(&v, "WAVE") && has(&v, "TRI") && has(&v, "TARGET") && has(&v, "CUTOFF"));
    assert(v.row[2].bar < 0 && v.row[3].bar == 64);                   /* a choice has no bar */
    v = synth(PG_FILTER); assert(has(&v, "FILTER AND LEVEL"));
    assert(has(&v, "FILTER") && has(&v, "LOW") && has(&v, "LEVEL") && v.row[3].bar == 64);
    v = synth(PG_PITCH); assert(has(&v, "OCTAVE") && has(&v, "SEMI") && has(&v, "GLIDE") && has(&v, "BEND") && has(&v, "VOICE"));
}
static void menu_rows(void) {
    view_t v; defaults();
    view_menu(&v, 1, 2, AC_SAVE, 4, "A PATTERN", 0);
    assert(has(&v, "WHAT   PATTERN") && has(&v, "PLACE  BANK 05") && has(&v, "REPLACES A PATTERN"));
    view_menu(&v, 0, 2, AC_LOAD, 15, "A PATTERN", 0);
    assert(has(&v, "PLACE  BANK 16") && has(&v, "LOADS A PATTERN") && !has(&v, "DRUMS"));
    view_menu(&v, 1, 2, AC_SAVE, 0, "", 0);
    assert(has(&v, "EMPTY"));
    view_menu(&v, 1, 2, AC_INIT, 0, "", 0);
    assert(has(&v, "PLACE  -") && has(&v, "EMPTIES THE PATTERN") && !has(&v, "TO DEFAULTS"));
    view_menu(&v, 1, 1, AC_INIT, 0, "", 0);
    assert(has(&v, "TO DEFAULTS"));
    view_menu(&v, 3, 0, AC_CLEAR, 4, "SOFT PAD", 0);
    assert(has(&v, "WHAT   SOUND P4") && has(&v, "ACTION CLEAR") && has(&v, "PLACE  U05") && has(&v, "CLEARS SOFT PAD")
           && has(&v, "SAVE: DO IT") && has(&v, "HOME: CANCEL") && v.row[0].mark_from == 9);
    view_menu(&v, 1, 0, AC_SAVE, 31, "SOFT PAD", 0);
    assert(has(&v, "ACTION SAVE") && has(&v, "PLACE  U32") && has(&v, "REPLACES SOFT PAD"));
    view_menu(&v, 1, 0, AC_SAVE, 4, "", 0);
    assert(has(&v, "EMPTY"));
    view_menu(&v, 1, 0, AC_LOAD, 4, "SOFT PAD", 0);
    assert(has(&v, "LOADS SOFT PAD"));
    view_menu(&v, 1, 0, AC_INIT, 4, "SOFT PAD", 0);
    assert(has(&v, "PLACE  -") && has(&v, "TO DEFAULTS") && !has(&v, "SOFT PAD"));
    view_menu(&v, 1, 1, AC_LOAD, 2, "A SET", 0);
    assert(has(&v, "WHAT   SET") && has(&v, "PLACE  SET 3") && has(&v, "LOADS A SET"));
    view_menu(&v, 0, 0, AC_INIT, 0, "", 0);
    assert(has(&v, "WHAT   DRUMS") && has(&v, "TO DEFAULTS"));
    view_menu(&v, 1, 1, AC_CLEAR, 2, "A SET", 1);
    assert(has(&v, "WAIT: STILL SAVING"));
    for (int action = AC_SAVE; action <= AC_INIT; action++)
        for (int set = 0; set < 2; set++)
            for (int part = 0; part < 6; part++) {
                view_menu(&v, part, set, action, 7, "ELEVENCHARS", 0);
                for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
            }
}
static void drum_view_names_lane_and_kit(void) {
    const uint8_t knob[4] = {100, 64, 127, 0};
    view_t v;
    view_drums(&v, knob, 0, "KIT2", 0, 0);
    assert(has(&v, "KIT2") && has(&v, "KICK") && has(&v, "LEVEL") && has(&v, "FILTER"));
    assert(v.row[0].mark_from == 0 && v.row[2].colour == COL_WHITE);
    view_drums(&v, knob, 7, "kit1", 1, 0);
    assert(has(&v, "KIT1") && has(&v, "RIM") && has(&v, "DRIVE") && has(&v, "SEND"));
    assert(v.row[2].colour == COL_GREEN);
}
// field by field: the struct has a padding byte
static int same_view(const view_t *a, const view_t *b) {
    for (int r = 0; r < VIEW_ROWS; r++) {
        const vrow_t *x = &a->row[r], *y = &b->row[r];
        if (strcmp(x->text, y->text) || x->bar != y->bar || x->colour != y->colour || x->mark_from != y->mark_from
            || x->mark_len != y->mark_len) return 0;
    }
    return 1;
}
static void draws_everything_once(void) {
    view_t shown, want;
    const uint8_t knob[4] = {100, 64, 127, 0};
    for (int page = PG_HOME; page < PG_SENDS; page++) {
        want = synth(page);
        clean(); view_draw(&shown, &want, 1, rect, blit);
        assert(!repaints && painted > 20000 && same_view(&shown, &want));
    }
    view_drums(&want, knob, 3, "KIT3", 1, 0);
    clean(); view_draw(&shown, &want, 1, rect, blit);
    assert(!repaints);
}
static void unchanged_view_draws_nothing(void) {
    view_t shown, want = synth(PG_HOME);
    view_draw(&shown, &want, 1, rect, blit);
    clean(); view_draw(&shown, &want, 0, rect, blit);
    assert(painted == 0);
}
static void one_value_change_redraws_only_that_row(void) {
    view_t shown, want = synth(PG_HOME);
    view_draw(&shown, &want, 1, rect, blit);
    defaults(); val[SP_RESONANCE] = 100;
    view_synth(&want, 2, PG_HOME, val, "01 INIT");
    clean(); view_draw(&shown, &want, 0, rect, blit);
    assert(painted > 0 && !repaints);
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 240; x++)
            if (px[y][x] >= 0) assert(y >= (int)view_row_y(3) && y < (int)view_row_y(3) + 16);
}
// a row that loses its bar must paint over it
static void a_bar_row_turned_to_text_is_repainted_whole(void) {
    view_t shown, home = synth(PG_HOME), lfo = synth(PG_LFO);
    view_draw(&shown, &home, 1, rect, blit);
    clean(); view_draw(&shown, &lfo, 0, rect, blit);
    for (int x = 0; x < 240; x++) assert(px[view_row_y(2) + 8][x] >= 0);
    assert(!repaints);
}

// white on black (owner's choice), and an empty bar must still show on that background
static void screen_is_white_on_black_with_visible_empty_bars(void) {
    view_t shown, want = synth(PG_HOME);
    clean(); view_draw(&shown, &want, 1, rect, blit);
    assert(COL_BG == 0x0000u);
    assert(px[view_row_y(1)][239] == 0x0000);                 /* background */
    assert(px[view_row_y(4) + 8][180] == COL_GREY);           /* TIMBRE is 0: its bar is all empty */
}
// parts 2 and 3 have one voice each: no choice to show
static void voice_mode_shows_on_part_4_only(void) {
    view_t v;
    for (int part = 0; part < 5; part++) {
        defaults();
        view_synth(&v, part, PG_PITCH, val, "01 INIT");
        assert(has(&v, "VOICE") == (part == 2) && has(&v, "BEND"));
    }
}
// Keys are read between redraws, so one step draws one row at most. A forgotten view repaints the whole screen.
static void a_full_redraw_comes_one_row_at_a_time(void) {
    view_t shown, want = synth(PG_HOME);
    static int seen[240][240];
    int at = 0, steps = 0, more = 1;
    memset(seen, 0, sizeof seen);
    view_forget(&shown);
    while (more) {
        clean();
        more = view_draw_step(&shown, &want, &at, rect, blit);
        assert(!repaints && painted > 0 && painted <= 240 * 37);
        for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++) seen[y][x] += px[y][x] >= 0;
        assert(++steps <= VIEW_ROWS);
    }
    assert(steps == VIEW_ROWS && same_view(&shown, &want));
    for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++) assert(seen[y][x] == 1);
    clean(); assert(!view_draw_step(&shown, &want, &at, rect, blit) && painted == 0);
}
// a knob turned without end must not keep the other rows waiting
static void a_busy_row_does_not_starve_the_others(void) {
    view_t shown, want = synth(PG_HOME);
    int at = 0;
    view_forget(&shown);
    while (view_draw_step(&shown, &want, &at, rect, blit)) {}
    want.row[2].bar = 3;
    view_draw_step(&shown, &want, &at, rect, blit);           /* row 2 drawn */
    want.row[2].bar = 4; want.row[6].bar = 5;
    view_draw_step(&shown, &want, &at, rect, blit);
    assert(shown.row[6].bar == 5);
}
static void part_list_fits_and_marks_each_part(void) {
    view_t v; const uint8_t knob[4] = {0};
    view_drums(&v, knob, 0, "KIT1", 0, 0);
    assert(!strncmp(v.row[0].text, "DR P2 P3 P4 P5 P6", 17) && v.row[0].mark_from == 0 && v.row[0].mark_len == 2);
    for (int part = 0; part < 5; part++) {
        defaults(); view_synth(&v, part, PG_HOME, val, "01 INIT");
        assert(v.row[0].mark_from == (part + 1) * 3 && v.row[0].mark_len == 2);
    }
}
static void new_parts_name_their_knobs_and_shape(void) {
    view_t v;
    defaults(); view_synth(&v, 3, PG_HOME, val, "01 INIT");
    assert(!strncmp(v.row[4].text, "POSITION", 8) && !strncmp(v.row[5].text, "BRIGHT", 6) && strstr(v.row[7].text, "WAVETABLE"));
    view_synth(&v, 4, PG_HOME, val, "01 INIT");
    assert(!strncmp(v.row[4].text, "FORMULA", 7) && !strncmp(v.row[5].text, "SHIFT", 5) && strstr(v.row[7].text, "BYTEBEAT"));
    view_synth(&v, 1, PG_HOME, val, "01 INIT");
    assert(!strncmp(v.row[4].text, "MORPH", 5) && strstr(v.row[7].text, "ANALOG"));
    for (int part = 0; part < 5; part++) {
        view_synth(&v, part, PG_PITCH, val, "01 INIT");
        assert(has(&v, "VOICE") == (part == 2));
    }
}
static void shape_names_the_knobs(void) {
    const char *a[6] = {"MORPH", "INDEX", "GAIN", "AMOUNT", "RESO", "VOWEL"}, *b[6] = {"WIDTH", "RATIO", "OFFSET", "BEND", "WINDOW", "SHIFT"};
    const char *name[6] = {"ANALOG", "PM", "FOLD", "WARP", "RESO", "FORMANT"};
    for (int shape = 0; shape < 6; shape++) {
        view_t v;
        defaults(); val[SP_SHAPE] = (uint8_t)shape;
        view_synth(&v, 2, PG_HOME, val, "01 INIT");
        assert(!strncmp(v.row[4].text, a[shape], strlen(a[shape])) && !strncmp(v.row[5].text, b[shape], strlen(b[shape])));
        assert(strstr(v.row[7].text, name[shape]));
    }
}
static void glo_view_shows_key_scale_mode(void) {
    view_t v;
    const scaling_t s = {10, 11, SCALE_FOLD};
    view_glo(&v, 2, &s, 120, 0, 0, "", "");
    assert(has(&v, "KEY") && has(&v, "A#") && has(&v, "SCALE") && has(&v, "MIXOLYDIAN") && has(&v, "MODE") && has(&v, "FOLD"));
    for (int sc = 0; sc < SCALE_COUNT; sc++) for (const char *c = scale_name(sc); *c; c++) assert(font_has(*c));
    for (int k = 0; k < 12; k++) for (const char *c = key_name(k); *c; c++) assert(font_has(*c));
}
static void effect_pages(void) {
    const uint8_t sends[3] = {90, 0, 12};
    uint8_t fx[FX_COUNT];
    view_t v, shown;
    for (int i = 0; i < FX_COUNT; i++) fx[i] = FX_DEFAULT[i];
    view_fx(&v, 3, PG_SENDS, sends, fx, 7, 0);
    assert(has(&v, "SENDS 1/4") && has(&v, "DELAY") && has(&v, "REVERB") && has(&v, "CHORUS") && v.row[2].bar == 90
           && v.row[4].bar == 12 && v.row[0].mark_from == 9);
    fx[FX_DRUM_REVERB] = 33;
    view_fx(&v, 0, PG_SENDS, sends, fx, 7, 0);
    assert(has(&v, "DELAY: PER LANE") && v.row[3].bar == 33 && v.row[4].bar == 0);
    view_fx(&v, 3, PG_DELAY, sends, fx, 7, 0);
    assert(has(&v, "DELAY 2/4") && has(&v, "TIME    1/8D") && has(&v, "FEEDBACK") && has(&v, "FILTER") && has(&v, "LEVEL")
           && v.row[2].bar < 0 && v.row[3].bar == 51 && !has(&v, "HALVED"));
    fx[FX_TIME] = 10;
    view_fx(&v, 3, PG_DELAY, sends, fx, 8, 0);
    assert(has(&v, "TIME    1/4 ") && has(&v, "HALVED FROM 1/2"));
    view_fx(&v, 3, PG_REVERB, sends, fx, 7, 0);
    assert(has(&v, "REVERB 3/4") && has(&v, "SIZE") && has(&v, "DAMPING") && has(&v, "FROM DLY") && !has(&v, "ONE CORE"));
    view_fx(&v, 3, PG_REVERB, sends, fx, 7, 1);
    assert(has(&v, "OFF ON ONE CORE"));
    view_fx(&v, 3, PG_CHORUS, sends, fx, 7, 0);
    assert(has(&v, "CHORUS 4/4") && has(&v, "SPEED") && has(&v, "DEPTH") && has(&v, "LEVEL") && v.row[4].bar < 0);
    for (int page = PG_SENDS; page <= PG_CHORUS; page++)
        for (int t = 0; t < FX_TIMES; t++) {
            fx[FX_TIME] = (uint8_t)t;
            view_fx(&v, page & 1, page, sends, fx, t, 1);
            for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
        }
    clean(); view_draw(&shown, &v, 1, rect, blit);
    assert(!repaints);
}
static void glo_shows_the_tempo(void) {
    scaling_t s = {0, 0, 0};
    view_t v;
    view_glo(&v, 2, &s, 133, 0, 0, "LOAD", "");
    assert(has(&v, "BPM     133") && !has(&v, "EXT") && has(&v, "SAVE WAITS NOTES"));
    assert(has(&v, "SEL:LOAD   ENV:-") && has(&v, "SEL UNDO   ENV REDO"));
    view_glo(&v, 2, &s, 98, 1, 1, "KNOBS", "SOUND");
    assert(has(&v, "BPM     98") && has(&v, "EXT") && has(&v, "SAVE WAITS ECHOES"));
    assert(has(&v, "SEL:KNOBS  ENV:SOUND"));
}
static void seq_view(void) {
    view_t v; defaults();
    view_seq(&v, 3, 1, 120, 0, 0, 4, 64, 50, "", -1);
    assert(has(&v, "SEQ PLAY 120 BPM") && has(&v, "TRACK P4") && has(&v, "PAGE 1/4") && has(&v, "K1 LENGTH 64")
           && has(&v, "K2 SWING  50") && has(&v, "SELECT: STEP PAGE") && !has(&v, "STEP 0") && v.row[0].mark_from == 9);
    view_seq(&v, 3, 0, 87, 0, 2, 3, 40, 62, "C3", 4);
    assert(has(&v, "SEQ STOP 87 BPM") && has(&v, "PAGE 3/3") && has(&v, "STEP 05 C3") && !has(&v, "K1 LENGTH"));
    view_seq(&v, 0, 1, 240, 3, 0, 1, 16, 50, "ON", 0);
    assert(has(&v, "LANE OP HAT") && has(&v, "PAGE 1/1") && has(&v, "STEP 01 ON") && !has(&v, "TRACK"));
    char t[5];
    view_note_name(60, t); assert(!strcmp(t, "C3"));
    view_note_name(61, t); assert(!strcmp(t, "C#3"));
    view_note_name(0, t); assert(!strcmp(t, "C-2"));
    view_note_name(127, t); assert(!strcmp(t, "G8"));
    view_note_name(-5, t); view_note_name(500, t); known(t);
    for (int place = 0; place < 6; place++)
        for (int step = -1; step < 64; step += 9) {
            view_seq(&v, place, place & 1, 40 + place * 40, place, place % 4, 4, 1 + step * 3, 75, "C#8", step);
            view_seq_rec(&v, place & 1, place % 3, place % 3);
            for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
        }
}
static void seq_view_detail(void) {
    view_t v; defaults();
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "C3", 4);
    int id[2] = {SP_CUTOFF, SP_RESONANCE}, val[2] = {90, 12};
    view_seq_step(&v, 0, 100, 12, 100, 1, 0, 2, id, val);
    assert(has(&v, "VEL 100 LEN 12") && has(&v, "CUTOFF 90") && has(&v, "R1 N0") && has(&v, "SELECT LEN") && has(&v, "K1-4 LOCK SEQ RESET"));
    view_seq_step(&v, 0, 7, 96, 30, 4, -11, 0, id, val);
    assert(has(&v, "VEL 7 LEN 96 P30") && has(&v, "R4 N-11") && !has(&v, "CUTOFF"));
    view_seq_step(&v, 1, 90, 0, 100, 2, 5, 1, (int[]){D_TUNE}, (int[]){70});
    assert(has(&v, "VEL 90 P100") && !strstr(v.row[4].text, "LEN") && !strstr(v.row[6].text, "LEN") && has(&v, "R2 N5") && has(&v, "TUNE 70"));
    for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
}
static void seq_view_random(void) {
    view_t v; defaults();
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1);
    assert(has(&v, "SELECT: STEP PAGE"));
    view_seq_random(&v, 25, 0);
    assert(has(&v, "ALGO RANDOM 25") && !has(&v, "SELECT: STEP PAGE") && has(&v, "IN -"));
    view_seq_random(&v, 100, 2);
    assert(has(&v, "ALGO RANDOM 100") && has(&v, "IN 2"));
    view_seq_random(&v, 7, 1);
    assert(has(&v, "IN 1"));
    view_count_in(&v, 6);
    assert(has(&v, "COUNT-IN 6") && !has(&v, "ALGO"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "C3", 4); view_seq_random(&v, 25, 1);
    assert(!has(&v, "ALGO RANDOM"));                                                     /* a held step keeps the view */
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_random(&v, 0, 0);
    assert(has(&v, "ALGO RANDOM 0"));
    for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
}
static void the_drum_page_shows_where_a_custom_lane_comes_from(void) {
    view_t v; defaults();
    const uint8_t knob[4] = {100, 64, 127, 0};
    view_drums(&v, knob, 1, "CUSTOM", 0, "SRC CLUB KICK");
    assert(has(&v, "KIT CUSTOM") && has(&v, "SRC CLUB KICK") && has(&v, "LANE    SNARE"));
    view_drums(&v, knob, 1, "BALSAS", 0, "");
    assert(!has(&v, "SRC"));
    for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
}
static void the_song_page(void) {
    view_t v; defaults();
    song_t s; song_defaults(&s);
    view_song(&v, &s, 0, -1);
    assert(has(&v, "SONG OFF") && has(&v, "0/16") && has(&v, "NEW"));
    s.on = 1; s.len = 3;
    s.e[0][0] = 7; s.e[0][1] = 2; s.e[1][0] = 0; s.e[2][0] = 16; s.e[2][1] = 8;
    view_song(&v, &s, 1, 2);
    assert(has(&v, "SONG ON") && has(&v, "3/16") && has(&v, "PAT 07 X2") && has(&v, "PAT -- X1") && has(&v, "PAT 16 X8") && has(&v, "PLAY") && has(&v, "NEW"));
    assert(v.row[2].colour == COL_WHITE && v.row[1].colour != COL_WHITE && v.row[3].colour != COL_WHITE);   /* the cursor's line is white, the rest grey */
    s.len = SONG_MAX;                                           /* a full chain: the window follows the cursor and ends at 16 */
    view_song(&v, &s, 15, -1);
    assert(has(&v, "16 PAT") && !has(&v, "NEW"));
    for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
}
static void seq_view_rec(void) {
    view_t v; defaults();
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1);
    view_seq_rec(&v, 0, 0, 1); assert(has(&v, "K3 REC 1/16") && has(&v, "K4 SYNC CLOCK") && !has(&v, "LIVE"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_rec(&v, 0, 0, 0); assert(has(&v, "K4 SYNC OWN"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_rec(&v, 0, 0, 2); assert(has(&v, "K4 SYNC CLOCK+START"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_rec(&v, 1, 0, 1); assert(has(&v, "K3 REC FREE"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_rec(&v, 2, 0, 1); assert(has(&v, "K3 REC 1/8"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_rec(&v, 3, 1, 1); assert(has(&v, "K3 REC 1/4 LIVE"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_rec(&v, 0, 1, 1); assert(has(&v, "K3 REC 1/16 LIVE"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "", -1); view_seq_rec(&v, 1, 2, 1); assert(has(&v, "K3 REC FREE STEP"));
    view_seq(&v, 3, 0, 120, 0, 0, 4, 64, 50, "C3", 4); view_seq_rec(&v, 0, 0, 1);
    assert(has(&v, "STEP 05 C3") && !has(&v, "K4 SYNC"));        /* a held step keeps the view */
    for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
}
static void arp_view(void) {
    view_t v;
    arp_set_t s; arp_set_defaults(&s);
    s.mode = AM_UPDN; s.rate = AL_EIGHTH_T; s.octaves = 3; s.gate = 80;
    view_arp(&v, 3, PG_ARP_1, &s, "C3 E3 G3");
    assert(has(&v, "ARP 1/3") && has(&v, "K1 MODE") && has(&v, "UPDN") && has(&v, "K2 RATE") && has(&v, "1/8T") && has(&v, "K3 OCTAVES") && has(&v, "3")
           && has(&v, "K4 GATE") && has(&v, "80") && has(&v, "HOLD C3 E3 G3") && v.row[0].mark_from == 9);
    s.swing = 62; s.prob = 70; s.random = 25; s.latch = 1;
    view_arp(&v, 3, PG_ARP_2, &s, "");
    assert(has(&v, "ARP 2/3") && has(&v, "K1 SWING") && has(&v, "62") && has(&v, "K2 PROB") && has(&v, "70") && has(&v, "K3 RANDOM") && has(&v, "25")
           && has(&v, "K4 LATCH") && has(&v, "ON") && !has(&v, "HOLD"));
    s.chord = CH_SUS4;
    view_arp(&v, 1, PG_ARP_3, &s, "");
    assert(has(&v, "ARP 3/3") && has(&v, "K1 CHORD") && has(&v, "SUS4") && has(&v, "PART 4 ALONE"));
    for (int page = PG_ARP_1; page <= PG_ARP_3; page++)
        for (int m = 0; m < 6; m++) {
            s.mode = (uint8_t)m; s.rate = (uint8_t)(m % AL_COUNT); s.chord = (uint8_t)(m + 3);
            view_arp(&v, m % 6, page, &s, "C#-2 D#-2 G#8 A#8 B-2");
            for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
        }
}
static void splash_has_the_name_the_version_and_the_maker_within_20_columns(void) {
    view_t v;
    view_splash(&v, "0.9.0");
    assert(has(&v, "BALSAS GROOVEBOX") && has(&v, "FM-1 V0.9.0") && has(&v, "JORDANAFTERMIDNIGHT") && has(&v, "BY"));
    for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
    view_splash(&v, "10.12.345-RC1");                                  /* a long version is cut, never wrapped over the next row */
    for (int r = 0; r < VIEW_ROWS; r++) { assert(strlen(v.row[r].text) == VIEW_COLS); known(v.row[r].text); }
    assert(has(&v, "BALSAS GROOVEBOX") && has(&v, "JORDANAFTERMIDNIGHT"));
    view_splash(&v, "");
    assert(has(&v, "FM-1"));
    clean();                                                            /* the mark paints each pixel once, inside the screen */
    view_splash_mark(rect);
    assert(painted > 0 && !repaints);
}
static uint16_t spfb[240][240];
static void sp_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) {
    for (uint32_t j = y; j < y + h; j++) for (uint32_t i = x; i < x + w; i++) { assert(i < 240 && j < 240); spfb[j][i] = c; }
}
static void sp_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p) {
    for (uint32_t j = 0; j < h; j++) for (uint32_t i = 0; i < w; i++) { assert(x + i < 240 && y + j < 240); spfb[y + j][x + i] = p[j * w + i]; }
}
/* each line of the start screen, and the mark, sits in the middle of the screen: the margins left and right differ by a few pixels at most */
static void the_start_screen_is_centred(void) {
    memset(spfb, 0, sizeof spfb);
    view_splash_draw(sp_rect, sp_blit, "0.10.0");
    const uint32_t band[5][2] = {{30, 89}, {106, 122}, {135, 151}, {171, 187}, {195, 211}};      /* the mark, then the four lines */
    for (int b = 0; b < 5; b++) {
        int lo = 240, hi = -1;
        for (uint32_t y = band[b][0]; y < band[b][1]; y++)
            for (int x = 0; x < 240; x++) if (spfb[y][x]) { if (x < lo) lo = x; if (x > hi) hi = x; }
        assert(hi >= 0);
        const int left = lo, right = 239 - hi;
        assert(left >= 0 && right >= 0 && (left > right ? left - right : right - left) <= 4);
    }
    for (int y = 0; y < 240; y++) if (y < 30 || (y > 88 && y < 106) || y > 211) for (int x = 0; x < 240; x++) assert(!spfb[y][x]);   /* nothing outside the blocks */
    assert(!spfb[212][0] && spfb[60][120] == COL_WHITE);                                             /* the middle bar is white, on the centre line */
}
int main(void) {
    the_start_screen_is_centred();
    splash_has_the_name_the_version_and_the_maker_within_20_columns();
    arp_view();
    seq_view_random();
    the_song_page();
    the_drum_page_shows_where_a_custom_lane_comes_from();
    seq_view_detail();
    seq_view_rec();
    seq_view();
    effect_pages();
    glo_shows_the_tempo();
    shape_names_the_knobs();
    glo_view_shows_key_scale_mode();
    part_list_fits_and_marks_each_part();
    new_parts_name_their_knobs_and_shape();
    a_full_redraw_comes_one_row_at_a_time();
    a_busy_row_does_not_starve_the_others();
    voice_mode_shows_on_part_4_only();
    screen_is_white_on_black_with_visible_empty_bars();
    every_printable_name_has_glyphs();
    home_view_lists_the_spec_rows();
    pages_show_their_names();
    menu_rows();
    drum_view_names_lane_and_kit();
    draws_everything_once();
    unchanged_view_draws_nothing();
    one_value_change_redraws_only_that_row();
    a_bar_row_turned_to_text_is_repainted_whole();
    puts("view: ok");
    return 0;
}
