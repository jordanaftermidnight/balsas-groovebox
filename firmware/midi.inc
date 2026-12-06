// SPDX-License-Identifier: GPL-3.0-or-later
// MIDI in: the USB queue (bsp/chip/usb.c) and the TRS jack, read by the audio interrupt before each half. Also
// each part's sound, which MIDI and the panel both change.
#define UART_RING 256u

#include "patches.h"                                  // each part's sound and its place in the list
static soundbank_t bank;                              // the owner's sounds (store.inc reads and writes them)
static int selected = 2;                              // the part the panel plays and edits (2 = poly)
static volatile uint32_t midi_count;
static scaling_t scaling;                             // key and scale (GLO): synth parts only
static notemap_t midi_map[GB_PARTS];                  // what each MIDI note started, per part

static void midi_maps_reset(void)
{
    int p;
    for (p = 0; p < GB_PARTS; p++)
        notemap_reset(&midi_map[p]);
}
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
        {
            int n = notemap_on(&midi_map[a.part], a.a, scaling.scale ? scale_snap(&scaling, a.a) : a.a);
            if (n >= 0 && !arp_note_in(a.part, n, a.b))
                gb_part_note_on(a.part, n, a.b);
        }
        break;
    case ACT_OFF: {
        int n = notemap_off(&midi_map[a.part], a.a);   // what the press started, whatever the scale is by now
        if (n >= 0 && !arp_note_out(a.part, n))
            gb_part_note_off(a.part, n);
        break;
    }
    case ACT_SUSTAIN: gb_part_sustain(a.part, a.a); break;
    case ACT_ALL_OFF:
        if (a.part < GB_PARTS)
            notemap_reset(&midi_map[a.part]);
        if (a.a == 120) {                                // all sound off: voices at once, then echoes and room
            gb_part_kill(a.part);
            arp_reset_part(a.part);
            gb_effects_silence();
            seq_request = 2;
            seqrec.cursor = 0;
        } else {
            gb_part_all_off(a.part);
            arp_part_off(a.part);
        }
        break;
    case ACT_BEND: gb_part_wheel(a.part, (float)a.a * (1.f / 8192.f)); break;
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

// Start, continue and stop from a MIDI input (CLOCK + START only, midi_logic.h): a request for the sequencer
static void midi_transport_in(int code, int source)
{
    const int r = midi_transport(seq_sync, tempo_external(&tempo, audio_us), tempo.source, source, code, seq_running);
    if (r)
        seq_request = (uint8_t)r;
}

static void midi_poll(void)
{
    uint32_t n;
    midi_msg_t m;
    if (midi_in_overflow) {                           // messages were lost: note-offs may be among them
        usb_discard();
        gb_panic();
        arp_reset_all();
        midi_maps_reset();
    }
    while (mi_r != mi_w) {
        uint32_t packet = midi_in_q[mi_r % MQ];
        RING_PUBLISH();
        mi_r++;
        const int rt = midi_usb_realtime(packet);
        if (rt == 2)
            tempo_clock(&tempo, audio_us, 1);
        else if (rt)
            midi_transport_in(rt, 1);
        else if (midi_usb(packet, &m))
            midi_do(&m);
    }
    n = fm1_uart1_rx_take();
    if (n > UART_RING) {                              // bytes were lost: note-offs may be among them
        gb_panic();
        arp_reset_all();
        midi_maps_reset();
    }
    for (n = uart_window(n, UART_RING, &uart_at, &uart_parser); n; n--) {
        uint8_t b = uart_ring[uart_at++ % UART_RING];
        int got = midi_byte(&uart_parser, b, &m);
        if (got == 2)
            tempo_clock(&tempo, audio_us, 2);
        else if (got >= 3)
            midi_transport_in(got, 2);
        else if (got)
            midi_do(&m);
    }
}

static void midi_init(void)
{
    patches_init();
    midi_maps_reset();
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
        arp_reset_all();
        midi_maps_reset();
        irq_restore(f);
    }
    was = now;
}
