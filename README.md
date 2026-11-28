# Future Racer

A retro, pixelated, low-poly futuristic 3D racing game written in C. One game core
(integer math, 320x240) with a desktop layer (SDL2) and a PlayStation layer (PSn00bSDK).

![Screenshots](docs/screenshots.png)

**[Player's manual: installation and controls](docs/MANUAL.md)**

## Downloads (`dist/`)

| Platform | File |
|---|---|
| Windows setup | `FutureRacer-1.0.0-Setup.exe` |
| Windows MSI | `FutureRacer-1.0.0.msi` |
| Windows portable | `FutureRacer-1.0.0-Portable.exe` |
| macOS 11+ (Intel and Apple Silicon) | `FutureRacer-1.0.0.dmg` |
| PlayStation CHD | not built yet, see [psx/README.md](psx/README.md) |

Test status: the game core was run headless on Linux. The Windows and macOS packages
were cross-compiled and have not yet been run on real Windows or macOS.

## Build

Windows and macOS packages (from Linux): see the header of `tools/build.sh`.

Run from source on Linux:

```sh
gcc -O2 src/game.c src/main_pc.c $(sdl2-config --cflags --libs) -o future-racer && ./future-racer
```

Automated race test: `gcc -O2 tools/simtest.c -Isrc -o simtest && ./simtest`
