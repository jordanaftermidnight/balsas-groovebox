// SPDX-License-Identifier: GPL-3.0-or-later
// MIDI in: the USB queue (bsp/chip/usb.c) and the TRS jack, read by the audio interrupt before each half. Also
// each part's sound, which MIDI and the panel both change.
#define UART_RING 256u

#include "patches.h"                                  // each part's sound and its place in the list
static soundbank_t bank;                              // the owner's sounds (store.inc reads and writes them)
static int selected = 2;                              // the part the panel plays and edits (2 = poly)
static volatile uint32_t midi_count;
static uint8_t uart_ring[UART_RING] __attribute__((aligned(16)));
static uint32_t uart_at;
static midi_parser_t uart_parser;

static void midi_do(const midi_msg_t *m)              // in the audio interrupt
{
    midi_action_t a;
    if (!midi_action(m, &a))
        return;
    midi_count++;
    switch (a.kind) {
    case ACT_ON:
        if (a.part == MIDI_DRUMS)
            gb_drum_hit(a.a, a.b);
        else
            gb_part_note_on(a.part, a.a, a.b);
        break;
    case ACT_OFF: gb_part_note_off(a.part, a.a); break;
    case ACT_SUSTAIN: gb_part_sustain(a.part, a.a); break;
    case ACT_ALL_OFF: gb_part_all_off(a.part); break;
    case ACT_BEND: gb_part_bend(a.part, midi_bend_semitones(a.a, patches[a.part].bend)); break;
    case ACT_PARAM:
        patch_set(a.part, a.a, a.a == SP_MODE ? midi_mode_of(a.b) : param_clamp(a.a, a.b));   // in the interrupt
        if (a.part == selected)
            screen_dirty = 1;
        break;
    }
}

static void usb_discard(void)
{
    mi_r = mi_w;
    midi_in_overflow = 0;
}

// Take what has arrived on both inputs and forget it. Only while audio is stopped (an update): the interrupt is then
// not reading, a USB queue left full would make the unit refuse the updater's data, and TRS bytes would pile up.
static void midi_discard(void)
{
    if (audio_on)                                     // ota.c also calls the idle hook with audio running
        return;
    usb_discard();
    uart_at += fm1_uart1_rx_take();
    uart_parser.status = uart_parser.have = 0;
}

static void midi_poll(void)
{
    uint32_t n;
    midi_msg_t m;
    if (midi_in_overflow) {                           // messages were lost: note-offs may be among them
        usb_discard();
        gb_panic();
    }
    while (mi_r != mi_w) {
        uint32_t packet = midi_in_q[mi_r % MQ];
        RING_PUBLISH();
        mi_r++;
        if (midi_usb(packet, &m))
            midi_do(&m);
    }
    for (n = uart_window(fm1_uart1_rx_take(), UART_RING, &uart_at, &uart_parser); n; n--) {
        uint8_t b = uart_ring[uart_at++ % UART_RING];
        if (midi_byte(&uart_parser, b, &m))
            midi_do(&m);
    }
}

static void midi_init(void)
{
    patches_init();
    fm1_uart1_midi_init(uart_ring, UART_RING);
}

// In the main loop: the USB cable pulled (or the computer asleep) releases everything; its note-offs will never come.
static void midi_watch(void)
{
    static uint8_t was;
    uint8_t now = usb.config && !usb.suspended;
    if (was && !now) {
        uint32_t f = irq_save();
        gb_panic();
        irq_restore(f);
    }
    was = now;
}
