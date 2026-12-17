# ModernFlow

ModernFlow is a native launcher for the PlayStation Vita, written in C and inspired by **RetroFlow Launcher** and **HexFlow Launcher**. It scans your games, displays them across six customizable view styles, and launches them directly.

- Version: v0.5.4
- Title ID: `MODFLWC01`
- App version in the VPK: `00.54`
- Language: C, built with VitaSDK

## Screenshots

| PSish | Deckish |
|---|---|
| ![PSish](screenshots/psish.jpg) | ![Deckish](screenshots/deckish.jpg) |
| **Flixish** | **Cartridge** |
| ![Flixish](screenshots/flixish.jpg) | ![Cartridge](screenshots/cartridge.jpg) |
| **Xish** | **NSWish** |
| ![Xish](screenshots/xish.jpg) | ![NSWish](screenshots/nswish.jpg) |

## Views

- **PSish** - PS5 style row with big covers.
- **Deckish** - wide, Steam Deck style row.
- **Flixish** - cinema-dark streaming UI with hero artwork showcase and fullscreen idle background.
- **Cartridge** - custom-made 3D cartridges and discs with studio themes, wobble physics, and insert animation/sound.
- **Xish** - grid with categories.
- **NSWish** - carousel with a top bar and a grid.

You can change the view, the theme, the cover shape, the background and the
plugins in the settings menu.

## Changes in v0.5.4

What's New:
- New **Flixish** theme (cinema-dark streaming UI with hero artwork showcase, idle fullscreen background expansion, quick-jump category tabs, and full Settings/Details/Grid integration).
- New **Cartridge** theme with custom-made 3D cartridges and UMD discs built specifically for ModernFlow (real-life thickness, aligned side ridges/bottoms, smooth anti-aliased vector label cutouts across all 21 cartridge fronts and discs, and cartridge insert animation + sound).
- Keyless LaunchBox GamesDB Cart/Disc artwork downloader (`Cart Art` + `Download Cart/Disc Art`) and `Cart Color` in Details `ARTWORK`.
- Interactive per-game `Crop & Adjust` (D-pad pixel pan, low-sensitivity L-stick pan/zoom, snap-to-center, Auto-Fill/Stretch) in Details `ARTWORK` across all themes.
- `Show Info in Main Screen` toggle in Details `INFO` across all themes (hiding info expands the PSish game logo into the freed space).

What's Fixed:
- Downloaded cover persistence across restarts (`cache_load_all()` `cover_path_local` check so Portrait, Square, and Wide/Enlarged covers in `ux0:/data/ModernFlow/COVERS/` remain detected).
- Category visibility & Grid L/R navigation (main views respect `Edit Category Visibility`, Grid View always shows `Homebrews` and `System Apps`, and L/R matches each theme's grid tab order).

See `CHANGELOG.md` for all releases.

## Install

1. Copy `modernflow_v0.5.4.vpk` to the Vita (for example to `ux0:`).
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

### Inspirations & Core References
- **RetroFlow Launcher** — [jimbob4000](https://github.com/jimbob4000/RetroFlow-Launcher) | MIT License
- **HexFlow Launcher** — [VitaHEX-Games](https://github.com/VitaHEX-Games/HexFlow-Launcher) | MIT License
- **VitaShell** (PAF / promoter & file-handling reference) — [TheOfficialFloW](https://github.com/TheOfficialFloW/VitaShell) | GPL-3.0

### Bundled Third-Party Code (`third_party/`)
- **BearSSL 0.6** (`third_party/bearssl/`, `build/libbearssl.a`) — [Thomas Pornin](https://github.com/BearSSL/BearSSL) | MIT License
- **stb_vorbis** (`third_party/stb_vorbis.c`) — [Sean Barrett](https://github.com/nothings/stb) | Public Domain / MIT License
- **ValCover Weak Stub** (`third_party/valcover/`) — [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher) | Bundled stub for optional ValCover integration
- **VitaSDK & vita-headers** — [VitaSDK](https://github.com/vitasdk/vita-headers) | MIT License
- **vita2d** — [xerpi](https://github.com/xerpi/vita2dlib) | MIT License

### Bundled Plugins & Launch Payloads (`assets/payloads/`)
- **RetroFlow Adrenaline Launcher (`RETROLNCR`)** (`assets/payloads/RetroFlow Adrenaline Launcher.vpk`, `boot.bin`) — [jimbob4000](https://github.com/jimbob4000/RetroFlow-Launcher) | MIT License
- **Adrenaline & `usbdevice.skprx`** (`assets/payloads/adrenaline/`) — [TheOfficialFloW](https://github.com/TheOfficialFloW/Adrenaline) | GPL-3.0
- **Adrenaline Bubble Manager / AdrBubbleBooter** (`assets/payloads/abm/`: `adrbubblebooter*.suprx`, `bootconv.suprx`, `adrenaline_*.skprx/suprx`, `adrenaline.bin`, `menucolor.bin`) — [ONElua](https://github.com/ONElua/AdrenalineBubbleManager) & LMAN | GPL-3.0
- **Return to Launcher** (`assets/payloads/return_to_launcher/return-to-launcher.suprx`) — [jimbob4000](https://github.com/jimbob4000/Vita-Return-to-Launcher) | MIT License (see [bundled LICENSE](assets/payloads/return_to_launcher/LICENSE))
- **Vita Auto Launcher & ValCover** (`assets/payloads/plugins/VitaAutoLauncher.suprx`, `ValCover.skprx`) — [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher) (v1.4.0) | Unmodified binary; all rights belong to the author (see [CREDITS.txt](assets/payloads/vita_auto_launcher/CREDITS.txt))
- **BetterTrackPlug** (`assets/payloads/plugins/BetterTrackPlug.skprx`) — [FMudanyali](https://github.com/FMudanyali/BetterTrackPlug) | GPL-3.0
- **AutoBoot** (`assets/payloads/plugins/AutoBoot.suprx`) — [Rinnegatamante](https://github.com/Rinnegatamante/AutoBoot) | GPL-3.0
- **ModernflowReturn** (`assets/payloads/modernflow_return/ModernflowReturn.suprx`) — Eurycake | MIT License

### Bundled Assets, Fonts, Audio & Artwork Sources
- **Original 3D Cartridges & Discs** (`assets/cart_25d/`, `assets/meshes/`) — All 3D cartridge and UMD disc models, front/back/side/bottom textures, and label cutouts were custom-made specifically for ModernFlow ([Eurycake](https://github.com/Eurycake/Modernflow)) | MIT License
- **Steam Deck UI Sound Effects** (`assets/DATA/deck_ui_*.wav`) — Valve Steam Deck UI audio assets
- **Noto Sans & Sawarabi Gothic** (`assets/DATA/`) — Google / Sawarabi | SIL OFL 1.1
- **Artwork & Metadata Providers** — [SteamGridDB](https://www.steamgriddb.com/), [LaunchBox GamesDB](https://gamesdb.launchbox-app.com/), [Libretro Thumbnails & Database](https://github.com/libretro/libretro-database) (MIT), [GameTDB](https://www.gametdb.com/), and Wikipedia API
