# ModernFlow

ModernFlow is a native launcher for the PlayStation Vita, written in C and inspired by **RetroFlow Launcher** and **HexFlow Launcher**. It scans your games, displays them across six customizable view styles, and launches them directly.

- Version: v0.6.2
- Title ID: `MODFLWC01`
- App version in the VPK: `00.62`
- Language: C, built with VitaSDK

## Screenshots

| Cartridge | PSish |
|---|---|
| ![Cartridge](screenshots/cartridge.jpg) | ![PSish](screenshots/psish.jpg) |
| **Deckish** | **Flixish** |
| ![Deckish](screenshots/deckish.jpg) | ![Flixish](screenshots/flixish.jpg) |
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

## Changes in v0.6.2

- **Faster loading and smoother scrolling:** Added a hardware-compressed (DXT1) texture cache organized into 256 subfolders so large libraries load fast from SD card. Oversized backgrounds are automatically resized to `960px` wide when cached (originals untouched), and Homebrew LiveArea art and Cartridge art now share the same fast cache.
- **Faster category switching after restart:** Artwork folders are now indexed in memory so switching into categories is much faster.
- **Faster startup:** Opens into the launcher sooner instead of waiting extra seconds for off-screen artwork.
- **Smarter per-theme loading:** Each theme only loads the artwork it actually uses (wide tiles on Deckish/Flixish, skipping unused logos on Xish/NSWish, skipping unused backgrounds on Cartridge). Small categories (40 games or fewer) and already-cached sections open without a blocking loading popup, and the next section's paths are checked silently in the background.
- **Game counter & What's New:** Repositioned the game counter (`1/120`) on Deckish (next to the title), PSish (bottom right above the hints row), and Cartridge (lower right above the game name). The What's New badge on Deckish now shows the true total number of new games while keeping the tab capped at 20.
- **Lightweight debug logging:** Added compact `chunk_load:` and `frame_spike >= 250ms` summary lines when Debug Log is enabled.

## Changes in v0.6.1

- **Startup Category hotfix:** Fixed **Startup Category** (such as **Recently Played**) resetting back to **All** on boot when unplayed games remained in `new_games.dat`.

## Changes in v0.6.0

Bumped from `v0.5.7` to `v0.6.0` because this release introduces major new features and redesigns alongside stability fixes, not just a minor patch.

- **ReBOX & core switching:** Launch arcade games straight into [ReBOX](https://github.com/Reyanon/ReBOX/releases) (v1.2.0+), switch cores inside Game Details (`Category` tab) per game or per category, and auto-detect ROM subfolders from a single root folder.
- **Artwork & themes:** Download missing artwork per category or for all games, use the new two-field themed **Download Artwork** popup (name + fuzzy system search), scope artwork to one theme or all themes, and enjoy fixed SteamGridDB/LaunchBox matching and full preload on theme switch.
- **Recents, UI & Plugins:** **Recents** works on every theme with a new **Last Played Game** startup option, redesigned **Plugins** page with native ON/OFF toggles (`VALC00001` detection) and **Configure App** buttons, plus general UI and light/dark readability improvements across themes and settings.
- **Languages & fonts:** Re-enabled Traditional and Simplified Chinese, added 42 menu strings across all 22 languages, fixed blank dropdown names, kept English/keyboard text sharp in CJK modes, and matched Flixish/Cartridge font sizes to PSish/DECKish.
- **Debug log & stability:** Added an opt-in **Debug log** page under **System Preferences** (`ux0:/data/ModernFlow/debug_log.txt`), fixed out-of-memory crashes (`48 MB` texture cache, smaller CJK font cache), reduced large-library stutter with an `O(1)` preload ring queue, added live progress reporting and smarter content-based ROM detection across scans (with tighter CSO limits), kept ROM files safe on uninstall, and fixed the first-boot splash text and inline **O** cancel hint.

See `CHANGELOG.md` for full details and all releases.

## Install

1. Download `modernflow_v0.6.2.vpk` from the [Releases](https://github.com/Eurycake/Modernflow/releases) page and copy it to the Vita (for example to `ux0:`).
2. Open the file in VitaShell to install.

The Vita must run HENkaku / h-encore. The app needs no other files.

## How Launching Works

- **PS Vita games & apps:** launched directly by Title ID.
- **Emulators:** launched directly via `psgm:play` URI arguments ([RetroArch](https://github.com/libretro/RetroArch), [Emu4Vita++](https://github.com/noword/Emu4VitaPlus), [DaedalusX64](https://github.com/Rinnegatamante/DaedalusX64-vitaGL), [Flycast](https://github.com/Rinnegatamante/flycast-vita), [DSVita](https://github.com/Grarak/DSVita), [Azahar](https://github.com/Grarak/azahar), [FAKE-08](https://github.com/jtothebell/fake-08), [ScummVM](https://github.com/scummvm/scummvm), and [EasyRPG](https://github.com/EasyRPG/Player)), or via `ux0:data/rebox/rbx_game` for [ReBOX](https://github.com/Reyanon/ReBOX/releases).
- **PSP & PS1 games (Adrenaline):** ModernFlow bundles `RetroFlow Adrenaline Launcher.vpk` (Title ID `RETROLNCR`, from [jimbob4000/RetroFlow-Launcher](https://github.com/jimbob4000/RetroFlow-Launcher), MIT) so you can launch PSP and PS1 games without creating separate LiveArea bubbles for every game. ModernFlow writes the game path and Adrenaline settings to `boot.bin` and hands off to `RETROLNCR` → **Adrenaline** (`PSPEMUCFW`). You can install it from **Settings > Scanning & Emulators**, or when prompted on first PSP/PS1 launch.

## How the Plugins Work

ModernFlow supports optional plugins from **Settings > Plugins**. Nothing is installed unless you turn it on and select **Apply and restart**.

1. **Return-to-launcher plugins (choose one):**
   - **Modernflow Return** *(bundled)*: included with ModernFlow.
   - **Return to Launcher** *(external app)*: by [jimbob4000](https://github.com/jimbob4000/Vita-Return-to-Launcher) (MIT). Not bundled in the VPK; selecting it opens the installed companion app.
   - **Vita Auto Launcher** *(external app)*: by [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher). Not bundled in the VPK; selecting it opens the installed companion app.

   All three reopen ModernFlow (`MODFLWC01`) when you close a game, so only one can be active at a time.
2. **Companion & utility plugins:**
   - **Launch on boot** *(bundled)*: [AutoBoot](https://github.com/Rinnegatamante/AutoBoot) by Rinnegatamante. Sets `ux0:/data/AutoBoot/boot.cfg` to launch `MODFLWC01` on startup (backs up any existing `boot.cfg`).
   - **Black cover** *(external app)*: [ValCover](https://github.com/Fanatiikon/vita-auto-launcher) by Fanatiikon. Not bundled in the VPK; managed via its companion app.
   - **BetterTrackPlug** *(bundled)*: by [FMudanyali](https://github.com/FMudanyali/BetterTrackPlug) (GPL-3.0). Tracks playtime across games.
## Plugin Config Safety

Before toggling plugins in `ux0:tai/config.txt` or `ur0:tai/config.txt`, ModernFlow writes a backup (`config.txt.bak_modernflow` / `config.txt.bak_modernflow_al`) and comments out conflicting auto-launch plugins.

## Build

You need:

- VitaSDK (set the `VITASDK` environment variable to your SDK path)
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

`CHANGELOG.md` lists the changes for each build.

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
- **stb_dxt** (`third_party/stb_dxt.h`) — [Fabian "ryg" Giesen / Sean Barrett](https://github.com/nothings/stb) | Public Domain / MIT License
- **vitaGL** *(DXT1 Morton swizzle logic in `src/platform/dxt_cache.c`)* — [Rinnegatamante](https://github.com/Rinnegatamante/vitaGL)
- **CoverFlowVita** *(DXT1 1-bit cutout block encoder in `src/platform/dxt_cache.c`)* — [Swaggheavyy](https://github.com/Swaggheavyy/CoverFlowVita)
- **ValCover Weak Stub** (`third_party/valcover/`) — [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher) | Bundled stub for optional ValCover integration
- **VitaSDK & vita-headers** — [VitaSDK](https://github.com/vitasdk/vita-headers) | MIT License
- **vita2d** — [xerpi](https://github.com/xerpi/vita2dlib) | MIT License

### Bundled Plugins & Launch Payloads (`assets/payloads/`)
- **RetroFlow Adrenaline Launcher (`RETROLNCR`)** (`assets/payloads/RetroFlow Adrenaline Launcher.vpk`, `boot.bin`) — [jimbob4000](https://github.com/jimbob4000/RetroFlow-Launcher) | MIT License
- **Adrenaline & `usbdevice.skprx`** (`assets/payloads/adrenaline/`) — [TheOfficialFloW](https://github.com/TheOfficialFloW/Adrenaline) | GPL-3.0
- **Adrenaline Bubble Manager / AdrBubbleBooter** (`assets/payloads/abm/`: `adrbubblebooter*.suprx`, `bootconv.suprx`, `adrenaline_*.skprx/suprx`, `adrenaline.bin`, `menucolor.bin`) — [ONElua](https://github.com/ONElua/AdrenalineBubbleManager) & LMAN | GPL-3.0
- **Return to Launcher** *(external app, not bundled in VPK)* — [jimbob4000](https://github.com/jimbob4000/Vita-Return-to-Launcher) | MIT License
- **Vita Auto Launcher & ValCover** *(external app, not bundled in VPK)* — [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher) (v1.4.0) | All rights belong to the author
- **BetterTrackPlug** (`assets/payloads/plugins/BetterTrackPlug.skprx`) — [FMudanyali](https://github.com/FMudanyali/BetterTrackPlug) | GPL-3.0
- **AutoBoot** (`assets/payloads/plugins/AutoBoot.suprx`) — [Rinnegatamante](https://github.com/Rinnegatamante/AutoBoot) | GPL-3.0
- **ModernflowReturn** (`assets/payloads/modernflow_return/ModernflowReturn.suprx`) — Eurycake | MIT License

### Supported External Emulators *(not bundled in VPK)*
- **[RetroArch](https://github.com/libretro/RetroArch)** — libretro
- **[Emu4Vita++](https://github.com/noword/Emu4VitaPlus)** — noword
- **[ReBOX](https://github.com/Reyanon/ReBOX)** — Reyanon *(special thanks for adding `rbx_game` launch support)*
- **[DaedalusX64-vitaGL](https://github.com/Rinnegatamante/DaedalusX64-vitaGL)** — Rinnegatamante
- **[Flycast Vita](https://github.com/Rinnegatamante/flycast-vita)** — Rinnegatamante
- **[DSVita](https://github.com/Grarak/DSVita)** — Grarak
- **[Azahar](https://github.com/Grarak/azahar)** — Grarak
- **[FAKE-08](https://github.com/jtothebell/fake-08)** — jtothebell
- **[ScummVM](https://github.com/scummvm/scummvm)** — ScummVM Team
- **[EasyRPG Player](https://github.com/EasyRPG/Player)** — EasyRPG Team

### Bundled Assets, Fonts, Audio & Artwork Sources
- **Original 3D Cartridges & Discs** (`assets/cart_25d/`, `assets/meshes/`) — All 3D cartridge and UMD disc models, front/back/side/bottom textures, and label cutouts were custom-made specifically for ModernFlow ([Eurycake](https://github.com/Eurycake/Modernflow)) | MIT License
- **Steam Deck UI Sound Effects** (`assets/DATA/deck_ui_*.wav`) — Valve Steam Deck UI audio assets
- **Noto Sans & Sawarabi Gothic** (`assets/DATA/`) — Google / Sawarabi | SIL OFL 1.1
- **Artwork & Metadata Providers** — [SteamGridDB](https://www.steamgriddb.com/), [LaunchBox GamesDB](https://gamesdb.launchbox-app.com/), [Libretro Thumbnails & Database](https://github.com/libretro/libretro-database) (MIT), [GameTDB](https://www.gametdb.com/), and Wikipedia API
