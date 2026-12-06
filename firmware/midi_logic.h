// SPDX-License-Identifier: GPL-3.0-or-later
// MIDI parsing and what each message does. No hardware access.
#ifndef MIDI_LOGIC_H
#define MIDI_LOGIC_H
#include <stdint.h>
#include "params.h"

typedef struct { uint8_t status, d1, d2; } midi_msg_t;
typedef struct { uint8_t status, d1, have; } midi_parser_t;
#define MIDI_DRUMS 5                             // the drum part's number here and on the panel
#define DRUM_NOTE_BASE 36                        // notes 36..43 are lanes 0..7

enum { ACT_ON = 1, ACT_OFF, ACT_SUSTAIN, ACT_ALL_OFF, ACT_BEND, ACT_PARAM };
typedef struct { int kind, part, a, b; } midi_action_t;

static int midi_data_bytes(uint8_t status) { return (status & 0xE0u) == 0xC0u ? 1 : 2; }

// One byte from a serial line. 1 = a channel message is complete (running status kept), 2 = a clock tick, 3 start,
// 4 continue, 5 stop.
static int midi_byte(midi_parser_t *p, uint8_t b, midi_msg_t *out) {
    if (b >= 0xF8u)                              // real time: may come anywhere, changes nothing
        return b == 0xF8u ? 2 : b == 0xFAu ? 3 : b == 0xFBu ? 4 : b == 0xFCu ? 5 : 0;
    if (b >= 0x80u) {                            // system common and SysEx end running status
        p->status = b < 0xF0u ? b : 0u;
        p->have = 0;
        return 0;
    }
    if (!p->status)
        return 0;
    if (midi_data_bytes(p->status) == 2 && !p->have) {
        p->d1 = b;
        p->have = 1;
        return 0;
    }
    out->status = p->status;
    out->d1 = p->have ? p->d1 : b;
    out->d2 = p->have ? b : 0u;
    p->have = 0;
    return 1;
}

// A DMA ring of len bytes, n of them new since the last look. If it was lapped, only the newest len exist: move *at
// past the lost ones and forget the half-read message. Returns how many to read.
static uint32_t uart_window(uint32_t n, uint32_t len, uint32_t *at, midi_parser_t *p) {
    if (n <= len)
        return n;
    *at += n - len;
    p->status = 0;
    p->have = 0;
    return len;
}

// a clock tick as the USB driver queues it
static int midi_usb_clock(uint32_t packet) { return (packet & 15u) == 15u && (uint8_t)(packet >> 8) == 0xF8u; }

// the real-time byte a USB packet carries: 2 clock, 3 start, 4 continue, 5 stop, else 0
static int midi_usb_realtime(uint32_t packet) {
    const uint8_t b = (uint8_t)(packet >> 8);
    if ((packet & 15u) != 15u)
        return 0;
    return b == 0xF8u ? 2 : b == 0xFAu ? 3 : b == 0xFBu ? 4 : b == 0xFCu ? 5 : 0;
}

// What a start (3), continue (4) or stop (5) from input `source` (1 USB, 2 TRS) asks of the sequencer: 0 nothing,
// 1 start, 2 stop, 3 start again from the top. Only in the CLOCK + START mode (SYNC_START, store.h), and only from the
// input that leads the clock (lead; external: a clock is coming in); with no clock yet, any input.
static int midi_transport(int sync, int external, int lead, int source, int code, int running) {
    if (sync != 2 || code < 3 || code > 5 || (external && lead != source))
        return 0;
    if (code == 5)
        return running ? 2 : 0;
    if (code == 4)
        return running ? 0 : 1;
    return running ? 3 : 1;
}

// One USB-MIDI event packet. 1 = a channel message.
static int midi_usb(uint32_t packet, midi_msg_t *out) {
    uint8_t cin = (uint8_t)(packet & 15u), st = (uint8_t)(packet >> 8);
    if (cin < 8u || cin > 0xEu || (st >> 4) != cin)
        return 0;
    out->status = st;
    out->d1 = (uint8_t)((packet >> 16) & 127u);
    out->d2 = (uint8_t)((packet >> 24) & 127u);
    return 1;
}

// Channel 0..15 -> part: channels 1..8 the poly part (2), 11 and 12 the mono parts (0, 1), 13 the wavetable part (3),
// 14 the Bytebeat part (4), 10 the drums.
static int midi_part(uint8_t channel0) {
    return channel0 < 8u ? 2 : channel0 == 9u ? MIDI_DRUMS : channel0 == 10u ? 0 : channel0 == 11u ? 1 : channel0 == 12u ? 3 : channel0 == 13u ? 4 : -1;
}

// CC 74 is not used: it is the MPE "slide".
static int midi_cc_param(uint8_t cc) {
    switch (cc) {
    case 70: return SP_CUTOFF;
    case 71: return SP_RESONANCE;
    case 72: return SP_RELEASE;
    case 73: return SP_ATTACK;
    case 75: return SP_TIMBRE;
    case 76: return SP_COLOR;
    case 77: return SP_FENV;
    case 78: return SP_MODE;
    }
    return SP_NONE;
}

static int midi_mode_of(int value) { return value < 43 ? 0 : value < 86 ? 1 : 2; }

// 1 = the message does something. a, b: ON note, velocity; OFF note; SUSTAIN 0/1; BEND -8192..8191; PARAM id, value.
static int midi_action(const midi_msg_t *m, midi_action_t *out) {
    int part = midi_part((uint8_t)(m->status & 15u)), type = m->status & 0xF0;
    if (part < 0)
        return 0;
    out->part = part;
    out->a = m->d1;
    out->b = m->d2;
    if (part == MIDI_DRUMS) {                    // hits only: a drum plays to its end
        if (type != 0x90 || !m->d2 || m->d1 < DRUM_NOTE_BASE || m->d1 >= DRUM_NOTE_BASE + 8)
            return 0;
        out->kind = ACT_ON;
        out->a = m->d1 - DRUM_NOTE_BASE;
        return 1;
    }
    if (type == 0x90 && m->d2) {
        out->kind = ACT_ON;
    } else if (type == 0x80 || type == 0x90) {
        out->kind = ACT_OFF;
    } else if (type == 0xE0) {
        out->kind = ACT_BEND;
        out->a = (int)(m->d1 | (m->d2 << 7)) - 8192;
    } else if (type == 0xB0 && m->d1 == 64) {
        out->kind = ACT_SUSTAIN;
        out->a = m->d2 >= 64;
    } else if (type == 0xB0 && (m->d1 == 120 || m->d1 == 123)) {
        out->kind = ACT_ALL_OFF;
    } else if (type == 0xB0 && midi_cc_param(m->d1) != SP_NONE) {
        out->kind = ACT_PARAM;
        out->a = midi_cc_param(m->d1);
    } else {
        return 0;
    }
    return 1;
}

#endif
