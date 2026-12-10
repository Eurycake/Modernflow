# ModernFlow C v0.5.0
**I made this for myself.** There are a lot of good launchers out there already. This is just another slop launcher. Use it if you want, but the originals below are the real thing and are better supported.

ModernFlow C is a native PS Vita game launcher based on **RetroFlow** and **HexFlow**. Title ID: `MODFLWC01`.

---

## Based on

- [**HexFlow Launcher**](https://github.com/VitaHEX-Games/HexFlow-Launcher) by **VitaHEX Games**, the original 3D coverflow launcher.
- [**RetroFlow Launcher**](https://github.com/jimbob4000/RetroFlow-Launcher) by **jimbob4000** (programming/UI: **Sakis RG**), the mod that added the retro systems, emulator integration, Adrenaline launcher, collections, recovery tools and more.
Almost everything in the feature list below comes from their work. **All supported emulators and systems are supported because of RetroFlow.** If you like this, support the originals.

---

## Install

1. Download `ModernFlow v0.5.0.vpk`.
2. Copy it to your Vita and install it with VitaShell. Accept overwrite to update.
3. Launch **ModernFlow**. On first run it scans your library and offers to download artwork.

---

## Features

### Home views

- PSish, Deckish, Xish and NSWish home screens, switchable in settings

### Library

- PS Vita games, homebrew and system apps detected automatically
- ROM scanning for PSP, PlayStation, PlayStation Mobile, N64, SNES, NES, GB/GBC/GBA, DS, 3DS, Sega (Mega Drive/Genesis, Master System, Game Gear, Sega CD, 32X, Dreamcast), Atari (2600/5200/7800/Lynx/ST), PC Engine/TurboGrafx (and CD), Neo Geo, Neo Geo Pocket Color, WonderSwan (and Color), MSX/MSX2, ColecoVision, Vectrex, Commodore 64, Amiga, ZX Spectrum, MS-DOS, MAME 2000/2003 Plus, FBA 2012, ScummVM, PICO-8, EasyRPG
- Favorites, Recently Played, collections, hidden games, category visibility, search, random game
- Editable scan directories and rescan
- Optional Vita cartridge scan

### Artwork

- Covers, backgrounds, logos and descriptions
- SteamGridDB support (API key by keyboard or camera scan)
- Community cover repositories when no key is set
- CRC matching for retro games
- Per-game artwork source choice

### Launching

- Native Vita apps and homebrew
- RetroArch cores with global and per-game core overrides
- Adrenaline (PSP, PS1, PS Mobile) with per-game options
- Emu4Vita, DSVita, ScummVM, PICO-8, EasyRPG, Flycast, DaedalusX64, Azahar

### Customization

- Theme colors, backgrounds, cover shapes, reflection, smooth scrolling
- Sounds and music
- 22 languages

### Extras

- Recovery tools (clear cache, reset config, full reset)
- Built-in help guides
- Built-in plugin management for bundled third-party plugins (see below)

---

## Bundled plugins
ModernFlow includes the following third-party PS Vita plugins. They are separate projects, not written by the ModernFlow author. Their files are bundled so they can be installed and managed from **Settings → Plugins**. Plugin changes may require a Vita reboot.

Plugin | Original author/project | What ModernFlow uses it for

**Return to Launcher** (`return-to-launcher.suprx`) | **jimbob4000** — [Vita-Return-to-Launcher](https://github.com/jimbob4000/Vita-Return-to-Launcher) | Returns to ModernFlow after a game is closed. The bundled plugin includes its own configuration and MIT license.

**BetterTrackPlug** (`BetterTrackPlug.skprx`) | **FMudanyali** — [BetterTrackPlug](https://github.com/FMudanyali/BetterTrackPlug) | Tracks per-game playtime; ModernFlow reads the plugin's records and displays playtime in the launcher. It is a fork of Rinnegatamante's TrackPlug.

**AutoBoot** (`AutoBoot.suprx`) | **Rinnegatamante** — [AutoBoot](https://github.com/Rinnegatamante/AutoBoot) | Can launch ModernFlow automatically when the Vita starts. ModernFlow configures the target title ID as `MODFLWC01`.

**Important:** AutoBoot and Return to Launcher both have startup/launch-redirection behavior. ModernFlow warns when AutoBoot is enabled alongside Return to Launcher's own startup option. Avoid enabling competing startup launch methods at the same time.

### Plugin credits and licenses

- **Return to Launcher** is credited to **jimbob4000** and is distributed with the MIT license included at `assets/payloads/return_to_launcher/LICENSE` (also bundled in the VPK).
- **BetterTrackPlug** is by **FMudanyali**, is based on **Rinnegatamante's TrackPlug**, and is published under **GPL-3.0**. Its upstream project credits **teakhanirons, dots-tb, cuevavirus and Team CBPS** for help; **Electry** for the Adrenaline title-handling code; **ecamci** for assets; and **chinseng85** for icon storage support. See the [upstream repository](https://github.com/FMudanyali/BetterTrackPlug) for its license and full credits.
- **AutoBoot** is by **Rinnegatamante**. The upstream project identifies its license as **Mixed**; see the [source repository](https://github.com/Rinnegatamante/AutoBoot) for the applicable terms.
The bundled plugin binaries remain their respective authors' work. ModernFlow's plugin manager installs/configures them; it does not claim authorship of those plugins.

---

## Build from source
Needs VitaSDK and Node.js.

```
python3 tools/setup_sysroot.py
bash tools/build_native.sh
node tools/pack_vpk.js
```
Output: `build/modernflow.vpk`

---

## Credits

- **VitaHEX Games**: original HexFlow Launcher.
- **jimbob4000**: RetroFlow Launcher, [hexflow-covers](https://github.com/jimbob4000/hexflow-covers) cover database, and the [Return to Launcher](https://github.com/jimbob4000/Vita-Return-to-Launcher) plugin (MIT).
- **Sakis RG**: RetroFlow programming/UI.
- **hamadrehman**: global emulator core overrides (as credited in RetroFlow).
- **FMudanyali**: [BetterTrackPlug](https://github.com/FMudanyali/BetterTrackPlug), based on Rinnegatamante's TrackPlug; see the plugin credits above.
- **Rinnegatamante**: [AutoBoot](https://github.com/Rinnegatamante/AutoBoot) and the original TrackPlug project.
- [**SteamGridDB**](https://www.steamgriddb.com) and [**libretro-thumbnails**](https://github.com/libretro-thumbnails): artwork sources.
- RetroFlow Adrenaline Launcher, VitaSDK, vita2d, BearSSL, stb_vorbis.

## Disclaimer
Not affiliated with Sony, Nintendo, Sega, Microsoft or any other trademark holder. No games are included.
