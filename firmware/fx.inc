// SPDX-License-Identifier: GPL-3.0-or-later
// The shared effects on the unit: their memory above the app's RAM, their settings, and the tempo the delay follows.
// Included after cores.inc, before audio.inc.
#ifndef FX_REVERB_ON_ONE_CORE
#define FX_REVERB_ON_ONE_CORE 0                  // not until it is measured to fit
#endif

static uint32_t fx_mem[(FX_MEM_BYTES + 3u) / 4u] __attribute__((section(".pool"), aligned(32)));
static uint8_t fx_now[FX_COUNT];                 // the panel's settings (engine/fx.h)
static tempo_t tempo;                            // the audio interrupt feeds it; the main loop holds that off
static volatile uint32_t audio_us;               // time as the audio counts it: one half's length each time
static float delay_set;                          // seconds the engine was last given
static volatile uint8_t delay_playing;           // the note value in use (shorter when the one set exceeds 3 s)

static void fx_apply(void)                       // from the main loop, and at boot
{
    uint32_t f = irq_save();
    gb_fx_set(fx_now);
    gb_drum_fx(fx_now[FX_DRUM_REVERB], fx_now[FX_DRUM_CHORUS]);
    irq_restore(f);
}

static void fx_init(void)                        // after gb_init, which forgets the memory
{
    uint32_t i;
    gb_fx_memory(fx_mem);
    for (i = 0; i < FX_COUNT; i++)
        fx_now[i] = FX_DEFAULT[i];
    tempo_init(&tempo, BPM_DEFAULT);
    fx_apply();
}

// In the audio interrupt, after the MIDI: the delay time follows the tempo; one core carries no reverb.
static void fx_tick(void)
{
    int playing;
    float s;
    tempo_idle(&tempo, audio_us);
    s = tempo_delay_seconds(tempo_bpm(&tempo), fx_now[FX_TIME], &playing);
    if (s > delay_set * 1.001f || s < delay_set * 0.999f) {
        gb_fx_delay_seconds(s);
        delay_set = s;
    }
    delay_playing = (uint8_t)playing;
    gb_fx_reverb_allow(fm1_cpu1_on || FX_REVERB_ON_ONE_CORE);
}

// Notes, drum hits or effect tails: a kit upload waits for all of them (saves have their own rules, store.h).
static int sound_busy(void) { return gb_active() || gb_fx_ringing(); }
