# FM-1 groovebox firmware: design

Date: 2026-12-03, second draft (own code, on `felucca-bsp`). Status: **approved 2026-12-03.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely. **[open]** needs an answer.

## Intent

Own firmware for the M-VAVE FM-1 (board "DX7 MB V07", JieLi AC791N): a small groovebox in the spirit of the Electribe
EA-1 and kit 1, a companion to a Push 3 standalone, playable with MPE / polyphonic aftertouch over MIDI, with Balsas as
its synth voice. Own filter and own features throughout. [you]

## Goals

- Sampled drums from the owner's samples, 7 to 8 lanes, independent locks per lane. [you; call: build 8]
- Two mono Balsas parts and one 4-voice MPE Balsas part, each voice with our own filter. [you]
- Up to 12 sounding voices with voice priority. [you: test 10 to 12; call: 12, fallback 10]
- Sequencer with parameter locks, ratchets, nudge and probability. No step conditions. [you: hide; call: not built]
- Plays from the Push 3 and follows its clock. [you: companion; call: clock follow]

## Non-goals (first version)

- Vocoder. [you, from the earlier proposal]
- Balsas Bytebeat, CV, S/PDIF and module hardware features. [call]
- Bluetooth, Wi-Fi, USB host, second core, other devices. [call: second core can be a later speed-up]
- A designed UI. [you: later]
- Reading Felucca projects or presets. [call]
- Hardware mods. [call]

## Anti-goals (a failure even if it runs)

- Mono or poly notes cut by drums.
- Audible dropouts in normal playing.
- A build that cannot be replaced over USB or recovered with the tools already tested.

## Approaches

**Base.** (a) Own app on fm1-base: boot guard, drivers, storage, simulator ready; beta. (b) **Own app and platform on
`felucca-bsp`** [picked, you]: more ownership; screen drawing, panel handling, storage, simulator and boot guard are
ours to write. (c) Everything including chip drivers and startup: highest risk to the unit, no musical gain. (An
earlier draft forked Felucca; dropped so the code is our own.)

**Drums.** (a) Synthesized drums. (b) **Sampled drums** [picked, you]: independent lane settings, like Electribe 2 and
Digitakt. (c) A synth drum engine of our own: possible later.

**Voice limit.** (a) 8: does not fit 2 + 4 + drums. (b) **12** [picked]: ran in testing, thin margin. (c) 10: fallback.

## What we reuse and what we write

| Reused, `felucca-bsp` (MPL-2.0) | Written by us |
|---|---|
| Chip startup, clock, interrupts, guards | Main loop, **boot-loop guard**, crash report |
| USB MIDI / serial / audio, TRS UART | MIDI and MPE handling, console |
| Flash driver | Storage, project format (two copies per object) |
| Update loader, packaging, installer, rescue tool | Update entry hooks |
| Screen transfer, key and knob scan, audio DMA | Drawing, fonts, controls, LEDs |
| | Audio engine, voices, filter, drums, effects, sequencer, Mac simulator and tests |
| JieLi SDK boot files (Apache-2.0) | |

- `examples/hwtest` already has a boot guard, an update entry and a USB console. Start from that skeleton (MPL-2.0
  files stay MPL-2.0). [call]
- New code is written from this design. Felucca's source was read during exploration; it is not copied or ported.
  Facts learned about the chip are used. [call]

## Layout

| Part | Voices |
|---|---|
| 1: drums, 8 lanes | 6 normally, see priority |
| 2: Balsas, mono | 1, reserved |
| 3: Balsas, mono | 1, reserved |
| 4: Balsas, poly, MPE | 4, reserved |

## Voice priority [call]

- Shared limit 12. The six synth reservations are guaranteed.
- Drums may use any free voice, including idle reserved ones. A synth note takes it back from the oldest drum hit.
- A taken voice fades over one 32-sample block.
- A lane is mono: a new hit restarts it. Closed hat chokes open hat.
- Part 4 beyond 4 notes: take the oldest released, then oldest held, never the lowest held note.
- Overload (two audio blocks in a row above 85 %): drop the oldest drum hit, then the oldest released synth tail, then a
  held poly note that is not the lowest. Never a mono part.

## Voices

- Balsas from `jordanaftermidnight/balsas` at a2107a6, kept as C++, with shims for `<cmath>` and `<cstdint>`. [call]
- All our code uses single-precision float, built with `-mcpu=r3 -mfprev1 -ffp-contract=off`. No `double`. [call]
- Float traps (EMU_CON bits 16 to 20) cleared at startup. [call]
- Per voice: Balsas shape, our filter, our amplitude and filter envelopes, glide and smoothing. One LFO per part. [call]
- **Filter: our own.** [you] A 2-pole state-variable filter (low, band, high pass; cutoff, resonance; zero-delay form),
  written from the published method, in float. [call]
- Shape order: Analog, PM, Fold, Warp / Reso, Formant, Table. [you, from the earlier proposal] Each measured on the
  device before it is kept.
- PM, Fold, Warp and Reso use `sin` / `cos` per sample, which are software calls here: use tables. [call]
- Table needs 131,840 bytes as floats. Whether it fits depends on our memory map; decide when reached. [call]

## Drums and samples

Changed 2026-12-05 [you: ADPCM, built-in plus user kit; kit 1, kit 2, kit 3]:

- 8 lanes: kick, snare, closed hat, open hat, clap, tom, cymbal, rim. Per lane: level, tune, decay. [call] No pan yet:
  the engine is mono.
- 4-bit IMA ADPCM, mono 44.1 kHz: four times the room of 16-bit.
- Built-in kits in the firmware image at a fixed address (kit 1, kit 2, kit 3, from the owner's Mac). Their
  licence is unknown: never in the repository or a published build.
- One user kit uploaded over USB into `0x97000..0xCDFFF`.
- Non-goals: moving samples between kits on the unit; a drum synth engine. [you]

## Sequencer and effects

- 4 parts, 16 steps a page, up to 64 steps. [call; 16 steps from the earlier proposal]
- Notes, velocity, length, parameter locks (per drum lane on part 1), ratchets x1 to x4, nudge, probability, swing.
  [you for locks, ratchets, nudge, probability]
- A locked drum step changes only that lane; a hit keeps its values until it ends. [call]
- Motion recording on 2 knobs. One delay. [call, from the earlier proposal]
- 8 projects. [call]

Saving while a pattern plays (noted 2026-12-05, to be designed with build 3): a flash write mutes the audio, so
nothing is written while sound plays. Idea [you]: a save-state snapshot (taken at once, written when the music stops),
with saving, loading and deleting presets done by hand. Whether motion recording fits the processor is to be measured;
the owner wants to know before relying on it.

## Screens and controls (first version)

Plain and functional: part and engine page, parameter pages on the encoders, a step grid on keys and LEDs, tempo,
project save and load, CPU load. [call] The designed UI is a later version and may cut features to fit the FM-1's
screen. [you]

## MIDI

- Part 4 is an MPE lower zone: per-note pitch bend, CC74, channel pressure; polyphonic aftertouch also accepted. [you]
- MPE members 2 to 8, drums on 10, part 2 on 11, part 3 on 12, all settable. [call]
- Clock, start and stop followed. [call]
- USB or TRS to the Push 3: **unverified** which is practical.

## Safety rules

- First build to reach the unit: skeleton only, with the boot guard (two failed boots enter update mode), update over
  USB and update mode by key hold. Each is tried on the device before any sound code is added. [call]
- Every later build keeps those three.
- Recovery tools and the flash dump are in `../backup` and `../unbricker`. Writing a dump back has not been tried. An
  interrupted install may need the RP2040 Transporter (not built).
- No flashing without the owner's go-ahead.

## Evidence so far

Measured on this unit on 2026-12-03 with Balsas Analog **inside Felucca**: about 6 % CPU per voice; 6 Balsas 54 %;
10 voices 69 %; up to 12 voices 73 % (slowest block 2.62 of 2.90 ms). Our platform, filter and sample drums will give
different numbers: treat these as estimates and measure again at each step. Build facts: JieLi clang 4.0.1 compiles
Balsas unchanged; r3 `libm` links.

## Later (each needs its own design)

- Designed UI. VST plugin, web synth, future hardware groovebox. [you]
- To keep that open, voices, filter, drums, priority and sequencer have no hardware access and build on a computer.
  [call]
- Licence: our own files GPL-3.0-or-later, matching Balsas; `felucca-bsp` files stay MPL-2.0. As author you may
  relicense your own code for the other forms. [open: change if you want another licence]

## UI ideas (collect here)

- Electribe-style layout; features may be cut to fit the FM-1's screen. [you]

## Done means

1. Boots, updates over USB, and saves and restores projects across power-off.
2. 2 + 4 Balsas notes with filter and 6 drum lanes running from the sequencer, with locks, for 10 minutes: no synth
   voice lost, no new late blocks. If this fails at 12 voices, the limit drops to 10.
3. A lock on one drum lane changes only that lane.
4. Per-note bend, slide and pressure from the Push 3 on part 4.

## Build order

1. Skeleton and safety (boot guard, update, update mode), on the device.
2. Audio engine, one Balsas voice, our filter; Mac simulator; measure.
3. Voices and priority; MIDI.
4. Screens and controls enough to use it.
5. Sample upload and drum lanes.
6. Sequencer, then lane locks.
7. Storage of projects.
8. MPE.
9. Delay, then further Balsas shapes one at a time.

This is large. Each step ends in something that runs, and gets its own plan. [call]

**Order changed 2026-12-04 [you]:** steps 1 to 3 are done. Next is **7 (storage)**, before 5 (sample upload and drum
lanes), then the rest. Where step 4 (screens and controls) falls is decided after 7; storage brings only the screen
feedback it needs. Storage starts with the parts' sounds, in a versioned format that later holds drums and sequences.

## Left to the builder

File layout, flash and memory maps, font, test harness, console commands.

## Ideas to design later (noted 2026-12-05, none approved for building)

- An FM engine unlike the DX7-style ones on the stock and other firmware [you]. Directions offered: cross-FM between the
  two mono parts; drum hits as FM modulators; free-ratio FM with feedback; MPE on FM amount. Balsas's PM shape could be
  its base.
- **FM drum synth engine** [you, 2026-12-05: "that could work"; replaces the earlier non-goal]: a synthesised kit in the
  same 8 lanes; each lane a small FM voice; OP1 to OP6 pick the lane's modulator (free-ratio sine, feedback, noise,
  click, a sample from the loaded kit, a mono part). Later step with its own design; measure one voice first.
- Buttons [you: think about them]. Proposed: OP1 to OP4 select the part; OP5, OP6 knob pages; OP1 held + keys mute drum
  lanes; MONO / POLY voice mode; PIT octave, tune, glide; GLO tempo and MIDI channels; keep two free for the sequencer.
  Only OCT- (0), OCT+ (1), FX (2) and HOME (8) are identified on the unit so far.

## Notes for build 2 (gathered 2026-12-05, not decided)

- The app has 96 KB of RAM; about 24 KB of static data is in use. The wavetable bank (8 tables x 8 mip levels x 512
  points) is 131 KB as floats: it does not fit in RAM. In flash it would fit beside the code and kits (built by the
  build tool), as 16-bit it is 64 KB. How fast it reads from flash while playing is unmeasured.
- Per sample, PM calls sine twice, Warp twice, Reso twice (sine and cosine), Fold once; sine is a software routine on
  this chip. A shared sine table is the likely first measure. Formant uses sine and cosine only when its settings
  change.

## Ideas from the owner after build 1 was installed (2026-12-05, to be designed)

- OP5 and OP6 (free under EDIT) should hold something: a grain or wavetable synth and a Bytebeat engine as two more
  parts; or an FM-style modulation effect that uses OP1 to OP6.
- LEDs: the white keys and the menu buttons lit; the black keys dark, or lit only momentarily.

## Parts 5 and 6, and the lights (owner, 2026-12-05)

- Part 5 (OP5) is a wavetable voice, part 6 (OP6) a Bytebeat voice. Full members of the voice matrix, like the other
  parts (not texture extras outside it), though textures are a main use. Each has its own sound list and its own
  sequencer lane. To be designed.
- Lights: white keys and menu buttons lit, black keys dark or only momentarily. Built as: those glow dimly; anything
  held, the open page, a shifted octave and, with EDIT, the current part and voice mode are fully lit; with EDIT the
  black keys that do something glow.

## MIDI effects wanted (owner, 2026-12-05)

Stutter, arpeggiator, sequencer, sequence morph, probability, MIDI delay. To be designed with build 3. They decide
which notes play, so they cost little processor time.
The owner also wants to see how the second processor core can be used, before anything is trimmed for audio effects.

## Next after parts 5 and 6 are tested (owner, 2026-12-05)

ALGORITHM picks the shape on parts 2 to 4 (yes [you]): Analog, Wavetable, Bytebeat first, which already run and are
measured. PM, Fold, Warp, Reso and Formant as their own build, after a faster sine and a measurement.

## Chords and scales (owner, 2026-12-05)

Add chords and scales. [you, agreed] Key and scale are a global setting on GLO and come with the shape selection for
parts 2 to 4. Chord mode and type are on ARP and come with the arpeggiator. Balsas has its own scale code (core/src/vf/scale.*). Chords need voices: part 4
has four, every other part has one.

## Saving, reworked (owner: "can work", 2026-12-05; to be designed with the shape selection and scales)

SAVE does all saving and the screen names what happens: SELECT chooses SOUND (this part) or SET (the whole instrument,
the eight slots renamed), PRESETS the place, SAVE writes, HOME cancels. HOME held + a white key only loads. The owner
wants the state indicated as well; proposed: while HOME is held the eight keys light for sets that hold something, the
current one stands out, and the screen names them. Existing saves carry over.
