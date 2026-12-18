## v0.5.5 - 2026-12-18
- Download bar: LaunchBox cart-art step now runs only in `VIEW_CARTRIDGE`, reports progress, and honours cancel (`ui_common.c`, `steamgrid.c`).
- Cartridge-only assets: per-game art sources and crops in Cartridge theme use separate `C~` keys (`config.c`).
- Show info in main screen: now saved per game in `info_hidden.dat` across all themes (`config.c/.h`, `menus_game.c`, `view_*.c`).
- Deckish Artwork tab: tightened row heights/spacing (`dk_art_rect`, `menus_game.c`) to fit the panel.
- Cartridge category visibility: `Edit category visibility` rows now draw checkboxes (`mskin_draw_row`, `menus_skin.c`).
- Crop & Adjust: modal update/draw now runs in PSish, Xish, and NSWish as well (`menus_game.c`).
- Version bumped to `v0.5.5` (`param.sfo`, `menus_settings.c`, `vita_net.c`).

## v0.5.4 Cartridge Insert Sound Effect - 2026-12-18
- Trimmed the uploaded cartridge insertion sound (0.00s–0.85s, 48kHz stereo PCM) to `assets/DATA/cart_insert.wav` and added `audio_play_cart_insert()` in `vita_audio.c`/`.h`, triggered as the cartridge begins inserting down in `view_cartridge.c`.
- Files: `assets/DATA/cart_insert.wav`, `src/platform/{vita_audio.h,vita_audio.c}`, `src/ui/view_cartridge.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Start Menu Custom Store & Files Routing - 2026-12-18
- Fixed Cartridge Start menu `Store` and `Files` items (`ct_menu_activate` in `view_cartridge.c`) to call `ui_launch_default_app_at("store", ...)` and `ui_launch_default_app_at("files", ...)` instead of hardcoding `NPXS10002` / `VITASHELL`.
- Files: `src/ui/view_cartridge.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Boot Cutout Removed & Insert Launch Animation - 2026-12-18
- Removed the zoom-in boot cutout animation from `VIEW_CARTRIDGE` (`view_cartridge.c`, `ui_common.c`, `main.c`).
- Added a 1-spin + insert-down cartridge launch animation (`cart_trigger_launch` / `s_cart_insert_active`) before launching the selected game in `view_cartridge.c`.
- Files: `src/main.c`, `src/ui/{ui_common.c,view_cartridge.h,view_cartridge.c}`, `CHANGELOG.md`, `RELEASE_CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Boot Cutout, Settings Return, Info Toggle & Crop Everywhere - 2026-12-18
- Replaced Cartridge boot veil with a prebuilt 11x9 pixel-heart cutout mask (`view_cartridge_boot_prebuild` / `cart_mask_build` in `view_cartridge.c`), removing mid-frame `ui_free_mask()` (`vita2d_wait_rendering_done()`) that caused `C2-12828-1`.
- Cached `draw_cart_floor()` vignette vertex buffer in `view_cartridge.c` to eliminate 640 per-frame `sqrtf`/`powf` calls.
- Marked `plugin_mark_launch_req()` before `sys_open_settings()` for `NPXS10015` in `launcher.c` so exiting PS Vita System Settings returns to ModernFlow via `ModernflowReturn.suprx` instead of LiveArea.
- Added `showInfoInMain` (`Show_Info_Main` in `config.h`/`config.c`) and a `"Show Info in Main Screen"` toggle in the Details `INFO` tab across all themes (`menus_game.c`), hiding main-view info across `view_psish.c`, `view_cartridge.c`, `view_flixish.c`, `view_deckish.c`, and `view_xish.c` (and expanding PSish game logo height to fill the freed space).
- Added `"Crop & Adjust"` to the Details `ARTWORK` tab for `PSish`, `Xish`, and `NSWish` (`menus_game.c`), adjusting row heights/touch bounds so every theme's Artwork tab includes it.
- Files: `assets/DATA/cart_boot_logo.png`, `src/core/{types.h,config.c}`, `src/scanner/launcher.c`, `src/ui/{ui_common.h,ui_common.c,menus_game.c,view_psish.c,view_cartridge.c,view_flixish.c,view_deckish.c,view_xish.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Flixish Crossfade, Category Visibility & Cartridge Settings Layout - 2026-12-18
- Fixed Flixish expanded-background (`enlp`) pop-in in `ui_common.c` (`s_fx_enl_path` / `s_fx_enl_fade`) so late-finishing async textures still fade in smoothly instead of snapping to full opacity.
- Updated `ui_grid.c`, `view_flixish.c`, and `nsw_groups.c` so `Edit Category Visibility` controls main-view categories across all themes (`ui_carousel_get_tabs` + `config_is_category_visible`), while Grid View always shows both `Homebrews` (`2`) and `System Apps` (`47`).
- Unified Grid View L/R category navigation (`grid_get_tabs_for_style`) with the rendered tab bar across all themes (`draw_cart_grid` horizontal tab scroll + touch hits, `draw_xg_top` tab list parity, `draw_dk_grid_tabs` 64-tab cap, and `handle_grid_tabs_input` L/R handling).
- Removed the redundant top preview title & divider line in Cartridge Settings (`menus_skin.c`) and shifted the sidebar, vertical divider, and settings rows up by 40px.
- Files: `src/ui/{ui_common.c,ui_grid.c,view_flixish.c,nsw_groups.c,menus_skin.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Refined PS Vita Cartridge Top Arch Curve - 2026-12-18
- Refined `vita_card_front.png` and `vita_card_front_plastic.png` label mask top arch (`arch = 0.064`, `x = -0.790..0.790`, `y = -0.682..0.818`) so it sits flush against the Vita cartridge's inner bezel.
- Rebuilt `build/cart_25d.pak`, `build/modernflow.vpk`, and `workspace_9_updated.zip`, and pushed to Vita via USB.
- Files: `assets/cart_25d/vita_card_front*.png`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Rebuild cart_25d.pak in pack_vpk.js & USB Deploy - 2026-12-18
- Fixed `tools/pack_vpk.js` to build `build/cart_25d.pak` from `assets/cart_25d/*` (matching `tools/pack_vpk.py`) so `cart_3d.c` loads the new masked front textures instead of stale unmasked `cart_25d.pak` (which covered `label_tex` and made cutouts appear black).
- Added `cart_25d.pak` copy to `E:\app\MODFLWC01\cart_25d.pak` during USB install.
- Files: `tools/pack_vpk.js`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Anti-Aliased Vector Label Masks & UMD/3DS Alignment - 2026-12-18
- Replaced pixel-threshold label masks with smooth anti-aliased vector masks across all 21 rectangular `assets/cart_25d/*_front.png` and `*_front_plastic.png` textures (arched tops for `VITA`, `N64`, `GG`; bottom-left 45-degree chamfer for `3DS`; clean rounded rectangle for `WSWAN` and all other carts).
- Aligned `PSP_UMD` radial ring (`0.440..0.908`, `dc_y = 0.014`) and `WSWAN` bounds (`-0.860, -0.380, 0.860, 0.660`) in `cart_3d.c`.
- Files: `assets/cart_25d/*_front*.png`, `src/ui/cart_3d.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Native Front-Face Outline Masking for Cartridge Labels - 2026-12-18
- Punched out the exact interior label window (`alpha = 0`) of all 21 rectangular `assets/cart_25d/*_front.png` and `*_front_plastic.png` textures using neighbor-gradient BFS (`cutouts_masked2.png`), preserving curved arches (`VITA`, `N64`), 45-degree chamfered corners (`3DS`), and rounded bezels (`SD`, `GBA`, `NDS`, `GG`, etc.).
- Updated `cart_25d_draw()` in `cart_3d.c` to render rectangular `label_tex` (or matte fallback backing when missing) behind `face_tex` so each cartridge's own front face & outline frames the label cleanly.
- Files: `assets/cart_25d/*_front*.png`, `src/ui/cart_3d.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Crop & Adjust Asset Picker & Exact Inner Bezel Cutouts - 2026-12-18
- Added a dedicated `Crop & Adjust` pill in Details -> `ARTWORK` tab (`open_crop_pick_dd`) so you can pick which asset to crop (`Cartridge Label` in Cartridge theme; `Portrait`, `Square`, `Enlarged` in other themes; plus `Background` and `Title Logo`).
- Restored original `assets/cart_25d/*_front*.png` textures and calibrated `k_25d_specs` in `cart_3d.c` using exact inner-bezel ray detection (`cutouts_exact.png`, e.g. `3DS` `-0.812, -0.733, 0.703, 0.882`, `VITA` `-0.783, -0.680, 0.783, 0.812`, `SD` `-0.846, -0.836, 0.836, 0.336`).
- Files: `src/ui/{cart_3d.c,menus_game.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Visually Verified Cartridge & Disc Cutout Alignment - 2026-12-18
- Visually inspected all 23 `assets/cart_25d/*_front.png` textures and calibrated `k_25d_specs` in `cart_3d.c`:
  - Restored and centered `PSP_UMD` (`0.440, 0.895, 0.000, 0.005`) and expanded `PS1_DISC` (`0.31, 0.97, 0.00, 0.00`) so discs fill the full ring with no extra margin.
  - Matched every rectangular cartridge (`VITA`, `GB`, `GBA`, `NDS`, `NES`, `SNES`, `N64`, `GENESIS`, `NEOGEO`, `3DS`, `GG`, `SMS`, `S32X`, `HUCARD`, `WSWAN`, `NGPC`, `ATARI`, `COLECO`, `FLOPPY`, `SD`, `MICROSD`) to its exact recessed label area.
- Files: `src/ui/cart_3d.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Accurate 3D Cartridge Label Cutout Bounds - 2026-12-18
- Audited every `assets/cart_25d/*_front.png` recess against `k_25d_specs` in `cart_3d.c` and tightened oversized label cutouts (`VITA`, `PSP_UMD`, `PS1_DISC`, `NES`, `SNES`, `NEOGEO`, `3DS`, `SMS`, `HUCARD`, `NGPC`, `SD`, `MICROSD`) so cover art never overflows onto the plastic shell/bezel.
- Files: `src/ui/cart_3d.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Crop Precision, Snap-to-Center & Cartridge-Only Artwork Tab - 2026-12-18
- Added `Center [L+R]` snap-to-middle button & shortcut (`off_x = 0, off_y = 0`) in Crop & Adjust modal.
- Changed D-Pad pan to per-pixel steps (`input_repeated` at `0.0025 / zoom`), lowered L-Stick pan sensitivity (`0.0018 / zoom`), and changed zoom to 1% increments (`0.01f` per press / `-` / `+` tap) with smooth hold acceleration.
- Scoped `Cartridge Art` download, `Cart Color`, `Cart Art`, and `ART_CROP_CART` strictly to Cartridge theme (`VIEW_CARTRIDGE`), and removed `Portrait`, `Square`, and `Enlarged` from the Cartridge theme Details `ARTWORK` tab (`Download`, `BG`, `Logo`, `Cart Color`, `Cart Art`).
- Files: `src/ui/{menus_game.c,menus_settings.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Art Downloader, Source Picker & Multi-Artwork Crop - 2026-12-18
- Added `Cartridge Art (LaunchBox)` download option in Details -> `ARTWORK` -> `Download`, Settings -> `Artwork` -> `Download Artwork`, and `Download: All` (excluding initial startup), plus `ui_download_game_cart()` and `ui_game_cart_art_path()` / `ui_game_cart_label_path()`.
- Added `Cart Art` selector (`Square`, `Portrait`, `Cart/Disc (LaunchBox)`, `Enlarged`, and `Crop & Adjust...`) in slot 7 of Details -> `ARTWORK` tab, wired to `view_cartridge.c`, `view_nswish.c`, and `menus_game.c`.
- Extended `CartLabelCrop` (`config_art_crop_get`/`set`) to all artwork slots (`ART_CROP_CART`, `ART_CROP_PORTRAIT`, `ART_CROP_SQUARE`, `ART_CROP_ENLARGED`, `ART_CROP_BG`, `ART_CROP_LOGO`), applied in 2D cover/BG rendering (`ui_common.c`), and added `[Square] Crop` shortcut on any artwork row in `ARTWORK` tab plus a target switcher inside the Crop & Adjust modal.
- Files: `src/core/{config.h,config.c}`, `src/scanner/steamgrid.h`, `src/ui/{ui_common.h,ui_common.c,view_cartridge.c,view_nswish.c,menus_game.c,menus_settings.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Interactive Cartridge Label Crop & Adjust System - 2026-12-18
- Added per-game `CartLabelCrop` persistence (`cart_crops.dat` via `config_load_cart_crops`, `config_save_cart_crops`, `config_cart_crop_get`, `config_cart_crop_set`) storing `zoom`, `off_x`, `off_y`, and `fit_fill` (Auto-Fill aspect-preserving crop vs Stretch).
- Added `cart_3d_draw_ex()` and `apply_label_uv()` in `cart_3d.c`/`.h` to crop, zoom, and pan downloaded artwork cleanly inside the 3D cartridge/disc label cutout, wired across `view_cartridge.c`, `view_nswish.c`, and `menus_game.c`.
- Added `Crop Label` (slot 7) to the Details `ARTWORK` tab and an interactive **Crop & Adjust Label** live 3D preview overlay (`D-Pad` / `L-Stick` / Touch drag to pan, `L`/`R` to zoom, `Square` to toggle Auto-Fill/Stretch, `R-Stick` to tilt, `Triangle` to reset, `Cross` to save, `Circle` to cancel).
- Files: `src/core/{config.h,config.c}`, `src/ui/{cart_3d.h,cart_3d.c,view_cartridge.c,view_nswish.c,menus_game.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Reverted LaunchBox full-front Cart/Disc replacement - 2026-12-17
- Reverted the LaunchBox `Cart - Front` / full-front 3D replacement (`cart_3d_set_full_front`, `sgdb_download_cart_art` in downloaders/settings) and restored square-cover label mapping (`ui_game_cover_path(..., 2)`). Kept `Cart Color` in the Details `ARTWORK` tab.
- Files: `src/scanner/steamgrid.h`, `src/ui/{cart_3d.h,cart_3d.c,ui_common.c,view_cartridge.c,menus_game.c,menus_settings.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Full-front Cart/Disc 3D replacement & aligned back/sides/bottom - 2026-12-17
- Switched `sgdb_download_cart_art()` back to authentic LaunchBox `Cart - Front` / `Disc` scans.
- Added `cart_3d_set_full_front()` in `cart_3d.c`: when a `_cart` scan is loaded, it replaces the entire front face of the 3D cartridge/disc (no nested cart-inside-cart), samples its perimeter color (unless a custom Cart Color is set) so the 3D back, side walls, and bottom align and match it, and preserves custom Cart Color tinting.
- Files: `src/scanner/steamgrid.c`, `src/ui/{cart_3d.h,cart_3d.c,ui_common.h,ui_common.c,view_cartridge.c,menus_game.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 LaunchBox cartridge label art uses Box - Front (no plastic shell) - 2026-12-17
- Updated `sgdb_download_cart_art()` so cartridge systems fetch LaunchBox `Box - Front` / `Fanart - Box - Front` (clean artwork without the physical plastic shell around it), while disc systems (`PSP`/`PS1`) continue to fetch `Disc` art.
- Files: `src/scanner/steamgrid.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 LaunchBox Cart/Disc artwork downloader & Artwork tab updates - 2026-12-17
- Added `sgdb_download_cart_art()` (no API key, no login) using LaunchBox GamesDB (`gamesdb.launchbox-app.com` -> `images.launchbox-app.com`) to download physical `Cart - Front` and `Disc` art (`_cart.png`/`.jpg`), wired to `ui_game_cart_art_path()` for Cartridge 3D rendering.
- Game Details `ARTWORK` tab: added `Cart/Disc: LaunchBox`, `Download Cart/Disc Art` in the Download dropdown, and moved `Cart Color` from `OPTIONS` to `ARTWORK`.
- Download All (`ui_download_game_all()` and `ui_download_all_missing_artwork(0)`) now includes Cart/Disc art; Settings -> Artwork -> `Download Artwork` now includes `Cart/Disc Art`. Initial startup artwork setup (`mode == 5`) is unchanged.
- Files: `src/scanner/{steamgrid.h,steamgrid.c}`, `src/ui/{ui_common.h,ui_common.c,view_cartridge.c,menus_game.c,menus_settings.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge randomized wobble bob directions - 2026-12-17
- Each scroll step now picks new random X/Y bob and pitch/yaw wobble directions (`s_wobble_px`, `s_wobble_py`, `s_wobble_dx`, `s_wobble_dy`) so the cartridge bobs in varied directions as you scroll.
- Files: `src/ui/view_cartridge.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge gravity pendulum scroll wobble - 2026-12-17
- Added damped gravity-pendulum wobble physics (`g_ui.cart_tilt` + `s_cart_tilt_vel` spring/damping) when scrolling through Cartridge items, driving roll (`rz`), yaw/pitch (`ry`/`rx`), and subtle vertical gravity bob (`c_cy`).
- Files: `src/ui/view_cartridge.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Settings header cleanup & submenu scroll fix - 2026-12-17
- Removed the redundant `START SETTINGS` label (top-left) and `O Close` button (top-right) from the Cartridge Settings modal header.
- Fixed Cartridge `Theme & Appearance` submenu scrolling: `draw_menu4` now passes `o + 8` as the row count to `mskin_begin_page()` so overflowing items (`Selected Cartridge Size`, `Reset Theme`) scroll into view with the scrollbar.
- Files: `src/ui/{menus_skin,menus_settings}.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge existing O / Triangle PNGs with inverted theme colors - 2026-12-17
- Restored the existing `g_ui_assets.btn_o` and `g_ui_assets.btn_triangle` PNGs in Cartridge HUD, Details, Settings, and Library Grid, using `pal.pill_text` for the inner cutout backdrop circle and `pal.pill_bg` as the icon tint so they match and invert cleanly across all theme modes.
- Files: `src/ui/{ui_common.h,ui_common.c,view_cartridge.c,menus_game.c,menus_skin.c,ui_grid.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge vector O / Triangle button glyphs - 2026-12-17
- Replaced tinted PNG `o.png`/`t.png` in Cartridge HUD, Details, Settings, and Library Grid with `ui_cart_draw_btn_glyph()` so the circle and triangle icons always match `pill_bg` and `pill_text` across all Cartridge theme modes.
- Files: `src/ui/{ui_common.h,ui_common.c,view_cartridge.c,menus_game.c,menus_skin.c,ui_grid.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge finite scroll when <5 games - 2026-12-17
- Cartridge carousel no longer wraps infinitely or draws duplicate carts when a category has fewer than 5 games.
- When a category has only 1 game, pressing D-pad/L-stick Left/Right does nothing.
- Files: `src/ui/view_cartridge.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 PS Vita Settings settings_dlg: 0x20000 flag fix - 2026-12-17
- Updated `sys_open_settings()` to launch `"settings_dlg:"` with `sceAppMgrLaunchAppByUri(0x20000, "settings_dlg:")` (with `0xFFFFF` fallback) so PS Vita Settings opens directly without going to LiveArea and without `C1-2748-1`.
- Files: `src/platform/vita_sys.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 PS Vita Settings launch fix & Cartridge size options - 2026-12-17
- Fixed PS Vita Settings (`NPXS10015`) C1-2748-1 error: `sys_open_settings()` now launches `NPXS10015` directly via `sys_launch_sysapp("NPXS10015")` instead of the invalid `settings_dlg:` URI, opening Settings without going through LiveArea.
- Added `Cartridge Size` (`coverSize`) and `Selected Cartridge Size` (`focusZoom`) to Cartridge Theme & Appearance settings, and wired `view_cartridge.c` carousel sizing (`SEL`, `SML`, `SELX`, `PITCH`, `RIGHT`) to them.
- Files: `src/platform/vita_sys.c`, `src/scanner/launcher.c`, `src/ui/{menus_settings,view_cartridge}.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Light mode, Details cart idle & icon polish - 2026-12-17
- Game Details: enlarged the 3D cartridge (`168px` -> `224px`) and added the 0.5s-delay idle rotation matching the main Cartridge carousel.
- Button hints: inset `t.png`/`o.png` (`18x18` inside a `10.5px` radius `pill_bg` circle) so the triangle button outline matches the other pill/circle buttons.
- Removed the `Grain` background pattern from Cartridge (now `Graph`, `Dots`, `Plus`, `Hatch`).
- Added pure white `Light` theme mode (`Lavender`, `Cream`, `Light`, `Dark`).
- Files: `src/core/config.c`, `src/ui/{ui_common,view_cartridge,menus_settings,menus_game,menus_skin,ui_grid}.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Details focus ring & navigation - 2026-12-17
- Cartridge Game Details: added a clear focus ring on the active tab when `s_dk_zone == 1` and on the `Start` button when focused, and made D-pad/L-stick Right from `Start` jump directly into tab content whenever a content tab (`ARTWORK`/`CATEGORY`/`OPTIONS`) is active.
- Files: `src/ui/menus_game.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge settings highlight alignment fix - 2026-12-17
- Fixed Cartridge settings row highlight Y offset in `mskin_draw_row` (`tgt_abs` now includes the `+40px` Cartridge row offset so the gliding highlight pill aligns with the selected row).
- Files: `src/ui/menus_skin.c`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge Socket theming, patterns & UI - 2026-12-17
- Cartridge theme now mirrors the Socket frontend theming logic and design while keeping the existing main view layout (left: game logo, right: game name, details, and PLAY pill).
- Added 3 Cartridge theme modes (`Lavender`, `Cream`, `Dark`) via `ui_cart_palette()`, applied across the main view, top/bottom bars, slide-out Menu, Settings, Game Details, Library Grid, Dropdowns, and Search Keyboard.
- Added 5 configurable background patterns (`Graph`, `Dots`, `Plus`, `Hatch`, `Grain`), `Pattern Opacity` (`0%`..`40%`), and `Vignette` (`0%`..`80%`) in Theme & Appearance (persisted in `config.dat`).
- Added `[SELECT] Search` pill next to `[START] Menu` on the bottom bar (wired to `SCE_CTRL_SELECT` and touch) and fixed Library touch hit handling.
- Files: `src/core/{types.h,config.c}`, `src/ui/{ui_common.h,ui_common.c,view_cartridge.c,menus_settings.c,menus_skin.c,menus_game.c,ui_grid.c,keyboard.c}`, `CHANGELOG.md`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge grid header cleanup - 2026-12-17
- Grid view: removed the redundant O icon beside the LIBRARY title (O Close stays).
- Files: `src/ui/ui_grid.c`, `build/`. Not tested on a real Vita.

## v0.5.4 logical D-pad / left stick navigation - 2026-12-17
- Left stick (all themes): one direction at a time (dominant axis), with hysteresis; no more diagonal double moves.
- Cartridge Game Details: moves follow the screen layout (Start, heart, tabs, option grids); no wrap between columns; the full-width last option is reachable from both columns.
- Cartridge slide menu: D-pad Left closes it.
- Files: `src/platform/vita_input.c`, `src/ui/menus_game.c`, `src/ui/view_cartridge.c`, `build/`. Not tested on a real Vita.

## v0.5.4 Cartridge pill UI and black/white keyboard - 2026-12-17
- Cartridge search/text entry now uses the themed keyboard (DECKish layout and controls, black and white, pill keys, gliding highlight) instead of the system IME.
- Buttons in HUD, slide menu, Game Details, Settings, dropdowns and toasts are pills/circles with one white / dark style; labels re-centred on X and Y.
- Gliding highlight on the slide menu, detail tabs, detail option/artwork/category buttons and keyboard keys.
- Dropdowns and toasts are now light (were dark with accent colour) in Cartridge only.
- Files: `src/ui/{view_cartridge,menus_game,menus_skin,keyboard}.c`, `src/platform/{vita_input.c,vita_gfx.h}`, `build/`. Built on Linux with VitaSDK (snapshot 20261216, GCC 15.2.0). Not tested on a real Vita.

## v0.5.4 embossed "Eureka" on cart backs - 2026-12-17
- Backs only: "Eureka" sits in the elongated pill/slot where the art has one; other carts keep a flat-panel spot.
- PS1 disc: small and faint, curved on the center hub ring, off the data surface. UMD back: replaces the vertical "UMD" text. Vita serial replaced with 062722.
- Files: `tools/gen_cart_eureka.py` (new), `assets/cart_25d/*_back{,_metal,_plastic}.png`, `build/`. Checked in a flat preview. Not tested on a real Vita.

## v0.5.4 cartridge theme kept, idle follows scroll - 2026-12-17
- Returning to the launcher now keeps the Cartridge theme (it was forced to DECKish on load).
- Cartridge idle rotation now turns in the last scroll direction.
- Files: `src/core/config.c`, `src/ui/view_nswish.c`, `build/`. Not tested on a real Vita.

## v0.5.4 cartridge idle delay 0.5s - 2026-12-17
- Cartridge starts its idle rotation after 0.5 s (was 2 s).
- Files: `src/ui/view_nswish.c`, `build/`. Not tested on a real Vita.

## v0.5.4 bottoms match front and back - 2026-12-17
- Slotted cartridge bottoms rebuilt: upper half continues the front art's lower edge, lower half the back art's; slot openings kept. Atari, Coleco, GB, GBA, Genesis, GG, N64, Neo Geo, NES, NGPC, 32X, SMS, SNES.
- Unchanged: Vita, DS, 3DS, SD, microSD, WonderSwan, HuCard, floppy, discs.
- Files: `tools/gen_cart_bottom_match.py` (new), `assets/cart_25d/*_bottom{,_plastic,_metal}.png`, `build/*.vpk` (no code change). Not tested on a real Vita.

## v0.5.4 wall lines meet both faces - 2026-12-17
- Wall lines are drawn only where a line reaches the edge on both front and back; extra and corner lines removed, and each end matches the strength of its face.
- Files: `tools/gen_cart_wall_lines.py`, `src/ui/cart_wall_lines.h`, `src/ui/cart_3d.c`, `build/`. Checked in a flat preview. Not tested on a real Vita.

## v0.5.4 front lines wrap to the back - 2026-12-17
- Lines and bevels that reach the left, right or top edge of the art now cross the walls and join the matching line on the back. All cartridges and cards (not discs); pairing checked in a flat preview.
- Added an 8 KB padding array in `cart_3d.c` because `vita-elf-create` failed with no room for SCE data.
- Files: `tools/gen_cart_wall_lines.py` (new), `src/ui/cart_wall_lines.h` (new), `src/ui/cart_3d.c`, `build/`. Not tested on a real Vita.

## v0.5.4 plain side walls - 2026-12-17
- Removed the ridge overlays on the side and top walls (from the bottom-view and face art); they drew a dark band down the sides. Walls are now one solid colour.
- Files: `src/ui/cart_3d.c`, `build/`. Not tested on a real Vita.

## v0.5.4 cartridge sides match the face - 2026-12-17
- Cartridge walls now use the colour measured at the face art's edges (all cartridges and cards; discs unchanged).
- Files: `src/ui/cart_3d.c`, `build/`. Not tested on a real Vita.

## v0.5.4 cartridge scroll, DECKish menu icons, Flixish caret - 2026-12-17
- Cartridge: removed the bouncy spring from scrolling and tilt; both now ease without overshoot.
- DECKish Start menu icons restored: their loader had ended up inside the PSish branch of `ui_ensure_view_assets`.
- Flixish settings (also used by Cartridge): dropdown arrow moved left, clear of the scrollbar.
- Files: `src/ui/view_nswish.c`, `src/ui/ui_common.c`, `src/ui/menus_skin.c`, `build/`. Not tested on a real Vita.

# Change log

## v22 — 2026-12-11
Base: latest VPK (ModernFlow-C v0.5.0). Version stays v0.50.

- Theme & Appearance: new row "Background Transition" (after Background Mode). Dropdown, 7 options:
  Default (old 200ms feathered wipe), Crossfade 350ms, Slide / Push 300ms (follows D-pad direction),
  Fade to Black 400ms, Zoom Dissolve 400ms (1.05x -> 1.0x), Wipe / Reveal 380ms (wide feather), Blur 350ms (tap-based fake blur, no shader).
- PS5 grid/library backdrop fades keep the built-in 260ms fade in every mode.
- Saved in config.dat as `BG_Transition` (0..6). Reset Theme sets it to 0.
- Files: `src/core/types.h` (cfg.bgTransition), `src/core/config.c` (default/load/save),
  `src/ui/menus_settings.c` (row, dropdown, item indexes shifted +1 from item 2), `src/ui/ui_common.c` (bg_draw_xf, bg_draw_blur, bg_trans_dur, bg_draw_special).
- Also applied to `Modernflow-main` (comment-stripped copy of the source). Main's `ModernFlow v0.5.0.vpk` replaced by the v22 VPK.
- Build on Linux: VitaSDK 2026-05-24 build; same flags as `tools/build_native.sh`. Not tested on a real Vita.

## v23 — 2026-12-11
- Theme & Appearance: new rows "Cover Size" (Small 88% / Default / Large 110%) and "Highlight Zoom" (Off / Small 0.5x / Default / Large 1.3x of the focus growth). Global, not per theme. Fixed on Cartridge.
  Applied in PSish, DECKish, Xish, NSWish carousels via `ui_cover_size_mul()` / `ui_focus_zoom_mul()` (`ui_common.c`) and the size constants in each `view_*.c`. Grid view sizes are unchanged.
- Saved as `Cover_Size` (0..2) and `Focus_Zoom` (0..3) in config.dat. Reset Theme restores Default/Default.
- Cover Shape: "Rectangle" renamed "Portrait" (menu label + dropdown). Values unchanged (0 Default, 1 Portrait, 2 Square).
- Artwork download: if Wi-Fi is off at start, or drops mid-download, a themed popup "No Connection" with OK is shown (`ui_no_connection_popup()` in `ui_common.c`). Mid-download loss saves what was already downloaded, then shows the popup. Single-game download uses the same popup.
- Files: types.h, config.c, ui_common.h/.c, menus_settings.c, menus_game.c, view_psish.c, view_deckish.c, view_xish.c, view_nswish.c. Also applied to Modernflow-main.

## v24 — 2026-12-11
- Cover Size and Highlight Zoom are now saved per theme (`Cover_Size_0..4`, `Focus_Zoom_0..4`) and only apply to the theme where they are set.
- Stronger values. Cover Size: Small 0.7x, Default, Large 1.25x, X-Large 1.5x. Highlight Zoom: Off, Small 0.6x, Default, Large 2x, X-Large 3x of the focus growth.
- Layout shifts so big covers stay inside the margins:
  - PSish: tile origin moves up (max 56px) and left (max 100px); focused tile capped at 290px high. Recents row keeps its own fixed size.
  - DECKish: carousel moves down and the title, info, pill, label and recents rows move with it. Focused tile capped at 380px high.
  - Xish: focused tile capped at 240px (stays below the category row).
  - NSWish: tile pitch follows tile size (no overlap). Focused tile capped at 290px.
- Files: types.h, config.c, ui_common.c, menus_settings.c, view_psish.c, view_deckish.c, view_xish.c, view_nswish.c. Also applied to Modernflow-main.

## v25 — 2026-12-11
- Plugins menu: two new rows. "Vita Auto Launcher (VitaAutoLauncher.suprx)" and "Black cover (ValCover.skprx)". Both by Fanatiikon, release v1.3.0 (https://github.com/Fanatiikon/vita-auto-launcher). Bundled in `assets/payloads/plugins/`; credit text in `assets/payloads/vita_auto_launcher/CREDITS.txt`, the plugin descriptions and the About > Credits page.
- Vita Auto Launcher on: installs the plugin (first in `*main`), writes `ux0:/data/VitaAutoLauncher/config.txt` = MODFLWC01, removes the `disabled` flag. Off: removes plugin + config.
- ValCover: separate on/off row (kernel plugin, `*KERNEL`). Shows a hint if Vita Auto Launcher is off.
- Auto-launch conflict handling (`plugins.c`: `plugin_autolaunch_select/resume/is_paused`): turning on Return to Launcher, AutoBoot or Vita Auto Launcher pauses (comments out with `#`) every other auto-launch plugin in `ux0:tai` / `ur0:tai` config.txt. Known names plus any name containing autoboot / autolaunch / autostart / returntolauncher / modernflowreturn. Paused names are listed in `ux0:/data/ModernFlow/paused_autolaunch.txt`. Turning the selected one off restores them. Backup: `config.txt.bak_modernflow_al`. Status rows show "Paused (other plugin on)".
- Pause/restore counts as a plugin change, so the existing "reboot when leaving Plugins" prompt appears.
- `sys_launch_app()` writes `ux0:/data/VitaAutoLauncher/launched` (title ID) while Vita Auto Launcher is set, so it brings ModernFlow back when the game closes. Removed again if the launch fails.
- Not done: `valCoverShow()` call from ModernFlow (needs the plugin's stub library). The cover still works on game close.
- Files: plugins.h, plugins.c, menus_settings.c, vita_sys.c, lang.c, assets/payloads. Applied to Modernflow-main. Built with VitaSDK 2026-05-24 on Linux. Not tested on a real Vita.

## v26 — 2026-12-11
- Plugins menu (PSish overlap fix): shorter row labels and values so they no longer collide. "Paused (other plugin on)" -> "Paused", "Enabled" -> "On", "Disabled" -> "Off", "Disabled (Other: ID)" -> "Off (ID)".
- Rows regrouped, auto-launch plugins together: Return to Launcher, Launch on boot (AutoBoot), Vita Auto Launcher, Black cover (ValCover), then BetterTrackPlug. Each description follows its row.
- "Return to ModernFlow" renamed "Return to Launcher" (menu rows and messages).
- Files: menus_settings.c. Also applied to Modernflow-main. Not tested on a real Vita.

## v27 — 2026-12-11
- Fix: row remap in Plugins menu (`sel_old`) was broken in v26, so BetterTrackPlug installed ValCover and Black cover installed Vita Auto Launcher. Rows now map correctly: 1 Return to Launcher, 2 Launch on boot, 3 Vita Auto Launcher, 4 Black cover, 5 BetterTrackPlug.
- AutoBoot kept coming back to RETROMD01: turning it off restored the saved `boot.cfg.bak_modernflow` (the other launcher). Now off deletes `ux0:/data/AutoBoot/boot.cfg` and the backup is no longer made or restored. Turning on while another app is set asks "Change it to ModernFlow?" and overwrites it.
- AutoBoot row shows "Other: ID" when another app is set; description explains X switches it, Off clears it.
- Files: plugins.c, menus_settings.c. Also applied to Modernflow-main. Not tested on a real Vita.

## v28 — 2026-12-11
- Plugin conflicts are now by job, not "only one plugin". Before, turning on any auto-launch plugin commented out the others in tai/config.txt, so working plugins looked dead.
  - RETURN group (reopen launcher after a game closes): Return to Launcher and Vita Auto Launcher. Turning one on pauses the other.
  - BOOT group (open at boot): AutoBoot and Return to Launcher's "Open at startup" option. Only these two conflict.
  - Return to Launcher + AutoBoot work together while RTL's "Open at startup" is off. Turning RTL "Open at startup" on pauses AutoBoot.suprx; turning it off restores it. Turning AutoBoot on switches RTL's startup option off (the RTL plugin stays on).
  - Vita Auto Launcher has no separate boot switch, so it pauses only Return to Launcher. AutoBoot is left alone.
- `plugins.c`: `al_group()`, new `AL_RTL_STARTUP`, `plugin_autolaunch_select()` pauses only the same group. Logic checked with a host test on a fake tai config.
- Descriptions updated. Files: plugins.h, plugins.c, menus_settings.c. Also applied to Modernflow-main. Not tested on a real Vita.

## v29 — 2026-12-11
- Fix: a plugin showed "On" when its line was only in ur0:tai/config.txt while taiHEN was reading ux0:tai/config.txt, so it never loaded. Only the loaded config now counts; turning it on adds it there.
- Fix: plugins paused (#) by v25–v27 stayed paused. On start, they are restored if their conflict is gone.
- Fix: a plugin file listed in config.txt but missing is copied back on start.
- Unchanged: Return to Launcher and Vita Auto Launcher stay exclusive (both reopen a launcher; the RTL README says this can freeze LiveArea). AutoBoot works with both; it only conflicts with RTL "Open at startup". VAL has no startup switch.
- Files: plugins.c, plugins.h, main.c. Also applied to Modernflow-main. Not tested on a real Vita.

## v30 — 2026-12-11
- Black cover: ModernFlow now calls ValCover when it starts a game, so LiveArea is hidden at launch too (before, only on game close). Needs Vita Auto Launcher + Black cover on.
- BetterTrackPlug: checked, no change. Bundled file matches the official 1.1 release; it installs under *KERNEL and writes the playtime files ModernFlow reads.
- Files: vita_sys.c, Makefile, tools/build_native.sh, third_party/valcover/ (header + weak stub from the author's source). Not tested on a real Vita.

## v31 — 2026-12-11
- Smoother edges and curves: 4x MSAA on, finer arcs, rounded covers drawn as real curves instead of stepped strips. Vertex pool 16 -> 24 MB. Uses more GPU and RAM; fps may drop.
- Files: vita_gfx.c, ui_common.c, CHANGELOG.md. Not tested on a real Vita.

## v32 — 2026-12-11
- Plugins: any change (on/off, Return to Launcher options, pause/restore) now sets a dirty flag. Leaving Plugins always asks to restart. (`menus_settings.c`: `s_plugins_dirty`)
- PSVita Settings in DECKish menu and Xish side menu: no longer opens through LiveArea (c2-12570-5). Now uses `launcher_launch_default_app("NPXS10015")`, same as Launcher Settings. (`view_deckish.c`, `ui_grid.c`)
- PSish: title and Play Game button are fixed (CX 254, Y from base 84). They no longer move with Cover Size. (`view_psish.c`)
- PSish game details: Play Game button uses the main-view pill (flat grey, 22px X icon, size 24 text). (`menus_game.c`)
- Compatibility: default is Verified. Unknown set by the user is stored as 4. (`config.c`)
- DECKish topmost view: big covers lift up so the bottom edge stays at or above y=529; hero title follows. (`view_deckish.c`)
- Boot: launcher goes straight to the boot animation. Preload runs behind it (`ui_boot_preload_async`). Animation is half speed in all 4 themes (`ui_intro_dt`, veil steps halved). If preload is not done when the animation ends, a loading circle overlays the view and input is blocked until done (30s cap). (`main.c`, `ui_common.c/.h`, `vita_input.c/.h`, `view_*.c`)
- Stutter: corner arc segments scale with radius (8..32, was fixed 32); vertex pool wrap threshold 4 MB -> 3 MB. MSAA kept. (`vita_gfx.c`)
- Return to Launcher: no code bug found. It needs a restart after install; fixed by the restart change above. Not tested on a Vita.
- Last Played in game details is not from BetterTrackPlug. It only shows "Most recent / Recently played" from ModernFlow's own list. BetterTrackPlug supplies Play Time only.
- Also applied to Modernflow-main (comment-stripped). Built with VitaSDK 2026-05-24 on Linux. Not tested on a real Vita.
- Game details: "Last Played" removed (DECKish column and PSish info line). Play Time stays. Size column moved left. (`menus_game.c`)

## v33 — 2026-12-11
- Game details: "Last Played" removed from the DECKish info row (now Play Time + Size). Play Time stays. The PS5 title line was restored to how it was in v32 (it keeps the Recently played text). (`menus_game.c`)
- Also applied to Modernflow-main. Not tested on a real Vita.

## v34 — 2026-12-11
- Boot animation slower: PSish zoom cutout 0.5x -> 0.4x speed; DECKish veil 0.0125 -> 0.01, NSWish/Xish veil 0.015 -> 0.012 per frame. (`ui_common.c`, `view_*.c`)
- Loading circle now shows from the start of the boot animation, together with the preload. The dim layer appears only after the animation ends. Input stays blocked until preload is done. (`ui_common.c`)
- Default Background Transition is Crossfade (also after Reset Theme). Saved choices are kept. (`config.c`)
- Also applied to Modernflow-main. Not tested on a real Vita.

## v35 — 2026-12-11
- Preload starts at launch: when a cache exists and no startup scan is set, the start list is built and `ui_boot_preload_async()` runs right after cache load, before the quick app scan and before any boot-animation frame; 4 texture ticks run at once. A second preload only runs if the game count changed or a new game was found. (`main.c`: new `boot_build_list()`, `early_count`)
- Xish boot cutout zoom now ends inside the open X of the logo (logo px 125,74), not the green sphere. Circle centre drifts so that point reaches screen centre; end radius 700 -> 1300 so the opening fills the screen. PSish, DECKish, NSWish already zoomed into their cutouts, unchanged. (`view_xish.c`)
- Return to Launcher: no ModernFlow bug found. ModernFlow exits right after the launch request, which is what the plugin needs. Likely causes: no restart after install; plugin reads config.txt only every 30 s; a touch/press on LiveArea while the game starts cancels the return (`input_cancels=1`); another return plugin installed. Check `ux0:data/ReturnToLauncher/log.txt`.
- Added `tools/build_linux.sh` (parallel Linux build). Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v36 — 2026-12-11
- Boot zoom stutter: texture decoding during the animation cut from 4 tex / 4 MB to 1 tex / 1 MB per frame (`main.c`); veil row step doubled (PSish/DECKish 2/4 -> 4/8, Xish 2/4 -> 4/8) so far fewer rects are drawn per frame. Not tested on a real Vita.

## v37 — 2026-12-11
- Texture upload is now sliced: big textures are copied in row slices of 128-384 KB per tick instead of one full copy, so frame time stays flat. Cache entry appears only when the last row is copied; stale generations abort the upload. (`async_tex.c`: `s_up`, `async_tex_tick_ex`, pending count and duplicate check include the active upload)
- Texture workers 2 -> 3.
- PNG downscale: 1920x1080 art now halves to 960x540 (rule was >= 960x544, so 1080p was never halved). Cuts decode and upload to a quarter.
- Not done: decoding straight into texture memory (vita2d texture allocation is not safe from worker threads); pre-generated screen-size cache files.
- Not tested on a real Vita.

## v38 — 2026-12-11
- Shorter preload. Burst mode (`async_tex_set_burst`): no per-frame upload cap, 8 textures / 8 MB per tick, preloader queues 16 per frame (was 4) with a deeper pending limit.
  - Phase 1, before any animation frame: visible covers, focused bg and logo load in burst mode (max 2.5 s), nothing animating. (`main.c`, `ui_boot_must_ready`)
  - Phase 2, animation moving: 2 tex / 2 MB per tick, sliced copy (cap 768 KB), so the zoom stays smooth.
  - Phase 3, animation over, loading circle up, input blocked: burst again until the preload is done.
  - Normal use: burst off, sliced upload keeps scrolling smooth.
- Not tested on a real Vita.

## v39 — 2026-12-11
- Boot zoom cutouts (PSish logo, DECKish logo, Xish sphere) now draw as one pre-built mask texture (3x supersampled, anti-aliased) plus up to 4 filled rects, instead of hundreds of row rects per frame. Only the visible part of the texture is drawn (`vita2d_draw_texture_part_scale`), so 14x zoom never sends huge coordinates to the GPU. Mask is built when the animation starts and freed when it ends. (`ui_common.c`: `ui_draw_zoom_tex`, `ui_free_mask`, `ui_mask_add_span`; `view_psish.c`, `view_deckish.c`, `view_xish.c`)
- NSWish veil unchanged (already 4 rects + 1 texture).
- Not tested on a real Vita.

## v41 — 2026-12-11
- Boot loading circle: now ends when the current category is preloaded. Next/previous categories load afterwards in the background. Safety cap: 1.5 s after the zoom if visible art is ready (hard cap 10 s, was 30 s). (`ui_common.c`)
- Details > CATEGORY tab (all themes): new row "Add to New Category". Opens the keyboard, creates the category (collection), adds the game, and keeps it visible. (`menus_game.c`)
- Not tested on a real Vita.

## v42 — 2026-12-11
- Correction: the VPK packed as v41 still held the v40 program (vita-elf-create failed and the old eboot.bin was packed). v42 is the first build with the v41 changes.
- `tools/build_linux.sh`: pads and relinks when vita-elf-create runs out of room.
- Modernflow-main brought up to date with the workspace: Return to Launcher launch hint (`vita_sys.c`, `plugins.c`) and the newer `return-to-launcher.suprx`.
- Not tested on a real Vita.

## v43 — 2026-12-11
- Restored: Vita Auto Launcher and AutoBoot cannot be on together (removed in v28). Turning one on pauses the other.
- Vita Auto Launcher and Return to Launcher cannot be on together: restoring paused plugins (menu off, or app start) could turn both back on. Fixed.
- Updated the two plugin descriptions. Files: plugins.c, menus_settings.c. Not tested on a real Vita.

## v44 — 2026-12-11
- Bundled Vita Auto Launcher and ValCover updated 1.3.0 -> 1.4.0 (official release). 1.4.0 fixes a home screen crash at startup when ValCover is not installed.
- Version text updated. Turn the plugins off and on again to install the new files. Not tested on a real Vita.

## v45 — 2026-12-11
- Fix: crash when launching an app with Vita Auto Launcher on and ValCover not loaded (crash dump: call to valCoverShow at address 0). ValCover is now only called when it is loaded. File: vita_sys.c. Not tested on a real Vita.

## v46 — 2026-12-11
- Vita Auto Launcher check: bundled VitaAutoLauncher.suprx / ValCover.skprx are byte-identical to the official v1.4.0 release. tai install (*main, first line), config.txt = MODFLWC01 and `disabled` removal are correct.
- Fix: emulator / RetroArch / homebrew launches (`sys_execute_uri`) did not write `ux0:/data/VitaAutoLauncher/launched`, so the plugin could miss the app and not reopen ModernFlow. All `psgm:play?titleid=` launches now write it (and show ValCover if loaded).
- Fix: launch request is sent a second time after 10 ms before ModernFlow exits (as the plugin README says; the first can be lost on exit).
- System apps opened from ModernFlow (Settings, Music, etc.) now write the `return` note, so the plugin reopens ModernFlow when they close.
- Notes are skipped if `disabled` exists; removed again if the launch fails.
- Plugin side (not a ModernFlow bug): restart after turning it on; holding SELECT skips one return, holding L+R disables it until reboot; closing ModernFlow itself leaves you on LiveArea.
- File: vita_sys.c (`val_note`, `val_undo`, `exec_uri`). Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v47 — 2026-12-11
- Faster return to ModernFlow after closing an app. Bundled VitaAutoLauncher.suprx rebuilt from the official v1.4.0 source with shorter waits (`plugin/main.c`):
  - POLL_US 100 ms -> 50 ms.
  - EXIT_WAIT_POLLS 4 (400 ms) -> 1: ModernFlow opens on the first check that finds LiveArea empty.
  - RESTART_POLLS 40 (4 s) -> 20 (1 s): wait used only when the app closes less than 10 s after it started (apps that restart themselves).
  - LAUNCHED_POLLS 300 -> 600 and BOOT_COVER_POLLS 150 -> 300, so those stay 30 s / 15 s at the new poll rate.
- Patched source and diff: `tools/val_plugin/main.c`, `tools/val_plugin/modernflow_timing.patch`. ValCover unchanged.
- Start-up sync now also updates a managed VitaAutoLauncher.suprx in tai/ when it differs from the bundled one (`plugins.c`, `plugin_clear_stale_launch_req`). Reboot once after the first start so the new plugin loads.
- Kept: the plugin's check that the app really closed (needed so a suspended app is not mistaken for a closed one).
- Built with VitaSDK 2026-05-24. Also applied to Modernflow-main. Not tested on a real Vita.

## v48 — 2026-12-11
- Fix: turning Return to Launcher on/off (or any option in its sub-menu) did not ask to restart. On return from the sub-menu (35) to Plugins (32), `menus_settings_reset()` overwrote `s_prev_menu_id` before checking it, so the change flag and start state were always reset. Now the previous menu is saved first (`from_menu`).
- Home button stays locked when coming back to Plugins with pending changes.
- "ModernFlow in launchers" row now also counts as a change (restart asked).
- File: menus_settings.c. Also applied to Modernflow-main. Not tested on a real Vita.

## v49 — 2026-12-11
- Return to Launcher sub-menu: removed the "ModernFlow in launchers" row. The main Return to Launcher on/off already adds/removes ModernFlow from `launchers=`. Rows now: Back, Return to Launcher, Open at startup, Skip button, Touch or press cancels, Return delay.
- Input keeps the old handlers through a row remap (`rs`). File: menus_settings.c. Also applied to Modernflow-main. Not tested on a real Vita.

## v50 — 2026-12-11
- Plugins menu no longer locks the Home button, so you can always leave the app.
  Leaving Plugins now asks "Restart now to apply them?". If the console restart
  does not start, the app restarts itself, so new plugins still load.
- Return to Launcher: every launch request is now sent twice (10 ms apart), for
  all apps. Before, the second request was sent only with Vita Auto Launcher on.
  A lost request made the plugin miss the game, so it did not reopen ModernFlow.
- Files: `menus_settings.c`, `vita_sys.c`. Also applied to Modernflow-main.
  Built with VitaSDK 15.2.0. Not tested on a real Vita.

## v51 — 2026-12-11
- Plugins menu grouped the launcher plugins: Modernflow Return, Return to Launcher,
  Vita Auto Launcher. Only one of the three can be on; turning one on pauses the others.
- Modernflow Return (the own plugin, ModernflowReturn.suprx) is back as a menu row and
  is marked (Recommended). It writes `ux0:/data/ModernflowReturn/launch.req` before a launch.
- Any change in Plugins or its sub-menus now forces a restart at once: a message asks
  for OK, then the PS Vita restarts. The Home button stays locked until then.
  If the console restart does not start, the app restarts itself.
- Files: plugins.c/.h, menus_settings.c. Also applied to Modernflow-main.
  Built with VitaSDK 15.2.0. Not tested on a real Vita.

## v52 — 2026-12-11
- Plugins: a change no longer restarts at once. You can toggle more plugins; the Home
  button is locked so the app stays open.
- Leaving Plugins (Back, Circle, row 0, or the side menu) with any change forces the
  restart at once, with no question. If the console restart does not start, the app
  restarts itself.
- Fix: the restart was skipped when the user left through the side menu. Now every way
  out of Plugins or Return to Launcher options forces it.
- Files: menus_settings.c. Also applied to Modernflow-main.
  Built with VitaSDK 15.2.0. Not tested on a real Vita.

## v53 — 2026-12-11
- Leaving Plugins or Return to Launcher options with any change shows a dialog:
  "Plugin changes are ready. Press OK to restart your PS Vita now." Then it restarts.
  If the restart does not start after OK, the dialog comes back once more.
- Restart is stronger: console restart, then app restart, then the app is opened again
  through the shell, then the app closes. The Home button is released before the fallbacks.
- Fix: "ModernFlow removed from launchers" (other launchers stay on) did not mark the
  change, so leaving did nothing.
- Fix: "PS Vita Settings" crashed. The settings_dlg: URI was dropped for NPXS10015;
  the Settings app now opens directly (sys_launch_app) and ModernFlow stays open.
- Files: menus_settings.c, vita_sys.c, launcher.c. Also applied to Modernflow-main.
  Built with VitaSDK 15.2.0. Not tested on a real Vita.

## v54 — 2026-12-11
- Restart is console only. The app-restart and shell-relaunch fallbacks are removed:
  an app restart does not reload the shell plugin (Return to Launcher) or kernel
  plugins (ValCover, BetterTrackPlug).
- sys_reboot asks for a cold reset up to 3 times. If it returns, Plugins shows
  "Turn the PS Vita off and on to apply the changes." and releases the Home button.
- Files: vita_sys.c, menus_settings.c. Also applied to Modernflow-main.
  Built with VitaSDK 15.2.0. Not tested on a real Vita.

## v55 — 2026-12-11
- Fix: "PSVita Settings" opened LiveArea and showed C2-12570-5. v53 sent it as `psgm:play?titleid=NPXS10015` (and twice, plus a return note). Now `sys_open_settings()` sends `settings_dlg:` once, directly, with no resend, no Vita Auto Launcher note, no launch hint. ModernFlow stays open.
- Files: vita_sys.c/.h (`sys_open_settings`), launcher.c (`launcher_launch_default_app`). Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v56 — 2026-12-11
- Fix (ModernFlow's own plugin missing): the plugin table in `plugins.c` had no ValCover entry, so ModernflowReturn sat in the ValCover slot and its own slot (5) was empty. The "Modernflow Return" row did nothing and "Black cover" installed ModernflowReturn. Table now: 0 RTL, 1 BetterTrackPlug, 2 AutoBoot, 3 Vita Auto Launcher, 4 ValCover, 5 ModernflowReturn.
- Fix (toggle): turning a plugin OFF no longer turns another ON. Removed every "restore paused plugins" call from the off paths (Modernflow Return, AutoBoot, Vita Auto Launcher, Return to Launcher, RTL "Open at startup") and from the start-up repair (`plugin_repair`). Turning one ON still pauses the conflicting ones.
- Fix (restart prompt not shown after Return to Launcher changes): `main.c` calls `menus_settings_reset()` a second time after the menu handler already did. That second call saw "previous menu = Plugins" instead of "Return to Launcher options" and cleared the change flag. Now the flag and start state are kept when coming from either 32 or 35.
- Removed the "old ModernflowReturn will be removed" prompt when turning on Return to Launcher (ModernflowReturn is a normal plugin again; it is just paused).
- Start-up repair also restores a missing ModernflowReturn.suprx.
- Files: plugins.c, menus_settings.c. Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v57 — 2026-12-11
- Fix: opening apps/games gave C2-12570-5. Since v46/v50 every launch URI was sent twice, 10 ms apart; the second request hit an app that was already starting. `exec_uri()` now sends the launch once (the retry on failure stays). Same for emulator/RetroArch launches (`sys_execute_uri`).
- File: vita_sys.c. Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v57 — 2026-12-11
- Fix: opening apps showed C2-12570-5. Since v50 every launch request was sent twice, 10 ms apart; the second request hit an app that was already starting. Now each launch is sent once, then ModernFlow waits 300 ms before it exits so the request is not lost. (`vita_sys.c`: `exec_uri`)
- Modernflow Return plugin is faster. Poll 250 ms -> 50 ms, game-closed check 2 ticks (500 ms) -> 1 tick (50 ms), retry of the relaunch 200 ms -> 100 ms, timeouts kept the same in seconds. ModernFlow opens right after the game is closed or swiped away. (`tools/modernflow_return/main.c`, rebuilt `assets/payloads/modernflow_return/ModernflowReturn.suprx`, compressed)
- The app now also updates a managed ModernflowReturn.suprx in tai/ when it differs from the bundled one (`plugins.c`). Turn Modernflow Return off and on, or start the app once, then restart the PS Vita to load the new file.
- Files: vita_sys.c, plugins.c, tools/modernflow_return/main.c, assets payload. Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v58 — 2026-12-11
- Plugin rules (`plugins.c`: `al_conflict`):
  - Modernflow Return on: turns off Return to Launcher and Vita Auto Launcher. AutoBoot can be on at the same time.
  - Return to Launcher on: turns off Modernflow Return, Vita Auto Launcher and AutoBoot.
  - Vita Auto Launcher on: turns off Modernflow Return, Return to Launcher and AutoBoot.
  - AutoBoot on: turns off Return to Launcher and Vita Auto Launcher.
  - Black cover (ValCover) only exists while Vita Auto Launcher is on. Turning Vita Auto Launcher off (or pausing it by another plugin) removes ValCover.
  - BetterTrackPlug is independent and never touched.
  - Turning a plugin off still never turns another on.
- Plugins page layout (`menus_settings.c`, row ids `PR_*`): Back, Modernflow Return (Recommended), Return to Launcher, Vita Auto Launcher, [Black cover, indented, only when Vita Auto Launcher is on], Launch on boot (AutoBoot), BetterTrackPlug. Descriptions rewritten to state the rules above.
- Not done: "Modernflow Return only reacts when the game is swiped away". The Vita SDK has no call to tell a swiped app from an app that quit itself, or to tell if a game is suspended. The plugin still returns whenever the game process ends.
- Files: plugins.c, menus_settings.c. Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v59 — 2026-12-11
- Boot: all preload now finishes BEFORE the first animation frame. After the cache loads (and again after the quick scan if the game list changed), a full-speed burst loop decodes and uploads everything the first view needs (visible covers, backgrounds, logos, whole current category) until the preload is done (cap 4 s). The boot background stays on screen meanwhile. (`main.c`: `boot_preload_blocking`, `ui_boot_preload_done()` in `ui_common.c`)
- No texture work while the boot animation plays: no decoding, no background preloading of other categories, only tiny uploads (1 texture, 128 KB). Before, work ran behind the animation and caused the stutter. The loading circle only appears if the 4 s cap was hit.
- The cutout mask (PSish logo, DECKish logo, Xish sphere) is built before the animation starts instead of on its first frame. (`view_psish/deckish/xish.c`: `view_*_boot_prebuild`)
- Shorter boot: animation speed about 1.75x faster. PSish `ui_intro_dt` 0.4 -> 0.7; DECKish veil 0.01 -> 0.0175 per frame; Xish and NSWish veil 0.012 -> 0.021 per frame. Boot animation now about 3 s on PSish (was about 5 s), plus the preload time before it.
- Files: main.c, ui_common.c/.h, view_psish/deckish/xish/nswish .c/.h. Also applied to Modernflow-main. Built with VitaSDK 2026-05-24. Not tested on a real Vita.

## v60 — 2026-12-11
- Fix: Return plugin (`ModernflowReturn.suprx`) not working. The bundled 5431-byte build (from `tools/modernflow_return/main.c`) was bad; replaced with the user's known-working 14027-byte build (md5 8cafc922a2a22f4c26edf6b2d1426824).
- Same data path (`ux0:/data/ModernflowReturn/launch.req`) and target (MODFLWC01), so no app code changes.
- Files: `assets/payloads/modernflow_return/ModernflowReturn.suprx` (replaced), `tools/modernflow_return/ModernflowReturn.working.suprx` (reference copy; its source is not available, `main.c` there is NOT its source). Also applied to Modernflow-main and the VPK.
- Not tested on a real Vita.

## v61 — 2026-12-11
- Fix (source only): "application will close" popup when launching an app. `exec_uri()` in `src/platform/vita_sys.c` waited 300 ms after a successful `psgm:play` launch, and the caller then stopped the BGM, so MODFLWC01 was still alive when the shell asked to close it. It now calls `sceKernelExitProcess(0)` right after the launch call succeeds (both the 0xFFFFF and 0x20000 retry paths).
- Built with VitaSDK snapshot 2026-12-07 (hardfp) + portlibs from vitasdk/packages. Output `build/MF61.vpk` (includes v60 plugin fix). Not tested on a real Vita.

## v62 — 2026-12-11
- Plugins page redesigned (menu 32) after the user's sketch: three side-by-side buttons + BetterTracker + "Apply and restart".
  1. Modernflow Return + AutoBoot (opens its page: Modernflow Return, Launch on boot)
  2. Return to Launcher (opens its existing options page, menu 35)
  3. Vita Auto Launcher + ValCover (opens its page: Vita Auto Launcher, Black cover when on)
  - Each button shows the status of its plugins. D-pad: Left/Right between buttons, Down to BetterTracker then Apply and restart. O on a sub page goes back to the overview. Touch works.
  - BetterTracker toggles directly on the overview. "Apply and restart" restarts the Vita when changes are pending, otherwise shows "No changes to apply." Leaving Plugins still restarts automatically if changes are pending.
- Plugin logic (install/remove/exclusivity rules) is unchanged; only the page layout/navigation changed.
- Files: `src/ui/menus_settings.c` (PR_G1/G2/G3/APPLY, `s_plug_group`, `plugins_apply_restart()`, draw + input of menu 32), `src/ui/menus_skin.c/.h` (`mskin_content_x()`, `mskin_add_hit()`). Also applied to Modernflow-main.
- Built with the same VitaSDK. Not tested on a real Vita.
- Build note: `vita-elf-create` crashed ("segment 1 overlaps") on the new size; fixed by linking `tools/layout_pad.c` (2048-byte `.rodata` pad) as an extra object. Change the array size if it happens again.

## v63 — 2026-12-11
- Fix: crash during boot (v62 core dump: data abort in free() while loading BG_Default.png, bad pointer 0x7f80dead).
  Cause: prebuilt libvita2d gives libpng a 92-byte jmp_buf; setjmp from the current SDK writes 104 bytes and overwrites png_struct.
  Fix: `src/platform/png_jmpbuf_fix.c` + `-Wl,--wrap=png_set_longjmp_fn` forces sizeof(jmp_buf).
- `tools/build_linux.sh`: uses the VitaSDK sysroot when third_party/sysroot-hardfp is missing.
- Built with VitaSDK snapshot 2026-12-07 (hardfp) + vitasdk/packages master. Not tested on a real Vita.

## v64 — 2026-12-11
- Compared with MF59 (does not crash): its SDK's setjmp saves core registers only; the current SDK's also saves d8-d15 and overflows small jmp_bufs.
- Replaced the v63 PNG-only workaround with MF59-style setjmp/longjmp for the whole app and libraries (`src/platform/setjmp_compat.c`, `--wrap=setjmp,longjmp`). Not tested on a real Vita.

## v65 — 2026-12-11
- VitaSDK installed from GitHub (vitasdk/autobuilds master-linux-v2.540, 2026-05-24, same as MF59) + portlibs from vitasdk/packages. Its setjmp matches setjmp_compat.c, so the jmp_buf mismatch is gone. Boot crash cause not confirmed; needs a crash dump if it remains.
- Fix: C2-12570-5 for system apps without a URI (Content Manager, Friends, ...). They no longer use psgm:play; `sys_launch_sysapp()` opens them by name (LaunchAppByName2, then ByName 0x60000, then ByName2ForShell; next one only if the previous failed). Files: vita_sys.c/.h, launcher.c.
- Fix: Return to Launcher missed ModernFlow launches when its process ended a poll after leaving the front. Plugin 1.0.2 follows a launcher for 3 s after it leaves the front. Rebuilt `assets/payloads/return_to_launcher/return-to-launcher.suprx`; source in `tools/rtl_plugin`.
- Plugins page (menu 32) redone after the user's image: three columns of checkbox cards (Modernflow: Modernflow Return + AutoBoot; Return to Launcher; Vita Auto Launcher + Black cover), BetterTrackPlug full width, "Will turn off / Will turn on" line, Apply and restart. Changes are staged and only applied by Apply. Conflict rules as v58. Black cover greyed out unless Vita Auto Launcher is checked. Triangle on Return to Launcher opens its options. Leaving with unapplied changes asks first.
- New `tools/strip_comments.py` makes the Modernflow-main copies. Also applied to Modernflow-main. Not tested on a real Vita.

## v66 — 2026-12-12
- Details > Category tab: rows are now "Override Category" and "Add to Collection" (list of collections + "+ Add New"). Replaces "Add to New Category". (menus_game.c)
- Artwork download (single and all): live progress from download stages and bytes, with %. (vita_net.c/.h, steamgrid.c/.h, ui_common.c/.h, menus_game.c)
- Full scan bar: advances within the PS Vita apps step. ROM folder steps still advance once per system. (scanner.c)
- RetroFlow Adrenaline Launcher install: the VPK has no sce_sys/package/head.bin, now generated (template: VitaShell, GPLv3, head_bin.h); promote now waits for completion (was async, then exited at once). Progress bar: extraction is real bytes; signing/installing are stages (Sony's promoter reports no %). PS button locked during install. (vita_sys.c/.h, vita_zip.c/.h, menus_settings.c)
- Backup/restore: now includes art_sources.dat and COVERS, BACKGROUNDS, LOGOS, CUSTOM, ICONS, with a progress bar. (menus_settings.c)
- Swap X/O: system dialogs and keyboard now follow the setting; "X OK" popup hint follows it; icon reload waits for the GPU. In-app menu input already used the setting. (vita_input.c, ui_common.c)
- Build: eboot via tools/build_linux.sh, VPK build/MF66.vpk. Not tested on a real Vita.

## v67 — 2026-12-12
- Swap X/O is now app-wide: menus, dialogs and keyboard (input), button icons, on-screen text hints and guides (lang_xo), and Recovery Tools (was always unswapped). (lang.c/.h, vita_input.c, menus_settings.c, recovery.c)
- Build: build/MF67.vpk. Not tested on a real Vita.

## v68 — 2026-12-12
- RetroFlow Adrenaline Launcher install (Settings > Scanning & Emulators): now uses the original VitaShell/RetroFlow method. (vita_sys.c)
  - PAF module loaded with VitaShell args `{0x180000,-1,-1,1,-1,-1}`, `opt.flags=sizeof(opt)`, `unused=-1` (old args reserved 8 MB and were the likely crash cause). PAF and promoter modules are unloaded after install/uninstall.
  - Extract to `ux0:/data/pkg` (VitaShell PACKAGE_DIR), not `ux0:/temp/mf_vpk_install`.
  - Promote with `scePromoterUtilityPromotePkgWithRif(path, 1)` instead of `scePromoterUtilityPromotePkg`.
  - Install thread stack 0x20000 -> 0x40000. Modules also unloaded on init failure.
- Applied to workspace and main. Compiled OK (VitaSDK snapshot 2026-12-07 hardfp), VPK build/MF68.vpk. Not tested on a real Vita.
- Install now runs on the main thread, one blocking call (RetroFlow's `System.installVpk` pattern: static "Installing..." screen, no worker thread, no polling). Fake bar (static 50%). Alert on success/failure. (menus_settings.c). Not tested on a real Vita.
- Install logic now copies LPP-Vita (RetroFlow's engine) `System.promote`: PAF args `{0x400000,0xEA60,0x40000,0,0}` with its opt buffer, `scePromoterUtilityPromotePkg(dir, 0)`, then poll `GetState` every 150 ms until idle, then unload modules. Replaces the VitaShell PAF args and PromotePkgWithRif from earlier v68. (vita_sys.c). RetroFlow's own `System.installVpk` source was not available; this is the closest LPP code. Not tested on a real Vita.

## v69 — 2026-12-12
- Restored the install that worked on device: VitaShell PAF args `{0x180000,-1,-1,1,-1,-1}`, `scePromoterUtilityPromotePkgWithRif(dir, 1)`, extract to `ux0:/data/pkg`, main-thread blocking install with static screen. Reverts the LPP-style promote from the last v68 build. (vita_sys.c). Build: build/MF69.vpk.

## v0.5.2 - 2026-12-12
- Release build of MF69. App version 00.52 (param.sfo, About screen, user-agent). VPK: build/modernflow_v0.5.2.vpk. Fixes: see v66-v69.


## v70 — 2026-12-14
- Text entry (Search, Username, SteamGridDB API key, camera API key) now uses an in-app keyboard styled per theme instead of the system keyboard: PSish = PS5, DECKish = Steam Deck, NSWish = Switch (follows light/dark), Xish = Xbox. Button icons are Vita buttons. Cartridge view keeps the system keyboard (no design given).
- Controls: D-pad/stick move, accept types, cancel closes, START done, SELECT shift, Square delete, Triangle space, L/R cursor, touch.
- Omitted from the reference designs (no function here): PS5 "..." and controller keys, Deck emoji/Paste/Move, Switch globe (shows ABC). Latin letters, symbols and accents only.
- Files: new `src/ui/keyboard.c`/`.h`; `src/platform/vita_input.c`. Build: build/MF70.vpk. Not tested on a real Vita.

## v71 — 2026-12-14
- Back/cancel on the main screen clears a search result and returns to the previous category (all views, carousel and grid). (ui_common.c, view_*.c, ui_grid.c)
- Themed keyboard: keys stretched to full screen width and taller, bigger text, solid keyboard; the screen behind it (around the text box) is transparent and blurred. (keyboard.c)
- DECKish carousel: top search icon is reachable with Up from the hero view (Up again from the main row), outlined when focused; accept opens search, Down/back leaves. (view_deckish.c, ui_common.c/.h)
- Build: build/MF71.vpk. Not tested on a real Vita.

## v72 — 2026-12-14
- NSWish grid: Switch-style Groups page using the existing collections. L (or tapping "Groups") opens it: cover collage cards, accept opens a group, START creates, Triangle deletes, L/back closes. Follows NSWish light/dark.
- L in the NSWish grid no longer steps to the previous category (R still cycles forward). Sort/Filter not added.
- Files: new `src/ui/nsw_groups.c`/`.h`; `src/ui/ui_grid.c`. Build: build/MF72.vpk. Not tested on a real Vita.

## v73 — 2026-12-14
- NSWish grid header: "L Categories" and "R Filter", with the grid's existing badges and font. R opens the existing Filter popup (menu 25) and no longer steps categories.
- "Groups" page renamed "Categories": lists all categories and collections (switches between them). Redrawn to match the dark NSWish grid (same background, header, rules, selection outline, footer icons). START new collection, Triangle deletes a collection.
- Files: `src/ui/nsw_groups.c`, `src/ui/ui_grid.c`. Build: build/MF73.vpk. Not tested on a real Vita.

## v25 — 2026-12-14
- Keyboards: click sound on key move, press, shift, delete, space, cursor, cancel (`keyboard.c`, uses `audio_play_click()`).
- DECKish keyboard: added "#+=" (symbols) and accent keys; NSWish and Xish keyboards: added accent key (Space/L keys resized to fit).
- Empty keys on symbol/accent pages are not drawn (transparent) and not highlighted.
- NSWish Categories/Groups page redrawn like the reference image: Software/Groups tabs with L/R badges, rounded cards (big cover + 2 small, name inside), smooth row scroll with peeking next row, left new/move icons, pink+cyan selection outline, scrollbar, footer "OK / Back / Delete Group". Empty cover slots are transparent. Files: `src/ui/nsw_groups.c`, `src/ui/keyboard.c`.
- Built with VitaSDK snapshot 20261213 (GitHub) + vitasdk/packages portlibs; output MF73.vpk. Not tested on a real Vita.

## MF74 — 2026-12-14
- NSWish grid view now has two tabs in the header: Software (default grid) and Groups. L/R switch between them (or tap a tab). Top-left shows the grid icon and the current category name on both tabs. Replaces the old "L Categories / R Filter" header and the separate Categories page.
- Filter popup moved from R to Square on the Software tab (R now switches tabs).
- Groups tab: lists built-in categories and collections with their names; cards (big cover + 2 small, name inside), grid white highlight, smooth row scroll, scrollbar. Left-side icons removed. Footer matches the grid (controller + O, Details, OK); Back text removed.
- Details (Triangle) on Groups opens a popup: Rename / Pin to top (Unpin if pinned) / Delete. Categories show only Pin to top; Rename and Delete are collections only. Pins saved in `ux0:/data/ModernFlow/nsw_pins.txt`.
- Files: `src/ui/nsw_groups.c/.h`, `src/ui/ui_grid.c`. Also applied to main. Built with VitaSDK snapshot 20261213 (GitHub). Not tested on a real Vita.

## MF75 — 2026-12-14
- NSWish grid header: R badge now sits before "Groups" (L badge before "Software"); icon, category name, badges and tab labels share one centre line.
- Groups highlight now uses the grid highlight logic: glide animation (`ui_glide_rect`), press scale, `ui_mf_cover_outline` (white, 2px, gap 3). Highlight is dimmed while the Details popup is open.
- Group cards and the Details popup use square corners (no rounding).
- Files: `src/ui/nsw_groups.c`. Also applied to main.

## MF76 — 2026-12-14
- NSWish grid, Groups tab: empty categories/collections are hidden. (`nsw_groups.c`)
- Groups tab: SELECT opens game search (same as Software tab). (`nsw_groups.c`, `ui_common.c/.h`: `ui_open_search` returns true when confirmed)
- Both tabs: footer shows SELECT icon + search icon. (`nsw_groups.c/.h`, `ui_grid.c`, `ui_common.c/.h`, new `assets/DATA/select.png`)
- Not tested on a real Vita.
- Uploaded MF75_main had many empty (1-byte) source files; MF76 main `src/` regenerated as comment-stripped copy of the workspace.

## MF77 — 2026-12-14
- NSWish grid header: Software/Groups centred with teal highlight and underline on the active tab.
- Header is navigable: UP from the top row, LEFT/RIGHT, X/tap to select, DOWN/O to return.
- Category name (Software tab) opens a list: visible categories, Homebrews, System apps, collections (empty ones hidden).
- Opening a group shows its own page; O returns to Groups with that group selected.
- Files: `nsw_groups.c/.h`, `ui_grid.c`. Not tested on a real Vita.

## MF78 — 2026-12-14
- Keyboard (all styles): button hints use the system button icons; follows X/O swap. New `assets/DATA/start.png`.
- PSish Game Library peek and grid now behave as one set of covers: same motion carried into the grid, even mid-entry; tapping a peek cover opens the grid with it highlighted; closing lands back on the same covers.
- Files: `keyboard.c`, `ui_grid.c/.h`, `view_psish.c`. Not tested on a real Vita.

## MF79 — 2026-12-14
- All keyboards: row-based D-pad / left stick navigation, every key reachable.
- PSish keyboard: bigger centred Space, smaller Shift and Delete, bottom rows rearranged.
- DECKish keyboard: bigger centred Space, #+= and accent keys moved to the left.
- File: `keyboard.c`. Not tested on a real Vita.

## MF80 — 2026-12-14
- PSish main view: game logos rise and fade in (PS5 style) when the selected game changes. (`view_psish.c`)
- Not tested on a real Vita.

## v74 — 2026-12-14
- Fix: renamed games kept losing artwork saved under the new name after a rescan/reload (`cache.c`).
- NSWish: new card icon `DATA/nsw_card.png` (from supplied image, thinner subtler outline) beside titles in main view, recents and grid (`view_nswish.c`, `ui_grid.c`, `ui_common.h`). No longer tinted by Theme Color.
- NSWish is dark only: White/Light Theme Color no longer switches to light (`ui_common.c`).
- Theme & Appearance (`menus_settings.c`): PSish and Xish hide Theme Color and Panel Color; Cartridge hides Custom Background, Cover Shape, Cover Edges, Cover Size, Highlight Zoom. Saved values kept.
- Applied to main. Not tested on a real Vita.


## v75 — 2026-12-14
- Renamed games: original title is now kept (`original_titles.dat`); covers, backgrounds, logos and custom art are found under either name (`cache.c`, `cache.h`, `ui_common.c`). Applied to main. Not tested on a real Vita.

## v0.5.3 - 2026-12-14
- Release build of MF80 / v75. App version 00.53 (param.sfo, About screen, user-agent). VPK: modernflow_v0.5.3.vpk.

## v0.5.4 - 2026-12-15
- New Flixish theme (cinema-dark streaming UI based on DECKish, placed before Cartridge). App version 00.54. VPK: MFv0.5.4.vpk.

## v0.5.4 cartridge color fix - 2026-12-17
- Cartridge Color now tints only the plastic: each art side has `*_plastic.png` (grey shading, tinted) and `*_metal.png` (pins, floppy shutter/hub, discs; untinted). The original art is not drawn when a color is set, so no original color shows in seams or edges. Default color is unchanged.
- Removed the dark-shell overlay fan and the hand-placed restore rectangles/circles.
- Silhouette contours regenerated from the front art (curved corners). Small screws outside the metal areas take the shell color.
- Files: `src/ui/cart_3d.c`, `src/ui/cart_25d_contours.h`, `assets/cart_25d/*`, `tools/gen_cart_masks.py` (new). Version unchanged. Main updated. Built with VitaSDK 2026-05-24 on Linux. Not tested on a real Vita.

## v0.5.4 floppy mask / UMD art fix - 2026-12-17
- Floppy: shutter and window outlines retraced from the art (8x smoothed), hub circle re-centred.
- PSP UMD: game art is center-cropped to a square (no stretch), ring re-fitted to the disc circle (center and radius), 48 segments.
- Files: `src/ui/cart_3d.c`, `tools/gen_cart_masks.py`, `assets/cart_25d/floppy_disk_*_metal.png`. Main updated. Not tested on a real Vita.

## v0.5.4 cartridge bottom views - 2026-12-17
- Cartridge theme: the bottom edge of the 3D cartridge is textured with the supplied bottom views (18 of 19; Vectrex shares the Atari mesh, so its art is unused). Vita, GB, GBA, PS1 disc and ColecoVision had no art and are unchanged.
- Cartridge depth now follows each bottom view proportion. Textures are fully opaque (no blank seams). Cartridge Color tints the plastic of the bottom too; contacts and floppy shutter stay metal.
- The bottom is seen when the selected cartridge is tilted; the default head-on view is unchanged.
- Files: `src/ui/cart_3d.c`, `tools/gen_cart_bottoms.py` (new), `tools/cart_bottoms_sheet.png` (new), `assets/cart_25d/*_bottom*.png`. Main updated. Not tested on a real Vita.

## v0.5.4 remaining bottom views - 2026-12-17
- Added bottom views for Vita, GB, GBA, PS1 disc and ColecoVision (second supplied sheet). Their depth follows the art, as for the others.
- Files: `tools/gen_cart_bottoms.py`, `tools/cart_bottoms_sheet2.png` (new), `assets/cart_25d/*_bottom*.png`. Main updated. Not tested on a real Vita.

## v0.5.4 real-life thickness - 2026-12-17
- Cartridge depth now comes from real width/thickness in mm (table `k_cart_mm` in `src/ui/cart_3d.c`; approximate values, not measured). Bottom-view art is scaled to that depth.
- Main updated. Not tested on a real Vita.

## v0.5.4 cartridge layout - 2026-12-17
- Cartridge theme main view only, following the supplied mockup: category tabs (top), status capsule, centred selection with angled side items, side arrows, floor grid, platform and title ID badges, title with Launch button, page dots, position counter, button hints. Tabs, arrows and Launch work by touch.
- Selection now stays centred with 5 or fewer games. The mockup's game-name chips were left out (they repeat the carousel).
- File: `src/ui/view_nswish.c`. Version unchanged. Main updated. Built with VitaSDK snapshot 2026-12-16 on Linux. Not tested on a real Vita.

## v0.5.4 cartridge dark mode / visible thickness - 2026-12-17
- Cartridge theme backdrop is now dark (was warm paper) (`ui_common.c`).
- The centred cartridge rests slightly turned so its side shows; depth is real thickness / real width from `k_cart_mm` (values approximate, unchanged) (`view_nswish.c`).
- Main updated. Not tested on a real Vita.

## v0.5.4 cartridge thickness values - 2026-12-17
- `k_cart_mm` (`cart_3d.c`) updated from https://consolemods.org/wiki/Dimensions_for_Game_Cartridges for GB, SNES, Genesis, Neo Geo, GG, SMS, 32X, HuCard, Atari, Coleco. NES, N64, DS already matched.
- Not checked against that page: Vita, UMD, PS1 disc, GBA, 3DS, WonderSwan, NGPC, floppy, SD, microSD (left as before).
- Main updated. Not tested on a real Vita.

## v0.5.4 cartridge dimensions check - 2026-12-17
- Changed: WonderSwan 66x6 mm, Neo Geo Pocket 53x9 mm (thegamer.com/all-cartridge-consoles-size-ranked; another listing differs for NGP).
- Confirmed by published figures: Vita 22x2 (ConsoleMods), UMD 64x4.2, SD 24x2.1, microSD 11x1, floppy, 3DS 3.8 thick.
- Unconfirmed: GBA 57x7.6 (ConsoleMods row looks inconsistent); PS1 disc 120x1.2 is the CD standard, not rechecked.
- Published dimensions only, no physical measurements. Main updated. Not tested on a real Vita.

## v0.5.4 Vita/GBA bottom art and side ridges - 2026-12-17
- Vita and GBA bottom views replaced with the supplied images (GBA label bulge trimmed, circuit board keeps its colour with Cartridge Color).
- Straight side and top walls repeat the edge ridges/seam of each cartridge bottom view. Curved parts and discs unchanged.
- Files: `src/ui/cart_3d.c`, `tools/gen_cart_bottoms.py`, `tools/cart_bottom_vita.png`, `tools/cart_bottom_gba.png` (new), `assets/cart_25d/{vita_card,gba_cart}_bottom*.png`. Main updated. Not tested on a real Vita.

## v0.5.4 new Vita/GBA bottom images - 2026-12-17
- Vita and GBA cartridge bottom views replaced with the newly supplied images (black backdrop removed on Vita; label text and bulge cropped on GBA).
- Applies to the 3D cartridge (Cartridge theme). Flixish has no 3D cartridge, so it is unchanged.
- Files: `tools/cart_bottom_vita.png`, `tools/cart_bottom_gba.png`, `assets/cart_25d/{vita_card,gba_cart}_bottom*.png`, `build/`. No source code changes. Version unchanged. Built with VitaSDK snapshot 20261216 on Linux. Not tested on a real Vita.

## v0.5.4 new 3DS bottom image - 2026-12-17
- 3DS cartridge bottom view replaced with the supplied image (black backdrop removed). Cartridge theme 3D cartridge.
- Files: `tools/cart_bottom_3ds.png` (new), `tools/gen_cart_bottoms.py`, `assets/cart_25d/3ds_cart_bottom*.png`, `build/`. Version unchanged. VPK repacked (no code change). Not tested on a real Vita.

## v0.5.4 new DS bottom image - 2026-12-17
- DS cartridge bottom view replaced with the supplied image (white backdrop removed). Cartridge theme 3D cartridge.
- Files: `tools/cart_bottom_nds.png` (new), `tools/gen_cart_bottoms.py`, `assets/cart_25d/nds_cart_bottom*.png`, `build/`. Version unchanged. VPK repacked (no code change). Not tested on a real Vita.

## v0.5.4 bottom slot alignment - 2026-12-17
- Reviewed all 23 cartridge bottom views against their back art. 3DS (17), DS (17) and Vita (10) bottom slots realigned to the back-face pins.
- Other bottoms have no back-face pins running into them (enclosed connectors, discs, cards) and are unchanged, except noted: WonderSwan pins and bottom board differ slightly in width (not changed).
- Files: `tools/align_cart_bottoms.py` (new, run after gen_cart_bottoms.py), `assets/cart_25d/{3ds_cart,nds_cart,vita_card}_bottom*.png`, `build/`. No code change. Not tested on a real Vita.

## v0.5.4 textured bottom corners - 2026-12-17
- Angled and curved bottom corner walls now use the bottom-view art instead of a flat colour (walls facing down by 0.2 or more, was 0.7). UMD and PS1 disc unchanged.
- Files: `src/ui/cart_3d.c`, `build/`. Built with VitaSDK snapshot 20261216 on Linux. Not tested on a real Vita.

## v0.5.4 front ridges wrap the sides - 2026-12-17
- Side walls now carry the front art edge detail through the depth (half strength over the bottom-view parting line), down to the textured bottom corners. Follows Cartridge Color. UMD and PS1 disc unchanged.
- Files: `src/ui/cart_3d.c`, `build/`. Built with VitaSDK snapshot 20261216 on Linux. Not tested on a real Vita.

## v0.5.4 faster install - 2026-12-17
- The 207 cartridge images ship as one file, `cart_25d.pak`, so the VPK has 383 files instead of 589. Images unchanged. User overrides in `ux0:/data/ModernFlow/cart_25d/` for front/back still work.
- Files: `tools/pack_vpk.py`, `src/ui/cart_3d.c`, `src/platform/vita_gfx.{c,h}`, `build/`. Pack with `tools/pack_vpk.py`. Built with VitaSDK snapshot 20261216 on Linux. Install time and loading not tested on a real Vita.

## v0.5.4 pins stay aligned when tilting - 2026-12-17
- Bottom walls are drawn in small cells (were one quad per wall, which warped the slots when tilted). Front/back faces use an 8x8 grid (was 4x4). Bottom art now spans the same width as the faces.
- Files: `src/ui/cart_3d.c`, `build/`. Built with VitaSDK snapshot 20261216 on Linux. Not tested on a real Vita.

## v0.5.4 moving shine - 2026-12-17
- Cartridge theme: a slanted light band sweeps across the front and back as the cartridge turns (additive light, weaker on light shells). Art unchanged.
- Files: `src/ui/cart_3d.c`, `build/`. Built with VitaSDK snapshot 20261216 on Linux. Not tested on a real Vita.

## v0.5.4 alpha-masked shine & top rim light - 2026-12-17
- Cartridge theme: alpha-masked diagonal glossy sweep (`48` fine strips with standard alpha blend clipped to `plastic_tex`/`face_tex` alpha > 0, moving opposite to tilt `0.65 - fn_w.x * 1.65 + fn_w.y * 0.85`).
- Added faint overhead top-bevel rim highlight along `ct->pts[i].y > 0` in `cart_3d_draw`.
- Cartridge theme rotation (`view_nswish.c`): unselected cartridges stay tilted (`ry = -clamp(d, -1, 1) * 0.48`, `rx = 0.08`), focused cartridge faces the screen with a slight tilt (`rx = 0.06`, `ry = -0.20`), and after 2s of idle focus it slowly rotates across `ry`, `rx`, and `rz` so all sides become visible.
- Deleted unused legacy 2D cartridge overlay assets in `assets/DATA/cart/`.
- Cartridge theme menus, settings, keyboard, game details/context menus, and grid/library pages now use the Flixish UI (`keyboard.c`, `menus_game.c`, `menus_skin.c`, `ui_common.c`, `ui_grid.c`).
- Fitted `gb_cart_bottom{,_plastic}.png` (`256x36`) and `gba_cart_bottom{,_plastic}.png` (`256x35`, aligned to `0.031..0.965` body width) with clamped opaque corners (`cart_25d.pak` repacked).
- Files: `src/ui/cart_3d.c`, `src/ui/view_nswish.c`, `src/ui/keyboard.c`, `src/ui/menus_game.c`, `src/ui/menus_skin.c`, `src/ui/ui_common.c`, `src/ui/ui_grid.c`, `assets/cart_25d/`, `assets/DATA/cart/` (deleted), `build/`. Built with VitaSDK on Windows. Not tested on a real Vita.

## v0.5.4 pin grooves reach the bottom edge - 2026-12-17
- Vita, DS and 3DS back art: pin grooves now run down to the bottom edge and join the bottom-view slots (no blank lip between them). All 21 non-disc cartridges were checked in a software render; no other art changed.
- Files: `tools/extend_cart_grooves.py` (new, run after align_cart_bottoms.py), `assets/cart_25d/{3ds_cart,nds_cart,vita_card}_back{,_plastic,_metal}.png`, `build/*.vpk` (cart_25d.pak replaced; eboot.bin unchanged, no code change). Not tested on a real Vita.

## v0.5.4 brighter GB and GBA walls - 2026-12-17
- Game Boy and GBA cartridges only: top and side walls are shaded much less, so they sit close to the face brightness.
- Files: `src/ui/cart_3d.c`, `build/`. Built with VitaSDK snapshot 20261216 on Linux. Not tested on a real Vita.

## v0.5.4 brighter walls on all cartridges - 2026-12-17
- The GB/GBA wall brightness now applies to every cartridge and card, including SD and microSD. UMD and PS1 disc unchanged.
- SD/microSD pin art unchanged: their pins are at the top and there is no top-edge slot art to join them to.
- Files: `src/ui/cart_3d.c`, `build/`. Built with VitaSDK snapshot 20261216 on Linux. Not tested on a real Vita.

## v0.5.4 contact slots on SD, microSD and WonderSwan - 2026-12-17
- New slot art on the top edge of SD and microSD and the bottom edge of WonderSwan, lined up with the back-art pins. Drawn over the wall, so it follows any cartridge color.
- Files: `tools/gen_cart_edge_slots.py` (new), `assets/cart_25d/{sd_card,micro_sd,wswan_cart}_edge.png` (new), `src/ui/cart_3d.c`, `build/`. Built with VitaSDK snapshot 20261216 on Linux. Checked in a software render only; not tested on a real Vita.

## v0.5.4 smaller centered Eureka emboss - 2026-12-17
- Reduced the `"Eureka"` branding size across all 23 cartridge back textures (`*_back.png` and `*_back_plastic.png`) and centered it on both X and Y axes inside each cartridge's pill/recess using its visual ink bounding box.
- Replaced the harsh white/black bevel with a subtle, natural intruded (debossed) molded-plastic shading that modulates each cartridge's own plastic shade colors (including neutral `*_back_plastic.png` tinting).
- Files: `assets/cart_25d/*_back{,_plastic}.png`, `cart_25d.pak` (repacked in VPK).

## v0.5.4 side wall shading & front-to-back extrusions - 2026-12-17
- Restored 3D directional shading (`diff + spec + fres`) on cartridge side and top walls (`cart_3d.c`, replacing flat `bright_walls` shading).
- Side and top walls now split at `z = 0` so the front half extrudes `front_tex` (`plastic_tex[0]`) edge ridges/lines and the back half extrudes `back_tex` (`plastic_tex[1]`, `1 - u` mirrored) edge ridges/lines, lit by the rotated wall normal and connecting through `k_wall_lines` to the back face.
- Files: `src/ui/cart_3d.c`, `build/eboot.bin`, `CHANGELOG.md`. Built with VitaSDK 15.2.0 on Windows. Not tested on a real Vita.

## v0.5.4 remove recents bottom panel in Cartridge theme - 2026-12-17
- `view_nswish.c`: disabled the recents bottom panel (`rec_open`, `nsw_focus == 1`, and D-pad Down focus) when `VIEW_CARTRIDGE` is active (`NSWish` theme unchanged).
- Files: `src/ui/view_nswish.c`, `build/eboot.bin`, `CHANGELOG.md`. Built with VitaSDK 15.2.0 on Windows. Not tested on a real Vita.

## v0.5.4 Cartridge hero-left & upper-right row layout - 2026-12-17
- Implemented 1:1 light studio grid + 4-edge vignette Cartridge UI (`view_nswish.c`), 5-cartridge carousel with white launch pill, slide-in white `Menu` (`Home`, `Library`, `Store`, `Files`, `Search`, `Settings`, `PS Vita`, `Exit`), centered white `GAME DETAILS` modal (`menus_game.c` with 3D cartridge preview & light metadata table), and centered white `SETTINGS` modal (`menus_skin.c`).
- Files: `src/ui/view_nswish.c`, `src/ui/menus_game.c`, `src/ui/menus_skin.c`, `build/eboot.bin`, `CHANGELOG.md`. Built with VitaSDK 15.2.0 on Windows. Not tested on a real Vita.
