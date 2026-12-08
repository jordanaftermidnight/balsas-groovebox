// SPDX-License-Identifier: GPL-3.0-or-later
// What the buttons, knobs and keys mean: pages, knob routing, the EDIT keys and the octave buttons. Include after audio_logic.h. No hardware access.
#ifndef PANEL_H
#define PANEL_H
#include <stdint.h>
#include "sounds.h"
#include "fx.h"
#include "stepdetail.h"

// PG_SENDS .. PG_CHORUS: the four FX pages, in SELECT's order
enum { PG_HOME, PG_ENV_AMP, PG_ENV_FILTER, PG_LFO, PG_FILTER, PG_PITCH, PG_SENDS, PG_DELAY, PG_REVERB, PG_CHORUS,
       PG_SAVE, PG_GLO, PG_SEQ, PG_ARP_1, PG_ARP_2, PG_ARP_3, PG_SONG };
// button bits and encoder numbers: docs/panel.md
enum { BT_OCT_DOWN = 0, BT_OCT_UP = 1, BT_FX = 2, BT_SEL = 3, BT_ENV = 4, BT_LFO = 5, BT_EDIT = 6, BT_GLO = 7,
       BT_HOME = 8, BT_SAVE = 9, BT_ARP = 10, BT_SEQ = 11, BT_PLAY = 12, BT_REC = 13 };
enum { SQK_LENGTH, SQK_SWING };                                  // the step view's knobs, K1 and K2 (K3: the record mode)
enum { GL_KEY, GL_SCALE, GL_MODE, GL_BPM, GL_WAIT };            // GL_WAIT: on SELECT                              // the GLO page's knobs
enum { EN_SELECT = 0, EN_ALGORITHM = 1, EN_K1 = 2, EN_PRESETS = 6 };

// the SAVE menu: set = the whole instrument; place: where; action: what SAVE will do
// rec_step: step record is on (ARP is REST then); back: the page open before SEQ (its knobs are what a held step locks); held: a step key is down in the step view
typedef struct { uint8_t page; int8_t place; uint8_t what, action; uint8_t back, held, rec_step; } panel_t;
enum { AC_SAVE, AC_LOAD, AC_CLEAR, AC_INIT };
enum { WHAT_SOUND, WHAT_SET, WHAT_PATTERN };                 // what the SAVE menu acts on
enum { PA_NONE, PA_DRAW, PA_OPEN_SAVE, PA_DO, PA_UNDO, PA_REDO, PA_PLAY, PA_REC, PA_REST };

static void panel_home(panel_t *p) { p->page = PG_HOME; }
static int panel_fx_page(int page) { return page >= PG_SENDS && page <= PG_CHORUS; }
static int panel_arp_page(int page) { return page >= PG_ARP_1 && page <= PG_ARP_3; }
// Call while HOME is held (loading time): an open SAVE closes, so nothing can be written by a later press that was
// meant to open it. 1 = it was open.
static int panel_home_held(panel_t *p) {
    if (p->page != PG_SAVE)
        return 0;
    p->page = PG_HOME;
    return 1;
}

// a button was pressed. PA_OPEN_SAVE: set place; PA_DO: carry out the menu's action; PA_UNDO, PA_REDO: on GLO.
static int panel_press(panel_t *p, int button, int drums) {
    int page;
    if (p->page == PG_GLO && (button == BT_SEL || button == BT_ENV))
        return button == BT_SEL ? PA_UNDO : PA_REDO;
    if (button == BT_PLAY)                           // start or stop: whatever page is open
        return PA_PLAY;
    if (button == BT_REC)
        return PA_REC;
    if (button == BT_ARP) {                          // REST in step record, else the arpeggiator's page (not on the drums)
        if (p->rec_step)
            return PA_REST;
        if (drums)
            return PA_NONE;
        p->page = (uint8_t)(panel_arp_page(p->page) ? PG_HOME : PG_ARP_1);
        return PA_DRAW;
    }
    if (drums && button != BT_GLO && button != BT_SAVE && button != BT_FX && button != BT_SEQ)
        return PA_NONE;
    switch (button) {
    case BT_GLO:
        p->page = (uint8_t)(p->page == PG_GLO ? PG_HOME : PG_GLO);
        return PA_DRAW;
    case BT_ENV:
        p->page = p->page == PG_ENV_AMP || p->page == PG_ENV_FILTER ? PG_HOME : PG_ENV_AMP;
        return PA_DRAW;
    case BT_FX:
        p->page = (uint8_t)(panel_fx_page(p->page) ? PG_HOME : PG_SENDS);
        return PA_DRAW;
    case BT_SEQ:
        if (p->page != PG_SEQ)
            p->back = (uint8_t)(p->page <= PG_PITCH || p->page == PG_SENDS ? p->page : PG_HOME);
        p->page = (uint8_t)(p->page == PG_SEQ ? PG_HOME : PG_SEQ);
        return PA_DRAW;
    case BT_LFO:
    case BT_SEL:
        page = button == BT_LFO ? PG_LFO : PG_FILTER;
        p->page = (uint8_t)(p->page == page ? PG_HOME : page);
        return PA_DRAW;
    case BT_SAVE:
        if (p->page == PG_SAVE) {
            p->page = PG_HOME;
            return PA_DO;
        }
        p->page = PG_SAVE;
        p->what = drums ? WHAT_SET : WHAT_SOUND;          // the drums have no sound of their own to keep
        p->action = AC_SAVE;
        return PA_OPEN_SAVE;
    }
    return PA_NONE;
}

static void panel_pitch(panel_t *p, int drums) {          // EDIT + PIT
    if (!drums)
        p->page = p->page == PG_PITCH ? PG_HOME : PG_PITCH;
}
static void panel_turn_page(panel_t *p, int dir) {
    if (p->page == PG_ENV_AMP && dir > 0)
        p->page = PG_ENV_FILTER;
    else if (p->page == PG_ENV_FILTER && dir < 0)
        p->page = PG_ENV_AMP;
    else if (panel_fx_page(p->page) && panel_fx_page(p->page + (dir > 0 ? 1 : -1)))
        p->page = (uint8_t)(p->page + (dir > 0 ? 1 : -1));
    else if (panel_arp_page(p->page) && panel_arp_page(p->page + (dir > 0 ? 1 : -1)))
        p->page = (uint8_t)(p->page + (dir > 0 ? 1 : -1));
}
// SELECT on the SAVE page: sound, set or pattern. 1 = it changed (set the place anew). The drums have no sound places: their
// SOUND is only for INIT.
static int panel_turn_kind(panel_t *p, int dir, int drums) {
    const int to = p->what + (dir > 0 ? 1 : -1);
    if (to < 0 || to > 2)
        return 0;
    p->what = (uint8_t)to;
    if (drums)
        p->action = (uint8_t)(to ? AC_SAVE : AC_INIT);
    return 1;
}
// ALGORITHM on the SAVE page. 1 = it changed.
static int panel_turn_action(panel_t *p, int dir, int drums) {
    int a = p->action + (dir > 0 ? 1 : -1);
    if ((drums && p->what == WHAT_SOUND) || a < AC_SAVE || a > AC_INIT)
        return 0;
    p->action = (uint8_t)a;
    return 1;
}
static void panel_turn_place(panel_t *p, int by, int places) {
    int v = p->place + by;
    p->place = (int8_t)(v < 0 ? 0 : v >= places ? places - 1 : v);
}
// the own place SAVE offers: the one the sound came from, else the first empty one
static int save_place(const browse_t *b, const soundlist_t *l) {
    int i;
    if (b->at > l->nfactory)
        return b->at - l->nfactory - 1;
    for (i = 0; i < l->nuser; i++)
        if (!l->user[i].used)
            return i;
    return 0;
}

enum { R_NONE, R_PARAM, R_PAGE, R_SOUND, R_KIT, R_DRUM, R_PLACE, R_SHAPE, R_GLOBAL, R_KIND, R_FX, R_ACTION, R_SEQ, R_STEP, R_LOCK, R_RECMODE, R_SYNC, R_SEQPAGE, R_ARP, R_SEQRAND, R_COUNTIN, R_SONGCUR, R_SONGPAT, R_SONGREP, R_SONGINS, R_SONGON };
typedef struct { uint8_t kind; int8_t id; } route_t;             // id: SP_* for R_PARAM, D_* for R_DRUM, FX_* for R_FX

static route_t panel_route(const panel_t *p, int encoder, int drums, int sel) {
    static const int8_t knobs[PG_GLO + 1][4] = {
        {SP_CUTOFF, SP_RESONANCE, SP_TIMBRE, SP_COLOR},
        {SP_ATTACK, SP_DECAY, SP_SUSTAIN, SP_RELEASE},
        {SP_FENV, SP_FDECAY, SP_NONE, SP_NONE},
        {SP_LFO_WAVE, SP_LFO_SPEED, SP_LFO_DEPTH, SP_LFO_TARGET},
        {SP_MODE, SP_LEVEL, SP_NONE, SP_NONE},
        {SP_OCTAVE, SP_TUNE, SP_GLIDE, SP_BEND},
        {SP_SEND_DELAY, SP_SEND_REVERB, SP_SEND_CHORUS, SP_NONE},
        {SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_NONE, SP_NONE, SP_NONE, SP_NONE},
        {SP_NONE, SP_NONE, SP_NONE, SP_NONE},
    };
    // the delay, reverb and chorus pages; on the drums the first page sets the whole drum mix's reverb and chorus
    static const int8_t effect[3][4] = {
        {FX_TIME, FX_FEEDBACK, FX_TONE, FX_DELAY_LEVEL},
        {FX_SIZE, FX_DAMP, FX_FROM_DELAY, FX_REVERB_LEVEL},
        {FX_SPEED, FX_DEPTH, -1, FX_CHORUS_LEVEL},
    };
    static const int8_t drum_sends[4] = {-1, FX_DRUM_REVERB, FX_DRUM_CHORUS, -1};
    route_t r = {R_NONE, 0};
    int k = encoder - EN_K1;
    if (encoder < 0 || encoder > EN_PRESETS)
        return r;
    if (p->page == PG_SAVE) {
        if (encoder == EN_PRESETS) {
            if (p->action != AC_INIT)                // INIT has no place
                r.kind = R_PLACE;
        }
        else if (encoder == EN_SELECT)
            r.kind = R_KIND;
        else if (encoder == EN_ALGORITHM)
            r.kind = R_ACTION;
        return r;
    }
    if (p->page == PG_SONG) {                        // the song page: SELECT moves the cursor; the knobs edit its entry
        if (encoder == EN_SELECT)
            r.kind = R_SONGCUR;
        else if (k == 0)
            r.kind = R_SONGPAT;
        else if (k == 1)
            r.kind = R_SONGREP;
        else if (k == 2)
            r.kind = R_SONGINS;
        else if (k == 3)
            r.kind = R_SONGON;
        return r;
    }
    if (p->page == PG_SEQ) {                         // the step view
        if (p->held) {                               // a step is held: its detail on the encoders, its locks on the knobs
            if (k >= 0 && k < 4) {
                const int id = drums ? drum_route((uint32_t)encoder, sel) : knobs[p->back][k];
                if (id >= 0) {
                    r.kind = R_LOCK;
                    r.id = (int8_t)id;
                }
            } else if (encoder == EN_ALGORITHM || encoder == EN_SELECT || (encoder == EN_PRESETS && !sel)) {
                r.kind = R_STEP;
                r.id = (int8_t)(encoder == EN_ALGORITHM ? (sel ? SD_RATCHET : SD_VELOCITY)
                                : encoder == EN_SELECT ? (sel ? SD_NUDGE : SD_LENGTH) : SD_CHANCE);
            }
            return r;
        }
        if (encoder == EN_SELECT) {                  // the page of steps; OCT keeps the octave
            r.kind = R_SEQPAGE;
        } else if (k == 0 || k == 1) {
            r.kind = R_SEQ;
            r.id = (int8_t)(k == 0 ? SQK_LENGTH : SQK_SWING);
        } else if (k == 2) {
            r.kind = R_RECMODE;
        } else if (k == 3) {
            r.kind = R_SYNC;
        } else if (encoder == EN_ALGORITHM) {
            r.kind = R_SEQRAND;                      // randomise, for the whole pattern
        } else if (encoder == EN_PRESETS) {
            r.kind = R_COUNTIN;                      // the bars counted before a recording starts
        }
        return r;
    }
    if (panel_arp_page(p->page)) {                   // the arpeggiator's three pages: its nine settings on the knobs
        if (encoder == EN_PRESETS) {
            r.kind = R_SOUND;
        } else if (encoder == EN_SELECT) {
            r.kind = R_PAGE;
        } else if (k >= 0 && k < 4) {
            const int id = p->page == PG_ARP_3 ? (k == 0 ? 8 : -1) : (p->page - PG_ARP_1) * 4 + k;
            if (id >= 0) {
                r.kind = R_ARP;
                r.id = (int8_t)id;
            }
        } else {
            r.kind = R_SHAPE;
        }
        return r;
    }
    if (p->page == PG_GLO && encoder != EN_PRESETS) {
        if (k >= 0 && k <= GL_BPM) {
            r.kind = R_GLOBAL;
            r.id = (int8_t)k;
        } else if (encoder == EN_SELECT) {
            r.kind = R_GLOBAL;
            r.id = GL_WAIT;
        }
        return r;
    }
    if (panel_fx_page(p->page)) {
        if (encoder == EN_PRESETS) {
            r.kind = drums ? R_KIT : R_SOUND;
        } else if (encoder == EN_SELECT) {
            r.kind = R_PAGE;
        } else if (k >= 0 && k < 4 && (p->page != PG_SENDS || drums)) {
            const int id = p->page == PG_SENDS ? drum_sends[k] : effect[p->page - PG_DELAY][k];
            if (id >= 0) {
                r.kind = R_FX;
                r.id = (int8_t)id;
            }
        } else if (k >= 0 && k < 4) {
            if (knobs[PG_SENDS][k] != SP_NONE) {
                r.kind = R_PARAM;
                r.id = knobs[PG_SENDS][k];
            }
        } else if (!drums) {
            r.kind = R_SHAPE;
        }
        return r;
    }
    if (drums) {
        if (encoder == EN_PRESETS)
            r.kind = R_KIT;
        else if (k >= 0 && k < 4) {
            r.kind = R_DRUM;
            r.id = (int8_t)drum_route((uint32_t)encoder, sel);
        }
        return r;
    }
    if (encoder == EN_PRESETS) {
        r.kind = R_SOUND;
    } else if (k >= 0 && k < 4) {
        if (knobs[p->page][k] != SP_NONE) {
            r.kind = R_PARAM;
            r.id = knobs[p->page][k];
        }
    } else if (encoder == EN_SELECT) {
        if (p->page == PG_HOME) {
            r.kind = R_PARAM;
            r.id = SP_FENV;
        } else if (p->page == PG_ENV_AMP || p->page == PG_ENV_FILTER) {
            r.kind = R_PAGE;
        }
    } else {
        r.kind = R_SHAPE;                                    // ALGORITHM, on parts 2..4
    }
    return r;
}

// With EDIT held the black keys are functions, as labelled on the unit: OP1 (key 1) .. POLY (key 22).
// GLO (17) has none yet.
enum { EK_NONE, EK_DRUMS, EK_PART2, EK_PART3, EK_PART4, EK_PART5, EK_PART6, EK_PITCH, EK_MONO, EK_POLY };
static int edit_key(int key) {
    switch (key) {
    case 1: return EK_DRUMS;
    case 3: return EK_PART2;
    case 5: return EK_PART3;
    case 8: return EK_PART4;
    case 10: return EK_PART5;
    case 13: return EK_PART6;
    case 15: return EK_PITCH;
    case 20: return EK_MONO;
    case 22: return EK_POLY;
    }
    return EK_NONE;
}

// OCT- and OCT+: the octave moves when the buttons are let go; both together put it back to 0 (and held 5 s enter
// update mode, main.c, so nothing may move while they are down).
typedef struct { uint8_t was; uint8_t both; int8_t octave; } oct_t;
static int oct_step(oct_t *o, int down_held, int up_held) {
    int held = (down_held ? 1 : 0) | (up_held ? 2 : 0), to = o->octave;
    if (held) {
        o->was |= (uint8_t)held;
        o->both |= held == 3;
        return 0;
    }
    if (!o->was)
        return 0;
    if (o->both)
        to = 0;
    else if (o->was == 1 && to > -3)
        to--;
    else if (o->was == 2 && to < 3)
        to++;
    o->was = o->both = 0;
    if (to == o->octave)
        return 0;
    o->octave = (int8_t)to;
    return 1;
}

#endif
