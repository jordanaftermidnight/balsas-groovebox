// SPDX-License-Identifier: MPL-2.0
// USB serial commands; the output helpers are from felucca-bsp examples/hwtest/hwtest.c.
static void put(char c)
{
    if (!cdc.dtr || co_w - co_r >= CO_N)
        return;
    cdc_out[co_w % CO_N] = (uint8_t)c;
    RING_PUBLISH();
    co_w++;
}
static void puts_(const char *s) { while (*s) put(*s++); }
static void putd(const char *k, uint32_t v)
{
    char b[10];
    uint32_t n = 0;
    puts_(k);
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n)
        put(b[--n]);
    put(' ');
}
static void puthex(const char *k, uint32_t v)
{
    uint32_t i;
    puts_(k);
    for (i = 8; i--;)
        put("0123456789ABCDEF"[(v >> (4u * i)) & 15u]);
    put(' ');
}

static volatile float fpu_a = 1.5f, fpu_b = 3.0f;   // volatile: the sum is done on the FM-1, not by the compiler

static void status(void)
{
    puts_("gb id=" FELUCCA_ID " ver=" FM1_VERSION " ");
    putd("ms=", ms);
    puthex("btn=", fm1_in.buttons);
    puthex("keys=", fm1_in.notes);
    putd("failed=", guard.failed);
    putd("flash_ok=", flash_ok);
    putd("fpu=", (uint32_t)(int32_t)(fpu_a * fpu_b * 1000.f));
    putd("load=", load_us * 100u / HALF_US);
    putd("worst_us=", worst_us);
    putd("late=", late_blocks);
    putd("voices=", (uint32_t)gb_active());
    putd("bench=", (uint32_t)bench_n);
    putd("midi=", midi_count);
    putd("slot=", current_slot);
    putd("pending=", (uint32_t)pending.slot);
    putd("saves=", saves);
    putd("store_err=", store_err);
    putd("part=", (uint32_t)selected);
    putd("kit=", drum_kit);
    putd("kits=", kit_count);
    if (selected != MIDI_DRUMS) {
        uint32_t i;
        puts_("patch=");
        for (i = 0; i < SP_COUNT; i++)
            putd("", (uint32_t)*patch_field(selected, (int)i));
        putd("sound=", browse[selected].at);
        putd("changed=", browse[selected].changed);
    }
    putd("seq=", seq_running);
    putd("ticks=", seq_ticks);
    putd("undo=", history.count[0]);
    putd("redo=", history.count[1]);
    putd("ringing=", (uint32_t)gb_fx_ringing());
    putd("muted_ms=", muted_ms);
    putd("bpm=", (uint32_t)(tempo_bpm(&tempo) + 0.5f));
    putd("ext=", (uint32_t)tempo_external(&tempo, audio_us));
    putd("weight=", (uint32_t)gb_fx_weight_now());
    putd("cores=", fm1_cpu1_on ? 2u : 1u);
    putd("gave=", fm1_cpu1_gave_up);
    putd("jobs=", fm1_cpu1_mb.jobs);
    putd("memerr=", core_mem_errors);
    putd("stack=", fm1_cpu1_stack_used());
    putd("page=", panel.page);
    putd("key=", scaling.key);
    putd("scale=", scaling.scale);
    putd("mode=", scaling.mode);
    putd("oct=", (uint32_t)(oct.octave + 3));
    putd("draw_us=", draw_us_max);               // the longest redraw since the last look
    draw_us_max = 0;
    puts_("\r\n");
}

#ifndef FM1_DEBUG
#define FM1_DEBUG 0                                   // a release build: only p, c and h answer (tools/build.py --debug for the rest)
#endif

static void command(char c)
{
#if FM1_DEBUG
    if (c >= '0' && c <= '4') {                       // 0..4 extra voices, to measure the load
        bench_set(c - '0');
        return;
    }
    if (c == 'w') {                                  // test: how many voices' work the effects count as, 0..8
        uint32_t f, weight = ((uint32_t)gb_fx_weight_now() + 1u) % 9u;
        f = irq_save();
        gb_fx_weight((int)weight);
        worst_us = 0;                                // measure this setting
        irq_restore(f);
        putd("weight=", weight);
        puts_("\r\n");
        return;
    }
    if (c == 'A' || c == 'a') {                      // test: A puts an arpeggiator on every synth part (four notes held, fastest rate, chords, randomise); a ends them
        uint32_t f = irq_save();
        int p, n;
        for (p = 0; p < SQ_SYNTHS; p++) {
            arp_part_off(p);
            if (c == 'A') {
                arp_set_t *s = &arps[p];
                s->mode = AM_UPDN; s->rate = AL_THIRTYSECOND; s->octaves = 4; s->gate = 90; s->swing = 60; s->prob = 100;
                s->random = 50; s->latch = 0; s->chord = CH_MIN7;
                for (n = 0; n < 4; n++)
                    arp_press(s, 48 + 3 * n + p, 100);
            } else {
                arp_set_defaults(&arps[p].set);
            }
        }
        irq_restore(f);
        puts_(c == 'A' ? "arpeggiators on every part\r\n" : "arpeggiators off\r\n");
        return;
    }
    if (c == 'D' || c == 'E') {                      // test: D fills every step of every lane and starts; E empties and stops
        uint32_t f = irq_save();
        int t, s, l;
        sq_clear(&pattern);
        if (c == 'D') {
            for (t = 0; t < SQ_SYNTHS; t++)
                for (s = 0; s < SQ_STEPS; s++) {
                    sq_step_t *x = &pattern.synth[t][s];
                    x->count = t == SE_CHORD_TRACK ? SQ_NOTES : 1;
                    x->note[0] = (uint8_t)(36 + 7 * t + s % 12);
                    x->note[1] = (uint8_t)(x->note[0] + 4); x->note[2] = (uint8_t)(x->note[0] + 7); x->note[3] = (uint8_t)(x->note[0] + 11);
                    x->length = 20;
                    x->ratchet = (uint8_t)(s & 1 ? 4 : 1);                // the worst case: four locks, ratchets
                    x->lock[0].id = SP_CUTOFF; x->lock[0].value = (uint8_t)(40 + (s * 7) % 80);
                    x->lock[1].id = SP_RESONANCE; x->lock[1].value = (uint8_t)(20 + (s * 5) % 60);
                    x->lock[2].id = SP_TIMBRE; x->lock[2].value = (uint8_t)((s * 11) % 128);
                    x->lock[3].id = SP_COLOR; x->lock[3].value = (uint8_t)((s * 13) % 128);
                }
            for (s = 0; s < SQ_STEPS; s++)
                for (l = 0; l < SQ_LANES; l++)
                {
                    sq_hit_t *h = &pattern.drum[s][l];
                    h->velocity = (uint8_t)(70 + l * 5);
                    h->ratchet = (uint8_t)(s & 1 ? 4 : 1);
                    h->lock[0].id = D_TUNE; h->lock[0].value = (uint8_t)(30 + (s * 9) % 90);
                    h->lock[1].id = D_DECAY; h->lock[1].value = (uint8_t)(30 + (s * 6) % 90);
                }
            for (t = 0; t < SQ_TRACKS; t++)
                pattern.length[t] = 16;
        }
        irq_restore(f);
        seq_request = c == 'D' ? 1 : 2;
        puts_(c == 'D' ? "dense pattern, running\r\n" : "pattern empty, stopped\r\n");
        return;
    }
    if (c == 'W') {                                  // test: start the slowest-block figure again
        worst_us = 0;
        puts_("worst reset\r\n");
        return;
    }
    if (c == 'K') {                                   // test: spoil a word the second core checks; it should retire
        core_pattern[7] ^= 0x00200000u;
        puts_("second core: memory check spoiled\r\n");
        return;
    }
#endif
    switch (c) {
    case 'h':
#if FM1_DEBUG
        puts_("p status, c crash record, u update mode, r reboot, X crash test, Y late crash test, K second-core fallback test, w effects weight, W reset the slowest block, D dense pattern on, E off, A arpeggiators on, a off, 0-4 test voices\r\n");
#else
        puts_("p status, c crash record\r\n");
#endif
        break;
    case 'p':
        status();
        break;
    case 'c':
        if (fm1_crash.magic != FM1_CRASH_MAGIC) {
            puts_("no crash on record\r\n");
            break;
        }
        putd("count=", fm1_crash.count); putd("vec=", fm1_crash.vec); putd("up_ms=", fm1_crash.uptime_ms);
        puthex("pc=", fm1_crash.pc); puthex("rets=", fm1_crash.rets); puthex("emu=", fm1_crash.emu);
        puts_("\r\n");
        break;
#if FM1_DEBUG
    case 'u':
        puts_("UBOOT\r\n");
        go_update_mode();
        break;
    case 'r':
        puts_("reboot\r\n");
        go_reboot();
        break;
    case 'X':                                    // the next two boots crash; the third must be update mode
        puts_("crash test: two crashing boots, then update mode\r\n");
        guard_arm_crash(&guard, 0);
        go_reboot();
        break;
    case 'Y':                                    // the same, 3 s into the main loop
        puts_("late crash test: two boots crash after 3 s, then update mode\r\n");
        guard_arm_crash(&guard, 1);
        go_reboot();
        break;
#endif
    default:
        break;
    }
}

static void console_poll(void)
{
    while (ci_r != ci_w) {
        char c = (char)cdc_in[ci_r % CI_N];
        ci_r++;
        command(c);
    }
}
