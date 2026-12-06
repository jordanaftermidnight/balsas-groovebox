// SPDX-License-Identifier: GPL-3.0-or-later
// Audio out: two halves of 128 stereo frames. The interrupt renders the free half in engine blocks.
// Included in main.c before anything that resets or updates, which must call audio_stop() first.
#define HALF_FRAMES 128u
#define HALF_WORDS (HALF_FRAMES * 2u)
#define BENCH_MAX 4              // the spare voices (8..11): voices 0..7 belong to the parts
#define BENCH_VOICE(i) (7 + (i))   // i = 1..BENCH_MAX

static int32_t abuf[2u * HALF_WORDS] __attribute__((aligned(4)));
static volatile uint8_t audio_on;
static volatile float audio_gain;                    // from the volume pot
static float audio_gain_now;
static volatile uint32_t load_us, worst_us, late_blocks;
static volatile int bench_n;                         // extra test voices sounding: 1 .. bench_n
static shed_t shed;
static void midi_poll(void);                         // midi.inc

void fm1_alnk0_irq(void)                             // via isr_alnk0 (bsp/chip/fm1_isr.S)
{
    uint8_t p = fm1_audio_pending();
    uint32_t t0, us, at, i;
    int32_t *o;
    float mono[GB_BLOCK];
    fm1_audio_ack_aux(p);
    if (!(p & FM1_AUDIO_HALF))
        return;
    audio_us += HALF_US;                             // the tempo's clock: it runs while muted too
    if (!audio_on) {
        fm1_audio_ack_half();
        return;
    }
    t0 = fm1_ticks();
    midi_poll();
    fx_tick();
    o = &abuf[fm1_audio_free_half() * HALF_WORDS];
    for (at = 0; at < HALF_FRAMES; at += GB_BLOCK) {
        float g = audio_gain_now, step = (audio_gain - g) * (0.25f / (float)GB_BLOCK);
        seq_slice();
        cores_render(mono);
        for (i = 0; i < GB_BLOCK; i++) {
            g += step;
            o[2u * (at + i)] = o[2u * (at + i) + 1u] = sample_to_dac(mono[i], g);
        }
        audio_gain_now = g;
    }
    fm1_audio_ack_half();
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;      // includes the timer interrupt that nests here
    load_us = (load_us * 31u + us) / 32u;
    if (us > worst_us)
        worst_us = us;
    if (us > HALF_US)
        late_blocks++;
    if (shed_step(&shed, us)) {                      // overload: the oldest drum hit goes first, then test voices
        if (gb_drum_active()) {
            gb_drum_stop_oldest();
        } else if (bench_n > 0) {
            gb_kill(BENCH_VOICE(bench_n));
            bench_n--;
        } else {
            gb_shed_voice();                         // then a synth voice: late audio crackles, which is worse
        }
    }
}
extern void isr_alnk0(void);

static void audio_init(void)                         // once, with interrupts off, before the vectors are locked
{
    fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3);
    audio_on = 1;
}

static void audio_stop(void)                         // before any update or reset
{
    if (audio_on) {                                  // fade first, or the cut is heard as a pop
        audio_gain = 0.f;
        fm1_delay_ms(25);
    }
    audio_on = 0;
    fm1_audio_stop();
}

static void audio_resume(void)                       // an update that came back without writing
{
    uint32_t i;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
    audio_on = 1;
    FM1_ALNK_CON0 |= 0x800u;
}

// For a flash write while nothing sounds: the DMA keeps running on a silent buffer and the interrupt writes
// nothing, so nothing has to be restarted afterwards.
static float gain_held;                              // the volume, while faded out for a write under echoes
static uint32_t muted_at, muted_ms;                  // for the console: how long the last write silenced
static void audio_mute(void)
{
    uint32_t i, f;
    if (gb_fx_ringing()) {                           // echoes sounding: fade, or the cut is heard as a click
        gain_held = audio_gain;
        audio_gain = 0.f;
        fm1_delay_ms(25);
    }
    muted_at = fm1_ticks();
    f = irq_save();
    audio_on = 0;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
    irq_restore(f);
}
static void audio_unmute(void)
{
    muted_ms = (fm1_ticks() - muted_at) / (1000u * FM1_TICKS_PER_US);
    audio_on = 1;
    if (gain_held > 0.f) {                           // the echoes carry on where they stopped, fading back in
        audio_gain = gain_held;
        gain_held = 0.f;
    }
}

// the engine is also touched by the audio interrupt: hold it off while changing notes and sounds
static void part_on(int part, int note, int velocity)
{
    uint32_t f = irq_save();
    if (!arp_note_in(part, note, velocity))
        gb_part_note_on(part, note, velocity);
    irq_restore(f);
}
static void part_off(int part, int note)
{
    uint32_t f = irq_save();
    if (!arp_note_out(part, note))
        gb_part_note_off(part, note);
    irq_restore(f);
}

static void bench_set(int n)
{
    uint32_t f;
    int i;
    n = n < 0 ? 0 : n > BENCH_MAX ? BENCH_MAX : n;
    f = irq_save();
    for (i = 1; i <= BENCH_MAX; i++) {
        if (i <= n && i > bench_n)
            gb_voice_on(BENCH_VOICE(i), 41 + i * 4, 100);
        else if (i > n && i <= bench_n)
            gb_voice_off(BENCH_VOICE(i));
    }
    bench_n = n;
    shed.over = 0;
    worst_us = 0;                                    // measure this setting
    irq_restore(f);
}
