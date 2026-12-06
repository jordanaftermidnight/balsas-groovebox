# Sequencer

Date: 2026-12-06. Status: **controls agreed 2026-12-06; waiting for the storage answer and the build order.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely. **[open]** needs the owner.

## Intent

Punch in a pattern or record a melody, then jam; follow Push 3 when connected. [you]

## What exists

The timing core (`firmware/seq.h`, tested on the Mac, not wired to the unit): steps, lane lengths, swing, nudge,
ratchets, probability, locks, chords, drum lanes.

## Decided

- A lane for the drums and one for each synth part; notes, velocity, length, parameter locks (per drum lane),
  ratchets, nudge, probability, swing; no step conditions. [you]
- Step entry: **SEQ** opens a step view, the 16 white keys are the 16 steps, hold a step to set its note or lock a
  setting. [you]
- Live recording both ways, switchable: snapped to steps, or keeping your timing. [you]
- Push: following its start and stop is a setting; tempo is followed either way. [you]
- Patterns: one per set, and separate ones. [you] Read as: every set carries its own pattern, and there is also a bank
  of patterns to load into any set. [call: say if you meant something else]
- Saving while playing takes a snapshot and writes it when the music stops. [you]
- Arpeggiator and chords come after, with morphing, probability and swing. [you]
- Motion recording: you want to know it fits the processor before relying on it. [you]

## Controls [you: the plan, 2026-12-06; the exact keys are still [call]]

Modelled on the Roland, Korg and Elektron grooveboxes: pick a track, switch steps on, play, hold a step to edit it.
The FM-1 has no step buttons, so the 16 white keys become the step row while in the step view.

| Control | In the step view (SEQ) |
|---|---|
| 16 white keys | steps 1 to 16 of the page. Lit: the step is on. The playing step blinks |
| Tap a step | on or off (a note: the last one you played) |
| Hold a step + another key | sets its note. On part 4, more keys add or remove chord notes |
| Hold a step + K1 to K4 | locks that setting, as the current page shows it |
| Hold a step + ALGORITHM, SELECT, PRESETS | velocity, length, probability |
| Hold a step + SEL, then ALGORITHM, SELECT | ratchet, nudge |
| OCT-, OCT+ | step page 1 to 4 |
| Drums: black keys | choose the lane; the white keys are that lane's steps |
| SEQ again | back to playing the keys; the pattern goes on |

Ways to enter notes on a synth track, all three:

1. **Hold a step, play a key** (Elektron).
2. **Step record:** with STEP REC on, each key you play writes the cursor's step and moves on; a rest and a tie are on
   buttons (Roland, Korg).
3. **Real-time record:** REC while playing; notes snap to steps, or keep your timing as nudge (a setting). Knobs turned
   while recording are written as locks (motion recording).

- **PLAY/STOP** starts and stops; PLAY green while running, REC red while armed.
- **SEQ held** opens its settings: K1 length of this lane, K2 swing, K3 record (SNAP or FREE), K4 sync (OWN, CLOCK, or
  CLOCK + START).
- **SAVE** menu: SELECT gains **PATTERN** beside SOUND and SET, with SAVE, LOAD, CLEAR and INIT.
- Tempo and clock as on GLO.

## Behaviour [call]

- Resolution 96 ticks a beat, a step is a sixteenth. Without clock the tempo is the GLO BPM.
- Each lane has its own length, 1 to 64. Swing is one amount for the pattern, 50 to 75 %.
- Nudge up to just under half a step either way. A first step nudged early plays at the start.
- Probability is rolled once per step and pass; its ratchet hits go together.
- A lock holds until the next step of that lane that plays; then the knob's value returns. Up to 4 locks a synth step,
  2 a drum hit.
- A new step ends a note still sounding. No ties or slides yet.
- Undo keeps one earlier version of the pattern, separate from the 4 setup steps.

## Storage, and the one trade-off [open]

A pattern is stored packed, at most 4 KB. Proposed: **8 set patterns and 16 in the bank**.

- The room has to come from the **user drum kit area**: it would shrink from 212 KB to about 100 KB. Your kit 4 kit
  uses 60 KB, so it still fits, with about 40 KB to spare instead of 150 KB.
- If you want to keep that room, the alternative is fewer patterns: 8 set patterns and 4 in the bank.
- A pattern too full to pack into 4 KB (every step of every lane with locks) would be refused with a message.

Today's sounds, sets and kit are not touched.

Code room is also getting short: about 38 KB remain before the build's own safety margin (100 KB kept free ahead of
the built-in kits). That margin is a rule of ours and can be lowered. [call: lower it to 40 KB when needed]

## Built in three steps [call]

1. **Play and step entry:** PLAY/STOP, step view for notes and drum hits, lane length, swing, tempo and clock. Patterns
   held in working memory only, so lost at power off.
2. **Detail and recording:** locks, velocity, length, probability, ratchet, nudge, live and motion recording. Measured.
3. **Keeping patterns:** per set and bank, snapshot saving, undo, Push start and stop.

## Done means

1. A pattern entered on the unit plays in time with the effects running, with no late blocks.
2. With Push's clock it stays in time; with CLOCK + START it starts and stops with Push.
3. Everything entered is there after power off (step 3), and today's saves are unchanged.

## Not in these builds

Ties and slides, pattern chaining, sequence morph, MIDI out of the sequencer, arpeggiator and chords.

## Questions

1. Storage: take the room from the drum kit area (8 + 16 patterns), or keep it and have 8 + 4?
2. Do the controls above feel right, especially "hold a step + another key" for its note?
3. Is the three-step order good?
