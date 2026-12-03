// SPDX-License-Identifier: GPL-3.0-or-later
// Renders a short phrase with a cutoff sweep to build/sim.wav (16-bit mono, 44.1 kHz).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "gb.h"

int main() {
    const int sr = 44100, total = sr * 4, note_len = sr / 4;
    const int phrase[8] = {45, 45, 57, 52, 48, 55, 60, 57};
    gb_init();
    gb_patch_t p;
    gb_default_patch(&p);
    p.timbre = 20;
    p.resonance = 80;
    std::vector<float> out(total, 0.f);
    for (int at = 0; at < total; at += GB_BLOCK) {
        p.cutoff = 40 + (at * 60) / total;               // the sweep
        gb_set_patch(&p);
        const int k = at / note_len, into = at % note_len;
        if (k < 14 && into < GB_BLOCK) gb_voice_on(0, phrase[k % 8], 100);
        if (k < 14 && into >= note_len * 3 / 4 && into < note_len * 3 / 4 + GB_BLOCK) gb_voice_off(0);
        gb_render(out.data() + at, total - at < GB_BLOCK ? total - at : GB_BLOCK);
    }
    float peak = 0.f;
    for (float x : out) peak = std::fabs(x) > peak ? std::fabs(x) : peak;
    FILE *f = std::fopen("build/sim.wav", "wb");
    if (!f) return 1;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fputs("RIFF", f); u32(36 + total * 2); std::fputs("WAVEfmt ", f);
    u32(16); u16(1); u16(1); u32(sr); u32(sr * 2); u16(2); u16(16);
    std::fputs("data", f); u32(total * 2);
    for (float x : out) u16(static_cast<uint16_t>(static_cast<int16_t>(x * 32767.f)));
    std::fclose(f);
    std::printf("build/sim.wav: 4 s, peak %.3f of full scale\n", peak);
    return peak < 1.f ? 0 : 1;
}
