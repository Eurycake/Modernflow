# Changelog

## v0.5.3 - 2026-12-14
- **Highlights & Animations:** Orbiting shimmer and outer halo on cover focus outlines, diagonal cover shine sweep, `0.97×` press-scale pulse, smooth highlight glide in menus/tabs, and `180ms` ease-out menu/dropdown transitions.
- **Themed In-App Keyboards:** Custom keyboards for PSish, DECKish, NSWish, and Xish with Vita button icons, click sounds, symbol/accent pages, and row-based D-pad/stick navigation.
- **PSish:** Game logo rise/fade-in on selection change; shared cover motion and selection between Game Library peek and grid.
- **NSWish:** Navigable Software and Groups header tabs (`L`/`R`), category picker, Filter (`Square`), Search (`Select`), cover-collage group cards (`Rename` / `Pin` / `Delete`), `nsw_card.png` icon, and dark-only styling.
- **DECKish & Xish:** Top search icon reachable with `Up` from DECKish hero view; cached playtime/size/favorite counts; smooth glide on DECKish tabs and Xish category strip.
- **Settings & Core:** Theme & Appearance hides inapplicable options per theme; Back/Cancel clears search results; renamed games preserve original titles (`original_titles.dat`) so artwork stays linked across rescans; deferred texture freeing and 85 MB VRAM cap with outward cover preloading.

## v0.5.2 - 2026-12-12
- Details > Category tab: added "Override Category" and "Add to Collection" with "+ Add New".
- Details > Artwork tab: live download progress for single and batch artwork downloads.
- Settings > Scanning & Emulators: fixed RetroFlow Adrenaline Launcher VPK install stability and progress screen.
- Backup/Restore: now includes artwork folders (`COVERS`, `BACKGROUNDS`, `LOGOS`, `CUSTOM`, `ICONS`) and `art_sources.dat`.
- Swap X/O: applied app-wide across menus, system dialogs, keyboard, button icons, hints, and Recovery Tools.

## v0.5.1 - 2026-12-11
- Added Vita Auto Launcher (`VitaAutoLauncher.suprx`) and Black cover (`ValCover.skprx`) plugin support with per-job conflict handling.
- Added Background Transition modes, per-theme Cover Size, and Highlight Zoom options.
- Faster boot preload and 4x MSAA / smoother rounded edges.

## v0.5.0 - 2026-12-10
- Initial ModernFlow C native release.
