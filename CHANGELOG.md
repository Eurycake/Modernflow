# Change log

## v0.5.1 — 2026-12-11 (release)
- Release name: ModernFlow v0.5.1. App version in the VPK: `00.51`.
- No gameplay, layout or settings change from the v65 build. The VPK keeps the
  tested `eboot.bin` from MF65. Only the version metadata changed.
- About line and User-Agent string now say v0.5.1 in the source. They take
  effect on the next build; the MF65 binary still prints v0.50 in About.
- Repo files added: README.md, .gitignore. `build/libbearssl.a` is now in the
  repo so a clone can link.
- `tools/build_native.sh` now uses the setjmp wraps and the layout pad retry
  loop (same as `tools/build_linux.sh`), finds the `.exe` tools on Windows,
  and accepts `SYSROOT_HARDFP` for an external sysroot.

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
