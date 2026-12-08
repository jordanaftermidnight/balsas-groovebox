// SPDX-License-Identifier: MPL-2.0
// Derived from felucca-bsp examples/hwtest/hwtest.c, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments.
//
// Six synth parts (two mono, a 4-voice poly, a wavetable, Bytebeat; Balsas through our filter), sample drums, effects, a
// sequencer and an arpeggiator, played from the keys and MIDI (audio.inc, midi.inc, controls.inc, seq.inc, arp.inc), on a
// platform that can always be replaced:
//   boot-loop guard   two boots in a row that never reach HEALTHY_MS end in update mode
//   update entry      the installer replaces it over USB-MIDI
//   key hold          OCT- and OCT+ held 5 s enter update mode
//   console           p status, c crash record, h help (a --debug build adds the test commands, console.inc)
// One translation unit: the BSP's headers are all static.
#include <stdint.h>
#define FELUCCA_CDC 1
#define FELUCCA_OTA 1
#ifndef FELUCCA_ID
#error "the build passes FELUCCA_ID, the identity the installer checks"
#endif
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#include "fm1_timer.h"
#include "fm1_input.h"
#include "fm1_adc.h"
#include "fm1_lcd_hw.h"
#include "fm1_flash.h"
#include "fm1_audio.h"
#include "fm1_cpu1.h"
#include "fm1_uart.h"
#include "libc.c"
#include "usb.c"
#include "ota.c"
#include "safety.h"
#include "gb.h"
#include "parts.h"
#include "drums.h"
#include "fx.h"
#include "kit.h"
#include "audio_logic.h"
#include "midi_logic.h"
#include "store.h"
#include "upload.h"
#include "scale.h"
#include "panel.h"
#include "leds.h"
#include "font.h"
#include "view.h"
#include "undo.h"
#include "tempo.h"
#include "lockmix.h"
#include "reset_gesture.h"
#include "seqrec.h"
#include "countin.h"
#include "demosong.h"
#include "patpack.h"
#include "patundo.h"
#include "patstore.h"
#include "cores.h"

#ifndef FM1_HARNESS                                   // the host harness (tests/harness) leaves out what only the chip runs
#define EMU_CON (*(volatile uint32_t *)0x1EEF0D0u)

extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _rt_start[], _rt_end[], _rt_load[];   // code that runs from RAM: the flash driver
extern uint32_t _pool_start[], _pool_end[];          // the effects' buffers, above the RAM
#endif

static volatile uint32_t ms;
static msclock_t msclock;                             // started in app_main, before the timer
#ifdef FM1_HARNESS
static volatile guard_t guard;
#else
static volatile guard_t guard __attribute__((section(".noinit")));
#endif
static uint8_t flash_ok;                              // the expected flash part: the update may write it

#ifndef FM1_HARNESS
void fm1_timer5_irq(void)                             // 10 kHz: key scan, ms, USB at 2 kHz
{
    static uint32_t sub;
    fm1_timer5_ack();
    fm1_input_tick();
    ms += clock_step(&msclock, fm1_ticks(), 1000u * FM1_TICKS_PER_US);
    if (++sub == 5u) {
        sub = 0;
        usb_poll();
    }
}
extern void isr_timer5(void);
#endif

static volatile uint8_t state_changed;                // something worth saving changed
static volatile uint8_t screen_dirty;                 // what is on screen changed elsewhere (MIDI, an upload)
static uint8_t dot_stale;                             // the screen was cleared: draw the USB dot again
static uint8_t countdown_on;                          // the update countdown covers the screen: draw nothing else
#include "cores.inc"
#include "fx.inc"
#include "seq.inc"
#include "audio.inc"
#include "drums.inc"
#include "midi.inc"
#include "arp.inc"
#include "seqlocks.inc"

// Every reset we choose goes through here first, so it does not count as a failed boot.
static void go_reboot(void)
{
    guard_ok(&guard);
    audio_stop();
    cores_off();
    fm1_delay_ms(30);
    usb_detach();
    fm1_reboot();
}
static void go_update_mode(void)
{
    guard_ok(&guard);
    audio_stop();
    cores_off();
    fm1_delay_ms(30);
    usb_detach();
    fm1_delay_ms(30);
    fm1_enter_uboot();
}

#include "screen.inc"
#include "update.inc"
#include "store.inc"
#include "upload.inc"
#include "controls.inc"
#include "songrun.inc"
#ifndef FM1_VERSION
#define FM1_VERSION "0.0.0-dev"                      // tools/build.py passes the release's version
#endif
#define SPLASH_MS 1200u                               // the start screen stays at least this long

#ifndef FM1_HARNESS
#include "console.inc"

// A fault: red screen, then reset. The record in fm1_crash survives; the reset counts as a failed boot.
static void fm1_fault(const fm1_crash_t *c)
{
    (void)c;
    audio_on = 0;                                     // at once: no fade from a fault
    cores_off();
    fm1_audio_stop();
    lcd_rect(0, 0, 240, 240, RED);
    fm1_delay_ms(1500);
    fm1_reboot();
}

static void app_main(void)
{
    hold_t hold = {0, 0};
    factory_t factory = {0, 0};
    uint8_t factory_pending = 0, safe_boot = 0, flash_was = 0;
    uint32_t splash_at = 0;
    uint32_t healthy = 0, shown_hold = 0, shown_dot = 0xFF;
    int crash;
    {
        uint32_t f = irq_save();
        flash_ok = (uint8_t)flash_part_ok(FL_FAR(fl_jedec_ram)());
        irq_restore(f);
        if (flash_ok)
            ota_boot_cleanup();                       // what an interrupted update left behind
    }
    gb_init();
    fx_init();                                        // before store_boot, which brings the saved settings
    seq_init();
    lcd_init();
    lcd_rect(0, 0, 240, 240, BG);
    {                                                 // the start screen, while the rest starts up
        static view_t splash_shown;
        view_t splash;
        view_splash(&splash, FM1_VERSION);
        view_draw(&splash_shown, &splash, 1, lcd_rect, lcd_blit);
        view_splash_mark(lcd_rect);
        splash_at = fm1_ticks();
    }
    controls_init();
    midi_init();                                      // the parts' sounds, and the TRS jack: before TIMER5 starts (PORTH)
    drums_boot();                                     // the built-in kits
    fm1_input_init();
    {                                                 // EDIT + HOME + SAVE held at power on: start WITHOUT reading the saved data, so
        const uint32_t all = (1u << FR_EDIT) | (1u << FR_HOME) | (1u << FR_SAVE);   // a record that stops the start can still be erased
        uint32_t i;
        for (i = 0; i < 40; i++)
            fm1_input_scan();                         // polled frames, enough to debounce
        safe_boot = fm1_in.buttons == all;
    }
    if (safe_boot) {
        flash_was = flash_ok;                         // nothing may be written meanwhile: letting go reboots as usual,
        flash_ok = 0;                                 // so nothing the person had is touched
    } else {
        store_boot();                                 // as it was left
    }
    controls_draw();
    fm1_adc_init();
    usb_start();
    clock_start(&msclock, fm1_ticks());
    fm1_timer5_start(isr_timer5, 4);
    cores_boot();                                     // the second core, before the audio runs: interrupts still off
    audio_init();                                     // attaches its vector: before fm1_guard_lock_top
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    fm1_lcd_backlight(1);
    while ((fm1_ticks() - splash_at) / (1000u * FM1_TICKS_PER_US) < SPLASH_MS)   // seen for at least this long
        fm1_wdt_feed();
    lcd_rect(0, 0, 240, 240, BG);
    drawn_kind = -1;
    controls_draw();
    crash = guard_take_crash(&guard);                 // the crash tests: 'X' faults here, 'Y' in the loop below
    if (crash == CRASH_AT_BOOT)
        *(volatile uint32_t *)0 = 1;

    for (;;) {
        uint32_t now = ms, h, dot, both;
        fm1_wdt_feed();
        if (crash == CRASH_IN_LOOP && now >= 3000u)
            *(volatile uint32_t *)0 = 1;
        usb_retry(now);
        if (usb.uboot_req)                            // the SysEx soft key
            go_update_mode();
        upload_poll();                                // our SysEx first: the updater drops what it does not know
        ota_service();                                // the installer's handshake
        if (usb.ota_req) {                            // and its update: commits and resets, or comes back
            usb.ota_req = 0;
            if (flash_ok) {
                audio_stop();                         // the flash is about to be written
                cores_off();
                ota_session();                        // returns only if nothing was committed
                midi_discard();                       // what arrived meanwhile is stale
                seq_panic();
                gb_effects_silence();
                midi_maps_reset();
                audio_resume();
            }
            lcd_rect(0, 0, 240, 240, BG);
            drawn_kind = -1;
            countdown_on = 0;
            controls_draw();
            shown_hold = 0;
            shown_dot = 0xFF;
        }
        both = (1u << FM1_BTN_OCT_DOWN) | (1u << FM1_BTN_OCT_UP);
        h = hold_step(&hold, (fm1_in.buttons & both) == both, now);
        if (h == HOLD_GO) {
            lcd_rect(0, 0, 240, 240, BLK);
            go_update_mode();
        }
        if (h != shown_hold) {                        // one white block a second still to hold
            shown_hold = h;
            countdown_on = h != 0;
            draw_countdown(h);
            if (!h) {
                drawn_kind = -1;             // the squares covered the view
                controls_draw();
            }
        }
        if (!healthy && now >= HEALTHY_MS) {
            healthy = 1;
            guard_ok(&guard);
        }
        {                                             // EDIT + HOME + SAVE held from power on: factory reset
            const int fr = factory_step(&factory, fm1_in.buttons, now);
            if (fr != factory_shown) {
                factory_shown = fr;
                screen_dirty = 1;
            }
            if (fr == FR_GO)
                factory_pending = 1;                  // held for 3 s: done as soon as nothing sounds (a note or the Push's clock)
            if (safe_boot && fr == 0 && !factory_pending && !factory.holding)
                go_reboot();                          // let go before 0: nothing was erased, start as usual
            if (factory_pending && !music_on()) {
                factory_pending = 0;
                if (safe_boot)
                    flash_ok = flash_was;             // (only the reset itself writes, and then the unit restarts)
                lcd_rect(0, 0, 240, 240, BLK);
                factory_reset();
                go_reboot();
            }
        }
        midi_watch();
        controls_poll(now);
        console_poll();
        dot = usb.config ? 1u + ((now >> 9) & 1u) : 0u;
        if (dot != shown_dot || dot_stale) {                       // red: USB not configured; green, blinking: configured
            shown_dot = dot;
            dot_stale = 0;
            lcd_rect(224, 228, 10, 10, dot == 0u ? RED : dot == 1u ? GRN : BG);
        }
    }
}

void fm1_cstart(void)
{
    uint32_t *s, *d;
    fm1_cpu1_stop();                                  // a second core left running by the previous firmware
    fm1_time_init();
    fm1_wdt_arm(0x0D);
    if (guard_boot(&guard))
        fm1_enter_uboot();
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++)
        *d = 0;
    for (d = _pool_start; d < _pool_end; d++)
        *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++)
        *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++)
        *d = *s;
    EMU_CON &= ~(0x1Fu << 16);                        // float exception traps off, before any float operation
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    app_main();
    for (;;)
        ;
}
#endif
