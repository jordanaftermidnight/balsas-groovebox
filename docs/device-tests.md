# Device tests: step 1

| Date | Step | Seen |
|---|---|---|
| 2026-12-03 | 0a: restore stock with fm1_rescue --write | owner: flash written, unit booted stock V15 |
| 2026-12-03 | 0b: stock to update mode (softkey), back, Felucca installed over stock | owner: both worked |
| 2026-12-03 | 1: first install of main-knownloader.fwsc | purple screen, blinking green; status flash_ok=1 fpu=4500 failed=0, no crash; FM-1_701; USB product Groovebox FM-1 (macOS MIDI port still shows cached name Felucca) |
| 2026-12-03 | 2: Felucca installed over our firmware | owner: done, Felucca came back; FM-1_918 (not visible for a while afterwards: back after the owner reconnected it; cause not confirmed; no reflash needed) |
| 2026-12-03 | 3 (first install with our own loader, main.fwsc) | done; status ok, no crash; after console reboot, 1.6 s later ms=650 (clock starts at zero) |
| 2026-12-03 | 3 (Felucca and back to main.fwsc again) | owner: both finished; status ok |
| 2026-12-03 | 4: OCT keys | btn=1 (OCT-), 2 (OCT+), 3 (both); 2 s hold released: kept running; 5.0 s hold: WL80UBOOT1.00; power cycle returned to our firmware; owner saw squares appear and clear ("all good") |
| 2026-12-03 | 5: crash test at boot (X) | red twice, update mode 5.3 s after the command; power cycle returned to purple |
| 2026-12-03 | 5a: late crash test (Y) | ran, crashed, ran, crashed, update mode 10.8 s after the command; power cycle returned to purple |
| 2026-12-03 | 5b: stock V15 installed from our firmware, then main.fwsc installed from stock (stock starts our loader) | owner: all worked; FM-1_701 |
| 2026-12-03 | 6: five power cycles, 15 s or more each | owner: all five came up; never update mode |

## Step 2: audio engine

| Date | Step | Seen |
|---|---|---|
| 2026-12-03 | 1: boots, idle | voices=0, late=0, no crash |
| 2026-12-03 | 2: first sound (first build) | clean but far too loud: output ~42 dB over range (sample alignment); fixed |
| 2026-12-03 | 2: after the fix | owner: clean, loud enough (release to silence was confirmed on the first build) |
| 2026-12-03 | 3: knobs (layout: K1-K4, ALGORITHM, FX hold, SELECT) | owner: every control moves its bar, FX hold changes colour without changing mode, attack and release audible |
| 2026-12-03 | 4: update while a key is held | owner: sound stopped cleanly, no click; Felucca installed |
| 2026-12-03 | 5: update mode by keys while a note plays | owner: stopped cleanly, came back cleanly |
| 2026-12-03 | 6: load, default sound | 1 voice 6 %, 6 voices 39 %, 10 voices 66-67 % (worst block 1.97-2.16 ms), 11 voices 73 % (2.17 ms) of 2.90 ms; about 6.7 % a voice; no late blocks, none dropped. In the last two rows of that run the key voice was not counted (cause not confirmed). Repeated with the key held: 12 voices 79-80 %, worst block 2.36 ms, no late blocks, none dropped. |
| 2026-12-03 | 7: crash test at boot (X), audio build | update mode 5.2 s after the command |
| 2026-12-03 | 7: late crash test (Y), audio build | ran, crashed, ran, crashed, update mode 11.1 s after the command |

## Step 3: voices, priority, MIDI

| Date | Step | Seen |
|---|---|---|
| 2026-12-03 | 1: parts from the panel | owner: two mono parts and one poly part, each sounds right |
| 2026-12-03 | 2: midi_test.py notes (USB) | owner: all sounded correct; 61 messages a run, voices 0 afterwards, no late blocks |
| 2026-12-03 | 3: 10 s flood of notes and clock, then install at once | owner: installed (stream not audible: each note on and off arrived within one audio block). Repeated 5 s flood: all 3929 messages counted, no late blocks |
| 2026-12-03 | 4: USB cable pulled with five notes held | owner: stopped within milliseconds; after replugging, MIDI notes work again |
| 2026-12-03 | 6: 6 part voices + 6 spare | 6 voices 40 % (1.22 ms); 12 voices 81 %, worst block 2.39 ms of 2.90, no late blocks, none dropped; all released |
| 2026-12-03 | 7: crash test (X) | update mode 5.2 s after the command (unit had restarted 8 s before, consistent with the key test; the keys were not separately reported) |
| 2026-12-03 | 5: Push 3 | owner: "usb worked, midi worked, all parts play as expected, ch1 poly ch11,12 mono"; sustain and bend not reported |

## Step 7: storage

| Date | Step | Seen |
|---|---|---|
| 2026-12-04 | 1: slot view | owner: eight grey squares on HOME |
| 2026-12-04 | 2: autosave | saves=3, store_err=0, no late blocks; owner: sound normal after the writes; after power off/on all parts as left |
| 2026-12-04 | 3: slots | owner: save and load fine, still there after a power cycle |
| 2026-12-04 | 4: save while a note is held | square blinked after HOME release; slot 1 loaded meanwhile; saved on release (saves 20 -> 21); owner: slot 3 has the sound from when it was asked |
| 2026-12-04 | 5: switching off during and after saves, several times | owner: always started, slots 1-3 intact |
| 2026-12-04 | 6: Felucca installed, then ours again | owner: slots 1 to 3 still load |
| 2026-12-04 | note | owner hears a slight pop when the FM-1 is switched to a different mode (which switch not yet confirmed) |
| 2026-12-04 | the pop | owner: it is when switching into update mode or installing (audio output cut without a fade), not on autosave |
| 2026-12-04 | 7: crash test (X) | update mode 5.3 s after the command (unit had restarted 9 s before, consistent with the key test) |
| 2026-12-04 | flash dump after the session, against the 2026-12-02 backup | boot head unchanged; our records only in 0xCE000..0xDFFFF. Also changed: app area; settings stores at 0xE5000, 0xE8000-0xE9FFF, 0xFC000-0xFDFFF; and 0x95000, 0x99000-0x9AFFF ("X0X0"), 0x9F000 ("FELU") went from data to blank. Our app and loader have no erase path to those four (code check); written by stock V15 or Felucca presumably, not proven. The original dump holds their contents. |

## Step 5: drums

| Date | Step | Seen |
|---|---|---|
| 2026-12-05 | 1: first install with kits | owner: drums sound good, controls work; screen flicker on the pad and kit rows when playing (fixed: strips painted over them each redraw); install time not reported |
| 2026-12-05 | controls | owner: flicker gone; layout good; decay inaudible below 30 % (fixed), K2 tune again with sweep on SEL |
| 2026-12-05 | 3: MIDI channel 10 from the Mac | owner: all sounded fine |
| 2026-12-05 | 4: load | beat 8 % (0.48 ms); 6 synth notes 42 % (1.42 ms); 6 synth + all drums 63 %, worst block 1.94 ms of 2.90; no late blocks; owner: no dropouts |
| 2026-12-05 | 5: slots with drum settings | owner: slots 5 and 6 come back, also after power off/on |
| 2026-12-05 | 6: upload kit 4 | 59 KB in 4 s; 4 kits; owner: fourth kit works, still there after power off/on |
| 2026-12-05 | 6: cable pulled at 50 % of a second upload (kit 2) | owner: on replugging, the tool carried on to 100 % by itself; nothing happened on the screen; 4 kits, no errors |
| 2026-12-05 | 6: upload abandoned half-way (from the Mac) | 3 kits listed (partial one ignored), installer still answers; kit 4 re-uploaded, 4 kits, no errors, no crash |
| 2026-12-05 | 7: install while sounding; update mode by OCT keys | owner: no pop entering update, none with OCT keys into update mode; slight double pop when the unit restarts after install; install done; slots and kit 4 still there. Install time not reported. Crash test not yet run |
| 2026-12-05 | 7: crash test (X), build with kits | update mode 5.5 s after the command; after power off/on the unit ran with slot 1, 4 kits, no storage errors |
| 2026-12-05 | measurement build (spike): test voices alone | per voice: Analog about 6.8 %, Wavetable about 6.5 % (tables read from flash), Bytebeat about 2.5 % (3.5 % three octaves up); no late blocks |
| 2026-12-05 | measurement build (spike): 6 synth notes + busy drums | 63 % (worst 1.94 ms); + 2 Analog 69 % (2.34 ms); + 1 Wavetable + 1 Bytebeat 61 % (2.21 ms), both high 71 % (2.23 ms); load varies with the drum pattern; no late blocks. Half is 2.90 ms, shedding starts at 2.47 ms |
| 2026-12-05 | build 1 installed (with the row-at-a-time redraw) | owner: all looks good, draws cleanly, UI works well so far, minor tweaks later; longest redraw step 15 ms (was 130 ms); 4 kits, 7 saves, no storage errors, no late blocks |
| 2026-12-05 | build 1: jam over MIDI (6 synth notes + busy drums) for 40 s while the owner worked the knobs | load 51 to 63 %, slowest block 2.00 ms of 2.90, no late blocks, longest redraw step about 2 ms, all notes ended; the samples all showed the home page of part 2; owner's listening result not yet given |
| 2026-12-05 | build 1: the same jam for 60 s with ENV, LFO and FX pages and a part switch | load 52 to 63 %, slowest block 1.93 ms, no late blocks, no storage errors, all notes ended; longest redraw step mostly 9 to 16 ms, once 30 ms |
| 2026-12-05 | build 1: listening during the 60 s jam | owner: no dropouts, all good |
| 2026-12-05 | build 1: 00 EDITED after turning away; own sound and slot saved, then power off/on; update mode by OCT- + OCT+ | owner: all three passed |
| 2026-12-05 | build 1: crash test (X) | update mode 5.2 s after the command; after power off/on the unit ran as before (slot 1, part 2, 4 kits, no storage errors) |
| 2026-12-05 | key and button lights installed | owner: lights work; PLAY/STOP lights red (wanted green), REC red (fine) |
| 2026-12-05 | PLAY/STOP in its green light | owner: installed, PLAY/STOP is green now |
| 2026-12-05 | parts 5 and 6 installed | owner: all saves still there; parts 5 and 6 play; unit status: 4 kits, no storage errors |
| 2026-12-05 | parts 5 and 6: all 8 synth voices and busy drums over MIDI, 40 s | load 61 to 74 %, slowest block 2.27 ms of 2.90, no late blocks; longest redraw step 23 ms |
| 2026-12-05 | the same with part 6 on MIDI note 127 as well, 20 s | load 69 to 80 %, slowest block 2.475 ms: at the 2.467 ms line where drum hits start to be dropped; no late blocks; longest redraw step 29 ms; all notes ended, no storage errors; owner's listening result not yet given |
| 2026-12-05 | listening during the parts 5 and 6 load test | owner: no dropouts |
| 2026-12-05 | parts 5 and 6: own sound and slot saved, then power off/on | owner: save came back |
| 2026-12-05 | parts 5 and 6: crash test (X) | update mode 5.4 s after the command; after power off/on the unit ran on part 5 with its own sound U01, 4 kits, no storage errors |
| 2026-12-05 | parts 5 and 6: update mode by OCT- + OCT+ | owner: worked |
| 2026-12-05 | measurement build: each Balsas shape, per voice, library sine | Analog 6.5 %, PM 11.3 %, Fold 9 %, Warp 11.8 %, Reso 11.3 %, Formant 6.5 %; same three octaves up; no late blocks |
| 2026-12-05 | the same with sine and cosine from a 1024-point table (build shim, Balsas unmodified) | Analog 6.5 %, PM 5 %, Fold 6 %, Warp 4.8 %, Reso 4.5 %, Formant 6.3 %; no late blocks |
| 2026-12-05 | shapes, scales and saving installed | unit status: part 4 on its EDITED sound, set 1, 4 kits, 2 saves, no storage errors; owner's checks not yet given |
| 2026-12-05 | shapes, scales and saving: owner's checks | owner: sounds and sets as left; scales work; save and load work |
| 2026-12-05 | shapes build: all 8 synth voices, busy drums, part 6 on the top note for the last 20 s, owner changing shapes | load 52 to 72 %, slowest block 2.30 ms of 2.90 (the Bytebeat cap holds; was 2.475), no late blocks, no storage errors; owner's listening result not yet given |
| 2026-12-05 | listening during the shapes load test | owner: no dropouts |
| 2026-12-05 | shapes build: crash test (X) | update mode 5.3 s after the command; after power off/on the unit ran with set 2, 4 kits, no storage errors |
| 2026-12-05 | shapes build: power cycle with shapes, key and scale; update mode by OCT- + OCT+ | owner: both fine, update mode worked |
| 2026-12-05 | HOME shows the sets only when kept down | owner: installed; asked for the merge |
| 2026-12-05 | second-core test build (throwaway): half the voices on core 1 | 4 test voices: 28 % on one core, 14 % on two. 8 synth voices and drums: 66 % (slowest 2.34 ms) one core, 48 % (1.65 ms) two. With 4 more voices: 82 % (3.02 ms, late blocks) one core, 60 % (2.00 ms, none added) two. Core 1 stack 572 of 2816 bytes |
| 2026-12-05 | the same, 30 minutes on two cores with 12 synth voices and drums | 59 checks: load 52 to 65 %, slowest 2.06 ms, no late blocks added, 2.57 million jobs, no rejected jobs, no wrong memory reads, core 1 never retired; owner earlier in the run: sounds clean, unsure whether some grit is Bytebeat |
| 2026-12-05 | second core: listening, all parts and drums, one core then two (replayed) | owner: both sound the same, no difference; some grit thought to come from part 4 (Analog, filter open), on one core as on two; no clipping found for part 4's settings on the Mac |
| 2026-12-05 | the grit heard during the second-core test | owner: it was the Bytebeat engine all along (its own sound); six-round blind comparison played, no preference reported, no errors |
| 2026-12-05 | second core build installed | owner: the screen kept saying ONE CORE: RESTART after the update and after a restart, until another screen was chosen; unit status showed two cores running, no errors. Cause: the first screen was built before the second core was started. Fixed |
| 2026-12-05 | second core, after the notice fix | owner: screen looks normal |
| 2026-12-05 | second core: all 8 synth voices and busy drums, top note for the last 20 s | load 39 to 51 % (one core: 52 to 72 %), slowest slice 1.75 ms of 2.90 (was 2.30), no late blocks, two cores throughout, no wrong memory reads, core 1 stack 560 bytes; longest redraw step 1.6 ms |
| 2026-12-05 | second core: forced fallback (memory check spoiled while 9 voices and drums played) | found at once (1 wrong word), second core off, playing continued on one core: load 32 % to 52 %, no late blocks; owner's observation and the power cycle to follow |
| 2026-12-05 | forced fallback, listening; power off/on after it | owner: no clicks or gaps; after the power cycle two cores again, no errors |
| 2026-12-05 | update over USB with the second core running (the reinstall with the notice fix) | done, the unit came back with two cores |
| 2026-12-05 | second core: sound and set saved, power off/on; update mode by OCT- + OCT+ | owner: both passed |
| 2026-12-05 | second core: crash tests X and Y | update mode after 5.5 s (X) and 11.1 s (Y); after each power off/on the unit ran with two cores, 4 kits, no storage errors |
| 2026-12-05 | effects test build (throwaway): rough delay, reverb, chorus on top of the jam, two cores | memory 0x01C20000..0x01C74000 (344 KB) passed a two-pattern test. No effects: load 40 %, slowest 1629 us of 2902. Slowest with sends only 1721, + delay 1754, + chorus 1749, + 4-comb reverb 1795, + 8-comb reverb 1866, all with small reverb 1867, all with big reverb 1936 (load 61 to 63 %). No late blocks, no wrong memory reads. One-core fallback with effects not measured |
| 2026-12-06 | effects build installed over USB (branch fx, d8ed775) | owner: FX works; drums cannot be chosen from an FX or SEL page, wanted so. After install: two cores, 4 kits, set 4, 3 saves, no storage errors, no late blocks |
| 2026-12-06 | effects: busy jam with all sends up (owner set them), two cores, 1 minute, then CC 120 | load 60 to 73 %, slowest block 2332 us of 2902 (shedding from 2467), no late blocks, no wrong memory reads, core 1 stack 708 of 2816. Quiet again: ringing 0 within 12 s after CC 120 (notes release into the effects), then the autosave ran |
| 2026-12-06 | effects: same jam forced to one core (console K), reverb off there | load 79 to 82 %, slowest block 2872 us of 2902, no late blocks; overload dropping (from 2467 us) will have been taking drum hits. Owner heard no clicks on the two-core run |
| 2026-12-06 | effects: set saved while the delay fed itself, then power off/on | owner: SAVING WHEN QUIET showed, sends and effect settings came back. Owner wants the waiting to be optional |
| 2026-12-06 | saving under echoes with SAVE WAITS NOTES | owner: very short gap, no click, key lights dim during it, about 0.3 s by ear. Unit timed the last write at 24 ms muted (plus 25 ms fade each side) |
| 2026-12-06 | MIDI clock from the Mac over USB: 100, 140, 87, 110, 150, 70, 130 BPM | tempo shown matched each (one reading 101 at 100), held after the clock stopped; save count unchanged over a whole run with the unit untouched; no late blocks |
| 2026-12-06 | effects build: update mode by OCT- + OCT+; crash tests X and Y | owner: update mode passed. X: update mode after 5.4 s. Y: two boots crashed after 3 s, update mode after 11.1 s |
| 2026-12-06 | effects: old sounds and sets after the update; echoes against the beat | owner: loaded dry; echoes in time. Merged |
| 2026-12-06 | menu, undo build (menu-undo 59b132b): old saves; LOAD, CLEAR, INIT; undo and redo; the guide against the unit | owner: all works as it should |
| 2026-12-06 | menu, undo build: update mode by OCT- + OCT+; crash tests X and Y | update mode by keys done by the owner. X: update mode after 5.4 s. Y: two boots crashed after 3 s, update mode after 11.3 s |
| 2026-12-06 | tidy build (effects on core 1, fast math, review fixes), busy jam with every send up, two cores, weights 0 to 5 | slowest block: weight 0 2.05 ms, 1 1.94 (top note 1.97), 2 2.01, 3 2.11 (2.18), 4 2.21, 5 2.31 (2.38); before the effects moved: 2.33. Load 56 to 76 %. No late blocks, no wrong memory reads, core 1 stack 724 B. With sends at 0: 1.61 ms. Weight 1 made the default |
| 2026-12-06 | tidy build at weight 1, 30-minute busy jam with every send up | slowest block 1.94 ms throughout, load 48 to 62 %, no late blocks, no wrong memory reads, second core on to the end, stack 724 B |
| 2026-12-06 | sequencer step 1 installed (seq1): every step of every lane and a chord on part 4 playing, sends and effects as set, two cores | slowest block 2.10 ms of 2.90 (drop line 2.47), load 65 to 66 %, no late blocks, 15 voices |
| 2026-12-06 | sequencer step 1: ticks against MIDI clock from the Mac over USB, 10 s each | 90 BPM: 344 clocks, 1376 ticks; 120: 459, 1836; 174: 665, 2660. Exactly 4 a clock, off by 0 |
| 2026-12-06 | sequencer step 1 build (seq1): crash tests X and Y | X: update mode after 5.3 s. Y: two boots crashed after 3 s, update mode after 11.0 s |
| 2026-12-06 | sequencer step 2 (seq2): **not yet installed**, owner's checklist: hold a step and turn ALGORITHM / SELECT / PRESETS (velocity, length, probability), SEL + ALGORITHM / SELECT (ratchet, nudge); K1 to K4 locks on HOME, envelope and FX pages, drum lanes with SEL; lock returns on STOP; SEQ press resets a held step; REC live (SNAP and FREE) against Push's clock; REC step record with ARP as rest; knob motion recorded as locks; CC 120 while recording; dense pattern with locks and ratchets (console D): slowest block against 2.47 ms; crash tests X and Y | |
| 2026-12-06 | sequencer step 2 installed (seq2): dense pattern with 4 locks on every synth step, 2 on every drum hit, ratchet 4 on every second step, effects as set, two cores, 30 s | load 63 to 71 %, slowest block 2.31 to 2.35 ms (step 1: 2.10; drop line 2.47), no late blocks, 15 voices; after the clock runs 2.42 ms; no wrong memory reads, core 1 stack 700 B, no failures |
| 2026-12-06 | sequencer step 2: ticks against MIDI clock from the Mac, 10 s each | 120 BPM: 459 clocks, 1835 ticks (off by -1); 90: 344, 1376 (0); 174: 665, 2660 (0) |
| 2026-12-06 | sequencer step 2 with the margin fix (changed locks only, 4 sounds a slice), same dense pattern, 30 s | load 63 to 71 %, slowest 2.30 to 2.34 ms (before the fix 2.31 to 2.35): no gain; after the clock tests 2.44 ms; no late blocks, no wrong memory reads, stack 700 B. Clock: 120 BPM off by +1, 90 by 0, 174 by +1 |
| 2026-12-06 | sequencer step 3 (seq3) **not yet installed**, owner's checklist: make a pattern, wait 5 s stopped, power off/on (it is there); set save with a pattern, change the pattern, load the set (its pattern comes back), HOME + key too; a set from before (no pattern) keeps the pattern; SAVE menu PATTERN: save, load, clear, init for a bank place, with the pattern playing and stopped (snapshot written at STOP); EDIT + SEQ undo and redo after a load or INIT; power off right after a bank save; an old user kit under 100 KB still plays; MIDI Start/Stop/Continue from Push (or `mido`) in OWN, CLOCK and CLOCK+START; K4 and K3 keep over power off; dense pattern CPU with `build/seq_check.py`; crash tests X and Y; update mode by OCT- + OCT+ |
| 2026-12-06 | sequencer step 3 installed (seq3): same dense pattern, 30 s; ticks against MIDI clock | load 63 to 71 %, slowest 2.29 to 2.35 ms (after clock tests 2.44), no late blocks, two cores, no wrong memory reads, stack 700 B, 4 kits, no storage errors. Clock: 120 BPM off by 0, 90 by +1, 174 by -1 |
| 2026-12-06 | sequencer step 3 + quantize (seq3 rebuilt): dense pattern 30 s, ticks against MIDI clock | slowest 2.17 to 2.27 ms, no late blocks, no wrong memory reads, stack 700 B. Clock with sync on OWN: ticks followed the estimated tempo only (off by 60 to 123 in 10 s, as designed); with K4 on CLOCK: 120 BPM off by -1, 90 by -1, 174 by 0 |
| 2026-12-06 | sequencer with clear track (seq3 rebuilt), sync on CLOCK: dense pattern 30 s; ticks against MIDI clock | load 51 to 59 % (lower than before: effect sends likely lower), slowest 1.93 to 1.97 ms (2.03 after the clock tests), no late blocks, no wrong memory reads, stack 724 B, 4 kits, no storage errors. Clock: 120, 90 and 174 BPM all off by 0 |
| 2026-12-06 | arpeggiator, chords, randomise (arp) **not yet installed**, owner's checklist: ARP opens its three pages on parts 2 to 6, not on drums; each MODE and RATE with held keys; OCTAVES, GATE, SWING, PROB, RANDOM (0 is plain), LATCH; notes from Push into an arp part (chords held on Push); CHORD on part 4 alone (POLY) and through the arp on one-voice parts, arp off = root only; arp together with PLAY in time; arp with MIDI clock from Push; set load while an arp plays (ends cleanly); CC 120 and 123; USB unplug; arp settings come back after power off, old sets load with the arp off; pattern randomise on the SEQ page (ALGORITHM, no step held) at 0, 50, 100: 0 plays as written, pattern unchanged afterwards; CPU: `venv/bin/python build/arp_check.py` (dense pattern plus an arp on every part, console `A`), slowest block under 2.47 ms; crash tests X and Y; update mode |
| 2026-12-06 | arpeggiator build (arp) installed: dense pattern plus an arp on every part (UPDN, 1/32, 4 octaves, MIN7 chords, random 50), 30 s; ticks against MIDI clock | load 52 to 58 %, slowest 1.96 to 2.02 ms (2.16 after the clock tests, drop line 2.47), no late blocks, no wrong memory reads, stack 724 B, 4 kits, no storage errors. Clock: 120 off by +1, 90 and 174 by 0 |
| 2026-12-06 | arp: PLAY and STOP while an arp plays (after the realign fix) | owner: much less prominent, good enough |
| 2026-12-06 | arp: chord C E G held on MIDI channel 11 with the arp on part 2 (`build/arp_midi.py`) | voices alternated 0 and 1 while held, 0 within a second of the note-offs; owner: heard C E G |
| 2026-12-06 | chord alone on part 4 (POLY, CHORD MAJ, arp OFF): one key on channel 1 (`build/key_midi.py`); a played triad with the chord off | one key: 3 voices while held, 0 after release; owner: correct. Triad with chord off: 3 voices, 0 after the release time |
| 2026-12-06 | arp: USB cable pulled with a chord held on an arp part, then plugged in | owner: arp stops at once and does not restart; unit afterwards: voices 0, failed 0, late 0, no storage or memory errors, two cores |

| 2026-12-06 | arp: settings after power off and on (arp on part 2, CHORD MAJ on part 4) | owner: settings persist |
| 2026-12-06 | arpeggiator build (arp): crash tests X and Y | X: update mode after 5.5 s. Y: two boots crashed after 3 s, update mode after 11.3 s. After each power cycle the unit ran with two cores, 4 kits, no storage or memory errors |
| 2026-12-07 | release hardening build (harden) **not yet installed**, owner's checklist: install `build/release.fwsc` (release console: `p`, `c`, `h` only); save and load a set, a bank place, a sound; the SAVE menu says A SET / A PATTERN; clear a set then undo on GLO (the set returns, its pattern is still there); a too-full pattern on a set SAVE says PATTERN TOO FULL and keeps the sounds; `SAVE FAILED` is not expected; factory reset gesture EDIT + HOME + SAVE at power-on (release before 0 to cancel; hold to erase everything saved, then the unit boots to defaults; kits still play); update mode by OCT- + OCT+; crash tests X and Y need `build/harden-debug.fwsc` (the release console has no X and Y); the dense-pattern and arp CPU checks need the debug build too |

| 2026-12-09 | count-in build (`build/count-in-dev.fwsc`, v0.10.0-dev, branch v0.10): installed over the old release.fwsc | the first attempt ran the OLD firmware (USB name Felucca, no count-in): the install had not been done; after the install, owner: count-in works (PRESETS in the step view, REC armed, PLAY) |
| 2026-12-09 | factory reset gesture (EDIT + HOME + SAVE held at power on, same build) | owner: works |
| 2026-12-09 | song chain (`build/song-dev.fwsc`, v0.10.0-dev): SEL + SEQ song page, chain, PLAY | owner: song mode works |
| 2026-12-09 | release package `balsas-groovebox-0.10.0.fwsc` (sha256 ef5bcb01...) installed on the unit; the demo song plays on a loop, read over USB after about 160 s (34,851 ticks, some 65 pattern switches) | `ver=0.10.0`, two cores, load 20 %, slowest block 1.27 ms (the line is 2.47 ms), late 0, failed 0, store_err 0, memerr 0, stack 676 B, 134 BPM, 5 kits listed (4 built in and the uploaded one) |
| 2026-12-09 | release 0.10.0 on the unit, by hand | owner: the release works; leaving it again works (update mode and installing another firmware); the uploaded kit erased with `upload_kit.py --erase` (5 kits listed before, 4 after) |
