// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-ins for the BSP, so that the real firmware/*.inc files run on the Mac (tests/harness). One header for all of
// them. Nothing here is the chip: a RAM flash that can lose power, an irq_save that fails on nesting, an audio that
// counts mutes, and inputs the test drives.
#ifndef HARNESS_BSP_H
#define HARNESS_BSP_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FM1_TICKS_PER_US 1u
#define FM1_NCOL 11u
#define FM1_NENC 7u
#define FM1_NKEY 41u
#define FM1_BTN_OCT_DOWN 0
#define FM1_BTN_OCT_UP 1
#define FM1_ADC_MASTER 0

// ---- the test's world
static uint32_t h_ticks;                          // fm1_ticks()
static int h_irq_depth, h_irq_nest_faults;
static int (*h_audio_on)(void);                   // set by the harness: whether the audio interrupt writes sound
static int h_flash_ops, h_flash_budget = -1;      // -1: no limit; else operations that may still succeed
static int h_flash_writes_not_quiet, h_flash_writes_not_muted;   // writes made while music sounded, or unmuted
static int (*h_music_on)(void);                   // set by the harness: the firmware's music_on()

// ---- interrupts: never nested
static uint32_t irq_save(void) { if (h_irq_depth++) h_irq_nest_faults++; return 0; }
static void irq_restore(uint32_t f) { (void)f; if (h_irq_depth <= 0) h_irq_nest_faults++; h_irq_depth = 0; }
static void fm1_irq_enable_all(void) {}
static void fm1_irq_init(void) {}

// ---- time
static inline uint32_t fm1_ticks(void) { return h_ticks; }
static void fm1_delay_ms(uint32_t n) { (void)n; }
static void fm1_wdt_feed(void) {}
static void fm1_wdt_arm(uint32_t n) { (void)n; }
static void fm1_time_init(void) {}

typedef struct { uint32_t x; } fm1_crash_t;

// ---- inputs the test drives
static struct { uint32_t notes, buttons; } fm1_in;
static int32_t h_enc[FM1_NENC];
static int32_t fm1_enc_take(uint32_t i) { int32_t v = h_enc[i]; h_enc[i] = 0; return v; }
static int32_t fm1_adc_read(int ch) { (void)ch; return -1; }
static uint8_t fm1_led[FM1_NCOL], fm1_led_dim[FM1_NCOL];
static const int8_t FM1_KEYMAP[6][FM1_NCOL] = {{0}};
static void fm1_lcd_backlight(int on) { (void)on; }


// ---- the display: the harness does not look at pixels
static void fm1_lcd_send_cmd(uint8_t c) { (void)c; }
static void fm1_lcd_send_data(const void *p, uint32_t n) { (void)p; (void)n; }
static void fm1_lcd_wait(void) {}
static void fm1_lcd_deselect(void) {}
static void fm1_lcd_hw_init(void) {}
static void fm1_lcd_baud(uint32_t b) { (void)b; }
static void fm1_reboot(void) {}
static void fm1_enter_uboot(void) {}
#define OTA_AREA 0xD0000u
#define OTA_AREA_LEN 0x10000u

// ---- audio hardware (audio.inc is the real one)
#define FM1_AUDIO_HALF 0x80u
static uint32_t h_alnk_con0;
#define FM1_ALNK_CON0 h_alnk_con0
static int h_free_half;
static uint8_t fm1_audio_pending(void) { return FM1_AUDIO_HALF; }
static void fm1_audio_ack_aux(uint8_t p) { (void)p; }
static void fm1_audio_ack_half(void) { h_free_half ^= 1; }
static uint32_t fm1_audio_free_half(void) { return (uint32_t)h_free_half; }
static void fm1_audio_init(int32_t *buf, uint32_t words, void (*isr)(void), int pri) { (void)buf; (void)words; (void)isr; (void)pri; }
static void fm1_audio_stop(void) {}
void isr_alnk0(void) {}                           // the vector the real audio_init passes on: never called here

static volatile uint32_t fm1_cpu1_on, fm1_cpu1_gave_up;
// ---- the second core: never started in the harness (every slice is rendered on this one)
enum { FM1_CPU1_LATE = 1, FM1_CPU1_MISREAD = 2 };
static void fm1_cpu1_bar_build(uint32_t id) { (void)id; }
static void fm1_cpu1_start(void) {}
static void fm1_cpu1_stop(void) {}
static int fm1_cpu1_run(void (*job)(uint32_t), uint32_t arg) { (void)job; (void)arg; return 0; }
static void fm1_cpu1_retire(int why) { (void)why; }
static int fm1_cpu1_wait(void) { return 0; }

// ---- flash: a RAM chip of 1 MiB that can lose power
static uint8_t h_flash[0x100000];
#define FL_IN(off, n, lo, hi) ((off) >= (lo) && (n) <= (hi) - (lo) && (off) <= (hi) - (n))
#define FL_XIP(off) ((const void *)(h_flash + (off)))
static int h_flash_op(void) {
    h_flash_ops++;
    if (h_music_on && h_music_on()) h_flash_writes_not_quiet++;
    if (h_audio_on && h_audio_on()) h_flash_writes_not_muted++;
    if (h_flash_budget == 0) return -1;
    if (h_flash_budget > 0) h_flash_budget--;
    return 0;
}
static int fl_erase4k(uint32_t off, uint32_t *took) {
    if (took) *took = 0;
    if (h_flash_op()) return -1;                  // power lost before this erase began
    memset(h_flash + off, 0xFF, 4096);
    return 0;
}
static int fl_write(uint32_t off, const void *src, uint32_t n) {
    if (h_flash_op()) return -1;                  // power lost: nothing of this write reaches the chip
    for (uint32_t i = 0; i < n; i++) h_flash[off + i] &= ((const uint8_t *)src)[i];
    return 0;
}
#define FL_FAR(fn) (&fn)
static int fl_read_ram(uint32_t off, void *dst, uint32_t n) { memcpy(dst, h_flash + off, n); return 0; }
static void fm1_enter_update(const uint8_t *parm) { (void)parm; }
static void ota_wire_send(const void *p, uint32_t n) { (void)p; (void)n; }
static int ota_frame_get(const uint8_t **p, uint32_t *n) { (void)p; (void)n; return 0; }
static void ota_frame_done(void) {}


// ---- the USB: only the MIDI queue and the flags our code reads
#define MQ 64u
static uint32_t midi_in_q[MQ];
static volatile uint32_t mi_w, mi_r;
static volatile uint8_t midi_in_overflow;
static struct { uint8_t config, suspended, uboot_req, ota_req, detached, up; } usb;
static void usb_start(void) {}
static void usb_retry(uint32_t now) { (void)now; }
static void usb_detach(void) {}
static void usb_poll(void) {}
static void h_usb_midi(uint32_t packet) { midi_in_q[mi_w % MQ] = packet; mi_w++; }

// ---- the TRS jack: nothing arrives
static uint32_t fm1_uart1_rx_take(void) { return 0; }
static void fm1_uart1_midi_init(uint8_t *ring, uint32_t n) { (void)ring; (void)n; }

// ---- flash, the rest
static uint32_t h_kits_off, h_kits_bytes;           // where a test or the demo put a kit in the flash image (none: 0 bytes)
#define KITS_ADDR ((uintptr_t)(h_flash + h_kits_off))
#define KITS_BYTES h_kits_bytes
static void fl_plain_window_init(void) {}
static void fm1_input_init(void) {}
static void fm1_adc_init(void) {}

#endif
