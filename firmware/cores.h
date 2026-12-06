// SPDX-License-Identifier: GPL-3.0-or-later
// A known pattern in RAM that the second core reads back a piece at a time: some FM-1s' second core now and then
// reads memory wrong. No hardware access.
#ifndef CORES_H
#define CORES_H
#include <stddef.h>
#include <stdint.h>

#define CHECK_WORDS 1024u
#define CHECK_STEP 64u

// Every other word zero: the misread reported on these chips gives 0x00200000 where RAM holds 0.
static uint32_t check_word(uint32_t i) { return (i & 1u) ? i * 0x9E3779B1u : 0u; }
static void check_fill(uint32_t *pattern) {
    uint32_t i;
    for (i = 0; i < CHECK_WORDS; i++)
        pattern[i] = check_word(i);
}
// the wrong words among the next CHECK_STEP; *at counts on
static uint32_t check_step(const uint32_t *pattern, uint32_t *at) {
    const volatile uint32_t *p = pattern;                // read from memory each time
    uint32_t k, wrong = 0, i = *at;
    for (k = 0; k < CHECK_STEP; k++, i++)
        wrong += p[i % CHECK_WORDS] != check_word(i % CHECK_WORDS);
    *at = i;
    return wrong;
}

// An id for this build, from its date and time: the board code keeps a given-up second core off until power-off,
// but only for the build that gave it up.
static uint32_t cores_build_id(const char *stamp) {
    uint32_t h = 2166136261u;
    for (; *stamp; stamp++)
        h = (h ^ (uint8_t)*stamp) * 16777619u;
    return h ? h : 1u;
}
// what the screen says while the second core is off, NULL if it is on or has not been started yet. why: the board
// code's reason, 0 = only held (an update that was given up)
static const char *cores_notice(int started, int running, int why) {
    if (!started || running)
        return NULL;
    return why ? "ONE CORE: POWER OFF " : "ONE CORE: RESTART   ";
}

#endif
