# Effects on the second core

Date: 2026-12-06. Status: **approved 2026-12-06.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

## Intent

Win processor room before the sequencer. [you: move the reverb to the second core, test] The busy jam with all sends up
peaked at 2.33 ms of a 2.90 ms block; drum hits are dropped from 2.47 ms.

## Goals

- All three effects run on the second core while both render voices. [you approved: all three, not only the reverb]
- The slowest block of that jam comes down; the estimate is about 2.0 ms. [call, to be measured]

## Non-goals

New effects or settings, moving drums, screen or MIDI to the second core.

## Anti-goals

- A change anyone would hear, in sound or timing.
- A fault on the second core stopping the instrument.

## Approaches

(a) **All effects on the second core, one 32-sample slice behind** [picked]: runs truly alongside the voices.
(b) Reverb only, a slice behind: same work, about half the gain. (c) Same slice, no delay: the effects need every voice
finished first, so the cores would mostly take turns.

## How

- Each slice, the effects work on what was sent in the slice before. Wet sound is 0.73 ms late; dry sound is not.
  Echo spacing is unchanged; the delay time is not shortened to compensate, which would make repeats drift. [call]
- One core and two cores sound the same: the one-slice step is there in both. [call]
- When the effects are running, the first core takes more of the voices. How many more is set by measurement. [call]
- Second core off (fault): everything on the first core, reverb off, as today. A slice whose job fails goes without
  its wet sound. [call]

## Done means

1. Mac tests: split and whole renders agree with the effects on; the echo arrives one slice after the delay time.
2. On the unit: the busy jam's slowest block against 2.33 ms, no late blocks, no wrong memory reads, stack in bounds.
3. A 30-minute run with the effects going: the second core stays on.
4. One core still copes; update and recovery work.
