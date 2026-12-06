#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Install a package over USB-MIDI. Asks before writing. Usage: tools/flash.sh PACKAGE.fwsc
[ -f "$1" ] || { echo "usage: tools/flash.sh PACKAGE.fwsc"; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
exec caffeinate -i "$ROOT/venv/bin/python" "$ROOT/bsp/tools/fm1_install.py" "$1"
