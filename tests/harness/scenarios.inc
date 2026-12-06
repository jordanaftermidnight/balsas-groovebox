// SPDX-License-Identifier: GPL-3.0-or-later
// Scenarios for the host harness. Each runs in a process of its own: a power cycle is a new process that starts from the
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
        controls_poll(ms);
    }
}
static void h_press(int bit) { fm1_in.buttons |= 1u << bit; h_poll(30); fm1_in.buttons &= ~(1u << bit); h_poll(30); }
static void h_turn(int enc, int steps) { h_enc[enc] += steps; h_poll(30); }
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

// ------------------------------------------------------------------------------------------------ scenarios

static void sc_boot_on_blank_flash_gives_defaults(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    CHECK(selected == 2);
    CHECK(h_flash_ops == 0);
    for (int o = 1; o < STORE_OBJECTS; o++) CHECK(!slot_used[o]);
    h_poll(5000);
    CHECK(h_flash_ops == 0);                      // nothing changed: nothing written
    h_clean();
}

static void sc_autosave_after_a_knob_turn_writes_when_quiet_and_survives_power_off(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 3);                         // home page, K1: cutoff, 4 a click
        CHECK(patches[2].cutoff == 90 + 12);
        h_poll(2000);
        CHECK(h_flash_ops == 0);                  // not yet: 3 s of peace first
        h_poll(2500);
        CHECK(h_flash_ops > 0 && saves > 0);
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    CHECK(patches[2].cutoff == 102);
    h_clean();
}

static void sc_nothing_is_written_while_a_key_is_held_or_the_sequencer_runs(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_key(7, 1);                                  // a note sounds
    h_turn(EN_K1, 2);
    h_poll(8000);
    CHECK(h_flash_ops == 0);
    h_key(7, 0);
    h_poll(5000);                                 // released; the voice rings out; then the write
    CHECK(h_flash_ops > 0);
    h_flash_ops = 0;
    h_press(BT_PLAY);                             // the sequencer runs
    CHECK(seq_running);
    h_turn(EN_K1, 2);
    h_poll(8000);
    CHECK(h_flash_ops == 0);
    h_press(BT_PLAY);
    h_poll(5000);
    CHECK(!seq_running && h_flash_ops > 0);
    h_clean();
}

static void sc_a_set_saved_comes_back_after_power_off(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 5);                         // a sound change worth keeping: cutoff 110
        h_press(BT_SAVE);                         // the SAVE menu opens on SAVE of a sound
        h_turn(EN_SELECT, 1);                     // SET
        h_turn(EN_PRESETS, 0);
        h_press(BT_SAVE);                         // and does it
        h_poll(4000);
        CHECK(slot_used[1] || slot_used[2] || slot_used[3]);
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    CHECK(slot_used[1] || slot_used[2] || slot_used[3]);
    h_clean();
}

// a power cut at operation k of the autosave: the state that comes back is the old one or the new one, never a mix
static void sc_power_cut_at_every_operation_of_the_autosave(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 3);
        h_cut_after(h_param);
        h_poll(5000);
        if (h_flash_budget > 0) { CHECK(h_flash_ops >= 2); h_power_back(); exit(SC_DONE); }   // fewer operations than k: done
        h_flash_budget = -1;
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    CHECK(patches[2].cutoff == 90 || patches[2].cutoff == 102);
    CHECK(selected == 2);
    h_clean();
}

static void h_make_pattern(int note)              // a pattern with one note on step 1 of part 4's lane (index 2)
{
    uint32_t f = irq_save();
    sq_clear(&pattern);
    pattern.synth[2][0].count = 1;
    pattern.synth[2][0].note[0] = (uint8_t)note;
    pattern_touched();
    irq_restore(f);
}
static int h_pattern_note(void) { return pattern.synth[2][0].count ? pattern.synth[2][0].note[0] : -1; }

// SAVE menu: kind 0 sound, 1 set, 2 pattern; SAVE does it. The menu opens on SAVE.
static void h_save_menu_do(int kind)
{
    h_press(BT_SAVE);
    for (int i = 0; i < kind; i++) h_turn(EN_SELECT, 1);
    h_press(BT_SAVE);
}

// the bank place a pattern save goes to is either empty or holds the whole pattern: never a half
static void sc_power_cut_at_every_operation_of_a_bank_pattern_save(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_make_pattern(61);
        h_save_menu_do(2);
        h_cut_after(h_param);
        h_poll(6000);
        if (h_flash_budget > 0) { CHECK(h_flash_ops >= 3); h_power_back(); exit(SC_DONE); }   // it did write
        h_flash_budget = -1;
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    if (bankpat_used & 1u) {                      // the bank place says it holds a pattern: it must be the whole one
        sq_pattern_t got;
        const int n = pat_read(&st_io, PAT_BANK1, pat_buf, (int)sizeof pat_buf);
        CHECK(n > 0 && pp_unpack(&got, pat_buf, n) && got.synth[2][0].count == 1 && got.synth[2][0].note[0] == 61);
    }
    h_clean();
}

static void sc_power_cut_at_every_operation_of_a_set_save(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 4);                         // cutoff 106: the set's sound
        h_make_pattern(62);
        h_save_menu_do(1);
        h_cut_after(h_param);
        h_poll(6000);
        if (h_flash_budget > 0) { CHECK(h_flash_ops >= 6); h_power_back(); exit(SC_DONE); }
        h_flash_budget = -1;
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    for (int o = 1; o < STORE_OBJECTS; o++)
        if (slot_used[o]) {                       // a set that exists loads whole: its sound, and its pattern or none
            state_t s;
            CHECK(store_load(&st_io, o, &s) && s.patch[2][SP_CUTOFF] == 106);
            const int n = pat_read(&st_io, PAT_SET1 + o - 1, pat_buf, (int)sizeof pat_buf);
            if (n > 0) { sq_pattern_t got; CHECK(pp_unpack(&got, pat_buf, n) && got.synth[2][0].note[0] == 62); }
        }
    h_clean();
}

typedef struct { const char *name; void (*fn)(int phase); int sweep; } sc_t;
static const sc_t SC[] = {
    {"boot_on_blank_flash_gives_defaults", sc_boot_on_blank_flash_gives_defaults, 0},
    {"autosave_after_a_knob_turn_survives_power_off", sc_autosave_after_a_knob_turn_writes_when_quiet_and_survives_power_off, 0},
    {"nothing_is_written_while_a_key_is_held_or_the_sequencer_runs", sc_nothing_is_written_while_a_key_is_held_or_the_sequencer_runs, 0},
    {"a_set_saved_comes_back_after_power_off", sc_a_set_saved_comes_back_after_power_off, 0},
    {"power_cut_at_every_operation_of_the_autosave", sc_power_cut_at_every_operation_of_the_autosave, 1},
    {"power_cut_at_every_operation_of_a_bank_pattern_save", sc_power_cut_at_every_operation_of_a_bank_pattern_save, 1},
    {"power_cut_at_every_operation_of_a_set_save", sc_power_cut_at_every_operation_of_a_set_save, 1},
};

static int run_child(const char *name, int phase, int param, const char *file)
{
    pid_t pid = fork();
    int st = 0;
    if (pid == 0) {
        char ph[8], pa[16];
        snprintf(ph, sizeof ph, "%d", phase);
        snprintf(pa, sizeof pa, "%d", param);
        execl(h_self, h_self, name, ph, pa, file, (char *)0);
        _exit(127);
    }
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 99;
}

int main(int argc, char **argv)
{
    unsigned i;
    int failed = 0, n = 0;
    h_self = argv[0];
    if (argc >= 5) {                              // one scenario, one phase
        h_name = argv[1];
        h_param = atoi(argv[3]);
        snprintf(h_flashfile, sizeof h_flashfile, "%s", argv[4]);
        for (i = 0; i < sizeof SC / sizeof *SC; i++)
            if (!strcmp(SC[i].name, h_name)) {
                SC[i].fn(atoi(argv[2]));
                exit(0);
            }
        fprintf(stderr, "no scenario %s\n", h_name);
        return 1;
    }
    for (i = 0; i < sizeof SC / sizeof *SC; i++) {
        char file[300];
        int k, rc = 0;
        snprintf(file, sizeof file, "/tmp/fm1_harness_%d_%u.flash", (int)getpid(), i);
        for (k = 0; k < (SC[i].sweep ? 400 : 1); k++) {
            remove(file);
            rc = run_child(SC[i].name, 1, k, file);
            if (rc == SC_DONE) { rc = 0; break; }
            if (rc) { printf("FAIL %s (parameter %d, exit %d)\n", SC[i].name, k, rc); failed++; break; }
        }
        remove(file);
        n++;
        if (!rc) printf("ok   %s%s\n", SC[i].name, SC[i].sweep ? " (every cut)" : "");
    }
    printf("harness: %s (%d scenarios)\n", failed ? "FAILED" : "ok", n);
    return failed ? 1 : 0;
}
