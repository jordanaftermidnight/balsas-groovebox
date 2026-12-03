#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Wait for a key to be held on the unit, then read the load with 0..11 extra voices. -> results/LABEL.csv"""
import csv
import os
import re
import statistics
import sys
import time

sys.path.insert(0, os.path.dirname(__file__))
import device  # noqa: E402


def status():
    out = device.ask(b"p", 0.15)
    return {k: int(v) for k, v in re.findall(r"(load|worst_us|late|voices|bench)=(\d+)", out)}


def main(label, wait=180):
    t0 = time.time()
    while status().get("voices", 0) < 1:
        if time.time() - t0 > wait:
            raise SystemExit("measure: no key was held")
        time.sleep(0.3)
    rows = []
    try:
        for n in range(12):
            device.ask("0123456789ab"[n].encode(), 0.1)
            time.sleep(1.6)
            got = []
            for _ in range(6):
                got.append(status())
                time.sleep(0.1)
            last = got[-1]
            rows.append((n, last["voices"], last["bench"], statistics.median(g["load"] for g in got),
                         last["worst_us"], last["late"]))
            print("extra %2d  voices %2d (bench %2d)  load %s%%  worst %d us  late %d" % rows[-1], flush=True)
    finally:
        device.ask(b"0", 0.2)
    os.makedirs("results", exist_ok=True)
    with open(f"results/{label}.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow("extra voices bench load worst_us late".split())
        w.writerows(rows)


if __name__ == "__main__":
    main(sys.argv[1])
