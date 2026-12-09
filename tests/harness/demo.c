// SPDX-License-Identifier: GPL-3.0-or-later
// The demo: the firmware's own wiring and engine play a short performance on the Mac. It writes
//   OUT/audio.wav       the instrument's output (16-bit stereo, 44.1 kHz), as the DAC would get it
//   OUT/frames/N.ppm    the screen, 15 frames a second (what view_build makes, drawn by view_draw)
//   OUT/captions.tsv    start in ms, the controls to light, the caption (a line "#chapter" starts a chapter)
// tools/make_demo.py turns them into MP4 and MP3. Only the public kit (made by code) is used.
#define FM1_HARNESS 1
#define section(x)
#include "../../firmware/main.c"
#include "helpers.inc"

static uint16_t fb[240][240];
static void d_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) {
    for (uint32_t j = y; j < y + h && j < 240; j++) for (uint32_t i = x; i < x + w && i < 240; i++) fb[j][i] = c;
}
static void d_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p) {
    for (uint32_t j = 0; j < h && y + j < 240; j++) for (uint32_t i = 0; i < w && x + i < 240; i++) fb[y + j][x + i] = p[j * w + i];
}

static char out[300];
static FILE *caps, *frames_log;
static int16_t *pcm;
static size_t pcm_n, pcm_cap;
static long halves;
static int frame_no;
#define HALF_MS (128.0 * 1000.0 / 44100.0)

static void frame(void) {
    char path[400];
    view_t v, shown;
    memset(fb, 0, sizeof fb);
    memset(&shown, 0, sizeof shown);
    view_build(&v);
    view_draw(&shown, &v, 1, d_rect, d_blit);
    {                                                              // the lights as the firmware makes them, and how far the knobs were turned
        leds_t L;
        leds_state(&L);
        fprintf(frames_log, "%d\t%llx\t%llx\t", frame_no, (unsigned long long)L.lit, (unsigned long long)L.glow);
        for (int e = 0; e < 7; e++) fprintf(frames_log, "%ld%s", h_enc_sum[e], e < 6 ? "," : "\n");
    }
    snprintf(path, sizeof path, "%s/frames/%05d.ppm", out, frame_no++);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n240 240\n255\n");
    for (int y = 0; y < 240; y++) for (int x = 0; x < 240; x++) {
        const uint16_t c = fb[y][x];
        fputc(((c >> 11) & 31) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}
static void after_half(void) {
    const int32_t *o = &abuf[(h_free_half ^ 1) * HALF_WORDS];     // the half the interrupt just filled
    if (pcm_n + HALF_WORDS > pcm_cap) { pcm_cap = pcm_cap ? pcm_cap * 2 : 1 << 20; pcm = realloc(pcm, pcm_cap * sizeof *pcm); }
    for (unsigned i = 0; i < HALF_WORDS; i++) pcm[pcm_n++] = (int16_t)(o[i] >> 8);      // 24 bits to 16
    halves++;
    if (halves % 23 == 0) frame();                                 // 23 halves: 66.8 ms
}
static void run_s(double s) { h_poll((uint32_t)(s * 1000.0 + 0.5)); }
static void caption(const char *lights, const char *text) { fprintf(caps, "%.0f\t%s\t%s\n", halves * HALF_MS, lights, text); }
static void chapter(const char *name) { fprintf(caps, "%.0f\t#chapter\t%s\n", halves * HALF_MS, name); }

static void demo_part(int key) {                                   // EDIT + a black key: the part (3 OP2, 5 OP3, 8 OP4, 10 OP5, 1 drums)
    fm1_in.buttons |= 1u << BT_EDIT;
    h_key(key, 1);
    h_key(key, 0);
    fm1_in.buttons &= ~(1u << BT_EDIT);
    h_poll(30);
}
static void note(int part, int n, int vel, double len_s) { part_on(part, n, vel); run_s(len_s); part_off(part, n); }
static void tempo_bpm_set(int bpm) { uint32_t f = irq_save(); tempo_set(&tempo, bpm); irq_restore(f); }
static void pattern_demo(int pad) {
    uint32_t f = irq_save();
    sq_clear(&pattern);
    for (int t = 0; t < SQ_TRACKS; t++) pattern.length[t] = 16;
    const int kick[] = {0, 6, 8, 11}, snare[] = {4, 12}, chat[] = {0, 2, 4, 6, 8, 10, 12, 14}, ohat[] = {14};
    for (unsigned i = 0; i < 4; i++) pattern.drum[kick[i]][0].velocity = 112;
    for (unsigned i = 0; i < 2; i++) { pattern.drum[snare[i]][1].velocity = 104; pattern.drum[snare[i]][4].velocity = 70; }
    for (unsigned i = 0; i < 8; i++) { pattern.drum[chat[i]][2].velocity = (uint8_t)(i % 2 ? 60 : 84); }
    pattern.drum[ohat[0]][3].velocity = 80;
    const int bs[] = {0, 3, 6, 8, 11, 14}, bn[] = {45, 45, 48, 43, 45, 52};
    for (unsigned i = 0; i < 6; i++) { sq_step_t *x = &pattern.synth[0][bs[i]]; x->count = 1; x->note[0] = (uint8_t)bn[i]; x->length = 14; x->velocity = 105; }
    const int ls[] = {2, 5, 7, 10, 13}, ln[] = {69, 72, 76, 72, 67};
    for (unsigned i = 0; i < 5; i++) { sq_step_t *x = &pattern.synth[1][ls[i]]; x->count = 1; x->note[0] = (uint8_t)ln[i]; x->length = 20; x->velocity = 92; }
    if (pad) {
        sq_step_t *x = &pattern.synth[2][0]; x->count = 3; x->note[0] = 57; x->note[1] = 60; x->note[2] = 64; x->length = 90; x->velocity = 80;
        x = &pattern.synth[2][8]; x->count = 3; x->note[0] = 53; x->note[1] = 57; x->note[2] = 60; x->length = 90; x->velocity = 80;
    }
    pattern_touched();
    irq_restore(f);
}

static void tour(void) {
    chapter("KEYS");
    selected = 2; panel.page = PG_HOME;
    caption("", "Balsas Groovebox for the M-VAVE FM-1: six synth parts and eight drum lanes");
    run_s(1.6);
    caption("EDIT,OP4", "EDIT + OP4 chooses part 4, four voices");
    demo_part(8);
    caption("K1,K2,K3,K4", "K1 to K4: cutoff, resonance, morph, width");
    { const int ch[][3] = {{57, 60, 64}, {53, 57, 60}}; for (int c = 0; c < 2; c++) { for (int k = 0; k < 3; k++) part_on(2, ch[c][k], 96); h_turn(EN_K1, 3); run_s(1.5); for (int k = 0; k < 3; k++) part_off(2, ch[c][k]); run_s(0.3); } }
    chapter("DRUMS");
    caption("EDIT,OP1", "EDIT + OP1: the drums. The first eight white keys are the lanes");
    demo_part(1);
    { const int lanes[] = {0, 1, 2, 2, 4, 0, 1, 3}; static const int white[8] = {0, 2, 4, 6, 7, 9, 11, 12};
      for (int i = 0; i < 8; i++) { gb_drum_hit(lanes[i], 100); (void)white; run_s(0.32); } }
    caption("K1,K2,K3,K4", "K1 to K4 shape the lane you hit last: level, tune, decay, filter");
    h_turn((EN_K1 + 1), 5); gb_drum_hit(0, 110); run_s(0.7); h_turn((EN_K1 + 1), -10); gb_drum_hit(0, 110); run_s(0.9);

    chapter("SEQUENCER");
    pattern_demo(1);
    demo_part(8);
    h_press(BT_SEQ);
    caption("SEQ", "SEQ: the white keys are the 16 steps of a page");
    run_s(1.0);
    caption("PLAY", "PLAY runs the pattern: drums, bass, lead, pad");
    h_press(BT_PLAY);
    run_s(9.6);
    caption("SEQ,KEY14,K1", "Hold a step and turn K1 to K4: a lock for that step only");
    h_key(14, 1);                                                  // the key of step 9 held: the pad chord is there
    h_turn(EN_K1, -8);
    run_s(2.4);
    h_key(7, 0);
    run_s(4.8);

    chapter("ARP");
    pattern_demo(0);
    h_press(BT_SEQ);
    h_press(BT_ARP);
    caption("ARP", "ARP: an arpeggiator on every synth part. K1 is the mode");
    h_turn(EN_K1, 3); h_turn((EN_K1 + 1), -1); h_turn((EN_K1 + 2), 1);
    run_s(0.8);
    { const int ch[] = {57, 60, 64}; for (int k = 0; k < 3; k++) part_on(2, ch[k], 96);
      run_s(4.8);
      caption("ARP,K1,K2,K3,K4", "Rate, octaves and gate: the held keys play as an arpeggio");
      h_turn((EN_K1 + 2), 1); h_turn((EN_K1 + 3), -3);
      run_s(4.8);
      for (int k = 0; k < 3; k++) part_off(2, ch[k]); run_s(1.0); }

    chapter("EFFECTS");
    h_press(BT_ARP);
    h_press(BT_FX);
    caption("FX,K1,K2,K3", "FX: how much of this part goes to the delay, reverb and chorus");
    h_turn(EN_K1, 4);
    run_s(2.4);
    h_press(BT_PLAY);
    caption("PLAY", "PLAY and STOP, from any page");
    run_s(0.4); h_press(BT_PLAY);
    part_on(2, 69, 100); run_s(0.5); part_off(2, 69); run_s(3.6);
    caption("", "Balsas Groovebox. jordanaftermidnight.com/balsas/fm-1");
    run_s(2.4);
}

static void song_tour(void) {
    const double bar = 384.0 / (96.0 * DEMO_TEMPO / 60.0);          // seconds
    chapter("SONG");
    selected = 2; panel.page = PG_HOME;
    caption("", "Balsas Groovebox: a demo song. Old console game, breakbeat");
    run_s(1.4);
    caption("SEL,SEQ", "SEL + SEQ: the song page. A chain of patterns, each with its bars");
    fm1_in.buttons |= 1u << BT_SEL; h_press(BT_SEQ); fm1_in.buttons &= ~(1u << BT_SEL); h_poll(30);
    run_s(2.2);
    caption("K3", "K3 to the right on an empty chain brings the demo song");
    h_turn(EN_K1 + 2, 1);
    run_s(2.6);
    caption("HOME,PLAY", "PLAY: the chain runs. D1 the beat, D2 the break, D3 the tune, D4 the drop");
    h_press(BT_HOME);
    h_press(BT_PLAY);
    run_s(bar * 1.0);
    caption("PLAY", "D2: syncopated kick, ghost snares, offbeat stabs");
    run_s(bar * 2.0);
    caption("PLAY", "D3: the break turned round, a tune on top");
    run_s(bar * 2.0);
    caption("PLAY", "D4: the drop, a roll into the next round");
    run_s(bar * 1.0);
    caption("SEL,SEQ", "The song page follows the entry that plays");
    fm1_in.buttons |= 1u << BT_SEL; h_press(BT_SEQ); fm1_in.buttons &= ~(1u << BT_SEL); h_poll(30);
    run_s(bar * 4.0);
    caption("HOME", "Round again, as long as you like");
    h_press(BT_HOME);
    run_s(bar * 4.0);
    h_press(BT_PLAY);
    run_s(2.5);
    caption("", "Balsas Groovebox. jordanaftermidnight.com/balsas/fm-1");
    run_s(2.0);
}


/* A dubstep beat, 32 steps (two bars) at 140 BPM, half-time: kick, snare on beat 3 of each bar, a sub bass under a wobble
   made of one cutoff lock for every sixteenth, a stab. Drums: CLUB kit. */
static void pattern_dub(void) {
    static const int white[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    (void)white;
    uint32_t f = irq_save();
    sq_clear(&pattern);
    for (int t = 0; t < SQ_TRACKS; t++) pattern.length[t] = 32;
    pattern.swing = 50;
    const int kick[] = {0, 3, 10, 16, 19, 26, 28}, snare[] = {8, 24}, clap[] = {8, 24, 31}, rim[] = {14, 30};
    for (unsigned i = 0; i < sizeof kick / sizeof *kick; i++) pattern.drum[kick[i]][0].velocity = (uint8_t)(i % 3 == 1 ? 96 : 118);
    for (unsigned i = 0; i < 2; i++) pattern.drum[snare[i]][1].velocity = 120;
    for (unsigned i = 0; i < 3; i++) pattern.drum[clap[i]][4].velocity = (uint8_t)(i == 2 ? 70 : 100);
    for (unsigned i = 0; i < 2; i++) pattern.drum[rim[i]][7].velocity = 80;
    for (int s = 0; s < 32; s++) pattern.drum[s][2].velocity = (uint8_t)(s % 4 == 0 ? 74 : s % 2 == 0 ? 56 : 34);   /* closed hat on every sixteenth */
    pattern.drum[14][3].velocity = 84; pattern.drum[30][3].velocity = 84; pattern.drum[0][6].velocity = 90;            /* open hats, a crash on the one */
    for (int s = 28; s < 32; s++) { pattern.drum[s][5].velocity = (uint8_t)(90 + (s - 28) * 8); pattern.drum[s][5].ratchet = 2; }   /* a tom roll at the end */
    /* the sub: part 2 */
    static const struct { int step, note, len; } sub[] = {{0, 29, 180}, {10, 32, 110}, {16, 29, 180}, {26, 27, 110}};
    for (unsigned i = 0; i < sizeof sub / sizeof *sub; i++) {
        sq_step_t *x = &pattern.synth[0][sub[i].step]; x->count = 1; x->note[0] = (uint8_t)sub[i].note; x->length = (uint8_t)sub[i].len; x->velocity = 118;
    }
    /* the wobble: part 3, a note on every sixteenth with its own cutoff and timbre: a slow wub in bar one, a fast one in bar two */
    static const int slow[4] = {22, 58, 104, 58}, fast[2] = {30, 112};
    for (int s = 0; s < 32; s++) {
        int note = s < 8 ? 41 : s < 16 ? 44 : s < 24 ? 41 : s < 28 ? 48 : 46;
        const int cut = s < 16 ? slow[s % 4] : fast[s % 2];
        sq_step_t *x = &pattern.synth[1][s];
        if (s == 8 || s == 24) { x->count = 0; continue; }                       /* a hole on each snare */
        x->count = 1; x->note[0] = (uint8_t)note; x->length = 22; x->velocity = 112;
        x->lock[0].id = SP_CUTOFF; x->lock[0].value = (uint8_t)cut;
        x->lock[1].id = SP_TIMBRE; x->lock[1].value = (uint8_t)(s < 16 ? 50 + cut / 3 : 100 - cut / 2);
    }
    /* a stab: part 4, on the and of two in each bar */
    static const int stab[] = {11, 27};
    for (unsigned i = 0; i < 2; i++) {
        sq_step_t *x = &pattern.synth[2][stab[i]]; x->count = 3; x->note[0] = 53; x->note[1] = 56; x->note[2] = 60; x->length = 20; x->velocity = 96;
    }
    pattern_touched();
    irq_restore(f);
}

static void dub_tour(void) {
    static const int white[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    const double step_s = 60.0 / 140.0 / 4.0;
    char lights[80];
    int i;
    chapter("DUBSTEP");
    tempo_bpm_set(140);
    kit_select(1);                                                       /* CLUB */
    /* sounds: a sub, a folded growl, a dark stab */
    patch_change(0, SP_CUTOFF, 44); patch_change(0, SP_RESONANCE, 16); patch_change(0, SP_SUSTAIN, 127); patch_change(0, SP_DECAY, 127);
    patch_change(1, SP_SHAPE, 2); patch_change(1, SP_RESONANCE, 78); patch_change(1, SP_ATTACK, 0); patch_change(1, SP_SUSTAIN, 120); patch_change(1, SP_RELEASE, 24);
    patch_change(1, SP_SEND_DELAY, 28); patch_change(1, SP_SEND_REVERB, 18);
    patch_change(2, SP_CUTOFF, 70); patch_change(2, SP_RESONANCE, 30); patch_change(2, SP_ATTACK, 0); patch_change(2, SP_DECAY, 40); patch_change(2, SP_SUSTAIN, 10);
    patch_change(2, SP_SEND_DELAY, 45); patch_change(2, SP_SEND_REVERB, 55);
    fx_now[FX_FEEDBACK] = 62; fx_apply();
    selected = 1; panel.page = PG_HOME;
    pattern_dub();
    h_press(BT_SEQ);
    caption("SEQ", "32 steps, 140 BPM. SELECT turns the page");
    run_s(1.2);
    h_press(BT_PLAY);
    for (int round = 0; round < 4; round++)
        for (i = 0; i < 32; i++) {
            if (i == 0 && round > 0) h_turn(EN_SELECT, -1);                /* back to page one */
            if (i == 16) h_turn(EN_SELECT, 1);                             /* page two */
            snprintf(lights, sizeof lights, "PLAY,SEQ,KEY%d", white[i % 16]);
            caption(lights, round == 3 ? "Balsas Groovebox, v0.10.0" : i < 16 ? "Bar one: kick, snare on three, a slow wub" : "Bar two: the wub gets faster");
            run_s(step_s);
        }
    h_press(BT_PLAY);
    caption("", "jordanaftermidnight.com/balsas/fm-1");
    run_s(2.2);
}

int main(int argc, char **argv) {
    char path[400];
    if (argc < 3) { fprintf(stderr, "usage: demo OUTDIR kits.bin\n"); return 2; }
    snprintf(out, sizeof out, "%s", argv[1]);
    snprintf(path, sizeof path, "mkdir -p %s/frames", out);
    if (system(path)) return 1;
    FILE *kf = fopen(argv[2], "rb");
    if (!kf) { fprintf(stderr, "no kit file\n"); return 1; }
    h_kits_off = 0x40000;
    h_kits_bytes = (uint32_t)fread(h_flash + h_kits_off, 1, 0x40000, kf);
    fclose(kf);
    memset(h_flash, 0xFF, 0x40000);                               // the saved area is blank; the kit stays
    snprintf(path, sizeof path, "%s/captions.tsv", out);
    caps = fopen(path, "w");
    snprintf(path, sizeof path, "%s/frames.tsv", out);
    frames_log = fopen(path, "w");
    h_after_half = after_half;
    h_boot();
    audio_gain = pot_gain(900); audio_gain_now = audio_gain;
    tempo_bpm_set(100);
    /* sounds: a bass, a lead, a pad; a little delay and reverb */
    patch_change(0, SP_CUTOFF, 58); patch_change(0, SP_RESONANCE, 48); patch_change(0, SP_DECAY, 55); patch_change(0, SP_SUSTAIN, 70); patch_change(0, SP_OCTAVE, 3);
    patch_change(1, SP_CUTOFF, 100); patch_change(1, SP_RESONANCE, 36); patch_change(1, SP_SEND_DELAY, 60); patch_change(1, SP_SEND_REVERB, 30);
    patch_change(2, SP_ATTACK, 40); patch_change(2, SP_RELEASE, 70); patch_change(2, SP_CUTOFF, 84); patch_change(2, SP_SEND_REVERB, 70);
    fx_now[FX_FEEDBACK] = 70; fx_apply();

    if (argc > 3 && !strcmp(argv[3], "song")) song_tour(); else if (argc > 3 && !strcmp(argv[3], "dub")) dub_tour(); else tour();
    fclose(caps);
    fclose(frames_log);

    snprintf(path, sizeof path, "%s/audio.wav", out);
    FILE *w = fopen(path, "wb");
    uint32_t data = (uint32_t)(pcm_n * 2), rate = 44100, br = rate * 4, riff = 36 + data;
    fwrite("RIFF", 1, 4, w); fwrite(&riff, 4, 1, w); fwrite("WAVEfmt ", 1, 8, w);
    uint32_t fl = 16; uint16_t fmt = 1, ch = 2, ba = 4, bits = 16;
    fwrite(&fl, 4, 1, w); fwrite(&fmt, 2, 1, w); fwrite(&ch, 2, 1, w); fwrite(&rate, 4, 1, w); fwrite(&br, 4, 1, w); fwrite(&ba, 2, 1, w); fwrite(&bits, 2, 1, w);
    fwrite("data", 1, 4, w); fwrite(&data, 4, 1, w); fwrite(pcm, 2, pcm_n, w);
    fclose(w);
    printf("demo: %.1f s of audio, %d frames in %s\n", pcm_n / 2.0 / 44100.0, frame_no, out);
    return 0;
}
