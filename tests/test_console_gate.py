#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The USB serial console in a release build answers only p (status), c (crash record) and h (help).

Everything else (test voices, crash tests, update mode, reboot, the dense pattern, the arpeggiator test ...) must sit inside
`#if FM1_DEBUG`: the port presents itself as a modem and some systems send it stray "AT" strings."""
import re
import sys
from pathlib import Path

src = Path(__file__).resolve().parents[1] / "firmware" / "console.inc"
lines = src.read_text().splitlines()
depth_debug = 0          # how many enclosing #if FM1_DEBUG blocks
stack = []
bad = []
for n, line in enumerate(lines, 1):
    t = line.strip()
    if t.startswith("#if"):
        stack.append(t.startswith("#if FM1_DEBUG"))
    elif t.startswith("#endif"):
        stack.pop()
    elif t.startswith("#else"):
        stack[-1] = False
    in_debug = any(stack)
    # a command letter being compared or switched on, outside the debug blocks
    m = re.search(r"c == '(.)'|case '(.)':|c >= '(.)'", line)
    if m and not in_debug:
        letter = next(g for g in m.groups() if g)
        if letter not in "pch":
            bad.append((n, letter, t))
assert not stack, "unbalanced #if in console.inc"
if bad:
    for n, letter, t in bad:
        print(f"console.inc:{n}: command '{letter}' is outside #if FM1_DEBUG: {t}")
    sys.exit(1)
print("console gate: ok")
