#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Send a kit to the unit's user slot over USB (run with venv/bin/python): upload_kit.py NAME [--slow]
--slow takes about 20 s (to test pulling the cable).
`upload_kit.py --erase` takes the uploaded kit off the unit. NAME is a kit in a kits file ("user" or "kits"): tools/kits.json, or the one given with --config FILE (see tools/kits.example.json). Stop playing first: the unit writes only while silent."""
import json
import struct
import sys
import time
import zlib
from pathlib import Path

import mido

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import make_kits  # noqa: E402
from midi_test import port as output_port  # noqa: E402

BEGIN, CHUNK, END = 1, 2, 3
ERASE = 4
STATUS = {0: "ok", 1: "refused", 2: "busy (something is sounding)", 3: "flash error"}
ROOM = 0x19000
SIZE = 448


def pack7(data):
    out, acc, bits = [], 0, 0
    for b in data:
        acc |= b << bits
        bits += 8
        while bits >= 7:
            out.append(acc & 127)
            acc >>= 7
            bits -= 7
    if bits:
        out.append(acc & 127)
    return out


CONFIG = ROOT / "tools" / "kits.json"


def blob_for(name):
    cfg = json.loads(CONFIG.read_text())
    for k in cfg.get("user", []) + cfg["kits"]:
        if k["name"].lower() == name.lower():
            files = [make_kits.find(ROOT / "samples" / k["dir"], s) for s in k["lanes"]]
            if None in files:
                raise SystemExit(f"upload_kit: samples of {name} are missing in samples/{k['dir']}")
            blob = make_kits.kit_blob(k["name"], files, k["choke"])
            return blob
    raise SystemExit(f"upload_kit: no kit named {name} in {CONFIG}")


def send(out, inp, cmd, body, tries=8):
    for attempt in range(tries):
        for _ in inp.iter_pending():
            pass
        out.send(mido.Message("sysex", data=[0x7D, 0x47, 0x42, cmd] + pack7(body)))
        end = time.time() + 3.0
        while time.time() < end:
            for m in inp.iter_pending():
                if m.type == "sysex" and list(m.data[:4]) == [0x7D, 0x47, 0x42, cmd]:
                    status = m.data[4]
                    if status == 0:
                        return
                    if status != 2:
                        raise SystemExit(f"upload_kit: the unit says: {STATUS.get(status, status)}")
                    time.sleep(1.0)
                    end = 0
                    break
            time.sleep(0.002)
    raise SystemExit("upload_kit: no answer from the unit (is it silent, running our firmware?)")


def main():
    global CONFIG
    slow = "--slow" in sys.argv
    if slow:
        sys.argv.remove("--slow")
    if "--config" in sys.argv:
        i = sys.argv.index("--config")
        if i + 1 >= len(sys.argv):
            raise SystemExit(__doc__)
        CONFIG = Path(sys.argv[i + 1]).resolve()
        del sys.argv[i:i + 2]
    erase = "--erase" in sys.argv
    if erase:
        sys.argv.remove("--erase")
    if (erase and len(sys.argv) != 1) or (not erase and len(sys.argv) != 2):
        raise SystemExit(__doc__)
    if erase:                                         # take the uploaded kit off the unit
        names = [n for n in mido.get_input_names() if any(k in n for k in ("Felucca", "FM-1", "Groovebox"))
                 and not any(k in n.lower() for k in ("ota", "update"))]
        if not names:
            raise SystemExit("upload_kit: no FM-1 MIDI input")
        with output_port() as out, mido.open_input(names[0]) as inp:
            send(out, inp, ERASE, b"")
        print("done: the uploaded kit is gone from the unit")
        return
    blob = blob_for(sys.argv[1])
    if len(blob) > ROOM:
        raise SystemExit(f"upload_kit: {len(blob)} bytes; the user area holds {ROOM}")
    names = [n for n in mido.get_input_names() if any(k in n for k in ("Felucca", "FM-1", "Groovebox"))
             and not any(k in n.lower() for k in ("ota", "update"))]
    if not names:
        raise SystemExit("upload_kit: no FM-1 MIDI input")
    with output_port() as out, mido.open_input(names[0]) as inp:
        print(f"sending {sys.argv[1]}: {len(blob) / 1024:.0f} KB", flush=True)
        send(out, inp, BEGIN, struct.pack("<I", len(blob)))
        for at in range(0, len(blob), SIZE):
            part = blob[at:at + SIZE]
            send(out, inp, CHUNK, struct.pack("<IHI", at, len(part), zlib.crc32(part)) + part)
            print(f"\r{100 * (at + len(part)) // len(blob):3d} %", end="", flush=True)
            if slow:
                time.sleep(0.1)
        send(out, inp, END, struct.pack("<I", zlib.crc32(blob)))
    print("\ndone: the kit is the last one under ALGORITHM on the drum part")


if __name__ == "__main__":
    main()
