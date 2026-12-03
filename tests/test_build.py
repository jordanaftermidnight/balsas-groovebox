#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Package tests. Run after building: tools/build.py bsp/examples/hwtest/hwtest.c --product FM-1_1200"""
import re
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


def test_our_package_is_updatable():
    app = (ROOT / "build" / "main" / "app.bin").read_bytes()
    packages = [ROOT / "build" / "main.fwsc", ROOT / "build" / "main-knownloader.fwsc"]
    for path in packages:
        product, _ = fm1_install.load_package(path, False)     # raises without the update-loader marker
        assert product == "FM-1_701", product
    assert b"FM-1_701" in app
    # the installer and the Mac find the unit by its port name: without a match it could not be updated
    assert fm1_install.PORT_RE.search(build.USB_PRODUCT)
    assert build.USB_PRODUCT.encode() in app


def test_names_that_would_block_updates_are_refused():
    build.check_names("FM-1_701", build.USB_PRODUCT)
    for product, name in [("GB_701", build.USB_PRODUCT), ("FM-1_", build.USB_PRODUCT),
                          ("FM-1_701", "Groovebox"), ("FM-1_701", "FM-1 " + "x" * 32)]:
        try:
            build.check_names(product, name)
        except SystemExit:
            continue
        raise AssertionError(f"accepted {product!r} / {name!r}")


def test_engine_is_linked_for_the_fpu():
    names = [line.split()[-1] for line in (ROOT / "build" / "main" / "app.sym").read_text().splitlines() if line.split()]
    assert "gb_render" in names
    soft = [n for n in names if re.fullmatch(r"__(add|sub|mul|div|neg|pow)[sd]f\d?|__fix(uns)?[sd]f[sd]i|__float(un)?[sd]i[sd]f|__(eq|ne|lt|le|gt|ge|unord|extend|trunc)[sd]f\w*|__\w+df\d?", n)]
    assert not soft, soft                                   # soft float or double: the FPU is not being used
    sections = (ROOT / "build" / "main" / "app.sections").read_text()
    assert ".init_array" not in sections and ".ctors" not in sections


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_"):
            fn()
            print("ok", name)
