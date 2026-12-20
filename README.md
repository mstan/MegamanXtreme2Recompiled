# Mega Man Xtreme 2 Recompiled

> [!WARNING]
> **Early preview — playtesters wanted**
>
> This game boots and appears to run well, but hasn’t been fully tested from start to finish.
>
> Build from source or [join RAID](https://discord.gg/Ad9BwSzctP) to request a playtest build.

Take X and Zero through the same stage together or go solo. A wider view gives you more time to spot enemies ahead.

| X in widescreen | X and Zero in co-op |
|:---:|:---:|
| ![X in widescreen](docs/screenshots/widescreen-gameplay.png) | ![X and Zero in co-op](docs/screenshots/x-zero-coop.png) |

| Story scene | Title screen |
|:---:|:---:|
| ![Story scene](docs/screenshots/story.png) | ![Title screen](docs/screenshots/title-screen.png) |

## Features

| Available | Feature | What it adds |
|:---:|---|---|
| ☑ | **X + Zero co-op** | Enable co-op in Mods to bring both Hunters into play. |
| ☑ | **Quick weapon switching** | Change weapons during a stage. |
| ☑ | **Smooth gameplay** | Try the optional smoothing setting in Mods. |
| ☑ | **Widescreen** | Fit the stage to your window or return to the original framing. |

## Getting started

Build from source with your own game image. Use Git, Python 3.11 or later, CMake 3.24+, Ninja, MinGW-w64 GCC, SDL2 and OpenGL development files on Windows. Keep the recursive checkout clean and on the default branch. Put your cartridge files outside the checkout.

Clone with submodules, then replace the example paths with your own.

```sh
git clone --recurse-submodules https://github.com/mstan/MegamanXtreme2Recompiled.git
cd MegamanXtreme2Recompiled
python gbcllr/tools/title.py --manifest games.json --rom "xtreme2=../xtreme2.gbc" --build-dir ../build-xtreme2 --quality optimized --jobs 8
```

Open **gbcllr-run.exe** in the build folder, select your cartridge and choose **Play**. No boot ROM is required.

### Which ROM?

Use the original US Mega Man Xtreme 2 cartridge. Compare your file with the SHA-256 in [games.json](games.json) or the table in Build details and references.

On first play, the launcher can import an earlier `Megaman_Xtreme_2.sav` once. It preserves the original and any current progress. Use **Import** if you need to restore the save again.

## Controls

Move with the arrow keys. **Z / X** act as A / B and **Enter / Right Shift** as Start / Select. **Esc** opens settings and Mods. Hold **Tab** for double speed. You can rebind controls in the launcher.

## Reporting problems

[Open an issue](https://github.com/mstan/MegamanXtreme2Recompiled/issues) with the commit you built, operating system, active mods and steps to reproduce the problem. Include where you were in the game, what you expected and what happened. Please leave game images and firmware out of attachments.

<details>
<summary>Build details and references</summary>

| Cartridge | SHA-256 |
|---|---|
| Mega Man Xtreme 2 | `e37a14a8e61bd64f2226dacc26a7ee75dd90abfcf88c5016eb97b76ecda0ddca` |

Keep native saves in your cartridge profile. Save states are specific to the build that made them.

</details>

## License

The [gbcllr engine](https://github.com/mstan/gbcllr) has its own license. Third-party components retain their own licenses. Game images and game data belong to their respective rights holders and are excluded from the source distribution.

---

<p align="center">
  <sub><b>R.A.I.D. — Retro AI Development</b> · a Discord for AI-assisted retro reverse-engineering, decomp &amp; recomp</sub>
</p>

<p align="center">
  <a href="https://discord.gg/Ad9BwSzctP"><img src=".github/raid-discord.png" alt="Join the Retro AI Development (R.A.I.D.) Discord" width="200"></a>
</p>
