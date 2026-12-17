# ModernFlow v0.5.3

## Highlights, Animations & Keyboards
- **Highlight Glow & Shimmer:** Animated orbiting shimmer and soft outer halo on cover focus outlines, diagonal cover shine sweep, and `0.97×` press-scale pulse.
- **Smooth Glide & Menu Transitions:** Smooth highlight glide across settings rows, mini popups, and Game Details tabs/rows, plus `180ms` ease-out menu and dropdown transitions.
- **Themed In-App Keyboards:** Custom full-width, blurred-backdrop keyboards styled for PSish, DECKish, NSWish, and Xish with Vita button icons (following X/O swap), click sounds, symbol/accent pages, and row-based D-pad/stick navigation.
- **Navigation:** Pressing Back/Cancel on the main screen clears search results and returns to the previous category.

## Per-Theme Changes
- **PSish:** Game logos rise and fade in when switching games; Game Library peek and grid share cover motion and selection; Theme Color and Panel Color hidden in Theme & Appearance.
- **NSWish:** Added navigable **Software** and **Groups** header tabs (`L`/`R`), category picker, **Filter** on `Square`, **Search** on `Select`, cover-collage group cards (`Rename` / `Pin` / `Delete` via `Triangle`), new `nsw_card.png` icon, and dark-only styling.
- **DECKish:** Top search icon reachable with `Up` from the hero view; smooth glide on category/store tabs; cached playtime, file size, and favorite counts for smoother scrolling.
- **Xish:** Smooth glide on the category strip; Theme Color and Panel Color hidden in Theme & Appearance.
- **Cartridge:** Inapplicable appearance options hidden in Theme & Appearance (saved values kept).

## Core, Artwork & Performance
- **Renamed Games Fix:** Original titles are preserved (`original_titles.dat`) so covers, backgrounds, logos, and custom art stay linked across rescans and reloads.
- **Memory & Preloading:** Added deferred texture freeing, an 85 MB VRAM cap, and outward category cover preloading.

## Install
Copy `ModernFlow.v0.5.3.vpk` to your Vita, then open it in VitaShell to install.
