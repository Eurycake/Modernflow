# ModernFlow

ModernFlow is a native launcher for the PlayStation Vita. It scans your games,
shows them as a cover grid with four view styles, and launches them.

- Version: v0.5.2
- Title ID: `MODFLWC01`
- App version in the VPK: `00.52`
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

## Fixes in v0.5.2

- **Details > Category tab:** now has "Override Category" and "Add to Collection", with a "+ Add New" option.
- **Details > Artwork tab:** "Download All Artwork" now shows real download progress.
- **Settings > Scanning & Emulators:** installing the RetroFlow Adrenaline Launcher VPK no longer hangs or crashes the Vita. It shows an install screen and tells you when it is done.
- **Backup Themes & Settings:** now also backs up the artwork you set.
- **Swap X and O buttons:** now works everywhere in the app.

See `CHANGELOG.md` for all releases.

## Install

1. Copy `ModernFlow v0.5.2.vpk` to the Vita (for example to `ux0:`).
2. Open the file in VitaShell to install.

The Vita must run HENkaku / h-encore. The app needs no other files.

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

## Credits

- **RetroFlow Launcher** — [jimbob4000](https://github.com/jimbob4000) | [Source](https://github.com/jimbob4000/RetroFlow-Launcher)
- **HexFlow Launcher** — [VitaHEX-Games](https://github.com/VitaHEX-Games) | [Source](https://github.com/VitaHEX-Games/HexFlow-Launcher)
- **Return to Launcher** — [jimbob4000](https://github.com/jimbob4000) | [Source](https://github.com/jimbob4000/Vita-Return-to-Launcher) | MIT
- **Vita Auto Launcher** — [Fanatiikon](https://github.com/Fanatiik0n) | [Source](https://github.com/Fanatiik0n/VitaAutoLauncher)
- **ValCover** — [Fanatiikon](https://github.com/Fanatiik0n) | [Source](https://github.com/Fanatiik0n/ValCover)
- **BetterTrackPlug** — [FMudanyali](https://github.com/FMudanyali) | [Source](https://github.com/FMudanyali/BetterTrackPlug)
- **AutoBoot** — [Rinnegatamante](https://github.com/Rinnegatamante) | [Source](https://github.com/Rinnegatamante/AutoBoot)
- **VitaSDK** — [VitaSDK project and contributors](https://github.com/vitasdk) | [Source](https://github.com/vitasdk/vita-headers)
- **vita2d** — [xerpi](https://github.com/xerpi) | [Source](https://github.com/xerpi/vita2dlib)
- **BearSSL** — [Thomas Pornin](https://bearssl.org/) | [Source](https://github.com/BearSSL/BearSSL)
- **stb** — [Sean Barrett](https://github.com/nothings) | [Source](https://github.com/nothings/stb)