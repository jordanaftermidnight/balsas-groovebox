#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Write the project's page into the website repository, two ways from one source:

    python3 tools/make_site.py --site /path/to/the/website

  public/balsas/fm-1/index.html        the static page (the recommended one: same style as the BALSAS guide, one file)
  public/balsas/fm-1/{img,media,...}   pictures, the demo video and audio, the cheat sheet, the guide
  src/pages/balsas/fm-1-astro.astro    the same page as an Astro page inside the site's layout (to look at; its address is
                                       /balsas/fm-1-astro/, so it does not clash with the static page)

Run tools/make_screens.py and tools/make_demo.py first. Nothing here is a photograph: the screens are drawn by the firmware's
own view code, the audio is its own engine."""
import argparse
import json
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPO = "https://github.com/jordanaftermidnight/balsas-groovebox"        # where the source and the releases will be
VERSION = "0.10.0"
SCREENS = [("synth_home", "A synth part", "K1 to K4 set the four bars. SELECT sets the filter envelope amount and ALGORITHM sets the shape."),
           ("drums_home", "Drums", "Eight lanes on the white keys. K1 to K4 shape the lane you hit last, and PRESETS picks the kit."),
           ("fx_2", "Delay", "Delay time in note values that follow the tempo. You can turn the feedback while it plays."),
           ("seq_step", "A held step", "Hold a step to set its note, velocity, length, probability, ratchet and nudge, and to give it its own cutoff."),
           ("arp_1", "Arpeggiator", "Up, down, up-down, random or as played, with rate, octaves and gate. Swing, probability, random and latch are on page 2."),
           ("song_page", "Song page", "SEL + SEQ. A chain of bank patterns, each with its bars. The white line is the cursor; the entry that plays is marked PLAY."),
           ("drums_custom", "Custom kit", "Hold a lane key and turn PRESETS: that lane plays a lane of another kit. The line under the knobs says which."),
           ("save_set", "Sets", "The whole instrument, saved in one of eight places. Hold HOME and press a lit key to load one."),
           ("glo", "GLO", "Key, scale, mode and tempo for the whole instrument. SEL undoes and ENV redoes, up to four steps back."),
           ("save_pattern", "The pattern bank", "Sixteen places for patterns, besides the one every set carries.")]
# what each control does, by place: (where, what)
INFO = {
    "K1": [("Synth, home", "cutoff"), ("ENV", "attack (amp) or amount (filter)"), ("LFO", "wave"), ("SEL", "filter type"), ("EDIT + PIT", "octave"), ("FX", "delay send"),
           ("Drums", "level (SEL held: drive)"), ("SEQ view", "pattern length; with a step held, a lock"), ("ARP", "mode, swing, chord")],
    "K2": [("Synth, home", "resonance"), ("ENV", "decay"), ("LFO", "speed"), ("SEL", "level"), ("EDIT + PIT", "semitones"), ("FX", "reverb send"),
           ("Drums", "tune (SEL held: sweep)"), ("SEQ view", "swing"), ("ARP", "rate, probability")],
    "K3": [("Synth, home", "timbre (morph, index, position by part)"), ("ENV", "sustain"), ("LFO", "depth"), ("EDIT + PIT", "glide"), ("FX", "chorus send"),
           ("Drums", "decay (SEL held: crunch)"), ("SEQ view", "record: quantize 1/4, 1/8, 1/16 or FREE"), ("Song page", "insert or delete an entry; on an empty chain, right brings the demo song"), ("ARP", "octaves, random")],
    "K4": [("Synth, home", "colour (width, ratio, brightness by part)"), ("ENV", "release"), ("LFO", "target"), ("EDIT + PIT", "bend range"),
           ("Drums", "filter (SEL held: send)"), ("SEQ view", "sync: own clock, MIDI clock, or clock with Push's start and stop"), ("ARP", "gate, latch")],
    "SELECT": [("Synth, home", "filter envelope amount"), ("ENV, FX, ARP", "turns the pages"), ("SAVE", "sound, set or pattern"), ("GLO", "what a save waits for"),
               ("SEQ view", "the page of steps; with a step held, its length (+SEL: nudge)")],
    "ALGORITHM": [("Synth parts 2 to 4", "the shape: analog, PM, fold, warp, reso, formant"), ("SAVE", "save, load, clear or init"),
                  ("SEQ view", "randomise 0 to 100; with a step held, its velocity (+SEL: ratchet)")],
    "PRESETS": [("Synth", "the part's sound"), ("Drums", "the kit: BALSAS, CLUB, 8BIT, PIXEL, CUSTOM; with a lane key held, that lane's sound (custom kit)"), ("SAVE", "the place"), ("SEQ view", "count-in: off, 1 bar, 2 bars"), ("SEQ view, step held", "probability")],
    "MASTER": [("Always", "the volume (an analogue pot)")],
    "FX": [("Press", "the effect pages: sends, delay, reverb, chorus (SELECT turns them)")],
    "SEL": [("Synth", "filter type and level"), ("Drums, held", "the second set of knobs"), ("GLO", "undo"), ("With SEQ", "the song page")],
    "ENV": [("Press", "the envelopes (SELECT: amp or filter)"), ("GLO", "redo")],
    "LFO": [("Press", "the LFO: wave, speed, depth, target")],
    "EDIT": [("Held", "the black keys become functions: OP1 to OP6 choose the part, PIT the pitch page, MONO and POLY the voices of part 4"),
             ("EDIT + SEQ", "undo the pattern"), ("EDIT + REC", "quantize this part"), ("EDIT + PLAY", "clear this part's steps")],
    "GLO": [("Press", "key, scale, mode, tempo, save waits, undo and redo")],
    "HOME": [("Tap", "the home page; cancels the SAVE menu"), ("Held", "the sets: press a lit white key to load one")],
    "SAVE": [("Press", "the menu: SELECT what, ALGORITHM action, PRESETS place, SAVE does it")],
    "ARP": [("Press", "the arpeggiator's three pages for this part"), ("Step record", "a rest")],
    "SEQ": [("Press", "the step view: the white keys are the steps"), ("Step held", "resets that step"), ("With SEL held", "the song page: a chain of patterns")],
    "PLAY": [("Press", "runs and stops the pattern, from any page; with REC armed it counts in first; with the song on it plays the chain")],
    "REC": [("Press", "arms recording: while playing, keys go to the nearest step and the hold is the note length; stopped, step by step")],
    "OCT-": [("Press", "octave down"), ("Both held 5 s", "update mode")],
    "OCT+": [("Press", "octave up"), ("Both held 5 s", "update mode")],
    "OP1": [("With EDIT", "the drums")], "OP2": [("With EDIT", "part 2")], "OP3": [("With EDIT", "part 3")], "OP4": [("With EDIT", "part 4, four voices")],
    "OP5": [("With EDIT", "part 5, the wavetable part")], "OP6": [("With EDIT", "part 6, Bytebeat")], "PIT": [("With EDIT", "the pitch page")],
    "MONO": [("With EDIT", "part 4 plays one voice")], "POLY": [("With EDIT", "part 4 plays four voices")],
}
PICTURE = {"K1": "synth_home", "K2": "synth_home", "K3": "synth_home", "K4": "synth_home", "SELECT": "synth_home", "ALGORITHM": "synth_home", "PRESETS": "synth_home",
           "FX": "fx_1", "SEL": "synth_filter", "ENV": "synth_env_amp", "LFO": "synth_lfo", "EDIT": "synth_pitch", "GLO": "glo", "HOME": "synth_home", "SAVE": "save_set",
           "ARP": "arp_1", "SEQ": "seq_stop", "PLAY": "seq_play", "REC": "seq_play", "OP1": "drums_home", "PIT": "synth_pitch"}

CSS = """
:root{--bg:#08080f;--panel:#10111a;--text:#d8dae3;--dim:#8b8fa3;--line:#262837;--accent:#00d4ff;--gold:#c19a6b;color-scheme:dark}
@media (prefers-color-scheme:light){:root{--bg:#f6f5f1;--panel:#fff;--text:#1a1b24;--dim:#5d6072;--line:#d6d4cc;--accent:#006f8f;--gold:#8a5f2c;color-scheme:light}}
.fm{margin:0;background:var(--bg);color:var(--text);font:17px/1.6 system-ui,-apple-system,"Segoe UI",Helvetica,Arial,sans-serif}
.fm *{box-sizing:border-box}.fm a{color:var(--accent);text-decoration:none;border-bottom:1px solid transparent}.fm a:hover{color:var(--gold);border-bottom-color:var(--gold)}
.fm .wrap{max-width:62rem;margin:0 auto;padding:0 1.25rem}
.fm .mono{font-family:ui-monospace,Menlo,Consolas,monospace}
.fm header.hero{padding:3rem 0 2rem;border-bottom:1px solid var(--line)}
.fm .heroflex{display:flex;gap:2rem;align-items:center;flex-wrap:wrap}
.fm .heroimg{width:240px;height:240px;border:1px solid var(--line);image-rendering:pixelated;background:#000;flex:none}
.fm h1{font-size:clamp(2.2rem,6vw,3.6rem);line-height:1.02;letter-spacing:-.02em;margin:0}
.fm .sub{font:600 .8rem/1.4 ui-monospace,Menlo,Consolas,monospace;letter-spacing:.14em;text-transform:uppercase;color:var(--accent);margin:1rem 0 0}
.fm .lead{color:var(--dim);max-width:34rem;margin:1.1rem 0 0}
.fm .cta{display:flex;gap:.8rem;flex-wrap:wrap;margin-top:1.4rem}
.fm .btn{display:inline-block;padding:.65rem 1.1rem;border:1px solid var(--accent);color:var(--text);font:600 .85rem ui-monospace,Menlo,monospace;letter-spacing:.06em;text-transform:uppercase}
.fm .btn.solid{background:var(--accent);color:#08080f}.fm .btn:hover{border-bottom-color:var(--accent);filter:brightness(1.15)}
.fm h2{font:600 1.2rem ui-monospace,Menlo,Consolas,monospace;letter-spacing:.02em;margin:3.2rem 0 .9rem}.fm h2::before{content:"/ ";color:var(--gold)}
.fm h3{font-size:.82rem;text-transform:uppercase;letter-spacing:.08em;color:var(--dim);margin:1.6rem 0 .4rem}
.fm p{margin:.8rem 0}.fm ul{padding-left:1.2rem}.fm li{margin:.3rem 0}
.fm video{width:100%;border:1px solid var(--line);background:#000;display:block}
.fm .chapters{display:grid;grid-template-columns:repeat(auto-fit,minmax(11rem,1fr));gap:.7rem;margin-top:1rem}
.fm .chapters div{border:1px solid var(--line);background:var(--panel);padding:.6rem .7rem;font-size:.85rem}.fm audio{width:100%;height:32px;margin-top:.4rem}
.sitebar{position:fixed;top:0;left:0;right:0;z-index:60;display:flex;align-items:center;gap:1.4rem;padding:.75rem max(1.25rem,calc((100vw - 64rem)/2));background:var(--bg);border-bottom:1px solid var(--line);font:600 .78rem/1 ui-monospace,Menlo,Consolas,monospace;letter-spacing:.08em;text-transform:uppercase}
.sitebar a{color:var(--dim);text-decoration:none}.sitebar a:hover,.sitebar a[aria-current]{color:var(--accent)}.sitebar .home{color:var(--text)}.sitebar .sp{flex:1}
.sitebar-space{height:2.9rem}html{scroll-padding-top:3.4rem}@media print{.sitebar,.sitebar-space{display:none}}
.fm .panelbox{display:grid;grid-template-columns:minmax(0,1.5fr) minmax(16rem,1fr);gap:1.2rem;align-items:start}
@media(max-width:800px){.fm .panelbox{grid-template-columns:1fr}}
.fm #panel{width:100%;height:auto;display:block;background:#0d0e16;border:1px solid var(--line)}
.fm #panel .body{fill:#2a2d3e;stroke:#6a7090;stroke-width:2}.fm #panel .grp{fill:#171925;stroke:#3a3e55;stroke-width:1.5}.fm #panel .scr{fill:#04040a;stroke:#0a0b12;stroke-width:3}
.fm #panel .c{cursor:pointer}.fm #panel .c:focus{outline:none}
.fm #panel .c rect.f,.fm #panel .c circle.f{fill:#3a3e56;stroke:#14151f;stroke-width:2}
.fm #panel .c.knob circle.f{fill:#262838}.fm #panel .c.key rect.f{fill:#a9afc6}.fm #panel .c.black rect.f{fill:#4a4f6c}.fm #panel .slot{fill:#151722;pointer-events:none}
.fm #panel .c:hover .f,.fm #panel .c:focus .f,.fm #panel .c.on .f{stroke:var(--accent);stroke-width:3}.fm #panel .c.on .f{fill:#0c3a47}.fm #panel .c.on.key .f{fill:#6fe3ff}.fm #panel .c.on.black .f{fill:#1d6a80}
.fm #panel text{font:600 15px system-ui,sans-serif;letter-spacing:.06em;fill:#b9bfd6;text-anchor:middle;pointer-events:none}.fm #panel .c.key text{fill:#20243a}.fm #panel .c.on text{fill:#fff}.fm #panel .c.on.key text{fill:#06202a}
.fm .fsbtn{margin:0 0 .8rem}.fm .fsclose{display:none}
.fm .panelbox.full{position:fixed;inset:0;z-index:100;background:var(--bg);display:flex;flex-direction:row;align-items:stretch;gap:.5rem;padding:max(.5rem,env(safe-area-inset-top)) max(.5rem,env(safe-area-inset-right)) max(.5rem,env(safe-area-inset-bottom)) max(.5rem,env(safe-area-inset-left));overflow:hidden;height:100dvh}
.fm .panelbox.full #panelwrap{flex:1 1 0;min-width:0;min-height:0;display:flex}.fm .panelbox.full #panel{flex:1;min-width:0;min-height:0;height:100%;border:0}
.fm .panelbox.full #info{flex:0 0 28%;min-height:0;max-height:none;overflow:auto;padding:.5rem .7rem;font-size:.72rem;line-height:1.35}.fm .panelbox.full #info h3{font-size:.85rem;margin:.1rem 0 .3rem}.fm .panelbox.full #info dt{font-size:.7rem;margin-top:.4rem}.fm .panelbox.full #info dd{margin:0}.fm .panelbox.full #info img{display:none}
.fm .panelbox.full .fsclose{display:block;position:absolute;bottom:max(.5rem,env(safe-area-inset-bottom));right:max(.5rem,env(safe-area-inset-right));z-index:2;padding:.3rem .7rem;font-size:.8rem}
@media(orientation:portrait) and (max-width:700px){.fm .panelbox.full:not(.norot){inset:auto;top:0;left:0;width:100dvh;height:100dvw;transform-origin:0 0;transform:translateX(100vw) rotate(90deg)}}
body.fsopen{overflow:hidden}
.fm #info{border:1px solid var(--line);background:var(--panel);padding:1rem 1.1rem;min-height:12rem}
.fm #info h3{margin:0 0 .5rem;color:var(--accent)}.fm #info dt{color:var(--gold);font:600 .78rem ui-monospace,Menlo,monospace;margin-top:.5rem;text-transform:uppercase}.fm #info dd{margin:0 0 .1rem}
.fm #info img{width:100%;max-width:240px;image-rendering:pixelated;border:1px solid var(--line);margin-top:.9rem;background:#000;display:block}
.fm .shots{display:grid;grid-template-columns:repeat(auto-fill,minmax(15rem,1fr));gap:1rem}
.fm .shots figure{margin:0;border:1px solid var(--line);background:var(--panel);padding:.8rem}.fm .shots img{width:100%;image-rendering:pixelated;background:#000;border:1px solid var(--line)}
.fm figcaption{font-size:.85rem;color:var(--dim);margin-top:.6rem}.fm figcaption b{color:var(--text);display:block;font:600 .8rem ui-monospace,Menlo,monospace;text-transform:uppercase;letter-spacing:.06em}
.fm .warn{border-left:3px solid var(--gold);background:var(--panel);padding:.8rem 1rem;margin:1rem 0}
.fm code,.fm pre{font:.88rem ui-monospace,Menlo,Consolas,monospace;background:var(--panel);border:1px solid var(--line)}.fm code{padding:.05rem .3rem}.fm pre{padding:.8rem 1rem;overflow:auto}
.fm table{border-collapse:collapse;width:100%;font-size:.92rem}.fm td,.fm th{border-bottom:1px solid var(--line);padding:.4rem .5rem;text-align:left;vertical-align:top}.fm th{color:var(--dim);font-weight:600}
.fm footer{border-top:1px solid var(--line);margin-top:4rem;padding:1.6rem 0 4rem;color:var(--dim);font-size:.88rem}
"""

BODY = """
@SITEBAR@
<header class="hero"><div class="wrap"><div class="heroflex">
  <img class="heroimg" src="img/splash.png" alt="The start screen: seven bars, the middle one lit, and the name Balsas Groovebox, by jordanaftermidnight" width="240" height="240">
  <div>
    <h1>Balsas<br>Groovebox</h1>
    <p class="sub">For the M-VAVE FM-1. Version @VERSION@, by jordanaftermidnight.</p>
    <p class="lead">Firmware I wrote for my own FM-1. Six synth parts built on my Balsas oscillators, eight drum lanes, delay, reverb and chorus, a step sequencer you can record into, an arpeggiator and a song mode. It follows a Push 3's clock. Open source.</p>
    <div class="cta"><a class="btn solid" href="@REPO@/releases/latest">Download</a><a class="btn" href="#demo">Watch</a><a class="btn" href="#panel-title">The panel</a><a class="btn" href="guide.html">Guide</a></div>
  </div>
</div></div></header>

<main class="wrap">
<h2 id="demo">Hear it</h2>
<p>The sound and the picture in these clips come straight from the firmware, run on a computer: its own engine makes the audio and its own screen code draws the display. The drums are one of the kits the firmware generates, not samples.</p>
<video controls preload="metadata" poster="img/poster.jpg" aria-label="A 47 second performance with captions"><source src="media/balsas-groovebox-demo.mp4" type="video/mp4"></video>
<div class="chapters">@CHAPTERS@</div>

<h2 id="song">The demo song</h2>
<p>A breakbeat in the style of an old console game, 134 BPM. It is four patterns (the beat, the break, the tune and the drop) strung together on the song page, played by the firmware with the 8BIT kit. To get it on your unit, hold SEL, press SEQ, then turn K3 to the right on an empty chain.</p>
<video controls preload="metadata" aria-label="The demo song, with captions"><source src="media/balsas-groovebox-demo-song.mp4" type="video/mp4"></video>

<h2 id="panel-title">The panel</h2>
<p>Click or tap a knob, a button or a key to see what it does. Most controls do something different depending on the page you are on.</p>
<p class="fsbtn"><button class="btn" id="fsopen" type="button" aria-controls="panelbox">Full screen</button></p>
<div class="panelbox" id="panelbox"><button class="btn fsclose" id="fsclose" type="button">Close</button><div id="panelwrap"></div>
<div id="info" aria-live="polite"><h3>Pick a control</h3><p>What a control does depends on the page you are on.</p></div></div>

<h2>What it does</h2>
<ul>
<li><b>Sounds.</b> Six synth parts. Parts 2 and 3 play one note at a time, part 4 plays four, part 5 is a wavetable and part 6 is Bytebeat. Parts 2 to 4 have six shapes: analog, PM, fold, warp, reso and formant.</li>
<li><b>Drums.</b> Eight lanes and five kits. Four kits are generated by code (BALSAS, CLUB, 8BIT, PIXEL). The fifth, CUSTOM, lets you pick any lane of any kit for each of its eight lanes.</li>
<li><b>Effects.</b> Delay in note values that follow the tempo, reverb and chorus. Every part and every drum lane has its own send.</li>
<li><b>Sequencer.</b> Pages of 16 steps, up to 64 per lane. Each step can have its own parameter changes, ratchets, nudge and probability. You can record live, step by step, or knob movements, with an optional one or two bar count-in. There is swing, a quantize grid and a randomise amount. Every set holds a pattern, and a bank holds 16 more.</li>
<li><b>Song mode.</b> A list of up to 16 patterns from the bank, each played for 1 to 8 bars, one after another with no gap. A demo song is built in.</li>
<li><b>Arpeggiator.</b> On every synth part, played from the keys or over MIDI, with chords.</li>
<li><b>Saving.</b> Autosave, eight sets, your own sounds, four steps of undo and a separate undo for patterns. If the power goes during a save you keep either the old data or the new.</li>
<li><b>Push 3.</b> It follows MIDI clock and start/stop, over USB or the TRS jack.</li>
</ul>
<div class="shots">@SHOTS@</div>

<h2 id="play">Try it without a unit</h2>
<p>Joakim Eriksson's FM-1 emulator runs firmware packages as they are. It works in a browser, on a computer, and as an AU, VST3 or CLAP plugin. This button opens Balsas Groovebox in it:</p>
<div class="cta"><a class="btn solid" href="https://joakimeriksson.github.io/fm1-emu/?package=@PACKAGE_URL@&amp;name=Balsas%20Groovebox">Play in the browser</a><a class="btn" href="https://github.com/joakimeriksson/fm1-emu/releases">Emulator and plugin downloads</a></div>
<p>In the plugin, choose <i>Load firmware</i> and pick <code>balsas-groovebox-@VERSION@.fwsc</code>. You can play with the computer keyboard, the mouse or a MIDI keyboard. I have run the package in the browser player and on the command line, including with the newer flash chip and with one core. The emulator is a model of the unit, not the unit, so if something looks wrong, <a href="@REPO@/issues">tell me</a>.</p>

<h2>Install</h2>
<div class="warn"><b>This replaces the firmware M-VAVE ships.</b> Back up your unit first and know how to get back. Update mode is OCT- and OCT+ held for 5 seconds, and the unit goes there by itself if the firmware crashes twice in a row at start. To go back to M-VAVE's firmware you need M-VAVE's own file, which I don't provide. It has been tested on one unit, mine.</div>
<ol>
<li>Download <code>balsas-groovebox-@VERSION@.fwsc</code> from the <a href="@REPO@/releases/latest">latest release</a> and check it against <code>SHA256SUMS</code>.</li>
<li>Install it over USB with <code>tools/flash.sh balsas-groovebox-@VERSION@.fwsc</code> from the repository. It asks before it writes. The Firmware Hub's installer works too, from <a href="https://thefirmwarehub.com/firmware/balsasgroovebox/">the Balsas Groovebox page there</a>.</li>
<li>Your sounds and sets stay. There is a quickstart in the <a href="guide.html">guide</a> and a one-page <a href="cheatsheet.html">cheat sheet</a>.</li>
</ol>
<h3>Drums</h3>
<p>Four kits are built in (BALSAS, CLUB, 8BIT and PIXEL). They are all generated by code, with eight sounds each: kick, snare, two hats, clap, tom, cymbal and rim. CUSTOM mixes lanes from them. If you want your own sounds, send a kit from your computer with <code>tools/upload_kit.py</code> (up to 100 KB), or build the firmware with your own samples in <code>samples/</code>. There are no samples from anyone else in this project.</p>
<h3>If something goes wrong</h3>
<ul><li><b>Update mode:</b> hold OCT- and OCT+ for 5 seconds.</li><li><b>Erase everything you saved</b> (sounds, sets and patterns): hold EDIT, HOME and SAVE while switching on, until the count reaches 0. The kits and the firmware stay.</li></ul>

<h2>How it is built</h2>
<p>About 9,000 lines of C. It uses both of the unit's cores, with the effects on the second one. The Balsas oscillator library is mine. The board support code is felucca-bsp by Leo Kuroshita and contributors. The save code runs on a computer in a simulator that cuts the power at every flash operation, and the tests check that you end up with either the old or the new data. The source, the tests and the licences (GPL-3.0-or-later and MPL-2.0) are in <a href="@REPO@">the repository</a>.</p>
</main>
<footer><div class="wrap">Balsas Groovebox @VERSION@, by jordanaftermidnight. Not made, approved or supported by M-VAVE. <a href="/balsas/">The BALSAS oscillator guide</a> / <a href="@REPO@">Source</a></div></footer>
"""

SCRIPT = """
(function(){
var L=@LAYOUT@, INFO=@INFO@, PIC=@PIC@;
var NS="http://www.w3.org/2000/svg", svg=document.createElementNS(NS,"svg");
svg.setAttribute("id","panel");svg.setAttribute("viewBox","0 0 "+L.width+" "+L.height);svg.setAttribute("role","group");svg.setAttribute("aria-label","The FM-1 panel");
function el(n,a,p){var e=document.createElementNS(NS,n);for(var k in a)e.setAttribute(k,a[k]);(p||svg).appendChild(e);return e}
function txt(g,x,y,s,anchor){var t=el("text",{x:x,y:y,"text-anchor":anchor||"middle"},g);t.textContent=s;return t}
var groups={};
function pick(id){var g=groups[id];if(!g)return;for(var k in groups)groups[k].classList.remove("on");g.classList.add("on");show(id)}
function show(id){var info=INFO[id]||[["","No job of its own yet."]];var h="<h3>"+id+"</h3><dl>";info.forEach(function(r){h+="<dt>"+r[0]+"</dt><dd>"+r[1]+"</dd>"});h+="</dl>";
 if(PIC[id])h+='<img src="img/'+PIC[id]+'.png" alt="">';document.getElementById("info").innerHTML=h}
var order={key:0,black:1,button:2,knob:2};
el("rect",{"class":"body",x:1,y:1,width:L.width-2,height:L.height-2,rx:L.body_r});
L.groups.forEach(function(g){el("rect",{"class":"grp",x:g.x,y:g.y,width:g.w,height:g.h,rx:g.r})});
var sc=L.screen;el("rect",{"class":"scr",x:sc.x,y:sc.y,width:sc.w,height:sc.h,rx:sc.r});
el("image",{href:"img/splash.png",x:sc.x+16,y:sc.y+16,width:sc.w-32,height:sc.h-32,"image-rendering":"pixelated"});
L.controls.slice().sort(function(a,b){return order[a.kind]-order[b.kind]}).forEach(function(c){
 var id=c.id==="GLO2"?"GLO":c.id; var cls="c "+c.kind; var g=el("g",{"class":cls,tabindex:"0",role:"button","aria-label":c.label});
 if(c.kind==="knob"){el("circle",{"class":"f",cx:c.x,cy:c.y,r:c.r},g);el("line",{x1:c.x,y1:c.y-c.r*.25,x2:c.x,y2:c.y-c.r*.82,stroke:"#e2e6f4","stroke-width":3,"stroke-linecap":"round"},g);txt(g,c.x,c.y+c.dy+4,c.label)}
 else if(c.kind==="button"){el("rect",{"class":"f",x:c.x,y:c.y,width:c.w,height:c.h,rx:11},g);txt(g,c.x+c.w/2,c.y+c.h/2+5,c.label)}
 else if(c.kind==="key"){el("rect",{"class":"f",x:c.x,y:c.y,width:c.w,height:c.h,rx:c.w/2},g);el("rect",{"class":"slot",x:c.x+c.w/2-4,y:c.y+22,width:8,height:28,rx:4},g);txt(g,c.x+c.w/2,c.y+c.h-12,c.label)}
 else{el("rect",{"class":"f",x:c.x,y:c.y,width:c.w,height:c.h,rx:c.w/2},g);el("rect",{"class":"slot",x:c.x+c.w/2-4,y:c.y+22,width:8,height:28,rx:4},g);txt(g,c.x+c.w/2,c.y+c.h-12,c.label)}
 var key=c.kind==="key"?"KEY":id; groups[c.id]=g;
 function go(){ if(c.kind==="key"){for(var k in groups)groups[k].classList.remove("on");g.classList.add("on");
   document.getElementById("info").innerHTML="<h3>Key "+c.label+"</h3><dl><dt>Playing</dt><dd>plays the selected part</dd><dt>SEQ view</dt><dd>step "+c.label+" of the page: tap to switch it on or off, hold and play another key for its note</dd><dt>Drums</dt><dd>keys 1 to 8 hit the eight lanes</dd><dt>Sets</dt><dd>with HOME held, a lit key among the first eight loads that set</dd></dl>"}
   else{for(var k in groups)groups[k].classList.remove("on");g.classList.add("on");show(id)} }
 g.addEventListener("click",go);g.addEventListener("keydown",function(e){if(e.key==="Enter"||e.key===" "){e.preventDefault();go()}});
});
document.getElementById("panelwrap").appendChild(svg);
var box=document.getElementById("panelbox"),openB=document.getElementById("fsopen"),closeB=document.getElementById("fsclose");
function fs(on){box.classList.toggle("full",on);document.body.classList.toggle("fsopen",on);
 if(on){var r=window.matchMedia&&matchMedia("(orientation:portrait) and (max-width:700px)").matches?null:(box.requestFullscreen||box.webkitRequestFullscreen);if(r){try{var p=r.call(box);if(p&&p.catch)p.catch(function(){})}catch(e){}}closeB.focus()}
 else{var x=document.fullscreenElement||document.webkitFullscreenElement;if(x){var q=document.exitFullscreen||document.webkitExitFullscreen;if(q){try{q.call(document)}catch(e){}}}openB.focus()}}
openB.addEventListener("click",function(){fs(true)});closeB.addEventListener("click",function(){fs(false)});
document.addEventListener("keydown",function(e){if(e.key==="Escape"&&box.classList.contains("full"))fs(false)});
document.addEventListener("fullscreenchange",function(){if(!document.fullscreenElement&&box.classList.contains("full"))fs(false)});
})();
"""



CSS_SITEBAR = """.sitebar{position:fixed;top:0;left:0;right:0;z-index:60;display:flex;align-items:center;gap:1.4rem;padding:.7rem 14px;background:#fff;border-bottom:1.5px solid #111;font:600 11px/1 ui-monospace,Menlo,Consolas,monospace;letter-spacing:.08em;text-transform:uppercase}
.sitebar a{color:#555;text-decoration:none}.sitebar a:hover,.sitebar a[aria-current]{color:#006f8f}.sitebar .home{color:#111}.sitebar .sp{flex:1}
.sitebar-space{height:2.6rem}@media print{.sitebar,.sitebar-space{display:none}}"""


def sitebar(current=""):
    """the bar at the top of every page of the firmware's section: back to the front page, and across to the other project"""
    def a(href, text, key):
        return f'<a href="{href}"' + (' aria-current="page"' if current == key else "") + f'>{text}</a>'
    return ('<div class="sitebar" role="navigation" aria-label="Site"><a class="home" href="/">&larr; jordanaftermidnight</a><span class="sp"></span>'
            + a("/balsas/", "Balsas", "balsas") + a("/balsas/fm-1/", "Balsas Groovebox", "fm-1") + '</div><div class="sitebar-space"></div>')


def build(site: Path):
    layout = json.loads((ROOT / "docs" / "panel-layout.json").read_text())
    out = site / "public" / "balsas" / "fm-1"
    (out / "img").mkdir(parents=True, exist_ok=True)
    (out / "media").mkdir(parents=True, exist_ok=True)
    used = {n for n, _, _ in SCREENS} | set(PICTURE.values()) | {"splash"}
    for n in used:
        shutil.copy(ROOT / "docs" / "screens" / f"{n}.png", out / "img" / f"{n}.png")
    # the poster: a frame of the demo
    from PIL import Image
    frames = sorted((ROOT / "build" / "demo_media" / "frames").glob("frame*.png"))
    Image.open(frames[min(len(frames) - 1, 240)]).convert("RGB").resize((1280, 720)).save(out / "img" / "poster.jpg", quality=84)
    media = ROOT / "build" / "demo_media"
    for f in ("balsas-groovebox-demo.mp4", "balsas-groovebox-demo.mp3", "balsas-groovebox-demo-song.mp4", "balsas-groovebox-demo-song.mp3", "keys.mp3", "drums.mp3", "sequencer.mp3", "arp.mp3", "effects.mp3"):
        shutil.copy(media / f, out / "media" / f)
    sheet = (ROOT / "docs" / "cheatsheet.html").read_text()
    sheet = sheet.replace("</style>", CSS_SITEBAR + "</style>", 1).replace("<body>", "<body>" + sitebar("fm-1"), 1)   # the site copy has the bar; the repository's does not
    (out / "cheatsheet.html").write_text(sheet)
    pkg = ROOT / "build" / f"balsas-groovebox-{VERSION}-public.fwsc"
    if pkg.exists():                                   # the package the emulator page fetches (it needs CORS: the site's vercel.json)
        shutil.copy(pkg, out / "media" / f"balsas-groovebox-{VERSION}.fwsc")
    chapters = "".join(f'<div><b class="mono">{n}</b><audio controls preload="none" src="media/{n.lower()}.mp3"></audio></div>'
                       for n in ("KEYS", "DRUMS", "SEQUENCER", "ARP", "EFFECTS"))
    shots = "".join(f'<figure><img src="img/{n}.png" alt="{t}" loading="lazy"><figcaption><b>{t}</b>{c}</figcaption></figure>' for n, t, c in SCREENS)
    body = (BODY.replace("@PACKAGE_URL@", f"https://jordanaftermidnight.com/balsas/fm-1/media/balsas-groovebox-{VERSION}.fwsc").replace("@SITEBAR@", sitebar("fm-1")).replace("@CHAPTERS@", chapters).replace("@SHOTS@", shots).replace("@VERSION@", VERSION).replace("@REPO@", REPO))
    script = (SCRIPT.replace("@LAYOUT@", json.dumps(layout)).replace("@INFO@", json.dumps(INFO)).replace("@PIC@", json.dumps(PICTURE)))
    head = ('<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">'
            f'<title>Balsas Groovebox v{VERSION}</title><meta name="description" content="Firmware for the M-VAVE FM-1: six synth parts, five drum kits, effects, a sequencer with song mode and an arpeggiator. Open source.">'
            '<link rel="icon" href="/favicon.svg" type="image/svg+xml">'
            f'<meta property="og:title" content="Balsas Groovebox"><meta property="og:image" content="https://jordanaftermidnight.com/balsas/fm-1/img/poster.jpg">'
            f'<style>{CSS}</style></head><body class="fm">')
    (out / "index.html").write_text(head + body + f"<script>{script}</script></body></html>\n")
    # the guide, from docs/user-guide.md, in the same style
    guide = subprocess.run(["pandoc", "-f", "gfm", "-t", "html", "--toc", "--toc-depth=2", "-s", "-M", "title=Balsas Groovebox: guide",
                            "--css-none" if False else "-V", "lang=en", str(ROOT / "docs" / "user-guide.md")], capture_output=True, text=True, check=True).stdout
    guide = guide.replace("</head>", f"<style>{CSS}body{{padding:2rem 1.25rem 5rem;max-width:46rem;margin:0 auto;background:var(--bg);color:var(--text);font:17px/1.65 system-ui,sans-serif}}"
                          "table{display:block;overflow-x:auto}nav#TOC{border:1px solid var(--line);background:var(--panel);padding:.8rem 1rem;font-size:.88rem}"
                          "a{color:var(--accent)}code{font:.88rem ui-monospace,Menlo,monospace}</style></head>", 1).replace("<body>", '<body class="fm" style="margin:0 auto">' + sitebar("fm-1"), 1)
    (out / "guide.html").write_text(guide)
    # the Astro version: the same markup inside the site's layout
    astro = (site / "src" / "pages" / "balsas")
    astro.mkdir(parents=True, exist_ok=True)
    page = ('---\nimport Layout from "../../layouts/Layout.astro";\nimport Footer from "../../components/Footer.astro";\n---\n'
            f'<Layout title="Balsas Groovebox v{VERSION}" description="A groovebox firmware for the M-VAVE FM-1.">\n<div class="fm">\n'
            + body.replace("src=\"img/", "src=\"/balsas/fm-1/img/").replace("src=\"media/", "src=\"/balsas/fm-1/media/").replace("poster=\"img/", "poster=\"/balsas/fm-1/img/")
                  .replace("href=\"guide.html\"", "href=\"/balsas/fm-1/guide.html\"").replace("href=\"cheatsheet.html\"", "href=\"/balsas/fm-1/cheatsheet.html\"")
            + '\n</div>\n<Footer />\n</Layout>\n<style is:global>\n' + CSS.replace("body", "html") + '\n.fm #panel{max-width:100%}\n</style>\n'
            + '<script is:inline>\n' + script.replace("img/", "/balsas/fm-1/img/") + '\n</script>\n')
    (astro / "fm-1-astro.astro").write_text(page)
    print(f"static page: {out / 'index.html'}\nastro page:  {astro / 'fm-1-astro.astro'}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--site", type=Path, required=True)
    build(ap.parse_args().site)
