// SPDX-License-Identifier: GPL-3.0-or-later
// The arpeggiators on the unit (arp.h): the note path of each synth part, their clock, and the chord a key can play on
// its own. Keys and MIDI notes come through arp_note_in / arp_note_out, in the audio interrupt or inside an irq_save
// stretch (nothing here calls irq_save). Included after midi.inc.
static uint8_t arp_direct[SQ_SYNTHS][16];             // notes the engine was given straight: bit n of the part's list
static uint8_t arp_chord_used[SQ_SYNTHS][128];        // the chord type + 1 that a key started on its own
static sq_clock_t arp_clock;
static sq_follow_t arp_follow;
static uint8_t arp_following, arp_idle = 1;
static uint32_t arp_own;                              // its own tick, while the sequencer is stopped

static int arp_alone_chords(int part) { return part == SE_CHORD_TRACK && !patches[SE_CHORD_TRACK].mono; }   // part 4, POLY

// 1: the arpeggiator or a chord took the note; 0: the caller plays it
static int arp_note_in(int part, int note, int velocity)
{
    arp_t *a;
    if (part < 0 || part >= SQ_SYNTHS || note < 0 || note > 127)
        return 0;
    a = &arps[part];
    if (a->set.mode != AM_OFF) {
        arp_direct[part][note >> 3] &= (uint8_t)~(1u << (note & 7));
        arp_press(a, note, velocity);
        return 1;
    }
    if (a->set.chord != CH_OFF && arp_alone_chords(part)) {
        uint8_t c[4];
        const int n = chord_notes(a->set.chord, note, c);
        int i;
        arp_direct[part][note >> 3] &= (uint8_t)~(1u << (note & 7));
        arp_chord_used[part][note] = (uint8_t)(a->set.chord + 1);
        for (i = 0; i < n; i++)
            gb_part_note_on(part, c[i], velocity);
        return 1;
    }
    arp_direct[part][note >> 3] |= (uint8_t)(1u << (note & 7));
    return 0;
}

// 1: taken; 0: the caller ends the note in the engine
static int arp_note_out(int part, int note)
{
    if (part < 0 || part >= SQ_SYNTHS || note < 0 || note > 127)
        return 0;
    if ((arp_direct[part][note >> 3] >> (note & 7)) & 1u) {
        arp_direct[part][note >> 3] &= (uint8_t)~(1u << (note & 7));
        return 0;
    }
    if (arp_chord_used[part][note]) {
        uint8_t c[4];
        const int n = chord_notes(arp_chord_used[part][note] - 1, note, c);
        int i;
        arp_chord_used[part][note] = 0;
        for (i = 0; i < n; i++)
            gb_part_note_off(part, c[i]);
        return 1;
    }
    if (arps[part].set.mode != AM_OFF) {
        arp_release(&arps[part], note);
        return 1;
    }
    return 0;
}

static void arp_play(int part, const arp_event_t *e, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (e[i].on)
            gb_part_note_on(part, e[i].note, e[i].velocity);
        else
            gb_part_note_off(part, e[i].note);
    }
}

static void arp_all_tick(uint32_t tick)
{
    int p;
    for (p = 0; p < SQ_SYNTHS; p++) {
        arp_event_t ev[4];
        if (!arp_active(&arps[p]))
            continue;
        arp_play(p, ev, arp_tick(&arps[p], tick, ev, 4));
    }
}

// Stopped sequencer: the arpeggiators tick at the tempo in use, locked to MIDI clock as the sequencer is
static void arp_free_slice(void)
{
    int ticks;
    if (!arps_active()) {
        arp_idle = 1;
        return;
    }
    if (arp_idle) {
        sq_clock_reset(&arp_clock);
        arp_following = 0;
        arp_idle = 0;
    }
    ticks = sq_clock_ticks(&arp_clock, tempo_bpm(&tempo), GB_BLOCK);
    if (tempo_external(&tempo, audio_us) && seq_sync != SYNC_OWN) {
        if (!arp_following) {
            sq_follow_reset(&arp_follow, tempo.clocks);
            arp_following = 1;
        }
        ticks = sq_follow(&arp_follow, tempo.clocks, ticks);
    } else {
        arp_following = 0;
    }
    for (; ticks > 0; ticks--)
        arp_all_tick(arp_own++);
}

// One part's arpeggiator and chords end, every note they started: inside an irq_save stretch or in the interrupt
static void arp_part_off(int part)
{
    arp_event_t ev[2];
    int i, n;
    if (part < 0 || part >= SQ_SYNTHS)
        return;
    n = arp_stop(&arps[part], ev, 2);
    arp_play(part, ev, n);
    for (i = 0; i < 128; i++)
        if (arp_chord_used[part][i]) {
            uint8_t c[4];
            const int k = chord_notes(arp_chord_used[part][i] - 1, i, c);
            int j;
            arp_chord_used[part][i] = 0;
            for (j = 0; j < k; j++)
                gb_part_note_off(part, c[j]);
        }
}

// The engine has been silenced already (panic, all sound off): forget everything, keep the settings
static void arp_reset_part(int part)
{
    arp_event_t ev[2];
    int i;
    if (part < 0 || part >= SQ_SYNTHS)
        return;
    arp_stop(&arps[part], ev, 2);
    for (i = 0; i < 128; i++)
        arp_chord_used[part][i] = 0;
    for (i = 0; i < 16; i++)
        arp_direct[part][i] = 0;
}
static void arp_reset_all(void)
{
    int p;
    for (p = 0; p < SQ_SYNTHS; p++)
        arp_reset_part(p);
}
