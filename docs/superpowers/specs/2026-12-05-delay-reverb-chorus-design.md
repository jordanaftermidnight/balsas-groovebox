# Delay, reverb and chorus

Date: 2026-12-05. Status: **approved 2026-12-05.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

Where this differs from `2026-12-05-build1-panel-sounds-design.md` (the FX button), this document wins.

## Intent

Echoes in time with the music, with feedback to push and twist while playing; also reverb and chorus. Simple effects on
the FM-1, shaped by send amounts, a filter and a few tweaks. Richer algorithms belong to a later VST or hardware
version. [you]

## Goals

- One shared delay, reverb and chorus; each part adds as much of each as it likes. [you]
- Delay times as note values, following MIDI clock. [you: synced]
- Feedback can be pushed into self-oscillation and brought back by hand. [you: push and twist live]
- Nothing saved today changes or is lost: old sounds and sets load with all sends at zero. [call]

## Non-goals

Stereo (one output), ping-pong, per-part effect settings, effects on an audio input (there is none), MIDI control of the
effects, MIDI delay (with the other MIDI effects), richer algorithms, clock output, following start and stop.

## Anti-goals

- Dropped notes or late audio blocks in normal playing.
- A runaway that gets louder than the instrument gets today (half of full scale).
- A save that clicks, or that is held for good by a delay feeding itself.
- Weakening update over USB, update mode by OCT- + OCT+, or the boot guard.

## Approaches

(a) **Three shared effects fed by sends** [picked, you]: control over what gets wet; the cost does not grow with the
number of parts. (b) A chorus on each part, delay and reverb shared: more control, more processor time and pages.
(c) One chain over the whole mix: simplest, but drums and bass get the same effects as everything else.

## What was measured (throwaway build, this unit)

Rough versions of all three over the busy jam, two cores: slowest block from 1.63 ms to 1.94 ms (limit 2.90, shedding
starts at 2.47), average load from about 40 % to about 63 %, no late blocks. The memory at `0x01C20000..0x01C74000`
(344 KB, above the app's 96 KB) passed a two-pattern test. One-core fallback with effects: **not measured**.

## Controls

| Control | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| **SEL** pressed (synth parts) [you] | filter type | LEVEL | | |
| **FX**, page 1: this part's sends | DELAY | REVERB | CHORUS | |
| FX, page 2: delay | TIME | FEEDBACK | FILTER | LEVEL |
| FX, page 3: reverb | SIZE | DAMPING | FROM DELAY | LEVEL |
| FX, page 4: chorus | SPEED | DEPTH | | LEVEL |

- The layout is agreed. [you]
- SELECT turns the FX pages, as on ENV. Press the button again or HOME to leave. Keys keep playing. FX always opens
  on page 1. [call]
- The old FX page (filter type, LEVEL) is now opened by SEL. [you]
- **Drums:** SEL held stays the second knob layer. [you] Each lane's SEND (SEL + K4, saved today but unconnected) is its
  delay send. FX on the drum part: page 1 has REVERB and CHORUS for the whole drum mix on K2 and K3 and says that delay
  is per lane; pages 2 to 4 are the same as on any part. [call]
- ALGORITHM and PRESETS do what they do on other pages. [call]
- Lights: FX lit while an FX page is open, SEL lit while its page is open. [call]

## The effects

**Delay.**
- TIME: 1/32, 1/16T, 1/16, 1/8T, 1/16D, 1/8, 1/4T, 1/8D, 1/4, 1/4D, 1/2. Up to 3 s; a longer value is halved until it
  fits and the screen shows what is playing. [call]
- A change of time or tempo slides, bending the echoes' pitch as a tape delay does. [call]
- FEEDBACK: from one echo to past self-oscillation, soft-limited inside the loop. [you: push it; call: the limit]
- FILTER: one knob in the loop, middle off, left darker, right thinner, so each repeat changes more. [call]

**Reverb.** Mono, eight combs and four all-passes (the larger of the two measured). SIZE, DAMPING, LEVEL, and FROM
DELAY, which sends the echoes into it. [call]

**Chorus.** One modulated delay line. SPEED, DEPTH, LEVEL. [call]

Starting values: all sends 0; time 1/8D; feedback about 40 % of the knob; filter middle; reverb size and damping middle,
from delay 0; chorus speed slow, depth middle; return levels full. [call]

## Tempo

- MIDI clock from USB or TRS is followed when it arrives. [you] Small jitter in the clock must not make the echoes
  waver. [call]
- With no clock, a BPM set on GLO, K4 (40 to 240, starts at 120); the page shows when the tempo comes from outside. [call]
- If the clock stops, the last tempo stays until K4 is turned, so the echoes do not jump. [call]

## Saving

- A part's three sends belong to its sound: saved with it, changed by PRESETS, kept by "00 EDITED". [you]
- Delay, reverb and chorus settings, the drums' reverb and chorus sends, and BPM belong to the set and the autosave.
  Changing a sound never changes them. [you for the effect settings; call for the rest]
- Built-in sounds start with their sends at 0. [call]
- Loading a set changes the effect settings at once; echoes already sounding carry on into them. [call]
- A flash write mutes the audio. Changed 2026-12-06 after trying it on the unit [you]:
  - A **SAVE press** waits for notes. It waits for the echoes to die only if **SAVE WAITS** on GLO (SELECT) is set to
    ECHOES; the default is NOTES. Writing under echoes pauses them briefly, with a fade out and in. [call: the fade]
  - The **autosave** waits for the echoes, but after 15 s with no notes and no changes it writes anyway. [you]
  - The setting belongs to the instrument: loading a set does not change it. [call]
  - The kit upload still waits for notes and echoes. [call]

## Limits and faults

- On one core (fallback), the reverb switches off if the measurement on the real build says it does not fit, and the
  screen says so. [call]
- All sound off (MIDI CC 120) silences the echo and reverb tails too. [call]
- The effects run on the first core after the voices. Moving the reverb to the second core is kept for later, if the
  time is needed. [call]

## Constraints

As in the first design: own code; nothing from Felucca's source (the memory region was learnt from its memory map; no
code is taken); single-precision float; no static constructors; hardware-free logic builds and is tested on the Mac; no
flashing without the owner's go-ahead. The large buffers go in their own linker section above the app's RAM, zeroed at
start, so the build sees their size.

## Done means

1. On the unit, every control above does what its row says, with name and value on screen.
2. With clock from Push, echoes stay in time and follow a tempo change; with no clock they follow GLO.
3. Feedback at maximum builds up, stays within the level limit, and dies away when turned down.
4. Today's sounds and sets load unchanged and dry; sends and effect settings survive power off.
5. The busy jam with all effects: no late blocks on two cores; on one core, measured and handled.
6. Saving follows SAVE WAITS; nothing clicks; the autosave is never held for good.
7. Update over USB, update mode by keys and the crash tests still work.

## Left to the builder

File layout, buffer formats, filter and limiter shapes, knob curves, how clock tempo is smoothed, how "died away" is
judged, storage field order.
