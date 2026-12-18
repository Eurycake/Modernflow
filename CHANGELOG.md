# Changelog

## v0.5.5 - 2026-12-18

- Added per-theme cartridge artwork sources and crop settings, preventing Cartridge changes from affecting other themes.
- Improved download progress for LaunchBox cartridge art, including stage reporting and cancellation.
- Saved "Show Info in Main Screen" separately for each game across every theme.
- Fixed Crop & Adjust support in PSish, Xish, and NSWish.
- Fixed Deckish Artwork tab spacing and Cartridge category visibility checkboxes.

## v0.5.4 - 2026-12-15 through 2026-12-18

### Themes and navigation

- Added the Flixish cinema-style theme and expanded Cartridge theming, layouts, and navigation.
- Improved DECKish, Xish, NSWish, and Flixish menus, grids, controls, category navigation, and keyboard behavior.
- Added thematic keyboard support, smooth transitions, glide highlights, and X/O button-layout handling.
- Added cross-theme category visibility and grid category synchronization.

### Cartridge rendering

- Added a 3D cartridge and disc view with theme-aware lighting, dimensions, thickness, wall lines, and textured surfaces.
- Added support for all cartridge and disc shapes, including accurate label, recess, front, back, and bottom artwork.
- Added cartridge wobble, scroll physics, launch and insert animations, randomized idle motion, and finite scrolling for small libraries.
- Fixed cartridge masking, cutting, plastic/metal tinting, and side-wall shading.

### Artwork and cropping

- Added LaunchBox Cart/Disc artwork downloading.
- Added per-artwork source selection and `Crop & Adjust` support for cartridge labels, covers, backgrounds, and logos.
- Added zoom, pan, fit/stretch, center, and live 3D crop previews.
- Added Cartridge-only artwork controls and saved per-game crop settings.
- Fixed cartridge artwork alignment and full-front/label rendering.

### Plugins and launch behavior

- Updated plugin management and conflict handling.
- Fixed ModernFlow and ModernflowReturn launch and return behavior.
- Improved PS Vita Settings, Store, Files, and system-app launch routing.
- Added RetroFlow Adrenaline launcher installation support.
- Fixed plugin and system-app crash and compatibility issues.

### Games and assets

- Fixed renamed-game artwork lookup using original-title records.
- Improved metadata caching, preloading, texture uploads, and memory management.
- Added playtime and cartridge insert sound effects.
- Added backup and restore support for artwork sources and custom asset folders.

### Build

- Improved Linux and Vita build tooling and VPK packaging.
- Fixed PNG/setjmp compatibility and linker layout issues.
- Updated app version to `00.54`.

## v0.5.3 - 2026-12-14

- Added themed in-app keyboards for PSish, DECKish, NSWish, Xish, and cartridge-compatible input behavior.
- Added highlight glow, shimmer, smooth menu transitions, and cover glide animations.
- Added NSWish Software/Groups navigation, category browsing, filtering, search, and group management.
- Added smooth PSish cover and grid motion and DECKish top-search navigation.
- Preserved artwork for renamed games through original-title tracking.
- Improved memory use, texture preloading, and category cover loading.
- Updated app version to `00.53`.

## v0.5.2 - 2026-12-12

- Fixed the RetroFlow Adrenaline Launcher installer.
- Updated VitaShell PAF launch arguments and package extraction/promoter behavior.
- Improved installer loading, extraction, promotion, and retry handling.
- Updated app version to `00.52`.

## v0.5.1

- No separate release entry was recorded in this changelog.

## v0.5.0 - 2026-12-11

### Interface and themes

- Added background transitions, per-theme cover size and highlight zoom settings, and cover-shape options.
- Improved PSish, DECKish, Xish, NSWish, and main-grid layouts.
- Added smoother animations, boot masks, loading behavior, and texture preloading.
- Improved in-app text entry, theme-aware keyboards, button hints, and X/O swap behavior.

### Plugins and launchers

- Added plugin management for Modernflow Return, Vita Auto Launcher, ValCover, BetterTrackPlug, AutoBoot, and Return to Launcher.
- Added staged plugin changes and restart handling.
- Improved app, game, emulator, RetroArch, and system-app launch behavior.
- Fixed plugin conflicts, plugin repair, launch requests, and return-to-launcher behavior.

### Scanning and artwork

- Added live artwork download and full-scan progress.
- Added RetroFlow Adrenaline installation and backup/restore progress.
- Improved artwork, cover, background, logo, custom-art, and icon handling.
- Added category and collection management to Game Details.

### Stability and builds

- Fixed boot crashes, setjmp compatibility, PNG loading, texture uploads, and GPU memory use.
- Improved build scripts and VitaSDK compatibility.
- Added the initial `v0.5.0` app build.
