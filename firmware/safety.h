// SPDX-License-Identifier: GPL-3.0-or-later
// Boot-loop guard, update-mode key hold, crash test arming and the flash check. No hardware access.
#ifndef SAFETY_H
#define SAFETY_H
#include <stdint.h>

// Kept in RAM that survives a reset. volatile: felucca-bsp#17, the compiler must not assume its contents.
typedef struct { uint32_t magic, pending, failed, crash_left, crash_late; } guard_t;
typedef struct { uint32_t last, acc; } msclock_t;
typedef struct { uint32_t t0, down; } hold_t;

#define GUARD_MAGIC 0x47425831u
#define HEALTHY_MS 10000u
#define HOLD_MS 5000u
#define HOLD_SHOW_MS 2000u
#define HOLD_GO 0xFFu
#define CRASH_AT_BOOT 1
#define CRASH_IN_LOOP 2

// Call once, first thing at boot. 1 = two boots in a row failed: enter update mode now.
static int guard_boot(volatile guard_t *g) {
    if (g->magic != GUARD_MAGIC || g->pending > 1u || g->failed > 1u || g->crash_left > 2u || g->crash_late > 1u) {
        g->magic = GUARD_MAGIC;
        g->pending = 0;
        g->failed = 0;
        g->crash_left = 0;
        g->crash_late = 0;
    }
    if (g->pending)
        g->failed++;
    g->pending = 1;
    if (g->failed >= 2u) {
        g->failed = 0;
        g->pending = 0;
        return 1;
    }
    return 0;
}

// The firmware is healthy, or is about to reset on purpose.
static void guard_ok(volatile guard_t *g) {
    g->pending = 0;
    g->failed = 0;
}

// late: crash inside the main loop (inside the healthy window) instead of before it.
static void guard_arm_crash(volatile guard_t *g, int late) {
    g->crash_late = late ? 1u : 0u;
    g->crash_left = 2;
}

static int guard_take_crash(volatile guard_t *g) {
    if (!g->crash_left)
        return 0;
    g->crash_left--;
    return g->crash_late ? CRASH_IN_LOOP : CRASH_AT_BOOT;
}

// Milliseconds from a free-running tick counter. The counter keeps running across a reboot, so start from it.
static void clock_start(msclock_t *c, uint32_t ticks) {
    c->last = ticks;
    c->acc = 0;
}

// Whole milliseconds since the last call; the rest is kept.
static uint32_t clock_step(msclock_t *c, uint32_t ticks, uint32_t per_ms) {
    uint32_t n = 0;
    c->acc += ticks - c->last;
    c->last = ticks;
    while (c->acc >= per_ms) {
        c->acc -= per_ms;
        n++;
    }
    return n;
}

// Call from the main loop with both = both OCT keys down. 0 idle, 1..3 seconds left, HOLD_GO held long enough.
static uint32_t hold_step(hold_t *h, int both, uint32_t now_ms) {
    uint32_t e, left;
    if (!both) {
        h->down = 0;
        return 0;
    }
    if (!h->down) {
        h->down = 1;
        h->t0 = now_ms;
    }
    e = now_ms - h->t0;
    if (e > HOLD_MS)
        return HOLD_GO;
    if (e <= HOLD_SHOW_MS)
        return 0;
    left = (HOLD_MS - e + 999u) / 1000u;
    return left ? left : 1u;
}

// The one flash part this firmware's update may write (this unit's: Puya P25Q80).
// The 1 MiB parts an FM-1 is sold with: the Puya P25Q80 (0x856014) and, on units sold since autumn 2026, the UC25HQ80
// (0xB36014): the same size and the same plain SPI NOR commands (as reported by The Firmware Hub; this project has only run on
// the first). Any other part: nothing is written.
static int flash_part_ok(uint32_t jedec) { return jedec == 0x856014u || jedec == 0xB36014u; }

#endif
