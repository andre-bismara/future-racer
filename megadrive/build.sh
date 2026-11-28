#!/usr/bin/env bash
# Builds dist/FutureRacer-1.0.0.md. Needs: gcc-m68k-linux-gnu, python3 with Pillow.
set -euo pipefail
cd "$(dirname "$0")"
python3 gen_assets.py
W=$(mktemp -d)
CC=m68k-linux-gnu-gcc
$CC -m68000 -mstrict-align -fno-store-merging -O2 -Wall -ffreestanding -fno-pic -fno-plt -fomit-frame-pointer -fno-tree-loop-distribute-patterns \
  -nostdlib -static -Wl,--build-id=none -Wa,--noexecstack -T md.ld boot.s main.c -o "$W/fr.elf"
mkdir -p ../dist
m68k-linux-gnu-objcopy -O binary "$W/fr.elf" ../dist/FutureRacer-1.0.0.md
python3 - <<'PY'
p = "../dist/FutureRacer-1.0.0.md"
d = bytearray(open(p, "rb").read())
d += b"\0" * ((-len(d)) % 131072)
d[0x1A4:0x1A8] = (len(d) - 1).to_bytes(4, "big")
s = sum(int.from_bytes(d[i:i+2], "big") for i in range(0x200, len(d), 2)) & 0xFFFF
d[0x18E:0x190] = s.to_bytes(2, "big")
open(p, "wb").write(d)
PY
ls -l ../dist/FutureRacer-1.0.0.md
