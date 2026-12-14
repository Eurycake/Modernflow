# ModernFlow

ModernFlow is a native launcher for the PlayStation Vita, written in C and inspired by **RetroFlow Launcher** and **HexFlow Launcher**. It scans your games, shows them as a cover grid with four view styles, and launches them directly.

- Version: v0.5.3
- Title ID: `MODFLWC01`
- App version in the VPK: `00.53`
- Language: C, built with VitaSDK

## Screenshots

| PSish | Deckish |
|---|---|
| ![PSish](screenshots/psish.jpg) | ![Deckish](screenshots/deckish.jpg) |
| **Xish** | **NSWish** |
| ![Xish](screenshots/xish.jpg) | ![NSWish](screenshots/nswish.jpg) |

## Views

- **PSish** - PS5 style row with big covers.
- **Deckish** - wide, Steam Deck style row.
- **Xish** - grid with categories.
- **NSWish** - carousel with a top bar and a grid.

You can change the view, the theme, the cover shape, the background and the
plugins in the settings menu.

## Changes in v0.5.3

- **Highlights & Animations:** Added orbiting shimmer and outer halo on cover focus outlines, diagonal cover shine sweep, `0.97×` press-scale pulse, smooth highlight glide in menus/lists, and `180ms` ease-out menu/dropdown transitions.
- **Themed In-App Keyboards:** Custom full-width, blurred-backdrop keyboards for PSish, DECKish, NSWish, and Xish with Vita button icons, click sounds, symbol/accent pages, and row-based D-pad/stick navigation.
- **Per-Theme Updates:**
  - **PSish:** Game logos rise and fade in when switching games; Game Library peek and grid share cover motion and selection; Theme/Panel Color hidden in Theme & Appearance.
  - **NSWish:** Added navigable **Software** and **Groups** header tabs (`L`/`R`), category picker, **Filter** on `Square`, **Search** on `Select`, cover-collage group cards (`Rename` / `Pin` / `Delete` via `Triangle`), new `nsw_card.png` icon, and dark-only mode.
  - **DECKish:** Top search icon reachable with `Up` from the hero view; smooth glide on category/store tabs; cached playtime, file size, and favorite counts for smoother scrolling.
  - **Xish & Cartridge:** Smooth glide on Xish category strip; Theme & Appearance hides inapplicable options per theme.
- **Core & Artwork:** Renamed games preserve original titles (`original_titles.dat`) so artwork stays linked across rescans; added deferred texture freeing and 85 MB VRAM cap with outward category cover preloading.

See `CHANGELOG.md` for all releases.

## Install

1. Copy `ModernFlow.v0.5.3.vpk` to the Vita (for example to `ux0:`).
2. Open the file in VitaShell to install.

The Vita must run HENkaku / h-encore. The app needs no other files.

## How Launching Works

- **PS Vita games & apps:** launched directly by Title ID.
- **Emulators:** launched directly via `psgm:play` URI arguments (RetroArch, Emu4Vita++, DaedalusX64, Flycast, DSVita, Azahar, FAKE-08, ScummVM, and EasyRPG).
- **PSP & PS1 games (Adrenaline):** ModernFlow bundles `RetroFlow Adrenaline Launcher.vpk` (Title ID `RETROLNCR`, from [jimbob4000/RetroFlow-Launcher](https://github.com/jimbob4000/RetroFlow-Launcher), MIT) so you can launch PSP and PS1 games without creating separate LiveArea bubbles for every game. ModernFlow writes the game path and Adrenaline settings to `boot.bin` and hands off to `RETROLNCR` → **Adrenaline** (`PSPEMUCFW`). You can install it from **Settings > Scanning & Emulators**, or when prompted on first PSP/PS1 launch.

## How the Bundled Plugins work

ModernFlow bundles optional plugins that you can toggle from **Settings > Plugins**. Nothing is installed unless you turn it on and select **Apply and restart**.

1. **Return-to-launcher plugins (choose one):**
   - **Modernflow Return** — included with ModernFlow.
   - **Return to Launcher** — by [jimbob4000](https://github.com/jimbob4000/Vita-Return-to-Launcher) (MIT).
   - **Vita Auto Launcher** — by [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher).

   All three reopen ModernFlow (`MODFLWC01`) when you close a game, so only one can be active at a time. Enabling one pauses (comments out) the others in `config.txt` and restores them if you turn it back off.
2. **Companion & utility plugins:**
   - **Launch on boot** — [AutoBoot](https://github.com/Rinnegatamante/AutoBoot) by Rinnegatamante. Sets `ux0:/data/AutoBoot/boot.cfg` to launch `MODFLWC01` on startup (backs up any existing `boot.cfg`).
   - **Black cover** — [ValCover](https://github.com/Fanatiikon/vita-auto-launcher) by Fanatiikon. Optional black transition cover used with Vita Auto Launcher.
   - **BetterTrackPlug** — by [FMudanyali](https://github.com/FMudanyali/BetterTrackPlug) (GPL-3.0). Tracks playtime across games.

## Plugin Config Safety

Before toggling plugins in `ux0:tai/config.txt` or `ur0:tai/config.txt`, ModernFlow writes a backup (`config.txt.bak_modernflow` / `config.txt.bak_modernflow_al`) and comments out conflicting auto-launch plugins.

## Build

You need:

- VitaSDK (the scripts use `C:/vitasdk` by default, or set `VITASDK`)
- Node.js, to pack the VPK

Build `eboot.bin`:

```
bash tools/build_native.sh
```

It prints `OK: .../build/eboot.bin` when the build is good. Warnings from
`psp2/common_dialog.h` are normal.

If you have the vendored hardfp sysroot somewhere else, point the script at it:

```
SYSROOT_HARDFP=/path/to/third_party/sysroot-hardfp bash tools/build_native.sh
```

Pack the VPK:

```
node tools/pack_vpk.js
```

Result: `build/modernflow.vpk`.

The Makefile does the same steps when `make` and `python` are installed.

## Run on a PC

Not supported. This is a native Vita program and needs the Vita libraries.

## Source layout

- `src/main.c` - start, main loop.
- `src/core/` - config, language, types.
- `src/scanner/` - game scan and title database.
- `src/ui/` - views, menus, drawing.
- `src/platform/` - Vita system calls, network, files, audio.
- `assets/` - every file that goes into the VPK.
- `tools/` - build, pack and code generation scripts.
- `third_party/` - vendored libraries. Do not change these.

`CHANGELOG.md` lists the changes for each build. `RELEASE_NOTES.md` has a
short, plain summary you can use on the release page.

## Notes

- `build/libbearssl.a` is needed for the link step. It is kept in the repo.
- The vendored VitaSDK sysroot is not in the repo. It is large and only a
  build input; the build script falls back to the SDK's own sysroot.
- ModernFlow is homebrew. Use it at your own risk.

## Credits & Licenses

ModernFlow is licensed under the **MIT License** ([LICENSE](LICENSE)).

- **RetroFlow Launcher** — [jimbob4000](https://github.com/jimbob4000/RetroFlow-Launcher) | MIT
- **HexFlow Launcher** — [VitaHEX-Games](https://github.com/VitaHEX-Games/HexFlow-Launcher) | MIT
- **VitaShell** — [TheOfficialFloW](https://github.com/TheOfficialFloW/VitaShell) | GPL-3.0
- **Adrenaline** — [TheOfficialFloW](https://github.com/TheOfficialFloW/Adrenaline) | GPL-3.0
- **Adrenaline Bubble Manager** — [ONElua](https://github.com/ONElua/AdrenalineBubbleManager) | GPL-3.0
- **Return to Launcher** — [jimbob4000](https://github.com/jimbob4000/Vita-Return-to-Launcher) | MIT
- **Vita Auto Launcher & ValCover** — [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher) | Author rights
- **BetterTrackPlug** — [FMudanyali](https://github.com/FMudanyali/BetterTrackPlug) | GPL-3.0
- **AutoBoot** — [Rinnegatamante](https://github.com/Rinnegatamante/AutoBoot)
- **Libretro Database** — [Libretro](https://github.com/libretro/libretro-database) | MIT
- **VitaSDK** — [VitaSDK](https://github.com/vitasdk/vita-headers) | MIT
- **vita2d** — [xerpi](https://github.com/xerpi/vita2dlib) | MIT
- **BearSSL** — [Thomas Pornin](https://github.com/BearSSL/BearSSL) | MIT
- **stb** — [Sean Barrett](https://github.com/nothings/stb) | Public Domain / MIT
- **Noto Sans & Sawarabi Gothic** — Google / Sawarabi | SIL OFL 1.1
