## v0.5.4 - 2026-12-18

What's New:
- New Flixish theme (cinema-dark streaming UI with hero artwork showcase, idle fullscreen background expansion, quick-jump category tabs, and full Settings/Details/Grid integration).
- New Cartridge theme with custom-made 3D cartridges and UMD discs built specifically for ModernFlow (real-life thickness, aligned side ridges/bottoms, smooth anti-aliased vector label cutouts across all 21 cartridge fronts and discs, and cartridge insert animation + sound).
- Keyless LaunchBox GamesDB Cart/Disc artwork downloader (`Cart Art` + `Download Cart/Disc Art`) and `Cart Color` in Details `ARTWORK`.
- Interactive per-game `Crop & Adjust` (D-pad pixel pan, low-sensitivity L-stick pan/zoom, snap-to-center, Auto-Fill/Stretch) in Details `ARTWORK` across all themes.
- `Show Info in Main Screen` toggle in Details `INFO` across all themes (hiding info expands the PSish game logo into the freed space).

What's Fixed:
- Downloaded cover persistence across restarts (`cache_load_all()` `cover_path_local` check so Portrait, Square, and Wide/Enlarged covers in `ux0:/data/ModernFlow/COVERS/` remain detected).
- Category visibility & Grid L/R navigation (main views respect `Edit Category Visibility`, Grid View always shows `Homebrews` and `System Apps`, and L/R matches each theme's grid tab order).
