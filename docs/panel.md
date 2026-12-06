# FM-1 panel map

Read from this unit with our firmware (`fm1_in.buttons` bits and `fm1_enc_take` numbers). Names are the stock labels.

## Buttons

| Bit | Button | Used by our firmware today |
|---|---|---|
| 0 | OCT- | only with OCT+ held 5 s: update mode (no octave shift yet) |
| 1 | OCT+ | only with OCT- held 5 s: update mode |
| 2 | FX | the effect pages: sends, delay, reverb, chorus (SELECT turns them) |
| 3 | SEL | synth: filter type and level page; drums: second knob layer while held; on GLO: undo |
| 4 | ENV | envelope pages; on GLO: redo |
| 5 | LFO | no |
| 6 | EDIT | no |
| 7 | GLO | no |
| 8 | HOME | tap: view; hold: slots |
| 9 | SAVE | no |
| 10 | ARP | the arpeggiator's page; REST while step record is on |
| 11 | SEQ | the step view (page PG_SEQ) |
| 12 | PLAY/STOP | starts and stops the sequencer (EDIT + SEQ: pattern undo) |
| 13 | REC | arms recording (red); blinks in step record |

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

27 keys, MIDI note 53 + key at octave 0; key 0 is the lowest F. OP1-6, PIT, GLO, MONO and POLY are labels beside the
ten black keys, in order (read on the unit 2026-12-05); they are not separate buttons.

| Label | OP1 | OP2 | OP3 | OP4 | OP5 | OP6 | PIT | GLO | MONO | POLY |
|---|---|---|---|---|---|---|---|---|---|---|
| Key | 1 | 3 | 5 | 8 | 10 | 13 | 15 | 17 | 20 | 22 |

## Lights

Each key and button has a light at its place in the BSP's grid (`FM1_KEYMAP`), with three levels: off, glow, lit.
PLAY/STOP has two: red at its own place, green at row PA5, column 8 (found on the unit 2026-12-05). Columns 9 and 10 of
that row lit nothing the owner could see. REC is red.
