#!/usr/bin/env bash
# Builds dist/FutureRacer-1.0.0.sfc. Needs: cc65 (ca65/ld65), python3 with Pillow.
set -euo pipefail
cd "$(dirname "$0")"
python3 gen_assets.py
W=$(mktemp -d)
ca65 -o "$W/main.o" main.s
mkdir -p ../dist
ld65 -C lorom.cfg -o ../dist/FutureRacer-1.0.0.sfc "$W/main.o"
python3 - <<'PY'
p = "../dist/FutureRacer-1.0.0.sfc"
d = bytearray(open(p, "rb").read())
d[0x7FDC:0x7FE0] = b"\xff\xff\x00\x00"
s = sum(d) & 0xFFFF
d[0x7FDC:0x7FDE] = (s ^ 0xFFFF).to_bytes(2, "little")
d[0x7FDE:0x7FE0] = s.to_bytes(2, "little")
open(p, "wb").write(d)
PY
ls -l ../dist/FutureRacer-1.0.0.sfc
