# SAVE menu, undo and a user guide

Date: 2026-12-06. Status: **approved 2026-12-06.**

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely.

## Intent

One place for saving and loading, a way back from a mistake the autosave has kept, a way to start clean, and a guide
that makes it plain where things go. [you]

## Goals

- Save, load, clear and initialize from the SAVE menu. [you]
- Undo, 4 steps, knob steps dropped first so that loads, INIT, CLEAR and SAVE stay (changed 2026-12-06 from 2 steps).
  [you] Redo. [call, proposed and not objected to]
- A user guide that matches the instrument. [you]

## Non-goals

History kept over a power off, naming sounds, copying between places, undo of single MIDI controller moves.

## Anti-goals

- Anything destroyed by one press without a way back.
- A change to how today's quick ways work (PRESETS for sounds, HOME + key for sets).
- Losing or altering anything saved today.

## Approaches (undo)

(a) **Copies of the whole setup in working memory** [picked, call]: under 400 bytes each, restores exactly, simple.
(b) A log of single changes: finer steps, but every control needs its own way back. (c) The older copy that flash keeps
of each record: survives power off, but only one step, and the autosave overwrites it within seconds.

## The SAVE menu [you: the layout]

| Control | In the menu |
|---|---|
| SELECT | what: SOUND or SET |
| ALGORITHM | action: SAVE, LOAD, CLEAR or INIT |
| PRESETS | place |
| SAVE | do it |
| HOME | cancel |

- It always opens on SAVE. The screen names the action, the place, and what is there. [call]
- **SAVE:** as today.
- **LOAD:** a sound from your own places into the current part (a changed sound waits at 00 EDITED, as with PRESETS);
  or a set, as HOME + key does. An empty place does nothing. [call]
- **CLEAR:** empties one of your own sound places or a set. The screen says what will be cleared before you press.
  A part playing a cleared sound keeps it, marked changed (`*`). [call]
- **INIT SOUND:** the current part takes its list's 01 INIT sound (no sends, defaults). What you had waits at 00 EDITED
  if it was changed. [call]
- **INIT SET:** the whole instrument as at first power on: every part 01 INIT, drum lanes, effects and tempo at their
  defaults, scale off. Your saved sets and sounds are not touched, SAVE WAITS stays. The autosave will keep the result;
  undo brings the old one back. [call]
- INIT shows no place (PRESETS does nothing). [call]
- **Drums** have no sound places. With SOUND, only INIT is offered: lane settings and the drum effect sends go to
  defaults, the kit stays. [call]
- LOAD and INIT act at once. SAVE and CLEAR write to flash, so they wait as SAVE does today (SAVE WAITS). [call]

## Undo [you: in GLO; 4 steps, big actions protected]

- On the GLO page: **SEL** = undo, **ENV** = redo. The screen names what each would bring back, or shows none. [call]
- A step is taken before: loading a set or a sound (menu, PRESETS, HOME + key), INIT, CLEAR, SAVE over a place, and the
  first panel knob turn after 3 s without one. A run of turns, or of PRESETS clicks, is one step. [call]
- Undo restores the setup: all sounds with their 00 EDITED, drums, effects, tempo, scale. The part on screen stays.
  Notes held keep their release; echoes carry on. [call]
- Undoing a SAVE or CLEAR also puts back what the place held (a write, which waits like SAVE). [call]
- Anything new after an undo drops the redo. [call]
- Held in working memory: gone after power off, and the screen says there is nothing to undo. [call]
- MIDI controller moves from outside make no step of their own. [call]

## User guide

`docs/user-guide.md`: every control and page, parts and sounds, where things are saved and loaded, effects, tempo and
MIDI (channels, controllers, clock), the one-core notice, update mode and recovery. Plain words, checked against the
code. [call]

## Constraints

As before: own code; single-precision float; hardware-free logic builds and is tested on the Mac; no flash write while
notes sound; update over USB, update mode by OCT- + OCT+ and the boot guard keep working; no flashing without the
owner's go-ahead.

## Done means

1. On the unit, each action of the menu does what is written above, for sounds, sets and the drums.
2. Undo and redo return exactly the states that were there; turning knobs never pushes out a big action; a cleared or overwritten place comes back.
3. Today's saves and sounds load unchanged.
4. The guide matches what the unit does.

## Left to the builder

Screen wording and layout, how steps are held, file layout.
