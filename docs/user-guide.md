# Balsas Groovebox: user guide

Six parts (drums and five synths), a shared delay, reverb and chorus, played from the FM-1 or over MIDI.

## The panel

| Control | What it does |
|---|---|
| **MASTER** | Volume. |
| **SELECT** | Depends on the page: filter envelope amount, turning pages, a menu choice. |
| **ALGORITHM** | Shape on parts 2 to 4. In the SAVE menu: the action. |
| **K1 to K4** | The four settings shown on screen, top to bottom. |
| **PRESETS** | The part's sound, or the drum kit. In the SAVE menu: the place. |
| **HOME** | Press: back to the home page, or cancel. Hold: load a set. |
| **SAVE** | Opens the SAVE menu; press again to carry it out. |
| **ENV** | Envelope pages. On GLO: redo. |
| **LFO** | LFO page. |
| **FX** | Effect pages. |
| **SEL** | Synth parts: filter type and level. Drums: held, the second set of knobs. On GLO: undo. |
| **GLO** | Key, scale, tempo, saving, undo. |
| **EDIT** | Held: the black keys become functions. |
| **OCT-, OCT+** | Octave down and up, three each way. Press both together for no shift. Hold both 5 s: update mode. |
| **SEQ** | The step view of the sequencer. |
| **PLAY/STOP** | Starts and stops the sequencer; its light is green while it runs. |
| **ARP** | The arpeggiator's pages (the REST button while step record is on). |
| **REC** | Arms recording; red while armed. |

A knob turned past the middle (64) of its range rests there on the way: it is neutral for several settings. A quick
spin goes straight past.

Press a page's button again to leave it. Lights: white keys and buttons glow; what is held or open is fully lit.

## Parts

| Part | Choose with | Voices | MIDI channel |
|---|---|---|---|
| Drums | EDIT + OP1 | 8 lanes | 10 |
| 2 | EDIT + OP2 | 1 | 11 |
| 3 | EDIT + OP3 | 1 | 12 |
| 4 | EDIT + OP4 | 4, or 1 | 1 to 8 |
| 5 (wavetable) | EDIT + OP5 | 1 | 13 |
| 6 (Bytebeat) | EDIT + OP6 | 1 | 14 |

The top line of the screen shows the parts, with yours marked. With EDIT held:

- **PIT** opens the pitch page.
- **MONO** and **POLY** set part 4 to one voice or four, while part 4 is the selected one.

## Playing

The keys play the selected synth part at one strength. On the drums, the first eight white keys play kick, snare,
closed hat, open hat, clap, tom, cymbal and rim.

**Key and scale** (GLO) apply to the synth parts, from the keys and from MIDI:

- **SNAP:** a note outside the scale moves to the nearest one in it.
- **FOLD:** the white keys play the scale note by note from the root, and the black keys are silent. Over MIDI, notes
  snap as above.

Scales: chromatic (off), major, minor, dorian, pentatonic major and minor, blues, whole tone, harmonic minor,
phrygian, lydian, mixolydian.

## Pages of a synth part

| Page | K1 | K2 | K3 | K4 | SELECT |
|---|---|---|---|---|---|
| Home | cutoff | resonance | see below | see below | filter envelope amount |
| ENV 1/2 (volume) | attack | decay | sustain | release | to page 2 |
| ENV 2/2 (filter) | envelope amount | envelope decay | | | back to page 1 |
| LFO | wave | speed | depth | target | |
| SEL (filter and level) | low, band or high pass | level | | | |
| EDIT + PIT (pitch) | octave | semitones | glide | bend range | |

LFO waves: triangle, saw, square, sample and hold. Targets: pitch, cutoff, timbre, volume.

On the home page, **ALGORITHM** picks the shape of parts 2 to 4, and K3 and K4 take that shape's names:

| Shape | K3 | K4 |
|---|---|---|
| Analog | morph | width |
| PM | index | ratio |
| Fold | gain | offset |
| Warp | amount | bend |
| Reso | reso | window |
| Formant | vowel | shift |
| Part 5, wavetable | position | bright |
| Part 6, Bytebeat | formula | shift |

## Drums

| | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| Home | level | tune | decay | filter |
| Home, SEL held | drive | sweep | crunch | delay send |

The knobs change the lane you hit last. **PRESETS** picks the kit.

## Sequencer

**PLAY/STOP** runs the pattern, from any page. It follows the tempo of GLO (or of MIDI clock). **SEQ** opens the step
view, and **SEQ**, **HOME** or another page button leaves it (on the drums only SEQ, HOME, GLO, FX and SAVE do). The
pattern keeps playing, and the keys play notes again.

**In the step view the 16 white keys are the 16 steps** of a page. A lit key is a step that is on; the key of the step
that is playing flips as it passes. The black keys do not play.

| To | Do |
|---|---|
| Switch a step on or off | Tap its key. A new step gets the last note you set (middle C to start with). |
| Set a step's note | Hold the step, then press any other key: that note. |
| Make a chord (part 4) | Hold the step and press the notes one after another; press one again to take it out. Up to four. |
| Drums: choose the lane | Press one of the first eight black keys (the lit one is chosen). |
| Drums: switch a hit on or off | Tap a step key; it belongs to the chosen lane. |
| Choose the part | EDIT + OP2 to OP6, or OP1 for the drums, as always. Each part has its own steps. |
| Change page | **SELECT** (pages of 16 steps, up to 4). OCT- and OCT+ keep moving the octave of the notes you set, in the step view too. |
| Length of this lane | K1 (1 to 64 steps). The parts may differ in length; the drums have one length for all eight sounds. |
| Swing | K2 (50 to 75): every second step later. |

**Hold a step to shape it.** The step must be on. While you hold it, the screen shows its settings (VEL, LEN, P for
probability, R for ratchet, N for nudge, and its first lock).

| Hold the step and | To set |
|---|---|
| turn ALGORITHM | velocity |
| turn SELECT | length (not on drums: a hit has none) |
| turn PRESETS | probability: how often the step plays (100 always) |
| hold SEL and turn ALGORITHM | ratchet: 1 to 4 hits in the step |
| hold SEL and turn SELECT | nudge: the step plays a little early or late (up to 11 ticks) |
| turn K1 to K4 | **lock** that setting for this step |
| press SEQ | put the step's settings and locks back to the defaults |

A **lock** gives a setting a different value on that step only: a cutoff, a decay, a drum's tune. K1 to K4 lock what they
do on the page you came from (HOME's cutoff, resonance, timbre and colour; the envelope page's four; FX sends; on the
drums the lane's knobs, with SEL for the second layer). A synth step holds up to 4 locks, a drum hit 2. The value
returns to the sound's own when the next step of that lane plays without that lock, and when you stop.

**Recording.** **REC** arms recording (it is red). **K3** in the step view sets the **quantize grid**: **1/4**, **1/8**,
**1/16** (the default) or **FREE**. On a grid, each note goes to the nearest step of that grid (1/8 means every second
step, 1/4 every fourth) with no nudge. FREE keeps your timing as nudge. **EDIT + REC quantizes** the selected part (or
all the drum lanes): the nudge of every step is taken out, so the pattern sits on the grid. **EDIT + SEQ** undoes it.

**Count-in.** In the step view, **PRESETS** sets the count-in: **OFF**, **1 BAR** or **2 BARS** (shown as IN -, IN 1, IN 2 at
the end of the last line). With REC armed, **PLAY** then counts the bars first (a click on every beat, a stronger one on
the first of each bar, the screen counting the beats down) and the pattern starts at step 1 when the count ends. Keys
played during the count are not recorded. **PLAY** again, or a panic, cancels the count. Without REC armed, or with the
count-in off, PLAY starts at once as before, and so does a start from the Push (it has its own count). The click is the
kit's last lane (the rim); the count follows the tempo and the MIDI clock. The setting is saved.

- **While the pattern plays:** play keys on any page except the step view; each goes to the nearest step of the part (or
  the drums lane), and **how long you hold the key is the note's length** (up to two beats). Turn a knob and the setting is written as a lock on the step under the playhead, if that step is on.
- **While stopped (step record):** REC blinks. Each key you play writes the cursor's step and moves on; the cursor
  blinks in the step view. **ARP** is a rest. A stop puts the cursor back at step 1. Ties are not there yet.

Recording over a step replaces its note; its other settings stay.

**Randomise (the pattern).** **ALGORITHM** in the step view, with no step held, sets how much chance moves the pattern, 0
to 100: an on step drops out now and then, and an empty step now and then plays one of that lane's own notes (a drum lane
plays an extra hit). The pattern itself is never changed, the amount is saved with it, and 0 plays it exactly as written.

**Clearing.** **EDIT + PLAY** clears the selected part's steps (or all eight drum lanes): empty steps, lengths and swing
stay, the screen says TRACK CLEARED, and **EDIT + SEQ** brings it back. To empty the whole pattern, use **SAVE**, SELECT
on PATTERN, ALGORITHM on INIT, **SAVE**.

The screen shows the tempo, the part or lane, the page and length, the record mode and the held step.

Following a clock: the sequencer ticks stay locked to MIDI clock, not only to its tempo, so it does not drift.

While the sequencer runs, **nothing is written to memory** (saves, the autosave, kit uploads): the pause would stall the
pattern. They wait for STOP. A note you play on a part the pattern also plays shares its voice: the same pitch from both
ends each other, and the sustain pedal holds the pattern's notes too.

CC 120 (all sound off) stops the sequencer; CC 123 and a USB unplug only let the notes go.

**Sync (K4 in the step view).** OWN: the sequencer keeps its own steady clock at the tempo in use. CLOCK: its ticks stay
locked to incoming MIDI clock (the default). CLOCK+START: also, a MIDI **Start** from Push starts the pattern (again from
the top if it was running), **Continue** starts it if it is stopped, and **Stop** stops it. Only the input that is
sending the clock counts. The sync and the record mode are the instrument's own: loading a set does not change them.

### Keeping patterns

- **The pattern you are working on is kept automatically**, like the instrument's state: about 3 seconds after your last
  change, once nothing is playing (the pattern running counts as playing, so it is written when you stop). It is there
  after power off.
- **Every set carries its own pattern.** Saving a set saves the pattern as it is when you press SAVE (even if it plays;
  it is written when the music stops). Loading a set, by the menu or HOME + key, loads its pattern. A set saved before
  patterns existed has none: loading it leaves your pattern alone.
- **The pattern bank:** SAVE, SELECT on **PATTERN**, ALGORITHM for SAVE, LOAD, CLEAR or INIT, PRESETS picks one of 16
  places (BANK 01 to 16). SAVE keeps the pattern as it is now. LOAD brings one into the instrument without touching the
  sounds. INIT empties the pattern you work on. Saving, like everything written to memory, waits for the music to stop.
- **Undo for the pattern:** loading a set or a bank place, and INIT, keep the pattern you had. **EDIT + SEQ** brings it
  back; press again to go forward. This is one step and is separate from undo on GLO (which does not bring patterns
  back).
- A pattern too full to keep (about 4 KB packed: every step of every part at full detail) says **PATTERN TOO FULL**.
  Saving a set then keeps its sounds and drops its pattern (the set's old pattern is erased, so that old pattern never
  stands under new sounds); saving a bank place is refused. Normal patterns are far below it.

## Arpeggiator and chords

**ARP** opens the arpeggiator's page for the selected synth part (parts 2 to 6; the drums have none). Press it again or
**HOME** to leave. **SELECT** turns the three pages. ARP is lit while its page is open, and while this part's arp is on.
The arp plays the notes you hold on the keys, and notes that arrive by MIDI on that part's channel (from Push, for
instance). It does not touch the sequencer's own notes.

| Page | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| 1 | MODE | RATE | OCTAVES | GATE |
| 2 | SWING | PROB | RANDOM | LATCH |
| 3 | CHORD | | | |

- **MODE:** OFF (the arp is off), UP, DOWN, UPDN (up then down), RAND, ORDER (the order you pressed the keys).
- **RATE:** 1/4, 1/8, 1/8T, 1/16 (the default), 1/16T, 1/32.
- **OCTAVES:** 1 to 4: the held notes are repeated that many octaves up.
- **GATE:** how long each note lasts in its step, 5 to 100 percent (100 joins the steps).
- **SWING:** every second step later, 50 to 75. **PROB:** the chance a step plays, 0 to 100. A step that fails is a rest.
- **RANDOM:** the chance that a step plays a random note from what is held (with its octaves) instead of the next one.
  0 is the plain pattern.
- **LATCH:** the notes keep playing after you let go, until you press new keys.
- **CHORD:** each key you press stands for a chord: MAJ, MIN, 7, MIN7, MAJ7, SUS2, SUS4, DIM or 5 (a power chord). On
  **part 4** (switched to POLY) the chord simply sounds together, with or without the arp. On the one-voice parts a chord
  is only heard through the arp, which plays its notes in turn; with the arp off they play only the key you pressed.

It keeps time with the tempo: while the sequencer runs, the arp's steps fall on the sequencer's ticks; otherwise it runs
on its own clock at the GLO tempo, locked to MIDI clock from Push when that arrives. The first key you press starts it
on the next step. The settings are saved with the set and the autosave, not with a sound. Changing MODE, LATCH or CHORD,
loading a set, all sound off (CC 120 or 123) and a USB unplug end every note the arp started.

## Effects

One delay, one reverb and one chorus are shared. Each part chooses how much it sends to each. **FX** opens page 1;
**SELECT** turns the pages.

| Page | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| 1, sends of this part | delay | reverb | chorus | |
| 2, delay | time | feedback | filter | level |
| 3, reverb | size | damping | from delay | level |
| 4, chorus | speed | depth | | level |

- **Time** is a note value: 1/32, 1/16T, 1/16, 1/8T, 1/16D, 1/8, 1/4T, 1/8D, 1/4, 1/4D, 1/2. A value longer than
  3 seconds is halved, and the screen says so.
- **Feedback** near the top makes the echoes feed themselves. Turn it down to let them die.
- **Filter:** in the middle it does nothing; to the left each echo gets darker, to the right thinner.
- **From delay** sends the echoes into the reverb.
- **Drums:** page 1 sets reverb and chorus for the whole kit (K2, K3). Delay is set lane by lane: drum home page,
  SEL + K4.

## Tempo

The delay follows **MIDI clock** from USB or the TRS jack, from whichever sends first. Without clock it follows the
**BPM** on GLO (40 to 240). When clock stops, its last tempo stays until you turn the BPM knob, load or INIT a set, or undo.

## The GLO page

| Control | Setting |
|---|---|
| K1 | key |
| K2 | scale |
| K3 | SNAP or FOLD |
| K4 | BPM ("EXT" when it comes from MIDI clock) |
| SELECT | SAVE WAITS: NOTES or ECHOES |
| SEL | undo |
| ENV | redo |

## Sounds and sets: where things are kept

**A sound** is one synth part's settings, its sends included. **A set** is the whole instrument: all parts, drums,
effects, tempo and scale.

| To | Do |
|---|---|
| Pick a sound | Turn **PRESETS**. First the built-in ones, then yours (**U01**...). |
| Save a sound | **SAVE**, SELECT on SOUND, PRESETS picks the place, **SAVE**. |
| Load your sound from the menu | **SAVE**, ALGORITHM on LOAD, PRESETS picks the place, **SAVE**. |
| Load a set | Hold **HOME** and press one of the first eight white keys. Lit keys hold a set. |
| Save a set | **SAVE**, SELECT on SET, PRESETS picks 1 to 8, **SAVE**. |

Parts 2 to 4 share 32 built-in sounds and 32 places of your own. Part 5 and part 6 each have 16 and 16. Sound 01 in
every list is **INIT**, a plain starting sound.

**00 EDITED:** if you change a sound and turn to another without saving, the changed one waits at position 00. It is
replaced the next time you change a different sound and turn away. A `*` after a name means it has been changed.

**Autosave:** the instrument remembers where you left it. It writes about 3 seconds after your last change, once no
notes are playing. While echoes ring it waits for them, but after 15 seconds without notes it writes anyway.

## The SAVE menu

| Control | In the menu |
|---|---|
| SELECT | what: SOUND, SET or PATTERN (the bank of 16, see Sequencer) |
| ALGORITHM | action: SAVE, LOAD, CLEAR, INIT |
| PRESETS | place |
| SAVE | do it |
| HOME | cancel |

The menu opens on SAVE and shows what the place holds.

- **CLEAR** empties one of your sound places or a set. A part that is playing a cleared sound keeps it, marked `*`.
- **INIT, sound:** the part takes sound 01 INIT. A changed sound waits at 00.
- **INIT, set:** the whole instrument as when first switched on. Your saved sets and sounds are not touched, but the
  autosave will remember the fresh state. Undo brings the old one back.
- **INIT, drums** (SELECT on SOUND with the drums chosen): lane settings and drum effect sends back to default. The kit
  stays.

If a press would do nothing (loading or clearing an empty place), the menu stays open.

**Writing and sound.** Saving and clearing write to memory, which mutes the instrument for a moment. A write waits
until no notes are playing. With **SAVE WAITS ECHOES** it also waits for the echoes to die. Otherwise the sound fades
out, pauses and fades back. The key lights dim while it writes. While one set is waiting to be written, the menu cannot
save, load or clear another set (it says **WAIT: STILL SAVING**), and an undo that would write another set waits too
(**UNDO WAITS: SAVING**). HOME + key still loads.

## Undo

On **GLO**, **SEL** undoes and **ENV** redoes. The top of the screen shows what each would bring back.

- Four steps.
- A step is taken before loading, INIT, CLEAR and SAVE, and when you start turning a knob or PRESETS after a pause of
  3 seconds. A run of turns is one step.
- When all four are used, knob and PRESETS steps are dropped first. Turning knobs never pushes out a load, INIT,
  CLEAR or SAVE; only newer ones of those can.
- Undo brings back the whole setup, except which part is on screen and the keys' octave. Going back past a load or
  CLEAR also takes back the knob changes made since. After undoing a SAVE or CLEAR, the place holds what it held
  before.
- A **set's pattern is not part of this undo**. Clearing a set leaves its pattern in memory (the next SAVE of that place
  replaces it), and undoing a SAVE brings back the old sounds but leaves the pattern that was saved with them. The
  pattern you are working on has its own undo: **EDIT + SEQ**.
- Changes made by MIDI controllers make no step of their own.
- Undo steps are lost at power off. Your saved sounds and sets are not.

## MIDI

Notes arrive on the channels in the Parts table. Drums take notes 36 to 43 (kick to rim).

| Message | Does |
|---|---|
| CC 70 | cutoff |
| CC 71 | resonance |
| CC 72 | release |
| CC 73 | attack |
| CC 75, 76 | the shape's K3 and K4 |
| CC 77 | filter envelope amount |
| CC 78 | filter type |
| CC 64 | sustain pedal |
| Pitch bend | within the sound's bend range |
| CC 123 | all notes off |
| CC 120 | all sound off: the notes stop at once, echoes and reverb too |
| Clock | tempo |

The controller messages apply to the synth parts. Effects have no MIDI controllers yet.

## The song chain

A chain plays patterns one after another: a verse, a chorus, in order, each for as many bars as you set, round and round.
The patterns come from the pattern bank (the 16 places of SAVE, SELECT on PATTERN), and five more are built in (D1 to D4, the demo song's, and D5, a dubstep beat).

**SEL + SEQ** opens the song page (HOME, or SEL + SEQ again, leaves it). It lists the chain around the cursor, the cursor's
line white and the others grey: `01 PAT 03 X2` is entry 1, bank pattern 3, two bars. The last line of the list, NEW, is
the place after the last entry.

| Control | Does |
|---|---|
| SELECT, or a white key | move the cursor to an entry |
| K1 | the pattern of the entry: 1 to 16 (the bank), D1 to D5 (the demo), or `--` for none. On NEW, turning up adds an entry |
| K2 | how many bars (1 to 8) |
| K3 | right: insert a copy of the entry; left: delete it. With an empty chain, K3 to the right brings the **demo song** and K3 to the left the **dubstep demo** |
| K4 | the song ON or OFF |

With the song ON, **PLAY** starts the chain from its first entry (after the count-in when recording). The pattern changes
on the bar line (the longest lane of the pattern sets the bar), with no gap, and the notes of the old pattern end. An entry
whose bank place is empty is passed over; if none can be played, PLAY plays the pattern as it is. **STOP** ends the song and
the next PLAY starts at entry 1. Starting the chain replaces the pattern you were working on (EDIT + SEQ brings it back). The pattern on the step view is the one
playing; what you edit there is not written back to the bank, so the next round brings the bank's version again (SAVE it to the bank to keep it). The chain is saved with a set
and with the autosave; loading a set that has no chain (from an earlier version) leaves the chain empty and off. A set loaded
while the chain plays lets it go: the pattern goes on, and the new chain starts at the next PLAY.

**The dubstep demo** (D5) is a beat of 32 steps at 140 BPM, half-time: a sub bass, a wobble made of one cutoff and timbre lock
on every sixteenth, a stab and a tom roll at the end. K3 to the left on an empty chain puts D5 alone in the chain and sets the
tempo, the CLUB kit (when present) and the sounds of parts 2 to 4 (those settings are one undo step). The song turns on; then
press PLAY.

**The demo song** is an old-console-game breakbeat at 134 BPM in four patterns: D1 the beat, D2 the break, D3 the tune, D4
the drop. K3 to the right on an empty chain sets the chain, the tempo, the 8BIT kit (when present) and a few sound
settings for parts 2 to 4 (those settings are one undo step), and turns the song on; then press PLAY.

## Drum kits

Four kits are built in, all made by code (no recordings): **BALSAS** (the first), **CLUB** (in the manner of a classic analogue
drum machine), **8BIT** (a home computer's sound chip: pulse and triangle, noise, bit-crushed) and **PIXEL** (a pocket
console: 4-bit volume in steps, jumping pitch). Each has the same eight lanes: kick, snare, closed hat, open hat, clap, tom,
cymbal, rim. On the drum page, PRESETS chooses the kit: BALSAS, CLUB, 8BIT, PIXEL, then **CUSTOM** (and an uploaded kit of your
own, below, before CUSTOM).

**The custom kit** takes each lane's sound from any lane of any kit. On the drum page, **hold a lane key** (the first eight
white keys) and turn **PRESETS**: that lane steps through every lane of every kit, kit by kit, and plays the new sound so
you can hear it. The screen shows where the lane's sound comes from, `SRC CLUB CL HAT`. Holding a lane key while one of the other kits plays starts CUSTOM afresh as a
copy of that kit, so changing one lane is one step; while CUSTOM plays, only the lane you hold changes. The map is saved with the set. If a kit it points at is
taken away (the uploaded one), only those lanes go quiet.
One more, up to 100 KB, can be sent from the computer, with the instrument silent (the memory above it keeps the saved
patterns). Copy `tools/kits.example.json`, put your own WAV files in `samples/<dir>/` as it says, and run:

```
python3 tools/upload_kit.py --config my-kits.json NAME
```

(needs the `mido` and `python-rtmidi` packages). The samples are yours; this project contains no one else's.
To take an uploaded kit off the unit again: `python3 tools/upload_kit.py --erase`.

## If the screen says ONE CORE

The second processor core has been switched off after a fault, and the instrument carries on with one: the reverb is
off and, when busy, drum hits and then the quietest synth notes are dropped. Power off and on.

## If a save fails, and starting again from nothing

- **SAVE FAILED** on the bottom line means the memory refused a write. The autosave tries again by itself a few times, three
  seconds apart (a sound, set or bank save you asked for is not repeated: do it again); if it keeps failing, your last changes are not saved: write down what matters, and report what you were doing to the project.
- **Power cuts** during a save cannot lose what was already saved: sounds, sets and the autosave keep two copies, and a
  pattern written to a set or the bank goes through a journal that is finished at the next start.
- **Factory reset:** hold **EDIT + HOME + SAVE** while you switch the unit on. The screen counts 3, 2, 1 and erases
  everything you saved (sounds, sets, patterns, the autosave); let go before it reaches 0 to cancel. Kits and the firmware
  itself are not touched, and nothing else resets the saved data.
- Going back to an earlier build of this firmware is not covered by the tests. If you do, do a factory reset afterwards: an
  earlier build does not know the newer records, and this build leaves a record from a newer build alone: it does not load it and does not write over it (SAVE FAILED shows), until a factory reset.

## Installing and recovery

- **Install** a build over USB: `tools/flash.sh build/main.fwsc`. Your sounds and sets stay. A release build's USB serial
  console answers only `p` (status), `c` (crash record) and `h`; `tools/build.py --debug` adds the developer's test commands.
- **Update mode:** hold OCT- and OCT+ for 5 seconds. Power off and on to leave it.
- If the firmware crashes during two starts in a row, the unit goes to update mode by itself.
- To go back to M-VAVE's own firmware you need M-VAVE's firmware file (this project does not provide it) and the rescue
  tool in `bsp/tools` (`fm1_rescue.py`, with the unit in update mode). Back up the unit before you flash anything.
