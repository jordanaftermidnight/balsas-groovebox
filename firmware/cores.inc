// SPDX-License-Identifier: GPL-3.0-or-later
// The second core renders half the sounding voices of each slice (bsp/chip/fm1_cpu1.h runs it). A job refused or
// late, a fault of its own or a wrong word in its memory check turns it off until the unit is switched off, and the
// first core carries on alone. It is held before an update, a restart or a fault report.
static float core1_out[GB_BLOCK] __attribute__((aligned(32)));
static uint32_t core_pattern[CHECK_WORDS] __attribute__((aligned(32)));
static volatile uint32_t core_mem_errors;
static uint8_t cores_started;                      // cores_boot has run: only then can the second core be missing

static void core1_job(uint32_t arg)                // on the second core
{
    static uint32_t at;
    (void)arg;
    gb_render_voices(core1_out, GB_BLOCK, 1);
    core_mem_errors += check_step(core_pattern, &at);
}

static void cores_boot(void)                       // before the audio and the timers, interrupts off
{
    check_fill(core_pattern);
    fm1_cpu1_bar_build(cores_build_id(__DATE__ " " __TIME__));   // another build's bar is lifted
    fm1_cpu1_start();
    cores_started = 1;
    screen_dirty = 1;                              // the first screen was built before this
}

static void cores_off(void)
{
    fm1_cpu1_stop();
    fm1_cpu1_on = 0;
}

static void cores_render(float *mono)              // one slice, in the audio interrupt
{
    int handed;
    if (!fm1_cpu1_on) {
        gb_render(mono, GB_BLOCK);
        return;
    }
    gb_render_lfo();                               // also deals the voices out
    handed = fm1_cpu1_run(core1_job, 0);
    gb_render_voices(mono, GB_BLOCK, handed ? 0 : -1);
    if (handed) {
        if (fm1_cpu1_wait()) {
            handed = 0;                            // retired: this slice goes without its share
        } else if (core_mem_errors) {
            fm1_cpu1_retire(FM1_CPU1_MISREAD);
            handed = 0;
        }
    }
    gb_render_finish(mono, handed ? core1_out : 0, GB_BLOCK);
    if (!fm1_cpu1_on)
        screen_dirty = 1;                          // the screen says so
}
