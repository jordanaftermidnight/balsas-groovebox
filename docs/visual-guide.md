# The screens

Every picture below is drawn by the firmware's own screen code with its own font, from realistic values (`tools/make_screens.py`
rebuilds them). They are not photographs of a unit. The screen is 240 by 240 pixels, 20 columns by 8 rows; the top row lists the
parts (the selected one in white).

### synth home
![synth_home](screens/synth_home.png)

A synth part's home page: K1 to K4 on the four bars, SELECT the filter-envelope amount, ALGORITHM the shape.

### synth env amp
![synth_env_amp](screens/synth_env_amp.png)

ENV: the amplitude envelope (SELECT turns to the filter envelope).

### synth lfo
![synth_lfo](screens/synth_lfo.png)

LFO: wave, speed, depth, target.

### synth filter
![synth_filter](screens/synth_filter.png)

SEL: filter type and level.

### synth pitch
![synth_pitch](screens/synth_pitch.png)

EDIT + PIT: octave, semitones, glide, bend range.

### wavetable home
![wavetable_home](screens/wavetable_home.png)

Part 5, the wavetable part: K3 is the position through the tables, K4 the brightness.

### drums home
![drums_home](screens/drums_home.png)

Drums: the lane you hit last, its four knobs; PRESETS picks the kit.

### drums sel
![drums_sel](screens/drums_sel.png)

Drums with SEL held: the second set of knobs.

### fx 1
![fx_1](screens/fx_1.png)

FX: how much of this part goes to the delay, reverb and chorus.

### fx 2
![fx_2](screens/fx_2.png)

The delay page: time (a note value, following the tempo), feedback, filter, level.

### fx 3
![fx_3](screens/fx_3.png)

The reverb page.

### fx 4
![fx_4](screens/fx_4.png)

The chorus page.

### glo
![glo](screens/glo.png)

GLO: key, scale, mode, tempo, what a save waits for; SEL undoes, ENV redoes.

### save sound
![save_sound](screens/save_sound.png)

SAVE: a sound.

### save set
![save_set](screens/save_set.png)

SAVE: a set (the whole instrument).

### save pattern
![save_pattern](screens/save_pattern.png)

SAVE: the pattern bank, 16 places.

### drums, custom kit
![drums_custom](screens/drums_custom.png)

The CUSTOM kit: the line under the knobs says where the sound of the lane you hit last comes from (a lane of another kit).

### song page
![song_page](screens/song_page.png)

SEL + SEQ: the chain of patterns around the cursor (the white line); the entry that plays is marked PLAY. D1 to D4 are the demo song.

### save wait
![save_wait](screens/save_wait.png)

The menu while another set is still being written.

### seq play
![seq_play](screens/seq_play.png)

The step view while playing: tempo, track, page, length, swing, record mode and sync, randomise.

### seq stop
![seq_stop](screens/seq_stop.png)

The same, stopped, with CLOCK+START sync and a 1/8 quantize grid.

### seq step
![seq_step](screens/seq_step.png)

A held step: its note, velocity, length, probability, ratchet, nudge and its first lock.

### seq drum step
![seq_drum_step](screens/seq_drum_step.png)

A held drum hit.

### arp 1
![arp_1](screens/arp_1.png)

ARP page 1: mode, rate, octaves, gate (and the notes held).

### arp 2
![arp_2](screens/arp_2.png)

ARP page 2: swing, probability, random, latch.

### arp 3
![arp_3](screens/arp_3.png)

ARP page 3: chord.

## Ideas not built yet

![mock_selected_white](screens/mock_selected_white.png)

Idea (not built): the row you are touching in white, the rest gray.

![mock_ghosts_plain](screens/mock_ghosts_plain.png)

Idea (not built): a light-gray tick on each bar where the pattern's automation is now.

![mock_splash_text](screens/mock_splash_text.png)

Idea (not built): a start screen, text only.

![mock_splash_bars](screens/mock_splash_bars.png)

Idea (not built): a start screen with a drawn mark.

