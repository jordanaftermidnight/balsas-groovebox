# Build 1: panel, sound pages and sounds per part

Date: 2026-12-05. Status: **approved 2026-12-05.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

Follows `2026-12-03-fm1-groovebox-design.md`; where they differ, this document wins. Panel names: `docs/panel.md`.

## Intent

The owner's session: switch on, pick the sounds, punch in a pattern or record a melody, jam; follow Push 3's clock when
connected. Controlled from the FM-1, MIDI to a Push 3 in standalone, audio by cable to the rack or into Push. [you]
Sound first: filter and sound tweaks and live notes come before anything else. [you]

## The whole plan [you: everything, trim what does not fit the processor]

1. **Panel, sound pages, sounds per part** (this document).
2. The remaining Balsas shapes, Bytebeat, grit.
3. Sequencer (locks, ratchets, nudge, probability, swing), arpeggiator, Push clock follow.
4. Effects and delay (wires the stored drum delay send).
5. MPE and settable MIDI channels.
6. Vocoder and USB audio **for a computer only** [you]. The FM-1 has no audio input, and Push 3 would use a USB audio
   device in place of its own audio. The vocoder's voice comes from inside the instrument or from the computer.

Also later [you, 2026-12-05]: velocity from the FM-1's own keys (today they play at one strength; the board code can
read it, untried). Key pressure is proposed for build 5. Its place in the order is not set.

Ideas still to design after these: FM drum synth engine, a further FM engine.

## Goals

- The home page always has filter, timbre and colour under the knobs, and the keys play. [you]
- Pick a sound per part without touching the other parts. [you]
- 64 sounds: 32 built in and 32 own. [you]
- Every function on screen by name and value.

## Non-goals (this build)

Sequencer, arpeggiator, effects, new Balsas shapes, LEDs, MPE, typing names, a designed UI.

## Anti-goals

- Losing a sound being built by a stray turn or button.
- Audible dropouts, or screen drawing that disturbs the audio.
- Weakening update over USB, update mode by OCT- + OCT+ held 5 s, or the boot guard.

## Approaches

**Panel.** (a) **Sound page as home** [picked, you]: knobs stay on the sound; other pages on their buttons. (b) Knobs that
never change: nothing to remember, but everything else is buried. (c) Full modes like the stock firmware: familiar, but
the filter is often not under the knobs.

**What a "sound" is.** (a) **Sounds per part, slots for the whole setup** [picked, you]. (b) Whole setups only: simpler,
but one part cannot change alone.

## Controls

### Home, synth part

| Control | Does |
|---|---|
| K1 to K4 | cutoff, resonance, timbre, colour [you] |
| SELECT | filter envelope amount [you] |
| ALGORITHM | shape (only Analog until build 2) [you] |
| PRESETS | sound for this part [you] |
| Keys | play |

### Home, drums

K1 level, K2 tune, K3 decay, K4 filter; SEL held: drive, sweep, crunch, delay send (as today). PRESETS picks the kit
(today ALGORITHM does). [call]

### Pages

Press the button to open, press it again or tap HOME to leave. Keys keep playing on every page. [call]

| Button | K1 | K2 | K3 | K4 | SELECT |
|---|---|---|---|---|---|
| ENV, page 1 (volume) | attack | decay | sustain | release | page |
| ENV, page 2 (filter) | amount | decay | | | page |
| LFO | wave | speed | depth | target | |
| FX | filter type | level [you: per-sound level] | | | |

- **LFO** is new: one per part; waves triangle, saw, square, sample and hold; targets pitch, cutoff, timbre, volume. [call]
- FX holds only the filter type until build 4. [call]
- Drums have no ENV, LFO or FX page in this build. [call]

### EDIT held [you: layout A]

The labelled keys become functions and do not play; keys already held keep sounding. [call]

| Key | Does |
|---|---|
| OP1 to OP4 | select drums, part 2, part 3, part 4 [call: order as today] |
| PIT | pitch page: K1 octave, K2 semitones, K3 glide, K4 bend range [call] |
| MONO, POLY | voice mode of part 4; parts 2 and 3 have one voice and stay mono [call] |
| OP5, OP6, GLO key | free until later builds [call] |

The pitch page stays after EDIT is released, like the other pages.

### Other buttons

- **OCT-, OCT+:** octave of the keys, -3 to +3; both tapped together: back to 0. Held together 5 s: update mode, as
  today. [call]
- **HOME:** tap goes to the home page; hold + white keys loads or saves the 8 slots, as today. The bars/slots view
  switch on tap goes away, since holding HOME already shows the slots. [call, changes an earlier choice of yours]
- **SAVE:** shows a destination among your 32; PRESETS changes it; SAVE again writes; HOME cancels. [call]
- GLO, ARP, SEQ, PLAY/STOP, REC: nothing yet. [call]

## Sounds

- One list for all synth parts: 32 built-in sounds, then 32 own places. [you] The built-in ones are made by the builder
  and judged by the owner's ear. In this build all are Analog; build 2 remakes some of them for the new shapes. [call]
- A slot keeps each part's actual settings, so changing a built-in sound later does not change what a slot plays. [call]
- A sound holds everything on the home, ENV, LFO, FX and pitch pages, plus part 4's voice mode. [call]
- Turning PRESETS loads at once. The sound you were working on stays at position **00 EDITED** for that part, so turning
  back brings it back. It is replaced only when you change a knob on another sound. [call]
- A saved sound takes the name of the sound it started from, with its place number. No name typing. [call]

## Screen

Plain, with text (new: today there is none).

```
 DR  P2  P3 [P4]                 part, selected one marked
 07 SOFT PAD *                   sound; * = changed since loaded
 CUTOFF   ########----   84
 RESO     ###---------   30
 TIMBRE   ------------    0
 COLOUR   ######------   64
 ENV AMT  #####-------   40      SELECT
 SHAPE    ANALOG
```

Pages use the same rows with their own names. Only fields that changed are redrawn. [call]

## Storage

- Own sounds: two flash sectors (A/B) at `0xCC000..0xCDFFF`, taken from the user kit area, which drops from 220 KB to
  212 KB. 48 bytes reserved per sound. [call]
- Slots and autosave get a new version holding the new settings and each part's sound number. Saves from today load with
  defaults for what they do not have. [call]
- As now: writes only in silence, audio muted during the write.

## Constraints

As in the first design: own code; nothing from Felucca's source; single-precision float; no static constructors;
hardware-free logic builds and is tested on the Mac; no flashing without the owner's go-ahead.

## Done means

1. On the unit, every control above does what its row says, with the name and value on screen.
2. Sounds change per part; own sounds and slots survive power off; today's slots still load.
3. A sound being edited can always be got back after turning PRESETS.
4. With 6 synth notes, drums and LFOs running: no late blocks while turning knobs.
5. Update over USB, update mode by keys and the crash test still work.

## To find out first

- Which keys carry the OP1 to OP6, PIT, GLO, MONO and POLY labels (read on the unit).
- How long text drawing takes while audio is busy.

## Left to the builder

Font, drawing, file layout, built-in sound values, LFO ranges, how pages are held in code.
