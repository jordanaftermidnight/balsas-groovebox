// SPDX-License-Identifier: GPL-3.0-or-later
// A known pattern in RAM that the second core reads back a piece at a time: some FM-1s' second core now and then
// reads memory wrong. No hardware access.
#ifndef CORES_H
#define CORES_H
#include <stdint.h>

#define CHECK_WORDS 1024u
#define CHECK_STEP 64u

static uint32_t check_word(uint32_t i) { return i * 0x9E3779B1u; }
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

#endif
