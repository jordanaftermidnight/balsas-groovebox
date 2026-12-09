// SPDX-License-Identifier: GPL-3.0-or-later
// Helpers for the host harness (scenarios.inc runs them as tests, demo.c as a performance). Each runs in a process of its own: a power cycle is a new process that starts from the
// flash file the last one left (h_power_cycle), so no RAM survives it, as on the unit. A scenario with a parameter (a
// power cut at operation k) is run for k = 0, 1, 2 ... until it reports that nothing was left to cut.
#include <stdarg.h>
#include <unistd.h>
#include <sys/wait.h>

#define SC_DONE 2                                 // exit code: the parameter went past the last operation

static const char *h_self, *h_name;
static char h_flashfile[300];
static int h_param;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s(%d): %s at line %d: %s\n", h_name, h_param, #c, __LINE__, h_where); exit(1); } } while (0)
static const char *h_where = "";

static int h_aud(void) { return audio_on; }
static void (*h_after_half)(void);                 // called after each half buffer the audio interrupt filled (the demo records it)

static void h_save_flash(void) { FILE *f = fopen(h_flashfile, "wb"); fwrite(h_flash, 1, sizeof h_flash, f); fclose(f); }
static void h_load_flash(void) { FILE *f = fopen(h_flashfile, "rb"); if (f) { if (fread(h_flash, 1, sizeof h_flash, f) != sizeof h_flash) memset(h_flash, 0xFF, sizeof h_flash); fclose(f); } }

// the unit, switched on: what app_main does before its loop
static void h_boot(void)
{
    h_music_on = music_on;
    h_audio_on = h_aud;
    flash_ok = 1;
    ms = 5000;
    gb_init();
    fx_init();
    seq_init();
    lcd_init();
    controls_init();
    midi_init();
    drums_boot();
    store_boot();
    audio_init();
    controls_draw();
}

static void h_poll(uint32_t millis)               // main loop and audio interrupt, 3 ms at a time
{
    uint32_t end = ms + millis;
    while (ms < end) {
        ms += 3;
        fm1_ticks();
        fm1_alnk0_irq();
        if (h_after_half)
            h_after_half();
        controls_poll(ms);
    }
}
static void h_press(int bit) { fm1_in.buttons |= 1u << bit; h_poll(30); fm1_in.buttons &= ~(1u << bit); h_poll(30); }
static long h_enc_sum[FM1_NENC];                  // every step ever turned, for the demo video (the knobs turn on screen)
static void h_turn(int enc, int steps) { h_enc[enc] += steps; h_enc_sum[enc] += steps; h_poll(30); }
static void h_key(int n, int down) { if (down) fm1_in.notes |= 1u << n; else fm1_in.notes &= ~(1u << n); h_poll(30); }

static void h_clean(void)                         // what every scenario checks at its end
{
    h_where = "interrupts were nested";
    CHECK(h_irq_nest_faults == 0);
    h_where = "a flash write while music sounded";
    CHECK(h_flash_writes_not_quiet == 0);
    h_where = "a flash write without the audio muted";
    CHECK(h_flash_writes_not_muted == 0);
    h_where = "";
}

// Switch off and on again: a new process from the flash this one leaves. phase 2 of the same scenario then runs.
static void h_power_cycle(int phase_next)
{
    char ph[8], pa[16];
    h_clean();
    h_save_flash();
    snprintf(ph, sizeof ph, "%d", phase_next);
    snprintf(pa, sizeof pa, "%d", h_param);
    execl(h_self, h_self, h_name, ph, pa, h_flashfile, (char *)0);
    perror("exec");
    exit(1);
}
// the power goes after k more flash operations (erase or program); returns 1 if the parameter was past the last one
static void h_cut_after(int k) { h_flash_budget = k; }
static void h_power_back(void) { h_flash_budget = -1; }

static void h_blank(void) { memset(h_flash, 0xFF, sizeof h_flash); }

