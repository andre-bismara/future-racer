# Future Racer

A retro, pixelated, low-poly futuristic 3D racing game written in C. One game core
(integer math, 320x240) with desktop (SDL2), Android and PlayStation (PSn00bSDK) layers.

![Screenshots](docs/screenshots.png)

**[Player's manual: installation and controls](docs/MANUAL.md)**

## ⬇️ Download (version 1.0.0)

| Platform | File |
|---|---|
| Windows setup | [FutureRacer-1.0.0-Setup.exe](dist/FutureRacer-1.0.0-Setup.exe?raw=true) |
| Windows MSI | [FutureRacer-1.0.0.msi](dist/FutureRacer-1.0.0.msi?raw=true) |
| Windows portable | [FutureRacer-1.0.0-Portable.exe](dist/FutureRacer-1.0.0-Portable.exe?raw=true) |
| macOS 11+ (Intel and Apple Silicon) | [FutureRacer-1.0.0.dmg](dist/FutureRacer-1.0.0.dmg?raw=true) |
| Android 7.0+ (64-bit) | [FutureRacer-1.0.0.apk](dist/FutureRacer-1.0.0.apk?raw=true) |
| PlayStation (emulator) | [FutureRacer-1.0.0.chd](dist/FutureRacer-1.0.0.chd?raw=true) |
| Super Nintendo (emulator) | [FutureRacer-1.0.0.sfc](dist/FutureRacer-1.0.0.sfc?raw=true) (Mode 7 edition) |
| Mega Drive / Genesis (emulator) | [FutureRacer-1.0.0.md](dist/FutureRacer-1.0.0.md?raw=true) (game ROM) |

Click a file name to download it. Checksums: [SHA256SUMS.txt](dist/SHA256SUMS.txt).

Test status: the game core was run headless on Linux, and the Android native layer was exercised on a
desktop Java VM. The Mega Drive ROM completed races on all three tracks in Genesis Plus GX.
The SNES ROM completed races on all three
tracks in the Snes9x core with scripted input.
**The Windows, macOS, Android and PlayStation packages have not yet been run on their
target systems or a working emulator.**

## Build

Windows and macOS packages (from Linux): see the header of `tools/build.sh`.

Run from source on Linux:

```sh
gcc -O2 src/game.c src/soft.c src/main_pc.c $(sdl2-config --cflags --libs) -o future-racer && ./future-racer
```

Automated race test: `gcc -O2 tools/simtest.c -Isrc -o simtest && ./simtest`

Android APK: see the header of `android/build.sh`. PlayStation: see [psx/README.md](psx/README.md).

SNES: `snes/build.sh` (65816 assembly, cc65).

Mega Drive: `megadrive/build.sh` (C and 68000 startup code, gcc-m68k-linux-gnu).
