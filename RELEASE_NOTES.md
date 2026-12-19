# ModernFlow v0.5.7

Fixes heavy stuttering and freezes on large game libraries.

## Fixes
- **Cartridge:** Scrolling is smooth again. Per-tile crop and art-source lookups are cached instead of being rebuilt every frame, and preloading is back to the stock 0.5.5 behaviour.
- **Flixish:** Fixed the freeze after a large scan. The "What's New" list was rebuilt several times per frame, so that tab is removed and Flixish now opens on Recents.
- **Flixish:** Removed the unused bottom row, which still rebuilt its list every frame.
- **Flixish:** Top category tabs are built once and only refreshed after a settings change, a theme or start-category change, or a rescan.
- **DECKish:** "What's New" is cached and shows at most the 20 newest games. Older new games stay in your library.

## Thanks
Special thanks to u/No_Bar3550 for testing this on his PS Vita with his extensive game collection. His feedback made this fix possible.

## Install
Copy `modernflow_v0.5.7.vpk` to your Vita (for example to `ux0:`), then open it in VitaShell to install. Requires HENkaku / h-encore.

Full history: [CHANGELOG.md](https://github.com/Eurycake/Modernflow/blob/main/CHANGELOG.md)
