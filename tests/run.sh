#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Mac tests of the pure logic.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
cc -std=c99 -Wall -Werror -Wno-unused-function -o build/test_safety tests/test_safety.c -lm
build/test_safety
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -o build/test_panel tests/test_panel.c -lm
build/test_panel
cc -std=c99 -Wall -Werror -Wno-unused-function -o build/test_scale tests/test_scale.c -lm
build/test_scale
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -o build/test_view tests/test_view.c -lm
build/test_view
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -o build/test_leds tests/test_leds.c -lm
build/test_leds
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -Ibuild -o build/test_patches tests/test_patches.c -lm
build/test_patches
BAL=balsas/core/src
c++ -std=c++17 -O2 -ffp-contract=off -I$BAL -o build/make_wavebank tools/make_wavebank.cpp $BAL/vf/wavetable.cpp
build/make_wavebank > build/wavebank.inc
for u in shapes osc bytebeat wavetable; do c++ -std=c++17 -O2 -ffp-contract=off -I$BAL -c $BAL/vf/$u.cpp -o build/host_$u.o; done
BAL=balsas/core/src
# the host harness: the real firmware wiring against a stand-in BSP (tests/harness)
for u in gb parts drums fx; do c++ -std=c++17 -O1 -DGB_TEST -Iengine -Ibuild -I$BAL -c engine/$u.cpp -o build/harness_$u.o; done
cc -std=gnu99 -O1 -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -DFM1_HARNESS -DFELUCCA_ID='"FM-1_701"' -Itests/harness/bsp -Ifirmware -Iengine -Ibuild -c tests/harness/harness.c -o build/harness_app.o
c++ -o build/harness build/harness_app.o build/harness_gb.o build/harness_parts.o build/harness_drums.o build/harness_fx.o build/host_*.o
build/harness
c++ -std=c++17 -O2 -ffp-contract=off -Wall -Werror -fsanitize=undefined -Iengine -o build/test_fastmath tests/test_fastmath.cpp
build/test_fastmath
c++ -std=c++17 -O1 -Wall -Werror -DGB_TEST -fsanitize=address,undefined -Iengine -o build/test_fx tests/test_fx.cpp engine/fx.cpp
build/test_fx
c++ -std=c++17 -O2 -Wall -Werror -DGB_TEST -Iengine -Ibuild -I$BAL -o build/test_engine tests/test_engine.cpp engine/gb.cpp engine/parts.cpp engine/drums.cpp engine/fx.cpp build/host_*.o
build/test_engine
c++ -std=c++17 -O2 -Wall -Werror -DGB_TEST -Iengine -Ibuild -I$BAL -o build/test_sounds tests/test_sounds.cpp engine/gb.cpp engine/parts.cpp engine/drums.cpp engine/fx.cpp build/host_*.o
build/test_sounds
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -o build/test_store tests/test_store.c -lm
build/test_store
c++ -std=c++17 -O2 -Wall -Werror -DGB_TEST -Iengine -Ibuild -Ibalsas/core/src -o build/test_drums tests/test_drums.cpp engine/gb.cpp engine/parts.cpp engine/drums.cpp engine/fx.cpp build/host_*.o
build/test_drums
c++ -std=c++17 -Wall -Werror -Iengine -Ibuild -o build/kitdec tests/kitdec.cpp
python3 -I tests/test_kits.py
python3 -I tests/test_console_gate.py
python3 -I tools/license_audit.py
python3 -I tests/test_synth_kit.py
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -o build/test_tempo tests/test_tempo.c -lm
build/test_tempo
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -o build/test_undo tests/test_undo.c -lm
build/test_undo
cc -std=c99 -Wall -Werror -Wno-unused-function -o build/test_seq tests/test_seq.c -lm
build/test_seq
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_stepedit tests/test_stepedit.c -lm
build/test_stepedit
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_stepdetail tests/test_stepdetail.c -lm
build/test_stepdetail
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_lockmix tests/test_lockmix.c -lm
build/test_lockmix
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_seqrec tests/test_seqrec.c -lm
build/test_seqrec
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_patpack tests/test_patpack.c -lm
build/test_patpack
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -fsanitize=address,undefined -o build/test_patstore tests/test_patstore.c -lm
build/test_patstore
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_patundo tests/test_patundo.c -lm
build/test_patundo
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_chord tests/test_chord.c -lm
build/test_chord
cc -std=c99 -Wall -Werror -Wno-unused-function -o build/test_factory tests/test_factory.c -lm
build/test_factory
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_arp tests/test_arp.c -lm
build/test_arp
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_countin tests/test_countin.c -lm
build/test_countin
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_song tests/test_song.c -lm
build/test_song
cc -std=c99 -Wall -Werror -Wno-unused-function -fsanitize=address,undefined -o build/test_custom tests/test_custom.c -lm
build/test_custom
cc -std=c99 -Wall -Werror -Wno-unused-function -Iengine -o build/test_upload tests/test_upload.c -lm
build/test_upload
