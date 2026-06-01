#!/usr/bin/env bash
#
# harvest_seeds.sh — turn a runtime interpreter-fallback log into recompiler seeds.
#
# Every ROM address that fell through to the interpreter during a playthrough is
# a CONFIRMED-REAL function entry the static finder missed — it provably executed
# as an opcode, so it is a zero-false-positive seed. Feeding it back to the
# recompiler as a trace entry point makes the analyzer recursive-descend it into
# native code. This is the core of the development loop (see README "The Loop").
#
# Usage:
#   scripts/harvest_seeds.sh [interp_fallbacks.log] [mmx2_seeds.trace]
#
# Defaults assume you ran the build from generated/build/.
set -euo pipefail

LOG="${1:-generated/build/interp_fallbacks.log}"
SEEDS="${2:-mmx2_seeds.trace}"

[ -f "$LOG" ] || { echo "error: fallback log not found: $LOG" >&2; exit 1; }

before=0
[ -f "$SEEDS" ] && before=$(wc -l < "$SEEDS")

# Log line format: "<decimal_bank> 0x<ADDR> <global_count>"
# Keep ROM only (addr < 0x8000); RAM/HRAM code is runtime-copied and cannot be
# statically recompiled (handled by the runtime's HRAM/RAM stubs instead).
# Emit the recompiler trace format: "<decimal_bank>:<HEXADDR>".
awk 'NR>2 { a = strtonum($2); if (a < 0x8000) printf "%d:%04X\n", $1, a }' "$LOG" >> "$SEEDS"
sort -u -o "$SEEDS" "$SEEDS"

after=$(wc -l < "$SEEDS")
echo "seeds: ${before} -> ${after} (+$((after - before)) new ROM entries) in ${SEEDS}"
echo "next: regenerate (gbrecomp --config megaman_xtreme2.toml), rebuild, re-run, re-harvest."
