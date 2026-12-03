#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Package tests. Run after building: tools/build.py bsp/examples/hwtest/hwtest.c --product FM-1_1200"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "bsp" / "tools")]
import build  # noqa: E402
import fm1_install  # noqa: E402

REF = ROOT / "felucca" / "build" / "loader"          # the loader built and installed on this unit


def test_wrap_matches_known_good():
    assert build.ldr_wrap((REF / "loader.bin").read_bytes()) == (REF / "ota.bin").read_bytes()


def test_package():
    product, _ = fm1_install.load_package(ROOT / "build" / "hwtest.fwsc", False)
    assert product == "FM-1_1200", product  # fm1pkg keeps all four digits
    assert (ROOT / "build" / "hwtest" / "app.bin").read_bytes()[:4] == bytes.fromhex("04818000")


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_"):
            fn()
            print("ok", name)
