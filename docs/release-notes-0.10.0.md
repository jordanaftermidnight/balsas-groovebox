# Balsas Groovebox 0.10.0

A groovebox firmware for the M-VAVE FM-1. **It replaces the firmware M-VAVE ships.** Back up first (see the README) and know
how to go back: update mode is OCT- and OCT+ held for 5 seconds, and a firmware that crashes twice at start puts the unit
there by itself. Tested on one unit.

## What it is
- **Six synth parts and eight drum lanes.** Parts 2 and 3 mono, part 4 four voices, part 5 a wavetable, part 6 Bytebeat; the
  Balsas oscillators through our own filter.
- **Five drum kits**, four of them made by code (no recordings): BALSAS, CLUB (analogue drum machine style), 8BIT (a home
  computer's sound chip), PIXEL (a pocket console), and **CUSTOM**, where each lane takes its sound from any lane of any
  kit. A kit of your own can be sent from the computer.
- **Sequencer:** pages of 16 steps up to 64, swing, parameter locks, ratchets, nudge, probability, live, step and motion
  recording, a quantize grid, randomise, a **count-in** of one or two bars before a recording, patterns kept in every set and
  in a bank of 16.
- **Song chain:** up to 16 entries, each a bank pattern and 1 to 8 bars, played one after another with no gap. A built-in
  **demo song** (an old console game's breakbeat) is one knob turn away.
- **Arpeggiator and chords** on every synth part, from the keys and from MIDI.
- **Effects:** delay (a note value), reverb and chorus, sends per part and per drum lane.
- **Keeping things:** sounds, eight sets, an autosave, four steps of undo, a pattern undo, a factory reset. Saves keep two
  copies and a journal; a power cut keeps the old or the new data (tested in a simulator at every flash operation).
- **With a Push 3:** MIDI clock and start/stop over USB or the TRS jack.

## Files
- `balsas-groovebox-0.10.0.fwsc`: the package for the installer (`tools/flash.sh`, or The Firmware Hub's installer). It
  carries the loader. Check it against `SHA256SUMS`.
- The source is the repository at this tag, with the two submodules. GPL-3.0-or-later and MPL-2.0 (see `LICENSE`).

## Known limits
- Tested on one unit. The flash part is checked; units with the newer UC25HQ80 chip are accepted by the firmware but not
  tested on hardware (the emulator boots it).
- No names for sounds, sets or patterns; no backup to the computer yet (a browser editor is planned).
- The effects are simple on purpose. No ties or slides, MIDI out or MPE.
- A kit you send must fit in 100 KB. No samples of anyone else ship with this project.
- Going back to an earlier build of the firmware: do a factory reset afterwards. A record from a newer firmware is left alone.

## Install and restore
See the README and the guide's *Installing and recovery*.
