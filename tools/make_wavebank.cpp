// SPDX-License-Identifier: GPL-3.0-or-later
// Writes build/wavebank.inc: Balsas's wavetable bank (vf::TableBank::build, which needs 131 KB), made on the Mac so
// that it can sit in the code space of the FM-1 instead of its RAM.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include "vf/wavetable.h"

static_assert(std::is_trivially_copyable<vf::TableBank>::value, "plain data");

int main() {
    static vf::TableBank bank;
    static uint32_t words[sizeof(vf::TableBank) / 4];
    bank.build();
    std::memcpy(words, &bank, sizeof bank);
    std::printf("// made by tools/make_wavebank.cpp from Balsas; not committed\n");
    for (size_t i = 0; i < sizeof words / 4; i++)
        std::printf("0x%08xu,%c", words[i], i % 8 == 7 ? '\n' : ' ');
    std::printf("\n");
    return 0;
}
