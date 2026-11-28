#!/usr/bin/env bash
# Builds the Windows (EXE + MSI) and macOS (DMG) packages from Linux.
# Needs: mingw-w64, nsis, wixl, genisoimage, llvm-lipo, `pip install ziglang`.
# SDL_MINGW = extracted SDL2-devel-2.30.9-mingw folder (the SDL2-2.30.9 directory)
# SDL_FRAMEWORK_DIR = folder containing SDL2.framework (from SDL2-2.30.9.dmg)
set -euo pipefail
: "${SDL_MINGW:?}" "${SDL_FRAMEWORK_DIR:?}"
ROOT=$(cd "$(dirname "$0")/.." && pwd); cd "$ROOT"
OUT="$ROOT/dist"; WORK=$(mktemp -d); STAGE="$WORK/win"; APP="$WORK/dmg/Future Racer.app"
LIPO=${LIPO:-$(command -v llvm-lipo || command -v llvm-lipo-18)}
mkdir -p "$OUT" "$STAGE" "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Frameworks"

# ---- Windows
S="$SDL_MINGW/x86_64-w64-mingw32"
x86_64-w64-mingw32-windres packaging/windows/icon.rc "$WORK/icon.o"
x86_64-w64-mingw32-gcc -O2 -Wall src/game.c src/soft.c src/main_pc.c "$WORK/icon.o" -I"$S/include/SDL2" \
  -Dmain=SDL_main -o "$STAGE/FutureRacer.exe" -static -mwindows -L"$S/lib" -lmingw32 -lSDL2main -lSDL2 \
  -lm -ldinput8 -ldxguid -ldxerr8 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 \
  -lsetupapi -lversion -luuid -s
sed 's/$/\r/' docs/MANUAL.md > "$STAGE/README.txt"
cp packaging/THIRD-PARTY.txt "$STAGE/"
cp "$STAGE/FutureRacer.exe" "$OUT/FutureRacer-1.0.0-Portable.exe"
makensis -V2 -DROOT="$ROOT" -DSTAGE="$STAGE" -DOUT="$OUT" packaging/windows/installer.nsi
wixl -a x64 -D STAGE="$STAGE" -o "$OUT/FutureRacer-1.0.0.msi" packaging/windows/installer.wxs

# ---- macOS (universal: Intel + Apple Silicon)
for arch in x86_64 aarch64; do
  python3 -m ziglang cc -target $arch-macos.11.0 -O2 src/game.c src/soft.c src/main_pc.c \
    -I"$SDL_FRAMEWORK_DIR/SDL2.framework/Headers" -F"$SDL_FRAMEWORK_DIR" -framework SDL2 \
    -Wl,-rpath,@executable_path/../Frameworks -o "$WORK/fr-$arch"
done
"$LIPO" -create "$WORK/fr-x86_64" "$WORK/fr-aarch64" -output "$APP/Contents/MacOS/FutureRacer"
chmod 755 "$APP/Contents/MacOS/FutureRacer"
cp -a "$SDL_FRAMEWORK_DIR/SDL2.framework" "$APP/Contents/Frameworks/"
cp packaging/macos/Info.plist "$APP/Contents/"
cp assets/icon.icns "$APP/Contents/Resources/"
cp docs/MANUAL.md "$WORK/dmg/README.txt"
cp packaging/THIRD-PARTY.txt "$WORK/dmg/"
ln -s /Applications "$WORK/dmg/Applications"
genisoimage -quiet -V "Future Racer" -D -R -o "$OUT/FutureRacer-1.0.0.dmg" "$WORK/dmg"
(cd "$OUT" && sha256sum FutureRacer-* > SHA256SUMS.txt)
ls -l "$OUT"
