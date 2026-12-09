# Browser editor and backup over USB

Date: 2026-12-08, updated 2026-12-09. Status: **scope decided by the owner**, not started. Target: 0.11.0, after the 0.10.0 release.

Marks: **[you]** decided by the owner. **[call]** proposed by the writer, change freely. **[open]** needs the owner.

## Intent

Edit and keep what the firmware stores (sounds, the eight sets, the pattern bank, user kits) from a web page, over USB,
and take a full backup of the unit and put it back. The page lives on jordanaftermidnight.com next to the firmware's page.
[you: "a browser editor", for our own sets, sounds and patterns. Why: the unit's screen is small, a whole pattern or a
backup is easier on a computer, and "back up first" is the first thing a new user is told.]

## What exists

- A SysEx channel already runs over USB: `upload.inc` takes frames `F0 7D 47 42 cmd ...` (the kit uploader,
  `tools/upload_kit.py`), offered before the updater, answering with a 7-byte reply. It writes only while nothing sounds
  and with the audio muted (`sound_busy()`, `audio_mute()`).
- Saved data: the state record `state_t` (version 9, two alternating copies, `store.h`), the sounds area (two sectors at
  0xCC000), the pattern slots (25 sectors from 0xB0000: current, 8 sets, 16 bank; `patstore.h` with a journal), the user
  kit area (`upload.h`). Every writer already survives a power cut, and the harness proves it.
- No browser path exists. M-VAVE's Workbench edits only its own firmware, so it cannot touch ours.

## Goals

1. **Backup:** one button saves everything the unit holds (state, sounds, patterns of every slot, user kit if present) to a
   file on the computer; **restore** puts a file back, all of it or a chosen part.
2. **View and edit stored items:** the pattern of a set or bank slot as a step grid (notes, locks, ratchets, nudge,
   probability), the sound settings of a stored sound, the set's settings, and the names a later version adds.
3. **Safe:** a cut cable or power at any moment leaves either the old or the new item, as every save does now.
4. **Honest about versions:** the page reads the firmware's record version and refuses to write what it does not
   understand; the firmware refuses a record newer than itself (as `store_check` does).
5. Works on the same page as the firmware's guide, with no install and no account.

## Non-goals

Live control of the running firmware from the page (a remote panel), editing while notes sound, an editor inside the
emulator (it has no USB MIDI to the page), an iPhone path (Safari has no Web MIDI), editing M-VAVE's firmware, uploading
samples that are not the user's own (the kit uploader's rule stays), a cloud library of patterns.

## Anti-goals

- A write that can leave the unit unable to boot, or lose an item that was not being written.
- A page that can write to the unit without the person pressing a button for it.
- Weakening update mode, the boot guard, or the "nothing flashed while music sounds" rule.
- Today's saves changing: 0.10.0 backups and units stay valid.

## Approaches

**(a) Raw records over SysEx, decoded in the page** [picked, call]. The firmware only moves bytes: read a record, write a
record, each by id (state, sounds, slot 0..24, kit). Frames carry the stored bytes (7-bit encoded, chunked) with the
record's own version and checksum; the firmware verifies and then writes through the code that exists. The page knows the
layouts (a table generated from the firmware headers) and does all the decoding and editing. Smallest firmware change,
one write path, so one thing to test. Cost: the page must follow the record layouts; a version byte guards that.

**(b) A command protocol:** "set parameter N of part P", "set step S of lane L". Live editing is possible, but it needs a
second set of rules inside the firmware, one for every control, in the audio-sensitive paths, and many more tests. It is
the right shape for a remote panel later, not for backup.

**(c) A file in a drive:** make the unit show a USB disk. Not possible with the BSP's USB stack as it is.

Picked (a). (b) can be added later on the same framing without changing records.

## Protocol [call]

Same envelope as the kit uploader: `F0 7D 47 42 cmd ... F7`, ID 0x7D (non-commercial, as now), one more family byte so
the uploader and the editor stay apart (`0x45` "E" for the editor). Commands:

| Command | What |
|---|---|
| HELLO | the unit answers: firmware name and version, record version, which items exist, flash chip, free space of the user kit area |
| READ id, part | the unit sends the record in chunks of at most 256 bytes (7-bit packed), with total length and a CRC32 |
| WRITE-BEGIN id, length, CRC32 | the unit checks it is quiet, version not newer, length fits; it replies OK, BUSY (the page tries again) or NO |
| WRITE-DATA n, bytes | chunks in order; each acknowledged |
| WRITE-END | the unit checks the CRC32 and the record's own checks, then writes it through the store (state: alternating copy; slot: journal then slot), and replies OK or the reason |
| ABORT | drop a half-received write; nothing was written until END |

Ids: STATE, SOUNDS, SLOT 0..24, KIT. A write received for the state or a slot does not change what is playing: the unit
loads it when the person loads that set or restarts (so a restore never changes a sound mid-note). [call]
Pacing: one frame in flight; the page waits for each reply; BUSY and timeouts are retried a few times, then the page
stops and says so.

## The page [call]

One static page, `jordanaftermidnight.com/balsas/fm-1/editor/`, plain JS with no framework or server; Web MIDI with SysEx
permission (Chrome, Edge; the page says so when the browser cannot).

1. Connect: choose the FM-1's MIDI port; HELLO; show the firmware and version; if not ours, stop.
2. **Backup / Restore** tab first (the part everyone needs).
3. **Patterns** tab: the sets and the bank as a list; one pattern as a step grid per part, with the lock lanes; edit, then
   "Send to slot n" (with a confirm that names the slot being replaced; the previous record is kept in the page and offered
   as undo until the page closes).
4. **Sounds** tab: the stored sounds with their settings as sliders by name, from the same tables the unit's screen uses.

The record layout table and the setting names are generated from the firmware headers by a script in `tools/`, so the
page cannot drift from the firmware. A test builds the same tables and compares. [call]

## Safety

- Writes go only through the existing store functions, one at a time, while quiet and muted; no new flash code path.
- Nothing is written before WRITE-END has verified the whole record (length, CRC32, version, the record's own checks).
- A pattern too big to keep is refused as the unit's own SAVE refuses it (it never leaves a stale pattern).
- Restore writes in this order: sounds, patterns, state last; a cut midway leaves old state with some new items, each
  whole. The page lists what was written. [call]
- Backups are plain files with a header (format version, firmware version, date); the page never sends a file it did
  not parse.
- Host test: the harness runs the real framing against the RAM flash with a power cut at every flash operation of a
  restore, and a cable cut at every frame; each must end with the old or new item and a unit that boots.

## Constraints

Own code; single-precision float; no static constructors; the audio interrupt owns the engine, so frame handling runs in
the main loop's poll as the kit uploader does; the code room is limited (the project's code-spare rule is checked at plan
time and the program size must not grow beyond it); BSP and Balsas unmodified; no third-party samples anywhere; GPL-3.0-or-
later for the page too; the page uses no outside scripts (the site's CSP is `default-src 'self'`).

## Built in steps [call]

1. **Firmware:** the framing, HELLO and READ for every id; harness tests. (Backup is possible from here.)
2. **Firmware:** the write path with the checks; the power-cut and cable-cut sweeps in the harness.
3. **Page:** connect, backup, restore; tested against the harness through a recorded session, then on the unit.
4. **Page:** the pattern grid and the sound sliders; "send to slot".
5. **Release:** 0.10.0 notes, the guide's backup section, the site link; hub listing updated.

## Done means

1. A backup taken on a unit restores to it and to another unit with the same firmware, byte for byte in the saved areas.
2. A pattern edited in the page and sent to a set plays the same on the unit as on the page's grid after loading that set.
3. A cable pulled or power cut at any point of a write leaves the old item or the new one; the unit boots (harness sweep,
   plus once by hand on the unit).
4. A 0.10.0 unit and its saved data work with the page's backup and restore, with no firmware change needed on it beyond
   the version that carries the protocol (the page tells which firmware it needs).
5. A record from a newer firmware is refused by both sides with a clear message.

## Decisions of 2026-12-09 [you]

- Browser: **Chrome and Edge only** (Web MIDI); no iPhone. [you]
- The page also does **kit upload** (the uploader's job today) and **sound presets** (browse, save and send sounds), and
  **remote control** of the running firmware (live knobs, keys, transport). [you]
- Stored edits (patterns, sounds, sets) as drafted: written to the unit's flash through the existing save paths. Remote
  control is the second part and follows approach (b) below: a small command set, not raw records. [call]
- Order [call]: 1 backup and restore, 2 kit upload on the page, 3 patterns and sounds (stored edits) with presets, 4 remote
  control. Each is released when solid.

The remote control (approach (b)) needs its own rules inside the firmware: a command to set a parameter of a part or a drum
lane, to press a key or a button, to start and stop, and to read the screen; all going through the same paths as the panel
(so locks, recording and undo see them), none written to the flash. It is where the page's step grid and knobs become live.

## Open for the owner

- **Scope of 0.10.0:** backup and restore only, or the editing tabs too. [call: backup and restore first, then patterns,
  then sounds; each is released when it is solid, the first one alone is already worth a version]
- **Is it right that a stored edit does not change what is sounding?** The person loads the set on the unit afterwards.
  The other way (change the live state) needs approach (b)'s rules. [call: stored only]
- Web MIDI means Chrome or Edge on a computer; no iPhone and no Safari. Acceptable?
- Whether the page also offers the existing kit upload (the uploader's job today). [call: yes, later, same page]

## Left to the builder

Chunk size within the limit, the exact frame bytes, the page's look (it follows the firmware page's tokens), the format
of the backup file's header, error wording.
