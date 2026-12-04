# FM-1 panel map

Read from this unit with our firmware (`fm1_in.buttons` bits and `fm1_enc_take` numbers). Names are the stock labels.

## Buttons

| Bit | Button | Used by our firmware today |
|---|---|---|
| 0 | OCT- | only with OCT+ held 5 s: update mode (no octave shift yet) |
| 1 | OCT+ | only with OCT- held 5 s: update mode |
| 2 | FX | synth: filter mode, and held with ALGORITHM for colour |
| 3 | SEL | drums: second knob layer |
| 4 | ENV | no |
| 5 | LFO | no |
| 6 | EDIT | no |
| 7 | GLO | no |
| 8 | HOME | tap: view; hold: slots |
| 9 | SAVE | no |
| 10 | ARP | no |
| 11 | SEQ | no |
| 12 | PLAY/STOP | no |
| 13 | REC | no |

Bits 0 to 3 and 8 identified 2026-12-03/04; the other nine 2026-12-05.

## Knobs

| Encoder | Label |
|---|---|
| 0 | SELECT |
| 1 | ALGORITHM |
| 2 to 5 | KNOB 1 to 4 |
| 6 | PRESETS |

MASTER is an analogue volume pot.

## Keys

27 keys, MIDI note 53 + key at octave 0. OP1-6, PIT, GLO, MONO and POLY are labels printed by some of the keys, not
separate buttons (stock manual). Which keys carry them is not recorded here yet.

## Not yet mapped

LEDs (keys and buttons); the BSP drives them, our firmware does not use them yet.
