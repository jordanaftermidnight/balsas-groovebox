// SPDX-License-Identifier: GPL-3.0-or-later
// The sequencer on the unit (seq.h makes the events, stepedit.h edits). The audio interrupt owns the player and plays
// the events into the parts; the main loop edits the pattern inside one irq_save stretch at a time. The pattern lives in
// RAM only, for now. Included after fx.inc, before audio.inc.
static sq_pattern_t pattern;
static sq_player_t player;
static sq_clock_t seq_clock;
static stepedit_t stepedit;
static volatile uint8_t seq_request;                  // from the main loop: 1 start, 2 stop; taken by the interrupt
static volatile uint8_t seq_running;
static volatile uint32_t seq_ticks;

static void seq_init(void)
{
    sq_clear(&pattern);
    se_init(&stepedit);
    seq_running = seq_request = 0;
}

static void seq_play(const sq_event_t *e)             // in the audio interrupt, as MIDI notes are
{
    switch (e->kind) {
    case SQ_ON: gb_part_note_on(e->track, e->a, e->b); break;
    case SQ_OFF: gb_part_note_off(e->track, e->a); break;
    case SQ_HIT: gb_drum_hit(e->track, e->a); break;
    default: break;                                   // locks: the next step
    }
}

// Once for each 32 samples, before they are rendered
static void seq_slice(void)
{
    sq_event_t ev[SQ_MAX_EVENTS];
    int n, i, ticks;
    if (seq_request) {
        const uint8_t r = seq_request;
        seq_request = 0;
        if (r == 1 && !seq_running) {
            sq_start(&player, audio_us | 1u);
            sq_clock_reset(&seq_clock);
            seq_running = 1;
        } else if (r == 2 && seq_running) {
            n = sq_stop(&player, ev, SQ_MAX_EVENTS);
            for (i = 0; i < n; i++)
                seq_play(&ev[i]);
            seq_running = 0;
        }
    }
    if (!seq_running)
        return;
    for (ticks = sq_clock_ticks(&seq_clock, tempo_bpm(&tempo), GB_BLOCK); ticks > 0; ticks--) {
        n = sq_tick(&player, &pattern, ev, SQ_MAX_EVENTS);
        for (i = 0; i < n; i++)
            seq_play(&ev[i]);
        seq_ticks++;
    }
}

// a panic (and all sound off) stops the sequencer too: its notes are gone, so it must not go on
static void seq_panic(void)
{
    gb_panic();
    seq_request = 2;
}
