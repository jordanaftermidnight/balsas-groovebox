// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../firmware/safety.h"

static void test_garbage_ram_never_enters_update(void) {
    guard_t g = {0xDEADBEEF, 0xFFFFFFFF, 7, 0xAAAA};
    assert(guard_boot(&g) == 0 && g.pending == 1 && g.failed == 0 && g.crash_left == 0);
    guard_t h = {GUARD_MAGIC, 9, 9, 9};           /* right magic, impossible values */
    assert(guard_boot(&h) == 0 && h.failed == 0 && h.crash_left == 0);
}
static void test_third_boot_after_two_failures_enters_update(void) {
    guard_t g = {0};
    assert(guard_boot(&g) == 0);
    assert(guard_boot(&g) == 0);
    assert(guard_boot(&g) == 1 && g.pending == 0 && g.failed == 0);
}
static void test_healthy_boot_clears_count(void) {
    guard_t g = {0};
    guard_boot(&g); guard_boot(&g); guard_ok(&g);
    assert(guard_boot(&g) == 0 && guard_boot(&g) == 0);
}
static void test_armed_crash_lasts_exactly_two_boots(void) {
    guard_t g = {0};
    guard_boot(&g); guard_ok(&g); guard_arm_crash(&g);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == 1);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == 1);
    assert(guard_boot(&g) == 1);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == 0);
}
static void test_hold(void) {
    hold_t h = {0};
    assert(hold_step(&h, 1, 100) == 0);
    assert(hold_step(&h, 1, 2100) == 0);          /* 2000 ms: not yet shown */
    assert(hold_step(&h, 1, 2101) == 3);
    assert(hold_step(&h, 1, 4101) == 1);
    assert(hold_step(&h, 0, 4500) == 0);          /* released: cancelled */
    assert(hold_step(&h, 1, 4600) == 0);          /* counts again from here */
    assert(hold_step(&h, 1, 9600) == 1);
    assert(hold_step(&h, 1, 9601) == HOLD_GO);
}
static void test_flash_part(void) {
    assert(flash_part_ok(0x856014));
    assert(!flash_part_ok(0xB36014) && !flash_part_ok(0) && !flash_part_ok(0xFFFFFF));
}
int main(void) {
    test_garbage_ram_never_enters_update();
    test_third_boot_after_two_failures_enters_update();
    test_healthy_boot_clears_count();
    test_armed_crash_lasts_exactly_two_boots();
    test_hold();
    test_flash_part();
    puts("safety: ok");
    return 0;
}
