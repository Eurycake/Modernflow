#include "ui/art_index.h"
#include "ui/menus_settings.h"
#include "ui/menus_skin.h"
#include "ui/menus_game.h"
#include "ui/cam_apikey.h"
#include "ui/phone_key.h"
#include "ui/ui_common.h"
#include "core/retroflow_import.h"
#include "core/config.h"
#include "core/systems.h"
#include "core/cores.h"
#include "core/cache.h"
#include "core/lang.h"
#include "core/plugins.h"
#include "core/debug_log.h"
#include "scanner/launcher.h"
#include "scanner/scanner.h"
#include "scanner/steamgrid.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_sys.h"
#include "platform/async_tex.h"
#include "platform/dxt_cache.h"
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
static int s_rom_types[64];
static int s_rom_cnt = 0;
static int s_rom_sys_idx = 0;
static int s_rom_edit_idx = -1; /* -1 = add folder, >= 0 = replace slot */
static const char *cur_rom_dir_key(void) {
    if (s_rom_sys_idx == -1) return "AUTO_MIXED";
    if (s_rom_sys_idx >= 0 && s_rom_sys_idx < s_rom_cnt) {
        const SystemDef *sd = sys_def_by_apptype(s_rom_types[s_rom_sys_idx]);
        if (sd && sd->rom_dir_key) return sd->rom_dir_key;
    }
    return NULL;
}
static int cur_rom_apptype(void) {
    if (s_rom_sys_idx == -1) return -1;
    if (s_rom_sys_idx >= 0 && s_rom_sys_idx < s_rom_cnt) return s_rom_types[s_rom_sys_idx];
    return -1;
}
static void settings_ink_colors(unsigned int *pri, unsigned int *mut);
static void format_rom_sys_label(int ap, char *out, size_t out_sz) {
    const char *base = cat_get_label(apptype_to_showcat(ap));
    if (ap == 3) snprintf(out, out_sz, "%s (PS1)", base);
    else snprintf(out, out_sz, "%s", base);
}
static void fit_dir_path_left(const char *path, unsigned int fsz, float max_w, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    if (!path || !path[0]) { out[0] = '\0'; return; }
    if ((float)gfx_text_width(path, fsz) <= max_w) {
        snprintf(out, out_sz, "%s", path);
        return;
    }
    const char *colon = strstr(path, ":/");
    char prefix[32] = "";
    const char *rest = path;
    if (colon && (size_t)(colon - path + 2) < sizeof(prefix)) {
        size_t plen = (size_t)(colon - path + 2);
        memcpy(prefix, path, plen);
        prefix[plen] = '\0';
        rest = colon + 2;
    }
    const char *seg = strchr(rest, '/');
    while (seg) {
        const char *tail = seg + 1;
        if (!*tail) break;
        char cand[600];
        snprintf(cand, sizeof(cand), "%s.../%s", prefix, tail);
        if ((float)gfx_text_width(cand, fsz) <= max_w) {
            snprintf(out, out_sz, "%s", cand);
            return;
        }
        seg = strchr(tail, '/');
    }
    const char *last = strrchr(rest, '/');
    const char *tail = last ? (last + 1) : rest;
    while (*tail) {
        char cand[600];
        snprintf(cand, sizeof(cand), "%s.../%s", prefix, tail);
        if ((float)gfx_text_width(cand, fsz) <= max_w) {
            snprintf(out, out_sz, "%s", cand);
            return;
        }
        unsigned char c = (unsigned char)*tail;
        if ((c & 0x80) == 0) tail += 1;
        else if ((c & 0xE0) == 0xC0 && tail[1]) tail += 2;
        else if ((c & 0xF0) == 0xE0 && tail[1] && tail[2]) tail += 3;
        else if ((c & 0xF8) == 0xF0 && tail[1] && tail[2] && tail[3]) tail += 4;
        else tail += 1;
    }
    snprintf(out, out_sz, "%s...", prefix);
}
static int s_adr_disp_cached_av = -999;
static char s_adr_disp_dirs[MF_MAX_DIRS_PER_SYS][512];
static int s_adr_disp_n = 0;
static bool s_pin_set_valid = false;
static bool s_pin_flow_pending = false;
static bool s_pin_set_cached = false;
static bool s_rtl_cache_valid = false;
static bool s_rtl_installed = false;
static bool s_rtl_on = false;
static bool s_rtl_boot_on = false;
static bool s_rtl_input_cancels = true;
static char s_rtl_skip_lbl[32] = "UP";
static char s_rtl_delay_lbl[32] = "1000 ms";
static bool get_cached_pin_set(void) {
    if (!s_pin_set_valid) {
        s_pin_set_cached = config_hidden_pin_is_set();
        s_pin_set_valid = true;
    }
    return s_pin_set_cached;
}
static int get_psp_adrenaline_display_dirs(char out[][512], int max_out) {
    if (!out || max_out <= 0) return 0;
    int av = g_app.cfg.Adrenaline_roms;
    if (s_adr_disp_cached_av == av) {
        int cnt = (s_adr_disp_n < max_out) ? s_adr_disp_n : max_out;
        for (int i = 0; i < cnt; i++) snprintf(out[i], 512, "%s", s_adr_disp_dirs[i]);
        return cnt;
    }
    /* Matches menus_settings.c: 0=uma0, 1=ux0, 2=ur0, 3=imc0, 4=xmc0, 5=All */
    static const char *adr_by_cfg[5] = { "uma0", "ux0", "ur0", "imc0", "xmc0" };
    static const char *all_check[5] = { "ux0", "uma0", "ur0", "imc0", "xmc0" };
    int n = 0;
    if (av >= 0 && av <= 4) {
        if (n < MF_MAX_DIRS_PER_SYS) snprintf(s_adr_disp_dirs[n++], 512, "%s:/pspemu/ISO", adr_by_cfg[av]);
        if (n < MF_MAX_DIRS_PER_SYS) snprintf(s_adr_disp_dirs[n++], 512, "%s:/pspemu/PSP/GAME", adr_by_cfg[av]);
    } else {
        const char *found[5];
        int nf = 0;
        for (int i = 0; i < 5; i++) {
            char probe[64];
            snprintf(probe, sizeof(probe), "%s:/pspemu", all_check[i]);
            if (sys_does_dir_exist(probe)) found[nf++] = all_check[i];
        }
        if (nf == 0) {
            if (n < MF_MAX_DIRS_PER_SYS) snprintf(s_adr_disp_dirs[n++], 512, "ux0:/pspemu/ISO");
            if (n < MF_MAX_DIRS_PER_SYS) snprintf(s_adr_disp_dirs[n++], 512, "ux0:/pspemu/PSP/GAME");
        } else if (nf == 1) {
            if (n < MF_MAX_DIRS_PER_SYS) snprintf(s_adr_disp_dirs[n++], 512, "%s:/pspemu/ISO", found[0]);
            if (n < MF_MAX_DIRS_PER_SYS) snprintf(s_adr_disp_dirs[n++], 512, "%s:/pspemu/PSP/GAME", found[0]);
        } else {
            for (int i = 0; i < nf && n < MF_MAX_DIRS_PER_SYS; i++) {
                snprintf(s_adr_disp_dirs[n++], 512, "%s:/pspemu/ISO & PSP/GAME", found[i]);
            }
        }
    }
    s_adr_disp_n = n;
    s_adr_disp_cached_av = av;
    int cnt = (n < max_out) ? n : max_out;
    for (int i = 0; i < cnt; i++) snprintf(out[i], 512, "%s", s_adr_disp_dirs[i]);
    return cnt;
}
static void draw_rom_dir_sys_note(float below_abs_y) {
    int ap = cur_rom_apptype();
    const char *msg = NULL;
    if (ap == 3) msg = lang_get(LK_PS1_RetroArch_note);
    else if (ap == 2) msg = lang_get(LK_PSP_Adrenaline_note);
    else return;
    float nx0, nx1;
    mskin_content_x(&nx0, &nx1);
    float nw = (nx1 - nx0) - 36.0f;
    if (nw < 180.0f) nw = 180.0f;
    unsigned int nip, nim;
    settings_ink_colors(&nip, &nim);
    float cy_off = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? 30.0f : 0.0f;
    float ny = below_abs_y + cy_off - g_mskin.scroll;
    float cy0 = (g_mskin.content_y0 > 0.0f) ? g_mskin.content_y0 : 80.0f;
    float cy1 = (g_mskin.content_y1 > cy0) ? g_mskin.content_y1 : 484.0f;
    gfx_set_clip(0, (int)cy0, 960, (int)(cy1 - cy0));
    gfx_draw_text_wrapped(nx0 + 18.0f, ny, nw, 19.0f, 14, nim, msg, 3);
    gfx_clear_clip();
}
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
static bool s_init_enabled[6] = {false, false, false, false, false, false};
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
enum { PS_MFR = 0, PS_AB, PS_RTL, PS_VAL, PS_COVER, PS_TRK, PS_APPLY, PS_CFG_RTL, PS_CFG_VAL, PS_COUNT };
static const MfPluginId s_ps_id[6] = { MF_PLUGIN_MFRETURN, MF_PLUGIN_AUTOBOOT, MF_PLUGIN_RETURN,
                                       MF_PLUGIN_VAL, MF_PLUGIN_VALCOVER, MF_PLUGIN_TRACKPLUG };
static const char *s_ps_name[6] = { "Modernflow Return", "AutoBoot", "Return to Launcher",
                                    "Vita Auto Launcher", "Black cover", "BetterTrackPlug" };
static bool s_want[6];
static bool s_cover_check = false;
static bool ps_is_external(int k) {
    return (k == PS_RTL || k == PS_VAL || k == PS_COVER);
}
static bool str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        if (strncasecmp(p, needle, nl) == 0) return true;
    }
    return false;
}
static const char *find_plugin_app_id(int k) {
    static const char *rtl_ids[] = { "RTLCONFIG", NULL };
    static const char *val_ids[] = { "VALC00001", NULL };
    const char **ids = (k == PS_RTL) ? rtl_ids : val_ids;
    for (int i = 0; ids[i]; i++) {
        if (sys_does_app_exist(ids[i])) return ids[i];
    }
    for (int i = 0; i < g_app.all_games.count; i++) {
        const GameEntry *e = &g_app.all_games.items[i];
        if (!e->name[0]) continue;
        if (k == PS_RTL) {
            if (str_icontains(e->apptitle, "Return to Launcher") || strcasecmp(e->name, "RTLCONFIG") == 0) {
                if (sys_does_app_exist(e->name)) return e->name;
            }
        } else {
            if (str_icontains(e->apptitle, "Vita Auto Launcher") || str_icontains(e->apptitle, "PS5ita")) {
                if (sys_does_app_exist(e->name)) return e->name;
            }
        }
    }
    return NULL;
}
static bool ps_is_on(int k) {
    switch (k) {
        case PS_MFR:   return plugin_is_enabled(MF_PLUGIN_MFRETURN);
        case PS_AB:    return plugin_is_enabled(MF_PLUGIN_AUTOBOOT) && autoboot_is_set_to_self();
        case PS_RTL:   return plugin_is_enabled(MF_PLUGIN_RETURN) && rtl_get_int("enabled", 1) != 0 && rtl_launchers_has_self();
        case PS_VAL:   return plugin_is_enabled(MF_PLUGIN_VAL) && val_is_set_to_self();
        case PS_COVER: return plugin_is_enabled(MF_PLUGIN_VALCOVER);
        case PS_TRK:   return plugin_is_enabled(MF_PLUGIN_TRACKPLUG);
    }
    return false;
}
static void ps_load_want(void) {
    for (int k = 0; k < 6; k++) s_want[k] = ps_is_on(k);
}
static bool ps_ext_binary_installed(int k) {
    const char *fname = (k == PS_RTL) ? "return-to-launcher.suprx"
                      : (k == PS_VAL) ? "VitaAutoLauncher.suprx"
                      : (k == PS_COVER) ? "ValCover.skprx" : NULL;
    if (!fname) return true;
    char p1[128], p2[128];
    snprintf(p1, sizeof(p1), "ur0:tai/%s", fname);
    snprintf(p2, sizeof(p2), "ux0:tai/%s", fname);
    return sys_does_file_exist(p1) || sys_does_file_exist(p2);
}
static bool ps_can_toggle(int k) {
    if (k < 0 || k >= 6) return false;
    if (!ps_is_external(k)) return true;
    return ps_ext_binary_installed(k) || ps_is_on(k);
}
static bool ps_is_selectable(int k) {
    if (k >= 0 && k < 6) return ps_can_toggle(k);
    if (k == PS_CFG_RTL) return find_plugin_app_id(PS_RTL) != NULL;
    if (k == PS_CFG_VAL) return find_plugin_app_id(PS_VAL) != NULL;
    return k == PS_APPLY;
}
static void ps_open_config_app(int k) {
    const char *tid = find_plugin_app_id(k);
    if (tid) {
        s_plugin_msg[0] = '\0';
        sys_launch_app(tid);
    } else {
        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "%s app is not installed.",
                 (k == PS_RTL) ? "Return to Launcher" : "Vita Auto Launcher");
    }
}
static bool ps_pending(void) {
    for (int k = 0; k < 6; k++) {
        if (!ps_can_toggle(k)) continue;
        if (s_want[k] != ps_is_on(k)) return true;
    }
    return false;
}
static void ps_toggle(int k) {
    if (k == PS_CFG_RTL) { ps_open_config_app(PS_RTL); return; }
    if (k == PS_CFG_VAL) { ps_open_config_app(PS_VAL); return; }
    if (!ps_can_toggle(k)) return;
    bool next = !s_want[k];
    s_want[k] = next;
    if (next) {
        if (k == PS_MFR) { s_want[PS_RTL] = false; s_want[PS_VAL] = false; }
        else if (k == PS_RTL) { s_want[PS_MFR] = false; s_want[PS_VAL] = false; s_want[PS_AB] = false; }
        else if (k == PS_VAL) { s_want[PS_MFR] = false; s_want[PS_RTL] = false; s_want[PS_AB] = false; }
        else if (k == PS_AB)  { s_want[PS_RTL] = false; s_want[PS_VAL] = false; }
    }
    s_plugin_msg[0] = '\0';
}
static void ps_change_list(bool on, char *out, size_t max) {
    out[0] = '\0';
    for (int k = 0; k < 6; k++) {
        if (!ps_can_toggle(k)) continue;
        if (s_want[k] != on || ps_is_on(k) == on) continue;
        size_t n = strlen(out);
        snprintf(out + n, max - n, "%s%s", n ? ", " : "", s_ps_name[k]);
    }
}
static bool ps_set(int k, bool on, char *err, int em) {
    MfPluginId id = s_ps_id[k];
    bool ok = true;
    if (!on) {
        switch (k) {
            case PS_AB:
                autoboot_set_self(false);
                if (plugin_is_enabled(id)) ok = plugin_remove(id, err, em);
                break;
            case PS_RTL:
                rtl_launchers_set_self(false);
                if (!rtl_launchers_has_others()) {
                    rtl_config_set("enabled", "0");
                    if (plugin_is_enabled(id)) ok = plugin_remove(id, err, em);
                }
                break;
            case PS_VAL:
                if (plugin_is_enabled(id)) ok = plugin_remove(id, err, em);
                val_set_self(false);
                break;
            default:
                if (plugin_is_enabled(id)) ok = plugin_remove(id, err, em);
                break;
        }
        return ok;
    }
    switch (k) {
        case PS_MFR: plugin_autolaunch_select(AL_MFRETURN, NULL, 0); break;
        case PS_AB: {
            plugin_autolaunch_select(AL_AUTOBOOT, NULL, 0);
            char rtl_ab[16] = "";
            if (plugin_is_enabled(MF_PLUGIN_RETURN) && rtl_config_get("autoboot", rtl_ab, sizeof(rtl_ab)) && rtl_ab[0])
                rtl_config_set("autoboot", "");
            break;
        }
        case PS_RTL: plugin_autolaunch_select(AL_RTL, NULL, 0); break;
        case PS_VAL: plugin_autolaunch_select(AL_VAL, NULL, 0); break;
    }
    if (!plugin_is_enabled(id)) ok = plugin_install(id, err, em);
    if (!ok) return false;
    if (k == PS_AB && !autoboot_set_self(true)) { snprintf(err, (size_t)em, "could not write AutoBoot boot.cfg"); return false; }
    if (k == PS_RTL) { rtl_config_set("enabled", "1"); rtl_launchers_set_self(true); }
    if (k == PS_VAL && !val_set_self(true)) { snprintf(err, (size_t)em, "could not write VitaAutoLauncher config.txt"); return false; }
    return true;
}
static bool s_plugins_dirty = false;
static bool plugins_reboot_needed(void) {
    if (s_plugins_dirty) return true;
    for (int i = 0; i < 6; i++) {
        if (plugin_is_enabled((MfPluginId)i) != s_init_enabled[i]) return true;
    }
    return false;
}
static void plugins_sync_reboot_lock(void) {
    s_plugins_dirty = true;
    s_cover_check = true;
    sys_lock_home_button();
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
        case VIEW_FLIXISH:   return "Flixish";
        case VIEW_XISH:      return "Xish";
        case VIEW_NSWISH:    return "NSWish";
        case VIEW_CARTRIDGE: return "Cartridge";
        default:             return "PSish";
    }
}
static const char *panel_color_name(int idx) {
    if (idx <= 0 || idx > MF_COLOR_WHEEL_COUNT) return "Charcoal";
    return COLOR_WHEEL_NAMES[idx - 1];
}
static const char *cover_shape_name(int s) {
    if (s == 1) return "Portrait";
    if (s == 2) return lang_get(LK_Square);
    return lang_get(LK_Default);
}
static const char *cover_edge_name(int e) {
    if (e == 1) return lang_get(LK_Rounded_1);
    if (e == 2) return lang_get(LK_Rounded_2);
    return lang_get(LK_Sharp);
}
static void refresh_browser_dir(void) {
    debug_log_flush("dir_browse: %s", s_browser_path);
    sys_free_dir_list(s_browser_ents);
    s_browser_ents = NULL;
    s_browser_count = sys_list_dir(s_browser_path, &s_browser_ents);
    debug_log_flush("dir_browse_done: %s (%d entries)", s_browser_path, s_browser_count);
}
static void build_rom_sys_list(void) {
    s_rom_cnt = 0;
    for (int i = 0; i < sys_def_count() && s_rom_cnt < 64; i++) {
        const SystemDef *sd = sys_def_at(i);
        if (sd->rom_dir_key || sd->app_type == 2) s_rom_types[s_rom_cnt++] = sd->app_type;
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
    if (parent_menu == 0) audio_play_deck_modal(false);
    else audio_play_click();
    g_app.show_menu = parent_menu;
    menus_settings_reset(parent_menu);
}
static void plugins_apply_restart(void) {
    if (ps_pending()) {
        static const int order_on[6] = { PS_MFR, PS_RTL, PS_VAL, PS_AB, PS_COVER, PS_TRK };
        bool want[6];
        memcpy(want, s_want, sizeof(want));
        char err[128] = "", fail[128] = "";
        for (int k = 0; k < 6; k++) {
            if (want[k] || !ps_is_on(k)) continue;
            err[0] = '\0';
            if (!ps_set(k, false, err, sizeof(err)) && !fail[0]) snprintf(fail, sizeof(fail), "%s: %s", s_ps_name[k], err[0] ? err : "error");
        }
        for (int i = 0; i < 6; i++) {
            int k = order_on[i];
            if (!ps_can_toggle(k) || !want[k] || ps_is_on(k)) continue;
            err[0] = '\0';
            if (!ps_set(k, true, err, sizeof(err)) && !fail[0]) snprintf(fail, sizeof(fail), "%s: %s", s_ps_name[k], err[0] ? err : "error");
        }
        s_plugins_dirty = true;
        sys_lock_home_button();
        ps_load_want();
        if (fail[0]) { snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", fail); return; }
    }
    if (!plugins_reboot_needed()) { snprintf(s_plugin_msg, sizeof(s_plugin_msg), "No changes to apply."); return; }
    sys_lock_home_button();
    s_plugins_dirty = true;
    input_msg_alert("Plugin changes are ready.\nPress OK to restart your PS Vita now.");
    sys_reboot();
    input_msg_alert("The restart did not start.\nTurn the PS Vita off and on to apply the changes.");
    sys_unlock_home_button();
}
static void exit_plugins_menu(void) {
    if (plugins_reboot_needed()) {
        sys_lock_home_button();
        s_plugins_dirty = true;
        input_msg_alert("Plugin changes are ready.\nPress OK to restart your PS Vita now.");
        sys_reboot();
        input_msg_alert("The restart did not start.\nTurn the PS Vita off and on to apply the changes.");
        sys_unlock_home_button();
    }
    s_plugins_dirty = false;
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
static const char *const k_art_dirs[] = { "COVERS", "BACKGROUNDS", "LOGOS", "CUSTOM", "ICONS" };
static void copy_tree(const char *src, const char *dst, int *done, int total, bool count_only) {
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(src, &ents);
    if (n > 0 && !count_only) sys_create_dir_recursive(dst);
    for (int i = 0; i < n; i++) {
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", src, ents[i].name);
        snprintf(dp, sizeof(dp), "%s/%s", dst, ents[i].name);
        if (ents[i].is_dir) {
            if (ents[i].name[0] != '.') copy_tree(sp, dp, done, total, count_only);
        } else {
            if (!count_only) {
                if ((*done & 7) == 0) ui_render_scan_progress(*done, total, ents[i].name);
                sys_copy_file(sp, dp);
            }
            (*done)++;
        }
    }
    sys_free_dir_list(ents);
}
static int copy_art(const char *from, const char *to) {
    int total = 0, done = 0;
    for (int pass = 0; pass < 2; pass++) {
        done = 0;
        for (size_t i = 0; i < sizeof(k_art_dirs) / sizeof(k_art_dirs[0]); i++) {
            char sp[400], dp[400];
            snprintf(sp, sizeof(sp), "%s/%s", from, k_art_dirs[i]);
            snprintf(dp, sizeof(dp), "%s/%s", to, k_art_dirs[i]);
            copy_tree(sp, dp, &done, total, pass == 0);
        }
        total = done;
    }
    return done;
}
static const char *k_bak_files[] = {
    "config.dat", "username.dat", "defaultapps.dat", "compat.dat",
    "favorites.dat", "overrides.dat", "art_sources.dat", "cart_colors.dat",
    "cart_crops.dat", "collections.lua", "hidden_categories.lua",
    "hidden_collections.lua", "hidden_games.lua", "info_hidden.dat",
    "nsw_pins.txt", "original_titles.dat", "renamed_games.lua", "game_sizes.dat",
    "adrenaline_overrides.dat", "recently_played.lua", "steamgriddb_key.txt",
    "rom_directories.lua", "Emulator cores global.lua", "Emulator cores override.lua"
};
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
    int count = 0;
    for (size_t i = 0; i < sizeof(k_bak_files) / sizeof(k_bak_files[0]); i++) {
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", MF_DATA_DIR, k_bak_files[i]);
        snprintf(dp, sizeof(dp), "%s/%s", dst, k_bak_files[i]);
        if (sys_does_file_exist(sp) && sys_copy_file(sp, dp)) count++;
    }
    char wdst[300];
    snprintf(wdst, sizeof(wdst), "%s/WALLPAPER", dst);
    count += copy_dir_flat(MF_WALLPAPER_DIR, wdst);
    count += copy_art(MF_DATA_DIR, dst);
    return count;
}
static bool bak_restore_entry(const BakEntry *b) {
    if (!b) return false;
    char cfg_p[384];
    snprintf(cfg_p, sizeof(cfg_p), "%s/config.dat", b->path);
    if (!sys_does_file_exist(cfg_p)) return false;
    sys_create_dir_recursive(MF_DATA_DIR);
    for (size_t i = 0; i < sizeof(k_bak_files) / sizeof(k_bak_files[0]); i++) {
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", b->path, k_bak_files[i]);
        snprintf(dp, sizeof(dp), "%s/%s", MF_DATA_DIR, k_bak_files[i]);
        if (sys_does_file_exist(sp)) sys_copy_file(sp, dp);
    }
    char wsrc[300];
    snprintf(wsrc, sizeof(wsrc), "%s/WALLPAPER", b->path);
    if (sys_does_dir_exist(wsrc)) copy_dir_flat(wsrc, MF_WALLPAPER_DIR);
    copy_art(b->path, MF_DATA_DIR);
    config_load_art_sources();
    config_load_cart_crops();
    art_index_mark_stale();
    ui_invalidate_art_caches();
    return true;
}
static void bak_delete_entry(const BakEntry *b) {
    if (!b) return;
    if (b->legacy) {
        for (size_t i = 0; i < sizeof(k_bak_files) / sizeof(k_bak_files[0]); i++) {
            char fp[512];
            snprintf(fp, sizeof(fp), "%s/%s", MF_BACKUP_ROOT, k_bak_files[i]);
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
        if (g_app.cfg.startCategory == 49) g_app.cfg.showRecentlyPlayed = 1;
        config_save();
    }
}
static void open_startup_cat_dropdown(int menu_id, int row_idx) {
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    s_startcat_cnt = 0;
    int cur = 1;
    if (s_startcat_cnt < MSKIN_DD_MAX_OPTS) {
        int idx = s_startcat_cnt++;
        s_startcat_opts[idx] = 50;
        memset(&opts[idx], 0, sizeof(MskinDdOpt));
        snprintf(opts[idx].label, sizeof(opts[idx].label), "%s", lang_get(LK_Last_Played_Game));
        if (g_app.cfg.startCategory == 50) cur = idx + 1;
    }
    for (int c = 0; c <= 49 && s_startcat_cnt < MSKIN_DD_MAX_OPTS; c++) {
        if (c == 50 || !config_is_category_visible(c)) continue;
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
static const int k_view_order[MF_VIEW_COUNT] = {
    VIEW_PSISH, VIEW_DECKISH, VIEW_XISH, VIEW_NSWISH, VIEW_FLIXISH, VIEW_CARTRIDGE
};
static void dd_set_view_style(int sel, void *u) {
    (void)u;
    int idx = sel - 1;
    if (idx < 0 || idx >= MF_VIEW_COUNT) return;
    int v = k_view_order[idx];
    if (v >= 0 && v < MF_VIEW_COUNT && v != g_app.cfg.ps5ViewStyle) {
        g_app.cfg.ps5ViewStyle = v;
        config_save();
        g_app.show_menu = 0;
        menus_settings_reset(0);
        async_tex_bump_generation();
        async_tex_clear_all();
        ui_invalidate_art_caches();
        ui_bg_request_crossfade();
        ui_views_reset_for_style_change();
        ui_boot_preload_async();
    }
}
static int theme_rows(int st, int reset_item, int *vis) {
    int n = 0;
    for (int i = 0; i <= reset_item; i++) {
        if ((st == VIEW_PSISH || st == VIEW_XISH) && (i == 4 || i == 5)) continue;
        if (st == VIEW_FLIXISH && i == 5) continue;
        if (st == VIEW_CARTRIDGE && (i == 3 || (i >= 7 && i < reset_item))) continue;
        vis[n++] = i;
    }
    return n;
}
static void dd_set_theme_color(int sel, void *u) {
    (void)u;
    int v = sel - 1;
    int st = g_app.cfg.ps5ViewStyle;
    if (st == VIEW_DECKISH) g_app.cfg.deckThemeColor = v;
    else if (st == VIEW_FLIXISH) g_app.cfg.flixThemeColor = v;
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
static void dd_set_bg_trans(int sel, void *u) {
    (void)u;
    g_app.cfg.bgTransition = sel - 1;
}
static const char *bg_trans_name(int v) {
    static const char *n[7] = { "Default", "Crossfade", "Slide / Push", "Fade to Black", "Zoom Dissolve", "Wipe / Reveal", "Blur" };
    return (v >= 0 && v < 7) ? n[v] : n[0];
}
static void dd_set_cart_theme_mode(int sel, void *u) { (void)u; g_app.cfg.cartThemeMode = sel - 1; config_save(); }
static void dd_set_cart_pattern(int sel, void *u)    { (void)u; g_app.cfg.cartPattern = sel - 1; config_save(); }
static void dd_set_cart_pat_op(int sel, void *u)     { (void)u; g_app.cfg.cartPatOpacity = (sel - 1) * 5; config_save(); }
static void dd_set_cart_vignette(int sel, void *u)   {
    (void)u;
    static const int vals[9] = { 0, 10, 20, 30, 42, 50, 60, 70, 80 };
    int idx = sel - 1;
    if (idx >= 0 && idx < 9) { g_app.cfg.cartVignette = vals[idx]; config_save(); }
}
static const char *cart_theme_mode_name(int v) {
    static const char *n[4] = { "Lavender", "Cream", "Light", "Dark" };
    return (v >= 0 && v < 4) ? n[v] : n[0];
}
static const char *cart_pattern_name(int v) {
    static const char *n[4] = { "Graph", "Dots", "Plus", "Hatch" };
    return (v >= 0 && v < 4) ? n[v] : n[0];
}
static void dd_set_cover_size(int sel, void *u) { (void)u; g_app.cfg.coverSize[g_app.cfg.ps5ViewStyle] = sel - 1; }
static void dd_set_focus_zoom(int sel, void *u) { (void)u; g_app.cfg.focusZoom[g_app.cfg.ps5ViewStyle] = sel - 1; }
static const char *cover_size_name(int v) {
    static const char *n[4] = { "Small", "Default", "Large", "X-Large" };
    return (v >= 0 && v < 4) ? n[v] : n[1];
}
static const char *focus_zoom_name(int v) {
    static const char *n[5] = { "Off", "Small", "Default", "Large", "X-Large" };
    return (v >= 0 && v < 5) ? n[v] : n[2];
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
static int s_dl_cat_opts[128];
static bool s_dl_cat_checked[128];
static int s_dl_cat_cnt = 0;
static void dd_toggle_dl_cat(const MskinDdOpt *opts, int count, void *u) {
    (void)u;
    int n = (count < s_dl_cat_cnt) ? count : s_dl_cat_cnt;
    for (int i = 0; i < n; i++) {
        s_dl_cat_checked[i] = opts[i].checked;
    }
}
static void dd_commit_dl_cats(int sel, void *u) {
    (void)sel; (void)u;
    int chosen[128];
    int nchosen = 0;
    for (int i = 0; i < s_dl_cat_cnt; i++) {
        if (s_dl_cat_checked[i]) {
            if (s_dl_cat_opts[i] == 0) {
                int zero = 0;
                ui_download_missing_artwork_for_cats(s_dl_mode, &zero, 1);
                return;
            }
            chosen[nchosen++] = s_dl_cat_opts[i];
        }
    }
    if (nchosen > 0) {
        ui_download_missing_artwork_for_cats(s_dl_mode, chosen, nchosen);
    }
}
static void dd_set_dl_mode(int sel, void *u) {
    (void)u;
    if (sel >= 1 && sel <= 6) {
        s_dl_mode = (sel == 6) ? 6 : (sel - 1);
        MskinDdOpt opts[128];
        memset(opts, 0, sizeof(opts));
        memset(s_dl_cat_checked, 0, sizeof(s_dl_cat_checked));
        s_dl_cat_cnt = 0;
        int cur = 1;
        s_dl_cat_opts[s_dl_cat_cnt] = 0;
        snprintf(opts[s_dl_cat_cnt].label, sizeof(opts[0].label), "%s", lang_get(LK_All));
        s_dl_cat_cnt++;
        for (int c = 1; c <= 49 && s_dl_cat_cnt < 128; c++) {
            GameList *raw = cache_get_raw_category_list(c);
            if (!raw || raw->count <= 0) continue;
            s_dl_cat_opts[s_dl_cat_cnt] = c;
            snprintf(opts[s_dl_cat_cnt].label, sizeof(opts[0].label), "%s", cat_get_label(c));
            if (c == g_app.current_category) cur = s_dl_cat_cnt + 1;
            s_dl_cat_cnt++;
        }
        for (int ci = 0; ci < g_app.collection_count && s_dl_cat_cnt < 128; ci++) {
            int cid = 51 + ci;
            GameList *raw = cache_get_raw_category_list(cid);
            if (!raw || raw->count <= 0) continue;
            s_dl_cat_opts[s_dl_cat_cnt] = cid;
            snprintf(opts[s_dl_cat_cnt].label, sizeof(opts[0].label), "%s", cat_get_label(cid));
            if (cid == g_app.current_category) cur = s_dl_cat_cnt + 1;
            s_dl_cat_cnt++;
        }
        mskin_dd_open(5, s_sel, opts, s_dl_cat_cnt, cur, true, false, dd_commit_dl_cats, dd_toggle_dl_cat, NULL);
    }
}
static void dd_sgdb_key_action(int sel, void *u) {
    (void)u;
    char key[128] = "";
    sgdb_get_api_key(key, sizeof(key));
    if (sel == 1) {
        ui_phone_sgdb_key_popup();
    } else if (sel == 2) {
        cam_scan_sgdb_api_key(key, sizeof(key));
    } else if (sel == 3) {
        char found[160] = "";
        if (sgdb_reload_api_key_from_txt(found, sizeof(found))) {
            char smsg[240];
            snprintf(smsg, sizeof(smsg), "Loaded API key from:\n%s", found);
            ui_themed_alert("SteamGridDB API Key", smsg);
        } else {
            ui_themed_alert("SteamGridDB API Key", lang_get(LK_No_Key_Txt_Found));
        }
    } else if (sel == 4) {
        if (input_ime_run("SteamGridDB API Key", key, key, sizeof(key))) {
            sgdb_set_api_key(key);
            ui_themed_alert("SteamGridDB API Key", sgdb_has_api_key() ? lang_get(LK_API_key_saved) : lang_get(LK_API_key_cleared));
        }
    } else if (sel == 5) {
        sgdb_set_api_key("");
        ui_themed_alert("SteamGridDB API Key", lang_get(LK_API_key_cleared));
    }
}
static void dd_set_rom_sys(int sel, void *u) {
    (void)u;
    if (sel == 1) s_rom_sys_idx = -1;
    else if (sel >= 2 && sel <= s_rom_cnt + 1) s_rom_sys_idx = sel - 2;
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
    MskinDdOpt opts[MF_VIEW_COUNT];
    int cur_dd = 1;
    for (int i = 0; i < MF_VIEW_COUNT; i++) {
        int v = k_view_order[i];
        if (v == g_app.cfg.ps5ViewStyle) cur_dd = i + 1;
        memset(&opts[i], 0, sizeof(MskinDdOpt));
        snprintf(opts[i].label, sizeof(opts[i].label), "%s", view_style_name(v));
        opts[i].has_rgb = true;
        if (v == VIEW_FLIXISH) {
            int tc = g_app.cfg.flixThemeColor;
            if (tc <= 0 || tc >= MF_COLOR_WHEEL_COUNT) {
                opts[i].rgb[0] = 229; opts[i].rgb[1] = 9; opts[i].rgb[2] = 20;
            } else {
                opts[i].rgb[0] = COLOR_WHEEL_RGB[tc][0];
                opts[i].rgb[1] = COLOR_WHEEL_RGB[tc][1];
                opts[i].rgb[2] = COLOR_WHEEL_RGB[tc][2];
            }
        } else {
            int tc = (v == VIEW_DECKISH) ? g_app.cfg.deckThemeColor
                   : (v == VIEW_XISH) ? g_app.cfg.xishThemeColor
                   : ((v == VIEW_NSWISH || v == VIEW_CARTRIDGE) ? g_app.cfg.nswThemeColor : g_app.cfg.themeColor);
            if (tc < 0 || tc >= MF_COLOR_WHEEL_COUNT) tc = 3;
            opts[i].rgb[0] = COLOR_WHEEL_RGB[tc][0];
            opts[i].rgb[1] = COLOR_WHEEL_RGB[tc][1];
            opts[i].rgb[2] = COLOR_WHEEL_RGB[tc][2];
        }
    }
    mskin_dd_open(4, row_idx, opts, MF_VIEW_COUNT, cur_dd, false, false, dd_set_view_style, NULL, NULL);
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
        if (i == 10) opts[s_lang_cnt].font_override = (uint8_t)(FONT_CJK_TC + 1);
        else if (i == 18) opts[s_lang_cnt].font_override = (uint8_t)(FONT_CJK_SC + 1);
        else if (i == 17) opts[s_lang_cnt].font_override = (uint8_t)(FONT_CJK_KR + 1);
        else opts[s_lang_cnt].font_override = (uint8_t)(FONT_MAIN + 1);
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
typedef struct { int showcat; int count; int cur; } DcatRow;
static DcatRow s_dcat[64];
static int s_dcat_n = 0;
static int s_dcat_row = 0;
static int s_dcat_src = 0;
static int s_dcat_mode = 0;
static int s_dcat_stage = 0;
static int s_dcat_kind = 5;
static const int s_dcat_srcs_cart[9] = {
    ART_SRC_SQUARE, ART_SRC_STEAMGRID, ART_SRC_LIBRETRO, ART_SRC_HEXFLOW, ART_SRC_LAUNCHBOX,
    ART_SRC_BG_CART, ART_SRC_WIDE, ART_SRC_CART_LB, ART_SRC_AUTO
};
static const int s_dcat_srcs_gen[10] = {
    ART_SRC_STEAMGRID, ART_SRC_LIBRETRO, ART_SRC_HEXFLOW, ART_SRC_LAUNCHBOX,
    ART_SRC_SQUARE, ART_SRC_WIDE, ART_SRC_HERO, ART_SRC_ORIGINAL, ART_SRC_CUSTOM, ART_SRC_AUTO
};
static const int s_dcat_srcs_logo[4] = {
    ART_SRC_STEAMGRID, ART_SRC_CUSTOM, ART_SRC_ORIGINAL, ART_SRC_AUTO
};
static const int *dcat_src_table(int *out_n) {
    if (s_dcat_kind == 5) { *out_n = 9; return s_dcat_srcs_cart; }
    if (s_dcat_kind == 2) { *out_n = 4; return s_dcat_srcs_logo; }
    *out_n = 10; return s_dcat_srcs_gen;
}
static const char *dcat_kind_name(int k) {
    switch (k) {
        case 0: return "Cover";
        case 1: return "Background";
        case 2: return "Logo";
        case 3: return "Enlarged Art";
        default: return "Cartridge Art";
    }
}
static const char *dcat_src_label(int src) {
    switch (src) {
        case ART_SRC_SQUARE:    return "Square";
        case ART_SRC_STEAMGRID: return (s_dcat_kind == 2) ? "SteamGridDB" : "Portrait (SteamGridDB)";
        case ART_SRC_LIBRETRO:  return "Libretro";
        case ART_SRC_HEXFLOW:   return "HexFlow";
        case ART_SRC_LAUNCHBOX: return "LaunchBox";
        case ART_SRC_BG_CART:   return "Background";
        case ART_SRC_WIDE:      return "Wide";
        case ART_SRC_HERO:      return "Hero";
        case ART_SRC_CART_LB:   return "Cart Art";
        case ART_SRC_ORIGINAL:  return "Original App";
        case ART_SRC_CUSTOM:    return "Custom";
        case ART_SRC_AUTO:      return "Auto";
        default:                return config_art_source_name(src);
    }
}
static bool dcat_game_eligible(const GameEntry *g, int showcat) {
    return g->app_type != 39 && g->app_type != 42 && apptype_to_showcat(g->app_type) == showcat;
}
static void dcat_build(void) {
    int cnt[51], cur[51];
    for (int i = 0; i < 51; i++) { cnt[i] = 0; cur[i] = -2; }
    for (int i = 0; i < g_app.all_games.count; i++) {
        const GameEntry *g = &g_app.all_games.items[i];
        if (g->app_type == 39 || g->app_type == 42) continue;
        int sc = apptype_to_showcat(g->app_type);
        if (sc < 0 || sc >= 51) continue;
        int s = config_get_art_source(g->name, s_dcat_kind);
        if (cnt[sc] == 0) cur[sc] = s;
        else if (cur[sc] != s) cur[sc] = -1;
        cnt[sc]++;
    }
    s_dcat_n = 0;
    for (int sc = 0; sc < 51 && s_dcat_n < 64; sc++) {
        if (cnt[sc] <= 0 || !config_is_category_visible(sc)) continue;
        s_dcat[s_dcat_n].showcat = sc;
        s_dcat[s_dcat_n].count = cnt[sc];
        s_dcat[s_dcat_n].cur = cur[sc];
        s_dcat_n++;
    }
}
static void dd_dcat_src(int sel, void *u) {
    (void)u;
    int n = 0;
    const int *tbl = dcat_src_table(&n);
    if (sel < 1 || sel > n) return;
    s_dcat_src = tbl[sel - 1];
    s_dcat_stage = 1;
}
static void dd_dcat_mode(int sel, void *u) {
    (void)u;
    if (sel < 1 || sel > 2) return;
    s_dcat_mode = sel - 1;
    s_dcat_stage = 2;
}
static void dd_open_cat_art_kind(int sel, void *u) {
    (void)u;
    static const int kinds[4] = { 0, 1, 2, 3 };
    if (sel < 1 || sel > 4) return;
    s_dcat_kind = kinds[sel - 1];
    config_save();
    g_app.show_menu = 37;
    menus_settings_reset(37);
}
static void dcat_open_src_dd(int row) {
    if (row < 0 || row >= s_dcat_n) return;
    s_dcat_row = row;
    int n = 0;
    const int *tbl = dcat_src_table(&n);
    MskinDdOpt opts[12];
    memset(opts, 0, sizeof(opts));
    for (int i = 0; i < n; i++) {
        if (tbl[i] == ART_SRC_AUTO) snprintf(opts[i].label, 96, "Reset to Auto");
        else snprintf(opts[i].label, 96, "%s", dcat_src_label(tbl[i]));
    }
    int cur1 = 1;
    for (int i = 0; i < n; i++) if (tbl[i] == s_dcat[row].cur) cur1 = i + 1;
    mskin_dd_open(37, row + 1, opts, n, cur1, false, true, dd_dcat_src, NULL, NULL);
    char hdr[128];
    snprintf(hdr, sizeof(hdr), "Default %s: %s", dcat_kind_name(s_dcat_kind), cat_get_label(s_dcat[row].showcat));
    mskin_dd_set_header(hdr);
}
static void dcat_open_mode_dd(void) {
    MskinDdOpt opts[2];
    memset(opts, 0, sizeof(opts));
    snprintf(opts[0].label, 96, "Only games not set yet");
    snprintf(opts[1].label, 96, "All games (overwrite set art)");
    mskin_dd_open(37, s_dcat_row + 1, opts, 2, 1, false, true, dd_dcat_mode, NULL, NULL);
    mskin_dd_set_header("Apply to which games?");
}
static void dcat_confirm_and_apply(void) {
    if (s_dcat_row < 0 || s_dcat_row >= s_dcat_n) return;
    int sc = s_dcat[s_dcat_row].showcat;
    bool only_unset = (s_dcat_mode == 0);
    int n = 0;
    for (int i = 0; i < g_app.all_games.count; i++) {
        const GameEntry *g = &g_app.all_games.items[i];
        if (!dcat_game_eligible(g, sc)) continue;
        if (only_unset && config_get_art_source(g->name, s_dcat_kind) != ART_SRC_AUTO) continue;
        n++;
    }
    if (n <= 0) {
        mskin_toast_show("Nothing to change in this category.", 2500);
        return;
    }
    char msg[480];
    const char *cat = cat_get_label(sc);
    const char *srcn = (s_dcat_src == ART_SRC_AUTO) ? "Auto" : dcat_src_label(s_dcat_src);
    const char *kn = dcat_kind_name(s_dcat_kind);
    if (only_unset) {
        snprintf(msg, sizeof(msg),
                 "Set %s to %s for %d games in %s that are unset?\nGames you set yourself are kept.",
                 kn, srcn, n, cat);
    } else {
        snprintf(msg, sizeof(msg),
                 "Overwrite %s on %d games in %s?\nThis includes ones you set yourself.",
                 kn, n, cat);
    }
    if (!ui_themed_confirm(lang_get(LK_Apply_Category_Art), msg, lang_get(LK_Yes), lang_get(LK_No))) return;
    config_art_sources_batch(true);
    for (int i = 0; i < g_app.all_games.count; i++) {
        const GameEntry *g = &g_app.all_games.items[i];
        if (!dcat_game_eligible(g, sc)) continue;
        if (only_unset && config_get_art_source(g->name, s_dcat_kind) != ART_SRC_AUTO) continue;
        config_set_art_source(g->name, s_dcat_kind, s_dcat_src);
    }
    config_art_sources_batch(false);
    ui_invalidate_art_caches();
    if (s_dcat_kind == 2) ui_invalidate_logo_cache();
    dcat_build();
    char done[96];
    snprintf(done, sizeof(done), "Applied to %d games.", n);
    mskin_toast_show(done, 2500);
}
static const char *const k_drive_parts[6] = { "ux0:", "uma0:", "imc0:", "xmc0:", "grw0:", "ur0:" };
static bool s_drive_exists[6];
static bool s_drive_probed = false;
static void probe_drive_parts(void) {
    for (int i = 0; i < 6; i++) {
        char probe[32];
        snprintf(probe, sizeof(probe), "%s/", k_drive_parts[i]);
        s_drive_exists[i] = sys_does_dir_exist(probe);
    }
    s_drive_probed = true;
}
void menus_settings_reset(int menu_id) {
    mskin_dd_close();
    mskin_reset_scroll();
    s_scroll = 0;
    s_reset_armed = false;
    s_data_confirm = false;
    s_data_msg[0] = '\0';
    s_plugin_msg[0] = '\0';
    if (menu_id == 9) probe_drive_parts();
    if (menu_id == 8) s_adr_disp_cached_av = -999;
    if (menu_id == 2 || menu_id == 3 || menu_id == 38) { s_pin_set_valid = false; s_pin_flow_pending = false; }
    if (menu_id == 35) s_rtl_cache_valid = false;
    if (menu_id != 32 && menu_id != 35 && s_plugins_dirty) {
        sys_lock_home_button();
        sys_reboot();
        sys_unlock_home_button();
        s_plugins_dirty = false;
    }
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
    int from_menu = s_prev_menu_id;
    s_prev_menu_id = menu_id;
    if (menu_id == 8) {
        build_rom_sys_list();
    } else if (menu_id == 11) {
        refresh_browser_dir();
    } else if (menu_id == 28) {
        s_core_plat_count = cores_get_platform_list(s_core_platforms, 40);
        s_core_plat_idx = 0;
    } else if (menu_id == 37) {
        dcat_build();
        s_dcat_stage = 0;
    } else if (menu_id == 31) {
        build_installed_apps_list();
    } else if (menu_id == 32) {
        s_plugin_sel = 0;
        s_sel = (from_menu == 35) ? PS_RTL : PS_MFR;
        if (from_menu != 35 && from_menu != 32) {
            for (int i = 0; i < 6; i++) s_init_enabled[i] = plugin_is_enabled((MfPluginId)i);
            s_plugins_dirty = false;
            s_plugin_msg[0] = '\0';
            ps_load_want();
        } else {
            s_want[PS_RTL] = ps_is_on(PS_RTL);
            if (s_want[PS_RTL]) s_want[PS_MFR] = s_want[PS_VAL] = s_want[PS_AB] = s_want[PS_COVER] = false;
        }
        if (plugins_reboot_needed()) sys_lock_home_button(); else sys_unlock_home_button();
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
            int m4_item = s_sel - (page_has_back_row(4) ? 1 : 0);
            if (m == 4 && g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE && (m4_item == 3 || m4_item == 4)) {
                return false;
            }
            if (m == 12 && g_app.cfg.setSounds != 0) {
                int m12_item = s_sel - (page_has_back_row(12) ? 1 : 0);
                int vol_item = (g_app.cfg.setMusic != 0) ? 5 : 4;
                if (m12_item == vol_item) return false;
            }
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
                    g_app.rescan_mode = 1;
                    g_app.need_rescan = true;
                    back_to(0);
                    return;
                case 1: open_startup_cat_dropdown(3, s_sel); break;
                case 2: g_app.show_menu = 29; menus_settings_reset(29); break;
                case 3: g_app.show_menu = 24; menus_game_reset(24);     break;
                case 4: g_app.show_menu = 30; menus_settings_reset(30); break;
                case 5:
                    g_app.show_menu = 38;
                    menus_settings_reset(38);
                    break;
                case 6:
                    g_app.cfg.showMissingCovers = 1 - g_app.cfg.showMissingCovers;
                    cache_rebuild_active_list();
                    config_save();
                    break;
            }
        }
    } else if (m == 4 && g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        int o = page_has_back_row(4) ? 1 : 0;
        int cnt = o + 8;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (s_sel >= cnt) s_sel = cnt - 1;
        if (s_sel - o != 7) s_reset_armed = false;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        int item = s_sel - o;
        if (item == 3 && (input_repeated(SCE_CTRL_LEFT) || input_repeated(SCE_CTRL_RIGHT))) {
            int d = input_repeated(SCE_CTRL_RIGHT) ? 2 : -2;
            int v = g_app.cfg.cartPatOpacity + d;
            if (v < 0) v = 0; else if (v > 40) v = 40;
            g_app.cfg.cartPatOpacity = v;
            config_save();
            audio_play_click();
            return;
        }
        if (item == 4 && (input_repeated(SCE_CTRL_LEFT) || input_repeated(SCE_CTRL_RIGHT))) {
            int d = input_repeated(SCE_CTRL_RIGHT) ? 5 : -5;
            int v = g_app.cfg.cartVignette + d;
            if (v < 0) v = 0; else if (v > 80) v = 80;
            g_app.cfg.cartVignette = v;
            config_save();
            audio_play_click();
            return;
        }
        bool act = input_accept_pressed() || (touched_row >= 0);
        if (act) {
            if (o && s_sel == 0) { config_save(); back_to(2); return; }
            switch (item) {
                case 0: open_theme_style_dd(s_sel); break;
                case 1: {
                    MskinDdOpt opts[4]; memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", cart_theme_mode_name(i));
                    mskin_dd_open(4, s_sel, opts, 4, g_app.cfg.cartThemeMode + 1, false, false, dd_set_cart_theme_mode, NULL, NULL);
                    break;
                }
                case 2: {
                    MskinDdOpt opts[4]; memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", cart_pattern_name(i));
                    mskin_dd_open(4, s_sel, opts, 4, g_app.cfg.cartPattern + 1, false, false, dd_set_cart_pattern, NULL, NULL);
                    break;
                }
                case 3: {
                    MskinDdOpt opts[9]; memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 9; i++) snprintf(opts[i].label, 96, "%d%%", i * 5);
                    int cur = (g_app.cfg.cartPatOpacity + 2) / 5;
                    if (cur < 0) cur = 0; else if (cur > 8) cur = 8;
                    mskin_dd_open(4, s_sel, opts, 9, cur + 1, false, false, dd_set_cart_pat_op, NULL, NULL);
                    break;
                }
                case 4: {
                    static const int vals[9] = { 0, 10, 20, 30, 42, 50, 60, 70, 80 };
                    MskinDdOpt opts[9]; memset(opts, 0, sizeof(opts));
                    int cur = 4, best_d = 999;
                    for (int i = 0; i < 9; i++) {
                        snprintf(opts[i].label, 96, "%d%%", vals[i]);
                        int d = abs(g_app.cfg.cartVignette - vals[i]);
                        if (d < best_d) { best_d = d; cur = i; }
                    }
                    mskin_dd_open(4, s_sel, opts, 9, cur + 1, false, false, dd_set_cart_vignette, NULL, NULL);
                    break;
                }
                case 5: {
                    MskinDdOpt opts[4]; memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", cover_size_name(i));
                    mskin_dd_open(4, s_sel, opts, 4, g_app.cfg.coverSize[VIEW_CARTRIDGE] + 1, false, false, dd_set_cover_size, NULL, NULL);
                    break;
                }
                case 6: {
                    MskinDdOpt opts[5]; memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 5; i++) snprintf(opts[i].label, 96, "%s", focus_zoom_name(i));
                    mskin_dd_open(4, s_sel, opts, 5, g_app.cfg.focusZoom[VIEW_CARTRIDGE] + 1, false, false, dd_set_focus_zoom, NULL, NULL);
                    break;
                }
                case 7:
                    if (!s_reset_armed) {
                        s_reset_armed = true;
                    } else {
                        s_reset_armed = false;
                        g_app.cfg.cartThemeMode  = 0;
                        g_app.cfg.cartPattern    = 0;
                        g_app.cfg.cartPatOpacity = 10;
                        g_app.cfg.cartVignette   = 42;
                        g_app.cfg.coverSize[VIEW_CARTRIDGE] = 1;
                        g_app.cfg.focusZoom[VIEW_CARTRIDGE] = 2;
                        config_save();
                    }
                    break;
            }
            config_save();
            audio_play_click();
        }
    } else if (m == 4) {
        int st = g_app.cfg.ps5ViewStyle;
        int o = page_has_back_row(4) ? 1 : 0;
        bool has_edges = (st != VIEW_PSISH);
        bool has_clean_opts = (st == VIEW_PSISH || st == VIEW_XISH);
        int base_sz = has_edges ? 9 : 8;
        int reset_item = base_sz + (has_clean_opts ? 5 : 2);
        int vis[20];
        int nvis = theme_rows(st, reset_item, vis);
        int cnt = o + nvis;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (s_sel >= cnt) s_sel = cnt - 1;
        if (s_sel - o != nvis - 1) s_reset_armed = false;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        bool act = input_accept_pressed() || (touched_row >= 0);
        if (act) {
            if (o && s_sel == 0) { config_save(); back_to(2); return; }
            int item = vis[s_sel - o];
            switch (item) {
                case 0: open_theme_style_dd(s_sel); break;
                case 1:
                    g_app.cfg.viewBgMode[st] = 1 - g_app.cfg.viewBgMode[st];
                    break;
                case 2: {
                    MskinDdOpt opts[7];
                    memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 7; i++) snprintf(opts[i].label, 96, "%s", bg_trans_name(i));
                    mskin_dd_open(4, s_sel, opts, 7, g_app.cfg.bgTransition + 1, false, false, dd_set_bg_trans, NULL, NULL);
                    break;
                }
                case 3: open_wallpaper_dd(s_sel); break;
                case 4: open_theme_color_dd(s_sel); break;
                case 5: open_panel_color_dd(s_sel); break;
                case 6: open_hl_color_dd(s_sel); break;
                case 7:
                    if (st != VIEW_CARTRIDGE) {
                        MskinDdOpt opts[3];
                        memset(opts, 0, sizeof(opts));
                        snprintf(opts[0].label, 96, "Default");
                        snprintf(opts[1].label, 96, "Portrait");
                        snprintf(opts[2].label, 96, "Square");
                        mskin_dd_open(4, s_sel, opts, 3, g_app.cfg.viewCoverShape[st] + 1, false, false, dd_set_cover_shape, NULL, NULL);
                    }
                    break;
                case 8:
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
            if ((item == base_sz || item == base_sz + 1) && st != VIEW_CARTRIDGE) {
                MskinDdOpt opts[5];
                memset(opts, 0, sizeof(opts));
                if (item == base_sz) {
                    for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", cover_size_name(i));
                    mskin_dd_open(4, s_sel, opts, 4, g_app.cfg.coverSize[st] + 1, false, false, dd_set_cover_size, NULL, NULL);
                } else {
                    for (int i = 0; i < 5; i++) snprintf(opts[i].label, 96, "%s", focus_zoom_name(i));
                    mskin_dd_open(4, s_sel, opts, 5, g_app.cfg.focusZoom[st] + 1, false, false, dd_set_focus_zoom, NULL, NULL);
                }
            }
            if (has_clean_opts) {
                if (item == base_sz + 2) {
                    if (st == VIEW_PSISH) g_app.cfg.ps5ShowRecent = 1 - g_app.cfg.ps5ShowRecent;
                    else g_app.cfg.xishShowRecent = 1 - g_app.cfg.xishShowRecent;
                } else if (item == base_sz + 3) {
                    if (st == VIEW_PSISH) g_app.cfg.ps5ShowFooterHints = 1 - g_app.cfg.ps5ShowFooterHints;
                    else g_app.cfg.xishShowFooterHints = 1 - g_app.cfg.xishShowFooterHints;
                } else if (item == base_sz + 4) {
                    if (st == VIEW_PSISH) g_app.cfg.ps5ShowGameCount = 1 - g_app.cfg.ps5ShowGameCount;
                    else g_app.cfg.xishShowGameCount = 1 - g_app.cfg.xishShowGameCount;
                }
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
        int cnt = o + 8 + ((g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? 1 : 0);
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (o && s_sel == 0) { back_to(2); return; }
            int item = s_sel - o;
            switch (item) {
                case 0: {
                    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
                    MskinDdOpt opts[6];
                    memset(opts, 0, sizeof(opts));
                    snprintf(opts[0].label, 96, "%s", lang_get(LK_All));
                    snprintf(opts[1].label, 96, "%s", lang_get(LK_Covers));
                    snprintf(opts[2].label, 96, "%s", lang_get(LK_Backgrounds));
                    snprintf(opts[3].label, 96, "Logos");
                    snprintf(opts[4].label, 96, "Extra Wallpapers");
                    int nopts = 5;
                    if (is_cart) {
                        snprintf(opts[5].label, 96, "Cartridge Art");
                        nopts = 6;
                    }
                    int cur_dl = (is_cart && s_dl_mode == 6) ? 6 : (s_dl_mode + 1);
                    if (cur_dl < 1 || cur_dl > nopts) cur_dl = 1;
                    mskin_dd_open(5, s_sel, opts, nopts, cur_dl, false, false, dd_set_dl_mode, NULL, NULL);
                    break;
                }
                case 1: {
                    MskinDdOpt opts[5];
                    memset(opts, 0, sizeof(opts));
                    snprintf(opts[0].label, 96, "Send from Phone (QR Code)");
                    snprintf(opts[1].label, 96, "%s", lang_get(LK_Scan_with_Camera));
                    snprintf(opts[2].label, 96, "Read from .txt file");
                    snprintf(opts[3].label, 96, "%s", lang_get(LK_Enter_Manually));
                    int nopts = 4;
                    if (sgdb_has_api_key()) {
                        snprintf(opts[4].label, 96, "%s", lang_get(LK_Clear_Key));
                        nopts = 5;
                    }
                    mskin_dd_open(5, s_sel, opts, nopts, 1, false, false, dd_sgdb_key_action, NULL, NULL);
                    break;
                }
                case 2: g_app.cfg.setCRCScan = 1 - g_app.cfg.setCRCScan; break;
                case 3: g_app.cfg.setPSPExtractBG = 1 - g_app.cfg.setPSPExtractBG; break;
                case 4:
                    if (!g_app.cfg.hdBackgrounds) {
                        if (ui_themed_confirm("HD Backgrounds", lang_get(LK_Enable_HD_BG_Confirm), lang_get(LK_Yes), lang_get(LK_No))) {
                            g_app.cfg.hdBackgrounds = 1;
                            dxt_cache_set_skip_bg(true);
                            async_tex_clear_all();
                        }
                    } else {
                        g_app.cfg.hdBackgrounds = 0;
                        dxt_cache_set_skip_bg(false);
                        async_tex_clear_all();
                    }
                    break;
                case 5:
                    if (ui_themed_confirm("Build Fast Cache", lang_get(LK_Build_DXT1_Confirm), lang_get(LK_Yes), lang_get(LK_No))) {
                        ui_build_fast_cache();
                    }
                    break;
                case 6:
                    if (ui_themed_confirm(lang_get(LK_Flush_Artwork_Cache), lang_get(LK_Flush_art_cache_q), lang_get(LK_Yes), lang_get(LK_No))) {
                        ui_purge_all_artwork();
                        back_to(0);
                        return;
                    }
                    break;
                case 7: {
                    MskinDdOpt opts[4];
                    memset(opts, 0, sizeof(opts));
                    snprintf(opts[0].label, 96, "Cover");
                    snprintf(opts[1].label, 96, "Background");
                    snprintf(opts[2].label, 96, "Logo");
                    snprintf(opts[3].label, 96, "Enlarged Art");
                    mskin_dd_open(5, s_sel, opts, 4, 1, false, false, dd_open_cat_art_kind, NULL, NULL);
                    break;
                }
                case 8:
                    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
                        s_dcat_kind = 5;
                        config_save();
                        g_app.show_menu = 37;
                        menus_settings_reset(37);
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
            sys_unlock_home_button();
            if (st == 2) {
                input_msg_alert(lang_get(LK_RETROLNCR_Installed));
                if (sys_does_app_exist("PSPEMUCFW")) launcher_ensure_adrenaline_modules(false);
            } else input_msg_alert("Failed to install RetroFlow Adrenaline Launcher.");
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
                    {
                        sys_lock_home_button();
                        for (int fr = 0; fr < 3; fr++) {
                            gfx_begin_frame();
                            gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(12, 16, 24, 255));
                            gfx_draw_text_center(480.0f, 240.0f, 22, gfx_rgba(255, 255, 255, 255), "Installing RetroFlow Adrenaline Launcher...");
                            gfx_draw_text_center(480.0f, 275.0f, 17, gfx_rgba(200, 200, 200, 255), "Please wait. Do not press the PS button.");
                            gfx_fill_rect(240.0f, 320.0f, 480.0f, 8.0f, gfx_rgba(255, 255, 255, 40));
                            gfx_fill_rect(240.0f, 320.0f, 480.0f * 0.5f, 8.0f, gfx_rgba(74, 178, 255, 255));
                            gfx_end_frame();
                        }
                        bool ok = launcher_install_adrenaline_vpk();
                        sys_unlock_home_button();
                        if (ok) {
                            input_msg_alert(lang_get(LK_RETROLNCR_Installed));
                            if (sys_does_app_exist("PSPEMUCFW")) launcher_ensure_adrenaline_modules(false);
                        } else input_msg_alert("Failed to install RetroFlow Adrenaline Launcher.");
                    }
                    return;
                case 7:
                    config_save();
                    g_app.rescan_mode = 1;
                    g_app.need_rescan = true;
                    back_to(0);
                    return;
            }
            config_save();
            audio_play_click();
        }
    } else if (m == 7) {
        int o = page_has_back_row(7) ? 1 : 0;
        int cnt = o + 6;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(2); return; }
        if (input_pressed(SCE_CTRL_SELECT)) { s_show_timer = !s_show_timer; }
        if (input_accept_pressed() || touched_row >= 0) {
            if (o && s_sel == 0) { back_to(2); return; }
            int gidx = (s_sel - o) + 1;
            if (gidx >= 2) gidx++;
            int gm = (gidx <= 6) ? (12 + gidx) : 61;
            audio_play_click();
            g_app.show_menu = gm;
            menus_settings_reset(gm);
        }
    } else if (m == 8) {
        bool is_psp = (cur_rom_apptype() == 2);
        const char *rkey = cur_rom_dir_key();
        char dirs[MF_MAX_DIRS_PER_SYS][512];
        int ndirs = is_psp ? get_psp_adrenaline_display_dirs(dirs, MF_MAX_DIRS_PER_SYS)
                           : (rkey ? sys_get_rom_dirs_list(rkey, dirs, MF_MAX_DIRS_PER_SYS) : 0);
        int tot = is_psp ? (3 + ndirs) : (4 + ndirs);
        nav_list(tot, 8);
        if (s_sel >= tot) s_sel = tot - 1;
        if (touched_row >= 0 && touched_row < tot) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(6); return; }
        if (!is_psp && input_pressed(SCE_CTRL_TRIANGLE) && s_sel >= 3 && s_sel < 3 + ndirs && rkey) {
            char removed[512] = "";
            if (sys_remove_rom_dir_at(rkey, s_sel - 3, removed, sizeof(removed))) {
                audio_play_click();
                sys_save_rom_dirs();
                scanner_remove_folder_entries(cur_rom_apptype(), removed);
                if (s_sel >= tot - 1 && s_sel > 0) s_sel--;
            }
            return;
        }
        if (input_accept_pressed() || touched_row >= 0) {
            if (s_sel == 0) { audio_play_click(); back_to(6); return; }
            if (s_sel == 1 && s_rom_cnt > 0) {
                audio_play_click();
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                int cnt = (s_rom_cnt + 1 < MSKIN_DD_MAX_OPTS) ? (s_rom_cnt + 1) : MSKIN_DD_MAX_OPTS;
                memset(&opts[0], 0, sizeof(MskinDdOpt));
                snprintf(opts[0].label, sizeof(opts[0].label), "%s", lang_get(LK_Auto_Detect_Subfolders));
                for (int i = 0; i + 1 < cnt; i++) {
                    memset(&opts[i + 1], 0, sizeof(MskinDdOpt));
                    format_rom_sys_label(s_rom_types[i], opts[i + 1].label, sizeof(opts[i + 1].label));
                }
                mskin_dd_open(8, 1, opts, cnt, s_rom_sys_idx + 2, false, false, dd_set_rom_sys, NULL, NULL);
                return;
            }
            if (is_psp) {
                if (s_sel == 2 + ndirs) {
                    audio_play_click();
                    g_app.rescan_mode = 2;
                    g_app.rescan_apptype = 2;
                    g_app.rescan_old_path[0] = '\0';
                    g_app.rescan_path[0] = '\0';
                    g_app.need_rescan = true;
                    back_to(0);
                }
                return;
            }
            audio_play_click();
            if (s_sel == 2) {
                if (ndirs < MF_MAX_DIRS_PER_SYS) {
                    s_rom_edit_idx = -1;
                    g_app.show_menu = 9;
                    menus_settings_reset(9);
                }
                return;
            }
            if (s_sel >= 3 && s_sel < 3 + ndirs) {
                s_rom_edit_idx = s_sel - 3;
                g_app.show_menu = 9;
                menus_settings_reset(9);
                return;
            }
            if (s_sel == 3 + ndirs) {
                sys_save_rom_dirs();
                g_app.rescan_mode = (s_rom_sys_idx == -1) ? 3 : 2;
                g_app.rescan_apptype = cur_rom_apptype();
                g_app.rescan_old_path[0] = '\0';
                g_app.rescan_path[0] = '\0';
                g_app.need_rescan = true;
                back_to(0);
                return;
            }
        }
    } else if (m == 9) {
        nav_list(7, 8);
        if (touched_row >= 0 && touched_row < 7) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(8); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { back_to(8); return; }
            snprintf(s_browser_path, sizeof(s_browser_path), "%s/", k_drive_parts[s_sel - 1]);
            if (sys_does_dir_exist(s_browser_path)) {
                g_app.show_menu = 11;
            } else {
                snprintf(s_not_found_msg, sizeof(s_not_found_msg), "%s", k_drive_parts[s_sel - 1]);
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
                const char *rkey = cur_rom_dir_key();
                if (rkey) {
                    int ap = cur_rom_apptype();
                    if (s_rom_edit_idx < 0) {
                        if (sys_add_rom_dir(rkey, s_browser_path)) {
                            sys_save_rom_dirs();
                            g_app.rescan_mode = 4;
                            g_app.rescan_apptype = ap;
                            snprintf(g_app.rescan_path, sizeof(g_app.rescan_path), "%s", s_browser_path);
                            g_app.rescan_old_path[0] = '\0';
                            g_app.need_rescan = true;
                        }
                    } else {
                        char dirs[MF_MAX_DIRS_PER_SYS][512];
                        int ndirs = sys_get_rom_dirs_list(rkey, dirs, MF_MAX_DIRS_PER_SYS);
                        char old_dir[512] = "";
                        if (s_rom_edit_idx < ndirs) snprintf(old_dir, sizeof(old_dir), "%s", dirs[s_rom_edit_idx]);
                        if (sys_replace_rom_dir_at(rkey, s_rom_edit_idx, s_browser_path)) {
                            sys_save_rom_dirs();
                            g_app.rescan_mode = (ap < 0) ? 3 : 2;
                            g_app.rescan_apptype = ap;
                            snprintf(g_app.rescan_old_path, sizeof(g_app.rescan_old_path), "%s", old_dir);
                            g_app.rescan_path[0] = '\0';
                            g_app.need_rescan = true;
                        }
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
        bool snd = (g_app.cfg.setSounds != 0);
        int theme_sfx_item = mus ? 4 : 3;
        int vol_item = theme_sfx_item + 1;
        int cnt = o + (mus ? 4 : 3) + (snd ? 2 : 0);
        if (s_sel >= cnt) s_sel = cnt - 1;
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(2); return; }
        int item = s_sel - o;
        if (snd && item == theme_sfx_item && (input_pressed(SCE_CTRL_LEFT) || input_pressed(SCE_CTRL_RIGHT))) {
            g_app.cfg.themeUiSounds = 1 - g_app.cfg.themeUiSounds;
            audio_set_theme_sfx_enabled(g_app.cfg.themeUiSounds != 0);
            config_save();
            audio_play_click();
            return;
        }
        if (snd && item == vol_item) {
            int cur_v = g_app.cfg.sfxVolume;
            if (cur_v < 10) cur_v = 70;
            if (cur_v > 100) cur_v = 100;
            cur_v = (cur_v / 10) * 10;
            bool changed = false;
            if (input_repeated(SCE_CTRL_LEFT)) {
                if (cur_v > 10) { cur_v -= 10; changed = true; }
            } else if (input_repeated(SCE_CTRL_RIGHT)) {
                if (cur_v < 100) { cur_v += 10; changed = true; }
            } else if (touched_row >= 0 && touched_row == s_sel) {
                const InputState *tin = input_get();
                float hx0, hx1; mskin_content_x(&hx0, &hx1);
                float sw = 140.0f;
                float sx0 = hx1 - sw - 74.0f;
                if (tin && (float)tin->touch_x >= sx0 - 16.0f && (float)tin->touch_x <= sx0 + sw + 16.0f) {
                    float t = ((float)tin->touch_x - sx0) / sw;
                    if (t < 0.0f) t = 0.0f;
                    if (t > 1.0f) t = 1.0f;
                    int nv = (int)(t * 9.0f + 0.5f) * 10 + 10;
                    if (nv < 10) nv = 10;
                    if (nv > 100) nv = 100;
                    cur_v = nv;
                    changed = true;
                } else {
                    cur_v = (cur_v >= 100) ? 10 : (cur_v + 10);
                    changed = true;
                }
            } else if (input_accept_pressed()) {
                cur_v = (cur_v >= 100) ? 10 : (cur_v + 10);
                changed = true;
            }
            if (changed) {
                g_app.cfg.sfxVolume = cur_v;
                audio_set_sfx_volume(cur_v);
                config_save();
                audio_play_click();
            }
            return;
        }
        if (input_accept_pressed() || touched_row >= 0) {
            if (o && s_sel == 0) { back_to(2); return; }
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
            } else if (snd && item == theme_sfx_item) {
                g_app.cfg.themeUiSounds = 1 - g_app.cfg.themeUiSounds;
                audio_set_theme_sfx_enabled(g_app.cfg.themeUiSounds != 0);
            }
            config_save();
            audio_play_click();
        }
    } else if ((m >= 13 && m <= 18) || m == 61) {
        if (input_cancel_pressed() || input_accept_pressed() || touched_row >= 0) back_to(7);
    } else if (m == 19) {
        int o = page_has_back_row(19) ? 1 : 0;
        int cnt = o + 8;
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
                case 7:
                    g_app.show_menu = 36; menus_settings_reset(36); return;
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
    } else if (m == 37) {
        int cnt37 = s_dcat_n + 1;
        if (s_dcat_stage == 1) {
            s_dcat_stage = 0;
            dcat_open_mode_dd();
            return;
        }
        if (s_dcat_stage == 2) {
            s_dcat_stage = 0;
            dcat_confirm_and_apply();
            return;
        }
        nav_list(cnt37, 8);
        if (touched_row >= 0 && touched_row < cnt37) s_sel = touched_row;
        if (input_cancel_pressed() || (s_sel == 0 && (input_accept_pressed() || touched_row == 0))) {
            back_to(5);
            return;
        }
        if ((input_accept_pressed() || touched_row > 0) && s_sel > 0) {
            audio_play_click();
            dcat_open_src_dd(s_sel - 1);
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
        static const int col_of[PS_COUNT] = { 0, 0, 1, 2, 2, -1, -1, 1, 2 };
        static const int nav_order[PS_COUNT] = { PS_MFR, PS_AB, PS_RTL, PS_CFG_RTL, PS_VAL, PS_COVER, PS_CFG_VAL, PS_TRK, PS_APPLY };
        if (s_sel < 0 || s_sel >= PS_COUNT || !ps_is_selectable(s_sel)) {
            for (int i = 0; i < PS_COUNT; i++) {
                if (ps_is_selectable(nav_order[i])) { s_sel = nav_order[i]; break; }
            }
        }
        int c = col_of[s_sel];
        bool mv = false;
        if (input_repeated(SCE_CTRL_LEFT) && c > 0) {
            int cands[3] = { (c == 1) ? PS_MFR : PS_RTL, (c == 1) ? PS_AB : PS_CFG_RTL, -1 };
            for (int i = 0; i < 2; i++) if (cands[i] >= 0 && ps_is_selectable(cands[i])) { s_sel = cands[i]; mv = true; break; }
        } else if (input_repeated(SCE_CTRL_RIGHT) && c >= 0 && c < 2) {
            int cands[3] = { (c == 0) ? PS_RTL : PS_VAL, (c == 0) ? PS_CFG_RTL : PS_COVER, (c == 0) ? -1 : PS_CFG_VAL };
            for (int i = 0; i < 3; i++) if (cands[i] >= 0 && ps_is_selectable(cands[i])) { s_sel = cands[i]; mv = true; break; }
        } else if (input_repeated(SCE_CTRL_DOWN)) {
            int idx = 0;
            for (int i = 0; i < PS_COUNT; i++) if (nav_order[i] == s_sel) { idx = i; break; }
            for (int i = idx + 1; i < PS_COUNT; i++) if (ps_is_selectable(nav_order[i])) { s_sel = nav_order[i]; mv = true; break; }
        } else if (input_repeated(SCE_CTRL_UP)) {
            int idx = 0;
            for (int i = 0; i < PS_COUNT; i++) if (nav_order[i] == s_sel) { idx = i; break; }
            for (int i = idx - 1; i >= 0; i--) if (ps_is_selectable(nav_order[i])) { s_sel = nav_order[i]; mv = true; break; }
        }
        if (mv) audio_play_click();
        if (touched_row >= 0 && touched_row < PS_COUNT && ps_is_selectable(touched_row)) s_sel = touched_row;
        if (input_cancel_pressed()) {
            if (ps_pending() && !input_msg_confirm("Leave without applying the plugin changes?")) return;
            exit_plugins_menu(); return;
        }
        if (input_pressed(SCE_CTRL_TRIANGLE) && (s_sel == PS_RTL || s_sel == PS_CFG_RTL)) {
            audio_play_click();
            g_app.show_menu = 35;
            menus_settings_reset(35);
            return;
        }
        if (input_accept_pressed() || (touched_row >= 0 && touched_row < PS_COUNT && ps_is_selectable(touched_row))) {
            audio_play_click();
            if (s_sel == PS_APPLY) { plugins_apply_restart(); return; }
            ps_toggle(s_sel);
        }
    } else if (m == 35) {
        if (!s_rtl_cache_valid) {
            char cur[32];
            s_rtl_installed = plugin_is_enabled(MF_PLUGIN_RETURN);
            s_rtl_on = s_rtl_installed && rtl_get_int("enabled", 1) != 0 && rtl_launchers_has_self();
            snprintf(s_rtl_skip_lbl, sizeof(s_rtl_skip_lbl), "UP");
            if (rtl_config_get("skip_button", cur, sizeof(cur)) && cur[0]) snprintf(s_rtl_skip_lbl, sizeof(s_rtl_skip_lbl), "%s", cur);
            snprintf(s_rtl_delay_lbl, sizeof(s_rtl_delay_lbl), "%d ms", rtl_get_int("return_delay_ms", 1000));
            s_rtl_boot_on = rtl_config_get("autoboot", cur, sizeof(cur)) && cur[0];
            s_rtl_input_cancels = (rtl_get_int("input_cancels", 1) != 0);
            s_rtl_cache_valid = true;
        }
        bool installed = s_rtl_installed;
        nav_list(6, 6);
        if (touched_row >= 0 && touched_row < 6) s_sel = touched_row;
        if (input_cancel_pressed()) { back_to(32); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { back_to(32); return; }
            char err[128] = "";
            int rs = s_sel >= 2 ? s_sel + 1 : s_sel;
            if (rs == 1) {
                bool on = installed && rtl_get_int("enabled", 1) != 0 && rtl_launchers_has_self();
                if (on) {
                    if (!plugin_is_managed(MF_PLUGIN_RETURN)) {
                        if (!input_msg_confirm("return-to-launcher.suprx was installed outside ModernFlow.\nRemove it from tai/config.txt anyway?")) return;
                    }
                    rtl_launchers_set_self(false);
                    if (rtl_launchers_has_others()) {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg),
                                 "ModernFlow removed from launchers. Other launchers stay on.");
                        plugins_sync_reboot_lock();
                    } else {
                        rtl_config_set("enabled", "0");
                        if (plugin_remove(MF_PLUGIN_RETURN, err, sizeof(err))) {
                            snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Return to Launcher turned off. Restart to apply.");
                            plugins_sync_reboot_lock();
                        } else {
                            snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", err[0] ? err : "error");
                        }
                    }
                } else {
                    bool legacy = false;
                    if (legacy && !input_msg_confirm("The old ModernflowReturn.suprx will be removed and replaced by Return to Launcher.\nContinue?")) return;
                    bool ok = true;
                    char paused_names[96] = "";
                    int npaused = plugin_autolaunch_select(AL_RTL, paused_names, sizeof(paused_names));
                    installed = plugin_is_enabled(MF_PLUGIN_RETURN);
                    if (!installed || legacy) ok = plugin_install(MF_PLUGIN_RETURN, err, sizeof(err));
                    if (ok) {
                        rtl_config_set("enabled", "1");
                        rtl_launchers_set_self(true);
                        if (npaused) snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Return to Launcher on. Paused: %s", paused_names);
                        else snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Return to Launcher turned on. Restart to apply.");
                        plugins_sync_reboot_lock();
                    } else {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: %s", err[0] ? err : "error");
                    }
                }
            } else if (!installed) {
                snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Turn on Return to Launcher first.");
            } else if (rs == 2) {
                bool add = !rtl_launchers_has_self();
                if (rtl_launchers_set_self(add)) {
                    plugins_sync_reboot_lock();
                    snprintf(s_plugin_msg, sizeof(s_plugin_msg), add ? "ModernFlow added to launchers."
                                                                      : "ModernFlow removed from launchers.");
                } else {
                    snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: could not write ReturnToLauncher config.txt");
                }
            } else if (rs == 3) {
                char cur[16];
                bool on = rtl_config_get("autoboot", cur, sizeof(cur)) && cur[0];
                if (rtl_config_set("autoboot", on ? "" : "MODFLWC01")) {
                    if (on) {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Open at startup turned off.");
                    } else if (plugin_is_enabled(MF_PLUGIN_AUTOBOOT)) {
                        char pn[96] = "";
                        plugin_autolaunch_select(AL_RTL_STARTUP, pn, sizeof(pn));
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "ModernFlow opens at startup. AutoBoot paused (same job).");
                    } else {
                        snprintf(s_plugin_msg, sizeof(s_plugin_msg), "ModernFlow will open at startup. Restart to apply.");
                    }
                    plugins_sync_reboot_lock();
                } else {
                    snprintf(s_plugin_msg, sizeof(s_plugin_msg), "Failed: could not write ReturnToLauncher config.txt");
                }
            } else if (rs == 4) {
                rtl_cycle_skip(); plugins_sync_reboot_lock();
            } else if (rs == 5) {
                int v = rtl_get_int("input_cancels", 1) != 0;
                rtl_config_set("input_cancels", v ? "0" : "1"); plugins_sync_reboot_lock();
            } else if (rs == 6) {
                rtl_cycle_delay(); plugins_sync_reboot_lock();
            }
            s_rtl_cache_valid = false;
        }
    } else if (m == 36) {
        nav_list(2, 8);
        if (touched_row >= 0 && touched_row < 2) s_sel = touched_row;
        if (input_cancel_pressed()) { config_save(); back_to(19); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { config_save(); back_to(19); return; }
            if (s_sel == 1) {
                debug_log_set_enabled(g_app.cfg.debugLog == 0);
                config_save();
            }
        }
    } else if (m == 33) {
        nav_list(7, 8);
        if (touched_row >= 0 && touched_row < 7) s_sel = touched_row;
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
                s_data_confirm = false;
                g_app.cfg.useRetroFlowArt = 1 - g_app.cfg.useRetroFlowArt;
                config_save();
                rf_clear_dir_cache();
                if (g_app.cfg.useRetroFlowArt) {
                    scanner_backfill_psp_disc_ids();
                }
                for (int t = 0; t < 48; t++) {
                    for (int i = 0; i < g_app.by_apptype[t].count; i++) {
                        scanner_resolve_artwork_paths(&g_app.by_apptype[t].items[i]);
                    }
                }
                cache_rebuild_all_and_favorites();
                cache_rebuild_active_list();
                art_index_mark_stale();
                ui_invalidate_art_caches();
                async_tex_clear_all();
                snprintf(s_data_msg, sizeof(s_data_msg),
                         g_app.cfg.useRetroFlowArt ? "RetroFlow art fallback enabled (read-only)."
                                                   : "RetroFlow art fallback disabled.");
            } else if (s_sel == 4) {
                s_data_confirm = false;
                char sum[256];
                rf_import_data(sum, sizeof(sum));
                ui_themed_alert("RetroFlow Import", sum);
            } else if (s_sel == 5) {
                s_data_confirm = false;
                if (!rf_is_installed()) {
                    ui_themed_alert("RetroFlow Copy", "RetroFlow folder not found at\nux0:/data/RetroFlow/.");
                } else if (ui_themed_confirm(lang_get(LK_Copy_RetroFlow_Art),
                                             "Copy missing covers & backgrounds from\nRetroFlow into ModernFlow?",
                                             lang_get(LK_Yes), lang_get(LK_No))) {
                    int copied = rf_copy_art_to_modernflow();
                    art_index_mark_stale();
                    ui_invalidate_art_caches();
                    async_tex_clear_all();
                    char cmsg[160];
                    snprintf(cmsg, sizeof(cmsg), "Copied %d art files to ModernFlow.\nExisting ModernFlow art was kept.", copied);
                    ui_themed_alert("RetroFlow Copy", cmsg);
                }
            } else if (s_sel == 6) {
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
                        ui_themed_alert("Backup Restored", "Backup restored. Reloading settings...");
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
    } else if (m == 38) {
        if (s_pin_flow_pending) {
            s_pin_set_valid = false;
            s_pin_flow_pending = false;
        }
        bool pin_set = get_cached_pin_set();
        int o = 1;
        int cnt = o + (pin_set ? 4 : 3);
        nav_list(cnt, 8);
        if (touched_row >= 0 && touched_row < cnt) s_sel = touched_row;
        if (s_sel >= cnt) s_sel = cnt - 1;
        if (input_cancel_pressed()) { back_to(3); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_sel == 0) { back_to(3); return; }
            int item = s_sel - o;
            if (item == 0) {
                ui_hidden_open_request();
            } else if (!pin_set) {
                if (item == 1) { ui_hidden_pin_set_flow(); s_pin_flow_pending = true; }
                else if (item == 2) { g_app.cfg.hiddenShortcut = 1 - g_app.cfg.hiddenShortcut; config_save(); }
            } else {
                if (item == 1) { ui_hidden_pin_change_flow(); s_pin_flow_pending = true; }
                else if (item == 2) { ui_hidden_pin_remove_flow(); s_pin_flow_pending = true; }
                else if (item == 3) { g_app.cfg.hiddenShortcut = 1 - g_app.cfg.hiddenShortcut; config_save(); }
            }
        }
    }
}
static void draw_menu3(bool is_preview, int sel) {
    int o = page_has_back_row(3) ? 1 : 0;
    int cnt = o + 7;
    mskin_begin_page(3, lang_get(LK_Page_Library_Categories), sel, cnt, s_menu2_last, is_preview);
    char start_lbl[96];
    snprintf(start_lbl, sizeof(start_lbl), "%s",
             (g_app.cfg.startCategory == 50) ? lang_get(LK_Last_Played_Game) : cat_get_label(g_app.cfg.startCategory));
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
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Hidden_Games), get_cached_pin_set() ? "PIN" : NULL, sel == r, NULL, false); r++;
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
    bool has_clean_opts = (st == VIEW_PSISH || st == VIEW_XISH);
    int base_sz = has_edges ? 9 : 8;
    int reset_item = base_sz + (has_clean_opts ? 5 : 2);
    int cnt = o + reset_item + 1;
    int tv[20];
    mskin_begin_page(4, lang_get(LK_Page_Theme_Appearance), sel, (st == VIEW_CARTRIDGE) ? (o + 8) : (o + theme_rows(st, reset_item, tv)), s_menu2_last, is_preview);
    const char *lbls[20];
    char vals[20][128];
    bool is_dd[20];
    for (int i = 0; i < 20; i++) { lbls[i] = ""; vals[i][0] = '\0'; is_dd[i] = false; }
    int r = 0;
    if (o) {
        lbls[r] = lang_get(LK_Back_Chevron);
        r++;
    }
    if (st == VIEW_CARTRIDGE) {
        lbls[r] = lang_get(LK_Theme_Style_colon);
        snprintf(vals[r], 128, "%s", view_style_name(st));
        is_dd[r] = true; r++;
        lbls[r] = lang_get(LK_Theme_Mode_colon);
        snprintf(vals[r], 128, "%s", cart_theme_mode_name(g_app.cfg.cartThemeMode));
        is_dd[r] = true; r++;
        lbls[r] = lang_get(LK_Background_Pattern_colon);
        snprintf(vals[r], 128, "%s", cart_pattern_name(g_app.cfg.cartPattern));
        is_dd[r] = true; r++;
        lbls[r] = lang_get(LK_Pattern_Opacity_colon);
        snprintf(vals[r], 128, "%d%%", g_app.cfg.cartPatOpacity);
        is_dd[r] = true; r++;
        lbls[r] = lang_get(LK_Vignette_colon);
        snprintf(vals[r], 128, "%d%%", g_app.cfg.cartVignette);
        is_dd[r] = true; r++;
        lbls[r] = lang_get(LK_Cartridge_Size_colon);
        snprintf(vals[r], 128, "%s", cover_size_name(g_app.cfg.coverSize[VIEW_CARTRIDGE]));
        is_dd[r] = true; r++;
        lbls[r] = lang_get(LK_Selected_Cartridge_Size_colon);
        snprintf(vals[r], 128, "%s", focus_zoom_name(g_app.cfg.focusZoom[VIEW_CARTRIDGE]));
        is_dd[r] = true; r++;
        lbls[r] = lang_get(LK_Reset_Theme_colon);
        snprintf(vals[r], 128, "%s", s_reset_armed ? "Press Select again to confirm" : "Select to reset");
        r++;
        cnt = r;
        for (int i = 0; i < cnt; i++) {
            if (is_dd[i]) mskin_mark_dropdown();
            mskin_draw_row(i, 92.0f + (float)i * 47.0f, lbls[i], vals[i], sel == i, NULL, false);
        }
        if (!is_preview) {
            mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
            mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
            mskin_end_page(8, 0, cnt);
        }
        return;
    }
    lbls[r] = lang_get(LK_Theme_Style_colon);
    snprintf(vals[r], 128, "%s", view_style_name(st));
    is_dd[r] = true; r++;
    lbls[r] = lang_get(LK_Background_Mode_colon);
    snprintf(vals[r], 128, "%s", g_app.cfg.viewBgMode[st] ? "Custom Background" : "Game Art");
    r++;
    lbls[r] = lang_get(LK_Background_Transition_colon);
    snprintf(vals[r], 128, "%s", bg_trans_name(g_app.cfg.bgTransition));
    is_dd[r] = true; r++;
    lbls[r] = lang_get(LK_Custom_Background_colon);
    int wi = g_app.cfg.viewWall[st];
    if (wi <= 0) snprintf(vals[r], 128, "%s", lang_get(LK_Off));
    else if (wi - 1 < g_app.wallpaper_count) snprintf(vals[r], 128, "%s", g_app.wallpapers[wi - 1].display_name);
    is_dd[r] = true; r++;
    lbls[r] = lang_get(LK_Theme_Color_colon);
    int tc = config_active_view_theme_color();
    snprintf(vals[r], 128, "%s", (tc >= 0 && tc < MF_COLOR_WHEEL_COUNT) ? COLOR_WHEEL_NAMES[tc] : "Grey");
    is_dd[r] = true; r++;
    lbls[r] = lang_get(LK_Panel_Color_colon);
    snprintf(vals[r], 128, "%s", panel_color_name(config_active_view_panel_color()));
    is_dd[r] = true; r++;
    lbls[r] = lang_get(LK_Highlight_Color_colon);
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
    lbls[r] = "Cover Size: ";
    snprintf(vals[r], 128, "%s", (st == VIEW_CARTRIDGE) ? "Cartridge (fixed)" : cover_size_name(g_app.cfg.coverSize[st]));
    is_dd[r] = (st != VIEW_CARTRIDGE); r++;
    lbls[r] = "Highlight Zoom: ";
    snprintf(vals[r], 128, "%s", (st == VIEW_CARTRIDGE) ? "Cartridge (fixed)" : focus_zoom_name(g_app.cfg.focusZoom[st]));
    is_dd[r] = (st != VIEW_CARTRIDGE); r++;
    if (has_clean_opts) {
        lbls[r] = "Show Recently Played: ";
        snprintf(vals[r], 128, "%s", on_off(st == VIEW_PSISH ? g_app.cfg.ps5ShowRecent : g_app.cfg.xishShowRecent));
        r++;
        lbls[r] = "Show Button Hints: ";
        snprintf(vals[r], 128, "%s", on_off(st == VIEW_PSISH ? g_app.cfg.ps5ShowFooterHints : g_app.cfg.xishShowFooterHints));
        r++;
        lbls[r] = "Show Game Counter: ";
        snprintf(vals[r], 128, "%s", on_off(st == VIEW_PSISH ? g_app.cfg.ps5ShowGameCount : g_app.cfg.xishShowGameCount));
        r++;
    }
    lbls[r] = "Reset Theme: ";
    snprintf(vals[r], 128, "%s", s_reset_armed ? "Press Select again to confirm" : "Select to reset");
    r++;
    int vis[20];
    int nvis = theme_rows(st, reset_item, vis);
    for (int i = 0; i < nvis; i++) {
        int from = o + vis[i];
        if (from == o + i) continue;
        lbls[o + i] = lbls[from];
        memcpy(vals[o + i], vals[from], sizeof(vals[0]));
        is_dd[o + i] = is_dd[from];
    }
    cnt = o + nvis;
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
    bool cart_theme = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    int cnt = o + 8 + (cart_theme ? 1 : 0);
    mskin_begin_page(5, lang_get(LK_Artwork), sel, cnt, s_menu2_last, is_preview);
    char dlval[64];
    const char *dl_lbl = (s_dl_mode == 0) ? lang_get(LK_All)
                       : ((s_dl_mode == 1) ? lang_get(LK_Covers)
                       : ((s_dl_mode == 2) ? lang_get(LK_Backgrounds)
                       : ((s_dl_mode == 3) ? "Logos"
                       : ((s_dl_mode == 6) ? "Cartridge Art" : "Extra Wallpapers"))));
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
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "HD Backgrounds", on_off(g_app.cfg.hdBackgrounds), sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Build Fast Cache", NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Flush Downloaded Cache", NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Set_Default_Category_Art), NULL, sel == r, NULL, false); r++;
    if (cart_theme) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Set default cartridge art", NULL, sel == r, NULL, false); r++;
    }
    if (!is_preview) {
        if (mskin_dd_is_multi_menu(5)) {
            mskin_add_footer(g_ui_assets.btn_o, lang_get(LK_Cancel));
            mskin_add_footer(g_ui_assets.btn_start, "Confirm");
            mskin_add_footer(g_ui_assets.btn_x, "Toggle");
        } else {
            mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
            mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        }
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
static void settings_ink_colors(unsigned int *pri, unsigned int *mut) {
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        CartThemePalette cp;
        ui_cart_palette(&cp);
        if (pri) *pri = cp.ink_primary;
        if (mut) *mut = cp.ink_muted;
    } else {
        if (pri) *pri = gfx_rgba(255, 255, 255, 255);
        if (mut) *mut = gfx_rgba(190, 196, 206, 255);
    }
}
static void draw_menu12(bool is_preview, int sel) {
    int o = page_has_back_row(12) ? 1 : 0;
    bool mus = (g_app.cfg.setMusic != 0);
    bool snd = (g_app.cfg.setSounds != 0);
    int cnt = o + (mus ? 4 : 3) + (snd ? 2 : 0);
    if (sel >= cnt) sel = cnt - 1;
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
    if (snd) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Theme UI Sounds:", on_off(g_app.cfg.themeUiSounds), sel == r, NULL, false); r++;
        int vpct = g_app.cfg.sfxVolume;
        if (vpct < 10) vpct = 70;
        if (vpct > 100) vpct = 100;
        vpct = (vpct / 10) * 10;
        char vstr[16];
        snprintf(vstr, sizeof(vstr), "%d%%", vpct);
        float ry = 92.0f + (float)r * 47.0f;
        mskin_draw_row(r, ry, "UI Sound Volume:", vstr, sel == r, NULL, false);
        if (!is_preview) {
            float hx0, hx1; mskin_content_x(&hx0, &hx1);
            unsigned int ip, im; settings_ink_colors(&ip, &im);
            unsigned int accent = ip;
            int st = g_app.cfg.ps5ViewStyle;
            if (st == VIEW_NSWISH) accent = ui_nsw_hl(255);
            else if (st == VIEW_XISH) accent = ui_xbox_hl(255);
            else if (st == VIEW_DECKISH || st == VIEW_FLIXISH) accent = ui_steam_hl(255);
            else if (st == VIEW_PSISH) accent = ui_ps5_hl(255);
            float sw = 140.0f;
            float sx0 = hx1 - sw - 74.0f;
            float sy_mid = ry - g_mskin.scroll + 13.5f;
            float sh = 6.0f;
            float frac = (float)(vpct - 10) / 90.0f;
            float fw = sw * frac;
            gfx_draw_rounded_rect(sx0, sy_mid - sh * 0.5f, sw, sh, 3.0f, ui_alpha_mul(im, 0.35f));
            if (fw > 2.0f) gfx_draw_rounded_rect(sx0, sy_mid - sh * 0.5f, fw, sh, 3.0f, (sel == r) ? accent : ip);
            gfx_draw_circle(sx0 + fw, sy_mid, (sel == r) ? 7.0f : 5.5f, (sel == r) ? accent : ip);
        }
        r++;
    }
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}
static void draw_menu19(bool is_preview, int sel, int scroll) {
    (void)scroll;
    int o = page_has_back_row(19) ? 1 : 0;
    int cnt = o + 8;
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
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Username_colon), g_app.cfg.username, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Default_Apps), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Plugins), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Data_and_Backup), NULL, sel == r, NULL, false); r++;
    mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Debug_log), NULL, sel == r, NULL, false); r++;
    if (!is_preview) {
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
}
static void draw_menu7(bool is_preview, int sel) {
    int o = page_has_back_row(7) ? 1 : 0;
    int cnt = o + 6;
    mskin_begin_page(7, lang_get(LK_Page_Help_About), sel, cnt, s_menu2_last, is_preview);
    int r = 0;
    if (o) {
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, sel == r, NULL, false);
        r++;
    }
    for (int g = 1; g <= 7; g++) {
        if (g == 2) continue;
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
            int pc = sys_install_vpk_percent();
            snprintf(busy, sizeof(busy), "%s... %s %d%%", lang_get(LK_RETROLNCR_Install),
                     pc < 60 ? "Extracting" : (pc < 75 ? "Preparing" : "Installing"), pc);
            gfx_fill_rect(60.0f, 430.0f, 840.0f, 62.0f, gfx_rgba(12, 16, 24, 240));
            gfx_draw_text_center(480.0f, 436.0f, 19, gfx_rgba(255, 255, 255, 255), busy);
            gfx_fill_rect(90.0f, 472.0f, 780.0f, 8.0f, gfx_rgba(255, 255, 255, 40));
            gfx_fill_rect(90.0f, 472.0f, 780.0f * (float)pc / 100.0f, 8.0f, gfx_rgba(74, 178, 255, 255));
        }
    } else if (m == 7) {
        draw_menu7(false, s_sel);
    } else if (m == 8) {
        bool is_psp = (cur_rom_apptype() == 2);
        char sname_buf[128];
        const char *sname = lang_get(LK_Auto_Detect_Subfolders);
        if (s_rom_sys_idx >= 0 && s_rom_sys_idx < s_rom_cnt) {
            format_rom_sys_label(s_rom_types[s_rom_sys_idx], sname_buf, sizeof(sname_buf));
            sname = sname_buf;
        }
        const char *rkey = cur_rom_dir_key();
        char dirs[MF_MAX_DIRS_PER_SYS][512];
        int ndirs = is_psp ? get_psp_adrenaline_display_dirs(dirs, MF_MAX_DIRS_PER_SYS)
                           : (rkey ? sys_get_rom_dirs_list(rkey, dirs, MF_MAX_DIRS_PER_SYS) : 0);
        int tot = is_psp ? (3 + ndirs) : (4 + ndirs);
        mskin_begin_page(8, lang_get(LK_Game_directories), s_sel, tot, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_mark_dropdown();
        mskin_draw_row(1, 139.0f, "System:", sname, s_sel == 1, NULL, false);
        float px0, px1;
        mskin_content_x(&px0, &px1);
        unsigned int pfs = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? 20 : 22;
        float pmax = (px1 - px0) - 96.0f;
        if (is_psp) {
            for (int i = 0; i < ndirs; i++) {
                int r = 2 + i;
                char disp[512];
                fit_dir_path_left(dirs[i], pfs, pmax, disp, sizeof(disp));
                mskin_draw_row(r, 92.0f + (float)r * 47.0f, disp, NULL, s_sel == r,
                               g_ui_assets.fb_folder_closed, true);
            }
            mskin_draw_row(2 + ndirs, 92.0f + (float)(2 + ndirs) * 47.0f, lang_get(LK_Rescan), NULL,
                           s_sel == 2 + ndirs, NULL, false);
            draw_rom_dir_sys_note(92.0f + (float)(3 + ndirs) * 47.0f - 4.0f);
            mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
            if (s_sel == 0 || s_sel == 1 || s_sel == 2 + ndirs) {
                mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
            }
        } else {
            mskin_draw_row(2, 186.0f, lang_get(LK_Add_folder), NULL, s_sel == 2,
                           g_ui_assets.fb_folder_open, ndirs >= MF_MAX_DIRS_PER_SYS);
            for (int i = 0; i < ndirs; i++) {
                int r = 3 + i;
                char disp[512];
                fit_dir_path_left(dirs[i], pfs, pmax, disp, sizeof(disp));
                mskin_draw_row(r, 92.0f + (float)r * 47.0f, disp, NULL, s_sel == r,
                               g_ui_assets.fb_folder_closed, false);
            }
            mskin_draw_row(3 + ndirs, 92.0f + (float)(3 + ndirs) * 47.0f, lang_get(LK_Rescan), NULL,
                           s_sel == 3 + ndirs, NULL, false);
            draw_rom_dir_sys_note(92.0f + (float)(4 + ndirs) * 47.0f - 4.0f);
            mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
            mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
            if (s_sel >= 3 && s_sel < 3 + ndirs) {
                mskin_add_footer(g_ui_assets.btn_triangle, lang_get(LK_Remove_word));
            }
        }
        mskin_end_page(8, 0, tot);
    } else if (m == 9) {
        if (!s_drive_probed) probe_drive_parts();
        mskin_begin_page(9, lang_get(LK_Game_directories), s_sel, 7, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Home), NULL, s_sel == 0, NULL, false);
        for (int i = 0; i < 6; i++) {
            mskin_draw_row(i + 1, 139.0f + (float)i * 47.0f, k_drive_parts[i], NULL, s_sel == i + 1,
                           g_ui_assets.setting_icon[SET_IC_SCANNING], !s_drive_exists[i]);
        }
        draw_rom_dir_sys_note(139.0f + 6.0f * 47.0f + 4.0f);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 7);
    } else if (m == 10) {
        mskin_begin_page(10, lang_get(LK_Game_directories), s_sel, 2, s_menu2_last, false);
        {
            float tx0, tx1; mskin_content_x(&tx0, &tx1);
            unsigned int ip, im; settings_ink_colors(&ip, &im);
            gfx_draw_text_clipped(tx0 + 8.0f, 94.0f, tx1 - tx0 - 16.0f, 18, im, lang_get(LK_Directory_not_found));
        }
        mskin_draw_row(1, 139.0f, s_not_found_msg[0] ? s_not_found_msg : "...", NULL, true, NULL, false);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_end_page(8, 0, 2);
    } else if (m == 11) {
        int dir_cnt = 0;
        for (int i = 0; i < s_browser_count; i++) if (s_browser_ents[i].is_dir) dir_cnt++;
        int tot = dir_cnt + 2;
        mskin_begin_page(11, lang_get(LK_Game_directories), s_sel, tot, s_menu2_last, false);
        {
            float px0, px1;
            mskin_content_x(&px0, &px1);
            unsigned int pfs = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? 20 : 22;
            const char *use_lbl = lang_get(LK_Use_this_directory);
            float pmax = (px1 - px0) - 48.0f;
            float rem_w = pmax - (float)gfx_text_width(use_lbl, pfs) - (float)gfx_text_width(": ", pfs);
            if (rem_w < 60.0f) rem_w = 60.0f;
            char disp[512], use_row[600];
            fit_dir_path_left(s_browser_path, pfs, rem_w, disp, sizeof(disp));
            snprintf(use_row, sizeof(use_row), "%s: %s", use_lbl, disp);
            mskin_draw_row(0, 92.0f, use_row, NULL, s_sel == 0, NULL, false);
        }
        mskin_draw_row(1, 139.0f, "..", NULL, s_sel == 1, g_ui_assets.fb_folder_open, false);
        int di = 0;
        for (int j = 0; j < s_browser_count; j++) {
            if (!s_browser_ents[j].is_dir) continue;
            int idx = di + 2;
            di++;
            mskin_draw_row(idx, 92.0f + (float)idx * 47.0f, s_browser_ents[j].name, NULL, s_sel == idx, g_ui_assets.fb_folder_closed, false);
        }
        if (tot <= 6) {
            draw_rom_dir_sys_note(92.0f + (float)tot * 47.0f - 4.0f);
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
        float hx0, hx1; mskin_content_x(&hx0, &hx1);
        float hw = hx1 - hx0 - 16.0f;
        if (hw < 180.0f) hw = 180.0f;
        unsigned int hip, him; settings_ink_colors(&hip, &him);
        float cy_off = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? 30.0f : 0.0f;
        float ytxt = 144.0f + cy_off;
        if (m == 18) {
            snprintf(val, sizeof(val), "ModernFlow v" MF_APP_VERSION " Native C  |  Sounds %s",
                     g_app.cfg.setSounds ? "On" : "Off");
            gfx_draw_text_clipped(hx0 + 8.0f, 144.0f + cy_off, hw, 18, hip, val);
            ytxt = 178.0f + cy_off;
        }
        gfx_draw_text_wrapped(hx0 + 8.0f, ytxt, hw, 22.0f, 16, him, lang_guide_content(gi), 12);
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
        {
            float cx0, cx1; mskin_content_x(&cx0, &cx1);
            unsigned int cip, cim; settings_ink_colors(&cip, &cim);
            gfx_draw_text_clipped(cx0 + 8.0f, 421.0f, cx1 - cx0 - 16.0f, 16, cim, lang_get(LK_Star_Recommended_core));
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 6);
    } else if (m == 37) {
        int cnt37 = s_dcat_n + 1;
        char title37[96];
        snprintf(title37, sizeof(title37), "Set default %s", dcat_kind_name(s_dcat_kind));
        mskin_begin_page(37, title37, s_sel, cnt37, s_menu2_last, false);
        for (int r = 0; r < cnt37; r++) {
            float y = 92.0f + (float)r * 47.0f;
            if (r == 0) {
                mskin_draw_row(0, y, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
            } else {
                const DcatRow *dr = &s_dcat[r - 1];
                char val[64];
                if (dr->cur == -1) snprintf(val, sizeof(val), "Mixed");
                else snprintf(val, sizeof(val), "%s", dcat_src_label(dr->cur));
                mskin_mark_dropdown();
                mskin_draw_row(r, y, cat_get_label(dr->showcat), val, s_sel == r, NULL, false);
            }
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt37);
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
        mskin_begin_page(31, lang_get(LK_Default_Apps), s_sel, 4, s_menu2_last, false);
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
        static const char *sub_desc[6] = {
            "Reopens the launcher after you close a game.",
            "Opens the launcher when the Vita starts.",
            "Opens your chosen launcher when a game or app closes.",
            "Brings the launcher back when a game closes.",
            "Shows a black screen on the way back. Needs Vita Auto Launcher.",
            "Tracks your play time. Works with any setup."
        };
        static const char *col_title[3] = { "Modernflow", "Return to Launcher", "Vita Auto Launcher" };
        static const char *col_sub[3] = { "Bundled", "External app", "External app" };
        int st = g_app.cfg.ps5ViewStyle;
        bool is_cart = (st == VIEW_CARTRIDGE);
        bool is_flix = (st == VIEW_FLIXISH);
        bool is_xish = (st == VIEW_XISH);
        bool is_ns   = (st == VIEW_NSWISH);
        bool is_dk   = (st == VIEW_DECKISH);
        CartThemePalette cp;
        if (is_cart) ui_cart_palette(&cp);
        unsigned int ink_pri = is_cart ? cp.ink_primary : gfx_rgba(255, 255, 255, 255);
        unsigned int ink_mut = is_cart ? cp.ink_muted : gfx_rgba(170, 176, 186, 255);
        unsigned int ink_dim = is_cart ? ui_alpha_mul(cp.ink_muted, 0.7f) : gfx_rgba(120, 124, 132, 255);
        unsigned int accent  = is_cart ? cp.pill_bg
                             : is_flix ? ui_steam_accent(255)
                             : is_ns   ? gfx_rgba(0, 255, 197, 255)
                             : ui_theme_color(240);
        unsigned int on_col  = (is_cart && !cp.is_dark) ? gfx_rgba(32, 138, 60, 255) : gfx_rgba(90, 215, 110, 255);
        unsigned int col_bg  = is_cart ? (cp.surface_alt | 0xFF000000U)
                             : is_flix ? gfx_rgba(24, 27, 34, 255)
                             : is_dk   ? gfx_rgba(32, 36, 44, 255)
                             : is_xish ? gfx_rgba(38, 38, 38, 255)
                             : is_ns   ? gfx_rgba(54, 54, 54, 255)
                             : gfx_rgba(24, 28, 38, 255);
        unsigned int col_bd  = is_cart ? cp.surface_border
                             : is_flix ? gfx_rgba(48, 54, 68, 255)
                             : gfx_rgba(255, 255, 255, 55);
        unsigned int card_bg = is_cart ? (cp.surface_bg | 0xFF000000U)
                             : is_flix ? gfx_rgba(30, 34, 44, 255)
                             : is_dk   ? gfx_rgba(44, 48, 58, 255)
                             : is_xish ? gfx_rgba(46, 46, 46, 255)
                             : is_ns   ? gfx_rgba(62, 62, 62, 255)
                             : gfx_rgba(34, 38, 50, 255);
        unsigned int card_sel_bg = is_cart ? (cp.pill_bg | 0xFF000000U)
                                 : is_flix ? gfx_rgba(44, 52, 68, 255)
                                 : is_dk   ? gfx_rgba(78, 84, 94, 255)
                                 : is_xish ? gfx_rgba(66, 66, 66, 255)
                                 : is_ns   ? gfx_rgba(76, 76, 76, 255)
                                 : gfx_rgba(52, 62, 82, 255);
        unsigned int card_on_bg  = (is_cart && !cp.is_dark) ? gfx_rgba(232, 246, 236, 255) : gfx_rgba(30, 60, 38, 255);
        unsigned int sel_bd      = is_cart ? cp.pill_bg : accent;
        int cr = is_xish ? 0 : (is_cart ? 10 : 8);
        int cr_outer = is_xish ? 0 : 12;
        mskin_begin_page(32, lang_get(LK_Plugins), s_sel, PS_COUNT, s_menu2_last, false);
        float x0, x1;
        mskin_content_x(&x0, &x1);
        const float gap = 10.0f;
        const float cy = is_cart ? 112.0f : 82.0f;
        const float colh = is_cart ? 196.0f : 222.0f;
        const float subh = is_cart ? 54.0f : 62.0f;
        float cw = (x1 - x0 - 2.0f * gap) / 3.0f;
        for (int c = 0; c < 3; c++) {
            float cx = x0 + (float)c * (cw + gap);
            int first = (c == 0) ? PS_MFR : (c == 1) ? PS_RTL : PS_VAL;
            int n = (c == 1) ? 1 : 2;
            bool any = false;
            for (int i = 0; i < n; i++) any = any || s_want[first + i];
            unsigned int outer_bd = any ? on_col : col_bd;
            float obt = any ? 2.0f : 1.0f;
            gfx_draw_rounded_rect(cx - obt, cy - obt, cw + 2.0f * obt, colh + 2.0f * obt, (float)cr_outer + obt, outer_bd);
            gfx_draw_rounded_rect(cx, cy, cw, colh, (float)cr_outer, col_bg);
            gfx_draw_text_clipped(cx + 12.0f, cy + 8.0f, cw - 24.0f, 17, ink_pri, col_title[c]);
            gfx_draw_text_clipped(cx + 12.0f, cy + 28.0f, cw - 24.0f, 13, ink_mut, col_sub[c]);
            for (int i = 0; i < n; i++) {
                int k = first + i;
                float sx = cx + 8.0f, sy = cy + 48.0f + (float)i * (subh + 6.0f), sw = cw - 16.0f;
                bool can_tog = ps_can_toggle(k);
                bool on = s_want[k] && can_tog;
                bool sel = (s_sel == k) && can_tog;
                unsigned int bg = sel ? card_sel_bg : (on ? card_on_bg : card_bg);
                unsigned int bd = sel ? sel_bd : (on ? on_col : col_bd);
                float bt = sel ? 2.0f : 1.0f;
                gfx_draw_rounded_rect(sx - bt, sy - bt, sw + 2.0f * bt, subh + 2.0f * bt, (float)cr + bt, bd);
                gfx_draw_rounded_rect(sx, sy, sw, subh, (float)cr, bg);
                unsigned int tc = !can_tog ? ink_dim : ((is_cart && sel) ? cp.pill_text : (on ? on_col : ink_pri));
                unsigned int dc = !can_tog ? ink_dim : ((is_cart && sel) ? ui_alpha_mul(cp.pill_text, 0.82f) : ink_mut);
                float bx = sx + 8.0f, by = sy + 8.0f;
                unsigned int chk = !can_tog ? ink_dim : ((is_cart && sel) ? cp.pill_text : (on ? on_col : tc));
                gfx_draw_rounded_rect(bx, by, 16.0f, 16.0f, 3.0f, chk);
                gfx_draw_rounded_rect(bx + 2.0f, by + 2.0f, 12.0f, 12.0f, 2.0f, bg);
                if (on) for (int t = 0; t < 2; t++) {
                    gfx_draw_line(bx + 3.5f, by + 8.0f + t, bx + 6.5f, by + 11.0f + t, chk);
                    gfx_draw_line(bx + 6.5f, by + 11.0f + t, bx + 12.5f, by + 4.5f + t, chk);
                }
                const char *badge = !can_tog ? lang_get(LK_Not_Installed) : (on ? lang_get(LK_Applied) : lang_get(LK_Available));
                unsigned int bcol = !can_tog ? ink_dim : ((is_cart && sel) ? cp.pill_text : (on ? on_col : accent));
                gfx_draw_text_clipped(sx + 32.0f, sy + 5.0f, sw - 40.0f, 14, tc, s_ps_name[k]);
                gfx_draw_text_wrapped(sx + 32.0f, sy + 21.0f, sw - 40.0f, 12.0f, 10, dc, sub_desc[k], 1);
                gfx_draw_text_clipped(sx + 32.0f, sy + subh - 15.0f, sw - 40.0f, 11, bcol, badge);
                if (can_tog) mskin_add_hit((int)sx, (int)sy, (int)(sx + sw), (int)(sy + subh), k);
            }
            if (c == 1 || c == 2) {
                int cfg_id = (c == 1) ? PS_CFG_RTL : PS_CFG_VAL;
                bool has_app = (find_plugin_app_id((c == 1) ? PS_RTL : PS_VAL) != NULL);
                bool csel = (s_sel == cfg_id) && has_app;
                float cbx = cx + 8.0f, cbw = cw - 16.0f, cbh = 24.0f;
                float cby = cy + colh - cbh - 8.0f;
                unsigned int cbg = csel ? (is_cart ? cp.pill_bg : card_sel_bg) : card_bg;
                unsigned int cbd = csel ? sel_bd : col_bd;
                unsigned int cfg = !has_app ? ink_dim : ((is_cart && csel) ? cp.pill_text : ink_pri);
                float cbt = csel ? 2.0f : 1.0f;
                gfx_draw_rounded_rect(cbx - cbt, cby - cbt, cbw + 2.0f * cbt, cbh + 2.0f * cbt, (float)cr + cbt, cbd);
                gfx_draw_rounded_rect(cbx, cby, cbw, cbh, (float)cr, cbg);
                const char *clbl = has_app ? lang_get(LK_Configure_App) : lang_get(LK_App_Not_Installed);
                int ctw = gfx_text_width(clbl, 12);
                gfx_draw_text(floorf(cbx + (cbw - (float)ctw) * 0.5f + 0.5f),
                              floorf(cby + (cbh - 12.0f * 1.15f) * 0.5f + 0.5f),
                              12, cfg, clbl);
                if (has_app) mskin_add_hit((int)cbx, (int)cby, (int)(cbx + cbw), (int)(cby + cbh), cfg_id);
            }
        }
        {
            float ty = cy + colh + 8.0f, th = is_cart ? 44.0f : 48.0f, tw = x1 - x0;
            bool on = s_want[PS_TRK], sel = (s_sel == PS_TRK);
            unsigned int bg = (is_cart && sel) ? card_sel_bg : (sel ? card_sel_bg : (on ? card_on_bg : card_bg));
            unsigned int bd = sel ? sel_bd : (on ? on_col : col_bd);
            float bt = sel ? 2.0f : 1.0f;
            gfx_draw_rounded_rect(x0 - bt, ty - bt, tw + 2.0f * bt, th + 2.0f * bt, (float)cr + bt, bd);
            gfx_draw_rounded_rect(x0, ty, tw, th, (float)cr, bg);
            unsigned int tc = (is_cart && sel) ? cp.pill_text : (on ? on_col : ink_pri);
            unsigned int dc = (is_cart && sel) ? ui_alpha_mul(cp.pill_text, 0.82f) : ink_mut;
            float bx = x0 + 12.0f, by = ty + 8.0f;
            gfx_draw_rounded_rect(bx, by, 16.0f, 16.0f, 3.0f, tc);
            gfx_draw_rounded_rect(bx + 2.0f, by + 2.0f, 12.0f, 12.0f, 2.0f, bg);
            if (on) for (int t = 0; t < 2; t++) {
                gfx_draw_line(bx + 3.5f, by + 8.0f + t, bx + 6.5f, by + 11.0f + t, tc);
                gfx_draw_line(bx + 6.5f, by + 11.0f + t, bx + 12.5f, by + 4.5f + t, tc);
            }
            gfx_draw_text(x0 + 38.0f, ty + 6.0f, 15, tc, s_ps_name[PS_TRK]);
            char line[128];
            snprintf(line, sizeof(line), "%s  [%s]", sub_desc[PS_TRK], on ? "Applied" : "Available");
            gfx_draw_text_clipped(x0 + 38.0f, ty + 25.0f, tw - 50.0f, 12, dc, line);
            mskin_add_hit((int)x0, (int)ty, (int)x1, (int)(ty + th), PS_TRK);
        }
        float ly = cy + colh + (is_cart ? 58.0f : 64.0f);
        gfx_draw_line(x0, ly, x1, ly, col_bd);
        char offs[160], ons[160];
        ps_change_list(false, offs, sizeof(offs));
        ps_change_list(true, ons, sizeof(ons));
        char info[360];
        info[0] = '\0';
        if (offs[0]) snprintf(info, sizeof(info), "Will turn off: %s", offs);
        if (ons[0]) { size_t n = strlen(info); snprintf(info + n, sizeof(info) - n, "%sWill turn on: %s", n ? "   " : "", ons); }
        if (s_plugin_msg[0]) snprintf(info, sizeof(info), "%s", s_plugin_msg);
        if (info[0]) gfx_draw_text_clipped(x0, ly + 8.0f, x1 - x0 - 200.0f, 14, s_plugin_msg[0] ? gfx_rgba(235, 110, 75, 255) : ink_pri, info);
        {
            float bw = 180.0f, bh = 34.0f, bx = x1 - bw, by = ly + 6.0f;
            bool sel = (s_sel == PS_APPLY);
            bool any = ps_pending() || plugins_reboot_needed();
            unsigned int bbg = sel ? (is_cart ? cp.pill_bg : card_sel_bg) : col_bg;
            unsigned int bbd = sel ? sel_bd : col_bd;
            unsigned int bfg = (is_cart && sel) ? cp.pill_text : (any ? ink_pri : ink_dim);
            float bt = sel ? 2.0f : 1.0f;
            gfx_draw_rounded_rect(bx - bt, by - bt, bw + 2.0f * bt, bh + 2.0f * bt, (float)cr + bt, bbd);
            gfx_draw_rounded_rect(bx, by, bw, bh, (float)cr, bbg);
            float tw = (float)gfx_text_width("Apply and restart", 16);
            gfx_draw_text(bx + (bw - tw) * 0.5f, by + 8.0f, 16, bfg, "Apply and restart");
            mskin_add_hit((int)bx, (int)by, (int)(bx + bw), (int)(by + bh), PS_APPLY);
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, (s_sel == PS_CFG_RTL || s_sel == PS_CFG_VAL) ? "Open App" : lang_get(LK_Select));
        if (s_sel == PS_RTL || s_sel == PS_CFG_RTL) mskin_add_footer(g_ui_assets.btn_triangle, "Options");
        mskin_end_page(8, 0, PS_COUNT);
    } else if (m == 35) {
        if (!s_rtl_cache_valid) {
            char cur[32];
            s_rtl_installed = plugin_is_enabled(MF_PLUGIN_RETURN);
            s_rtl_on = s_rtl_installed && rtl_get_int("enabled", 1) != 0 && rtl_launchers_has_self();
            snprintf(s_rtl_skip_lbl, sizeof(s_rtl_skip_lbl), "UP");
            if (rtl_config_get("skip_button", cur, sizeof(cur)) && cur[0]) snprintf(s_rtl_skip_lbl, sizeof(s_rtl_skip_lbl), "%s", cur);
            snprintf(s_rtl_delay_lbl, sizeof(s_rtl_delay_lbl), "%d ms", rtl_get_int("return_delay_ms", 1000));
            s_rtl_boot_on = rtl_config_get("autoboot", cur, sizeof(cur)) && cur[0];
            s_rtl_input_cancels = (rtl_get_int("input_cancels", 1) != 0);
            s_rtl_cache_valid = true;
        }
        bool installed = s_rtl_installed;
        bool on = s_rtl_on;
        const char *skip_lbl = s_rtl_skip_lbl;
        const char *delay_lbl = s_rtl_delay_lbl;
        bool boot_on = s_rtl_boot_on;
        bool dim = !installed;
        mskin_begin_page(35, "Return to Launcher", s_sel, 6, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_draw_row(1, 139.0f, "Return to Launcher", on ? lang_get(LK_On) : lang_get(LK_Off), s_sel == 1, NULL, false);
        mskin_draw_row(2, 186.0f, "Open at startup", boot_on ? lang_get(LK_On) : lang_get(LK_Off), s_sel == 2, NULL, dim);
        mskin_draw_row(3, 233.0f, "Skip button", skip_lbl, s_sel == 3, NULL, dim);
        mskin_draw_row(4, 280.0f, "Touch or press cancels", s_rtl_input_cancels ? lang_get(LK_On) : lang_get(LK_Off), s_sel == 4, NULL, dim);
        mskin_draw_row(5, 327.0f, "Return delay", delay_lbl, s_sel == 5, NULL, dim);
        {
            float rx0, rx1; mskin_content_x(&rx0, &rx1);
            unsigned int rip, rim; settings_ink_colors(&rip, &rim);
            if (s_plugin_msg[0]) {
                gfx_draw_text_wrapped(rx0 + 8.0f, 420.0f, rx1 - rx0 - 16.0f, 20.0f, 15, gfx_rgba(235, 110, 75, 255), s_plugin_msg, 2);
            } else {
                gfx_draw_text_wrapped(rx0 + 8.0f, 426.0f, rx1 - rx0 - 16.0f, 20.0f, 15, rim,
                                      lang_xo("Press X to change. Settings apply within 30 seconds."), 2);
            }
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 6);
    } else if (m == 36) {
        mskin_begin_page(36, lang_get(LK_Debug_log), s_sel, 2, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_draw_row(1, 139.0f, lang_get(LK_Debug_log_colon), on_off(g_app.cfg.debugLog), s_sel == 1, NULL, false);
        float dx0, dx1; mskin_content_x(&dx0, &dx1);
        float dw = dx1 - dx0 - 16.0f;
        if (dw < 180.0f) dw = 180.0f;
        unsigned int dip, dim; settings_ink_colors(&dip, &dim);
        float dy_off = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? 30.0f : 0.0f;
        char log_line[160];
        snprintf(log_line, sizeof(log_line), "%s%s", lang_get(LK_Log_file_prefix), debug_log_get_path());
        gfx_draw_text_clipped(dx0 + 8.0f, 204.0f + dy_off, dw, 16, dip, log_line);
        gfx_draw_text_wrapped(dx0 + 8.0f, 232.0f + dy_off, dw, 21.0f, 15, dim,
                              lang_get(LK_Debug_log_note), 4);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 2);
    } else if (m == 33) {
        mskin_begin_page(33, lang_get(LK_Data_and_Backup), s_sel, 7, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_sel == 0, NULL, false);
        mskin_draw_row(1, 139.0f, lang_get(LK_Backup_theme_settings), NULL, s_sel == 1, NULL, false);
        mskin_draw_row(2, 186.0f, lang_get(LK_Restore_theme_settings), NULL, s_sel == 2, NULL, false);
        mskin_draw_row(3, 233.0f, lang_get(LK_Use_RetroFlow_Art), on_off(g_app.cfg.useRetroFlowArt), s_sel == 3, NULL, false);
        mskin_draw_row(4, 280.0f, lang_get(LK_Import_RetroFlow_Data), NULL, s_sel == 4, NULL, false);
        mskin_draw_row(5, 327.0f, lang_get(LK_Copy_RetroFlow_Art), NULL, s_sel == 5, NULL, false);
        mskin_draw_row(6, 374.0f, s_data_confirm ? lang_xo("Press X again to DELETE ALL DATA") : lang_get(LK_Delete_all_data),
                       NULL, s_sel == 6, NULL, false);
        float dx0, dx1; mskin_content_x(&dx0, &dx1);
        float dw = dx1 - dx0 - 16.0f;
        if (dw < 180.0f) dw = 180.0f;
        unsigned int dip, dim; settings_ink_colors(&dip, &dim);
        if (g_app.cfg.useRetroFlowArt || (s_sel >= 3 && s_sel <= 5)) {
            gfx_draw_text_wrapped(dx0 + 8.0f, 430.0f, dw, 19.0f, 14, dim,
                                  "Reads art from ux0:/data/RetroFlow/. Use Copy to ModernFlow before deleting RetroFlow.", 2);
        } else if (s_data_msg[0]) {
            gfx_draw_text_wrapped(dx0 + 8.0f, 430.0f, dw, 19.0f, 15, dip, s_data_msg, 2);
        } else {
            char df_line[160];
            snprintf(df_line, sizeof(df_line), "%s%s/", lang_get(LK_Data_folder_prefix), MF_DATA_DIR);
            gfx_draw_text_clipped(dx0 + 8.0f, 434.0f, dw, 14, dim, df_line);
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 7);
    } else if (m == 34) {
        mskin_begin_page(34, "Choose a backup to restore", s_bak_sel, s_bak_count + 1, s_menu2_last, false);
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_bak_sel == 0, NULL, false);
        for (int bi = 0; bi < s_bak_count; bi++) {
            const char *txt = s_bak_list[bi].label;
            if (s_bak_confirm_kind == 1 && s_bak_confirm_idx == bi + 1) txt = lang_xo("Press X again to restore this one");
            else if (s_bak_confirm_kind == 2 && s_bak_confirm_idx == bi + 1) txt = "Press Square again to DELETE this backup";
            mskin_draw_row(bi + 1, 139.0f + (float)bi * 47.0f, txt, NULL, s_bak_sel == bi + 1, NULL, false);
        }
        char cnt_str[32];
        snprintf(cnt_str, sizeof(cnt_str), "%d / %d", s_bak_sel, s_bak_count);
        float bx0, bx1; mskin_content_x(&bx0, &bx1);
        unsigned int bip, bim; settings_ink_colors(&bip, &bim);
        int ctw = gfx_text_width(cnt_str, 18);
        gfx_draw_text(bx1 - (float)ctw, 45.0f, 18, bim, cnt_str);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, "Restore");
        mskin_add_footer(g_ui_assets.btn_square, "Delete");
        mskin_end_page(8, 0, s_bak_count + 1);
    } else if (m == 38) {
        bool pin_set = get_cached_pin_set();
        int cnt = 1 + (pin_set ? 4 : 3);
        if (s_sel >= cnt) s_sel = cnt - 1;
        mskin_begin_page(38, lang_get(LK_Hidden_Games), s_sel, cnt, s_menu2_last, false);
        int r = 0;
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, lang_get(LK_Back_Chevron), NULL, s_sel == r, NULL, false); r++;
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Open Hidden Games", NULL, s_sel == r, NULL, false); r++;
        if (!pin_set) {
            mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Set Hidden Games PIN", "Off", s_sel == r, NULL, false); r++;
        } else {
            mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Change Hidden Games PIN", "Set", s_sel == r, NULL, false); r++;
            mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Remove Hidden Games PIN", NULL, s_sel == r, NULL, false); r++;
        }
        mskin_draw_row(r, 92.0f + (float)r * 47.0f, "Hold L + R Shortcut", on_off(g_app.cfg.hiddenShortcut), s_sel == r, NULL, false); r++;
        float hx0, hx1; mskin_content_x(&hx0, &hx1);
        float hw = hx1 - hx0 - 16.0f;
        if (hw < 180.0f) hw = 180.0f;
        unsigned int hip, him; settings_ink_colors(&hip, &him);
        gfx_draw_text_wrapped(hx0 + 8.0f, 430.0f, hw, 19.0f, 14, him,
                              "PIN is stored in ux0:/data/ModernFlow/hidden_pin.txt for easy recovery.", 2);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, cnt);
    }
    mskin_dd_draw();
}
