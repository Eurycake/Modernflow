#include "platform/vita_sys.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_db.h"
#include "platform/vita_net.h"
#include "platform/async_tex.h"
#include "core/debug_log.h"
#include "core/types.h"
#include "core/lang.h"
#include "core/systems.h"
#include "core/cores.h"
#include "core/config.h"
#include "core/cache.h"
#include "core/plugins.h"
#include "scanner/scanner.h"
#include "scanner/launcher.h"
#include "scanner/gamedesc.h"
#include "ui/ui_common.h"
#include "ui/view_psish.h"
#include "ui/cart_3d.h"
#include "ui/view_deckish.h"
#include "ui/view_flixish.h"
#include "ui/view_xish.h"
#include "ui/view_nswish.h"
#include "ui/view_cartridge.h"
#include "ui/menus_settings.h"
#include "ui/menus_game.h"
#include "ui/menus_skin.h"
#include "ui/recovery.h"
#include <string.h>
static bool is_game_menu(int menu_id) {
    return menu_id == 1 || (menu_id >= 20 && menu_id <= 27);
}
static void sync_menu_transition(int *prev_menu) {
    if (g_app.show_menu == *prev_menu) return;
    if (g_app.show_menu == 0) {
        menus_settings_reset(0);
    } else if (is_game_menu(g_app.show_menu)) {
        ui_ensure_menu_assets();
        menus_game_reset(g_app.show_menu);
    } else {
        ui_ensure_menu_assets();
        menus_settings_reset(g_app.show_menu);
    }
    *prev_menu = g_app.show_menu;
}
static void boot_tick_timed(uint32_t budget_ms) {
    uint64_t t0 = sys_get_time_ms();
    async_tex_tick_ex(1, 512 * 1024);
    while (async_tex_upload_ready() && sys_get_time_ms() - t0 < budget_ms) async_tex_tick_ex(1, 512 * 1024);
}
static void boot_preload_blocking(uint32_t cap_ms) {
    ui_show_boot_background();
    async_tex_set_burst(true);
    uint64_t t0 = sys_get_time_ms();
    while (sys_get_time_ms() - t0 < cap_ms) {
        async_tex_tick_ex(8, 8 * 1024 * 1024);
        ui_category_preloader_tick();
        if (g_app.active_view_list.count == 0 || ui_boot_preload_done()) break;
        sys_sleep_ms(1);
    }
    async_tex_set_burst(false);
}
static void draw_active_view_frozen(void) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH:   view_deckish_draw(); break;
        case VIEW_FLIXISH:   view_flixish_draw(); break;
        case VIEW_XISH:      view_xish_draw();    break;
        case VIEW_NSWISH:    view_nswish_draw();    break;
        case VIEW_CARTRIDGE: view_cartridge_draw(); break;
        case VIEW_PSISH:
        default:             view_psish_draw();   break;
    }
}
static void boot_prebuild_masks(void) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH: view_deckish_boot_prebuild(); break;
        case VIEW_FLIXISH: view_flixish_boot_prebuild(); break;
        case VIEW_XISH:    view_xish_boot_prebuild();    break;
        case VIEW_NSWISH:    break;
        case VIEW_CARTRIDGE: cart_3d_init();
        case VIEW_PSISH:
        default:           view_psish_boot_prebuild();   break;
    }
}
static void boot_build_list(void) {
    int sc = g_app.cfg.startCategory;
    if (sc == 50) sc = 0; /* Last Played Game: launcher_restore_last_launched switches category */
    if (sc >= 51 && (sc - 51 >= g_app.collection_count)) sc = 0;
    if (sc != 49 && !config_is_category_visible(sc)) sc = 0;
    g_app.current_category = sc;
    g_app.selected_index = 0;
    g_app.show_menu = 0;
    g_app.running = true;
    cache_rebuild_active_list();
    if (g_app.active_view_list.count == 0 && g_app.all_games.count > 0) {
        g_app.current_category = 0;
        g_app.selected_index = 0;
        cache_rebuild_active_list();
    }
    if (g_app.active_view_list.count == 0 && g_app.all_games.count > 0) {
        g_app.cfg.showMissingCovers = 1;
        g_app.cfg.filterGames = 0;
        g_app.cfg.showHidden = 1;
        cache_rebuild_all_and_favorites();
        g_app.current_category = 0;
        g_app.selected_index = 0;
        cache_rebuild_active_list();
    }
}
int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;
    sys_init();
    gfx_init();
    ui_show_boot_background();
    ui_show_boot_background();
    gfx_fonts_init();
    bool first_boot = !cache_native_exists();
    if (first_boot) {
        ui_show_initial_boot_splash();
    }
    input_init();
    audio_init();
    db_system_init();
    net_init();
    gamedesc_init();
    async_tex_init(40 * 1024 * 1024);
    char boot_params[512] = "";
    sys_get_boot_params(boot_params, sizeof(boot_params));
    if (strstr(boot_params, "recovery") != NULL) {
        recovery_run();
        async_tex_shutdown();
        gamedesc_shutdown();
        net_shutdown();
        audio_shutdown();
        gfx_shutdown();
        sys_shutdown();
        sys_exit();
        return 0;
    }
    plugin_clear_stale_launch_req();
    plugin_repair();
    systems_init();
    cores_init();
    config_init();
    lang_load(g_app.cfg.setLanguage);
    launcher_load_adrenaline_opts();
    cache_init();
    ui_common_init();
    bool native_cache = cache_native_exists();
    bool has_cache = native_cache && cache_load_all();
    int early_count = -1;
    if (has_cache && g_app.cfg.startupScan != 1) {
        boot_build_list();
        launcher_restore_last_launched();
        ui_boot_preload_async();
        boot_preload_blocking(2000);
        early_count = g_app.all_games.count;
    }
    ui_set_initial_setup_mode(!has_cache);
    if (!has_cache || !native_cache || g_app.cfg.startupScan == 1) {
        scanner_run_full_scan(ui_render_scan_progress);
    } else {
        scanner_quick_detect_new_vita_apps();
    }
    if (g_app.all_games.count == 0) {
        scanner_run_full_scan(ui_render_scan_progress);
    }
    if (!has_cache) {
        ui_run_initial_artwork_setup();
    }
    ui_set_initial_setup_mode(false);
    char first_new_key[300] = "";
    bool has_new_game = config_sync_new_games_after_scan(first_new_key, sizeof(first_new_key));
    boot_build_list();
    bool focused_new = false;
    if (g_app.cfg.startCategory == 50) {
        focused_new = launcher_restore_last_launched();
    }
    if (!focused_new && has_new_game) {
        focused_new = ui_focus_game_by_new_key(first_new_key);
    }
    if (!focused_new) {
        launcher_restore_last_launched();
    }
    ui_views_reset_for_style_change();
    if (early_count != g_app.all_games.count || has_new_game) {
        ui_boot_preload_async();
        boot_preload_blocking(500);
    }
    boot_prebuild_masks();
    debug_log_init();
    ui_maybe_prompt_fast_cache();
    int prev_menu = 0;
    uint64_t last_cart_poll = 0;
    uint64_t last_spike_log = 0;
    uint64_t prev_frame_ms = sys_get_time_ms();
    uint32_t up_budget_ms = 3;
    int up_calm = 0;
    while (g_app.running) {
        {
            uint64_t fnow = sys_get_time_ms();
            uint64_t ft = fnow - prev_frame_ms;
            prev_frame_ms = fnow;
            if (ft >= 20) { if (up_budget_ms > 1) up_budget_ms--; up_calm = 0; }
            else if (ft <= 17 && ++up_calm >= 8) { if (up_budget_ms < 8) up_budget_ms++; up_calm = 0; }
            if (ft >= 250 && fnow - last_spike_log >= 2000) {
                last_spike_log = fnow;
                debug_log_flush("frame_spike: %lums view=%d cat=%d idx=%d vram=%luKB",
                                (unsigned long)ft, g_app.cfg.ps5ViewStyle,
                                g_app.current_category, g_app.selected_index,
                                (unsigned long)(async_tex_vram_used() / 1024u));
            }
        }
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        bool boot_busy = ui_boot_wait_update();
        uint64_t now = sys_get_time_ms();
        if (now - last_cart_poll > 1000) {
            scanner_poll_cartridge();
            last_cart_poll = now;
        }
        if (boot_busy) {
            bool anim_over = ui_boot_anim_done();
            async_tex_set_burst(anim_over);
            if (anim_over) async_tex_tick_ex(8, 8 * 1024 * 1024);
            else boot_tick_timed(up_budget_ms);
            ui_category_preloader_tick();
        } else if (async_tex_set_burst(false), !ui_boot_anim_done()) {
            async_tex_tick_ex(1, 128 * 1024);
        } else if (ui_is_fast_scrolling()) {
            async_tex_tick_ex(0, 0);
        } else {
            async_tex_tick(1);
            ui_category_preloader_tick();
        }
        ui_music_tick();
        if (g_app.need_rescan) {
            g_app.need_rescan = false;
            async_tex_bump_generation();
            scanner_run_full_scan(ui_render_scan_progress);
            char rescan_new[300] = "";
            bool got_new = config_sync_new_games_after_scan(rescan_new, sizeof(rescan_new));
            if (g_app.active_view_list.count == 0 && g_app.all_games.count > 0) {
                g_app.cfg.showMissingCovers = 1;
                g_app.cfg.filterGames = 0;
                g_app.cfg.showHidden = 1;
                cache_rebuild_all_and_favorites();
                g_app.current_category = 0;
                g_app.selected_index = 0;
                cache_rebuild_active_list();
                ui_views_reset_for_style_change();
            }
            if (got_new && ui_focus_game_by_new_key(rescan_new)) {
                ui_views_reset_for_style_change();
            }
            ui_boot_preload();
        }
        sync_menu_transition(&prev_menu);
        mskin_bgimp_tick();
        if (g_app.show_menu != 0) {
            if (is_game_menu(g_app.show_menu)) menus_game_update();
            else menus_settings_update();
        } else if (mskin_dd_is_open()) {
            mskin_dd_update();
        } else {
            switch (g_app.cfg.ps5ViewStyle) {
                case VIEW_DECKISH:   view_deckish_update(); break;
                case VIEW_FLIXISH:   view_flixish_update(); break;
                case VIEW_XISH:      view_xish_update();    break;
                case VIEW_NSWISH:    view_nswish_update();    break;
                case VIEW_CARTRIDGE: view_cartridge_update(); break;
                case VIEW_PSISH:
                default:             view_psish_update();   break;
            }
        }
        sync_menu_transition(&prev_menu);
        gfx_begin_frame();
        if (g_app.show_menu != 0) {
            if (is_game_menu(g_app.show_menu)) menus_game_draw();
            else menus_settings_draw();
        } else {
            switch (g_app.cfg.ps5ViewStyle) {
                case VIEW_DECKISH:   view_deckish_draw(); break;
                case VIEW_FLIXISH:   view_flixish_draw(); break;
                case VIEW_XISH:      view_xish_draw();    break;
                case VIEW_NSWISH:    view_nswish_draw();    break;
                case VIEW_CARTRIDGE: view_cartridge_draw(); break;
                case VIEW_PSISH:
                default:             view_psish_draw();   break;
            }
            mskin_dd_draw();
        }
        mskin_bgimp_draw();
        ui_boot_wait_draw();
        gfx_end_frame();
        if (g_app.show_menu == 0 && !mskin_dd_is_open()) {
            ui_batch_preload_check(draw_active_view_frozen);
        }
    }
    debug_log_shutdown();
    ui_common_shutdown();
    cache_shutdown();
    lang_shutdown();
    async_tex_shutdown();
    gamedesc_shutdown();
    net_shutdown();
    audio_shutdown();
    gfx_shutdown();
    sys_shutdown();
    sys_exit();
    return 0;
}
