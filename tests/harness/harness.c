// SPDX-License-Identifier: GPL-3.0-or-later
// The host harness (tests/harness/README in run.sh): the real firmware/main.c up to the controls, on the Mac, against
// the stand-in BSP in tests/harness/bsp. Scenarios are in scenarios.inc.
#define FM1_HARNESS 1
#define section(x)                                  /* __attribute__((section(".pool"))) means nothing on the Mac */
#include "../../firmware/main.c"
#include "scenarios.inc"
