#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Send test MIDI to the unit over USB: midi_test.py notes | hold | flood [seconds]  (run with venv/bin/python)"""
import os
import sys
import time

import mido

sys.path.insert(0, os.path.dirname(__file__))
import device  # noqa: E402


def port():
    # never an update loader ("ota-FM-1_...", "Felucca Update"): test traffic must not reach a unit that is writing flash
    names = [n for n in mido.get_output_names() if any(k in n for k in ("Felucca", "FM-1", "Groovebox"))
             and not any(k in n.lower() for k in ("ota", "update"))]
    if not names:
        raise SystemExit("midi_test: no FM-1 MIDI port")
    return mido.open_output(names[0])


def send(out, kind, channel, **kw):                 # channel 1..16
    out.send(mido.Message(kind, channel=channel - 1, **kw))


def tap(out, channel, note, length=0.25, velocity=100):
    send(out, "note_on", channel, note=note, velocity=velocity)
    time.sleep(length)
    send(out, "note_off", channel, note=note)


def notes(out):
    for channel, name in ((11, "mono part 2"), (12, "mono part 3")):
        print(f"channel {channel}: {name}")
        for n in (45, 48, 52, 57):
            tap(out, channel, n)
        time.sleep(0.4)
    print("channel 1: poly, a chord, then a fifth note takes a voice")
    for n in (48, 55, 60, 64):
        send(out, "note_on", 1, note=n, velocity=100)
        time.sleep(0.5)
    time.sleep(0.8)
    send(out, "note_on", 1, note=72, velocity=100)
    time.sleep(1.5)
    print("channel 1: cutoff sweep by CC 70")
    for v in list(range(30, 127, 4)) + list(range(127, 89, -4)):
        send(out, "control_change", 1, control=70, value=v)
        time.sleep(0.04)
    for n in (48, 55, 60, 64, 72):
        send(out, "note_off", 1, note=n)
    print("done")


def hold(out):
    """notes on every part, never released: pull the cable while they sound"""
    for channel, n in ((11, 36), (12, 43), (1, 60), (1, 64), (1, 67), (13, 48), (14, 55)):
        send(out, "note_on", channel, note=n, velocity=90)
    print("holding seven notes")


def flood(out, seconds):
    print(f"flooding clock and notes for {seconds} s")
    end, n = time.time() + seconds, 0
    try:
        while time.time() < end:
            out.send(mido.Message("clock"))
            send(out, "note_on", 1, note=48 + n % 24, velocity=60)
            time.sleep(0.006)                        # long enough to be heard (on and off in one block are silent)
            send(out, "note_off", 1, note=48 + n % 24)
            n += 1
            time.sleep(0.002)
    except Exception as e:                           # the unit restarting into an update takes the port away
        print(f"port lost after {n} notes: {e}")
        return
    send(out, "control_change", 1, control=123, value=0)
    print(f"sent {n} notes")


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    if what not in ("notes", "hold", "flood"):
        raise SystemExit(__doc__)
    with port() as out:
        if what == "notes":
            notes(out)
        elif what == "hold":
            hold(out)
        else:
            flood(out, float(sys.argv[2]) if len(sys.argv) > 2 else 4.0)
    if what != "flood":
        try:
            print(device.ask(b"p").strip())
        except SystemExit:
            pass
