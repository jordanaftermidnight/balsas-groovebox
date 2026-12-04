// SPDX-License-Identifier: GPL-3.0-or-later
// Test helper: kitdec KITS.BIN KIT LANE -> that lane's samples as raw 16-bit on stdout.
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <stdint.h>
#include "adpcm.h"
#include "kit.h"

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    FILE *f = std::fopen(argv[1], "rb");
    if (!f) return 2;
    std::vector<uint32_t> words(1 << 20);
    const size_t n = std::fread(words.data(), 1, words.size() * 4, f);
    std::fclose(f);
    const uint8_t *p = reinterpret_cast<const uint8_t *>(words.data());
    const kit_head_t *h = kits_get(p, (uint32_t)n, std::atoi(argv[2]));
    if (!h) return 3;
    const kit_lane_t &l = h->lane[std::atoi(argv[3])];
    const uint8_t *d = reinterpret_cast<const uint8_t *>(h) + l.offset;
    adpcm_t s = {0, 0};
    for (uint32_t i = 0; i < l.samples; i++) {
        const int16_t v = adpcm_step(&s, (d[i >> 1] >> (4 * (i & 1))) & 15);
        std::fwrite(&v, 2, 1, stdout);
    }
    return 0;
}
