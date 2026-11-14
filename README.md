# Mega Man Xtreme 2 — Adaptive widescreen experiment

## Shared desktop source build

Windows and Linux desktop builds use the pinned gbcllr source in
[`games.json`](games.json), the shared GB/GBC launcher and native mod packages.
Fresh profiles use adaptive Fit to screen; explicit saved choices are preserved.
The original cartridge and native saves are retained. The existing Android and
legacy source files remain available below.

Obtain gbcllr at `engine_revision`, initialize its pinned submodules, then use
CMake 3.24+, Ninja, Python 3.11+, GNU-extension GCC/Clang, SDL2 and OpenGL:

```sh
cmake -S . -B build-xtreme2 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DGBCLLR_ROOT="/path/to/gbcllr" \
  -DGAME=xtreme2 -DGBCLLR_ROM="/path/to/owned/game.gbc"
cmake --build build-xtreme2 --parallel 1
ctest --test-dir build-xtreme2 --output-on-failure --no-tests=error
```

Supply a matching CGB boot ROM in the launcher or with `GBCLLR_BOOT_ROM`.
Run the generated `Play.cmd` or `Play.sh` beside the runtime. Source defaults
select frame-picture and operation audio services, native waits and elapsed
CGB timers. Connected-play UI is included; general network qualification is
separate. ROMs, boot ROMs, generated code, binaries and player saves are not
stored in this repository.

Windows release ZIPs include runtime DLLs and launcher assets. Supply the
supported US ROM and original 2304-byte CGB BIOS; neither is distributed.
The Android ARM64 APK imports these files once through its setup screen and
prefills the shared launcher. Its Mods page selects widescreen. The **Touch
controls** toggle reveals an on-screen pad and Rewind; gamepads also work.
Android device gameplay validation was waived for this release.

Android source builds use [the shared host instructions](gb-recompiled/platform/android/README.md).

A static recompilation of **Mega Man Xtreme 2** (Game Boy Color) to native code,
built on the [`gb-recompiled`](https://github.com/mstan/gbrecompiled) engine
(SM83 machine code → C → native binary).

> **Current validation:** the adaptive build passes 6,500-frame strict routes at
> 16:9 and 32:9 with native CGB BIOS startup and zero interpreter execution.
> These routes cover gameplay, pause/resume, save restoration and rb-engine rewind;
> they do not establish coverage of every stage or a complete playthrough.

The default build now needs private `dmg_boot.bin` (256 bytes) and
`cgb_boot.bin` (2304 bytes) under `gb-recompiled/boot_roms/`, or an explicit
`GBRECOMP_BIOS_DIR` CMake path. Initialize nested dependencies with
`git submodule update --init --recursive gb-recompiled recomp-ui`.
Select the matching CGB BIOS in **Settings → System** before PLAY. Firmware is
verified against the native BIOS body and is not distributed with the game.
Hold **R** to rewind. New file states and rewind restore the adaptive camera,
actor captures and spawn edges together with guest state; old version-1 states
are incompatible. The transition-camera update uses adaptive extension version 2
and also rejects states from earlier adaptive builds. Battery saves are unaffected.
Widescreen room locks now re-center gradually while retaining the game's
scripted one-way progression.

This repo is intentionally **lean**: it holds only the things that *define* this
port — the recompiler config and the harvested seed list — plus the docs and tooling
to reproduce the build. The engine and the (regenerable) generated C are **not**
vendored here (see [Dependencies](#dependencies) and [What's in this repo](#whats-in-this-repo)).

---

## Historical coverage sweep

| Metric | Value |
|---|---|
| Native functions statically recompiled | **16,240** (`0x3F70`) |
| ROM-resident interpreter-fallback sites | **447 → 0 observed** after seed-harvest convergence |
| Remaining ROM misses | 0 in the current native and widescreen boot smoke tests |
| Dominant remaining fallback | **HRAM `0xFF87`** — the runtime-copied OAM-DMA-wait loop (~24.5k interpreter entries in an ~11s boot window) |
| Runtime health | Boots, loads battery RAM, runs main loop, no crash |
| Visual confirmation (title screen / gameplay frame) | ✅ live-play confirmed |

The headline result: a single pass of the harvest loop (below) collapsed the
ROM-code interpreter fallbacks from **447 distinct sites to 0 in the current
native and widescreen boot smoke tests**. What remains is **not** missing ROM
functions — it's the HRAM helper that lives in
RAM at runtime and is handled by a different mechanism (see [Remaining work](#remaining-work)).

---

## How it works (hybrid: native + interpreter fallback)

This is **not an emulator**. The `gb-recompiled` recompiler translates the ROM's
SM83 instructions to C ahead of time, and that C is compiled to a native executable.
`CALL`s become direct C function calls. Where the static analyzer found the code,
**it runs as native code**.

For any address the analyzer *didn't* turn into a function, the runtime falls back
to a **built-in SM83 interpreter** (`gb-recompiled/runtime/src/interpreter.c`) — a
universal safety net for uncompiled code. Every line in `interp_fallbacks.log` is one
such fallback. Two distinct causes:

1. **Functions the static finder missed.** MMX2 ships with no disassembly, so code
   discovery relies purely on heuristics + recursive descent and misses indirect /
   bank-switched / table-driven targets. **These are recoverable** — that's what the
   harvest loop does.
2. **Copied RAM code.** The game copies its DMA helper from ROM into HRAM.
   The current finder proves that copy and compiles its ROM source as a checked
   native RAM body, including the `0xFF87` resume point. Unrecognized or changed
   RAM images still enter the accounted interpreter. Historical hand-written
   shortcuts remain a developer RAM-HLE build choice; the default executes the
   checked native body or actual guest instructions.

---

## The Loop (how we push coverage further)

The key insight: **a runtime fallback log is a zero-false-positive seed source.**
Every ROM address that fell through to the interpreter *provably executed as an
opcode*, so feeding it back to the recompiler as an entry point can't violate the
engine's hard "zero false positives" rule — unlike speculative static scans. The
recompiler then recursive-descends from each seed, pulling in everything it calls.

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │  1. PLAY / RUN          run the native build; it logs every           │
  │                         interpreter fallback to interp_fallbacks.log  │
  │  2. HARVEST             gbrecomp --harvest interp_fallbacks.log        │
  │                           --manifest dispatch_misses.toml  →  folds    │
  │                         the ROM fallbacks into the seed manifest       │
  │  3. REGENERATE          gbrecomp --config megaman_xtreme2.toml         │
  │                         (auto-ingests sibling dispatch_misses.toml;    │
  │                          analyzer descends from each confirmed entry)  │
  │  4. REBUILD             cmake + ninja  →  new native exe               │
  │  5. RE-RUN & RE-HARVEST  repeat until ROM fallbacks converge to ~0     │
  └─────────────────────────────────────────────────────────────────────┘
```

Each pass compiles the previous pass's misses and surfaces a few *deeper* sites that
only became reachable once more code was native — so it converges rather than looping
forever. (Pass 1: 447 → 3, and those 3 are new/deeper code already added to the seed
list.) A thorough playthrough that exercises every weapon/boss/menu/screen harvests
the long tail; anything you never trigger simply stays on the interpreter safety net.

Seeds live in `dispatch_misses.toml` (Tier-0 manifest), which the recompiler
**auto-ingests** when it sits next to `megaman_xtreme2.toml` — no `trace_file`
wiring needed. Each `[[miss]]` records `bank` / `addr` / `hits`. (This replaces
the retired `mmx2_seeds.trace` + `scripts/harvest_seeds.sh`; `gbrecomp --harvest`
is now the built-in, engine-wide harvester.)

---

## Build & run

The experimental adaptive widescreen mod replaces the old 16:9 path, including
32:9, enemy activation/culling across the view, bounded camera movement, and
HUD/dialogue anchoring. Presentation follows the original game cadence.

See [ADAPTIVE.md](ADAPTIVE.md) for the pinned dependencies, build requirements,
architecture, verified ROM bindings, validation and current playtesting limits.
The US ROM (CRC32 `8FEDB6D8`) is required and is not included.

```powershell
./Launch-Adaptive.ps1 -Build -Aspect fit
./Launch-Adaptive.ps1 -Aspect '32:9'
```

Fit follows the window aspect. Enable the checkbox in recomp-ui's **Mods →
Adaptive widescreen (Experimental)**, then choose an aspect. Play
saves the settings; unticking the mod restores native output. Generated code now lives
under `generated_adaptive/`; the old widescreen config was removed.

---

## Remaining work / next steps

1. **Keep ROM fallback coverage converged.** The current native and widescreen
   smoke tests report zero ROM-resident fallbacks. Continue harvesting longer
   representative playthroughs if a new bank/address appears.
2. **Preserve copied-code and DMA timing coverage.** The native `0xFF87` resume
   now works across caller banks. Keep the engine's normal/double-speed fixtures
   with WRAM stack reads around DMA completion; an HRAM-only stack test misses
   the blocked-bus return bug.
3. **Broaden widescreen live-play validation** across enemy/projectile entry,
   boss rooms, stage transitions, and savestate restore before enabling it in a
   release build.

### Note on current build/seed state
The manifest currently holds **488** seeds (the prior 450 `.trace` entries migrated
forward, plus deeper sites harvested from fuller playthroughs through 2026-07-17).
`generated_adaptive/` is gitignored, so this is purely a "re-run step 1–2 to catch up" note.

---

## What's in this repo

| Path | Purpose |
|---|---|
| `megaman_xtreme2.toml` | Recompiler config: ROM path/CRC, output, options |
| `mmx2_adaptive.c`, `mmx2_map.h` | Custom world renderer, actor capture and adaptive game hooks |
| `mmx2_mods.c`, `mmx2_mods.h`, `game_build.cmake` | Launcher mod controls, persistence and source integration |
| `recomp/launcher/boxart.tga` | Xtreme 2 launcher box art |
| `Launch-Adaptive.ps1`, `tools/` | Build/run launcher and isolated regression probes |
| `ADAPTIVE.md` | Experiment setup, implementation and validation |
| `extras.c` | Game identity and custom-renderer registration |
| `dispatch_misses.toml` | Tier-0 manifest: harvested zero-FP function-entry seeds (auto-ingested) |
| `README.md` | This file |
| `.gitignore` | Whitelist model — only the source files above are tracked; ROM/build/logs excluded |

**Not tracked (regenerable or external):** `generated_adaptive/` (recompiler output + build
tree), `roms/` (the ROM), `logs/`, `interp_fallbacks.log`, and the `gb-recompiled`
engine.

---

## Hard rules (inherited from the engine project)

- **Zero false positives in code discovery.** Decoding data as code is a failure.
  Trace-harvested seeds are safe because they provably executed.
- **Never edit generated code** (`generated_adaptive/*.c`). It's a build artifact — fix the
  engine (`gb-recompiled/recompiler` or `runtime`) and regenerate.
- **Ghidra before guessing** runtime/crash behavior (engine RULE 0).

## Legal

No ROM or copyrighted game data is included or uploaded. You must supply your own
legally-obtained Mega Man Xtreme 2 dump to build and run. This project distributes
only original configuration, tooling, and documentation.

---

<p align="center">
  <sub><b>R.A.I.D. — Retro AI Development</b> · a Discord for AI-assisted retro reverse-engineering, decomp &amp; recomp</sub>
</p>

<p align="center">
  <a href="https://discord.gg/Ad9BwSzctP"><img src=".github/raid-discord.png" alt="Join the Retro AI Development (R.A.I.D.) Discord" width="200"></a>
</p>
