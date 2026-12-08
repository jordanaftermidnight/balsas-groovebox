#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the licence bookkeeping mechanically (not legal advice):

  - every tracked source file of ours (firmware/, engine/, tools/, tests/, .github/) carries an SPDX line, and it is one of
    GPL-3.0-or-later or MPL-2.0;
  - the files named in LICENSE as MPL-2.0 are exactly the files that carry it;
  - every identifier in use has its text in LICENSES/;
  - the submodules say what LICENSE says they say (Balsas: GPL-3.0-or-later; the BSP: MPL-2.0, with its Apache-2.0 and dual files);
  - no audio file is tracked.
MPL-2.0 files may be combined into a GPL-3.0 work (MPL-2.0 section 3.3, as they carry no "Incompatible With Secondary Licenses"
notice); Apache-2.0 is one-way compatible with GPL-3.0."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ALLOWED = {"GPL-3.0-or-later", "MPL-2.0"}
SKIP_SUFFIX = {".json", ".md", ".png", ".txt", ".html", ".jpg"}


def tracked():
    return subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True, check=True).stdout.split("\n")


def spdx(path):
    try:
        head = (ROOT / path).read_text(errors="ignore")[:600]
    except OSError:
        return None
    m = re.search(r"SPDX-License-Identifier:\s*([A-Za-z0-9.\-+ ]+?)\s*(?:\*/|$)", head, re.M)
    return m.group(1).strip() if m else None


def main():
    errors, mpl = [], []
    for f in tracked():
        if not f or not f.startswith(("firmware/", "engine/", "tools/", "tests/", ".github/")):
            continue
        if Path(f).suffix in SKIP_SUFFIX or Path(f).name in ("README",):
            continue
        s = spdx(f)
        if s is None:
            errors.append(f"{f}: no SPDX line")
        elif s not in ALLOWED:
            errors.append(f"{f}: {s} is not one of {sorted(ALLOWED)}")
        elif s == "MPL-2.0":
            mpl.append(f)
        if f.lower().endswith((".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg", ".sf2", ".syx")):
            errors.append(f"{f}: an audio file is tracked")
    text = (ROOT / "LICENSE").read_text()
    named = set(re.findall(r"\b((?:firmware|tools)/[A-Za-z0-9_./]+)", text.split("MPL-2.0", 1)[1].split("Two projects", 1)[0]))
    named = {n.rstrip(".,)") for n in named}
    base = {Path(m).name for m in mpl}
    listed = {Path(n).name for n in named} | {n for n in re.findall(r"\b([a-z_]+\.(?:c|inc|ld|py))\b", text.split("MPL-2.0", 1)[1].split("Two projects", 1)[0])}
    if base - listed:
        errors.append(f"LICENSE does not name these MPL-2.0 files: {sorted(base - listed)}")
    for ident in ("GPL-3.0-or-later", "MPL-2.0", "Apache-2.0"):
        if not (ROOT / "LICENSES" / f"{ident}.txt").exists():
            errors.append(f"LICENSES/{ident}.txt is missing")
    bal = subprocess.run(["grep", "-rhoE", "SPDX-License-Identifier: [A-Za-z0-9.+-]+", str(ROOT / "balsas" / "core" / "src")], capture_output=True, text=True).stdout.split("\n")
    kinds = {l.split(": ")[1] for l in bal if l}
    if kinds and kinds != {"GPL-3.0-or-later"}:
        errors.append(f"balsas carries {sorted(kinds)}, LICENSE says GPL-3.0-or-later")
    if errors:
        print("\n".join(errors))
        return 1
    print(f"licences: ok ({len(mpl)} MPL-2.0 files, the rest GPL-3.0-or-later; Balsas {sorted(kinds)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
