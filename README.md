# ModernFlow

ModernFlow is a native launcher for the PlayStation Vita. It scans your games,
shows them as a cover grid with four view styles, and launches them.

- Version: v0.5.1
- Title ID: `MODFLWC01`
- App version in the VPK: `00.51`
- Language: C, built with VitaSDK

## Views

- **PSish** - PS5 style row with big covers.
- **Deckish** - wide, Steam Deck style row.
- **Xish** - grid with categories.
- **NSWish** - carousel with a top bar and a grid.

You can change the view, the theme, the cover shape, the background and the
plugins in the settings menu.

## Install

1. Copy `modernflow-v0.5.1.vpk` to the Vita (for example to `ux0:`).
2. Open the file in VitaShell.
3. Accept the overwrite if an older ModernFlow is installed.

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

- Fanatiikon for Vita Auto Launcher and ValCover.
- The VitaSDK, vita2d, BearSSL, stb and mpg123 projects.
