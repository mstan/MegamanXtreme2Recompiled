# Megaman Xtreme 2 — Static Recompilation (work in progress)

A static recompilation of **Mega Man Xtreme 2** (Game Boy Color) to native code,
built on the [`gb-recompiled`](https://github.com/mstan/gbrecompiled) engine
(SM83 machine code → C → native binary).

> **Status: partially statically recompiled and running.** The game boots and runs
> its main loop as native code, but it is **not yet 100% static** — a built-in SM83
> **interpreter still handles the code the static analyzer hasn't covered** (and code
> that fundamentally cannot be statically recompiled). This README documents exactly
> where we are and the loop we use to push coverage further.

This repo is intentionally **lean**: it holds only the things that *define* this
port — the recompiler config and the harvested seed list — plus the docs and tooling
to reproduce the build. The engine and the (regenerable) generated C are **not**
vendored here (see [Dependencies](#dependencies) and [What's in this repo](#whats-in-this-repo)).

---

## TL;DR — where we are

| Metric | Value |
|---|---|
| Native functions statically recompiled | **16,240** (`0x3F70`) |
| ROM-resident interpreter-fallback sites | **447 → 3** after one seed-harvest pass |
| Remaining ROM misses | 3 deeper sites (already added to the seed list → cleared on next regenerate) |
| Dominant remaining fallback | **HRAM `0xFF87`** — the runtime-copied OAM-DMA-wait loop (~24.5k interpreter entries in an ~11s boot window) |
| Runtime health | Boots, loads battery RAM, runs main loop, no crash |
| Visual confirmation (title screen / gameplay frame) | ⬜ not yet captured |

The headline result: a single pass of the harvest loop (below) collapsed the
ROM-code interpreter fallbacks from **447 distinct sites to 3**. What remains is
almost entirely **not** missing ROM functions — it's the HRAM helper that lives in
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
2. **Code that doesn't exist statically.** The game copies a tiny routine into HRAM
   at runtime (the OAM-DMA-wait loop — the CPU can only touch HRAM during DMA). It
   isn't in the ROM as code, so it *cannot* be statically recompiled. The runtime
   handles this class with hand-written native **stubs**
   (`gbrt_try_execute_hram_stub` / `_ram_stub` / `_highmem_stub` in `runtime/src/gbrt.c`).
   MMX2's variant isn't matched by the current stub patterns yet — see below.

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

### Dependencies

- **Engine:** [`gb-recompiled`](https://github.com/mstan/gbrecompiled) (the fork
  with the analyzer/runtime work). Clone it as a sibling directory; `runtime_dir` in
  the TOML points at `../../gb-recompiled/runtime`, so the expected layout is:
  ```
  <workspace>/
    gb-recompiled/          # the engine (built separately)
    Megaman Xtreme 2/       # THIS repo
  ```
  > ⚠️ The analyzer/runtime changes this port depends on may be **uncommitted** in the
  > engine fork. This repo will only build standalone once those engine changes are
  > committed and pushed to `gb-recompiled`.
- **Toolchain (Windows / msys2 mingw64):** GCC, CMake, Ninja, SDL2. The engine's
  build conflicts with devkitPro on `PATH`; export a clean PATH first.
- **ROM:** a Mega Man Xtreme 2 (U) GBC image at `roms/Megaman Xtreme 2 (U) [C][!].gbc`
  (CRC `0x8FEDB6D8`). **Not included** — provide your own dump. See [Legal](#legal).

### Commands

```bash
export CLEAN_PATH="/c/msys64/mingw64/bin:/c/msys64/usr/bin:/c/Windows/system32:/c/Windows"

# 0. Build the engine once (in the gb-recompiled checkout) — see its README.
PATH="$CLEAN_PATH" ninja -C ../gb-recompiled/build gbrecomp

# 1. Generate C from the ROM, driven by the TOML (+ harvested seeds).
PATH="$CLEAN_PATH" ../gb-recompiled/build/bin/gbrecomp.exe --config megaman_xtreme2.toml

# 2. Configure + build the generated project.
PATH="$CLEAN_PATH" cmake -G Ninja -S generated -B generated/build \
  -DCMAKE_C_COMPILER=/c/msys64/mingw64/bin/gcc.exe \
  -DCMAKE_CXX_COMPILER=/c/msys64/mingw64/bin/g++.exe \
  -DCMAKE_MAKE_PROGRAM=/c/msys64/mingw64/bin/ninja.exe
PATH="$CLEAN_PATH" ninja -C generated/build      # -> generated/build/Megaman_Xtreme_2.exe

# 3. Run it (SDL window; TCP debug server on 127.0.0.1:4370).
PATH="$CLEAN_PATH" ./generated/build/Megaman_Xtreme_2.exe

# 4. Harvest the new run's fallbacks into the manifest, then GOTO 1.
PATH="$CLEAN_PATH" ../gb-recompiled/build/bin/gbrecomp.exe \
  --harvest generated/build/interp_fallbacks.log --manifest dispatch_misses.toml
```

---

## Experimental widescreen build

Widescreen is opt-in and remains disabled by default. The parallel config keeps
the canonical `generated/` tree untouched:

```bash
PATH="$CLEAN_PATH" ../gb-recompiled/build/bin/gbrecomp.exe \
  --config megaman_xtreme2_ws.toml
PATH="$CLEAN_PATH" cmake -G Ninja -S generated_ws -B generated_ws/build \
  -DCMAKE_C_COMPILER=/c/msys64/mingw64/bin/gcc.exe \
  -DCMAKE_CXX_COMPILER=/c/msys64/mingw64/bin/g++.exe \
  -DCMAKE_MAKE_PROGRAM=/c/msys64/mingw64/bin/ninja.exe
PATH="$CLEAN_PATH" ninja -C generated_ws/build
GBCRECOMP_VIEW_WIDTH=256 PATH="$CLEAN_PATH" \
  ./generated_ws/build/Megaman_Xtreme_2.exe
```

The module carries signed sprite X through the runtime sidecar and supplies
margin BG tiles from a validated clone of MMX2's map lookup and 2x2 metatile
writer. The native object window already covers the complete 256-pixel view, so
it is deliberately left unchanged to avoid extra OAM pressure. The cache opens
only when its ROM bank matches a native streamer-edge column with zero
mismatches; unsupported scenes remain pillarboxed. MMX2's low-only native
sprite draws invalidate the 16-bit unwrap context, while full low/high pairs
remain eligible for margin placement; this prevents a stale high byte from
moving native sprites by 256 pixels. No generated C is edited, and native-width
dumps are byte-identical with the module present.

---

## Remaining work / next steps

1. **Converge the ROM fallbacks.** The seed list already contains the 3 deeper sites
   from pass 2 (`0:01B4`, `0:106A`, `0:19B4`); regenerate + rebuild to clear them, then
   re-run and re-harvest until a representative playthrough yields ~0 new ROM sites.
2. **Visually confirm progress.** Capture title-screen / gameplay frames (the engine
   supports `--dump-frames` / screenshots) to verify it's reaching the title screen and
   attract/gameplay, not just running a boot loop.
3. **Close the HRAM `0xFF87` fallback** — the dominant remaining one. It's the
   runtime-copied OAM-DMA-wait loop, so it's not a missing ROM function. Two options:
   - *Quick:* capture MMX2's actual HRAM bytes (Ghidra / debug-server dump — do **not**
     guess) and add the pattern to `gbrt_try_execute_hram_stub`.
   - *Complete (preferred):* detect the ROM→HRAM copy at init, recompile the ROM
     **source** of the routine, and alias the HRAM entry to that native function. This
     makes any runtime-relocated routine truly static, for every game — not per-pattern.
     Either way the native replacement must reproduce **cycle timing** (the PPU/DMA
     state machines are cycle-driven).
4. **Broaden widescreen live-play validation** across enemy/projectile entry,
   boss rooms, stage transitions, and savestate restore before enabling it in a
   release build.

### Note on current build/seed state
The manifest currently holds **487** seeds (the prior 450 `.trace` entries migrated
forward, plus 37 deeper sites harvested from a fuller playthrough on 2026-06-25).
`generated/` is gitignored, so this is purely a "re-run step 1–2 to catch up" note.

---

## What's in this repo

| Path | Purpose |
|---|---|
| `megaman_xtreme2.toml` | Recompiler config: ROM path/CRC, output, options |
| `megaman_xtreme2_ws.toml` | Parallel opt-in widescreen config; outputs to `generated_ws/` |
| `extras.c` | Game hooks for widescreen culling, sprites, and validated margin BG cache |
| `dispatch_misses.toml` | Tier-0 manifest: harvested zero-FP function-entry seeds (auto-ingested) |
| `README.md` | This file |
| `.gitignore` | Whitelist model — only the source files above are tracked; ROM/build/logs excluded |

**Not tracked (regenerable or external):** `generated/` (recompiler output + build
tree), `roms/` (the ROM), `logs/`, `interp_fallbacks.log`, and the `gb-recompiled`
engine.

---

## Hard rules (inherited from the engine project)

- **Zero false positives in code discovery.** Decoding data as code is a failure.
  Trace-harvested seeds are safe because they provably executed.
- **Never edit generated code** (`generated/*.c`). It's a build artifact — fix the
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
