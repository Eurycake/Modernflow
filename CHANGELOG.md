## v0.6.9 - 2027-01-02

### What's New
- **Adrenaline 8.1.0 support (#23):** Auto-detects and updates modules for Adrenaline v7, 8.0.2, and 8.1.0 (credits: [RetroFlow Adrenaline Launcher](https://github.com/jimbob4000/RetroFlow-Launcher) by jimbob4000, [AdrenalineBubbleManager](https://github.com/ONElua/AdrenalineBubbleManager) by ONElua & [shoui520](https://github.com/shoui520), and Adrenaline by [TheOfficialFloW](https://github.com/TheOfficialFloW/Adrenaline) & [isage](https://github.com/isage/Adrenaline)).
- **Theme UI sounds:** Custom navigation and select sounds (AI-made) for PSish, DECKish, Flixish, Xish, and NSWish, with a toggle and volume slider in **Settings > Audio**.
- **Clean layout & dynamic logos (#24):** Hide Recently Played, button hints, or game counter in PSish and Xish (**Settings > Theme & Layout**) to show more background; PSish logos now scale to fill the extra space.

### Fixes & Improvements
- **NSWish:** Switch-style icons, solid highlight ring, better circle scrolling.
- **Covers (#15):** Fixed custom collection covers and PSish Grid cover/crop updates.
- **Cartridge:** Fixed playtime and Game Gear cart size.
- **UI & Stability:** Fixed Details D-pad navigation, updated Guide, better sleep/GPU stability.

## v0.6.8 - 2026-12-30

### What's New
- Added an on-demand **Check Size** button in Game Details > Info for Vita apps and folder-based games, running asynchronously on a low-priority thread and saving results to `game_sizes.dat`.

### Fixes
- Fixed game renaming freezing/stuttering and losing assigned artwork. Renames now update only the display title and sort order in place, while keeping the original title/identifier for artwork lookups, downloads, and RetroFlow import.
- Fixed category overrides not keeping original title and rename entries in sync across category moves, and added a cross-system guard in `cache_original_title()`.
- Updated Sega Game Gear cartridge cutout and plastic mask to follow the shell's molded top corners.
- Fixed alphabetical sorting in per-system categories ignoring custom renamed titles on startup and after RetroFlow import.
- Fixed GPU crashes when browsing large libraries in Cartridge view by syncing deferred texture frees and increasing CDRAM headroom.

## v0.6.7 - 2026-12-30

### What's New
- **Theme-native menus:** Popups, pickers, keyboard, phone QR, and PIN keypad now match each theme with consistent spacing, smoother open/glide animations, and proper PSish checkboxes.
- **PSP / PS1 `EBOOT.PBP` & disc IDs (Issue #15):** Reads titles and disc IDs from PBP headers and migrates existing entries with their favorites, collections, renames, overrides, art, and crops.
- **`ur0:` in Drive Select:** Added `ur0:` to the storage browser for scanning ROMs.
- **Bulk download auto-continue:** Error popups during bulk artwork downloads now auto-continue after 3 seconds (D-pad pauses the timer).

### Improvements
- **Smoother scrolling & menus:** Vertical fast-scroll gating in grid mode, skipped hidden Flixish background behind grid, cached playtime/size behind settle gates, and cached dropdown widths, Xish tabs, plugin settings, Adrenaline folders, and PIN state.
- **Cleaner scans & lighter saves:** Excluded non-ROM/arcade media folders during scans, skipped duplicate SteamGridDB wide-cover downloads, dirty-only crop saves, Cartridge crop "Square" target, and removed unused SFX and dropdown row stagger.

### Fixes
- Fixed RetroFlow import for custom collections, renamed games (including quotes in titles), and `rom_directories.lua`, with batched writes for faster importing.
- Fixed PBP icon offsets, duplicate PBP entries, and non-game PS1 PBPs.
- Fixed HexFlow "Unavailable" covers on arcade systems (FBA 2012, MAME 2003 Plus, MAME 2000, Neo Geo, with Neo Geo fallback for FBA).
- Fixed unselected "Start Download" highlight and tapping the favorites heart doing nothing / dropping to ~11 FPS.
- Fixed plugin auto-launch conflicts, ReBOX launch error reporting, rapid collection overwrites, partial failed downloads, stuck "Loading" descriptions, DXT `.tmp` races, PNG error leak, and What's New large-library sizing.
- Fixed touch hitboxes (empty lists, Cartridge, NSwish, PSish, Xish/Cartridge "Show Info", Cartridge slide menu, skin dropdown outside-tap, disabled keyboard keys), Cartridge slider Left key, Plugins footer hints, grid row/scroll bugs, custom sort bounds, X/O swap hint states, and Game Backgrounds cover fallback.

## v0.6.6 - 2026-12-29

### What's New
- **Hidden Games & PIN lock:** Replaced the old "Show hidden games" toggle with its own **Hidden Games** category (**Settings > Library & Categories > Hidden Games**), plus an optional **Hold `L + R`** shortcut *(@mxia1, PR #14, #18)*. You can set a 4-digit PIN (saved in `ux0:/data/ModernFlow/hidden_pin.txt` just in case you forget it), and it locks itself again when you back out, switch categories, sleep, or restart.
- **RetroFlow & local RetroArch covers:** ModernFlow now pulls covers and backgrounds straight from your existing RetroFlow folders across all systems, and also checks your local RetroArch thumbnails (`Named_Boxarts` and `Named_Snaps`) so you don't have to download them again.

### Improvements
- **Way smoother & faster:** Cleaned up startup and scrolling stutters, got rid of the freezes when launching or hiding/unhiding games, freed up ~1.6 MB of RAM, and sped up artwork lookups and bulk downloads.
- **Square covers in Cartridge Details:** Swapped the unused Background option for **Square** covers (with crop and "This theme only / All themes") since Grid View actually uses them.
- **Recently Played cap:** Cut the Recently Played list down from 50 games to 15.

### Fixes
- **Hidden games leaking out:** Hidden games won't sneak into Recently Played, DECKish/Flixish Homebrews and System Apps shelves, Favorites counts, or What's New anymore *(@mxia1, PR #14, #19)*.
- **Blank covers & manual picks:** Covers you pick manually actually stick now instead of slipping back to Auto, "Apply to all themes" cleans up older overrides, and missing or broken covers fall back cleanly instead of showing up blank.
- **Wrong cart in Recents:** Games you moved to another system category now show the right cartridge in Recently Played.
- **`tai/config.txt` backups:** Fixed missing line breaks in `tai/config.txt` backups when changing plugins, and ModernFlow won't touch `config.txt` if the backup fails *(@mxia1, PR #14, #17)*.

## v0.6.5 - 2026-12-28

### What's New
- **Libretro artwork source:** Added Libretro Thumbnails as a built-in cover source with region-aware matching (`USA`, `EUR`, `JPN`), fast local index caching, and full-repo streaming for large retro libraries.
- **Easy RetroFlow migration:** Added a one-tap migration option to reuse your existing RetroFlow covers, backgrounds, favorites, and settings without duplicating files.
- **Visual Artwork Picker:** Preview and select multiple covers, wide covers, backgrounds, logos, and cartridge/disc art side by side before downloading, with custom title search and background preview loading.
- **QR code SteamGridDB key setup:** Scan a QR code from your phone to paste your SteamGridDB API key on a mobile-friendly page with live Vita connection status.
- **Default Media tab:** Added a quick-launch Media shortcut across all 6 themes (PSish top bar, Xish top bar and grid sidebar, NSwish dock, and DECKish/Flixish/Cartridge START menus).
- **Multi-folder ROM scanning & per-system rescan:** Add or replace multiple ROM folders per system (with subfolder scanning on individual systems), plus a **PlayStation (PS1)** RetroArch vs. Adrenaline note and a read-only **PSP** Adrenaline directory view.
- **Daily debug logs:** Moved debug logs into `ux0:/data/ModernFlow/logs/` with one file per day (`debug_YYYY-MM-DD.txt`).

### Improvements
- **Native PS Vita Music app support:** Audio ports now release cleanly when ModernFlow BGM is off or paused, so playback from the native PS Vita Music app keeps playing uninterrupted.
- **Unified Portrait & Square Crop & Adjust:** Portrait (`2:3`) and Square (`1:1`) crop previews now show the full image with a shaded outer mask, framed crop box, Stretch to Fill toggle, direct pan direction, and full wide-edge panning just like Wide and Background crop modes.
- **Smoother scrolling:** Capped uncached SD card artwork checks during scrolling and boot texture bursts to reduce frame stutters.
- **Full folder paths in settings:** Long ROM directory paths now fit cleanly without cutting off on any theme.
- **Offline game descriptions:** Cached offline misses in memory so browsing without Wi-Fi stays fast without repeated lookup retries.

### Fixes
- **HexFlow artwork loading:** Fixed Homebrew covers pointing to the empty `Covers/HOMEBREW/` folder (now uses `Covers/PSVita/`), added cached index matching for PS1 and Retro HexFlow covers, fixed PSP `Named_Snaps` Title ID lookups, added PNG interlace handling, and made rescans preserve downloaded alternate-source covers.
- **Japanese font & localization:** Switched Japanese (`JA`) to SawarabiGothic to fix missing kanji (such as `検索`), and updated all 22 language packs with zero missing glyphs.
- **Adrenaline `uma0:/pspemu` scanning:** Fixed an off-by-one drive index bug when scanning PSP/PS1 games on `uma0:`.

## v0.6.4 - 2026-12-26

Apparently most of you hated the loading screen, so I removed it. Covers now load as you scroll, so browsing stays mostly 60 FPS with occasional dips to 30-50 FPS.

- **No more loading screen:** removed the `"Loading games..."` chunk popup on category switches and 200-game boundaries.
- **HD backgrounds & enlarged art are back** (default ON under **Settings > Artwork > HD Backgrounds**). Normal covers stay fast in DXT1, and you can download extra wallpapers separately.
- **Faster startup:** boot only waits for the first visible screen instead of a 200-game chunk.
- **Better preloading:** preloads covers and logos around where you stop (`24` ahead/behind), plus next category (`20`), previous category (`12`), and Recents (`8`).
- **Smoother scrolling:** slower max scroll speed (`115 ms` repeat, smaller touch fling), skipped disk lookups and heavy preloading while scrolling, `2 ms`/frame idle preload budget, `4` worker threads, and `40 MB` VRAM cap.

## v0.6.3 - 2026-12-25

### What's New
- **ReBOX v1.3.0 full-path launch:** Launch arcade games from any ROM folder without moving or copying files into ReBOX's folder.
- **Set default cartridge art** (Cartridge > Settings > Artwork): Pick a default look per category (`Square`, `Portrait`, `Background`, `Wide`, `Cart Art`, or `Reset to Auto`), applying to unset games or all games.
- **Game backgrounds as cartridge labels:** Available per category and per game.
- **Faster restarts & saving:** Saved artwork path indexing (`art_index`), smart Wide artwork fallback, and faster Details/artwork saves.
- **Clearer Crop & Adjust:** Dimmed cropped-out edges with an accurate preview box and fixed panning past the edge.

### Fixes
- Fixed the GPU crash and wrapped text stall inside Game Details.
- Fixed background flickering during chunk loading popups on Flixish and Deckish.
- Fixed the ~11 second freeze on Deckish startup and when closing Details.
- Fixed duplicate games from overlapping ROM folders and safer PSP/PS1 scanning.

## v0.6.2 - 2026-12-22

I sacrificed my balls to make this update possible, and my wife is not happy.

### What's New
- **Fast DXT1 texture cache:** Artwork is now cached as hardware-compressed DXT1 files in 256 subfolders for much faster loading and smoother scrolling on large libraries. Oversized backgrounds are automatically resized to `960px` wide when cached without touching original files.
- **Per-theme chunk loading:** Each theme only loads the artwork it actually uses (wide tiles on Deckish/Flixish, skipping unused logos on Xish/NSWish, skipping unused backgrounds on Cartridge). Small categories (`<= 40` games) and already-cached chunks open without a blocking loading popup, and the next chunk's paths are checked silently in the background.
- **In-memory directory index:** Speeds up first-visit artwork lookups after restart using compact 8-byte filename hashes.
- **Faster startup:** Startup waits only for visible opening games instead of the full off-screen preload queue.
- **Lightweight debug logging:** Added compact `chunk_load:` and `frame_spike >= 250ms` summary lines when Debug Log is enabled.

### Fixes & Improvements
- **Homebrews & Cartridge caching:** Enabled DXT1 caching for `sce_sys/` and `appmeta/` LiveArea art to prevent Homebrew VRAM thrashing, and shared `.mfd` hashes across Cartridge mode (`?lr`), `Build Fast Cache`, and downloads.
- **Game counter & What's New badge:** Repositioned the `1/120` counter on Deckish (next to title), PSish (bottom right above hints), and Cartridge (lower right above game name). The What's New badge on Deckish now shows the true total number of new games while keeping the tab capped at 20.

- Version bumped to `v0.6.2` (`00.62` in `param.sfo`).

## v0.6.1 - 2026-12-21

Hotfix release for `v0.6.0`.

### Fixes
- **Startup Category:** Fixed **Startup Category** (such as **Recently Played**) resetting back to **All** on launch when unplayed games remained in `new_games.dat`. Newly added games now only trigger startup focus on the scan they are added, and non-`All` startup categories are never overridden.

- Version bumped to `v0.6.1` (`00.61` in `param.sfo`).

## v0.6.0 - 2026-12-21

Bumped from `v0.5.7` to `v0.6.0` because this release introduces major new features and redesigns alongside stability fixes, not just a minor patch.

### What's New
- **ReBOX arcade & core switching:**
  - Added direct arcade ROM launching into [ReBOX](https://github.com/Reyanon/ReBOX/releases) (v1.2.0+) via `ux0:data/rebox/rbx_game` for FBA, MAME 2003+, MAME 2000, and Neo Geo.
  - Added a `Core:` option inside each game's Details menu under the `Category` tab across all themes, with a themed popup to apply the core to **This game only** or the **Whole category**.
- **Auto-detect ROM folders:**
  - Added **Auto-Detect (All Subfolders)** as the first option in **Game directories**. Pick a single root folder and ModernFlow scans up to 4 subfolders deep and categorizes ROMs automatically.
- **Artwork downloads & per-theme artwork:**
  - Added **per-category artwork download** — after selecting an artwork type in Settings, choose **All** or any non-empty console category, Favorites, Recently Played, or Collection.
  - Added a two-field themed **Download Artwork** popup with an editable **Search Name** and fuzzy-matched **Game System** field using the theme's keyboard and palette.
  - Added per-theme scoping for Portrait, Background, and Enlarged artwork with a themed **This theme only / All themes** modal.
- **Recents everywhere & Last Played startup:**
  - Enabled **Recently Played** across all 6 themes and in **Startup Category**.
  - Added **Last Played Game** to **Startup Category** to reopen directly on the last game you played.
- **Built-in debug log:**
  - Added a dedicated **Debug log** page under **System Preferences** (`ux0:/data/ModernFlow/debug_log.txt`, off by default, themed for light/dark mode) to capture scans, folder browsing, frame spikes, and GPU stalls.
- **Plugins page redesign:**
  - Added direct ON/OFF toggles for installed plugins with `ur0:/ux0:tai/` detection, dimmed/skipped uninstalled entries, mutual exclusion across return-to-launcher plugins, and separate **Configure App** buttons.
- **Languages:**
  - Re-enabled **Traditional Chinese** (`CN_T`) and **Simplified Chinese** (`CN_S`), and added 42 new localized menu labels across all 22 `.mfl` language packs.

### Fixes
- **Stability & performance:**
  - Lowered the texture cache budget (`88 MB` to `48 MB`) and capped active cover preloading (`128`) for safer memory headroom and fewer out-of-memory crashes.
  - Replaced `memmove()` in `async_tex_preload()` with an `O(1)` FIFO ring queue to reduce stuttering on large libraries.
  - Added live progress reporting and debug log breadcrumbs to PSP/PS1, all ROM category scanners, and Auto-Detect scanning, plus tightened CSO offset-table limits (`2,000,000` to `524,288` blocks).
  - Fixed **Auto-Detect** ROM folder saving/loading (`AUTO_MIXED`), enabled subfolder scanning (up to 4 levels deep) across all ROM categories, and added content/header validation for `.md` (Genesis/Mega Drive), `.col` (ColecoVision), `.vec` (Vectrex), and `.zip` archives plus arcade database lookup so non-ROM files are skipped without hardcoded paths.
  - Made **Uninstall** on non-Vita/PSM games (ROMs, PSP, PS1, etc.) remove only the launcher entry without deleting files from storage.
  - Fixed the blank first-boot splash box (missing text before language loading) and added an inline **O** cancel hint during initial setup artwork downloads.
- **Languages & fonts:**
  - Fixed blank language names in the dropdown (such as **한국어**) with per-option font rendering.
  - Kept English text and keyboard keys sharp via `FONT_MAIN` when Japanese, Chinese, or Korean is active.
  - Matched **Flixish** and **Cartridge** font sizes (Settings sidebar, Cartridge rows, START menu list, Game Details) closer to **PSish** and **DECKish**.
- **Themes & UI layout:**
  - General UI, alignment, scrolling, and light/dark readability improvements across themes and settings menus.
- **Artwork & plugins:**
  - Fixed renamed games pulling wrong SteamGridDB artwork (no fallback to Title ID DB or `param.sfo`).
  - Fixed LaunchBox disc/cartridge platform matching with expanded card parsing and platform verification.
  - Restored full asset preloading when switching themes.
  - Fixed **Vita Auto Launcher** detection (`VALC00001`).

- Version bumped to `v0.6.0` (`00.60` in `param.sfo`).

## v0.5.7 - 2026-12-19

Fixes heavy stuttering and freezes on large game libraries.

### Fixes
- **Cartridge:** Scrolling is smooth again. Per-tile crop and art-source lookups are cached instead of being rebuilt every frame, and preloading is back to the v0.5.5 behaviour.
- **Flixish:** Fixed the freeze after a large scan. The "What's New" list was rebuilt several times per frame, so that tab is removed and Flixish now opens on Recents.
- **Flixish:** Removed the unused bottom row, which still rebuilt its list every frame.
- **Flixish:** Top category tabs are built once and only refreshed after a settings change, a theme or start-category change, or a rescan.
- **DECKish:** "What's New" is cached and shows at most the 20 newest games. Older new games stay in your library.

Special thanks to u/No_Bar3550 for testing this on his PS Vita with his extensive game collection. His feedback made this fix possible.

- Version bumped to `v0.5.7` (`00.57` in `param.sfo`).

## v0.5.6 - 2026-12-19

### Crop & Adjust / Artwork
- Crop & Adjust now applies across all views, uses readable button hints on light themes, and the artwork page follows Cartridge theme colors.

### Cartridge
- Full cart-art picker; `Download All` includes cart art and asks before replacing existing art.
- System apps never use custom cart art or receive art downloads.
- Removed transparency effects and adjusted the PS Vita cartridge label offset.
- Keyboard now uses the Deckish layout with proper contrast.
- Fixed a crash when switching to the Cartridge theme.

### Boot & Performance
- Cartridge now uses the PSish boot animation with faster, lighter preloading.
- PSVita Settings launches directly.

### Text & Keyboards
- Real fonts rendered for every size so text is no longer blurry.
- Fixed the Shift key on all keyboards so Shift applies to a single character while Caps stays on.
- General UI optimizations.

### Plugins
- `Return to Launcher`, `Vita Auto Launcher`, and `Black cover` (`ValCover`) are no longer bundled in the VPK. Their developers keep updating and improving them, so it makes more sense to use their latest releases directly. Selecting one in ModernFlow now opens the installed companion app. `Modernflow Return`, `AutoBoot`, and `BetterTrackPlug` are still bundled.

- Version bumped to `v0.5.6` (`00.56` in `param.sfo`).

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
