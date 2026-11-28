# PlayStation build

The disc image compiles and the CHD passes `chdman verify`, but **gameplay has not been verified**:
the only emulator available at build time showed a black screen for both this game and the PSn00bSDK
example program.

Requirements: [PSn00bSDK 0.24](https://github.com/Lameguy64/PSn00bSDK/releases/tag/v0.24)
with its mipsel-none-elf GCC, CMake 3.21+, Ninja, and `chdman` (from MAME tools).

```sh
export PSN00BSDK_LIBS=<sdk>/lib/libpsn00b
export PATH=<sdk>/bin:<gcc>/bin:$PATH
cmake -S psx -B build-psx -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=$PSN00BSDK_LIBS/cmake/sdk.cmake \
  -DPSN00BSDK_TC=<gcc> -DPSN00BSDK_TARGET=mipsel-none-elf
cmake --build build-psx
chdman createcd -i build-psx/futureracer.cue -o FutureRacer.chd
```

The disc has no Sony license data, so use an emulator with fast boot enabled (for example DuckStation).
