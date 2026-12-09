#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# ldr_head, crc16 and ldr_wrap are from github.com/charlesvestal/fm1-base tools/build.py (MPL-2.0),
# Copyright (C) 2026 Charles Vestal and Leo Kuroshita. The rest is this project's.
"""Build the app and the BSP's update loader with JieLi's compiler (in Docker) and package them.

    tools/build.py [APP_C] [--ota FILE] [--product FM-1_NNN]
    -> build/<name>/app.bin, build/loader/ota.bin, build/<name>.fwsc
"""
import argparse
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BSP = ROOT / "bsp"
OUT = ROOT / "build"
sys.path.insert(0, str(ROOT / "tools"))
import lz4blk  # noqa: E402

TOOLCHAIN = Path(os.environ.get("JIELI_TOOLCHAIN", Path.home() / ".jieli" / "toolchain"))
SDK = Path(os.environ.get("AC79_SDK", Path.home() / ".jieli" / "ac79-sdk"))
APP_XIP = 0x02000120                # app.bin offset 0 in the XIP map; the SPL jumps here
APP_SLOT = 0x8DFBC
LOADER_LOAD = 0x01C0A800
LOADER_NAME = b"usb_hid_ota.bin"    # the file name the SPL looks for
PRODUCT = "FM-1_70090"                 # an own number, free on The Firmware Hub; it stays through the versions
VERSION = "0.10.0"
# the installer finds the unit by its port name (bsp/tools/fm1_install.py PORT_RE): the name must match it
USB_PRODUCT = "Balsas Groovebox FM-1"           # must match the installer's port pattern (fm-1)
CFLAGS = ["-Os", "-ffunction-sections", "-fno-builtin", "-Wall", "-Wno-unused-function"]
FPU = ["-mcpu=r3", "-mfprev1", "-ffp-contract=off"]      # the single-precision FPU; the app only


def crc16(d, c=0):
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if c & 0x8000 else c << 1
        c &= 0xFFFF
    return c


def ldr_head(dcrc, a, b, attr, name):
    body = struct.pack("<HIIBBH16s", dcrc, a, b, attr, 0, 0, name)
    return struct.pack("<H", crc16(body)) + body


def ldr_wrap(image: bytes) -> bytes:
    """ota.bin = outer JLFS head (32 B) + inner head (32 B, load address) +
    blocks [clen u32][dlen u32][LZ4 block], dlen 4096 except the last"""
    blocks = bytearray()
    for i in range(0, len(image), 4096):
        raw = image[i:i + 4096]
        c = lz4blk.compress(raw)
        if len(c) > 4096 or lz4blk.decompress(c) != raw:
            raise SystemExit(f"loader: block {i // 4096} does not compress below 4096 B")
        blocks += struct.pack("<II", len(c), len(raw)) + c
    inner = ldr_head(crc16(image), len(image), LOADER_LOAD, 0, LOADER_NAME)
    body = inner + bytes(blocks)
    return ldr_head(crc16(body), 0x20, len(body), 0x41, LOADER_NAME) + body


KITS_FLOOR = 0x02030000             # built-in kits never start below this
CODE_SPARE = 100 * 1024             # flash kept free for code between the program and the kits


def kits_address(nbytes: int) -> int:
    """the kits end at the end of the app slot, on a sector boundary: a code change does not move them, so the
    update skips their sectors"""
    addr = (APP_XIP + APP_SLOT - nbytes) & ~0xFFF
    if addr < KITS_FLOOR:
        raise SystemExit(f"build: {nbytes} bytes of kits do not fit")
    return addr


def place_kits(img: bytes, kits: bytes) -> bytes:
    if len(kits) <= 8:              # an empty list
        return img
    off = kits_address(len(kits)) - APP_XIP
    if len(img) > off - CODE_SPARE:
        raise SystemExit(f"build: the program ({len(img)} B) leaves less than {CODE_SPARE} B before the kits")
    out = img + b"\xff" * (off - len(img)) + kits
    return out + b"\xff" * (-len(out) % 4)


def tc(tool, *args):
    """a JieLi tool in a container with no network; paths are relative to the project root"""
    args = [str(a.relative_to(ROOT)) if isinstance(a, Path) else a for a in args]
    cmd = ["docker", "run", "--rm", "--platform", "linux/amd64", "--network", "none",
           "-v", f"{ROOT}:/w", "-v", f"{TOOLCHAIN}/:/opt/jieli:ro", "-w", "/w", "debian:bookworm-slim",
           f"/opt/jieli/{tool}", *args]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit(f"build: {tool} failed")
    if r.stderr.strip():
        sys.stderr.write(r.stderr)
    return r.stdout


def cc(*args):
    return tc("pi32v2/bin/clang", "-target", "pi32v2", *args)


def symbols(elf):
    out = {}
    for line in tc("common/bin/objdump", "-t", elf).splitlines():
        p = line.split()
        if len(p) >= 2 and re.fullmatch(r"[0-9a-f]+", p[0]):
            out[p[-1]] = int(p[0], 16)
    return out


def section(elf, name, dest):
    dest.unlink(missing_ok=True)
    tc("common/bin/objcopy", "-O", "binary", "-j", name, elf, dest)
    return dest.read_bytes() if dest.exists() else b""


def includes():
    return [f"-I{p}" for p in ("firmware", "bsp/chip", "bsp/boards/fm1")]


ENGINE = ["engine/gb.cpp", "engine/parts.cpp", "engine/drums.cpp", "engine/fx.cpp", "balsas/core/src/vf/shapes.cpp", "balsas/core/src/vf/osc.cpp",
          "balsas/core/src/vf/bytebeat.cpp", "balsas/core/src/vf/wavetable.cpp"]
CXXFLAGS = ["-O2", "-ffunction-sections", "-std=c++1z", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
            "-fno-threadsafe-statics", "-Wall"]
LIBM = "/opt/jieli/pi32v2/lib/r3/libm.a"      # built for the FPU's core


def make_wavebank():
    """build/wavebank.inc, with the Mac's compiler, from Balsas's own code (engine/gb.cpp includes it)"""
    OUT.mkdir(parents=True, exist_ok=True)
    tool = OUT / "make_wavebank"
    subprocess.run(["c++", "-std=c++17", "-O2", "-ffp-contract=off", "-Ibalsas/core/src", "-o", str(tool),
                    "tools/make_wavebank.cpp", "balsas/core/src/vf/wavetable.cpp"], cwd=ROOT, check=True)
    (OUT / "wavebank.inc").write_bytes(subprocess.run([str(tool)], check=True, capture_output=True).stdout)


def build_engine(out: Path):
    """the sound engine (C++), and the math library it needs"""
    make_wavebank()
    objs = []
    for unit in ENGINE:
        obj = out / (Path(unit).stem + ".o")
        tc("pi32v2/bin/clang++", "-target", "pi32v2", *CXXFLAGS, *FPU, "-Iengine/shim", "-Iengine",
           "-Ibalsas/core/src", "-Ibuild", "-I/opt/jieli/pi32v2/include", "-c", ROOT / unit, "-o", obj)
        objs.append(obj)
    return objs + [LIBM]


def build_loader():
    out = OUT / "loader"
    out.mkdir(parents=True, exist_ok=True)
    cc("-c", BSP / "loader" / "crt0_ldr.S", "-o", out / "crt0_ldr.o")
    cc(*CFLAGS, *includes(), "-DLDR_SLOT_SWITCH=1", "-c", BSP / "loader" / "loader.c", "-o", out / "loader.o")
    elf = out / "loader.elf"
    tc("pi32v2/bin/ld", "--gc-sections", "-e", "_start", "-T", BSP / "loader" / "loader.ld",
       out / "crt0_ldr.o", out / "loader.o", "-o", elf)
    for line in tc("common/bin/objdump", "-h", elf).splitlines():   # it rewrites the flash: nothing in XIP
        p = line.split()
        if len(p) > 4 and p[1].startswith(".") and int(p[3], 16) >= 0x02000000 and int(p[2], 16):
            raise SystemExit(f"loader: section {p[1]} at {p[3]} is outside RAM")
    image = section(elf, ".text", out / "loader.bin")
    if not image or len(image) > 0x14000:
        raise SystemExit("loader: image empty or too big")
    (out / "ota.bin").write_bytes(ldr_wrap(image))
    return out / "ota.bin"


def ram_calls(disassembly: str, lo: int, hi: int) -> bool:
    """Does code that runs from RAM call anywhere? It runs while the flash is off. The second core's idle loop
    [lo, hi) is exempt: it calls its job, which is in the flash, and the flash is never off under a job."""
    for line in disassembly.splitlines():
        at = re.match(r"\s*([0-9a-f]+):", line)
        if at and lo <= int(at[1], 16) < hi:
            continue
        if re.search(r"\bcall\b", line):
            return True
    return False


def build_app(source: Path, defines, engine=False, kits=b""):
    out = OUT / source.stem
    out.mkdir(parents=True, exist_ok=True)
    ld = source.parent / "app.ld"
    objs = []
    inc = includes() + (["-Iengine"] if engine else [])
    asms, cores = ["crt0.S", "fm1_vec.S", "fm1_isr.S"], []
    if engine:                                        # the instrument: the second core renders half the voices
        asms.append("fm1_cpu1.S")
        cores = ["-DFM1_CPU1=1", "-DFM1_CPU1_FALLBACK=1"]
        defines = [*defines, *cores]
    for asm in asms:
        obj = out / (asm[:-2] + ".o")
        cc(*cores, "-c", BSP / "chip" / asm, "-o", obj)
        objs.append(obj)
    obj = out / "app.o"
    cc(*CFLAGS, *FPU, *inc, *defines, "-c", source, "-o", obj)
    elf = out / "app.elf"
    libs = build_engine(out) if engine else []
    tc("pi32v2/bin/ld", "--gc-sections", "-e", "_start", "-T", ld, *objs, obj, *libs, "-o", elf)

    (out / "app.sym").write_text(tc("common/bin/objdump", "-t", elf))
    (out / "app.sections").write_text(tc("common/bin/objdump", "-h", elf))
    if re.search(r"\.(init_array|ctors)", (out / "app.sections").read_text()):
        raise SystemExit("build: static constructors in the image; nothing runs them")
    syms = symbols(elf)
    if syms.get("_start") != APP_XIP:
        raise SystemExit(f"build: _start is not at {APP_XIP:#x}")
    soft = sorted(s for s in syms if re.fullmatch(r"__(add|sub|mul|div|neg|pow)[sd]f\d?|__fix(uns)?[sd]f[sd]i|__float(un)?[sd]i[sd]f|__(eq|ne|lt|le|gt|ge|unord|extend|trunc)[sd]f\w*|__\w+df\d?", s))
    if soft:
        raise SystemExit(f"build: software float or double routines linked: {soft[:4]}")
    ram_code = tc("common/bin/objdump", "-d", "-mcpu=r3", "-j", ".ram_text", elf)
    if ram_calls(ram_code, syms.get("_c1_start", 0), syms.get("_c1_end", 0)):
        raise SystemExit("build: a call in .ram_text")

    img = bytearray(section(elf, ".text", out / "text.bin"))
    parts = [(syms["_rt_load"], section(elf, ".ram_text", out / "ramtext.bin")),
             (syms["_data_load"], section(elf, ".data", out / "data.bin"))]
    for load, blob in sorted(parts):
        if blob:
            if load - APP_XIP < len(img):
                raise SystemExit("build: sections overlap")
            img += b"\xff" * (load - APP_XIP - len(img)) + blob
    img += b"\xff" * (-len(img) % 4)
    if bytes(img[:4]) != bytes.fromhex("04818000"):
        raise SystemExit(f"build: image starts with {img[:4].hex()}, not the entry stub")
    if len(img) > APP_SLOT:
        raise SystemExit(f"build: image {len(img)} B exceeds the app slot")
    program = len(img)
    img = place_kits(bytes(img), kits)
    if len(img) > APP_SLOT:
        raise SystemExit(f"build: image {len(img)} B exceeds the app slot")
    (out / "program.size").write_text(str(program))
    (out / "app.bin").write_bytes(img)
    return out / "app.bin"


def check_names(product: str, usb_product: str):
    """a wrong identity or name would leave a unit the installer cannot update"""
    sys.path.insert(0, str(BSP / "tools"))
    import fm1_install
    if not re.fullmatch(r"FM-1_\d{1,16}", product):
        raise SystemExit(f"build: identity {product!r} is not FM-1_<digits>")
    if not fm1_install.PORT_RE.search(usb_product) or len(usb_product) > 31:
        raise SystemExit(f"build: the installer would not find a unit named {usb_product!r}")


def package(app: Path, ota: Path, dest: Path, product: str):
    env = dict(os.environ, AC79_SDK=str(SDK))
    subprocess.run([sys.executable, str(BSP / "tools" / "fm1pkg.py"), str(app), str(ota), str(dest),
                    "--product", product], check=True, env=env)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source", nargs="?", default="firmware/main.c")
    ap.add_argument("--ota", type=Path, help="package this loader instead of building the BSP's")
    ap.add_argument("--product", default=PRODUCT)
    ap.add_argument("--version", default=VERSION, help="the release's version, shown on the start screen and in the status line")
    ap.add_argument("--public", action="store_true", help="the public package: the built-in kit is the one made by tools/synth_kit.py, no samples of anyone else")
    ap.add_argument("--debug", action="store_true", help="a developer build: the console answers its test commands too")
    a = ap.parse_args()
    source = (ROOT / a.source).resolve()
    if not source.exists():
        raise SystemExit(f"build: {a.source} is missing")
    defines = []
    if source.parent == ROOT / "firmware":
        check_names(a.product, USB_PRODUCT)
        defines = [f"-DFM1_DEBUG={1 if a.debug else 0}", f'-DFM1_VERSION="{a.version}"', f'-DFELUCCA_ID="{a.product}"', f'-DFELUCCA_USB_PRODUCT="{USB_PRODUCT}"',
                   '-DFELUCCA_USB_MANUFACTURER="jordanaftermidnight"']
    kits = b""
    if source.parent == ROOT / "firmware":
        import make_kits
        OUT.mkdir(parents=True, exist_ok=True)
        if a.public:                                  # nothing of anyone else: the kit is made by code
            import synth_kit
            synth_kit.write_all(OUT / "synth_samples")
            kits = make_kits.build(ROOT / "tools" / "kits.public.json", OUT / "synth_samples")
        else:
            if not (ROOT / "tools" / "kits.json").is_file():
                sys.exit("build: tools/kits.json (your own kits list, never published) is missing: use --public, or copy tools/kits.example.json")
            kits = make_kits.build(ROOT / "tools" / "kits.json", ROOT / "samples")
        (OUT / "kits.bin").write_bytes(kits)
        n = len(kits) if len(kits) > 8 else 0
        defines += [f"-DKITS_ADDR={kits_address(len(kits)) if n else 0:#x}u", f"-DKITS_BYTES={n}u"]
    ota = a.ota.resolve() if a.ota else build_loader()
    app = build_app(source, defines, engine=source.parent == ROOT / "firmware", kits=kits)
    dest = OUT / f"{source.stem}.fwsc"
    package(app, ota, dest, a.product)
    program = (app.parent / "program.size").read_text()
    print(f"program {program} B, image {app.stat().st_size} B, loader {ota.stat().st_size} B -> {dest.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
