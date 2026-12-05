# Shapes on parts 2 to 4, key and scale, and one way to save

Date: 2026-12-05. Status: **approved 2026-12-05.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

## Intent

Make ALGORITHM useful, keep playing in key, and make saving understandable. [you]

## 1. Shapes on parts 2 to 4

- ALGORITHM picks one of Balsas's other engines for the selected part: **Analog, PM, Fold, Warp, Reso, Formant**.
  Wavetable and Bytebeat are not offered here; they are parts 5 and 6. [you, corrected 2026-12-05]
- K3 and K4 take each shape's Balsas names: Analog MORPH / WIDTH (today shown as TIMBRE / COLOUR), PM INDEX / RATIO,
  Fold GAIN / OFFSET, Warp AMOUNT / BEND, Reso RESO / WINDOW, Formant VOWEL / SHIFT. [call: use Balsas's names]
- The shape belongs to the sound: saving a sound keeps it, loading brings it back. Today's sounds and the 32 built in
  are Analog. [call]
- **Measured 2026-12-05:** with sine and cosine from a table (swapped in by the build's own header, Balsas unmodified)
  every shape costs no more per voice than Analog: Analog 6.5 %, PM 5, Fold 6, Warp 4.8, Reso 4.5, Formant 6.3. With
  the library sine PM, Warp and Reso cost about 11 %. So all six shapes are offered, with four voices on part 4, and
  nothing is trimmed. The table is used. [call]
- Bytebeat's pitch on part 6 is capped at 4 kHz, so its top end cannot push drum hits out. [call]

## 2. Key and scale

| GLO page | Choices | Default |
|---|---|---|
| K1 KEY | C to B | C |
| K2 SCALE | CHROMATIC (off), MAJOR, MINOR, DORIAN, PENT MAJ, PENT MIN, BLUES, WHOLE TONE, HARM MINOR, PHRYGIAN, LYDIAN, MIXOLYDIAN | CHROMATIC |
| K3 MODE | SNAP, FOLD | SNAP [you] |

- **SNAP:** a key or MIDI note outside the scale plays the nearest note in it (a tie goes down). [you]
- **FOLD:** the white keys step through the scale, one note each, from the key's root; the black keys are silent. [you:
  "something like B"; call: the black keys] MIDI notes are snapped, not folded. [call]
- Synth parts only; the drums are left alone. [you]
- A note's release always stops the note its press started, even if the key or scale changed meanwhile. [call]
- Lights: with a scale chosen, SNAP lights the keys that are in the scale and FOLD the white keys; the root is brighter.
  With CHROMATIC, as today. [call]
- The same 12 scales as Balsas, in our own code, since Balsas's version uses double precision. [call]
- Key, scale and mode are remembered over power off and kept in sets. [call]

## 3. Saving and loading

Names: a **sound** is one part; a **set** is the whole instrument (today's eight slots). [call]

```
Press SAVE
   SAVE   SOUND  P4        SELECT: SOUND or SET
   TO     U07              PRESETS: the place
   REPLACES SOFT PAD       or EMPTY
Press SAVE: write      HOME: cancel
```

- SAVE does all saving. [you] On the drums only SET is offered. [call]
- A set save waits for silence, as today, and the screen says so. [call]
- **Loading a sound:** PRESETS, as today. **Loading a set:** hold HOME, press a white key (1 to 8). HOME never saves
  any more. [you]
- A quick press of HOME only goes home or cancels; the sets appear when it is kept down (0.4 s) or a set key is
  pressed with it. [you]
- While the sets show: the eight keys are lit for sets that hold something and dark for empty ones, the current one
  blinks, and the screen lists them the same way. After a load or save, success or failure shows there. [you: indicate
  it; call: how]
- Existing slots are sets 1 to 8; own sounds keep their places.

## Approaches

Scale: (a) snap only; (b) fold only; (c) lights only; (d) **snap and fold, chosen on GLO** [picked, you].
Saving: (a) keep two ways and add button combinations; (b) **SAVE does all saving, HOME only loads** [picked, you].

## Goals, non-goals, anti-goals

- Goals: the three above. 
- Non-goals: chords and arpeggiator, per-part scales, the vocoder, naming sets.
- Anti-goals: losing or changing anything already saved; a stuck note; overwriting something by holding a key too long.

## Done means

1. ALGORITHM switches between the six shapes on parts 2 to 4, and a saved sound brings its shape back.
2. In SNAP and FOLD no note outside the scale sounds from keys or MIDI, and changing key while holding leaves nothing
   stuck.
3. Sounds and sets save only through SAVE; HOME + key loads; the lights and screen show which sets are filled.
4. Today's sets, own sounds and settings load unchanged.
5. Update over USB, update mode by keys and the crash test still work.

## Left to the builder

How the new settings are laid out in storage without moving what is already there.
