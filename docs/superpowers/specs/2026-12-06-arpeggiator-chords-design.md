# Arpeggiator and chords

Date: 2026-12-06. Status: **approved 2026-12-06** (layout, the arp leaves the sequencer's notes alone, chord list; randomise also reaches the pattern).

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely. **[open]** needs the owner.

## Intent

Hold a key, or play a chord on Push, and get an arpeggio in time with the music; build a chord from one key; and make
both change by chance, so a held note keeps moving. A companion to the sequencer and to Push. [you: "arp", "chords",
"morphing = randomisation"; the rest of the intent is read from the earlier sequencer design, which asks for
"morphing, probability and swing"]

## What exists

Keys and MIDI notes reach each part through `part_on` / `gb_part_note_on` (keys) and `midi_do` (MIDI, in the audio
interrupt). The sequencer's notes bypass both. Tempo and MIDI clock: `tempo.h`; ticks at 96 a beat and the lock to
MIDI clock: `seq.h` (`sq_clock_t`, `sq_follow_t`). Part 4 has four voices, parts 2, 3, 5, 6 one. The ARP button is
unused except as REST while step record is on.

## Goals

- An arpeggiator on each synth part, fed by the keys and by MIDI notes on that part's channel. [call: per part]
- Modes: UP, DOWN, UP-DOWN, RANDOM, AS PLAYED. Rate in note values (1/4 to 1/32, with triplets), octave range 1 to 4,
  gate length, swing, probability, and a randomise amount. LATCH keeps the notes after the keys are let go. [you: swing,
  probability, morphing; call: the rest]
- **Randomise** (morphing): a share of the steps play a different note from the pool, or the same one an octave away,
  by chance. 0 is the plain pattern; 100 % is the pool at random. [you: morphing as randomisation; call: how]
- **Chords:** a CHORD setting makes each key play a chord built on it: MAJ, MIN, 7, MIN7, MAJ7, SUS2, SUS4, DIM, or
  5 (power chord). On part 4 (four voices, POLY) the chord sounds together; on the one-voice parts the chord is only
  heard through the arpeggiator, which plays its notes in turn. [call: the list; the rule follows from the voices]
- The arp keeps time with the tempo: the GLO tempo, or MIDI clock from Push, locked as the sequencer is. [you: Push]

## Non-goals

Arpeggiating the sequencer's own notes (the pattern already holds its rhythm), chords in the step view (the steps
already hold chords on part 4), MPE, MIDI out, per-step arp patterns, more voices on the one-voice parts, an arp for
the drums.

## Anti-goals

- Hanging notes: letting go, switching the arp off or changing the part must always end every note it started.
- A different tempo from the sequencer when both run.
- Weakening update over USB, update mode, the boot guard, or flash safety (nothing is written while notes sound).
- Today's saves changing: old sets load with the arp off.

## Approaches

(a) **The arp sits in the note path of each part** [picked, call]: keys and MIDI notes of an arp-on part are held in a
list; the arp, clocked by the tempo, starts and stops the engine's notes. Nothing downstream changes; cost only while
it is on.
(b) The arp as a lane of the sequencer's pattern: reuses the player, but couples it to PLAY and to the pattern's
length, and cannot follow held notes.
(c) A separate MIDI-effect stage between input and engine, for all effects (stutter, MIDI delay, arp): the right shape
for the later MIDI effects, but nothing needs it yet. The arp is built so that it can be moved into it.

## Controls [call; the layout is open for the owner]

**ARP** opens the arp page for the selected part (press again or HOME to leave); the keys keep playing. ARP is lit
while this part's arp is on.

| | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| ARP page 1 | MODE (OFF, UP, DOWN, UPDN, RAND, ORDER) | RATE | OCTAVES | GATE |
| ARP page 2 (SELECT) | SWING | PROBABILITY | RANDOMISE | LATCH (OFF, ON) |
| ARP page 3 (SELECT) | CHORD (OFF, MAJ, MIN, 7, MIN7, MAJ7, SUS2, SUS4, DIM, 5) | | | |

- SELECT turns the pages as on ENV; PRESETS and ALGORITHM do what they do elsewhere. MODE OFF is how the arp is
  switched off. [call]
- **EDIT + ARP** in the step view is still REST in step record (no change).
- Settings belong to the part and the **set**: saved with it and by the autosave, not with the sound. [call]
- The screen names the settings with values, as the FX pages do; a held-notes line shows the list. [call]

## Behaviour [call]

- Rate in ticks of the 96-a-beat clock: 1/4 = 96 … 1/32 = 12, triplets 2/3 of the straight value. Default 1/16.
- Time: with the sequencer running, the arp's steps fall on the sequencer's ticks (so they stay together); otherwise on
  its own clock at the tempo in use, locked to MIDI clock as the sequencer is, restarted by the first key of a group.
- A step ends the note before it (gate 5 to 100 % of the step; 100 % joins steps). Swing and probability work as in the
  sequencer: every second step late by up to 75 %-style swing; a step that fails its probability is a rest.
- Pool = held notes (chord notes included) times the octave range, ordered by the mode; AS PLAYED keeps the order the
  keys were pressed in. Up to 8 held notes.
- Randomise: for each step, with that probability the note is picked from the whole pool at random, and one step in
  four of those goes an octave up or down within the range. The random source is the sequencer's (seeded at start).
- LATCH: the notes stay after release until the next key is pressed (which replaces them); switching LATCH off or the
  arp off ends them.
- Notes in an arp-on part's MIDI input are held in the list, not sounded; controllers, bend and sustain pass through.
- Switching the arp off, changing the part, CC 120 / 123, a USB unplug or a panic ends every note it sounds.

## Saving

Per part: mode, rate, octaves, gate, swing, probability, randomise, latch, chord (9 bytes × 5 parts). They go at the
end of the state record (version 9); older records load with every arp off and the defaults above. [call]

## Constraints

As before: own code; single-precision float; no static constructors; hardware-free logic builds and is tested on the
Mac; the audio interrupt owns the engine; the main loop changes shared state inside one `irq_save` stretch and never
nests; no flash write while notes sound; the slowest block must stay under the drop line (2.47 ms) with the dense
sequencer pattern plus an arp on every part; no flashing without the owner's go-ahead.

## Built in two steps [call]

1. **Arpeggiator:** the engine of the arp (pure, tested), the page, the note path for keys and MIDI, timing, saving.
2. **Chords:** the CHORD setting, its use by the arp and, on part 4, alone.

## Done means

1. On the unit, each setting of the page does what its row says, with name and value on screen, for keys and for notes
   from Push.
2. The arp stays in time with Push's clock and with the sequencer running; no hanging notes in any way of leaving.
3. Randomise at 0 is the plain pattern, at 100 % never leaves the pool.
4. Today's saves load unchanged with the arp off; the arp's settings come back after power off.
5. The CPU check with the dense pattern and an arp on every part: no late blocks.

## Open for the owner

- The layout above (ARP page, MODE OFF as the switch), and whether the arp should also treat the sequencer's notes
  (the draft says no).
- The chord list.
- Randomise reaching the sequencer's pattern: **yes** [you, 2026-12-06]; planned as a pattern setting on the SEQ page.

## Left to the builder

File layout, how the pool is ordered, screen wording, the random source's use, the exact swing formula.
