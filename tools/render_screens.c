// SPDX-License-Identifier: GPL-3.0-or-later
// Draws the screens that the firmware's own view code makes, into .ppm files (docs/screens, by tools/make_screens.py).
// The same functions the unit runs, with the same font: nothing is drawn by hand. Build: see tools/make_screens.py.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/audio_logic.h"
#include "../firmware/scale.h"
#include "../firmware/panel.h"
#include "../firmware/font.h"
#include "../firmware/arp.h"
#include "../firmware/view.h"

static uint16_t fb[240][240];
static void rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) {
    for (uint32_t j = y; j < y + h && j < 240; j++) for (uint32_t i = x; i < x + w && i < 240; i++) fb[j][i] = c;
}
static void blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p) {
    for (uint32_t j = 0; j < h && y + j < 240; j++) for (uint32_t i = 0; i < w && x + i < 240; i++) fb[y + j][x + i] = p[j * w + i];
}
static void (*after_draw)(void);                   // a mock-up may draw on top of what the view code drew
static void save(const char *dir, const char *name, const view_t *v) {
    char path[400];
    view_t shown;
    memset(fb, 0, sizeof fb);
    memset(&shown, 0, sizeof shown);
    view_draw(&shown, v, 1, rect, blit);
    if (after_draw)
        after_draw();
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n240 240\n255\n");
    for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++) {
        const uint16_t c = fb[y][x];
        fputc(((c >> 11) & 31) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}

/* ---- mock-ups of looks that are not built: the same view code, other colours, and a few shapes on top */
static int ghost_row[8], ghost_val[8], ghosts;
static void draw_ghosts(void) {                    // a light-gray tick on a bar: where the pattern's automation is now
    for (int i = 0; i < ghosts; i++) {
        const uint32_t y = view_row_y(ghost_row[i]), left = BAR_COL * CHAR_W, right = VALUE_COL * CHAR_W, x = left + 4u, w = right - left - 8u;
        const uint32_t gx = x + 2u + (uint32_t)ghost_val[i] * (w - 2u) / 127u;
        rect(gx, y, 3, CHAR_H, 0xC618);
    }
}
static void splash_real_mark(void) { view_splash_draw(rect, blit, "0.10.0"); }
static void splash_mock(const char *dir, const char *name, int variant) {
    view_t v;
    view_clear(&v);
    if (variant == 0) {                              /* text only */
        view_text(&v, 2, 3, "FM-1 GROOVEBOX");
        view_text(&v, 4, 5, "FIRMWARE 1.0");
        v.row[4].colour = COL_GREY;
    } else {                                         /* with an equaliser-like mark drawn from bars */
        view_text(&v, 5, 3, "FM-1 GROOVEBOX");
        view_text(&v, 6, 5, "FIRMWARE 1.0");
        v.row[6].colour = COL_GREY;
    }
    {
        static void (*hooks[2])(void);
        (void)hooks;
    }
    save(dir, name, &v);
}
static void splash_bars(void) {                    /* seven bars of rising height, the last one lit */
    static const uint32_t h[7] = {14, 26, 40, 58, 40, 26, 14};
    for (int i = 0; i < 7; i++) rect(36 + (uint32_t)i * 24, 120 - h[i], 16, h[i], i == 3 ? COL_WHITE : COL_GREY);
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    view_t v;
    uint8_t val[SP_COUNT];
    for (int i = 0; i < SP_COUNT; i++) val[i] = PARAMS[i].def;
    val[SP_CUTOFF] = 96; val[SP_RESONANCE] = 40; val[SP_TIMBRE] = 50; val[SP_COLOR] = 80;
    /* a synth part: every page */
    static const struct { int page; const char *name; } pages[] = {{PG_HOME, "synth_home"}, {PG_ENV_AMP, "synth_env_amp"}, {PG_ENV_FILTER, "synth_env_filter"},
        {PG_LFO, "synth_lfo"}, {PG_FILTER, "synth_filter"}, {PG_PITCH, "synth_pitch"}};
    for (unsigned i = 0; i < sizeof pages / sizeof *pages; i++) { view_synth(&v, 2, pages[i].page, val, "01 INIT"); save(dir, pages[i].name, &v); }
    view_synth(&v, 4, PG_HOME, val, "01 INIT"); save(dir, "wavetable_home", &v);
    /* drums */
    uint8_t knob[4] = {100, 64, 90, 127};
    view_drums(&v, knob, 0, "BALSAS", 0, 0); save(dir, "drums_home", &v);
    uint8_t knob2[4] = {40, 70, 20, 100};
    view_drums(&v, knob2, 3, "BALSAS", 1, 0); save(dir, "drums_sel", &v);
    view_drums(&v, knob, 1, "CUSTOM", 0, "SRC CLUB CL HAT"); save(dir, "drums_custom", &v);
    {
        song_t s;
        song_defaults(&s);
        s.on = 1; s.len = 6;
        for (int i = 0; i < 6; i++) { s.e[i][0] = (uint8_t)(17 + (i == 0 ? 0 : i == 1 || i == 4 ? 1 : i == 3 ? 3 : 2)); s.e[i][1] = (uint8_t)(i == 1 || i == 2 ? 2 : 1); }
        view_song(&v, &s, 1, 2); save(dir, "song_page", &v);
    }
    /* effects */
    uint8_t sends[3] = {90, 40, 20}, fx[FX_COUNT];
    memcpy(fx, FX_DEFAULT, FX_COUNT);
    for (int p = PG_SENDS; p <= PG_CHORUS; p++) { char n[40]; view_fx(&v, 2, p, sends, fx, 7, 0); snprintf(n, sizeof n, "fx_%d", p - PG_SENDS + 1); save(dir, n, &v); }
    /* GLO and the SAVE menu */
    scaling_t s = {0, 0, 0};
    s.key = 2; s.scale = 1;
    view_glo(&v, 2, &s, 120, 0, 0, "LOAD", ""); save(dir, "glo", &v);
    view_menu(&v, 2, 0, AC_SAVE, 4, "SOFT PAD", 0); save(dir, "save_sound", &v);
    view_menu(&v, 2, 1, AC_LOAD, 2, "A SET", 0); save(dir, "save_set", &v);
    view_menu(&v, 2, 2, AC_SAVE, 4, "A PATTERN", 0); save(dir, "save_pattern", &v);
    view_menu(&v, 2, 1, AC_CLEAR, 2, "A SET", 1); save(dir, "save_wait", &v);
    /* the sequencer */
    view_seq(&v, 3, 1, 120, 0, 0, 4, 32, 54, "", -1); view_seq_random(&v, 20, 1); view_seq_rec(&v, 0, 1, 1); save(dir, "seq_play", &v);
    view_seq(&v, 3, 0, 98, 0, 1, 4, 64, 50, "", -1); view_seq_rec(&v, 2, 0, 2); save(dir, "seq_stop", &v);
    view_seq(&v, 3, 1, 120, 0, 0, 4, 16, 50, "C3", 4);
    int id[2] = {SP_CUTOFF, SP_RESONANCE}, lv[2] = {70, 33};
    view_seq_step(&v, 0, 100, 12, 100, 1, 0, 2, id, lv); save(dir, "seq_step", &v);
    view_seq(&v, 0, 1, 120, 2, 0, 1, 16, 50, "ON", 3);
    view_seq_step(&v, 1, 90, 0, 80, 2, -3, 1, (int[]){D_TUNE}, (int[]){70}); save(dir, "seq_drum_step", &v);
    /* the start screen */
    view_clear(&v);
    after_draw = splash_real_mark;
    save(dir, "splash", &v);
    after_draw = 0;
    /* the arpeggiator */
    arp_set_t a; arp_set_defaults(&a); a.mode = AM_UPDN; a.octaves = 2; a.gate = 70;
    view_arp(&v, 3, PG_ARP_1, &a, "C3 E3 G3"); save(dir, "arp_1", &v);
    a.swing = 58; a.prob = 90; a.random = 25; view_arp(&v, 3, PG_ARP_2, &a, "C3 E3 G3"); save(dir, "arp_2", &v);
    a.chord = CH_MIN7; view_arp(&v, 3, PG_ARP_3, &a, ""); save(dir, "arp_3", &v);
    /* mock-ups: white for what you are touching, gray for the rest; automation ghosts on the bars */
    view_synth(&v, 2, PG_HOME, val, "01 INIT");
    for (int r = 2; r < 7; r++) v.row[r].colour = r == 3 ? COL_WHITE : COL_GREY;
    save(dir, "mock_selected_white", &v);
    ghosts = 3; ghost_row[0] = 2; ghost_val[0] = 70; ghost_row[1] = 3; ghost_val[1] = 20; ghost_row[2] = 5; ghost_val[2] = 100;
    after_draw = draw_ghosts;
    save(dir, "mock_ghosts", &v);
    view_synth(&v, 2, PG_HOME, val, "01 INIT");
    after_draw = draw_ghosts;
    save(dir, "mock_ghosts_plain", &v);
    after_draw = 0;
    splash_mock(dir, "mock_splash_text", 0);
    after_draw = splash_bars;
    splash_mock(dir, "mock_splash_bars", 1);
    return 0;
}
