# Balsas Groovebox

*by jordanaftermidnight, version 0.10.0*

[Page and demos](https://jordanaftermidnight.com/balsas/fm-1/) | [On The Firmware Hub](https://thefirmwarehub.com/firmware/balsasgroovebox/) | [Latest release](https://github.com/jordanaftermidnight/balsas-groovebox/releases/latest)

Firmware for the M-VAVE FM-1, a small keyboard instrument, that I wrote for my own unit. It has six synth parts and eight
drum lanes with five kits, delay, reverb and chorus, a step sequencer with parameter locks, recording and a count-in, a song
mode that plays patterns one after another, an arpeggiator with chords, sets and sounds you can save, and a demo song. It
follows a Push 3's MIDI clock and start/stop, over USB or the TRS jack.

**Status:** it runs on one unit, mine. It replaces the firmware that M-VAVE ships, so read the warning below before you
install it.

## What it does

See [docs/user-guide.md](docs/user-guide.md): the panel, parts and pages, drums, effects, tempo, sounds and sets, the SAVE
menu and undo, the sequencer, the arpeggiator, MIDI, installing and recovery. [docs/panel.md](docs/panel.md) lists the
buttons, knobs and lights as found on the unit. [docs/device-tests.md](docs/device-tests.md) is the log of every test that
was run on the unit.

## Before you install

- **It replaces M-VAVE's firmware.** Back up your unit first, and know how to go back: the installer and rescue tools are
  in `bsp/tools` (see `bsp/README.md`); the unit can always be put into update mode with OCT- and OCT+ held for 5 seconds.
  To return to M-VAVE's firmware you need M-VAVE's own firmware file, which this project does not provide.
- A build that crashes twice in a row at start puts the unit into update mode by itself.
- No warranty (see the licences). Flashing can in principle brick a device.

## On The Firmware Hub

Balsas Groovebox is listed at <https://thefirmwarehub.com/firmware/balsasgroovebox/>, where the hub's installer can put the
release on a unit.

## Build and install

```
git clone --recurse-submodules <this repository>
python3 -m venv venv                                                # and what the installer needs: see bsp/README.md
python3 tools/build.py --public   # the public package -> build/main.fwsc: the drum kits are the ones made by code
                                  # (without --public the kits come from your own samples in samples/; --debug adds the console's test commands)
tools/flash.sh build/main.fwsc    # asks before it writes
```

Building needs Docker (the JieLi compiler runs in a container) and the toolchain described in `bsp/README.md`.
The public package carries four drum kits, BALSAS, CLUB, 8BIT and PIXEL, made by code (`tools/synth_kit.py`): no samples of
anyone else. The CUSTOM kit mixes lanes of any of them. To use drum sounds of your own, send a kit from the computer
(`tools/upload_kit.py`, see the guide) or build with your samples in `samples/`.

## Tests

`sh tests/run.sh` runs everything that does not need the unit, including a host harness that runs the firmware's own
wiring against a stand-in for the hardware (`tests/harness`), with a power cut simulated at every flash operation of the autosave and of saving a set or a bank pattern.

## Licences

GPL-3.0-or-later for the firmware's own files, MPL-2.0 for the few derived from felucca-bsp and fm1-base; see
[LICENSE](LICENSE). The BSP (felucca-bsp) and Balsas are submodules with their own licences. Thanks to Leo Kuroshita
(felucca-bsp) and the contributors named in `bsp/LICENSING.md`.
