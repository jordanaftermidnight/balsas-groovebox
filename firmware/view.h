// SPDX-License-Identifier: GPL-3.0-or-later
// What the screen shows, as eight rows of text and bars, and drawing only what changed. Each redraw paints a pixel
// at most once: painting it twice shows as flicker, because drawing is slow while the audio is busy. Include after
// panel.h and font.h. No hardware access.
#ifndef VIEW_H
#define VIEW_H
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
static void view_setting(view_t *v, int row, int id, int value) {
    char t[8];
    int n = 0;
    param_text(id, value, t);
    view_text(v, row, 0, PARAMS[id].name);
    if (PARAMS[id].step > 1) {
        while (t[n])
            n++;
        v->row[row].bar = (int16_t)value;
        view_text(v, row, VIEW_COLS - n, t);
    } else {
        view_text(v, row, BAR_COL, t);
    }
}

static void view_parts(view_t *v, int place) {          // 0 drums, 1..3 the synth parts 2..4
    view_text(v, 0, 0, " DR  P2  P3  P4 ");
    v->row[0].mark_from = (uint8_t)(place * 4);
    v->row[0].mark_len = 4;
}

// part 0..2; sound: the name from sounds_name; place and held: for SAVE, the place offered and what is in it ("" empty)
static void view_synth(view_t *v, int part, int page, const uint8_t val[SP_COUNT], const char *sound, int place,
                       const char *held) {
    static const int8_t rows[PG_SAVE][6] = {
        {SP_CUTOFF, SP_RESONANCE, SP_TIMBRE, SP_COLOR, SP_FENV, SP_NONE},
        {SP_ATTACK, SP_DECAY, SP_SUSTAIN, SP_RELEASE, SP_NONE, SP_NONE},
        {SP_FENV, SP_FDECAY, SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_LFO_WAVE, SP_LFO_SPEED, SP_LFO_DEPTH, SP_LFO_TARGET, SP_NONE, SP_NONE},
        {SP_MODE, SP_LEVEL, SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_OCTAVE, SP_TUNE, SP_GLIDE, SP_BEND, SP_MONO, SP_NONE},
    };
    static const char *const title[PG_SAVE] = {0, "VOLUME ENV 1/2", "FILTER ENV 2/2", "LFO", "FILTER AND LEVEL", "PITCH"};
    int i;
    view_clear(v);
    view_parts(v, part + 1);
    view_text(v, 1, 0, sound);
    if (page == PG_SAVE) {
        char at[4] = {'U', (char)('0' + (place + 1) / 10), (char)('0' + (place + 1) % 10), 0};
        view_text(v, 3, view_text(v, 3, 0, "SAVE TO "), at);
        if (held[0])
            view_text(v, 4, view_text(v, 4, 0, "REPLACES "), held);
        else
            view_text(v, 4, 0, "EMPTY");
        view_text(v, 6, 0, "SAVE: WRITE");
        view_text(v, 7, 0, "HOME: CANCEL");
        return;
    }
    for (i = 0; i < 6; i++)
        if (rows[page][i] != SP_NONE && (rows[page][i] != SP_MONO || part == 2))
            view_setting(v, 2 + i, rows[page][i], val[rows[page][i]]);
    if (page == PG_HOME)
        view_text(v, 7, view_text(v, 7, 0, "SHAPE   "), "ANALOG");
    else
        view_text(v, 1 + VIEW_ROWS - 2, 0, title[page]);
}

// knob: the four values of the lane's layer on show
static void view_drums(view_t *v, const uint8_t knob[4], int lane, const char *kit, int sel) {
    static const char *const name[2][4] = {{"LEVEL", "TUNE", "DECAY", "FILTER"}, {"DRIVE", "SWEEP", "CRUNCH", "SEND"}};
    static const char *const lanes[8] = {"KICK", "SNARE", "CL HAT", "OP HAT", "CLAP", "TOM", "CYMBAL", "RIM"};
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
    view_text(v, 7, view_text(v, 7, 0, "LANE    "), lanes[lane & 7]);
}

static void view_char(uint32_t col, uint32_t y, char c, uint16_t fg, uint16_t bg, blit_fn blit) {
    static uint16_t px[CHAR_W * CHAR_H];
    const uint8_t *g = font_glyph(c);
    uint32_t i, j;
    for (j = 0; j < CHAR_H; j++)
        for (i = 0; i < CHAR_W; i++) {
            uint32_t x = i / 2u, line = j / 2u;
            px[j * CHAR_W + i] = x < 5u && line >= 1u && (g[x] >> (line - 1u)) & 1u ? fg : bg;
        }
    blit(col * CHAR_W, y, CHAR_W, CHAR_H, px);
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

// Draws what differs between shown and want (everything if all), then shown = want.
static void view_draw(view_t *shown, const view_t *want, int all, rect_fn rect, blit_fn blit) {
    int r, c;
    for (r = 0; r < VIEW_ROWS; r++) {
        vrow_t *s = &shown->row[r];
        const vrow_t *w = &want->row[r];
        uint32_t y = view_row_y(r);
        int whole = all || (s->bar < 0) != (w->bar < 0) || s->colour != w->colour;
        for (c = 0; c < VIEW_COLS; c++) {
            int marked = c >= w->mark_from && c < w->mark_from + w->mark_len;
            int was = !whole && c >= s->mark_from && c < s->mark_from + s->mark_len;
            if (w->bar >= 0 && c >= BAR_COL && c < VALUE_COL)
                continue;                                    // the bar is there
            if (whole || s->text[c] != w->text[c] || was != marked)
                view_char((uint32_t)c, y, w->text[c], marked ? COL_BG : w->colour,
                          marked ? COL_WHITE : COL_BG, blit);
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
}

#endif
