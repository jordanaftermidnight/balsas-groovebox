# Sequencer

Date: 2026-12-06. Status: **DRAFT. Not approved.** Written while the owner was away.

Marks: **[you]** decided by the owner earlier. **[call]** the writer's choice, change freely. **[open]** needs the owner.

## What is built so far

Only the timing core (`firmware/seq.h`, tested on the Mac): given a pattern and a stream of ticks it says which notes
start and stop, which drum lanes hit, and which settings are locked. Nothing on the unit uses it. No panel, screen,
saving or tempo wiring.

## Already decided

- A lane for the drums and one for each synth part. [you]
- 16 steps a page, up to 64. [call, 2026-12-03]
- Notes, velocity, length, parameter locks (per drum lane), ratchets 1 to 4, nudge, probability, swing. [you: locks,
  ratchets, nudge, probability]
- A locked drum step changes only that lane. [call, 2026-12-03]
- No step conditions. [you]
- Follows Push 3's clock when connected. [you]
- Motion recording on 2 knobs; whether it fits the processor is to be measured first. [you want to know]

## The core's choices

- **Resolution:** 96 ticks a beat; a step (1/16) is 24. MIDI clock gives one in four, the rest are filled in. [call]
- **Each lane has its own length**, 1 to 64, so lanes can drift against each other. [call]
- **Swing:** one amount for the pattern, 50 to 75 %. 75 puts every second step half a step late. [call]
- **Nudge:** up to 11 ticks (just under half a step) early or late. A first step nudged early plays at the start when
  playback begins. [call]
- **Ratchet:** 2 to 4 even hits inside the step. [call]
- **Probability:** rolled once per step and pass; its ratchet hits go together. [call]
- **Chords:** part 4's steps hold up to 4 notes. Other parts play one. [call]
- **Locks:** up to 4 on a synth step, 2 on a drum hit. A lock holds until the next step of that lane that plays, then
  the knob's value returns. [call]
- **A new step while a note still sounds** ends it first. No ties or slides yet. [call]

## Open questions for the owner

1. **Entering steps.** Proposed: SEQ opens a step view; the 16 white keys are the 16 steps; hold a step and play a key
   for its note, or turn a knob to lock it. Does that match how you want to punch in a pattern?
2. **Live recording.** Proposed: REC while playing records what you play, snapped to the step. Snap fully, or keep your
   timing as nudge?
3. **PLAY and Push.** Should the sequencer also start and stop with Push's transport, or only follow its tempo?
4. **Where patterns are saved.** Proposed: a pattern belongs to a set (8 sets, 8 patterns). Or separate patterns you can
   combine with any set? This changes what is stored on the unit.
5. **Saving while playing.** A flash write mutes the audio. Proposed (your idea from 2026-12-05): a snapshot taken at
   once and written when the music stops.
6. **Arpeggiator and chords** (next after this): anything the sequencer should leave room for?

## Not in the first sequencer build

Ties and slides, pattern chaining, sequence morph, MIDI out of the sequencer, step conditions.
