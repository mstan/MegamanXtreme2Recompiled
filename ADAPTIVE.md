# Adaptive widescreen experiment

This experimental mod replaces the old MMX2 16:9 margin renderer and `megaman_xtreme2_ws.toml`.
The game now has a world-coordinate compositor with a resizable view, shared
camera/activation bounds, sprite capture before native OAM clipping, and separate
HUD and dialogue anchors. The hardware PPU remains 160x144.

## Run

Builds use the repository's pinned `gb-recompiled` and `recomp-ui` dependencies.
Initialize them with `git submodule update --init --recursive gb-recompiled recomp-ui`.
Supply the US ROM at
`roms/Megaman Xtreme 2 (U) [C][!].gbc` (CRC32 `8FEDB6D8`). The launcher expects
the MSYS2 MinGW64 toolchain at `C:\msys64\mingw64\bin` and calls its executables
directly, avoiding the devkitPro PATH collision.

The engine pin includes the adaptive renderer and launcher Mods provider seam.
The original experiment worktrees are retained, but builds do not require them.

```powershell
./Launch-Adaptive.ps1 -Build -Aspect fit
./Launch-Adaptive.ps1 -Aspect '32:9'
./Launch-Adaptive.ps1 -Aspect off
```

`-Build` builds the recompiler, regenerates C from the ROM/config, and builds the
game with CMake/Ninja. The output is `generated_adaptive/build/Megaman_Xtreme_2.exe`.
Interactive runs open the recomp-ui launcher. The pinned UI includes the merged
GLES screenshot fix (`7eb1361`). The build uses that UI's ImGui and enables
`RECOMP_UI_ENABLE_MODS`. The game box art is tracked under `recomp/launcher/`.

Open **Mods → Adaptive widescreen (Experimental)** and tick its checkbox. Choose **Fit to
window**, **16:9**, **21:9**, or **32:9**.
Pressing Play saves these choices to `mmx2-mods.ini` beside the
executable. The mod is disabled by default. Explicit launcher command-line or
environment presets seed the controls, and edits made in Mods take precedence.

Fit follows the actual window aspect when resized or made fullscreen. The game
pixel height remains 144; 16:9 is 256 pixels wide, 21:9 is 336, and 32:9 is 512.
Fit supports widths from 160 to 4096 game pixels. Taller windows retain native
width with letterboxing. Display resolution is independent of these game pixels.

Environment alternatives: `MMX2_WIDESCREEN=fit`, `16:9`, `21:9`, `32:9`, `off`,
or an integer game-pixel width.
The old `GBCRECOMP_VIEW_WIDTH` control is retired for this game branch.

## Rendering and game behavior

* Terrain comes from the game's current ROM/WRAM map pages, including writable
  metatiles, rather than the native 256-pixel VRAM scrolling ring. Tiles,
  attributes, palettes, flips, and background/object priority are retained.
* Camera origin is centered where space permits and clamped to the current
  area's native camera limits plus the native screen width. Areas narrower than
  the requested view are centered with black padding. Sprites are clipped at
  those same area bounds, avoiding views into adjacent unauthored space.
  When a continuous scene changes its room limits, the additional widescreen
  re-centering eases by at most eight pixels per guest frame instead of jumping
  immediately. Ordinary native scrolling remains direct, and the entire native
  play area stays visible. Menus, map changes, teleports and width changes reset
  the view immediately. The game's scripted one-way locks remain in force.
* Enemy activation rectangles expand to the visible range. The previous scan's
  expanded rectangle is tracked separately so standing still does not repeatedly
  activate an entry. Native defeated/retired status and allocation logic remain
  in charge. Enemy and projectile horizontal culling and sprite draw guards use
  the same anchored view. Vertical logic is unchanged.
* Player and ordinary actor metasprites are captured before native clipping,
  coordinate wrapping, and OAM capacity checks. The compositor supports 1024
  captured sprite pieces. Native actor allocation limits still apply; extremely
  wide views can exhaust a game's finite actor pool.
* The bottom 16-pixel HUD splits at its actual group boundary: health at the
  left, lives/character information at the right. Dialogue stays centered as a
  complete native window. Non-map screens fall back to centered native output.
  A sample of native scrolling-map tiles and attributes must agree with the
  world map; this rejects pause screens that reuse stage metadata with font VRAM.

The view uses the game's original frame cadence and captured positions.
The experimental interpolation option and extra presentations have been removed.

## Validation

The current build is awaiting the owner's manual playtest signoff. The checks
below document tested routes; they do not establish all-stage compatibility.

Run from the game worktree after building (Python 3, Windows):

```powershell
python tools/probe_adaptive.py
python tools/probe_fit.py
python tools/probe_gameplay.py
```

The first probe creates the state fixture needed by the other two. Each uses
its own executable copy, save directory and TCP port under `logs/`; existing
game saves are not used. No ROM or save-state fixture is committed.

Coverage includes native width, 16:9, 21:9, 32:9, 768 and 1024 pixels, balanced
padding when a view exceeds area width, early enemy activation, native control
scrolling into the next intro section, room-limit changes, dialogue, and live
client resizing through 1800x400. Save/load replay compares RAM and pixels.
Reports and captures are written to `logs/`.
Native mode also matched the original pre-experiment executable byte-for-byte
at frames 300, 4400 and 4550 of the same input route. Pause/unpause and the
160-pixel locked doorway area were visually checked at 32:9. The subsequent
transition pass reproduced the opening-stage one-way camera lock at native width,
bounded the extra widescreen re-centering, and verified identical composed pixels
and camera state after saving/loading during the pan. Strict 6,500-frame routes
at 16:9 and 32:9 also exercise snapshot restoration and held-R rewind.

The portable camera fixture can be built with a C11 compiler:

```powershell
gcc -std=c11 -Wall -Wextra -Werror tools/test_mmx2_camera.c -o camera_test.exe
./camera_test.exe
```

It covers narrowing/reopening rooms at 16:9, 32:9 and 1024-pixel width, native
scrolling, native play-area visibility, scene changes, teleports and resizing.

This is an experiment for playtesting, not a completed all-stage compatibility
pass. Every boss, stage-specific raster effect, weapon and mid-room transition
has not been exercised. Very wide views intentionally change when enemies begin
acting, and finite native actor pools can limit populated range.

## Verified ROM bindings and references

Bindings apply only to the supported US ROM:

| Consumer/state | Purpose |
|---|---|
| `00:0AB1`, `00:0B4D`, bank-5 `DA00` | Expanded map and metatile lookup |
| `CA08`, `CA05`, `CABA` | Camera X/Y and map bank |
| `01:446A`, `01:44B5`, `CA40`, `CA0D` | Native upper/lower camera clamps |
| `3D:44D1`, `3D:468E` | Current and previous enemy activation rectangles |
| `00:34D6`, `00:3526`, `00:3566`, `00:278C` | Actor/projectile cull decisions |
| `00:35E9`, `35ED`, `35F1`, `35F4` | Four generated immediate draw-bound hooks |
| `00:1323`, `00:1396`, `00:1C2E` | Player/alternate/ordinary actor emitters |

Read taps preserve original ROM control flow and cycle accounting. Immediate
hooks also work in interpreter fallback. Host inspection reads memory directly
and never advances the emulated bus. The shared snapshot extension restores
camera easing, actor captures and activation history together with guest state.
Its version is now 2; states from earlier adaptive builds are rejected. Battery
saves remain compatible.

Local references reviewed: `nesrecomp/_wt-kirby-custom-widescreen` and
`nesrecomp/_wt-smb-custom-widescreen`, particularly their world-coordinate
renderers, actor capture, bounded camera and activation designs. Their engine
code was not transplanted. F-Zero was unnecessary for this tile/metasprite path.
