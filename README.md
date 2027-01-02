# ModernFlow

**ModernFlow** is a standalone native C game launcher for the PlayStation Vita built for smooth 60 FPS browsing, featuring hardware DXT1 texture compression, 6 switchable console layouts (**Deckish**, **PSish**, **Xish**, **NSWish**, **Flixish**, and **3D Cartridges**), keyless artwork scraping (LaunchBox GamesDB, hexflow-covers, and local appmeta, plus optional SteamGridDB), a built-in plugin manager, and full support for PS Vita, PSP/PS1 (Adrenaline), RetroArch, Emu4Vita++, **ReBOX v1.3.0**, DSVita, Flycast, DaedalusX64, Azahar, ScummVM, FAKE-08, and EasyRPG.

Written in native C (not a Lua fork) and inspired by **RetroFlow Launcher** and **HexFlow Launcher**. If you like RetroFlow's functionality but want a modern look and feel, ModernFlow is for you. Built to stay fast and responsive even with large 3,000+ game libraries thanks to sharded DXT1 caching, saved artwork path indexing, and background asset loading.

- Version: v0.6.9
- Title ID: `MODFLWC01`
- App version in the VPK: `00.69`
- Language: C, built with VitaSDK

## Highlights

- **6 Switchable Layouts:** Deckish, PSish, Xish, NSWish, Flixish, and 3D Cartridges, all with a Default Media tab.
- **Smooth Performance (Targets 60 FPS):** Native C with sharded hardware DXT1 caching, saved artwork path indexing, and per-frame SD lookup budgeting.
- **Flexible Artwork:** Visual Artwork Picker, Libretro Thumbnails, local RetroArch thumbnails, RetroFlow art support, HexFlow Covers, LaunchBox GamesDB, and optional SteamGridDB (with QR phone key setup), plus unified Crop & Adjust with Stretch to Fill and full wide-edge panning.
- **Easy RetroFlow Migration:** One-tap reuse of existing RetroFlow covers, backgrounds, favorites, collections, renames, and ROM directories without duplicating files.
- **Broad Emulator Support:** PS Vita, PSP/PS1 (Adrenaline), RetroArch, Emu4Vita++, ReBOX v1.3.0 (full ROM path support), DaedalusX64, Flycast, DSVita, Azahar, ScummVM, FAKE-08, and EasyRPG.
- **Built-in Tools:** Multi-folder ROM scanning with per-system rescan, Hidden Games with a 4-digit PIN & `L + R` shortcut, plugin manager, backup manager, core overrides, custom collections, favorites, What's New, game renaming, and daily debug logs.

## Screenshots

| Cartridge | PSish |
|---|---|
| ![Cartridge](screenshots/cartridge.jpg) | ![PSish](screenshots/psish.jpg) |
| **Deckish** | **Flixish** |
| ![Deckish](screenshots/deckish.jpg) | ![Flixish](screenshots/flixish.jpg) |
| **Xish** | **NSWish** |
| ![Xish](screenshots/xish.jpg) | ![NSWish](screenshots/nswish.jpg) |

## Views

- **PSish:** PS5 style row with big covers.
- **Deckish:** wide, Steam Deck style row.
- **Flixish:** cinema-dark streaming UI with hero artwork showcase and fullscreen idle background.
- **Cartridge:** custom-made 3D cartridges and discs with studio themes, wobble physics, and insert animation/sound.
- **Xish:** grid with categories.
- **NSWish:** carousel with a top bar and a grid.

You can change the view, the theme, the cover shape, the background, and the plugins in the settings menu.

## Changes in v0.6.9

- **Adrenaline 8.1.0 support (#23):** Auto-detects and updates modules for Adrenaline v7, 8.0.2, and 8.1.0 (credits: [RetroFlow Adrenaline Launcher](https://github.com/jimbob4000/RetroFlow-Launcher) by jimbob4000, [AdrenalineBubbleManager](https://github.com/ONElua/AdrenalineBubbleManager) by ONElua & [shoui520](https://github.com/shoui520), and Adrenaline by [TheOfficialFloW](https://github.com/TheOfficialFloW/Adrenaline) & [isage](https://github.com/isage/Adrenaline)).
- **Theme UI sounds:** Custom navigation and select sounds for PSish, DECKish/Flixish, Xish, and NSWish, with a toggle and volume slider in **Settings > Audio**.
- **Clean layout & NSWish (#24):** Hide Recently Played, button hints, or game counter in PSish/Xish with dynamic PSish logo scaling, plus Switch-style NSWish icons, solid highlight ring, and improved circle scrolling.
- **Fixes (#15):** Custom collection covers, PSish Grid cover updates, Cartridge playtime & Game Gear cart size, Details D-pad nav, updated Guide, and sleep/GPU stability.

See `CHANGELOG.md` for full details and previous releases.

## Install

1. Download the latest `modernflow_v*.vpk` from the [Releases](https://github.com/Eurycake/Modernflow/releases) page and copy it to the Vita (for example to `ux0:`).
2. Open the file in VitaShell to install.

The Vita must run HENkaku / h-encore. The app needs no other files.

## How Launching Works

- **PS Vita games & apps:** launched directly by Title ID.
- **Emulators:** launched directly via `psgm:play` URI arguments ([RetroArch](https://github.com/libretro/RetroArch), [Emu4Vita++](https://github.com/noword/Emu4VitaPlus), [DaedalusX64](https://github.com/Rinnegatamante/DaedalusX64-vitaGL), [Flycast](https://github.com/Rinnegatamante/flycast-vita), [DSVita](https://github.com/Grarak/DSVita), [Azahar](https://github.com/Grarak/azahar), [FAKE-08](https://github.com/jtothebell/fake-08), [ScummVM](https://github.com/scummvm/scummvm), and [EasyRPG](https://github.com/EasyRPG/Player)), or via `ux0:data/rebox/rbx_game` (full ROM path supported on v1.3.0+) for [ReBOX](https://github.com/Reyanon/ReBOX/releases).
- **PSP & PS1 games (Adrenaline):** ModernFlow bundles `RetroFlow Adrenaline Launcher.vpk` (Title ID `RETROLNCR`, from [jimbob4000/RetroFlow-Launcher](https://github.com/jimbob4000/RetroFlow-Launcher), MIT) and the Adrenaline Bubble Booter modules for **Adrenaline v7**, **8.0.2**, and **8.1.0** (from [ONElua/AdrenalineBubbleManager](https://github.com/ONElua/AdrenalineBubbleManager), [shoui520](https://github.com/shoui520), [TheOfficialFloW/Adrenaline](https://github.com/TheOfficialFloW/Adrenaline), and [isage/Adrenaline](https://github.com/isage/Adrenaline), GPL-3.0) so you can launch PSP and PS1 games without creating separate LiveArea bubbles for every game. ModernFlow writes the game path and Adrenaline settings to `boot.bin` and hands off to `RETROLNCR` > **Adrenaline** (`PSPEMUCFW`). You can install it from **Settings > Scanning & Emulators**, or when prompted on first PSP/PS1 launch.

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

Pack the VPK:

```
node tools/pack_vpk.js
```

Result: `build/modernflow.vpk`.

The Makefile does the same steps when `make` and `python` are installed.

## Credits & Licenses

ModernFlow is licensed under the **MIT License** ([LICENSE](LICENSE)).

### Inspirations & Core References
- **RetroFlow Launcher**: [jimbob4000](https://github.com/jimbob4000/RetroFlow-Launcher) | MIT License
- **HexFlow Launcher**: [VitaHEX-Games](https://github.com/VitaHEX-Games/HexFlow-Launcher) | MIT License
- **VitaShell** (PAF / promoter & file-handling reference): [TheOfficialFloW](https://github.com/TheOfficialFloW/VitaShell) | GPL-3.0
- **UI Sounds**: AI-made

### Bundled Third-Party Code (`third_party/`)
- **BearSSL 0.6** (`third_party/bearssl/`, `build/libbearssl.a`): [Thomas Pornin](https://github.com/BearSSL/BearSSL) | MIT License
- **stb_vorbis** (`third_party/stb_vorbis.c`): [Sean Barrett](https://github.com/nothings/stb) | Public Domain / MIT License
- **stb_dxt** (`third_party/stb_dxt.h`): [Fabian "ryg" Giesen / Sean Barrett](https://github.com/nothings/stb) | Public Domain / MIT License
- **vitaGL** *(DXT1 Morton swizzle logic in `src/platform/dxt_cache.c`)*: [Rinnegatamante](https://github.com/Rinnegatamante/vitaGL)
- **CoverFlowVita** *(DXT1 1-bit cutout block encoder in `src/platform/dxt_cache.c`)*: [Swaggheavyy](https://github.com/Swaggheavyy/CoverFlowVita)
- **ValCover Weak Stub** (`third_party/valcover/`): [Fanatiikon](https://github.com/Fanatiikon/vita-auto-launcher) | Bundled stub for optional ValCover integration
- **VitaSDK & vita-headers**: [VitaSDK](https://github.com/vitasdk/vita-headers) | MIT License
- **vita2d**: [xerpi](https://github.com/xerpi/vita2dlib) | MIT License

### Supported External Emulators *(not bundled in VPK)*
- **[RetroArch](https://github.com/libretro/RetroArch)** (libretro)
- **[Emu4Vita++](https://github.com/noword/Emu4VitaPlus)** (noword)
- **[ReBOX](https://github.com/Reyanon/ReBOX)** (Reyanon, special thanks for adding `rbx_game` and full-path launch support)
- **[DaedalusX64-vitaGL](https://github.com/Rinnegatamante/DaedalusX64-vitaGL)** (Rinnegatamante)
- **[Flycast Vita](https://github.com/Rinnegatamante/flycast-vita)** (Rinnegatamante)
- **[DSVita](https://github.com/Grarak/DSVita)** (Grarak)
- **[Azahar](https://github.com/Grarak/azahar)** (Grarak)
- **[FAKE-08](https://github.com/jtothebell/fake-08)** (jtothebell)
- **[ScummVM](https://github.com/scummvm/scummvm)** (ScummVM Team)
- **[EasyRPG Player](https://github.com/EasyRPG/Player)** (EasyRPG Team)
