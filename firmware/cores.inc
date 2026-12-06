// SPDX-License-Identifier: GPL-3.0-or-later
// The second core runs the effects and its share of the sounding voices of each slice (bsp/chip/fm1_cpu1.h runs it).
// The first core takes the other voices and the drums, so the more the effects weigh the more voices it gets. A job refused or
// late, a fault of its own or a wrong word in its memory check turns it off until the unit is switched off, and the
// first core carries on alone. It is held before an update, a restart or a fault report.
static float core1_out[GB_BLOCK] __attribute__((aligned(32)));
static float core1_wet[GB_BLOCK] __attribute__((aligned(32)));    // the effects' sound of this slice
static uint32_t core_pattern[CHECK_WORDS] __attribute__((aligned(32)));
static volatile uint32_t core_mem_errors;
static mend_t mend;
static uint8_t cores_started;                      // cores_boot has run: only then can the second core be missing

static void core1_job(uint32_t arg)                // on the second core
{
    static uint32_t at;
    (void)arg;
    gb_render_effects(core1_wet, GB_BLOCK);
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
    int handed, lost = 0;
    const float *wet = core1_wet;
    if (!fm1_cpu1_on) {
        gb_render(mono, GB_BLOCK);
        mend_slice(&mend, mono, GB_BLOCK, 0);
        return;
    }
    gb_render_lfo();                               // also deals the voices out
    handed = fm1_cpu1_run(core1_job, 0);
    if (!handed) {                                 // refused: this core does it all
        if (fm1_cpu1_on)
            fm1_cpu1_retire(FM1_CPU1_LATE);        // a job still outstanding would share the effects with us: hold it
        gb_render_effects(core1_wet, GB_BLOCK);
    }
    gb_render_voices(mono, GB_BLOCK, handed ? 0 : -1);
    if (handed) {
        if (fm1_cpu1_wait()) {                     // retired (and held): this slice goes without its work
            handed = 0;
            wet = 0;
            lost = 1;
        } else if (core_mem_errors) {
            fm1_cpu1_retire(FM1_CPU1_MISREAD);
            handed = 0;
            wet = 0;
            lost = 1;
        }
    }
    gb_render_finish(mono, handed ? core1_out : 0, wet, GB_BLOCK);
    mend_slice(&mend, mono, GB_BLOCK, lost);
    if (!fm1_cpu1_on)
        screen_dirty = 1;                          // the screen says so
}
