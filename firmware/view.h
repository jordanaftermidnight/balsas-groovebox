// SPDX-License-Identifier: GPL-3.0-or-later
// What the screen shows, as eight rows of text and bars, and drawing only what changed. Each redraw paints a pixel
// at most once: painting it twice shows as flicker, because drawing is slow while the audio is busy. Include after
// panel.h and font.h. No hardware access.
#ifndef VIEW_H
#define VIEW_H
#include "arp.h"
#include "song.h"
#include <stdint.h>

#define COL_WHITE 0xFFFFu
#define COL_BG 0x0000u                       // white on black
#define COL_GREY 0x39C7u
#define COL_GREEN 0x07E0u

#define VIEW_ROWS 8
#define VIEW_COLS 20
#define CHAR_W 12u                           // 5x7 glyphs at twice the size, with their spacing
#define CHAR_H 16u
#define BAR_COL 8                            // a bar covers columns 8..16
#define VALUE_COL 17

// bar -1 = none, else 0..127; mark: columns shown inverted
typedef struct { char text[VIEW_COLS + 1]; int16_t bar; uint16_t colour; uint8_t mark_from, mark_len; } vrow_t;
typedef struct { vrow_t row[VIEW_ROWS]; } view_t;
typedef void (*rect_fn)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t colour);
typedef void (*blit_fn)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px);

static uint32_t view_row_y(int row) { return 6u + (uint32_t)row * 29u; }

static void view_clear(view_t *v) {
    int r, c;
    for (r = 0; r < VIEW_ROWS; r++) {
        for (c = 0; c < VIEW_COLS; c++)
            v->row[r].text[c] = ' ';
        v->row[r].text[VIEW_COLS] = 0;
        v->row[r].bar = -1;
        v->row[r].colour = COL_WHITE;
        v->row[r].mark_from = v->row[r].mark_len = 0;
    }
}
// writes s from column col, cut at the right edge; returns the next column
static int view_text(view_t *v, int row, int col, const char *s) {
    for (; *s && col < VIEW_COLS; s++, col++)
        v->row[row].text[col] = *s >= 'a' && *s <= 'z' ? (char)(*s - 'a' + 'A') : *s;
    return col;
}

// one setting: name, then a bar and the number for a 0..127 setting, else the word or number alone
static void view_setting(view_t *v, int row, int id, int value, int part, int shape) {
    // what timbre and colour are called in each shape (Balsas's names): parts 2..4 by shape, then parts 5 and 6
    static const char *const own[8][2] = {{"MORPH", "WIDTH"}, {"INDEX", "RATIO"}, {"GAIN", "OFFSET"}, {"AMOUNT", "BEND"},
                                          {"RESO", "WINDOW"}, {"VOWEL", "SHIFT"}, {"POSITION", "BRIGHT"},
                                          {"FORMULA", "SHIFT"}};
    const char *name = id == SP_TIMBRE || id == SP_COLOR ? own[part >= 3 ? part + 3 : shape][id == SP_COLOR] : PARAMS[id].name;
    char t[8];
    int n = 0;
    param_text(id, value, t);
    view_text(v, row, 0, name);
    if (PARAMS[id].step > 1) {
        while (t[n])
            n++;
        v->row[row].bar = (int16_t)value;
        view_text(v, row, VIEW_COLS - n, t);
    } else {
        view_text(v, row, BAR_COL, t);
    }
}

static void view_parts(view_t *v, int place) {          // 0 drums, 1..5 the synth parts 2..6
    view_text(v, 0, 0, "DR P2 P3 P4 P5 P6");
    v->row[0].mark_from = (uint8_t)(place * 3);
    v->row[0].mark_len = 2;
}

// part 0..4; sound: the name from sounds_name
static void view_synth(view_t *v, int part, int page, const uint8_t val[SP_COUNT], const char *sound) {   // not the FX pages
    static const int8_t rows[PG_SENDS][6] = {
        {SP_CUTOFF, SP_RESONANCE, SP_TIMBRE, SP_COLOR, SP_FENV, SP_NONE},
        {SP_ATTACK, SP_DECAY, SP_SUSTAIN, SP_RELEASE, SP_NONE, SP_NONE},
        {SP_FENV, SP_FDECAY, SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_LFO_WAVE, SP_LFO_SPEED, SP_LFO_DEPTH, SP_LFO_TARGET, SP_NONE, SP_NONE},
        {SP_MODE, SP_LEVEL, SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_OCTAVE, SP_TUNE, SP_GLIDE, SP_BEND, SP_MONO, SP_NONE},
    };
    static const char *const title[PG_SENDS] = {0, "VOLUME ENV 1/2", "FILTER ENV 2/2", "LFO", "FILTER AND LEVEL", "PITCH"};
    int i;
    view_clear(v);
    view_parts(v, part + 1);
    view_text(v, 1, 0, sound);
    for (i = 0; i < 6; i++)
        if (rows[page][i] != SP_NONE && (rows[page][i] != SP_MONO || part == 2))
            view_setting(v, 2 + i, rows[page][i], val[rows[page][i]], part, val[SP_SHAPE] < 6 ? val[SP_SHAPE] : 0);
    if (page == PG_HOME)
        view_text(v, 7, view_text(v, 7, 0, "SHAPE   "),
                  part == 3 ? "WAVETABLE" : part == 4 ? "BYTEBEAT" : param_word(SP_SHAPE, val[SP_SHAPE]));
    else
        view_text(v, 1 + VIEW_ROWS - 2, 0, title[page]);
}

// one 0..127 effect setting: name, bar and number
static void view_amount(view_t *v, int row, const char *name, int value) {
    char t[8];
    int n = 0;
    param_text(SP_CUTOFF, value, t);                    // a plain number
    while (t[n])
        n++;
    view_text(v, row, 0, name);
    view_text(v, row, VIEW_COLS - n, t);
    v->row[row].bar = (int16_t)value;
}

// The FX pages. list_place as the part list (0 drums); sends: the part's; time_playing: the note value in use, which
// is shorter than the one set when that would not fit in 3 s.
static void view_fx(view_t *v, int list_place, int page, const uint8_t sends[3], const uint8_t fx[FX_COUNT],
                    int time_playing, int one_core_no_reverb) {
    static const char *const title[4] = {"SENDS 1/4", "DELAY 2/4", "REVERB 3/4", "CHORUS 4/4"};
    static const char *const times[FX_TIMES] = {"1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4",
                                                "1/4D", "1/2"};
    view_clear(v);
    view_parts(v, list_place);
    if (page < PG_SENDS || page > PG_CHORUS)
        return;
    view_text(v, 1, 0, title[page - PG_SENDS]);
    if (page == PG_SENDS) {
        if (list_place) {
            view_amount(v, 2, "DELAY", sends[0]);
            view_amount(v, 3, "REVERB", sends[1]);
            view_amount(v, 4, "CHORUS", sends[2]);
        } else {                                        // the drums: rows as their knobs are
            view_text(v, 2, 0, "DELAY: PER LANE");
            view_amount(v, 3, "REVERB", fx[FX_DRUM_REVERB]);
            view_amount(v, 4, "CHORUS", fx[FX_DRUM_CHORUS]);
        }
    } else if (page == PG_DELAY) {
        view_text(v, 2, 0, "TIME");
        view_text(v, 2, BAR_COL, times[time_playing < FX_TIMES ? time_playing : 0]);
        view_amount(v, 3, "FEEDBACK", fx[FX_FEEDBACK]);
        view_amount(v, 4, "FILTER", fx[FX_TONE]);
        view_amount(v, 5, "LEVEL", fx[FX_DELAY_LEVEL]);
        if (time_playing != fx[FX_TIME])
            view_text(v, 7, view_text(v, 7, 0, "HALVED FROM "), times[fx[FX_TIME] < FX_TIMES ? fx[FX_TIME] : 0]);
    } else if (page == PG_REVERB) {
        view_amount(v, 2, "SIZE", fx[FX_SIZE]);
        view_amount(v, 3, "DAMPING", fx[FX_DAMP]);
        view_amount(v, 4, "FROM DLY", fx[FX_FROM_DELAY]);
        view_amount(v, 5, "LEVEL", fx[FX_REVERB_LEVEL]);
        if (one_core_no_reverb)
            view_text(v, 7, 0, "OFF ON ONE CORE");
    } else {
        view_amount(v, 2, "SPEED", fx[FX_SPEED]);
        view_amount(v, 3, "DEPTH", fx[FX_DEPTH]);
        view_amount(v, 5, "LEVEL", fx[FX_CHORUS_LEVEL]);   // under K4, as on the other pages
    }
}

// The SAVE menu. list_place as the part list (0 drums); set: the whole instrument; place from 0; held: what the
// place holds ("" empty); blocked: another set is still waiting to be written.
static int view_num(view_t *v, int row, int col, int n);
static void view_menu(view_t *v, int list_place, int set, int action, int place, const char *held, int blocked) {
    static const char *const word[4] = {"SAVE", "LOAD", "CLEAR", "INIT"};
    static const char *const verb[3] = {"REPLACES ", "LOADS ", "CLEARS "};
    char at[4] = {'U', (char)('0' + (place + 1) / 10), (char)('0' + (place + 1) % 10), 0};
    char number[2] = {(char)('1' + place % 8), 0}, part[3] = {'P', (char)('1' + list_place), 0};
    int c;
    view_clear(v);
    view_parts(v, list_place);
    c = view_text(v, 2, 0, "WHAT   ");
    if (set == 2)
        view_text(v, 2, c, "PATTERN");
    else if (set)
        view_text(v, 2, c, "SET");
    else if (!list_place)
        view_text(v, 2, c, "DRUMS");
    else
        view_text(v, 2, view_text(v, 2, c, "SOUND "), part);
    view_text(v, 3, view_text(v, 3, 0, "ACTION "), word[action & 3]);
    c = view_text(v, 4, 0, "PLACE  ");
    if (action == AC_INIT)
        view_text(v, 4, c, "-");
    else if (set == 2)
        view_num(v, 4, view_text(v, 4, view_text(v, 4, c, "BANK "), place < 9 ? "0" : ""), place + 1);
    else if (set)
        view_text(v, 4, view_text(v, 4, c, "SET "), number);
    else
        view_text(v, 4, c, at);
    if (blocked)
        view_text(v, 5, 0, "WAIT: STILL SAVING");
    else if (action == AC_INIT)
        view_text(v, 5, 0, set == 2 ? "EMPTIES THE PATTERN" : "TO DEFAULTS");
    else if (held[0])
        view_text(v, 5, view_text(v, 5, 0, verb[action]), held);
    else
        view_text(v, 5, 0, "EMPTY");
    view_text(v, 6, 0, "SAVE: DO IT");
    view_text(v, 7, 0, "HOME: CANCEL");
}

// GLO: key, scale, tempo and what a save waits for, for the whole instrument. external: the tempo comes from MIDI clock
// undo, redo: what each would bring back, "" for nothing
static void view_glo(view_t *v, int list_place, const scaling_t *s, int bpm, int external, int wait_echoes,
                     const char *undo, const char *redo) {
    view_clear(v);
    view_parts(v, list_place);
    view_text(v, 1, view_text(v, 1, 0, "SEL:"), undo[0] ? undo : "-");    // what each would bring back
    view_text(v, 1, view_text(v, 1, 11, "ENV:"), redo[0] ? redo : "-");
    view_text(v, 2, view_text(v, 2, 0, "KEY     "), key_name(s->key));
    view_text(v, 3, view_text(v, 3, 0, "SCALE   "), scale_name(s->scale));
    view_text(v, 4, view_text(v, 4, 0, "MODE    "), s->mode == SCALE_FOLD ? "FOLD" : "SNAP");
    {
        char t[8] = {0};
        int n = 0, d;
        for (d = 100; d > 1 && bpm < d; d /= 10) {}
        for (; d; d /= 10)
            t[n++] = (char)('0' + (bpm / d) % 10);
        view_text(v, 5, view_text(v, 5, 0, "BPM     "), t);
        if (external)
            view_text(v, 5, 14, "EXT");
    }
    view_text(v, 6, view_text(v, 6, 0, "SAVE WAITS "), wait_echoes ? "ECHOES" : "NOTES");
    view_text(v, 7, 0, "SEL UNDO   ENV REDO");
}

static const char *view_lane_name(int lane) {
    static const char *const lanes[8] = {"KICK", "SNARE", "CL HAT", "OP HAT", "CLAP", "TOM", "CYMBAL", "RIM"};
    return lanes[lane & 7];
}

// "C3" (60), "C#3": middle C is C3. out holds 5.
static void view_note_name(int note, char out[5]) {
    static const char *const pc[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int n = 0, o, i;
    const char *name;
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    name = pc[note % 12];
    for (i = 0; name[i]; i++)
        out[n++] = name[i];
    o = note / 12 - 2;
    if (o < 0)
        out[n++] = '-';
    out[n++] = (char)('0' + (o < 0 ? -o : o));
    out[n] = 0;
}

static int view_num(view_t *v, int row, int col, int n) {
    char t[6];
    int k = 0;
    if (n < 0)
        n = 0;
    do { t[k++] = (char)('0' + n % 10); n /= 10; } while (n && k < 5);
    while (k)
        col = view_text(v, row, col, (char[]){t[--k], 0});
    return col;
}

// The step view. list_place as the part list (0 drums); note: the held step's note ("C3", or "ON" / "OFF" for a drum
// hit); held_step: its number from 0, -1 none. Without a held step: what K1 and K2 are and the page; with one, its
// number (view_seq_step adds the rest, view_seq_rec the record mode and sync when no step is held).
static void view_seq(view_t *v, int list_place, int running, int bpm, int lane, int page, int pages, int length,
                     int swing, const char *note, int held_step) {
    int c;
    view_clear(v);
    view_parts(v, list_place);
    c = view_text(v, 1, 0, running ? "SEQ PLAY " : "SEQ STOP ");
    view_text(v, 1, view_num(v, 1, c, bpm), " BPM");
    if (list_place)
        c = view_text(v, 2, view_text(v, 2, 0, "TRACK P"), (char[]){(char)('1' + list_place), 0});
    else
        c = view_text(v, 2, view_text(v, 2, 0, "LANE "), view_lane_name(lane));
    c = view_num(v, 2, view_text(v, 2, c < 12 ? 12 : c + 1, "PAGE "), page + 1);
    view_num(v, 2, view_text(v, 2, c, "/"), pages);
    if (held_step >= 0) {
        c = view_text(v, 3, 0, "STEP ");
        if (held_step + 1 < 10)
            c = view_text(v, 3, c, "0");
        view_text(v, 3, view_text(v, 3, view_num(v, 3, c, held_step + 1), " "), note);
        return;
    }
    view_num(v, 3, view_text(v, 3, 0, "K1 LENGTH "), length);
    view_num(v, 4, view_text(v, 4, 0, "K2 SWING  "), swing);
    view_text(v, 7, 0, "SELECT: STEP PAGE");
}

// The held step's detail, under view_seq (rows 4 to 7). lock ids: SP_* on a synth part, D_* on the drums.
static void view_seq_step(view_t *v, int hit, int velocity, int length, int chance, int ratchet, int nudge, int nlocks,
                          const int *lock_id, const int *lock_value) {
    static const char *const dname[8] = {"LEVEL", "TUNE", "DECAY", "SWEEP", "FILTER", "DRIVE", "CRUNCH", "SEND"};
    int c, i;
    for (i = 4; i < 8; i++)
        view_text(v, i, 0, "                    ");
    c = view_num(v, 4, view_text(v, 4, 0, "VEL "), velocity);
    if (!hit)
        c = view_num(v, 4, view_text(v, 4, c, " LEN "), length);
    c = view_num(v, 4, view_text(v, 4, c, " P"), chance);
    c = view_num(v, 5, view_text(v, 5, 0, "R"), ratchet);
    c = view_text(v, 5, c, " N");
    if (nudge < 0) {
        c = view_text(v, 5, c, "-");
        nudge = -nudge;
    }
    c = view_num(v, 5, c, nudge);
    if (nlocks > 0) {
        char t[8];
        const int id = lock_id[0];
        c = view_text(v, 5, c + 1, hit ? dname[id & 7] : PARAMS[id < SP_COUNT ? id : 0].name);
        if (hit) {
            view_num(v, 5, c + 1, lock_value[0]);
        } else {
            param_text(id < SP_COUNT ? id : 0, lock_value[0], t);
            view_text(v, 5, c + 1, t);
        }
    }
    view_text(v, 6, 0, hit ? "ALGO VEL  PRESETS P" : "ALGO VEL  SELECT LEN");
    view_text(v, 7, 0, "K1-4 LOCK SEQ RESET");
}
// The pattern's randomise, for a view_seq without a held step (it takes the page hint's row)
// The randomise amount (ALGORITHM) and, in the last four columns, the count-in (PRESETS): IN 1, IN 2 bars, IN - off.
static void view_seq_random(view_t *v, int random, int countin) {
    if (v->row[3].text[0] == 'S')
        return;
    view_text(v, 7, 0, "                    ");
    view_num(v, 7, view_text(v, 7, 0, "ALGO RANDOM "), random);
    view_text(v, 7, 16, countin == 1 ? "IN 1" : countin == 2 ? "IN 2" : "IN -");
}
// While the count-in runs: the beats still to count, on the last line
static void view_count_in(view_t *v, int beats) {
    view_text(v, 7, 0, "                    ");
    view_num(v, 7, view_text(v, 7, 0, "COUNT-IN "), beats);
}
// The record mode and sync, for a view_seq without a held step. free = keeps your timing, else snapped; state 0 off,
// 1 live, 2 step; sync 0 own, 1 clock, 2 clock and start.
static void view_seq_rec(view_t *v, int free, int state, int sync) {
    static const char *const word[3] = {"OWN", "CLOCK", "CLOCK+START"};
    int c;
    if (v->row[3].text[0] == 'S')                    // a step is held: its settings fill the view
        return;
    static const char *const mode[4] = {"K3 REC 1/16", "K3 REC FREE", "K3 REC 1/8", "K3 REC 1/4"};
    c = view_text(v, 5, 0, mode[free & 3]);
    if (state)
        view_text(v, 5, c, state == 1 ? " LIVE" : " STEP");
    view_text(v, 6, view_text(v, 6, 0, "K4 SYNC "), word[sync < 0 || sync > 2 ? 1 : sync]);
}

// The song page: the chain around the cursor, six lines. playing: the entry that plays (-1 none). The cursor's line is white,
// the others a mid grey. The place after the last entry shows as NEW.
static void view_two(view_t *v, int row, int col, int n) {      // two digits, a leading zero
    char t[3] = {(char)('0' + n / 10 % 10), (char)('0' + n % 10), 0};
    view_text(v, row, col, t);
}
static void view_song(view_t *v, const song_t *s, int cursor, int playing) {
    int top, r, c;
    view_clear(v);
    c = view_text(v, 0, 0, s->on ? "SONG ON  K4 " : "SONG OFF K4 ");
    c = view_num(v, 0, c, s->len);
    view_text(v, 0, c, "/16");
    top = cursor < 3 ? 0 : cursor - 2;
    if (top + 6 > SONG_MAX)
        top = SONG_MAX - 6;
    for (r = 0; r < 6; r++) {
        const int i = top + r, row = 1 + r;
        if (i > s->len || i >= SONG_MAX)
            break;
        view_text(v, row, 0, i == cursor ? "*" : " ");
        view_two(v, row, 1, i + 1);
        if (i == s->len) {
            view_text(v, row, 4, "NEW");
        } else {
            view_text(v, row, 4, "PAT ");
            if (s->e[i][0] > SONG_BANK) {
                char d[3] = {'D', (char)('0' + s->e[i][0] - SONG_BANK), 0};
                view_text(v, row, 8, d);
            } else if (s->e[i][0])
                view_two(v, row, 8, s->e[i][0]);
            else
                view_text(v, row, 8, "--");
            view_num(v, row, view_text(v, row, 11, "X"), s->e[i][1]);
            if (i == playing)
                view_text(v, row, 16, "PLAY");
        }
        v->row[row].colour = i == cursor ? COL_WHITE : 0x8410u;
    }
    if (!s->len) {
        view_text(v, 3, 4, "K3 RIGHT: DEMO");
        view_text(v, 4, 4, "K3 LEFT: DUBSTEP");
    }
    view_text(v, 7, 0, "K1 PAT K2 X K3 +/-");
}

// The arpeggiator's page (1..3). held: the notes it holds, as names ("" none)
static void view_arp(view_t *v, int list_place, int page, const arp_set_t *s, const char *held) {
    static const char *const label[3][4] = {{"K1 MODE", "K2 RATE", "K3 OCTAVES", "K4 GATE"},
                                           {"K1 SWING", "K2 PROB", "K3 RANDOM", "K4 LATCH"}, {"K1 CHORD", "", "", ""}};
    const int pg = page - PG_ARP_1 < 0 ? 0 : page - PG_ARP_1 > 2 ? 2 : page - PG_ARP_1;
    char t[8];
    int i;
    view_clear(v);
    view_parts(v, list_place);
    view_num(v, 1, view_text(v, 1, 0, "ARP "), pg + 1);
    view_text(v, 1, 5, "/3");
    for (i = 0; i < 4; i++) {
        const int id = pg * 4 + i;
        const char *w = 0;
        if (!label[pg][i][0])
            continue;
        view_text(v, 2 + i, 0, label[pg][i]);
        t[0] = 0;
        switch (id) {
        case ARP_MODE: w = arp_mode_name(s->mode); break;
        case ARP_RATE: w = arp_rate_name(s->rate); break;
        case ARP_LATCH: w = s->latch ? "ON" : "OFF"; break;
        case ARP_CHORD: w = chord_name(s->chord); break;
        default: break;
        }
        if (w) {
            int len = 0;
            while (w[len])
                len++;
            view_text(v, 2 + i, VIEW_COLS - len, w);
        } else {
            const int val = id == ARP_OCTAVES ? s->octaves : id == ARP_GATE ? s->gate : id == ARP_SWING ? s->swing
                          : id == ARP_PROB ? s->prob : s->random;
            int n = 0, d;
            for (d = 100; d > 1 && val < d; d /= 10)
                ;
            for (; d; d /= 10)
                t[n++] = (char)('0' + (val / d) % 10);
            t[n] = 0;
            view_text(v, 2 + i, VIEW_COLS - n, t);
        }
    }
    if (pg == 2) {
        view_text(v, 3, 0, "PART 4 ALONE");
        view_text(v, 4, 0, "ELSE THROUGH THE ARP");
    }
    if (held[0])
        view_text(v, 7, view_text(v, 7, 0, "HOLD "), held);
}

// The start screen. The lines: the name, "FM-1 V" and the version (cut to what fits), BY, the maker. view_splash puts them
// in rows (centred by the column, for the tests); view_splash_draw draws the whole screen centred to the pixel, with the mark.
static void view_splash_lines(const char *version, char line[4][VIEW_COLS + 1]) {
    int n = 0, i;
    static const char *const fixed[4] = {"BALSAS GROOVEBOX", "", "BY", "JORDANAFTERMIDNIGHT"};
    for (i = 0; i < 4; i++) {
        int k = 0;
        for (; fixed[i][k]; k++)
            line[i][k] = fixed[i][k];
        line[i][k] = 0;
    }
    for (const char *s = "FM-1"; *s; s++)
        line[1][n++] = *s;
    if (version && version[0]) {
        line[1][n++] = ' ';
        line[1][n++] = 'V';
        for (i = 0; version[i] && n < VIEW_COLS; i++)
            line[1][n++] = version[i];
    }
    line[1][n] = 0;
}
static int view_len(const char *s) {
    int n = 0;
    while (s[n])
        n++;
    return n;
}
static void view_splash(view_t *v, const char *version) {
    char line[4][VIEW_COLS + 1];
    static const int row[4] = {3, 4, 5, 6};
    int i;
    view_clear(v);
    view_splash_lines(version, line);
    for (i = 0; i < 4; i++)
        view_text(v, row[i], (VIEW_COLS - view_len(line[i])) / 2, line[i]);
    v->row[5].colour = COL_GREY;
}
// seven bars, the middle one lit, centred on the screen: the top of the tallest at y
static void view_splash_mark(rect_fn rect) {
    static const uint32_t h[7] = {14, 26, 40, 58, 40, 26, 14};
    int i;
    for (i = 0; i < 7; i++)
        rect(40u + (uint32_t)i * 24u, 88u - h[i], 16, h[i], i == 3 ? COL_WHITE : 0x8410u);   // the side bars mid grey, so they show
}

// knob: the four values of the lane's layer on show
static void view_drums(view_t *v, const uint8_t knob[4], int lane, const char *kit, int sel, const char *src) {
    static const char *const name[2][4] = {{"LEVEL", "TUNE", "DECAY", "FILTER"}, {"DRIVE", "SWEEP", "CRUNCH", "SEND"}};
    int i;
    view_clear(v);
    view_parts(v, 0);
    view_text(v, 1, view_text(v, 1, 0, "KIT "), kit);
    for (i = 0; i < 4; i++) {
        vrow_t *r = &v->row[2 + i];
        char t[8];
        int n = 0;
        view_text(v, 2 + i, 0, name[sel != 0][i]);
        param_text(SP_CUTOFF, knob[i], t);              // a plain number
        while (t[n])
            n++;
        view_text(v, 2 + i, VIEW_COLS - n, t);
        r->bar = knob[i];
        r->colour = sel ? COL_GREEN : COL_WHITE;
    }
    if (src && src[0])
        view_text(v, 6, 0, src);
    view_text(v, 7, view_text(v, 7, 0, "LANE    "), view_lane_name(lane));
}

static void view_char_at(uint32_t px_x, uint32_t y, char c, uint16_t fg, uint16_t bg, blit_fn blit) {
    static uint16_t px[CHAR_W * CHAR_H];
    const uint8_t *g = font_glyph(c);
    uint32_t i, j;
    for (j = 0; j < CHAR_H; j++)
        for (i = 0; i < CHAR_W; i++) {
            uint32_t x = i / 2u, line = j / 2u;
            px[j * CHAR_W + i] = x < 5u && line >= 1u && (g[x] >> (line - 1u)) & 1u ? fg : bg;
        }
    blit(px_x, y, CHAR_W, CHAR_H, px);
}
static void view_char(uint32_t col, uint32_t y, char c, uint16_t fg, uint16_t bg, blit_fn blit) {
    view_char_at(col * CHAR_W, y, c, fg, bg, blit);
}
// The whole start screen on a black screen: the mark and four lines, each centred to the pixel (a glyph is 10 wide, 2 apart).
static void view_splash_draw(rect_fn rect, blit_fn blit, const char *version) {
    char line[4][VIEW_COLS + 1];
    static const uint32_t y[4] = {106, 135, 171, 195};
    static const uint16_t colour[4] = {COL_WHITE, 0xC618u, 0x8410u, COL_WHITE};
    int i, k;
    view_splash_lines(version, line);
    view_splash_mark(rect);
    for (i = 0; i < 4; i++) {
        const uint32_t n = (uint32_t)view_len(line[i]), x0 = (242u - n * CHAR_W) / 2u;
        for (k = 0; k < (int)n; k++)
            view_char_at(x0 + (uint32_t)k * CHAR_W, y[i], line[i][k], colour[i], COL_BG, blit);
    }
}

static void view_bar(uint32_t y, int value, uint16_t colour, rect_fn rect) {
    uint32_t left = BAR_COL * CHAR_W, right = VALUE_COL * CHAR_W, x = left + 4u, w = right - left - 8u;
    uint32_t full = 2u + (uint32_t)value * (w - 2u) / 127u;
    rect(left, y, right - left, 2, COL_BG);
    rect(left, y + CHAR_H - 2u, right - left, 2, COL_BG);
    rect(left, y + 2u, x - left, CHAR_H - 4u, COL_BG);
    rect(x, y + 2u, full, CHAR_H - 4u, colour);
    if (full < w)
        rect(x + full, y + 2u, w - full, CHAR_H - 4u, COL_GREY);
    rect(x + w, y + 2u, right - (x + w), CHAR_H - 4u, COL_BG);
}

static int view_row_same(const vrow_t *a, const vrow_t *b) {
    int c;
    for (c = 0; c < VIEW_COLS; c++)
        if (a->text[c] != b->text[c])
            return 0;
    return a->bar == b->bar && a->colour == b->colour && a->mark_from == b->mark_from && a->mark_len == b->mark_len;
}

// draws what differs in one row (all of it if all), then that row of shown = want
static void view_draw_row(view_t *shown, const view_t *want, int r, int all, rect_fn rect, blit_fn blit) {
    vrow_t *s = &shown->row[r];
    const vrow_t *w = &want->row[r];
    uint32_t y = view_row_y(r);
    int c, whole = all || (s->bar < 0) != (w->bar < 0) || s->colour != w->colour;
    for (c = 0; c < VIEW_COLS; c++) {
        int marked = c >= w->mark_from && c < w->mark_from + w->mark_len;
        int was = !whole && c >= s->mark_from && c < s->mark_from + s->mark_len;
        if (w->bar >= 0 && c >= BAR_COL && c < VALUE_COL)
            continue;                                        // the bar is there
        if (whole || s->text[c] != w->text[c] || was != marked)
            view_char((uint32_t)c, y, w->text[c], marked ? COL_BG : w->colour, marked ? COL_WHITE : COL_BG, blit);
    }
    if (w->bar >= 0 && (whole || s->bar != w->bar))
        view_bar(y, w->bar, w->colour, rect);
    for (c = 0; c <= VIEW_COLS; c++)
        s->text[c] = w->text[c];
    s->bar = w->bar;
    s->colour = w->colour;
    s->mark_from = w->mark_from;
    s->mark_len = w->mark_len;
}

// Draws what differs between shown and want (everything if all), then shown = want. In one go: for tests.
static void view_draw(view_t *shown, const view_t *want, int all, rect_fn rect, blit_fn blit) {
    int r;
    for (r = 0; r < VIEW_ROWS; r++)
        view_draw_row(shown, want, r, all, rect, blit);
}

// What is on screen is unknown (another view was there): every row is to be painted, its surroundings too.
static void view_forget(view_t *shown) {
    int r;
    for (r = 0; r < VIEW_ROWS; r++)
        shown->row[r].text[0] = 0;
}

// Draws at most one row that differs, looking from *at on. 1 = more rows still differ.
static int view_draw_step(view_t *shown, const view_t *want, int *at, rect_fn rect, blit_fn blit) {
    int i, r, forgotten;
    uint32_t top, bottom, y;
    for (i = 0; i < VIEW_ROWS; i++) {
        r = (*at + i) % VIEW_ROWS;
        if (!shown->row[r].text[0] || !view_row_same(&shown->row[r], &want->row[r]))
            break;
    }
    if (i == VIEW_ROWS)
        return 0;
    forgotten = !shown->row[r].text[0];
    if (forgotten) {                                         // the row's band around the characters
        top = r ? view_row_y(r) - view_row_y(0) : 0u;
        bottom = r == VIEW_ROWS - 1 ? 240u : view_row_y(r + 1) - view_row_y(0);
        y = view_row_y(r);
        rect(0, top, 240, y - top, COL_BG);
        rect(0, y + CHAR_H, 240, bottom - y - CHAR_H, COL_BG);
    }
    view_draw_row(shown, want, r, forgotten, rect, blit);
    if (forgotten && want->row[r].bar < 0 && VIEW_COLS * CHAR_W < 240u)
        rect(VIEW_COLS * CHAR_W, view_row_y(r), 240u - VIEW_COLS * CHAR_W, CHAR_H, COL_BG);
    *at = (r + 1) % VIEW_ROWS;
    for (i = 0; i < VIEW_ROWS; i++)
        if (!shown->row[i].text[0] || !view_row_same(&shown->row[i], &want->row[i]))
            return 1;
    return 0;
}

#endif
