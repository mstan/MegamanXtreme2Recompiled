# Mega Man Xtreme 2

This repository contains the title metadata and cover art for the shared
[gbcllr](https://github.com/mstan/gbcllr) application. The engine supplies the
launcher, input settings, native mods and cartridge recompilation.

The supported input is the original US cartridge listed in
[games.json](games.json). It stays unchanged on disk. The shared Mods page
provides Widescreen (Fit to screen by default), optional quick weapon switching,
smooth gameplay and X + Zero co-op. Existing gbcllr saves and explicit saved
choices remain in the same per-cartridge profile. Save states belong to the
build that created them. No boot ROM is required for native startup.

There is no release of this shared-app version yet. Earlier release archives
predate this migration.

## Build from source

Initialize the pinned engine and its dependencies:

```sh
git submodule update --init --recursive
```

Use Python 3.11+, CMake 3.24+, Ninja, SDL2, OpenGL and a compiler with GNU C
extensions. Windows development uses MinGW-w64. The engine owns the build and
packaging commands:

```sh
python gbcllr/tools/package_game.py --manifest games.json \
  --rom xtreme2=/path/to/original/xtreme2.gbc \
  --build-dir build-xtreme2 --output preview --review --jobs 3
```

This stages a quick development app under `preview/mega-man-xtreme-2-review`.
Open `gbcllr-run.exe` on Windows or `gbcllr-run` on Linux, select the original
cartridge and choose Play. Cartridge images, generated source, binaries,
player saves and personal settings are not committed here.
