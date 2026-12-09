#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The demo song, in a form that can be read and played with: four 16-step patterns in the manner of an old console game's
breakbeat, and the chain that plays them. Writes firmware/demosong.h (committed), which the firmware builds its patterns from
(no flash, no samples: the patterns are plain note and hit tables).

    python3 tools/make_demo_song.py            # rewrites firmware/demosong.h

Drums (lanes): K kick, S snare, H closed hat, O open hat, C clap, T tom, Y cymbal, R rim. A digit is a loudness (1 to 9),
x is a normal hit, '.' nothing. Notes are MIDI numbers: C minor, 134 BPM."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TEMPO = 134
LANE = {"K": 0, "S": 1, "H": 2, "O": 3, "C": 4, "T": 5, "Y": 6, "R": 7}

# One pattern: drums as 16-character grids; the synth parts as {step: note or (notes...)}.
PATTERNS = [
    {   # D1: the start: a plain beat, the bass, nothing else
        "name": "D1",
        "drums": {"K": "x.......x.......", "H": "x.x.x.x.x.x.x.x.", "R": "............x..."},
        "bass": {0: 36, 2: 48, 4: 36, 6: 43, 8: 39, 10: 41, 12: 43, 14: 46},
        "lead": {},
        "chords": {},
    },
    {   # D2: the break, all in: syncopated kick, ghost snares, an open hat, the arpeggio and offbeat stabs
        "name": "D2",
        "drums": {"K": "x.....x...xx....", "S": "....x..4.4..x..4", "C": "....x.......x...", "H": "x.x.x.x.x.x.x.x.",
                  "O": "..............x."},
        "bass": {0: 36, 2: 48, 4: 36, 6: 43, 8: 39, 10: 41, 12: 43, 14: 46, 15: 48},
        "lead": {0: 72, 1: 75, 2: 79, 3: 75, 4: 72, 5: 75, 6: 79, 7: 84, 8: 68, 9: 72, 10: 75, 11: 72, 12: 70, 13: 74, 14: 77, 15: 74},
        "chords": {3: (48, 51, 55), 7: (48, 51, 55), 11: (44, 48, 51), 14: (46, 50, 53)},
    },
    {   # D3: the same break turned round, a tune on top
        "name": "D3",
        "drums": {"K": "x..x..x...x..x..", "S": "....x..4.4..x.44", "C": "....x.......x...", "H": "x.xxx.x.x.xxx.x.",
                  "O": "......x.......x.", "R": "..x.......x....."},
        "bass": {0: 36, 3: 36, 6: 48, 8: 44, 10: 43, 11: 41, 12: 39, 14: 43, 15: 46},
        "lead": {0: 84, 3: 82, 4: 79, 6: 77, 8: 75, 10: 79, 12: 82, 14: 84},
        "chords": {2: (44, 48, 51), 6: (44, 48, 51), 10: (46, 50, 53), 13: (43, 47, 50)},
    },
    {   # D4: the drop: a roll into the next round
        "name": "D4",
        "drums": {"K": "x...............", "S": "............xxxx", "T": "........x.x.....", "H": "x...x...x...x...",
                  "Y": "x...............", "C": "............x..."},
        "bass": {0: 36, 8: 31, 12: 39},
        "lead": {8: 91, 9: 87, 10: 84, 11: 79, 12: 87, 13: 84, 14: 79, 15: 75},
        "chords": {0: (48, 51, 55), 8: (46, 50, 53)},
    },
]
CHAIN = [(1, 1), (2, 2), (3, 2), (4, 1), (2, 1), (3, 1)]          # demo pattern number (1..4), bars


DUB_TEMPO = 140


def dub(hits, notes, locks, lens, swings, n):
    """D5: a dubstep beat, 32 steps (two bars), half-time: the snare on beat three, a sub under a wobble made of one cutoff and
    timbre lock for every sixteenth, an F minor stab, a tom roll at the end."""
    lens.append(32)
    swings.append(50)
    kick, snare, clap, rim = [0, 3, 10, 16, 19, 26, 28], [8, 24], [8, 24, 31], [14, 30]
    for i, s in enumerate(kick):
        hits.append((n, 0, s, 96 if i % 3 == 1 else 118, 1))
    for s in snare:
        hits.append((n, 1, s, 120, 1))
    for i, s in enumerate(clap):
        hits.append((n, 4, s, 70 if i == 2 else 100, 1))
    for s in rim:
        hits.append((n, 7, s, 80, 1))
    for s in range(32):
        hits.append((n, 2, s, 74 if s % 4 == 0 else 56 if s % 2 == 0 else 34, 1))
    hits += [(n, 3, 14, 84, 1), (n, 3, 30, 84, 1), (n, 6, 0, 90, 1)]
    for s in range(28, 32):
        hits.append((n, 5, s, 90 + (s - 28) * 8, 2))
    for step, note, length in ((0, 29, 180), (10, 32, 110), (16, 29, 180), (26, 27, 110)):      # the sub: part 2
        notes.append((n, 0, step, note, 118, length))
    slow, fast = [22, 58, 104, 58], [30, 112]
    for s in range(32):                                                                          # the wobble: part 3
        if s in (8, 24):
            continue                                                                             # a hole on each snare
        note = 41 if s < 8 else 44 if s < 16 else 41 if s < 24 else 48 if s < 28 else 46
        cut = slow[s % 4] if s < 16 else fast[s % 2]
        notes.append((n, 1, s, note, 112, 22))
        locks.append((n, 1, s, 0, cut))
        locks.append((n, 1, s, 1, 50 + cut // 3 if s < 16 else 100 - cut // 2))
    for s in (11, 27):                                                                           # the stab: part 4
        for note in (53, 56, 60):
            notes.append((n, 2, s, note, 96, 20))


def vel(ch, lane):
    base = {"K": 112, "S": 104, "H": 84, "O": 80, "C": 90, "T": 100, "Y": 96, "R": 90}[lane]
    return base if ch == "x" else max(20, min(127, int(ch) * 12))


def main():
    hits, notes, locks = [], [], []
    lens, swings = [16] * len(PATTERNS), [54] * len(PATTERNS)
    for n, p in enumerate(PATTERNS):
        for lane, grid in p["drums"].items():
            assert len(grid) == 16, (p["name"], lane)
            for step, ch in enumerate(grid):
                if ch != ".":
                    hits.append((n, LANE[lane], step, vel(ch, lane), 1))
        for track, key, length, v in ((0, "bass", 20, 108), (1, "lead", 9, 92), (2, "chords", 10, 86)):
            for step, what in p[key].items():
                for note in (what if isinstance(what, tuple) else (what,)):
                    notes.append((n, track, step, note, v, length))
    dub(hits, notes, locks, lens, swings, len(PATTERNS))
    out = ["// SPDX-License-Identifier: GPL-3.0-or-later",
           "// GENERATED by tools/make_demo_song.py: the demo song's four patterns as tables. Do not edit by hand.",
           "#ifndef DEMOSONG_H", "#define DEMOSONG_H", "#include <stdint.h>", "",
           f"#define DEMO_TEMPO {TEMPO}", f"#define DEMO_DUB_TEMPO {DUB_TEMPO}", f"#define DEMO_PATTERNS {len(PATTERNS) + 1}",
           "typedef struct { uint8_t pat, lane, step, vel, ratchet; } demo_hit_t;",
           "typedef struct { uint8_t pat, track, step, note, vel, len; } demo_note_t;",
           "enum { DEMO_LK_CUTOFF, DEMO_LK_TIMBRE };                       // what a lock sets\ntypedef struct { uint8_t pat, track, step, kind, value; } demo_lock_t;",
           f"static const uint8_t DEMO_LEN[] = {{{', '.join(map(str, lens))}}};         // steps\nstatic const uint8_t DEMO_SWING[] = {{{', '.join(map(str, swings))}}};",
           "static const demo_hit_t DEMO_HITS[] = {"]
    out += ["    {%d, %d, %d, %d, %d}," % h for h in hits]
    out += ["};", "static const demo_note_t DEMO_NOTES[] = {"]
    out += ["    {%d, %d, %d, %d, %d, %d}," % n for n in notes]
    out += ["};", "static const demo_lock_t DEMO_LOCKS[] = {"] + ["    {%d, %d, %d, %d, %d}," % l for l in locks]
    out += ["};", "// the chain: a demo pattern (1..4) and its bars", "static const uint8_t DEMO_CHAIN[][2] = {"]
    out += ["    {%d, %d}," % c for c in CHAIN]
    out += ["};", f"#define DEMO_CHAIN_LEN {len(CHAIN)}", "#endif", ""]
    (ROOT / "firmware" / "demosong.h").write_text("\n".join(out))
    print(f"demo song: {len(hits)} hits, {len(notes)} notes, {len(CHAIN)} chain entries")


if __name__ == "__main__":
    main()
