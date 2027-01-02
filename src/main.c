#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include "platform/vita_sys.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_db.h"
#include "platform/vita_net.h"
#include "platform/async_tex.h"
#include "platform/dxt_cache.h"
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
#include <stdio.h>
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
        case VIEW_CARTRIDGE: cart_3d_init(); break;
        case VIEW_PSISH:
        default:           view_psish_boot_prebuild();   break;
    }
}
static void boot_build_list(void) {
    int sc = g_app.cfg.startCategory;
    if (sc == 50) sc = 0;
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
        cache_rebuild_all_and_favorites();
        g_app.current_category = 0;
        g_app.selected_index = 0;
        cache_rebuild_active_list();
    }
}

static const char *s_bs_name[48];
static unsigned long s_bs_at[48];
static int s_bs_n = 0;
static uint64_t s_bs_t0 = 0;
void mf_boot_mark(const char *name) {
    if (s_bs_n < 48) { s_bs_name[s_bs_n] = name; s_bs_at[s_bs_n++] = (unsigned long)((sceKernelGetProcessTimeWide() - s_bs_t0) / 1000ULL); }
}
#define BOOT_STEP(n) mf_boot_mark(n)
static unsigned long s_cores_ms = 0;
static uint32_t g_boot_screen_us = 0;
extern volatile uint32_t g_tex_read_us;
static int cores_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    cores_init();
    s_cores_ms = (unsigned long)((sceKernelGetProcessTimeWide() - t0) / 1000ULL);
    return 0;
}

int main(int argc, char *argv[]) {
    uint64_t boot_t0 = sceKernelGetProcessTimeWide();
    s_bs_t0 = boot_t0;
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
    async_tex_init(32 * 1024 * 1024);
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
    BOOT_STEP("plugin_repair");
    systems_init();
    BOOT_STEP("systems_init");
    SceUID cores_th = -1;
    if (!first_boot) {
        cache_prefetch_start();
        cores_th = sceKernelCreateThread("mf_cores", cores_thread, 0x10000100, 0x20000, 0, 0x00070000, NULL);
        if (cores_th >= 0 && sceKernelStartThread(cores_th, 0, NULL) < 0) {
            sceKernelDeleteThread(cores_th);
            cores_th = -1;
        }
    }
    if (cores_th < 0) cores_init();
    BOOT_STEP("cores_start");
    config_init();
    dxt_cache_set_skip_bg(g_app.cfg.hdBackgrounds != 0);
    BOOT_STEP("config_init");
    lang_load(g_app.cfg.setLanguage);
    BOOT_STEP("lang_load");
    launcher_load_adrenaline_opts();
    BOOT_STEP("adrenaline_opts");
    cache_init();
    BOOT_STEP("cache_init");
    ui_common_init();
    BOOT_STEP("ui_common_init");
    if (cores_th >= 0) {
        sceKernelWaitThreadEnd(cores_th, NULL, NULL);
        sceKernelDeleteThread(cores_th);
    }
    BOOT_STEP("cores_done");
    bool native_cache = cache_native_exists();
    bool has_cache = native_cache && cache_load_all();
    BOOT_STEP("cache_load_all");
    int early_count = -1;
    bool early_built = false;
    bool early_restored = false;
    bool scan_changed = false;
    if (has_cache && g_app.cfg.startupScan != 1) {
        boot_build_list();
        early_built = true;
        BOOT_STEP("build_list");
        early_restored = launcher_restore_last_launched();
        BOOT_STEP("restore_last");
        ui_boot_preload_async();
        BOOT_STEP("boot_list");
        early_count = g_app.all_games.count;
    }
    ui_set_initial_setup_mode(!has_cache);
    if (!has_cache || !native_cache || g_app.cfg.startupScan == 1) {
        scanner_run_full_scan(ui_render_scan_progress);
        scan_changed = true;
    } else {
        scan_changed = scanner_quick_detect_new_vita_apps();
        BOOT_STEP("scanner_quick_detect_new_vita_apps");
    }
    if (g_app.all_games.count == 0) {
        scanner_run_full_scan(ui_render_scan_progress);
        scan_changed = true;
    }
    if (!has_cache) {
        ui_run_initial_artwork_setup();
    }
    ui_set_initial_setup_mode(false);
    char first_new_key[300] = "";
    bool has_new_game = config_sync_new_games_after_scan(first_new_key, sizeof(first_new_key));
    BOOT_STEP("config_sync_new_games_after_scan");
    if (!early_built || scan_changed) {
        boot_build_list();
    }
    bool focused_new = false;
    if (g_app.cfg.startCategory == 50) {
        focused_new = (!early_built || scan_changed) ? launcher_restore_last_launched() : early_restored;
    }
    if (!focused_new && has_new_game) {
        focused_new = ui_focus_game_by_new_key(first_new_key);
    }
    if (!focused_new && (!early_built || scan_changed)) {
        launcher_restore_last_launched();
    }
    ui_views_reset_for_style_change();
    if (early_count != g_app.all_games.count || has_new_game) {
        ui_boot_preload_async();
    }
    boot_prebuild_masks();
    BOOT_STEP("boot_prebuild_masks");
    ui_ensure_view_icons();
    BOOT_STEP("ui_ensure_view_icons");
    {
        uint64_t warm_t0 = sys_get_time_ms();
        int warm = 0;
        do {
            async_tex_tick_ex(8, 8 * 1024 * 1024);
            gfx_begin_frame();
            draw_active_view_frozen();
            ui_boot_cover_bg();
            gfx_end_frame();
        } while ((++warm < 3 || !ui_boot_must_ready()) && sys_get_time_ms() - warm_t0 < 2000);
        ui_views_reset_for_style_change();
    }
    BOOT_STEP("main_screen_ready");
    debug_log_init();
    ui_maybe_prompt_fast_cache();
    BOOT_STEP("ui_maybe_prompt_fast_cache");
    int prev_menu = 0;
    uint64_t last_cart_poll = 0;
    uint64_t last_spike_log = 0;
    uint64_t prev_frame_ms = sys_get_time_ms();
    uint32_t last_upd_ms = 0, last_drw_ms = 0, last_pre_ms = 0;
    uint32_t last_in_ms = 0, last_cart_ms = 0, last_tex_ms = 0, last_mus_ms = 0;
    uint32_t last_end_ms = 0;
    uint32_t sf_frames = 0, sf_slow = 0, sf_worst = 0, sf_ms = 0, sf_sum[8] = {0};
    uint64_t sf_since = sys_get_time_ms();
    bool sf_skip = false;
    bool prev_boot_busy = false;
    bool was_paused = false;
    extern uint32_t g_fx_part_us[10];
    float sf_fx[10] = {0};
    for (int i = 0; i < s_bs_n; i++) debug_log_ram("boot_step: %s at=%lu", s_bs_name[i], s_bs_at[i]);
    debug_log_ram("boot_parallel: cores_ms=%lu cache_read_ms=%lu", s_cores_ms, cache_prefetch_ms);
    debug_log_flush_ram();
    debug_log_flush("boot: ms=%lu", (unsigned long)((sceKernelGetProcessTimeWide() - boot_t0) / 1000ULL));
    while (g_app.running) {
        sys_poll_power_events();
        bool sys_susp = sys_is_suspended();
        if (!sys_susp && sys_is_app_suspended()) {
            input_update(g_app.cfg.setSwap_X_O_buttons != 0);
            const InputState *inp = input_get();
            if (inp->buttons != 0 || inp->pressed != 0 || inp->touch_down || inp->touch_just_pressed ||
                inp->lx < -32 || inp->lx > 32 || inp->ly < -32 || inp->ly > 32 ||
                inp->rx < -32 || inp->rx > 32 || inp->ry < -32 || inp->ry > 32) {
                sys_clear_app_suspended();
            }
        }
        if (sys_susp || sys_is_app_suspended()) {
            if (!was_paused) {
                vita2d_wait_rendering_done();
                was_paused = true;
            }
            sceKernelDelayThreadCB(50000);
            gfx_mark_gpu_recovery();
            prev_frame_ms = sys_get_time_ms();
            continue;
        }
        if (was_paused) {
            was_paused = false;
            sceKernelDelayThreadCB(100000);
            gfx_mark_gpu_recovery();
            sys_set_overclock();
            sf_skip = true;
            prev_frame_ms = sys_get_time_ms();
        }
        {
            uint64_t fnow = sys_get_time_ms();
            uint64_t ft = fnow - prev_frame_ms;
            prev_frame_ms = fnow;
            if (sf_skip || g_app.show_menu != 0 || prev_menu != 0 || prev_boot_busy || last_pre_ms >= 250) {
                sf_skip = false;
            } else {
                sf_frames++;
                if (ft >= 20) {
                    const uint32_t part[8] = { last_in_ms, last_cart_ms, last_tex_ms, last_mus_ms,
                                               last_upd_ms, last_drw_ms, last_end_ms, last_pre_ms };
                    sf_slow++;
                    sf_ms += (uint32_t)ft;
                    if (ft > sf_worst) sf_worst = (uint32_t)ft;
                    for (int i = 0; i < 8; i++) sf_sum[i] += part[i];
                    for (int i = 0; i < 10; i++) sf_fx[i] += (float)g_fx_part_us[i] / 1000.0f;
                }
            }
            if (fnow - sf_since >= 5000) {
                if (sf_slow) {
                    debug_log_flush("slow_frames: view=%d cat=%d idx=%d slow=%lu/%lu worst=%lu avg_ms=%.1f "
                                    "in=%.1f cart=%.1f tex=%.1f mus=%.1f u=%.1f d=%.1f (end=%.1f) p=%.1f",
                                    g_app.cfg.ps5ViewStyle, g_app.current_category, g_app.selected_index,
                                    (unsigned long)sf_slow, (unsigned long)sf_frames, (unsigned long)sf_worst,
                                    (double)sf_ms / sf_slow,
                                    (double)sf_sum[0] / sf_slow, (double)sf_sum[1] / sf_slow,
                                    (double)sf_sum[2] / sf_slow, (double)sf_sum[3] / sf_slow,
                                    (double)sf_sum[4] / sf_slow, (double)sf_sum[5] / sf_slow,
                                    (double)sf_sum[6] / sf_slow, (double)sf_sum[7] / sf_slow);
                    if (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH) {
                        debug_log_flush("flix_draw: bg=%.1f top=%.1f covers=%.1f playtime=%.1f desc_read=%.1f lookup=%.1f logo=%.1f title=%.1f details=%.1f overlay=%.1f",
                                        (double)(sf_fx[0] / sf_slow), (double)(sf_fx[1] / sf_slow),
                                        (double)(sf_fx[2] / sf_slow), (double)(sf_fx[8] / sf_slow),
                                        (double)(sf_fx[9] / sf_slow), (double)(sf_fx[5] / sf_slow),
                                        (double)(sf_fx[6] / sf_slow), (double)(sf_fx[7] / sf_slow),
                                        (double)(sf_fx[3] / sf_slow),
                                        (double)(sf_fx[4] / sf_slow));
                    }
                    sf_skip = true;
                }
                for (int i = 0; i < 10; i++) sf_fx[i] = 0;
                sf_frames = sf_slow = sf_worst = sf_ms = 0;
                for (int i = 0; i < 8; i++) sf_sum[i] = 0;
                sf_since = fnow;
            }
            if (ft >= 250 && !prev_boot_busy && g_app.show_menu == 0 && prev_menu == 0 && fnow - last_spike_log >= 2000) {
                last_spike_log = fnow;
                debug_log_flush("frame_spike: %lums view=%d cat=%d idx=%d menu=%d u=%lu d=%lu p=%lu vram=%luKB in=%lu cart=%lu tex=%lu mus=%lu",
                                (unsigned long)ft, g_app.cfg.ps5ViewStyle,
                                g_app.current_category, g_app.selected_index,
                                g_app.show_menu, (unsigned long)last_upd_ms,
                                (unsigned long)last_drw_ms, (unsigned long)last_pre_ms,
                                (unsigned long)(async_tex_vram_used() / 1024u),
                                (unsigned long)last_in_ms, (unsigned long)last_cart_ms,
                                (unsigned long)last_tex_ms, (unsigned long)last_mus_ms);
            }
        }
        uint64_t t_in0 = sys_get_time_ms();
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        bool boot_busy = ui_boot_wait_update();
        prev_boot_busy = boot_busy;
        uint64_t now = sys_get_time_ms();
        last_in_ms = (uint32_t)(now - t_in0);
        if (now - last_cart_poll > 1000 && !boot_busy && ui_boot_anim_done()) {
            scanner_poll_cartridge();
            last_cart_poll = now;
        }
        {
            static uint64_t circle_t0 = 0;
            static uint32_t circle_worst = 0;
            static uint64_t circle_prev = 0;
            if (boot_busy && ui_boot_anim_done()) {
                uint32_t ft = circle_t0 ? (uint32_t)(now - circle_prev) : 0;
                if (!circle_t0) circle_t0 = now;
                if (ft > circle_worst) circle_worst = ft;
                circle_prev = now;
            } else if (!boot_busy && circle_t0) {
                debug_log_flush("boot_circle: ms=%lu worst_frame=%lu since_start=%lu",
                                (unsigned long)(now - circle_t0), (unsigned long)circle_worst,
                                (unsigned long)((sceKernelGetProcessTimeWide() - boot_t0) / 1000ULL));
                debug_log_flush("boot_circle_parts: read_ms_all_workers=%lu screen_ms=%lu",
                                (unsigned long)(g_tex_read_us / 1000u),
                                (unsigned long)(g_boot_screen_us / 1000u));
                circle_t0 = 0;
                circle_worst = 0;
            }
        }
        uint64_t t_tx0 = sys_get_time_ms();
        last_cart_ms = (uint32_t)(t_tx0 - now);
        if (boot_busy) {
            bool anim_over = ui_boot_anim_done();
            async_tex_set_burst(anim_over);
            if (anim_over) {
                uint64_t up0 = sceKernelGetProcessTimeWide();
                async_tex_tick_ex(4, 2 * 1024 * 1024);
                g_boot_screen_us += (uint32_t)(sceKernelGetProcessTimeWide() - up0);
            } else {
                async_tex_tick_ex(1, 128 * 1024);
            }
        } else if (async_tex_set_burst(false), !ui_boot_anim_done()) {
            async_tex_tick_ex(1, 128 * 1024);
        } else if (ui_is_fast_scrolling()) {
            async_tex_tick_ex(1, 256 * 1024);
        } else {
            async_tex_tick_ex(2, 512 * 1024);
            ui_category_preloader_tick();
        }
        uint64_t t_mu0 = sys_get_time_ms();
        last_tex_ms = (uint32_t)(t_mu0 - t_tx0);
        ui_music_tick();
        last_mus_ms = (uint32_t)(sys_get_time_ms() - t_mu0);
        if (g_app.need_rescan) {
            int rmode = g_app.rescan_mode;
            int rap = g_app.rescan_apptype;
            char rpath[512], rold[512];
            snprintf(rpath, sizeof(rpath), "%s", g_app.rescan_path);
            snprintf(rold, sizeof(rold), "%s", g_app.rescan_old_path);
            g_app.need_rescan = false;
            g_app.rescan_mode = 0;
            g_app.rescan_apptype = 0;
            g_app.rescan_path[0] = '\0';
            g_app.rescan_old_path[0] = '\0';
            async_tex_bump_generation();
            if (rmode == 2) {
                scanner_scan_system(rap, rold, ui_render_scan_progress);
            } else if (rmode == 3) {
                scanner_scan_auto_roots(rold, ui_render_scan_progress);
            } else if (rmode == 4) {
                scanner_scan_single_folder(rap, rpath, ui_render_scan_progress);
            } else {
                scanner_run_full_scan(ui_render_scan_progress);
            }
            char rescan_new[300] = "";
            bool got_new = config_sync_new_games_after_scan(rescan_new, sizeof(rescan_new));
            if (g_app.active_view_list.count == 0 && g_app.all_games.count > 0) {
                g_app.cfg.showMissingCovers = 1;
                g_app.cfg.filterGames = 0;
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
        uint64_t t_u0 = sys_get_time_ms();
        sync_menu_transition(&prev_menu);
        mskin_bgimp_tick();
        if (ui_hidden_update()) {
        } else if (g_app.show_menu != 0) {
            if (is_game_menu(g_app.show_menu)) menus_game_update();
            else menus_settings_update();
        } else if (mskin_dd_is_open()) {
            mskin_dd_update();
        } else if (!boot_busy && ui_boot_anim_done()) {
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
        uint64_t t_d0 = sys_get_time_ms();
        last_upd_ms = (uint32_t)(t_d0 - t_u0);
        gfx_begin_frame();
        bool fast_scr = ui_is_fast_scrolling();
        ui_set_no_resolve(fast_scr);
        ui_set_resolve_budget(fast_scr ? 0 : 1);
        async_tex_set_defer_requests(g_ui.fling.active);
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
        ui_hidden_draw();
        ui_set_no_resolve(false);
        ui_set_resolve_budget(-1);
        async_tex_set_defer_requests(false);
        mskin_bgimp_draw();
        ui_boot_wait_draw();
        uint64_t t_e0 = sys_get_time_ms();
        gfx_end_frame();
        uint64_t t_p0 = sys_get_time_ms();
        last_end_ms = (uint32_t)(t_p0 - t_e0);
        last_drw_ms = (uint32_t)(t_p0 - t_d0);
        if (g_app.show_menu == 0 && !mskin_dd_is_open()) {
            ui_batch_preload_check(draw_active_view_frozen);
        }
        last_pre_ms = (uint32_t)(sys_get_time_ms() - t_p0);
    }
    debug_log_shutdown();
    config_flush_new_games();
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
