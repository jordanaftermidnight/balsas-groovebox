# Parts 5 and 6: wavetable and Bytebeat

Date: 2026-12-05. Status: **waiting for the owner's approval.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

## Intent

Two more parts on OP5 and OP6: a wavetable voice and a Bytebeat voice, both from Balsas. Full members of the voice
matrix, not extras beside it; textures are a main use. [you]

## Goals

- One guaranteed voice each, never cut by drums. [you: one voice each, in the matrix]
- Each has its own sound list. [you]
- Each gets a sequencer lane when the sequencer is built. [you]
- The same pages and tools as parts 2 and 3: filter, envelopes, LFO, level, pitch, SAVE, slots. [call]

## Non-goals

Chords on these parts, grain synthesis, the FM-style modulation effect, a hold or latch for drones (comes with the
arpeggiator), the other Balsas shapes. [call]

## Approaches

(a) **Part 5 wavetable, part 6 Bytebeat** [picked, you]: reuses Balsas unchanged. (b) Grain instead of wavetable: all
new, needs sample memory. (c) FM-style modulation on OP1 to OP6: its own design, belongs with the effects.

Wavetables: the 131 KB bank does not fit RAM. The build tool makes it on the Mac from Balsas's own code and puts it
in the code space; the voice reads it from flash. Measured on the unit: about 6.5 % a voice, as Analog. [call]

## Playing

| | Part 5 | Part 6 |
|---|---|---|
| Select | EDIT + OP5 | EDIT + OP6 |
| MIDI channel | 13 [call] | 14 [call] |
| Voices | 1, last note wins, legato (as parts 2 and 3) | the same |
| K3 | POSITION (in the tables) | FORMULA (8 steps) |
| K4 | BRIGHT | SHIFT (6 steps) |
| SHAPE line | WAVETABLE | BYTEBEAT |

All other controls as on parts 2 and 3. The LFO target "timbre" therefore moves the table position or the formula. [call]

Screen part list: `DR P2 P3 P4 P5 P6`. EDIT + OP5 and OP6 light like the other part keys.

## Sounds

- Each of the two parts: 16 built in and 16 own, with its own 00 EDITED. [call: counts]
- Made for textures and for notes: long attacks and slow LFOs, and some short ones. Judged by the owner's ear. [call]
- Parts 2 to 4 keep their 32 + 32; nothing of them changes.

## Voices and load

Guaranteed synth voices go from 6 to 8. Overload still drops drum hits first, and never a mono part.
Measured: 6 synth notes and busy drums plus both new parts: 61 to 71 %, slowest block 2.23 ms; dropping starts at
2.47 ms. Fits. **Little is left for the delay and effects**, which will need their own measurement and may need
something trimmed.

## Storage

- Slots and autosave gain the two parts' settings, sound numbers and EDITED sounds. Older saves load with the two at
  their first built-in sound.
- Own sounds for parts 5 and 6 join the same two sectors; the 32 saved today are kept.

## Done means

1. Both parts play from the keys and MIDI, each with its own sounds, saving and slots, across power off.
2. Today's slots, own sounds and drum kit are unchanged.
3. With every part and the drums busy: no late blocks.
4. Update over USB, update mode by keys and the crash test still work.

## Left to the builder

Part numbering in code and storage, the built-in sound values, file layout.
