// SPDX-License-Identifier: GPL-3.0-or-later
// The sequencer on the unit (seq.h makes the events, stepedit.h edits). The audio interrupt owns the player and plays
// the events into the parts; the main loop edits the pattern inside one irq_save stretch at a time. The pattern lives in
// RAM only, for now. Included after fx.inc, before audio.inc.
// Two pattern buffers: the one that plays (and that everything edits) and the idle one, where the song chain unpacks the next
// pattern; a switch on the bar line is a change of pointer, not a copy. `pattern` is the one that plays.
static sq_pattern_t pattern_buf_[2];
static sq_pattern_t *volatile pattern_p = &pattern_buf_[0];
#define pattern (*pattern_p)
static sq_pattern_t *pattern_idle(void) { return pattern_p == &pattern_buf_[0] ? &pattern_buf_[1] : &pattern_buf_[0]; }
static sq_player_t player;
static sq_clock_t seq_clock;
static lockmix_t lockmix;                             // the locks in force, laid over the sounds (seqlocks.inc)
static void seq_apply_locks(void);
// whoever sets a sound while locks are in force asks for them to be laid over it again (patches.h, drums.inc)
#define PATCH_LOCKED(part) (lockmix.dirty |= (uint16_t)(1u << (part)))
static volatile uint16_t seq_unlock;                  // lanes whose steps were edited: their locks are let go (set with interrupts off)
// the track the main loop has edited (0..4, or SQ_DRUMS for the eight drum lanes); call inside an irq_save stretch
static void seq_release_locked(int track) { seq_unlock |= track >= SQ_DRUMS ? 0x1FE0u : (uint16_t)(1u << track); }
static stepedit_t stepedit;
static volatile uint8_t seq_request;                  // from the main loop: 1 start, 2 stop, 4 start with the count-in; taken by the interrupt
static volatile uint8_t seq_running;
// The song chain (song.h). The audio interrupt follows it from bar to bar; the main loop (songrun.inc) brings the next pattern.
static uint8_t song_cur;                              // the song page's cursor
static song_t song;                                   // the chain of the loaded set; the main loop edits it inside an irq_save stretch
static songplay_t songp;                              // where the player is in it (the interrupt's)
static volatile uint8_t song_run;                     // a chain is playing
static volatile uint8_t song_wait;                    // ... and waits for the main loop to bring its first pattern
static volatile uint8_t song_want;                    // the bank slot (1..16) of that first pattern
static volatile uint8_t song_switched;                // a pattern took over: the main loop tidies its screen state
static volatile uint16_t song_used;                   // which bank places hold a pattern (a copy of bankpat_used for the interrupt)
static volatile uint8_t next_ready;                   // pattern_next holds the unpacked pattern of entry next_idx
static volatile int8_t next_idx;
static volatile uint8_t song_gen;                     // counts the starts, stops and loads: the main loop drops what it prepared for an older one
// (the next pattern is built in pattern_idle() by the main loop only while next_ready is 0; the interrupt then makes it the one that plays)
#ifdef FM1_HARNESS
static uint32_t h_switch_tick[16];
static int h_switches;
#endif
static int song_service(uint32_t now);                // songrun.inc
static volatile uint8_t countin_bars;                 // 0 off, 1 or 2: the bars counted before a recording starts (saved; countin.h)
static volatile countin_t ci;                          // the count itself: the audio interrupt owns it
#ifdef FM1_HARNESS
static uint32_t h_clicks[2];
#endif
#define COUNT_CLICK_LANE 7                            // the kit's last lane (the rim) is the click
static uint8_t pat_buf[PAT_PAYLOAD];                  // packed patterns on their way to or from the flash (main loop only)
static pu_t pat_undo;                                 // the pattern before the last load, init or clear
static volatile uint32_t pattern_edits;               // counts every change to the pattern, for the autosave
static uint8_t pattern_unsaved;
static uint8_t seq_sync = SYNC_CLOCK;                 // SYNC_OWN, SYNC_CLOCK or SYNC_START
static void pattern_touched(void) { pattern_edits++; pattern_unsaved = 1; }
static seqrec_t seqrec;                               // REC: armed, step record cursor, the record mode (free: keeping your timing)
static volatile uint32_t seq_ticks;

static arp_t arps[SQ_SYNTHS];                         // each synth part's arpeggiator (arp.inc)

static void seq_init(void)
{
    int p;
    for (p = 0; p < SQ_SYNTHS; p++)
        arp_init(&arps[p], 0x1234567u + (uint32_t)p * 7919u);   // before the saved settings come in
    sq_clear(&pattern);
    se_init(&stepedit);
    seq_running = seq_request = 0;
    ci.on = 0;
    seqrec.cursor = seqrec.armed = seqrec.step_mode = seqrec.mode = 0;
}

static void seq_play(const sq_event_t *e)             // in the audio interrupt, as MIDI notes are
{
    switch (e->kind) {
    case SQ_ON: gb_part_note_on(e->track, e->a, e->b); break;
    case SQ_OFF: gb_part_note_off(e->track, e->a); break;
    case SQ_HIT: gb_drum_hit(e->track, e->a); break;
    case SQ_LOCK: lm_lock(&lockmix, e->track, e->a, e->b); break;      // applied once for each slice
    case SQ_UNLOCK: lm_unlock(&lockmix, e->track, e->a); break;
    default: break;
    }
}

// Notes, drum hits, or a running sequencer: nothing is written to the flash meanwhile (the mute stops the pattern too)
static int arps_active(void)
{
    int p;
    for (p = 0; p < SQ_SYNTHS; p++)
        if (arp_active(&arps[p]))
            return 1;
    return 0;
}
static uint8_t arp_idle = 1;                          // no arp is running: its own clock starts afresh (arp.inc)
static void arps_restart(void)                        // the tick they count in has changed: they realign
{
    int p;
    for (p = 0; p < SQ_SYNTHS; p++)
        arp_realign(&arps[p]);
}
static void arp_all_tick(uint32_t tick);              // arp.inc
static void arp_free_slice(void);
static void arp_reset_all(void);
static int arp_note_in(int part, int note, int velocity);
static int arp_note_out(int part, int note);
static void arp_part_off(int part);
static void arp_reset_part(int part);
static int music_on(void) { return gb_active() || seq_running || ci.on || arps_active(); }
// ... and effect tails: a kit upload waits for all of them (saves have their own rules, store.h)
static int sound_busy(void) { return music_on() || gb_fx_ringing(); }

static sq_follow_t seq_follow;                        // following MIDI clock: the ticks held to its clocks
static uint8_t seq_following;

// The ticks of this slice: from the tempo, or from the MIDI clock when it leads (never drifting from it)
static int seq_pull_ticks(void)
{
    int ticks = sq_clock_ticks(&seq_clock, tempo_bpm(&tempo), GB_BLOCK);
    if (tempo_external(&tempo, audio_us) && seq_sync != SYNC_OWN) {
        if (!seq_following) {
            sq_follow_reset(&seq_follow, tempo.clocks);
            seq_following = 1;
        }
        ticks = sq_follow(&seq_follow, tempo.clocks, ticks);
    } else {
        seq_following = 0;
    }
    return ticks;
}

// How long the pattern's bar is: its longest lane, in ticks (a pattern with no lane on counts four beats)
static uint32_t pattern_bar_ticks(void)
{
    int t, longest = 0;
    for (t = 0; t < SQ_TRACKS; t++)
        if (pattern.length[t] > longest)
            longest = pattern.length[t];
    return longest ? (uint32_t)longest * SQ_STEP_TICKS : 4u * 96u;
}

// At the start of a tick, in the audio interrupt: if the bar is over, the next bar of the entry, or the next entry's pattern.
static void song_bar_check(sq_event_t *ev)
{
    int another, i, slot = 0, n, k;
    if (songp.ticks < pattern_bar_ticks())
        return;
    i = songplay_peek(&songp, &song, song_used, &another);
    if (!another) {                                   // more bars of this entry: the pattern simply goes round
        songp.left--;
        songp.ticks = 0;
        return;
    }
    songp.ticks = 0;
    if (i < 0 || !next_ready || next_idx != i) {      // not ready, or the chain changed under us: this pattern once more
        songp.left = 1;
        next_ready = 0;                               // what was brought is not what is wanted now: the main loop brings it again
        return;
    }
    n = sq_switch(&player, ev, SQ_MAX_EVENTS);
    for (k = 0; k < n; k++)
        seq_play(&ev[k]);
    pattern_p = pattern_idle();                       // the next pattern plays from here on
    songplay_bar(&songp, &song, song_used, &slot);
    next_ready = 0;
    song_switched = 1;
    pattern_touched();
#ifdef FM1_HARNESS
    if (h_switches < 16)
        h_switch_tick[h_switches++] = player.tick;
#endif
}

static void seq_begin_play(void)
{
    const int first = songplay_begin(&songp, &song, song_used);   // a chain: the main loop brings the first pattern, then it runs
    ci.on = 0;
    song_gen++;
    song_run = first > 0;
    song_wait = first > 0;
    song_want = (uint8_t)first;
    next_ready = 0;
    sq_start(&player, audio_us | 1u);
    arps_restart();
    sq_clock_reset(&seq_clock);
    lm_clear(&lockmix);
    seq_following = 0;
    seq_running = 1;
}

static void seq_slice_run(void)
{
    sq_event_t ev[SQ_MAX_EVENTS];
    int n, i, ticks;
    if (seq_request) {
        const uint8_t r = seq_request;
        seq_request = 0;
        if (r == 3 && seq_running) {                      // started again by Push: from the top
            n = sq_stop(&player, ev, SQ_MAX_EVENTS);
            for (i = 0; i < n; i++)
                seq_play(&ev[i]);
            seq_running = 0;
            song_run = song_wait = 0;
            song_gen++;
            arps_restart();
        }
        if (r == 4 && !seq_running && !ci.on && countin_bars) {       // recording: one or two bars first
            ci_begin((countin_t *)&ci, countin_bars);
            sq_clock_reset(&seq_clock);
            seq_following = 0;
        } else if ((r == 1 || r == 3 || r == 4) && !seq_running) {
            seq_begin_play();                             // (also ends a count that a Push start overtakes)
        } else if (r == 2 && ci.on) {
            ci_cancel((countin_t *)&ci);                  // PLAY, a stop or a panic during the count
        } else if (r == 2 && seq_running) {
            n = sq_stop(&player, ev, SQ_MAX_EVENTS);
            for (i = 0; i < n; i++)
                seq_play(&ev[i]);
            seq_running = 0;
            song_run = song_wait = 0;
            song_gen++;
            arps_restart();                           // they count their own ticks again
        }
    }
    if (seq_unlock) {
        const uint16_t lanes = seq_unlock;
        seq_unlock = 0;
        for (i = 0; i < SQ_SYNTHS + SQ_LANES; i++)
            if ((lanes >> i) & 1u) {
                n = sq_unlock_lane(&player, i, ev, SQ_MAX_EVENTS);
                for (int k = 0; k < n; k++)
                    seq_play(&ev[k]);
            }
    }
    if (ci.on) {                                          // counting in: clicks on the beats, then the pattern from step 1
        ticks = seq_pull_ticks();
        for (; ticks > 0 && ci.on; ticks--) {
            int click;
            const int end = ci_tick((countin_t *)&ci, &click);
            if (click) {
                gb_drum_hit(COUNT_CLICK_LANE, click == 2 ? 127 : 90);
#ifdef FM1_HARNESS
                h_clicks[click - 1]++;                  // the host tests count them
#endif
            }
            if (end) {
                seq_begin_play();
                break;
            }
        }
        return;
    }
    if (!seq_running)
        return;
    if (song_wait)
        return;                                       // the chain's first pattern is on its way: no tick yet, and none owed
    ticks = seq_pull_ticks();
    for (; ticks > 0; ticks--) {
        const uint32_t at = player.tick;
        if (song_run)
            song_bar_check(ev);
        n = sq_tick(&player, &pattern, ev, SQ_MAX_EVENTS);
        for (i = 0; i < n; i++)
            seq_play(&ev[i]);
        if (song_run)
            songp.ticks++;
        arp_all_tick(at);                         // the arpeggiators count the sequencer's ticks while it runs
        seq_ticks++;
    }
}

// Once for each 32 samples, before they are rendered
static void seq_slice(void)
{
    seq_slice_run();
    if (!seq_running)
        arp_free_slice();                             // stopped: they keep their own clock
    seq_apply_locks();
}

// a panic (and all sound off) stops the sequencer too: its notes are gone, so it must not go on
static void seq_panic(void)
{
    gb_panic();
    arp_reset_all();
    seq_request = 2;
    seqrec.cursor = 0;
}
