# The second processor core

Date: 2026-12-05. Status: **approved 2026-12-05.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

## Intent

Use the chip's second core so there is room for the delay and effects before anything is trimmed. [you]

## What was measured (throwaway build, this unit)

Half the voices on the second core: 8 synth voices and drums went from 66 % (slowest block 2.34 ms) to 48 % (1.65 ms);
30 minutes with 12 voices and drums: no late blocks added, 2.57 million jobs, none refused, no wrong memory reads;
the owner heard no difference. Some FM-1 units are reported to have a second core that reads memory wrong now and
then; this one showed none in that run.

## Goals

- The same sound, with about a third more room. [call]
- A fault on the second core never stops the instrument: it carries on with one core. [call]
- Updating and recovery work as they do now. [you]

## Non-goals

Effects themselves (their own design), moving drums, screen or MIDI to the second core, running it between audio blocks.

## Approaches

(a) **Split the voices of each audio block between the cores** [call, as measured]: no added delay, simple. (b) The
second core renders only effects: nothing to gain until effects exist, and the voices stay tight. (c) The second core
works a block ahead: more room, but 3 ms more delay on the keys.

## How it works

- Each 32-sample slice: the first core steps the LFOs, hands the second core its voices, renders its own, waits, then
  adds both, mixes the drums and clips. [call]
- Sounding voices are dealt out alternately, so the load stays even whichever parts are playing. [call]
- **Fallback:** a job refused, late, a fault, or a wrong word in a memory check the second core makes on every job
  turns the second core off until the unit is switched off. The screen then shows `ONE CORE: POWER OFF` (switching off brings both back; a new
  build does too). Overload is handled as
  now (drum tails go first). [call]
- It is held before an update, a restart or a fault report, and at every start before anything else. Flash writes
  already happen only with the audio muted, when it has no job. [call]
- The console shows its state and offers a command that forces the fallback, for testing. [call]

## Done means

1. Sounds as before; measured load with the jam about a third lower.
2. The forced fallback keeps playing on one core and says so; after switching off and on, both cores run again.
3. Update over USB, update mode by keys, and both crash tests work, with the second core running.
4. Saving and loading work while it runs.
5. An hour of playing in normal use over the following days without a fallback. [call]

## Risk

The board code's notes say the start can fail on some units. Here it started every time in testing. If a build did not
start, the boot guard puts the unit into update mode after two tries.
