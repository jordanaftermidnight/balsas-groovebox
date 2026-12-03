#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Talk to the unit over its USB serial console: device.py status|crash|uboot|crashtest|latecrashtest, or bench N (0..11 extra voices)"""
import glob
import os
import select
import sys
import termios
import time
import tty

COMMANDS = {"status": b"p", "crash": b"c", "uboot": b"u", "crashtest": b"X", "latecrashtest": b"Y"}


def ask(cmd: bytes, wait=0.6) -> str:
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if not ports:
        raise SystemExit("device: no USB serial port (is the FM-1 on, with its firmware running?)")
    fd = os.open(ports[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        tty.setraw(fd)
        termios.tcflush(fd, termios.TCIOFLUSH)
        os.write(fd, cmd)
        out, end = b"", time.time() + wait
        while time.time() < end:
            if select.select([fd], [], [], 0.05)[0]:
                try:
                    out += os.read(fd, 4096)
                except OSError:          # the unit reset
                    break
        return out.decode(errors="replace")
    finally:
        os.close(fd)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "bench" and sys.argv[2].isdigit() and int(sys.argv[2]) <= 11:
        ask("0123456789ab"[int(sys.argv[2])].encode(), 0.2)
        time.sleep(1.0)
        print(ask(b"p").strip())
    elif len(sys.argv) == 2 and sys.argv[1] in COMMANDS:
        print(ask(COMMANDS[sys.argv[1]]).strip())
    else:
        raise SystemExit(__doc__)
