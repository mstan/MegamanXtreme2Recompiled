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

On first Play with no current save, the app automatically looks for the earlier
release's `Megaman_Xtreme_2.sav` (then the cartridge header title plus `.sav`)
beside the selected cartridge, beside this app, in this app's immediate sibling
folders, then in the cartridge folder's immediate sibling folders.
The original is kept and existing progress is never replaced. An old save is
copied in once; clearing the save afterwards starts fresh, and the launcher's
save Import can bring a file in again. Controls from
the earlier release start fresh; set your preferred bindings in Settings.
Existing gbcllr controls and progress are kept.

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
Open the built app, select the original cartridge and choose Play. Cartridge
images, generated source, binaries, player saves and personal settings are not
committed here.
