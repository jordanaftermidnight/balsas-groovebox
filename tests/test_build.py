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

REF = ROOT / "felucca" / "build" / "loader"          # the loader built and installed on this unit (not in the repository)
if not REF.exists():
    print("test_build: skipped: the reference loader (felucca/build/loader) is not here")
    sys.exit(0)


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


def test_second_core_is_linked():
    text = (ROOT / "build" / "main" / "app.sym").read_text()
    syms = {line.split()[-1]: int(line.split()[0], 16) for line in text.splitlines()
            if line.split() and re.fullmatch(r"[0-9a-f]{8}", line.split()[0])}
    assert "fm1_cpu1_entry" in syms and "fm1_cpu1_ustack" in syms
    assert syms["_c1_start"] < syms["_c1_end"]              # its idle loop runs from RAM


def test_the_effects_memory_lies_above_the_apps_ram():
    text = (ROOT / "build" / "main" / "app.sym").read_text()
    syms = {line.split()[-1]: int(line.split()[0], 16) for line in text.splitlines()
            if line.split() and re.fullmatch(r"[0-9a-f]{8}", line.split()[0])}
    need = 132304 * 2 + (11024 + 1563) * 4 + 2048 * 2          # engine/fx.h FX_MEM_BYTES
    assert 0x01C20000 <= syms["_pool_start"] < syms["_pool_end"] <= 0x01C74000    # up to the first stack guard
    assert syms["_pool_end"] - syms["_pool_start"] >= need
    assert syms["_bss_end"] <= 0x01C20000


def test_ram_calls_are_still_refused_outside_core_1():
    dis = "\n".join(["Disassembly of section .ram_text:",
                     " 1c00000:\t00 00 \tr0 = r1",
                     " 1c00bb8:\t01 02 \tcall r0",          # the second core's loop hands over to its job
                     " 1c00c34:\t03 04 \tr2 = r3"])
    assert not build.ram_calls(dis, 0x1c00bb8, 0x1c00c34)
    assert build.ram_calls(dis, 0, 0)                      # no exempt range: refused
    assert build.ram_calls(dis + "\n 1c00c36:\t05 06 \tcall 12 ", 0x1c00bb8, 0x1c00c34)
    assert build.ram_calls(" 1c00bb6:\t05 06 \tcall r4", 0x1c00bb8, 0x1c00c34)


def test_kits_sit_at_a_fixed_place_near_the_end_of_the_slot():
    end = build.APP_XIP + build.APP_SLOT
    kits = bytes(range(256)) * 900                          # 230 400 bytes
    addr = build.kits_address(len(kits))
    assert addr % 0x1000 == 0 and end - 0x1000 < addr + len(kits) <= end and addr == 0x02055000, hex(addr)
    for code_len in (1000, 38000, 38004, 90000):            # a code change does not move them
        img = build.place_kits(bytes(code_len), kits)
        assert img[addr - build.APP_XIP:][:len(kits)] == kits and len(img) <= build.APP_SLOT and len(img) % 4 == 0
        assert img[:code_len] == bytes(code_len) and img[code_len:addr - build.APP_XIP] == b"\xff" * (addr - build.APP_XIP - code_len)
    assert build.place_kits(bytes(100), b"") == bytes(100)  # no kits: nothing added
    for bad in ((bytes(addr - build.APP_XIP - 50 * 1024), kits),      # code too close: 100 KB must stay free
                (bytes(100), bytes(500 * 1024))):                     # kits too big
        try:
            build.place_kits(*bad)
        except SystemExit:
            continue
        raise AssertionError("accepted")


def test_the_image_holds_the_built_kits():
    kits = (ROOT / "build" / "kits.bin").read_bytes()
    app = (ROOT / "build" / "main" / "app.bin").read_bytes()
    assert kits[:4] == b"GBKS" and len(app) <= build.APP_SLOT
    if len(kits) > 8:
        off = build.kits_address(len(kits)) - build.APP_XIP
        assert app[off:off + len(kits)] == kits


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_"):
            fn()
            print("ok", name)
