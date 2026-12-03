// SPDX-License-Identifier: GPL-3.0-or-later
// Boot-loop guard, update-mode key hold, crash test arming and the flash check. No hardware access.
#ifndef SAFETY_H
#define SAFETY_H
#include <stdint.h>

// Kept in RAM that survives a reset. volatile: felucca-bsp#17, the compiler must not assume its contents.
typedef struct { uint32_t magic, pending, failed, crash_left; } guard_t;
typedef struct { uint32_t t0, down; } hold_t;

#define GUARD_MAGIC 0x47425831u
#define HEALTHY_MS 10000u
#define HOLD_MS 5000u
#define HOLD_SHOW_MS 2000u
#define HOLD_GO 0xFFu

// Call once, first thing at boot. 1 = two boots in a row failed: enter update mode now.
static int guard_boot(volatile guard_t *g) {
    if (g->magic != GUARD_MAGIC || g->pending > 1u || g->failed > 1u || g->crash_left > 2u) {
        g->magic = GUARD_MAGIC;
        g->pending = 0;
        g->failed = 0;
        g->crash_left = 0;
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

static void guard_arm_crash(volatile guard_t *g) { g->crash_left = 2; }

static int guard_take_crash(volatile guard_t *g) {
    if (!g->crash_left)
        return 0;
    g->crash_left--;
    return 1;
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
static int flash_part_ok(uint32_t jedec) { return jedec == 0x856014u; }

#endif
