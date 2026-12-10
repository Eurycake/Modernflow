#include "ui/menus_settings.h"
#include "ui/menus_skin.h"
#include "ui/menus_game.h"
#include "ui/cam_apikey.h"
#include "ui/ui_common.h"
#include "core/config.h"
#include "core/systems.h"
#include "core/cores.h"
#include "core/cache.h"
#include "core/lang.h"
#include "core/plugins.h"
#include "scanner/launcher.h"
#include "scanner/steamgrid.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_sys.h"
#include "platform/async_tex.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>

#define MF_BACKUP_ROOT "ux0:/data/ModernFlow_Backup"

static int s_sel = 0;
static int s_scroll = 0;
static int s_menu2_last = 0;
static int s_prev_menu_id = 0;
static int s_menu2_off = 0;

static bool s_reset_armed = false;

static int s_dl_mode = 0;

static bool s_show_timer = false;

static int s_rom_types[40];
static int s_rom_cnt = 0;
static int s_rom_sys_idx = 0;
static char s_browser_path[512] = "ux0:/";
static DirEntryInfo *s_browser_ents = NULL;
static int s_browser_count = 0;
static char s_not_found_msg[128] = "";

static int s_core_platforms[40];
static int s_core_plat_count = 0;
static int s_core_plat_idx = 0;

static const GameEntry *s_def_apps[512];
static int s_app_count = 0;

static int s_plugin_sel = 0;
static char s_plugin_msg[128] = "";
static bool s_init_enabled[3] = {false, false, false};

static const char *plugin_status_label(MfPluginId id) {
    if (!plugin_is_enabled(id)) return lang_get(LK_Not_installed);
    return plugin_is_managed(id) ? lang_get(LK_Installed) : lang_get(LK_Installed_external);
}

static const char *rtl_state_label(void) {
    if (!plugin_is_enabled(MF_PLUGIN_RETURN)) return lang_get(LK_Not_installed);
    if (plugin_legacy_return_present()) return "Old plugin";
    if (rtl_get_int("enabled", 1) == 0 || !rtl_launchers_has_self()) return lang_get(LK_Off);
    return plugin_is_managed(MF_PLUGIN_RETURN) ? lang_get(LK_On) : "On (external)";
}

static const char *rtl_skip_options[] = {
    "UP", "DOWN", "LEFT", "RIGHT", "L", "R", "SELECT", "START",
    "TRIANGLE", "CIRCLE", "CROSS", "SQUARE", "NONE"
};

static const int rtl_delay_options[] = { 0, 250, 500, 750, 1000, 1500, 2000, 3000 };

static void rtl_cycle_skip(void) {
    char cur[32];
    if (!rtl_config_get("skip_button", cur, sizeof(cur)) || !cur[0]) snprintf(cur, sizeof(cur), "UP");
    int n = (int)(sizeof(rtl_skip_options) / sizeof(rtl_skip_options[0]));
    int idx = 0;
    for (int i = 0; i < n; i++) {
        if (strcasecmp(cur, rtl_skip_options[i]) == 0) { idx = i; break; }
    }
    rtl_config_set("skip_button", rtl_skip_options[(idx + 1) % n]);
}

static void rtl_cycle_delay(void) {
    int cur = rtl_get_int("return_delay_ms", 1000);
    int n = (int)(sizeof(rtl_delay_options) / sizeof(rtl_delay_options[0]));
    int idx = 0;
    for (int i = 0; i < n; i++) {
        if (rtl_delay_options[i] == cur) { idx = i; break; }
    }
    char val[16];
    snprintf(val, sizeof(val), "%d", rtl_delay_options[(idx + 1) % n]);
    rtl_config_set("return_delay_ms", val);
}

static bool plugins_reboot_needed(void) {
    for (int i = 0; i < 3; i++) {
        if (plugin_is_enabled((MfPluginId)i) != s_init_enabled[i]) return true;
    }
    return false;
}

static void plugins_sync_reboot_lock(void) {
    if (plugins_reboot_needed()) sys_lock_home_button();
    else sys_unlock_home_button();
}

static bool s_data_confirm = false;

static bool s_vpk_install_busy = false;
static char s_data_msg[160] = "";

typedef struct {
    char name[128];
    char path[256];
    char label[128];
    bool legacy;
} BakEntry;

static BakEntry s_bak_list[64];
static int s_bak_count = 0;
static int s_bak_sel = 0;
static int s_bak_top = 0;
static int s_bak_confirm_kind = 0;
static int s_bak_confirm_idx = 0;

static const char *on_off(int v) {
    return v ? lang_get(LK_On) : lang_get(LK_Off);
}

static const char *view_style_name(int st) {
    switch (st) {
        case VIEW_PSISH:     return "PSish";
        case VIEW_DECKISH:   return "DECKish";
        case VIEW_XISH:      return "Xish";
        case VIEW_NSWISH:    return "NSWish";
        case VIEW_CARTRIDGE: return lang_get(LK_Cartridge_coming_soon);
        default:             return "PSish";
    }
}

static const char *panel_color_name(int idx) {
    if (idx <= 0 || idx > MF_COLOR_WHEEL_COUNT) return "Charcoal";
    return COLOR_WHEEL_NAMES[idx - 1];
}

static const char *cover_shape_name(int s) {
    if (s == 1) return lang_get(LK_Rectangle);
    if (s == 2) return lang_get(LK_Square);
    return lang_get(LK_Default);
}

static const char *cover_edge_name(int e) {
    if (e == 1) return lang_get(LK_Rounded_1);
    if (e == 2) return lang_get(LK_Rounded_2);
    return lang_get(LK_Sharp);
}

static const char *ps5_dynamic_theme_name(int m) {
    switch (m) {
        case 1: return lang_get(LK_PS5_Waves);
        case 2: return lang_get(LK_Particles);
        case 3: return lang_get(LK_Waves_Particles);
        default: return "Off";
    }
}

static void refresh_browser_dir(void) {
    sys_free_dir_list(s_browser_ents);
    s_browser_ents = NULL;
    s_browser_count = sys_list_dir(s_browser_path, &s_browser_ents);
}

static void build_rom_sys_list(void) {
    s_rom_cnt = 0;
    for (int i = 0; i < sys_def_count() && s_rom_cnt < 40; i++) {
        const SystemDef *sd = sys_def_at(i);
        if (sd->rom_dir_key) s_rom_types[s_rom_cnt++] = sd->app_type;
    }
    if (s_rom_sys_idx >= s_rom_cnt) s_rom_sys_idx = 0;
}

static int cmp_def_app_ptr(const void *a, const void *b) {
    const GameEntry *ga = *(const GameEntry *const *)a;
    const GameEntry *gb = *(const GameEntry *const *)b;

    int pa = (ga->app_type == 0 || ga->app_type == 42) ? 0 : 1;
    int pb = (gb->app_type == 0 || gb->app_type == 42) ? 0 : 1;
    if (pa != pb) return pa - pb;
    return strcasecmp(ga->apptitle, gb->apptitle);
}

static void build_installed_apps_list(void) {
    static const int types[4] = { 0, 42, 1, 39 };
    s_app_count = 0;
    for (int ti = 0; ti < 4 && s_app_count < 512; ti++) {
        const GameList *gl = &g_app.by_apptype[types[ti]];
        for (int i = 0; i < gl->count && s_app_count < 512; i++) {
            const GameEntry *g = &gl->items[i];
            if (!g->name[0]) continue;
            bool dup = false;
            for (int k = 0; k < s_app_count; k++) {
                if (strcmp(s_def_apps[k]->name, g->name) == 0) { dup = true; break; }
            }
            if (!dup) s_def_apps[s_app_count++] = g;
        }
    }
    if (s_app_count > 1) {
        qsort(s_def_apps, (size_t)s_app_count, sizeof(const GameEntry *), cmp_def_app_ptr);
    }
}

static const char *find_app_title_by_id(const char *id) {
    if (!id || !id[0]) return "None";
    static const int types[4] = { 0, 42, 1, 39 };
    for (int ti = 0; ti < 4; ti++) {
        const GameList *gl = &g_app.by_apptype[types[ti]];
        for (int i = 0; i < gl->count; i++) {
            if (strcmp(gl->items[i].name, id) == 0) return gl->items[i].apptitle;
        }
    }
    for (int i = 0; i < g_app.all_games.count; i++) {
        if (strcmp(g_app.all_games.items[i].name, id) == 0) {
            return g_app.all_games.items[i].apptitle;
        }
    }
    return id;
}

static void nav_list(int count, int visible_rows) {
    if (count <= 0) { s_sel = 0; s_scroll = 0; return; }
    if (s_sel >= count) s_sel = count - 1;
    if (s_sel < 0) s_sel = 0;
    if (input_repeated(SCE_CTRL_UP)) {
        s_sel = (s_sel > 0) ? s_sel - 1 : count - 1;
        audio_play_click();
    }
    if (input_repeated(SCE_CTRL_DOWN)) {
        s_sel = (s_sel + 1) % count;
        audio_play_click();
    }
    if (s_sel < s_scroll) s_scroll = s_sel;
    if (s_sel >= s_scroll + visible_rows) s_scroll = s_sel - visible_rows + 1;
    if (s_scroll < 0) s_scroll = 0;
}

static void back_to(int parent_menu) {
    mskin_dd_close();
    audio_play_click();
    g_app.show_menu = parent_menu;
    menus_settings_reset(parent_menu);
}

static void exit_plugins_menu(void) {
    if (plugins_reboot_needed()) {
        sys_lock_home_button();
        input_msg_alert("Changes detected.\nPress OK to reboot your PS Vita now.");
        sys_reboot();
    }
    sys_unlock_home_button();
    back_to(19);
}

static int cmp_bak_desc(const void *a, const void *b) {
    const BakEntry *ba = (const BakEntry *)a;
    const BakEntry *bb = (const BakEntry *)b;
    return strcmp(bb->name, ba->name);
}

static void format_bak_label(const char *name, char *out, size_t max_len) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, sc = 0;
    if (sscanf(name, "%4d-%2d-%2d_%2d-%2d-%2d", &y, &mo, &d, &h, &mi, &sc) == 6) {
        snprintf(out, max_len, "%04d-%02d-%02d   %02d:%02d:%02d", y, mo, d, h, mi, sc);
    } else {
        snprintf(out, max_len, "%s", name);
    }
}

static int bak_refresh_list(void) {
    s_bak_count = 0;
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(MF_BACKUP_ROOT, &ents);
    for (int i = 0; i < n && s_bak_count < 63; i++) {
        if (!ents[i].is_dir) continue;
        if (strcmp(ents[i].name, ".") == 0 || strcmp(ents[i].name, "..") == 0 ||
            strcmp(ents[i].name, "WALLPAPER") == 0) continue;
        char cfg_p[384];
        snprintf(cfg_p, sizeof(cfg_p), "%s/%s/config.dat", MF_BACKUP_ROOT, ents[i].name);
        if (sys_does_file_exist(cfg_p)) {
            BakEntry *b = &s_bak_list[s_bak_count++];
            snprintf(b->name, sizeof(b->name), "%s", ents[i].name);
            snprintf(b->path, sizeof(b->path), "%s/%s", MF_BACKUP_ROOT, ents[i].name);
            format_bak_label(ents[i].name, b->label, sizeof(b->label));
            b->legacy = false;
        }
    }
    sys_free_dir_list(ents);
    if (s_bak_count > 1) qsort(s_bak_list, (size_t)s_bak_count, sizeof(BakEntry), cmp_bak_desc);

    char legacy_cfg[256];
    snprintf(legacy_cfg, sizeof(legacy_cfg), "%s/config.dat", MF_BACKUP_ROOT);
    if (sys_does_file_exist(legacy_cfg) && s_bak_count < 64) {
        BakEntry *b = &s_bak_list[s_bak_count++];
        snprintf(b->name, sizeof(b->name), "legacy");
        snprintf(b->path, sizeof(b->path), "%s", MF_BACKUP_ROOT);
        snprintf(b->label, sizeof(b->label), "Older backup");
        b->legacy = true;
    }
    if (s_bak_sel > s_bak_count) s_bak_sel = s_bak_count;
    return s_bak_count;
}

static int copy_dir_flat(const char *src_dir, const char *dst_dir) {
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(src_dir, &ents);
    if (n <= 0) { sys_free_dir_list(ents); return 0; }
    sys_create_dir_recursive(dst_dir);
    int copied = 0;
    for (int i = 0; i < n; i++) {
        if (ents[i].is_dir) continue;
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", src_dir, ents[i].name);
        snprintf(dp, sizeof(dp), "%s/%s", dst_dir, ents[i].name);
        if (sys_copy_file(sp, dp)) copied++;
    }
    sys_free_dir_list(ents);
    return copied;
}

static int bak_create_timestamped(void) {
    config_save();
    sys_create_dir_recursive(MF_BACKUP_ROOT);
    int yr = 0, mo = 0, dy = 0, hr = 0, mi = 0, sc = 0;
    sys_get_datetime(&yr, &mo, &dy, &hr, &mi, &sc);
    char base[64];
    snprintf(base, sizeof(base), "%04d-%02d-%02d_%02d-%02d-%02d", yr, mo, dy, hr, mi, sc);
    char dst[256];
    snprintf(dst, sizeof(dst), "%s/%s", MF_BACKUP_ROOT, base);
    int k = 1;
    while (sys_does_dir_exist(dst)) {
        k++;
        snprintf(dst, sizeof(dst), "%s/%s_%d", MF_BACKUP_ROOT, base, k);
    }
    sys_create_dir_recursive(dst);

    static const char *files[] = {
        "config.dat", "username.dat", "defaultapps.dat", "compat.dat",
        "favorites.dat", "overrides.dat", "hidden_categories.lua",
        "hidden_collections.lua", "rom_directories.lua",
        "Emulator cores global.lua", "Emulator cores override.lua"
    };
    int count = 0;
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", MF_DATA_DIR, files[i]);
        snprintf(dp, sizeof(dp), "%s/%s", dst, files[i]);
        if (sys_does_file_exist(sp) && sys_copy_file(sp, dp)) count++;
    }
    char wdst[300];
    snprintf(wdst, sizeof(wdst), "%s/WALLPAPER", dst);
    count += copy_dir_flat(MF_WALLPAPER_DIR, wdst);
    return count;
}

static bool bak_restore_entry(const BakEntry *b) {
    if (!b) return false;
    char cfg_p[384];
    snprintf(cfg_p, sizeof(cfg_p), "%s/config.dat", b->path);
    if (!sys_does_file_exist(cfg_p)) return false;
    sys_create_dir_recursive(MF_DATA_DIR);

    static const char *files[] = {
        "config.dat", "username.dat", "defaultapps.dat", "compat.dat",
        "favorites.dat", "overrides.dat", "hidden_categories.lua",
        "hidden_collections.lua", "rom_directories.lua",
        "Emulator cores global.lua", "Emulator cores override.lua"
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", b->path, files[i]);
        snprintf(dp, sizeof(dp), "%s/%s", MF_DATA_DIR, files[i]);
        if (sys_does_file_exist(sp)) sys_copy_file(sp, dp);
    }
    char wsrc[300];
    snprintf(wsrc, sizeof(wsrc), "%s/WALLPAPER", b->path);
    if (sys_does_dir_exist(wsrc)) copy_dir_flat(wsrc, MF_WALLPAPER_DIR);
    return true;
}

static void bak_delete_entry(const BakEntry *b) {
    if (!b) return;
    if (b->legacy) {
        static const char *files[] = {
            "config.dat", "username.dat", "defaultapps.dat", "compat.dat",
            "favorites.dat", "overrides.dat", "hidden_categories.lua",
            "hidden_collections.lua", "rom_directories.lua",
            "Emulator cores global.lua", "Emulator cores override.lua"
        };
        for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
            char fp[512];
            snprintf(fp, sizeof(fp), "%s/%s", MF_BACKUP_ROOT, files[i]);
            if (sys_does_file_exist(fp)) sys_delete_file(fp);
        }
        char wdir[300];
        snprintf(wdir, sizeof(wdir), "%s/WALLPAPER", MF_BACKUP_ROOT);
        sys_delete_dir_recursive(wdir);
    } else {
        sys_delete_dir_recursive(b->path);
    }
}

static int s_lang_ids[MF_LANG_COUNT];
static int s_lang_cnt = 0;

static void dd_set_language(int sel, void *u) {
    (void)u;
    int pos = sel - 1;
    if (pos >= 0 && pos < s_lang_cnt) {
        int lid = s_lang_ids[pos];
        g_app.cfg.setLanguage = lid;
        lang_load(lid);
    }
}

static int s_startcat_opts[120];
static int s_startcat_cnt = 0;

static void dd_set_startup_cat(int sel, void *u) {
    (void)u;
    if (sel >= 1 && sel <= s_startcat_cnt) {
        g_app.cfg.startCategory = s_startcat_opts[sel - 1];
    }
}

static void open_startup_cat_dropdown(int menu_id, int row_idx) {
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    s_startcat_cnt = 0;
    int cur = 1;

    for (int c = 0; c <= 49 && s_startcat_cnt < MSKIN_DD_MAX_OPTS; c++) {
        if (c == 49 || c == 50 || !config_is_category_visible(c)) continue;
        GameList *gl = cache_get_raw_category_list(c);
        if (c == 0 || (gl && gl->count > 0)) {
            int idx = s_startcat_cnt++;
            s_startcat_opts[idx] = c;
            memset(&opts[idx], 0, sizeof(MskinDdOpt));
            snprintf(opts[idx].label, sizeof(opts[idx].label), "%s", cat_get_label(c));
            if (c == g_app.cfg.startCategory) cur = idx + 1;
        }
    }
    for (int ci = 0; ci < g_app.collection_count && s_startcat_cnt < MSKIN_DD_MAX_OPTS; ci++) {
        if (config_is_collection_visible(ci)) {
            int idx = s_startcat_cnt++;
            int sc = 51 + ci;
            s_startcat_opts[idx] = sc;
            memset(&opts[idx], 0, sizeof(MskinDdOpt));
            snprintf(opts[idx].label, sizeof(opts[idx].label), "%s", cat_get_label(sc));
            if (sc == g_app.cfg.startCategory) cur = idx + 1;
        }
    }
    mskin_dd_open(menu_id, row_idx, opts, s_startcat_cnt, cur, false, false, dd_set_startup_cat, NULL, NULL);
}

static void dd_set_view_style(int sel, void *u) {
    (void)u;
    int v = sel - 1;

    if (v == VIEW_CARTRIDGE) {
        input_msg_alert("Cartridge theme: feature coming soon.");
        return;
    }
    if (v >= 0 && v < MF_VIEW_COUNT && v != g_app.cfg.ps5ViewStyle) {
        g_app.cfg.ps5ViewStyle = v;
        config_save();

        g_app.show_menu = 0;
        menus_settings_reset(0);
        async_tex_bump_generation();
        ui_views_reset_for_style_change();
        ui_boot_preload();
    }
}

static void dd_set_theme_color(int sel, void *u) {
    (void)u;
    int v = sel - 1;
    int st = g_app.cfg.ps5ViewStyle;
    if (st == VIEW_DECKISH) g_app.cfg.deckThemeColor = v;
    else if (st == VIEW_XISH) g_app.cfg.xishThemeColor = v;
    else if (st == VIEW_NSWISH || st == VIEW_CARTRIDGE) g_app.cfg.nswThemeColor = v;
    else g_app.cfg.themeColor = v;
}

static void dd_set_wallpaper(int sel, void *u) {
    (void)u;
    int st = g_app.cfg.ps5ViewStyle;
    g_app.cfg.viewWall[st] = sel - 1;
    if (g_app.cfg.viewWall[st] > 0) g_app.cfg.viewBgMode[st] = 1;
    ui_apply_view_wallpaper();
}

static void dd_set_panel_color(int sel, void *u) {
    (void)u;
    config_set_active_view_panel_color(sel - 1);
}

static void dd_set_hl_color(int sel, void *u) {
    (void)u;
    config_set_active_view_highlight_color(sel - 1);
}

static void dd_set_cover_shape(int sel, void *u) {
    (void)u;
    g_app.cfg.viewCoverShape[g_app.cfg.ps5ViewStyle] = sel - 1;
}

static void dd_set_cover_edge(int sel, void *u) {
    (void)u;
    g_app.cfg.viewCoverEdge[g_app.cfg.ps5ViewStyle] = sel - 1;
}

static const int s_adr_vals[6] = { 1, 2, 3, 4, 0, 5 };

static void dd_set_adr_roms(int sel, void *u) {
    (void)u;
    if (sel >= 1 && sel <= 6) {
        g_app.cfg.Adrenaline_roms = s_adr_vals[sel - 1];
    }
}

static void dd_set_adr_psbtn(int sel, void *u) {
    (void)u;
    g_app.cfg.setAdrPSButton = (sel - 1) % 3;
}

static void dd_toggle_def_store(const MskinDdOpt *opts, int count, void *u) {
    (void)u;
    int sc = 0;
    for (int i = 0; i < count && i < s_app_count && sc < 8; i++) {
        if (opts[i].checked && s_def_apps[i]) {
            snprintf(g_app.cfg.def_store[sc++], 32, "%s", s_def_apps[i]->name);
        }
    }
    g_app.cfg.def_store_count = sc;
    config_save_default_apps();
}

static void dd_set_dl_mode(int sel, void *u) {
    (void)u;
    if (sel >= 1 && sel <= 4) {
        s_dl_mode = sel - 1;
        ui_download_all_missing_artwork(s_dl_mode);
    }
}

static void dd_sgdb_key_action(int sel, void *u) {
    (void)u;
    char key[128] = "";
    sgdb_get_api_key(key, sizeof(key));
    if (sel == 1) {
        cam_scan_sgdb_api_key(key, sizeof(key));
    } else if (sel == 2) {
        if (input_ime_run("SteamGridDB API Key", key, key, sizeof(key))) {
            sgdb_set_api_key(key);
            input_msg_alert(sgdb_has_api_key() ? lang_get(LK_API_key_saved) : lang_get(LK_API_key_cleared));
        }
    } else if (sel == 3) {
        sgdb_set_api_key("");
        input_msg_alert(lang_get(LK_API_key_cleared));
    }
}

static void dd_set_rom_sys(int sel, void *u) {
    (void)u;
    if (sel >= 1 && sel <= s_rom_cnt) s_rom_sys_idx = sel - 1;
}

static void dd_set_core_plat(int sel, void *u) {
    (void)u;
    if (sel >= 1 && sel <= s_core_plat_count) s_core_plat_idx = sel - 1;
}

static void dd_set_global_core(int sel, void *u) {
    (void)u;
    if (s_core_plat_count <= 0) return;
    const char *sys_id = cores_get_system_id_for_apptype(s_core_platforms[s_core_plat_idx]);
    if (!sys_id) return;
    const char *avail[16];
    int acnt = cores_get_available(sys_id, avail, 16);
    if (sel >= 1 && sel <= acnt) cores_set_global_core(sys_id, avail[sel - 1]);
}

static void dd_toggle_def_files(const MskinDdOpt *opts, int count, void *u) {
    (void)u;
    int fc = 0;
    for (int i = 0; i < count && i < s_app_count && fc < 8; i++) {
        if (opts[i].checked && s_def_apps[i]) {
            snprintf(g_app.cfg.def_files[fc++], 32, "%s", s_def_apps[i]->name);
        }
    }
    g_app.cfg.def_files_count = fc;
    config_save_default_apps();
}

static void dd_toggle_def_media(const MskinDdOpt *opts, int count, void *u) {
    (void)u;
    int mc = 0;
    for (int i = 0; i < count && i < s_app_count && mc < 8; i++) {
        if (opts[i].checked && s_def_apps[i]) {
            snprintf(g_app.cfg.def_media[mc++], 32, "%s", s_def_apps[i]->name);
        }
    }
    g_app.cfg.def_media_count = mc;
    config_save_default_apps();
}

static void open_theme_style_dd(int row_idx) {
    MskinDdOpt opts[5];
    for (int i = 0; i < 5; i++) {
        memset(&opts[i], 0, sizeof(MskinDdOpt));
        snprintf(opts[i].label, sizeof(opts[i].label), "%s", view_style_name(i));
        int tc = (i == VIEW_DECKISH) ? g_app.cfg.deckThemeColor
               : (i == VIEW_XISH) ? g_app.cfg.xishThemeColor
               : ((i == VIEW_NSWISH || i == VIEW_CARTRIDGE) ? g_app.cfg.nswThemeColor : g_app.cfg.themeColor);
        if (tc < 0 || tc >= MF_COLOR_WHEEL_COUNT) tc = 3;
        opts[i].has_rgb = true;
        opts[i].rgb[0] = COLOR_WHEEL_RGB[tc][0];
        opts[i].rgb[1] = COLOR_WHEEL_RGB[tc][1];
        opts[i].rgb[2] = COLOR_WHEEL_RGB[tc][2];
    }
    mskin_dd_open(4, row_idx, opts, 5, g_app.cfg.ps5ViewStyle + 1, false, false, dd_set_view_style, NULL, NULL);
}

static void open_theme_color_dd(int row_idx) {
    MskinDdOpt opts[MF_COLOR_WHEEL_COUNT];
    for (int i = 0; i < MF_COLOR_WHEEL_COUNT; i++) {
        memset(&opts[i], 0, sizeof(MskinDdOpt));
        snprintf(opts[i].label, sizeof(opts[i].label), "%s", COLOR_WHEEL_NAMES[i]);
        opts[i].has_rgb = true;
        opts[i].rgb[0] = COLOR_WHEEL_RGB[i][0];
        opts[i].rgb[1] = COLOR_WHEEL_RGB[i][1];
        opts[i].rgb[2] = COLOR_WHEEL_RGB[i][2];
    }
    mskin_dd_open(4, row_idx, opts, MF_COLOR_WHEEL_COUNT, config_active_view_theme_color() + 1,
                  false, false, dd_set_theme_color, NULL, NULL);
}

static void open_panel_color_dd(int row_idx) {
    MskinDdOpt opts[MF_COLOR_WHEEL_COUNT + 1];
    for (int i = 0; i <= MF_COLOR_WHEEL_COUNT; i++) {
        memset(&opts[i], 0, sizeof(MskinDdOpt));
        snprintf(opts[i].label, sizeof(opts[i].label), "%s", panel_color_name(i));
        opts[i].has_rgb = true;
        if (i == 0) {
            opts[i].rgb[0] = 8; opts[i].rgb[1] = 8; opts[i].rgb[2] = 12;
        } else {
            opts[i].rgb[0] = COLOR_WHEEL_RGB[i - 1][0];
            opts[i].rgb[1] = COLOR_WHEEL_RGB[i - 1][1];
            opts[i].rgb[2] = COLOR_WHEEL_RGB[i - 1][2];
        }
    }
    mskin_dd_open(4, row_idx, opts, MF_COLOR_WHEEL_COUNT + 1, config_active_view_panel_color() + 1,
                  false, false, dd_set_panel_color, NULL, NULL);
}

static void open_hl_color_dd(int row_idx) {
    MskinDdOpt opts[MF_COLOR_WHEEL_COUNT + 1];
    for (int i = 0; i <= MF_COLOR_WHEEL_COUNT; i++) {
        memset(&opts[i], 0, sizeof(MskinDdOpt));
        snprintf(opts[i].label, sizeof(opts[i].label), "%s", ui_hl_label(i));
        opts[i].has_rgb = true;
        if (i == 0) {
            opts[i].rgb[0] = 255; opts[i].rgb[1] = 255; opts[i].rgb[2] = 255;
        } else {
            opts[i].rgb[0] = COLOR_WHEEL_RGB[i - 1][0];
            opts[i].rgb[1] = COLOR_WHEEL_RGB[i - 1][1];
            opts[i].rgb[2] = COLOR_WHEEL_RGB[i - 1][2];
        }
    }
    mskin_dd_open(4, row_idx, opts, MF_COLOR_WHEEL_COUNT + 1, config_active_view_highlight_color() + 1,
                  false, false, dd_set_hl_color, NULL, NULL);
}

static void open_wallpaper_dd(int row_idx) {
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    int cnt = 0;
    memset(&opts[cnt], 0, sizeof(MskinDdOpt));
    snprintf(opts[cnt].label, sizeof(opts[cnt].label), "%s", lang_get(LK_Off));
    cnt++;
    for (int i = 0; i < g_app.wallpaper_count && cnt < MSKIN_DD_MAX_OPTS; i++) {
        memset(&opts[cnt], 0, sizeof(MskinDdOpt));
        snprintf(opts[cnt].label, sizeof(opts[cnt].label), "%s", g_app.wallpapers[i].display_name);
        cnt++;
    }
    int cur = g_app.cfg.viewWall[g_app.cfg.ps5ViewStyle] + 1;
    if (cur < 1 || cur > cnt) cur = 1;
    mskin_dd_open(4, row_idx, opts, cnt, cur, false, false, dd_set_wallpaper, NULL, NULL);
}

static void open_language_dd(int menu_id, int row_idx) {
    MskinDdOpt opts[MF_LANG_COUNT];
    s_lang_cnt = 0;
    int cur = 1;
    for (int i = 0; i < MF_LANG_COUNT; i++) {
        if (!lang_is_available(i)) continue;
        memset(&opts[s_lang_cnt], 0, sizeof(MskinDdOpt));
        snprintf(opts[s_lang_cnt].label, sizeof(opts[s_lang_cnt].label), "%s", lang_get_display_name(i));
        s_lang_ids[s_lang_cnt] = i;
        if (i == g_app.cfg.setLanguage) cur = s_lang_cnt + 1;
        s_lang_cnt++;
    }
    mskin_dd_open(menu_id, row_idx, opts, s_lang_cnt, cur,
                  false, false, dd_set_language, NULL, NULL);
}

static bool page_has_back_row(int m) {
    return !(mskin_is_sidebar_style() && mskin_side_row_for_menu(m) >= 0);
}

void menu_draw_frame(const char *title, const char *left_hint, const char *right_hint) {
    mskin_begin_page(g_app.show_menu, title, s_sel, 0, s_menu2_last, false);
    if (left_hint && left_hint[0]) mskin_add_footer(g_ui_assets.btn_x, left_hint);
    if (right_hint && right_hint[0]) mskin_add_footer(g_ui_assets.btn_o, right_hint);
}

void menu_draw_list_row(int row_idx, const char *label, const char *value, bool selected) {
    mskin_draw_row(row_idx, 92.0f + (float)row_idx * 47.0f, label, value, selected, NULL, false);
}

void menus_settings_reset(int menu_id) {
    mskin_dd_close();
    mskin_reset_scroll();
    s_scroll = 0;
    s_reset_armed = false;
    s_data_confirm = false;
    s_data_msg[0] = '\0';
    s_plugin_msg[0] = '\0';

    if (menu_id == 0) {
        s_prev_menu_id = 0;
        s_menu2_off = 0;
        return;
    }

    if (menu_id == 2) {
        if (s_prev_menu_id == 0) {
            s_sel = 0;
            s_menu2_last = 0;
            s_menu2_off = 0;
        } else {
            s_sel = s_menu2_last;
            if (s_sel < 0 || s_sel >= 8) s_sel = 0;
        }
    } else if (mskin_side_row_for_menu(menu_id) >= 0) {
        s_sel = mskin_entry_row();
    } else {
        s_sel = 0;
    }
    s_prev_menu_id = menu_id;

    if (menu_id == 8) {
        build_rom_sys_list();
    } else if (menu_id == 11) {
        refresh_browser_dir();
    } else if (menu_id == 28) {
        s_core_plat_count = cores_get_platform_list(s_core_platforms, 40);
        s_core_plat_idx = 0;
    } else if (menu_id == 31) {
        build_installed_apps_list();
    } else if (menu_id == 32) {
        s_plugin_sel = 0;
        if (s_prev_menu_id != 35) {
            for (int i = 0; i < 3; i++) s_init_enabled[i] = plugin_is_enabled((MfPluginId)i);
        }
        sys_unlock_home_button();
    } else if (menu_id == 34) {
        bak_refresh_list();
        s_bak_sel = (s_bak_count > 0) ? 1 : 0;
        s_bak_top = 0;
        s_bak_confirm_kind = 0;
        s_bak_confirm_idx = 0;
    }
}

static void execute_menu2_item(int idx) {
    s_menu2_last = idx;
    audio_play_click();
    switch (idx) {
        case 0: g_app.show_menu = 4;  menus_settings_reset(4);  break;
        case 1: g_app.show_menu = 3;  menus_settings_reset(3);  break;
        case 2: g_app.show_menu = 5;  menus_settings_reset(5);  break;
        case 3: g_app.show_menu = 12; menus_settings_reset(12); break;
        case 4: g_app.show_menu = 6;  menus_settings_reset(6);  break;
        case 5: g_app.show_menu = 19; menus_settings_reset(19); break;
        case 6: launcher_launch_default_app("NPXS10015");       break;
        case 7: g_app.show_menu = 7;  menus_settings_reset(7);  break;
    }
}

static bool handle_sidebar_and_touch(int m) {
    const InputState *in = input_get();
    bool side_style = mskin_is_sidebar_style();

    if (side_style) {
        if (m == 2 && input_pressed(SCE_CTRL_RIGHT)) {
            int sub = mskin_menu_for_side_row(s_sel);
            if (sub > 0) {
                s_menu2_last = s_sel;
                audio_play_click();
                g_app.show_menu = sub;
                menus_settings_reset(sub);
                return true;
            }
        } else if (mskin_side_row_for_menu(m) >= 0 && input_pressed(SCE_CTRL_LEFT)) {
            int row = mskin_side_row_for_menu(m);
            s_menu2_last = row;
            audio_play_click();
            g_app.show_menu = 2;
            menus_settings_reset(2);
            return true;
        }
    }

    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        int shit = mskin_check_side_hit(in->touch_x, in->touch_y);
        if (shit >= 0) {
            if (m == 2) {
                s_sel = shit;
                s_menu2_last = shit;
                execute_menu2_item(shit);
                return true;
            } else {
                int sub = mskin_menu_for_side_row(shit);
                s_menu2_last = shit;
                if (sub > 0) {
                    audio_play_click();
                    g_app.show_menu = sub;
                    menus_settings_reset(sub);
                } else {
                    g_app.show_menu = 2;
                    menus_settings_reset(2);
                    execute_menu2_item(shit);
                }
                return true;
            }
        }
    }
    return false;
}

void menus_settings_update(void) {
    int m = g_app.show_menu;
    if (mskin_bgimp_active()) return;
    if (mskin_dd_update()) return;
    if (handle_sidebar_and_touch(m)) return;

    const InputState *in = input_get();
    int touched_row = -1;
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        touched_row = mskin_check_row_hit(in->touch_x, in->touch_y);
    }

    if (m == 2) {
        nav_list(8, 8);
        s_menu2_last = s_sel;
        if (input_cancel_pressed()) { back_to(0); return; }
        if (input_pressed(SCE_CTRL_TRIANGLE)) {
            audio_play_click();
            s_menu2_last = 7;
            g_app.show_menu = 7;
            menus_settings_reset(7);
            return;
        }
        if (input_accept_pressed()) {
            execute_menu2_item(s_sel);
            config_save();
            return;
        }
        if (touched_row >= 0 && touched_row < 8) {
            s_sel = touched_row;
            execute_menu2_item(s_sel);
            config_save();
        }
    } else if (m == 3) {

        int o = page_has_back_row(3) ? 1 : 0;
        int cnt = o + 7;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (o && s_sel == 0) { config_save(); back_to(2); return; }
            int item = s_sel - o;
            switch (item) {
                case 0:
                    config_save();
                    g_app.need_rescan = true;
                    back_to(0);
                    return;
                case 1: open_startup_cat_dropdown(3, s_sel); break;
                case 2: g_app.show_menu = 29; menus_settings_reset(29); break;
                case 3: g_app.show_menu = 24; menus_game_reset(24);     break;
                case 4: g_app.show_menu = 30; menus_settings_reset(30); break;
                case 5:
                    g_app.cfg.showHidden = 1 - g_app.cfg.showHidden;
                    cache_rebuild_active_list();
                    config_save();
                    break;
                case 6:
                    g_app.cfg.showMissingCovers = 1 - g_app.cfg.showMissingCovers;
                    cache_rebuild_active_list();
                    config_save();
                    break;
            }
        }
    } else if (m == 4) {

        int st = g_app.cfg.ps5ViewStyle;
        int o = page_has_back_row(4) ? 1 : 0;
        bool has_edges = (st != VIEW_PSISH);
        int reset_item = has_edges ? 8 : 7;
        int cnt = o + reset_item + 1;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (s_sel - o != reset_item) s_reset_armed = false;

        if (input_cancel_pressed()) { config_save(); back_to(2); return; }

        bool act = input_accept_pressed() || (touched_row >= 0);
        if (act) {
            if (o && s_sel == 0) { config_save(); back_to(2); return; }
            int item = s_sel - o;
            switch (item) {
                case 0: open_theme_style_dd(s_sel); break;
                case 1:
                    g_app.cfg.viewBgMode[st] = 1 - g_app.cfg.viewBgMode[st];
                    break;
                case 2: open_wallpaper_dd(s_sel); break;
                case 3: open_theme_color_dd(s_sel); break;
                case 4: open_panel_color_dd(s_sel); break;
                case 5: open_hl_color_dd(s_sel); break;
                case 6:
                    if (st != VIEW_CARTRIDGE) {
                        MskinDdOpt opts[3];
                        memset(opts, 0, sizeof(opts));
                        snprintf(opts[0].label, 96, "Default");
                        snprintf(opts[1].label, 96, "Rectangle");
                        snprintf(opts[2].label, 96, "Square");
                        mskin_dd_open(4, s_sel, opts, 3, g_app.cfg.viewCoverShape[st] + 1, false, false, dd_set_cover_shape, NULL, NULL);
                    }
                    break;
                case 7:
                    if (has_edges && st != VIEW_CARTRIDGE) {
                        MskinDdOpt opts[3];
                        memset(opts, 0, sizeof(opts));
                        snprintf(opts[0].label, 96, "Sharp");
                        snprintf(opts[1].label, 96, "Rounded 1");
                        snprintf(opts[2].label, 96, "Rounded 2");
                        mskin_dd_open(4, s_sel, opts, 3, g_app.cfg.viewCoverEdge[st] + 1, false, false, dd_set_cover_edge, NULL, NULL);
                    }
                    break;
            }
            if (item == reset_item) {
                if (!s_reset_armed) {
                    s_reset_armed = true;
                } else {
                    s_reset_armed = false;
                    config_reset_theme();
                    ui_views_reset_for_style_change();
                    ui_apply_view_wallpaper();
                }
            }
            config_save();
            audio_play_click();
        }
    } else if (m == 5) {

        int o = page_has_back_row(5) ? 1 : 0;
        int cnt = o + 5;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (o && s_sel == 0) { back_to(2); return; }
            int item = s_sel - o;
            switch (item) {
                case 0: {
                    MskinDdOpt opts[4];
                    memset(opts, 0, sizeof(opts));
                    snprintf(opts[0].label, 96, "%s", lang_get(LK_All));
                    snprintf(opts[1].label, 96, "%s", lang_get(LK_Covers));
                    snprintf(opts[2].label, 96, "%s", lang_get(LK_Backgrounds));
                    snprintf(opts[3].label, 96, "Logos");
                    mskin_dd_open(5, s_sel, opts, 4, s_dl_mode + 1, false, false, dd_set_dl_mode, NULL, NULL);
                    break;
                }
                case 1: {
                    MskinDdOpt opts[3];
                    memset(opts, 0, sizeof(opts));
                    snprintf(opts[0].label, 96, "%s", lang_get(LK_Scan_with_Camera));
                    snprintf(opts[1].label, 96, "%s", lang_get(LK_Enter_Manually));
                    int nopts = 2;
                    if (sgdb_has_api_key()) {
                        snprintf(opts[2].label, 96, "%s", lang_get(LK_Clear_Key));
                        nopts = 3;
                    }
                    mskin_dd_open(5, s_sel, opts, nopts, 1, false, false, dd_sgdb_key_action, NULL, NULL);
                    break;
                }
                case 2: g_app.cfg.setCRCScan = 1 - g_app.cfg.setCRCScan; break;
                case 3: g_app.cfg.setPSPExtractBG = 1 - g_app.cfg.setPSPExtractBG; break;
                case 4:
                    if (input_msg_confirm(lang_get(LK_Flush_art_cache_q))) {
                        ui_purge_all_artwork();
                        back_to(0);
                        return;
                    }
                    break;
            }
            config_save();
        }
    } else if (m == 6) {

        if (s_vpk_install_busy) {
            int st = launcher_install_adrenaline_vpk_poll();
            if (st == 1) return;
            s_vpk_install_busy = false;
            if (st == 2) input_msg_alert(lang_get(LK_RETROLNCR_Installed));
            else input_msg_alert("Failed to install RetroFlow Adrenaline Launcher.");
            return;
        }
        int o = page_has_back_row(6) ? 1 : 0;
        int cnt = o + 8;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        bool act = input_accept_pressed() || (touched_row >= 0);
        if (act) {
            if (o && s_sel == 0) { back_to(2); return; }
            int item = s_sel - o;
            switch (item) {
                case 0: g_app.show_menu = 8; menus_settings_reset(8); return;
                case 1: g_app.cfg.startupScan = 1 - g_app.cfg.startupScan; break;
                case 2: {
                    static const char *names[6] = { "ux0:/pspemu", "ur0:/pspemu", "imc0:/pspemu", "xmc0:/pspemu", "uma0:/pspemu", NULL };
                    MskinDdOpt opts[6];
                    int cur = 1;
                    for (int i = 0; i < 6; i++) {
                        memset(&opts[i], 0, sizeof(MskinDdOpt));
                        const char *nm = names[i] ? names[i] : lang_get(LK_All);
                        snprintf(opts[i].label, sizeof(opts[i].label), "%s", nm);
                        if (s_adr_vals[i] == g_app.cfg.Adrenaline_roms) cur = i + 1;
                    }
                    mskin_dd_open(6, s_sel, opts, 6, cur, false, false, dd_set_adr_roms, NULL, NULL);
                    break;
                }
                case 3: g_app.show_menu = 28; menus_settings_reset(28); return;
                case 4: g_app.cfg.setShowCores = 1 - g_app.cfg.setShowCores; break;
                case 5: {
                    MskinDdOpt opts[3];
                    memset(opts, 0, sizeof(opts));
                    snprintf(opts[0].label, 96, "%s", lang_get(LK_Menu));
                    snprintf(opts[1].label, 96, "%s", lang_get(LK_LiveArea));
                    snprintf(opts[2].label, 96, "%s", lang_get(LK_Standard));
                    mskin_dd_open(6, s_sel, opts, 3, g_app.cfg.setAdrPSButton + 1, false, false, dd_set_adr_psbtn, NULL, NULL);
                    break;
                }
                case 6:
                    audio_play_click();
                    if (launcher_install_adrenaline_vpk_begin()) {
                        s_vpk_install_busy = true;
                    } else {
                        input_msg_alert("Failed to install RetroFlow Adrenaline Launcher.");
                    }
                    return;
                case 7:
                    config_save();
                    g_app.need_rescan = true;
                    back_to(0);
                    return;
            }
            config_save();
            audio_play_click();
        }
    } else if (m == 7) {

        int o = page_has_back_row(7) ? 1 : 0;
        int cnt = o + 7;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(2); return; }
        if (input_pressed(SCE_CTRL_SELECT)) { s_show_timer = !s_show_timer; }
        if (input_accept_pressed() || touched_row >= 0) {
            if (o && s_sel == 0) { back_to(2); return; }
            int gidx = (s_sel - o) + 1;
            int gm = (gidx <= 6) ? (12 + gidx) : 61;
            audio_play_click();
            g_app.show_menu = gm;
            menus_settings_reset(gm);
        }
    } else if (m == 8) {

        nav_list(4, 8);
        if (touched_row >= 0 && touched_row < 4) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(6); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { back_to(6); return; }
            if (s_sel == 1 && s_rom_cnt > 0) {
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                int cnt = (s_rom_cnt < MSKIN_DD_MAX_OPTS) ? s_rom_cnt : MSKIN_DD_MAX_OPTS;
                for (int i = 0; i < cnt; i++) {
                    memset(&opts[i], 0, sizeof(MskinDdOpt));
                    snprintf(opts[i].label, sizeof(opts[i].label), "%s", cat_get_label(apptype_to_showcat(s_rom_types[i])));
                }
                mskin_dd_open(8, 1, opts, cnt, s_rom_sys_idx + 1, false, false, dd_set_rom_sys, NULL, NULL);
                return;
            }
            if (s_sel == 2) {
                g_app.show_menu = 9;
                menus_settings_reset(9);
                return;
            }
            if (s_sel == 3) {
                sys_save_rom_dirs();
                g_app.need_rescan = true;
                back_to(0);
                return;
            }
        }
    } else if (m == 9) {

        static const char *parts[5] = { "ux0:", "uma0:", "imc0:", "xmc0:", "grw0:" };
        nav_list(6, 8);
        if (touched_row >= 0 && touched_row < 6) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(8); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { back_to(8); return; }
            snprintf(s_browser_path, sizeof(s_browser_path), "%s/", parts[s_sel - 1]);
            if (sys_does_dir_exist(s_browser_path)) {
                g_app.show_menu = 11;
                menus_settings_reset(11);
            } else {
                snprintf(s_not_found_msg, sizeof(s_not_found_msg), "%s", parts[s_sel - 1]);
                g_app.show_menu = 10;
                menus_settings_reset(10);
            }
        }
    } else if (m == 10) {
        if (input_cancel_pressed() || input_accept_pressed()) back_to(9);
    } else if (m == 11) {

        int dir_cnt = 0;
        for (int i = 0; i < s_browser_count; i++) if (s_browser_ents[i].is_dir) dir_cnt++;
        nav_list(dir_cnt + 2, 8);
        if (touched_row >= 0 && touched_row < dir_cnt + 2) s_sel = touched_row;
        if (input_cancel_pressed()) {
            char *slash = strrchr(s_browser_path, '/');
            char *colon = strchr(s_browser_path, ':');
            if (slash && colon && slash > colon + 1) {
                *slash = '\0';
                refresh_browser_dir();
                s_sel = s_scroll = 0;
            } else {
                back_to(9);
            }
            return;
        }
        if (input_pressed(SCE_CTRL_TRIANGLE)) { back_to(8); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) {
                if (s_rom_sys_idx >= 0 && s_rom_sys_idx < s_rom_cnt) {
                    const SystemDef *sd = sys_def_by_apptype(s_rom_types[s_rom_sys_idx]);
                    if (sd && sd->rom_dir_key) {
                        sys_set_rom_dir(sd->rom_dir_key, s_browser_path);
                        sys_save_rom_dirs();
                        g_app.need_rescan = true;
                    }
                }
                back_to(8);
            } else if (s_sel == 1) {
                char *slash = strrchr(s_browser_path, '/');
                char *colon = strchr(s_browser_path, ':');
                if (slash && colon && slash > colon + 1) {
                    *slash = '\0';
                    refresh_browser_dir();
                    s_sel = s_scroll = 0;
                } else {
                    back_to(9);
                }
            } else {
                int di = 0;
                for (int i = 0; i < s_browser_count; i++) {
                    if (!s_browser_ents[i].is_dir) continue;
                    if (di + 2 == s_sel) {
                        size_t len = strlen(s_browser_path);
                        char next[512];
                        if (len > 0 && s_browser_path[len - 1] == '/')
                            snprintf(next, sizeof(next), "%s%s", s_browser_path, s_browser_ents[i].name);
                        else
                            snprintf(next, sizeof(next), "%s/%s", s_browser_path, s_browser_ents[i].name);
                        snprintf(s_browser_path, sizeof(s_browser_path), "%s", next);
                        refresh_browser_dir();
                        s_sel = s_scroll = 0;
                        break;
                    }
                    di++;
                }
            }
        }
    } else if (m == 12) {

        int o = page_has_back_row(12) ? 1 : 0;
        bool mus = (g_app.cfg.setMusic != 0);
        int cnt = o + (mus ? 4 : 3);
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            if (o && s_sel == 0) { back_to(2); return; }
            int item = s_sel - o;
            if (item == 0) {
                g_app.cfg.setMusic = 1 - g_app.cfg.setMusic;
                ui_music_scan_and_start();
            } else if (mus && item == 1) {
                ui_music_scan_and_start();
            } else if (item == (mus ? 2 : 1)) {
                g_app.cfg.setMusicShuffle = 1 - g_app.cfg.setMusicShuffle;
            } else if (item == (mus ? 3 : 2)) {
                g_app.cfg.setSounds = 1 - g_app.cfg.setSounds;
                audio_set_sfx_enabled(g_app.cfg.setSounds != 0);
            }
            config_save();
            audio_play_click();
        }
    } else if ((m >= 13 && m <= 18) || m == 61) {
        if (input_cancel_pressed() || input_accept_pressed() || touched_row >= 0) back_to(7);
    } else if (m == 19) {

        int o = page_has_back_row(19) ? 1 : 0;
        int cnt = o + 7;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        bool act = input_accept_pressed() || (touched_row >= 0);
        if (act) {
            if (o && s_sel == 0) { back_to(2); return; }
            int item = s_sel - o;
            switch (item) {
                case 0:
                    open_language_dd(19, s_sel);
                    break;
                case 1:
                    g_app.cfg.setTime = 1 - g_app.cfg.setTime;
                    break;
                case 2:
                    g_app.cfg.setSwap_X_O_buttons = 1 - g_app.cfg.setSwap_X_O_buttons;
                    ui_common_refresh_button_icons();
                    break;
                case 3: {
                    char un[32]; snprintf(un, sizeof(un), "%s", g_app.cfg.username);
                    if (input_ime_run("Username", un, un, 17) && un[0]) {
                        snprintf(g_app.cfg.username, sizeof(g_app.cfg.username), "%s", un);
                        config_save_username();
                    }
                    break;
                }
                case 4:
                    g_app.show_menu = 31; menus_settings_reset(31); return;
                case 5:
                    g_app.show_menu = 32; menus_settings_reset(32); return;
                case 6:
                    g_app.show_menu = 33; menus_settings_reset(33); return;
            }
            config_save();
            audio_play_click();
        }
    } else if (m == 28) {

        const char *sys_id = (s_core_plat_count > 0) ? cores_get_system_id_for_apptype(s_core_platforms[s_core_plat_idx]) : NULL;
        const char *avail[16];
        int acnt = sys_id ? cores_get_available(sys_id, avail, 16) : 0;
        nav_list(6, 8);
        if (touched_row >= 0 && touched_row < 6) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(6); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            switch (s_sel) {
                case 0: back_to(6); return;
                case 1:
                    if (s_core_plat_count > 0) {
                        MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                        int cnt = (s_core_plat_count < MSKIN_DD_MAX_OPTS) ? s_core_plat_count : MSKIN_DD_MAX_OPTS;
                        for (int i = 0; i < cnt; i++) {
                            memset(&opts[i], 0, sizeof(MskinDdOpt));
                            snprintf(opts[i].label, sizeof(opts[i].label), "%s", cat_get_label(apptype_to_showcat(s_core_platforms[i])));
                        }
                        mskin_dd_open(28, 1, opts, cnt, s_core_plat_idx + 1, false, false, dd_set_core_plat, NULL, NULL);
                    }
                    break;
                case 2:
                    if (acnt > 0 && sys_id) {
                        MskinDdOpt opts[16];
                        const char *cur = cores_get_global_core(sys_id);
                        int ci = 1;
                        for (int i = 0; i < acnt; i++) {
                            memset(&opts[i], 0, sizeof(MskinDdOpt));
                            cores_format_display_name(sys_id, avail[i], opts[i].label, sizeof(opts[i].label));
                            if (cur && strcmp(avail[i], cur) == 0) ci = i + 1;
                        }
                        mskin_dd_open(28, 2, opts, acnt, ci, false, false, dd_set_global_core, NULL, NULL);
                    }
                    break;
                case 3:
                    if (sys_id) {
                        const char *rec = cores_get_recommended(sys_id, false);
                        if (rec) cores_set_global_core(sys_id, rec);
                    }
                    break;
                case 4: cores_reset_global_cores(); break;
                case 5: cores_reset_game_overrides(); break;
            }
        }
    } else if (m == 29) {
        nav_list(51, 8);
        if (touched_row >= 0 && touched_row < 51) s_sel = touched_row;
        if (input_cancel_pressed() || (s_sel == 0 && (input_accept_pressed() || touched_row == 0))) {
            config_save_hidden_categories();
            config_save();
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
            back_to(3);
            return;
        }
        if ((input_accept_pressed() || touched_row > 0) && s_sel > 0) {
            int sc = s_sel - 1;
            config_set_category_visible(sc, !config_is_category_visible(sc));
            audio_play_click();
        }
    } else if (m == 30) {
        int cnt = g_app.collection_count + 2;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed() || (s_sel == 0 && (input_accept_pressed() || touched_row == 0))) {
            config_save_hidden_collections();
            config_save();
            cache_rebuild_active_list();
            back_to(3);
            return;
        }
        if (input_accept_pressed() || touched_row > 0) {
            if (s_sel == 1) g_app.cfg.showCollections = 1 - g_app.cfg.showCollections;
            else if (s_sel >= 2) {
                int ci = s_sel - 2;
                config_set_collection_visible(ci, !config_is_collection_visible(ci));
            }
            audio_play_click();
        }
    } else if (m == 31) {
        nav_list(4, 8);
        if (touched_row >= 0 && touched_row < 4) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save_default_apps(); back_to(19); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { config_save_default_apps(); back_to(19); return; }
            MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
            int cnt = (s_app_count < MSKIN_DD_MAX_OPTS) ? s_app_count : MSKIN_DD_MAX_OPTS;
            if (cnt == 0) {
                memset(&opts[0], 0, sizeof(MskinDdOpt));
                snprintf(opts[0].label, 96, "None");
                opts[0].none = true;
                mskin_dd_open(31, s_sel, opts, 1, 1, (s_sel == 3), false, NULL, NULL, NULL);
            } else if (s_sel == 1 || s_sel == 2 || s_sel == 3) {
                char (*ids)[32] = (s_sel == 1) ? g_app.cfg.def_store
                                : ((s_sel == 2) ? g_app.cfg.def_files : g_app.cfg.def_media);
                int id_cnt = (s_sel == 1) ? g_app.cfg.def_store_count
                           : ((s_sel == 2) ? g_app.cfg.def_files_count : g_app.cfg.def_media_count);
                MskinDdToggleFn cb = (s_sel == 1) ? dd_toggle_def_store
                                   : ((s_sel == 2) ? dd_toggle_def_files : dd_toggle_def_media);
                for (int i = 0; i < cnt; i++) {
                    const GameEntry *g = s_def_apps[i];
                    memset(&opts[i], 0, sizeof(MskinDdOpt));
                    snprintf(opts[i].label, sizeof(opts[i].label), "%s", g->apptitle);
                    for (int k = 0; k < id_cnt; k++) {
                        if (strcmp(g->name, ids[k]) == 0) { opts[i].checked = true; break; }
                    }
                }
                mskin_dd_open(31, s_sel, opts, cnt, 1, true, false, NULL, cb, NULL);
            }
        }
    } else if (m == 32) {
        nav_list(4, 8);
        if (touched_row >= 0 && touched_row < 4) s_sel = touched_row;
        if (s_sel >= 1 && s_sel <= 2) s_plugin_sel = s_sel - 1;
        if (input_cancel_pressed()) { exit_plugins_menu(); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            if (s_sel == 0) { exit_plugins_menu(); return; }
            if (s_sel == 1) {
                audio_play_click();
                g_app.show_menu = 35;
                menus_settings_reset(35);
                return;
            }
            if (s_sel == 3) {
                char err[128] = "";
                bool ab_on = plugin_is_enabled(MF_PLUGIN_AUTOBOOT);
                bool ab_self = autoboot_is_set_to_self();
                if (ab_on && ab_self) {
                    bool ok = autoboot_set_self(false);
                    if (ok && plugin_is_managed(MF_PLUGIN_AUTOBOOT)) {
                        ok = plugin_remove(MF_PLUGIN_AUTOBOOT, err, sizeof(err));
                    } else if (ok && !plugin_is_managed(MF_PLUGIN_AUTOBOOT)) {
                        if (input_msg_confirm("AutoBoot.suprx was installed outside ModernFlow.\nAlso remove AutoBoot.suprx from tai/config.txt?")) {
                            ok = plugin_remove(MF_PLUGIN_AUTOBOOT, err, sizeof(err));
                        }
                    }
                    if (ok) {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Launch on boot disabled.");
                        plugins_sync_reboot_lock();
                    } else {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", err[0] ? err : "error");
                    }
                } else {
                    char cur_tid[16] = "";
                    if (autoboot_get_target(cur_tid, sizeof(cur_tid)) && strcasecmp(cur_tid, "MODFLWC01") != 0) {
                        char cmsg[192];
                        snprintf(cmsg, sizeof(cmsg),
                                 "AutoBoot is currently set to %s.\nReplace with ModernFlow (MODFLWC01)?", cur_tid);
                        if (!input_msg_confirm(cmsg)) return;
                    }
                    bool ok = true;
                    if (!ab_on) {
                        ok = plugin_install(MF_PLUGIN_AUTOBOOT, err, sizeof(err));
                    }
                    if (ok && !autoboot_set_self(true)) {
                        ok = false;
                        snprintf(err, sizeof(err), "could not write ux0:/data/AutoBoot/boot.cfg");
                    }
                    if (ok) {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "ModernFlow (MODFLWC01) set to launch on boot.");
                        plugins_sync_reboot_lock();
                    } else {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", err[0] ? err : "error");
                    }
                }
                return;
            }

            MfPluginId pid = MF_PLUGIN_TRACKPLUG;
            bool enabled = plugin_is_enabled(pid);
            if (enabled && !plugin_is_managed(pid)) {
                char cmsg[192];
                snprintf(cmsg, sizeof(cmsg),
                         "BetterTrackPlug.skprx was installed outside ModernFlow (e.g. its original app).\nRemove it from tai/config.txt anyway?");
                if (!input_msg_confirm(cmsg)) return;
            }
            char err[128] = "";
            bool ok = enabled ? plugin_remove(pid, err, sizeof(err)) : plugin_install(pid, err, sizeof(err));
            if (ok) {
                snprintf(s_plugin_msg, sizeof(s_plugin_msg), "%s.",
                         enabled ? "Plugin removed" : "Plugin installed");
                plugins_sync_reboot_lock();
            } else {
                snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", err[0] ? err : "error");
            }
        }
    } else if (m == 35) {
        bool installed = plugin_is_enabled(MF_PLUGIN_RETURN);
        nav_list(7, 7);
        if (touched_row >= 0 && touched_row < 7) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(32); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { back_to(32); return; }
            char err[128] = "";
            if (s_sel == 1) {
                bool on = installed && rtl_get_int("enabled", 1) != 0 && rtl_launchers_has_self();
                if (on) {
                    if (!plugin_is_managed(MF_PLUGIN_RETURN)) {
                        if (!input_msg_confirm("return-to-launcher.suprx was installed outside ModernFlow.\nRemove it from tai/config.txt anyway?")) return;
                    }
                    rtl_launchers_set_self(false);
                    if (rtl_launchers_has_others()) {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg),
                                 "ModernFlow removed from launchers. Other launchers stay on.");
                    } else {
                        rtl_config_set("enabled", "0");
                        if (plugin_remove(MF_PLUGIN_RETURN, err, sizeof(err))) {
                            snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Return to ModernFlow turned off. Restart to apply.");
                            plugins_sync_reboot_lock();
                        } else {
                            snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", err[0] ? err : "error");
                        }
                    }
                } else {
                    bool legacy = plugin_legacy_return_present();
                    if (legacy && !input_msg_confirm("The old ModernflowReturn.suprx will be removed and replaced by Return to Launcher.\nContinue?")) return;
                    bool ok = true;
                    if (!installed || legacy) ok = plugin_install(MF_PLUGIN_RETURN, err, sizeof(err));
                    if (ok) {
                        rtl_config_set("enabled", "1");
                        rtl_launchers_set_self(true);
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Return to ModernFlow turned on. Restart to apply.");
                        plugins_sync_reboot_lock();
                    } else {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", err[0] ? err : "error");
                    }
                }
            } else if (!installed) {
                snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Turn on Return to ModernFlow first.");
            } else if (s_sel == 2) {
                bool add = !rtl_launchers_has_self();
                if (rtl_launchers_set_self(add)) {
                    snprintf(s_plugin_msg, sizeof(s_plugin_msg), add ? "ModernFlow added to launchers."
                                                                      : "ModernFlow removed from launchers.");
                } else {
                    snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: could not write ReturnToLauncher config.txt");
                }
            } else if (s_sel == 3) {
                char cur[16];
                bool on = rtl_config_get("autoboot", cur, sizeof(cur)) && cur[0];
                if (rtl_config_set("autoboot", on ? "" : "MODFLWC01")) {
                    if (!on && plugin_is_enabled(MF_PLUGIN_AUTOBOOT)) {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg),
                                 "ModernFlow set to open at startup. AutoBoot.suprx also opens an app; use only one.");
                    } else {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), on ? "Open at startup turned off."
                                                                          : "ModernFlow will open at startup. Restart to apply.");
                    }
                } else {
                    snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: could not write ReturnToLauncher config.txt");
                }
            } else if (s_sel == 4) {
                rtl_cycle_skip();
            } else if (s_sel == 5) {
                int v = rtl_get_int("input_cancels", 1) != 0;
                rtl_config_set("input_cancels", v ? "0" : "1");
            } else if (s_sel == 6) {
                rtl_cycle_delay();
            }
        }
    } else if (m == 33) {
        nav_list(4, 8);
        if (touched_row >= 0 && touched_row < 4) s_sel = touched_row;
        if (input_cancel_pressed()) { s_data_confirm = false; back_to(19); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { back_to(19); return; }
            if (s_sel == 1) {
                s_data_confirm = false;
                int nf = bak_create_timestamped();
                int nb = bak_refresh_list();
                snprintf(s_data_msg, sizeof(s_data_msg), "Backup saved (%d files). Backups: %d", nf, nb);
            } else if (s_sel == 2) {
                s_data_confirm = false;
                if (bak_refresh_list() > 0) {
                    g_app.show_menu = 34;
                    menus_settings_reset(34);
                } else {
                    snprintf(s_data_msg, sizeof(s_data_msg), "No backup found. Use 'Back up theme & settings' first.");
                }
            } else if (s_sel == 3) {
                if (s_data_confirm) {
                    config_delete_all_data();
                    sys_exit();
                } else {
                    s_data_confirm = true;
                    snprintf(s_data_msg, sizeof(s_data_msg), "This deletes ALL ModernFlow data (backup is kept).");
                }
            }
        }
    } else if (m == 34) {

        int cnt = s_bak_count + 1;
        if (input_cancel_pressed()) { back_to(33); return; }
        if (input_repeated(SCE_CTRL_UP)) {
            s_bak_confirm_kind = 0;
            s_bak_sel = (s_bak_sel > 0) ? (s_bak_sel - 1) : (cnt - 1);
            audio_play_click();
        }
        if (input_repeated(SCE_CTRL_DOWN)) {
            s_bak_confirm_kind = 0;
            s_bak_sel = (s_bak_sel + 1) % cnt;
            audio_play_click();
        }
        int vis = 7;
        if (s_bak_sel >= 1) {
            if (s_bak_sel - 1 < s_bak_top) s_bak_top = s_bak_sel - 1;
            if (s_bak_sel - 1 >= s_bak_top + vis) s_bak_top = s_bak_sel - vis;
            if (s_bak_top < 0) s_bak_top = 0;
        }
        if (touched_row >= 0 && touched_row < cnt) {
            s_bak_sel = touched_row;
        }
        if (input_accept_pressed() || touched_row >= 0) {
            if (s_bak_sel == 0) { back_to(33); return; }
            int bi = s_bak_sel - 1;
            if (bi >= 0 && bi < s_bak_count) {
                if (s_bak_confirm_kind == 1 && s_bak_confirm_idx == s_bak_sel) {
                    s_bak_confirm_kind = 0;
                    if (bak_restore_entry(&s_bak_list[bi])) {
                        input_msg_alert("Backup restored. Reloading settings...");
                        config_load();
                        config_scan_wallpapers();
                        lang_load(g_app.cfg.setLanguage);
                        ui_views_reset_for_style_change();
                        ui_apply_view_wallpaper();
                        back_to(33);
                    } else {
                        snprintf(s_data_msg, sizeof(s_data_msg), "Restore failed.");
                        back_to(33);
                    }
                } else {
                    s_bak_confirm_kind = 1;
                    s_bak_confirm_idx = s_bak_sel;
                }
            }
        } else if (input_pressed(SCE_CTRL_SQUARE) && s_bak_sel >= 1) {
            int bi = s_bak_sel - 1;
            if (bi >= 0 && bi < s_bak_count) {
                if (s_bak_confirm_kind == 2 && s_bak_confirm_idx == s_bak_sel) {
                    s_bak_confirm_kind = 0;
                    bak_delete_entry(&s_bak_list[bi]);
                    if (bak_refresh_list() == 0) {
                        snprintf(s_data_msg, sizeof(s_data_msg), "Backup deleted.");
                        back_to(33);
                    }
                } else {
                    s_bak_confirm_kind = 2;
                    s_bak_confirm_idx = s_bak_sel;
                }
            }
        }
    }
}

static void draw_menu3(bool is_preview, int sel) {
    int o = page_has_back_row(3) ? 1 : 0;
    int cnt = o + 7;
    mskin_begin_page(3, lang_get(LK_Page_Library_Categories), sel, cnt, s_menu2_last, is_preview);
    char start_lbl[96];
    snprintf(start_lbl, sizeof(start_lbl), "%s", cat_get_label(g_app.cfg.startCategory));
    int r = 0;
    if (o) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, sel == r, NULL, false);
        r++;
    }
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Rescan), NULL, sel == r, NULL, false); r++;
    mskin_mark_dropdown();
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Startup_Category_colon), start_lbl, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Edit_category_visibility), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Edit_collections), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Edit_collection_visibility), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Show_hidden_games_colon), on_off(g_app.cfg.showHidden), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Show_missing_covers_colon), on_off(g_app.cfg.showMissingCovers), sel == r, NULL, false); r++;
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}

static void draw_menu4(bool is_preview, int sel, int scroll) {
    (void)scroll;
    int st = g_app.cfg.ps5ViewStyle;
    int o = page_has_back_row(4) ? 1 : 0;
    bool has_edges = (st != VIEW_PSISH);
    int reset_item = has_edges ? 8 : 7;
    int cnt = o + reset_item + 1;

    mskin_begin_page(4, lang_get(LK_Page_Theme_Appearance), sel, cnt, s_menu2_last, is_preview);

    const char *lbls[14];
    char vals[14][128];
    bool is_dd[14];
    for (int i = 0; i < 14; i++) { lbls[i] = ""; vals[i][0] = '\0'; is_dd[i] = false; }

    int r = 0;
    if (o) {
        lbls[r] = lang_get(LK_Back_Chevron);
        r++;
    }

    lbls[r] = "Theme Style: ";
    snprintf(vals[r], 128, "%s", view_style_name(st));
    is_dd[r] = true; r++;

    lbls[r] = "Background Mode: ";
    snprintf(vals[r], 128, "%s", g_app.cfg.viewBgMode[st] ? "Custom Background" : "Game Art");
    r++;

    lbls[r] = lang_get(LK_Custom_Background_colon);
    int wi = g_app.cfg.viewWall[st];
    if (wi <= 0) snprintf(vals[r], 128, "%s", lang_get(LK_Off));
    else if (wi - 1 < g_app.wallpaper_count) snprintf(vals[r], 128, "%s", g_app.wallpapers[wi - 1].display_name);
    is_dd[r] = true; r++;

    lbls[r] = lang_get(LK_Theme_Color_colon);
    int tc = config_active_view_theme_color();
    snprintf(vals[r], 128, "%s", (tc >= 0 && tc < MF_COLOR_WHEEL_COUNT) ? COLOR_WHEEL_NAMES[tc] : "Grey");
    is_dd[r] = true; r++;

    lbls[r] = "Panel Color: ";
    snprintf(vals[r], 128, "%s", panel_color_name(config_active_view_panel_color()));
    is_dd[r] = true; r++;

    lbls[r] = "Highlight Color: ";
    snprintf(vals[r], 128, "%s", ui_hl_label(config_active_view_highlight_color()));
    is_dd[r] = true; r++;

    lbls[r] = "Cover Shape: ";
    snprintf(vals[r], 128, "%s", (st == VIEW_CARTRIDGE) ? "Cartridge (fixed)" : cover_shape_name(g_app.cfg.viewCoverShape[st]));
    is_dd[r] = (st != VIEW_CARTRIDGE); r++;

    if (has_edges) {
        lbls[r] = "Cover Edges: ";
        snprintf(vals[r], 128, "%s", (st == VIEW_CARTRIDGE) ? "Cartridge (fixed)" : cover_edge_name(g_app.cfg.viewCoverEdge[st]));
        is_dd[r] = (st != VIEW_CARTRIDGE); r++;
    }

    lbls[r] = "Reset Theme: ";
    snprintf(vals[r], 128, "%s", s_reset_armed ? "Press Select again to confirm" : "Select to reset");
    r++;

    for (int i = 0; i < cnt; i++) {
        if (is_dd[i]) mskin_mark_dropdown();
        mskin_draw_row(i, 92.0f + (float)i * 47.0f, lbls[i], vals[i], sel == i, NULL, false);
    }
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}

static void draw_menu5(bool is_preview, int sel) {
    int o = page_has_back_row(5) ? 1 : 0;
    int cnt = o + 5;
    mskin_begin_page(5, lang_get(LK_Artwork), sel, cnt, s_menu2_last, is_preview);
    char dlval[64];
    const char *dl_lbl = (s_dl_mode == 0) ? lang_get(LK_All)
                       : ((s_dl_mode == 1) ? lang_get(LK_Covers)
                       : ((s_dl_mode == 2) ? lang_get(LK_Backgrounds) : "Logos"));
    snprintf(dlval, sizeof(dlval), "%s", dl_lbl);
    char key_val[64];
    char cur_key[128] = "";
    if (sgdb_get_api_key(cur_key, sizeof(cur_key))) {
        snprintf(key_val, sizeof(key_val), lang_get(LK_Set_key), cur_key);
    } else {
        snprintf(key_val, sizeof(key_val), "%s", lang_get(LK_Not_set));
    }
    int r = 0;
    if (o) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, sel == r, NULL, false);
        r++;
    }
    mskin_mark_dropdown();
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Download_colon), dlval, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "SteamGridDB API Key", key_val, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Download_using_CRC_colon), on_off(g_app.cfg.setCRCScan), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Extract_PSP_backgrounds), on_off(g_app.cfg.setPSPExtractBG), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Flush Downloaded Cache", NULL, sel == r, NULL, false); r++;
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}

static void draw_menu6(bool is_preview, int sel) {
    int o = page_has_back_row(6) ? 1 : 0;
    int cnt = o + 8;
    mskin_begin_page(6, lang_get(LK_Page_Scanning_Emulators), sel, cnt, s_menu2_last, is_preview);
    char adr[64];
    static const char *pnames[6] = { "uma0:/pspemu", "ux0:/pspemu", "ur0:/pspemu", "imc0:/pspemu", "xmc0:/pspemu", NULL };
    int av = g_app.cfg.Adrenaline_roms;
    if (av >= 0 && av <= 4 && pnames[av]) snprintf(adr, sizeof(adr), "%s", pnames[av]);
    else snprintf(adr, sizeof(adr), "%s", lang_get(LK_All));
    const char *psb[3] = { lang_get(LK_Menu), lang_get(LK_LiveArea), lang_get(LK_Standard) };

    int r = 0;
    if (o) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, sel == r, NULL, false);
        r++;
    }
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Edit_game_directories), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Startup_scan_colon), on_off(g_app.cfg.startupScan), sel == r, NULL, false); r++;
    mskin_mark_dropdown();
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Adrenaline_roms), adr, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Global_core_settings), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Show_game_core_menu_colon), on_off(g_app.cfg.setShowCores), sel == r, NULL, false); r++;
    mskin_mark_dropdown();
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Adrenaline_PS_button_colon), psb[g_app.cfg.setAdrPSButton % 3], sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_RETROLNCR_Install), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Rescan), NULL, sel == r, NULL, false); r++;
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}

static void draw_menu12(bool is_preview, int sel) {
    int o = page_has_back_row(12) ? 1 : 0;
    bool mus = (g_app.cfg.setMusic != 0);
    int cnt = o + (mus ? 4 : 3);
    mskin_begin_page(12, lang_get(LK_Audio), sel, cnt, s_menu2_last, is_preview);
    int r = 0;
    if (o) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, sel == r, NULL, false);
        r++;
    }
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Music_colon), on_off(g_app.cfg.setMusic), sel == r, NULL, false); r++;
    if (mus) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Skip_track), NULL, sel == r, NULL, false); r++;
    }
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Shuffle_music_colon), on_off(g_app.cfg.setMusicShuffle), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Sounds_colon), on_off(g_app.cfg.setSounds), sel == r, NULL, false); r++;
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}

static void draw_menu19(bool is_preview, int sel, int scroll) {
    (void)scroll;
    int o = page_has_back_row(19) ? 1 : 0;
    int cnt = o + 7;
    mskin_begin_page(19, lang_get(LK_Page_System_Preferences), sel, cnt, s_menu2_last, is_preview);
    int r = 0;
    if (o) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, sel == r, NULL, false);
        r++;
    }
    mskin_mark_dropdown();
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Language_colon), lang_get_display_name(g_app.cfg.setLanguage), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Time_colon), g_app.cfg.setTime ? lang_get(LK_Time_12hr) : lang_get(LK_Time_24hr), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Swap_X_and_O_buttons_colon), on_off(g_app.cfg.setSwap_X_O_buttons), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Username:", g_app.cfg.username, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Default Apps", NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Plugins", NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Data & Backup", NULL, sel == r, NULL, false); r++;
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}

static void draw_menu7(bool is_preview, int sel) {
    int o = page_has_back_row(7) ? 1 : 0;
    int cnt = o + 7;
    mskin_begin_page(7, lang_get(LK_Page_Help_About), sel, cnt, s_menu2_last, is_preview);
    int r = 0;
    if (o) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, sel == r, NULL, false);
        r++;
    }
    for (int g = 1; g <= 7; g++) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_guide_heading(g), NULL,
                       sel == r, g_ui_assets.setting_icon[SET_IC_ABOUT], false);
        r++;
    }
    if (!is_preview) {
        if (s_show_timer) {
            gfx_draw_text(10.0f, 508.0f, 20, gfx_rgba(255, 255, 255, 255), "Native C Runtime");
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}

void menus_settings_draw(void) {
    int m = g_app.show_menu;
    char val[256];

    if (m == 2) {
        mskin_begin_page(2, lang_get(LK_Settings), s_sel, 8, s_sel, false);
        if (!mskin_is_sidebar_style()) {
            const char *items[8] = {
                lang_get(LK_Page_Theme_Appearance),
                lang_get(LK_Page_Library_Categories),
                lang_get(LK_Artwork),
                lang_get(LK_Audio),
                lang_get(LK_Page_Scanning_Emulators),
                lang_get(LK_Page_System_Preferences),
                lang_get(LK_Page_PSVita_Settings),
                lang_get(LK_Page_Help_About)
            };
            vita2d_texture *icons[8] = {
                g_ui_assets.setting_icon[SET_IC_THEME],
                g_ui_assets.setting_icon[SET_IC_CATEGORIES],
                g_ui_assets.setting_icon[SET_IC_ARTWORK],
                g_ui_assets.setting_icon[SET_IC_SOUNDS],
                g_ui_assets.setting_icon[SET_IC_SCANNING],
                g_ui_assets.setting_icon[SET_IC_OTHER],
                g_ui_assets.setting_icon[SET_IC_OTHER],
                g_ui_assets.setting_icon[SET_IC_ABOUT]
            };
            for (int i = 0; i < 8; i++) {
                mskin_draw_row(i, 92.0f + (float)i * 47.0f, items[i], NULL, s_sel == i, icons[i], false);
            }
        } else {

            if (s_sel == 0) draw_menu4(true, -1, 0);
            else if (s_sel == 1) draw_menu3(true, -1);
            else if (s_sel == 2) draw_menu5(true, -1);
            else if (s_sel == 3) draw_menu12(true, -1);
            else if (s_sel == 4) draw_menu6(true, -1);
            else if (s_sel == 5) draw_menu19(true, -1, 0);
            else if (s_sel == 7) draw_menu7(true, -1);
            mskin_end_preview();
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_add_footer(g_ui_assets.btn_triangle, lang_get(LK_Help_and_Guides));
        mskin_end_page(8, 0, 8);
    } else if (m == 3) {
        draw_menu3(false, s_sel);
    } else if (m == 4) {
        draw_menu4(false, s_sel, s_scroll);
    } else if (m == 5) {
        draw_menu5(false, s_sel);
    } else if (m == 6) {
        draw_menu6(false, s_sel);
        if (s_vpk_install_busy) {
            char busy[160];
            snprintf(busy, sizeof(busy), "%s...", lang_get(LK_RETROLNCR_Install));
            gfx_fill_rect(60.0f, 452.0f, 840.0f, 34.0f, gfx_rgba(12, 16, 24, 230));
            gfx_draw_text_center(480.0f, 458.0f, 20, gfx_rgba(255, 255, 255, 255), busy);
        }
    } else if (m == 7) {
        draw_menu7(false, s_sel);
    } else if (m == 8) {
        mskin_begin_page(8, lang_get(LK_Game_directories), s_sel, 4, s_menu2_last, false);
        const char *sname = "None";
        const char *spath = "";
        if (s_rom_sys_idx >= 0 && s_rom_sys_idx < s_rom_cnt) {
            int ap = s_rom_types[s_rom_sys_idx];
            const SystemDef *sd = sys_def_by_apptype(ap);
            sname = cat_get_label(apptype_to_showcat(ap));
            if (sd && sd->rom_dir_key) spath = sys_get_rom_dir(sd->rom_dir_key);
        }
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_mark_dropdown();
        mskin_draw_row(1, 139.0f, "System:", sname, s_sel == 1, NULL, false);
        mskin_draw_row(2, 186.0f, "Directory:", spath, s_sel == 2, NULL, false);
        mskin_draw_row(3, 233.0f, lang_get(LK_Rescan), NULL, s_sel == 3, NULL, false);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 4);
    } else if (m == 9) {
        static const char *parts[5] = { "ux0:", "uma0:", "imc0:", "xmc0:", "grw0:" };
        mskin_begin_page(9, lang_get(LK_Game_directories), s_sel, 6, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Home), NULL, s_sel == 0, NULL, false);
        for (int i = 0; i < 5; i++) {
            char probe[32];
            snprintf(probe, sizeof(probe), "%s/", parts[i]);
            bool ok = sys_does_dir_exist(probe);
            mskin_draw_row(i + 1, 139.0f + (float)i * 47.0f, parts[i], NULL, s_sel == i + 1,
                           g_ui_assets.setting_icon[SET_IC_SCANNING], !ok);
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 6);
    } else if (m == 10) {
        mskin_begin_page(10, lang_get(LK_Game_directories), s_sel, 2, s_menu2_last, false);
        mskin_draw_row_text(78.0f, 94.0f, 20, gfx_rgba(160, 165, 175, 255), lang_get(LK_Directory_not_found));
        mskin_draw_row(1, 139.0f, s_not_found_msg[0] ? s_not_found_msg : "...", NULL, true, NULL, false);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_end_page(8, 0, 2);
    } else if (m == 11) {
        int dir_cnt = 0;
        for (int i = 0; i < s_browser_count; i++) if (s_browser_ents[i].is_dir) dir_cnt++;
        int tot = dir_cnt + 2;
        mskin_begin_page(11, lang_get(LK_Game_directories), s_sel, tot, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Use_this_directory), s_browser_path, s_sel == 0, NULL, false);
        mskin_draw_row(1, 139.0f, "..", NULL, s_sel == 1, g_ui_assets.fb_folder_open, false);
        int di = 0;
        for (int j = 0; j < s_browser_count; j++) {
            if (!s_browser_ents[j].is_dir) continue;
            int idx = di + 2;
            di++;
            mskin_draw_row(idx, 92.0f + (float)idx * 47.0f, s_browser_ents[j].name, NULL, s_sel == idx, g_ui_assets.fb_folder_closed, false);
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_add_footer(g_ui_assets.btn_triangle, lang_get(LK_Close));
        mskin_end_page(8, 0, tot);
    } else if (m == 12) {
        draw_menu12(false, s_sel);
    } else if ((m >= 13 && m <= 18) || m == 61) {
        int gi = (m == 61) ? 7 : (m - 12);
        mskin_begin_page(m, lang_guide_heading(gi), 0, 1, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, true, NULL, false);
        float ytxt = 139.0f;
        if (m == 18) {
            snprintf(val, sizeof(val), "ModernFlow version v0.50 Native C  |  Sounds %s",
                     g_app.cfg.setSounds ? "On" : "Off");
            mskin_draw_row_text(78.0f, 139.0f, 22, gfx_rgba(255, 255, 255, 255), val);
            ytxt = 186.0f;
        }
        gfx_draw_text_wrapped(78.0f, ytxt, 800.0f, 26.0f, 19, gfx_rgba(230, 234, 240, 255), lang_guide_content(gi), 12);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_end_page(8, 0, 1);
    } else if (m == 19) {
        draw_menu19(false, s_sel, s_scroll);
    } else if (m == 28) {
        mskin_begin_page(28, lang_get(LK_Global_core_settings), s_sel, 6, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        char plat_lbl[128] = "None", core_lbl[128] = "-";
        if (s_core_plat_count > 0) {
            int ap = s_core_platforms[s_core_plat_idx];
            const char *sid = cores_get_system_id_for_apptype(ap);
            const char *cid = cores_get_global_core(sid);
            const char *pdisp = cat_get_label(apptype_to_showcat(ap));
            snprintf(plat_lbl, sizeof(plat_lbl), "%s", pdisp);
            char cname[96];
            cores_format_display_name(sid, cid, cname, sizeof(cname));
            snprintf(core_lbl, sizeof(core_lbl), "%s", cname);
        }
        mskin_mark_dropdown();
        mskin_draw_row(1, 139.0f, lang_get(LK_Platform_colon), plat_lbl, s_sel == 1, NULL, false);
        mskin_mark_dropdown();
        mskin_draw_row(2, 186.0f, lang_get(LK_Core_colon), core_lbl, s_sel == 2, NULL, false);
        mskin_draw_row(3, 233.0f, lang_get(LK_Reset_platform_core), NULL, s_sel == 3, NULL, false);
        mskin_draw_row(4, 280.0f, lang_get(LK_Reset_all_platform_cores), NULL, s_sel == 4, NULL, false);
        mskin_draw_row(5, 327.0f, lang_get(LK_Reset_all_game_overrides), NULL, s_sel == 5, NULL, false);
        mskin_draw_row_text(78.0f, 421.0f, 20, gfx_rgba(170, 175, 185, 255), lang_get(LK_Star_Recommended_core));
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 6);
    } else if (m == 29) {
        mskin_begin_page(29, lang_get(LK_Edit_category_visibility), s_sel, 51, s_menu2_last, false);
        for (int r = 0; r < 51; r++) {
            float y = 92.0f + (float)r * 47.0f;
            if (r == 0) {
                mskin_draw_row(0, y, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
            } else {
                int sc = r - 1;
                mskin_draw_row_checkbox(r, y, cat_get_label(sc), config_is_category_visible(sc), s_sel == r, false);
            }
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 51);
    } else if (m == 30) {
        int cnt = g_app.collection_count + 2;
        mskin_begin_page(30, lang_get(LK_Edit_collection_visibility), s_sel, cnt, s_menu2_last, false);
        for (int r = 0; r < cnt; r++) {
            float y = 92.0f + (float)r * 47.0f;
            if (r == 0) mskin_draw_row(0, y, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
            else if (r == 1) mskin_draw_row(1, y, lang_get(LK_Show_collections_colon), on_off(g_app.cfg.showCollections), s_sel == 1, NULL, false);
            else {
                int ci = r - 2;
                mskin_draw_row_checkbox(r, y, g_app.collections[ci].display_name, config_is_collection_visible(ci), s_sel == r, false);
            }
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    } else if (m == 31) {
        mskin_begin_page(31, "Default Apps", s_sel, 4, s_menu2_last, false);
        char store_lbl[128], files_lbl[128], media_lbl[128];
        if (g_app.cfg.def_store_count == 0) snprintf(store_lbl, sizeof(store_lbl), "None");
        else if (g_app.cfg.def_store_count == 1) snprintf(store_lbl, sizeof(store_lbl), "%s", find_app_title_by_id(g_app.cfg.def_store[0]));
        else snprintf(store_lbl, sizeof(store_lbl), "%d apps", g_app.cfg.def_store_count);

        if (g_app.cfg.def_files_count == 0) snprintf(files_lbl, sizeof(files_lbl), "None");
        else if (g_app.cfg.def_files_count == 1) snprintf(files_lbl, sizeof(files_lbl), "%s", find_app_title_by_id(g_app.cfg.def_files[0]));
        else snprintf(files_lbl, sizeof(files_lbl), "%d apps", g_app.cfg.def_files_count);

        if (g_app.cfg.def_media_count == 0) snprintf(media_lbl, sizeof(media_lbl), "None");
        else if (g_app.cfg.def_media_count == 1) snprintf(media_lbl, sizeof(media_lbl), "%s", find_app_title_by_id(g_app.cfg.def_media[0]));
        else snprintf(media_lbl, sizeof(media_lbl), "%d apps", g_app.cfg.def_media_count);

        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_mark_dropdown();
        mskin_draw_row(1, 139.0f, "Store: ", store_lbl, s_sel == 1, NULL, false);
        mskin_mark_dropdown();
        mskin_draw_row(2, 186.0f, "Files: ", files_lbl, s_sel == 2, NULL, false);
        mskin_mark_dropdown();
        mskin_draw_row(3, 233.0f, "Media: ", media_lbl, s_sel == 3, NULL, false);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 4);
    } else if (m == 32) {
        char ab_tgt[16] = "";
        char ab_boot_lbl[48];
        if (plugin_is_enabled(MF_PLUGIN_AUTOBOOT) && autoboot_is_set_to_self()) {
            snprintf(ab_boot_lbl, sizeof(ab_boot_lbl),
                     plugin_is_managed(MF_PLUGIN_AUTOBOOT) ? "Enabled" : "Enabled (external)");
        } else if (autoboot_get_target(ab_tgt, sizeof(ab_tgt)) && strcasecmp(ab_tgt, "MODFLWC01") != 0) {
            snprintf(ab_boot_lbl, sizeof(ab_boot_lbl), "Disabled (Other: %s)", ab_tgt);
        } else {
            snprintf(ab_boot_lbl, sizeof(ab_boot_lbl), "Disabled");
        }
        bool need_reboot = plugins_reboot_needed();
        const char *desc = "";
        if (s_sel == 0) {
            desc = "Exit Plugins. If any plugin changed, your PS Vita will prompt to reboot.";
        } else if (s_sel == 1) {
            desc = "Return to Launcher v1.0.0 (by jimbob4000): Reopens ModernFlow after you close a game.\n"
                   "Press X for options. This replaces the old ModernflowReturn.suprx.\n"
                   "Other install options: AutoPlugin II, VitaDB, or ur0:tai/config.txt.";
        } else if (s_sel == 2) {
            desc = "BetterTrackPlug.skprx: Records playtime per game and displays it inside ModernFlow.\n"
                   "Other install options: AutoPlugin II, VitaDB Downloader, or manually in ur0:tai/config.txt.";
        } else if (s_sel == 3) {
            desc = "AutoBoot.suprx (by Rinnegatamante): Automatically launches ModernFlow (MODFLWC01) on PS Vita boot.\n"
                   "Other install options: AutoPlugin II, VitaDB Downloader, or ux0:/data/AutoBoot/boot.cfg.";
        }
        mskin_begin_page(32, "Plugins", s_sel, 4, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_draw_row(1, 139.0f, "Return to ModernFlow", rtl_state_label(), s_sel == 1, NULL, false);
        mskin_draw_row(2, 186.0f, "BetterTrackPlug (BetterTrackPlug.skprx)", plugin_status_label(MF_PLUGIN_TRACKPLUG), s_sel == 2, NULL, false);
        mskin_draw_row(3, 233.0f, "Launch ModernFlow on boot (AutoBoot.suprx)", ab_boot_lbl, s_sel == 3, NULL, false);
        if (s_plugin_msg[0]) {
            gfx_draw_text(78.0f, 294.0f, 17, gfx_rgba(255, 160, 120, 255), s_plugin_msg);
        }
        if (need_reboot) {
            gfx_draw_text(78.0f, 318.0f, 17, gfx_rgba(255, 195, 110, 255),
                          "Pending changes: PS Vita will reboot when you exit Plugins.");
        }
        gfx_draw_text_wrapped(78.0f, 348.0f, 804.0f, 21.0f, 17, gfx_rgba(195, 202, 214, 255), desc, 4);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 4);
    } else if (m == 35) {
        bool installed = plugin_is_enabled(MF_PLUGIN_RETURN);
        bool on = installed && rtl_get_int("enabled", 1) != 0 && rtl_launchers_has_self();
        char cur[32];
        char skip_lbl[32] = "UP";
        if (rtl_config_get("skip_button", cur, sizeof(cur)) && cur[0]) snprintf(skip_lbl, sizeof(skip_lbl), "%s", cur);
        int delay_ms = rtl_get_int("return_delay_ms", 1000);
        char delay_lbl[32];
        snprintf(delay_lbl, sizeof(delay_lbl), "%d ms", delay_ms);
        bool boot_on = rtl_config_get("autoboot", cur, sizeof(cur)) && cur[0];
        bool dim = !installed;

        mskin_begin_page(35, "Return to Launcher", s_sel, 7, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_draw_row(1, 139.0f, "Return to ModernFlow", on ? lang_get(LK_On) : lang_get(LK_Off), s_sel == 1, NULL, false);
        mskin_draw_row(2, 186.0f, "ModernFlow in launchers", rtl_launchers_has_self() ? lang_get(LK_On) : lang_get(LK_Off), s_sel == 2, NULL, dim);
        mskin_draw_row(3, 233.0f, "Open at startup", boot_on ? lang_get(LK_On) : lang_get(LK_Off), s_sel == 3, NULL, dim);
        mskin_draw_row(4, 280.0f, "Skip button", skip_lbl, s_sel == 4, NULL, dim);
        mskin_draw_row(5, 327.0f, "Touch or press cancels", rtl_get_int("input_cancels", 1) ? lang_get(LK_On) : lang_get(LK_Off), s_sel == 5, NULL, dim);
        mskin_draw_row(6, 374.0f, "Return delay", delay_lbl, s_sel == 6, NULL, dim);
        if (s_plugin_msg[0]) {
            gfx_draw_text_wrapped(78.0f, 420.0f, 804.0f, 20.0f, 17, gfx_rgba(255, 160, 120, 255), s_plugin_msg, 2);
        } else {
            gfx_draw_text(78.0f, 430.0f, 17, gfx_rgba(195, 202, 214, 255),
                          "Press X to change. Settings apply within 30 seconds.");
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 7);
    } else if (m == 33) {
        mskin_begin_page(33, "Data & backup", s_sel, 4, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_draw_row(1, 139.0f, "Back up theme & settings", NULL, s_sel == 1, NULL, false);
        mskin_draw_row(2, 186.0f, "Restore theme & settings  >", NULL, s_sel == 2, NULL, false);
        mskin_draw_row(3, 233.0f, s_data_confirm ? "Press X again to DELETE ALL DATA" : "Delete all data and close",
                       NULL, s_sel == 3, NULL, false);
        gfx_draw_text(78.0f, 296.0f, 20, gfx_rgba(220, 224, 232, 255), "Data folder: " MF_DATA_DIR "/");
        gfx_draw_text(78.0f, 322.0f, 20, gfx_rgba(190, 196, 206, 255), "The backup keeps your theme, colours, views, wallpapers and");
        gfx_draw_text(78.0f, 346.0f, 20, gfx_rgba(190, 196, 206, 255), "hidden categories. It does not include the games list or covers.");
        gfx_draw_text(78.0f, 370.0f, 20, gfx_rgba(190, 196, 206, 255), "Every backup is kept; 'Restore' lets you choose which one.");
        if (s_data_msg[0]) gfx_draw_text(78.0f, 408.0f, 20, gfx_rgba(255, 255, 255, 255), s_data_msg);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 4);
    } else if (m == 34) {
        mskin_begin_page(34, "Choose a backup to restore", s_bak_sel, s_bak_count + 1, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_bak_sel == 0, NULL, false);
        for (int bi = 0; bi < s_bak_count; bi++) {
            const char *txt = s_bak_list[bi].label;
            if (s_bak_confirm_kind == 1 && s_bak_confirm_idx == bi + 1) txt = "Press X again to restore this one";
            else if (s_bak_confirm_kind == 2 && s_bak_confirm_idx == bi + 1) txt = "Press Square again to DELETE this backup";
            mskin_draw_row(bi + 1, 139.0f + (float)bi * 47.0f, txt, NULL, s_bak_sel == bi + 1, NULL, false);
        }
        char cnt_str[32];
        snprintf(cnt_str, sizeof(cnt_str), "%d / %d", s_bak_sel, s_bak_count);
        gfx_draw_text(800.0f, 45.0f, 20, gfx_rgba(220, 224, 232, 255), cnt_str);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, "Restore");
        mskin_add_footer(g_ui_assets.btn_square, "Delete");
        mskin_end_page(8, 0, s_bak_count + 1);
    }

    mskin_dd_draw();
}
