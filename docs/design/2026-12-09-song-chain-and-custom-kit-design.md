# Song chain, the custom kit, and more public kits

Date: 2026-12-09. Status: **approved in outline by the owner 2026-12-09** ("home-computer and pocket-console styles ... lane map ... yes to chain, your
suggestions ... yes to the order ... your picks"). Details below are the writer's calls unless marked.
Target: 0.10.0 (kits and count-in), then the song chain, then the custom kit. Branch `v0.10`.

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

## 1. Public kits [you: an analogue drum machine style, a home-computer chip style, a pocket-console style; no trademarks; for The Firmware Hub] — DONE

Three kits made by code, next to BALSAS: **CLUB** (the manner of an analogue drum machine of the 1980s), **8BIT** (a home
computer's sound chip: pulse and triangle, noise, bit-crushed), **PIXEL** (a pocket console: 4-bit volume in steps, jumping
pitch, 15- and 7-bit noise registers). `tools/synth_kit.py` (`KITS`, `write_all`), `tools/kits.public.json`; BALSAS is
byte-for-byte what it was. Sizes: 39, 33, 13, 34 KB (the program leaves room: the kits end at the end of the app slot and the
100 KB code reserve is kept). Names carry no one's mark (a test checks). Judged by ear by the owner.

## 2. Song chain (pattern stacking) [you: chain; call: the rest]

**Intent.** Play patterns one after another: a verse, a chorus, in order, each repeated, without touching the unit. A song
mode in the small: a list, not an arranger.

**Goals**
- A **chain** of up to 16 entries; each entry is a **bank pattern** (slot 1 to 16) and a **repeat count** (1 to 8). [call: bank
  only; the 8 set patterns are not in the chain, they belong to their sets]
- Plays from the first entry when PLAY starts with SONG on; at the end of the last entry it loops to the first. The count-in
  works as before, and the chain starts after it.
- A switch lands on the bar line: no gap, no double step, no hanging note.
- The chain is saved with the set (in the state record), so it loads with a set and survives power off.
- Editing: a SONG page. Entries are chosen, changed, inserted and deleted on the unit. [call: the page below]

**Non-goals.** Song steps with their own tempo, mutes or transpose; per-entry lengths other than the pattern's; chaining the
set patterns; MIDI song position; a song longer than 16 entries; saving the chain apart from the set.

**Anti-goals.** A pattern that cuts or glitches at the switch; a flash write while the chain plays (there is none: the bank
is only read); the unit slow to respond while it loads the next pattern; today's saved sets changing (they load with the chain
empty and SONG off).

**Behaviour**
- A bar = the longest lane of the pattern times its step length; a pattern ends after its repeats of that. Lanes shorter than
  the pattern loop inside it as they do now.
- The next pattern is unpacked into a second buffer in the main loop during the last bar (a flash read is safe while
  sounding); at the switch the interrupt copies it over the playing one (about 10 KB, tens of microseconds), lets go of the
  held notes and the locks as a stop does, and starts every lane at step 1. If the next pattern is not ready, or the slot is
  empty, the current one repeats. [call]
- An empty bank slot in the chain is skipped when the chain is built for playing; a chain with nothing to play plays the
  current pattern as it is.
- Editing the playing pattern changes the copy in RAM (it is not written back to the bank); the next time the chain reaches that
  entry it is the bank's pattern again. [call]
- STOP and a panic end the song; the next PLAY starts at the first entry. The current pattern in RAM is the last one played.

**The SONG page [call]** Open: hold **SEL** and press **SEQ** (SEQ alone is still the step view; SEL + SEQ is free).
HOME or SEQ leaves. Rows: SONG ON/OFF (K4), then six lines of the chain around the cursor, `03 P07 x2` (entry, pattern slot,
repeats), the playing entry marked while it runs. **SELECT** moves the cursor; **K1** the pattern of the entry (slot 1 to 16,
or `--` for the end of the list); **K2** its repeats; **K3** insert before / delete (turn right to insert a copy, left to
delete); the 16 white keys jump to the entry. The screen follows the playing entry.

**Saving.** State version 10: `song_on`, `song_len` and 16 entries of two bytes, appended to the state record. Older records
load with SONG off and the list empty. A set carries its chain (it is part of what a set holds). [call]
`store_check` already refuses a version newer than the firmware: an older firmware will not load a 0.10 record and leaves it alone.

**Approaches considered**
(a) **Chain with a second buffer** [picked]: smooth, bounded cost, bank patterns stay what they are.
(b) A live queue (tap a bank slot; it starts at the next bar): smaller, but it is performing, not arranging; the chain can be
fed this way later by "append the queued pattern".
(c) Unpack the next pattern in the interrupt: no extra RAM (about 10 KB) but a long block in the audio interrupt; refused.

**Constraints.** RAM: .bss is about 77 of 96 KB; +10 KB for the second buffer is the tight part; the plan merges the other
pattern buffers (`pending_pat`, `bankpat_buf`) to pay for it. No flash write while the chain plays. The audio interrupt owns
the player; the main loop prepares and hands over with one flag.

**Done means.** On the unit: a 3-entry chain with different patterns and repeats plays in order and loops with no click or
gap at the switches; STOP and PLAY restart at entry 1; the chain survives power off and travels with a set; CPU check with the
dense pattern: no late blocks. Host tests: the switch is on the bar line; no note stays on across a switch; an empty slot is
skipped; the old state versions load with SONG off.

## 3. The custom kit, a lane map [you: lane map]

**Intent.** Build a kit from the sounds of other kits: the kick of one, the hats of another, a snare from a third.

**Goals.** A **CUSTOM** kit, the last one in the kit list. Each of its 8 lanes points at a lane of any kit (built-in or the
uploaded one): `(kit, lane)`. Choosing: on the drum page, hold a lane key and turn **PRESETS** to move its source through the
kits, **K1** to pick the source lane of that kit. [call] The choke groups follow the source lane unless set on the lane.
The map is saved in the state (version 10, 16 bytes) with the set. No samples are copied: the map reuses the flash.

**Non-goals.** Importing a single sample from the computer (the browser editor's job later), editing a sample, more than 8
lanes, a second custom kit.

**Anti-goals.** A map that points at a kit that is not there (an uploaded kit removed): that lane is silent, never a crash;
the playing kit changing under a held note without stopping it.

**Engine.** `gb_drum_kit(head)` plays one kit. A new `gb_drum_lane_source(lane, kit_head, source_lane)` points a lane at
another kit's data (the data is addressed from its own kit's start, so the lane keeps `(kit, offset)`); `gb_drum_kit` stays
for a whole kit and resets all eight lanes to it. CUSTOM calls the new function once for each lane when it is chosen, when a
map entry changes, and at boot.

**Done means.** On the unit: choose CUSTOM, point lane 1 at CLUB's kick and lane 3 at PIXEL's hat; both sound as in their own
kits; the map survives power off and a set load; removing the uploaded kit silences only the lanes that pointed there.

## 4. Order and releases [you: yes]

1. Kits (done) and the count-in (done) → **0.10.0** with the editor's backup part if ready. 2. Song chain. 3. Custom kit.
Each one gets host tests first, then the emulator, then the unit; one fresh reviewer for the whole branch before a release.

## 5. Open

- The SONG page's chord (SEL + SEQ) and the K-knob roles are calls: say if you want them elsewhere.
- Whether CUSTOM should start as a copy of the kit that was playing (my pick: yes, so changing one lane is one step).
