# Mega Man Xtreme 2 — Adaptive widescreen experiment

## Shared desktop source build

Windows and Linux desktop builds use the pinned gbcllr source in
[`games.json`](games.json), the shared GB/GBC launcher and native mod packages.
Fresh profiles use adaptive Fit to screen; explicit saved choices are preserved.
The original cartridge and native saves are retained.

Initialize the pinned engine and dependencies with `git submodule update --init --recursive`, then use
CMake 3.24+, Ninja, Python 3.11+, GNU-extension GCC/Clang, SDL2 and OpenGL:

```sh
cmake -S . -B build-xtreme2 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DGBCLLR_ROOT="/path/to/gbcllr" \
  -DGAME=xtreme2 -DGBCLLR_ROM="/path/to/owned/game.gbc"
cmake --build build-xtreme2 --parallel 1
```

The native HLE build initializes the hardware directly and requires no boot ROM.
Run the generated `Play.cmd` or `Play.sh` beside the runtime. Source defaults
select frame-picture and operation audio services, native waits and elapsed
CGB timers. Connected-play UI is included; general network qualification is
separate. ROMs, boot ROMs, generated code, binaries and player saves are not
stored in this repository.
