#include "ui/menus_game.h"
#include "ui/menus_settings.h"
#include "ui/menus_skin.h"
#include "ui/ui_common.h"
#include "core/config.h"
#include "core/cache.h"
#include "core/cores.h"
#include "core/systems.h"
#include "core/plugins.h"
#include "core/lang.h"
#include "scanner/launcher.h"
#include "scanner/steamgrid.h"
#include "scanner/scanner.h"
#include "scanner/gamedesc.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_sys.h"
#include "platform/vita_net.h"
#include "platform/async_tex.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_gsel = 0;
static int s_gscroll = 0;
static int s_prev_gmenu = 0;
static int s_m20_parent = 1;

/* Menu 1 state (PSish/standard card & DECKish dk_det_run) */
static int  s_det_imgcat = 0;      /* 0=All, 1=Cover, 2=Background, 3=Logo */
static int  s_dk_art_row = 0;      /* 0=Download, 1=Cover Src, 2=BG Src, 3=Logo Src */
static int  s_dk_opt_row = 0;      /* Selected row inside DECKish OPTIONS tab */
static int  s_det_ovr_sel = 0;     /* 0..4 */
static int  s_dk_zone = 0;         /* 0=Action row (PLAY/Fav/Options), 1=Tabs, 2=Content */
static int  s_dk_act_col = 0;      /* 0=PLAY, 1=Favorite, 2=Options */
static int  s_dk_tab = 0;          /* 0=INFO, 1..3=ARTWORK/CATEGORY/OPTIONS */
static bool s_dk_behind = false;   /* Draw inactive dk_det_run behind Menus 20..23, 27 */

/* PSish full-page Details state (Left cover+Play, Centered Tab Pills + Content, Favorite Heart) */
static int  s_ps_zone = 0;         /* 0=Left Play pill, 1=Tab pills, 2=Tab content, 3=Favorite heart */
static int  s_ps_tab = 0;          /* 0=INFO, 1..3=ARTWORK/CATEGORY/OPTIONS */
static int  s_ps_tab_row = 0;      /* Row/pill inside active tab */
static int  s_ps_opt_scroll = 0;   /* Scroll offset inside PSish OPTIONS tab */
static bool s_ps_behind = false;   /* Draw inactive PSish details behind Options popup (m==20) & submenus */

/* Game details page is shared by PSish, XISH and NSWish. The skin changes the look:
   0 = PSish smoked glass, 1 = XISH flatter corners, 2 = NSWish flat Switch style. */
static bool det_ps5_style(void) {
    int st = g_app.cfg.ps5ViewStyle;
    return st == VIEW_PSISH || st == VIEW_XISH || st == VIEW_NSWISH;
}

static int det_skin(void) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st == VIEW_XISH) return 1;
    if (st == VIEW_NSWISH) return 2;
    return 0;
}

/* Corner radius of the details page. XISH is a little flatter, NSWish is near square. */
static int det_r(int r) {
    int sk = det_skin();
    if (sk == 1) return (r <= 4) ? r : (r * 3 + 2) / 5;
    if (sk == 2) return (r <= 0) ? 0 : ((r >= 10) ? 3 : 2);
    return r;
}

static bool s_art_pick_open   = false;
static int  s_art_pick_kind   = 0;
static int  s_art_pick_sel    = 0;
static int  s_art_pick_scroll = 0;
static int  s_art_pick_cnt    = 0;
static int  s_art_pick_srcs[12];
static char s_art_pick_paths[12][512];

static char s_cached_key[300] = "";
static char s_cached_ver[32] = "";
static char s_cached_size[32] = "";
static char s_cached_pt[64] = "";
static char s_cached_lp[64] = "";

/* Menu 20 dynamic rows */
typedef enum {
    M20_FAV = 0,
    M20_COMPAT,
    M20_RENAME,
    M20_HIDE,
    M20_ADD_COL,
    M20_REM_COL,
    M20_ADR_OPTS,
    M20_EMU_CORE,
    M20_DSVITA,
    M20_REM_RECENT,
    M20_UNINSTALL
} M20Action;

typedef struct {
    M20Action act;
    char label[128];
    int compat; /* >=0 for compat badge row */
} M20Row;

/* Menu 21 Adrenaline options */
static AdrenalineGameOpts s_adr_edit;

/* Menu 22 / 23 Collection pickers */
static int s_col_pick_idx = 0; /* 0 = New collection (Menu 22), 1.. = existing */
static int s_rem_col_indices[64];
static int s_rem_col_count = 0;
static int s_rem_pick_idx = 0;

/* Menu 24 / 26 Edit collections */
static int s_edit_col_idx = 0;
static int s_sort_col_idx = 0;
static bool s_sort_grabbed = false;

/* Menu 25 Filter / Category quick popup */
static int s_filter_pick = 0; /* 0..4 */

/* Menu 27 Per-game core selector */
static int s_gcore_idx = 0; /* 0 = Use Global, 1..acnt = avail[idx-1] */

static GameEntry *focused_game_mut(void) {
    if (g_app.active_view_list.count <= 0 || g_app.selected_index >= g_app.active_view_list.count) return NULL;
    return &g_app.active_view_list.items[g_app.selected_index];
}

static bool can_override_category(const GameEntry *g) {
    return (g != NULL);
}

static bool can_uninstall_game(const GameEntry *g) {
    if (!g || g->is_cartridge) return false;
    int def_t = g->app_type_default;
    if (def_t == 0 && g->app_type != 0 && config_get_override_apptype(g->name) < 0) {
        def_t = g->app_type;
    }
    if (def_t == 42) return false; /* System Apps */
    if (strncmp(g->name, "NPXS", 4) == 0 || strcmp(g->name, "MODFLWC01") == 0) return false;
    if (strncmp(g->game_path, "vs0:", 4) == 0 || strncmp(g->game_path, "gro0:", 5) == 0) return false;
    if (!g->game_path[0] || strlen(g->game_path) < 10) return false;
    return true;
}

static void gback(int parent);

static bool perform_uninstall_game(const GameEntry *g) {
    if (!can_uninstall_game(g)) return false;

    GameEntry copy = *g;
    int def_t = copy.app_type_default;
    if (def_t == 0 && copy.app_type != 0 && config_get_override_apptype(copy.name) < 0) {
        def_t = copy.app_type;
    }
    const char *title = copy.apptitle[0] ? copy.apptitle : copy.name;

    char prompt[384];
    snprintf(prompt, sizeof(prompt),
             "Uninstall \"%s\"?\n\nThis will permanently remove the game from your PS Vita.",
             title);
    if (!input_msg_confirm(prompt)) return false;

    bool is_pkg = (strncmp(copy.game_path, "ux0:/app/", 9) == 0 ||
                   strncmp(copy.game_path, "ux0:/psm/", 9) == 0 ||
                   def_t == 0 || def_t == 1 || def_t == 39);

    bool ok = false;
    int rc = 0;
    sys_lock_home_button();
    if (is_pkg) {
        char tid[32] = "";
        if (strncmp(copy.game_path, "ux0:/app/", 9) == 0) {
            const char *s = copy.game_path + 9;
            size_t j = 0;
            while (s[j] && s[j] != '/' && j + 1 < sizeof(tid)) { tid[j] = s[j]; j++; }
            tid[j] = '\0';
        } else if (strncmp(copy.game_path, "ux0:/psm/", 9) == 0) {
            const char *s = copy.game_path + 9;
            size_t j = 0;
            while (s[j] && s[j] != '/' && j + 1 < sizeof(tid)) { tid[j] = s[j]; j++; }
            tid[j] = '\0';
        }
        if (strlen(tid) != 9) snprintf(tid, sizeof(tid), "%s", copy.name);
        ok = sys_uninstall_app(tid, &rc);
    } else {
        if (copy.is_directory) {
            sys_delete_dir_recursive(copy.game_path);
        } else {
            sys_delete_file(copy.game_path);
        }
        ok = (!sys_does_file_exist(copy.game_path) && !sys_does_dir_exist(copy.game_path));
    }
    sys_unlock_home_button();

    if (!ok) {
        char err[256];
        if (is_pkg) {
            snprintf(err, sizeof(err), "Failed to uninstall \"%s\" (0x%08X).", title, (unsigned int)rc);
        } else {
            snprintf(err, sizeof(err), "Failed to delete \"%s\".", title);
        }
        input_msg_alert(err);
        return false;
    }

    cache_remove_game_everywhere(&copy);
    gback(0);

    char done[256];
    snprintf(done, sizeof(done), "\"%s\" has been uninstalled.", title);
    input_msg_alert(done);
    return true;
}

/* All supported Vita categories for Override Category dropdown: Default (-1) + showcat 1..47 */
static int s_ovr_apptypes[64];
static int s_ovr_count = 0;

static void build_ovr_options(MskinDdOpt *opts, int *out_cnt) {
    int n = 0;
    s_ovr_apptypes[n] = -1;
    if (opts) snprintf(opts[n].label, 96, "%s", lang_get(LK_Default));
    n++;
    for (int sc = 1; sc < MF_MAX_CAT_DEFS && n < MSKIN_DD_MAX_OPTS; sc++) {
        const CategoryDef *cd = cat_def_by_showcat(sc);
        if (!cd || cd->app_type < 0 || cd->app_type >= 48) continue;
        s_ovr_apptypes[n] = cd->app_type;
        if (opts) snprintf(opts[n].label, 96, "%s", cat_get_label(sc));
        n++;
    }
    s_ovr_count = n;
    if (out_cnt) *out_cnt = n;
}

static const char *ovr_name(int ov_apptype) {
    if (ov_apptype < 0 || ov_apptype >= 48) return lang_get(LK_Default);
    int sc = apptype_to_showcat(ov_apptype);
    const char *lbl = cat_get_label(sc);
    return (lbl && lbl[0]) ? lbl : lang_get(LK_Default);
}

static void refresh_game_meta_cache(const GameEntry *g) {
    if (!g) return;
    if (strcmp(s_cached_key, g->name) == 0) return;
    snprintf(s_cached_key, sizeof(s_cached_key), "%s", g->name);
    s_cached_ver[0] = '\0';
    s_cached_size[0] = '\0';
    s_cached_pt[0] = '\0';
    s_cached_lp[0] = '\0';

    if ((g->app_type == 0 || g->app_type == 1 || g->app_type == 39) && g->game_path[0]) {
        char sfop[512];
        snprintf(sfop, sizeof(sfop), "%s/sce_sys/param.sfo", g->game_path);
        SfoInfo sfo;
        if (sys_extract_sfo(sfop, &sfo)) {
            const char *v = sfo.app_ver[0] ? sfo.app_ver : sfo.version;
            if (v && v[0]) snprintf(s_cached_ver, sizeof(s_cached_ver), "%s", v);
        }
    }

    if (!g->is_directory && g->game_path[0]) {
        int64_t sz = sys_file_size(g->game_path);
        if (sz > 0) {
            if (sz >= 1024LL * 1024LL * 1024LL) {
                snprintf(s_cached_size, sizeof(s_cached_size), "%.2f GB", (double)sz / (1024.0 * 1024.0 * 1024.0));
            } else if (sz >= 1024LL * 1024LL) {
                snprintf(s_cached_size, sizeof(s_cached_size), "%.1f MB", (double)sz / (1024.0 * 1024.0));
            } else {
                snprintf(s_cached_size, sizeof(s_cached_size), "%lld KB", (long long)(sz / 1024));
            }
        }
    }

    plugin_get_playtime(g->name, s_cached_pt, sizeof(s_cached_pt));

    for (int i = 0; i < g_app.recently_played.count; i++) {
        if (strcmp(g_app.recently_played.items[i].name, g->name) == 0) {
            snprintf(s_cached_lp, sizeof(s_cached_lp), "%s", (i == 0) ? "Most recent" : "Recently played");
            break;
        }
    }
}

static bool is_in_recent(const GameEntry *g) {
    if (!g) return false;
    if (g_app.current_category == 49) return true;
    for (int i = 0; i < g_app.recently_played.count; i++) {
        if (strcmp(g_app.recently_played.items[i].name, g->name) == 0) return true;
    }
    return false;
}

static void build_m20_rows(const GameEntry *g, M20Row *out, int *out_count) {
    int n = 0;
    if (!g) { *out_count = 0; return; }

    out[n].act = M20_FAV;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s",
             g->is_favourite ? lang_get(LK_Remove_from_favorites) : lang_get(LK_Add_to_favorites));
    n++;

    out[n].act = M20_COMPAT;
    out[n].compat = g->compat_status;
    snprintf(out[n].label, sizeof(out[n].label), "Compatibility:");
    n++;

    out[n].act = M20_RENAME;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Rename));
    n++;

    out[n].act = M20_HIDE;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s",
             g->is_hidden ? lang_get(LK_Unhide_game) : lang_get(LK_Hide_game));
    n++;

    out[n].act = M20_ADD_COL;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Add_to_collection));
    n++;

    bool any_rem = false;
    for (int ci = 0; ci < g_app.collection_count; ci++) {
        if (cache_is_in_collection(ci, g)) { any_rem = true; break; }
    }
    if (any_rem) {
        out[n].act = M20_REM_COL;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Remove_from_collection));
        n++;
    }

    bool adr_flag = false;
    if ((g->app_type >= 1 && g->app_type <= 4) && strstr(g->game_path, "pspemu") != NULL) {
        char ebp[544];
        snprintf(ebp, sizeof(ebp), "%s/EBOOT.PBP", g->game_path);
        if (!sys_does_file_exist(ebp)) adr_flag = true;
    }

    if (adr_flag) {
        out[n].act = M20_ADR_OPTS;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Adrenaline_options));
        n++;
    } else if (g->app_type == 43) {
        out[n].act = M20_DSVITA;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Configure_game_in_DSVita));
        n++;
    } else if (g_app.cfg.setShowCores == 1 && cores_get_system_id_for_apptype(g->app_type) != NULL) {
        out[n].act = M20_EMU_CORE;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Emulator_core));
        n++;
    }

    if (is_in_recent(g)) {
        out[n].act = M20_REM_RECENT;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Remove_from_recently_played));
        n++;
    }

    if (can_uninstall_game(g)) {
        out[n].act = M20_UNINSTALL;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "Uninstall");
        n++;
    }
    *out_count = n;
}

static void gnav(int count, int vis) {
    if (count <= 0) { s_gsel = 0; s_gscroll = 0; return; }
    if (s_gsel >= count) s_gsel = count - 1;
    if (s_gsel < 0) s_gsel = 0;
    if (input_repeated(SCE_CTRL_UP)) {
        s_gsel = (s_gsel > 0) ? s_gsel - 1 : count - 1;
        audio_play_click();
    }
    if (input_repeated(SCE_CTRL_DOWN)) {
        s_gsel = (s_gsel + 1) % count;
        audio_play_click();
    }
    if (s_gsel < s_gscroll) s_gscroll = s_gsel;
    if (s_gsel >= s_gscroll + vis) s_gscroll = s_gsel - vis + 1;
    if (s_gscroll < 0) s_gscroll = 0;
}

static void gback(int parent) {
    audio_play_click();
    g_app.show_menu = parent;
    menus_game_reset(parent);
}

void menus_game_reset(int menu_id) {
    if (s_prev_gmenu == menu_id && menu_id != 0) return;
    int prev = s_prev_gmenu;
    s_prev_gmenu = menu_id;
    s_art_pick_open = false;
    mskin_dd_close();
    mskin_reset_scroll();
    s_gsel = 0;
    s_gscroll = 0;
    s_sort_grabbed = false;

    if (menu_id == 1) {
        s_dk_behind = false;
        s_ps_behind = false;
        bool from_opt_sub = (prev == 20 || (prev >= 21 && prev <= 23) || prev == 27);
        if (!from_opt_sub) {
            s_dk_zone = 0;
            s_dk_act_col = 0;
            s_dk_tab = 0;
            s_dk_opt_row = 0;
            s_ps_zone = 0;
            s_ps_tab = 0;
            s_ps_tab_row = 0;
            s_ps_opt_scroll = 0;
        }
        s_det_imgcat = 0;
        s_dk_art_row = 0;
        const GameEntry *g = focused_game_mut();
        if (g) config_mark_game_seen(g);
        s_det_ovr_sel = g ? config_get_override_apptype(g->name) : -1;
        s_cached_key[0] = '\0';
        refresh_game_meta_cache(g);
    } else if (menu_id == 20) {
        if (prev == 0 || prev == 1) s_m20_parent = prev;
        if (prev == 1 && g_app.cfg.ps5ViewStyle == VIEW_DECKISH) s_dk_behind = true;
        if (prev == 1 && det_ps5_style()) s_ps_behind = true;
    } else if ((menu_id >= 21 && menu_id <= 23) || menu_id == 27) {
        /* keep s_dk_behind, s_ps_behind, and s_m20_parent */
    } else {
        s_dk_behind = false;
        s_ps_behind = false;
    }

    if (menu_id == 21) {
        GameEntry *g = focused_game_mut();
        if (g) launcher_get_adrenaline_opts(g->name, &s_adr_edit);
    } else if (menu_id == 22) {
        s_col_pick_idx = (g_app.collection_count > 0) ? 1 : 0;
    } else if (menu_id == 23) {
        s_rem_col_count = 0;
        const GameEntry *g = focused_game_mut();
        for (int ci = 0; ci < g_app.collection_count && s_rem_col_count < 64; ci++) {
            if (g && cache_is_in_collection(ci, g)) s_rem_col_indices[s_rem_col_count++] = ci;
        }
        s_rem_pick_idx = 0;
    } else if (menu_id == 24) {
        if (s_edit_col_idx >= g_app.collection_count) s_edit_col_idx = 0;
    } else if (menu_id == 25) {
        s_filter_pick = g_app.cfg.filterGames % 5;
    } else if (menu_id == 27) {
        const GameEntry *g = focused_game_mut();
        s_gcore_idx = 0;
        if (g) {
            const char *sid = cores_get_system_id_for_apptype(g->app_type);
            const char *cur_ov = cores_get_game_override(g->game_path);
            if (sid && cur_ov) {
                const char *avail[16];
                int acnt = cores_get_available(sid, avail, 16);
                for (int i = 0; i < acnt; i++) {
                    if (strcmp(avail[i], cur_ov) == 0) { s_gcore_idx = i + 1; break; }
                }
            }
        }
    }
}

/* ---------- Helper to apply single cover/bg download ---------- */

static void run_single_art_download(GameEntry *g, int mode) {
    if (!g) return;
    if (!net_is_wifi_enabled()) {
        ui_no_connection_popup();
        return;
    }
    if (!sgdb_has_api_key() && !ui_ensure_sgdb_api_key()) {
        return;
    }
    net_clear_last_error();
    /* The download blocks the frame loop, so draw the waiting card first. */
    ui_dl_progress_item(0, 1, g->apptitle);
    bool ok = (mode == 0) ? ui_download_game_all(g)
            : ((mode == 1) ? ui_download_game_cover(g)
            : ((mode == 2) ? ui_download_game_bg(g) : ui_download_game_logo(g)));
    ui_dl_progress_end();
    if (ok) {
        cache_save_all();
        const char *done_msg = (mode == 0) ? lang_get(LK_Downloaded_all_art)
                             : ((mode == 1) ? lang_get(LK_Downloaded_cover_sgdb)
                             : ((mode == 2) ? lang_get(LK_Downloaded_bg_sgdb)
                                            : lang_get(LK_Downloaded_logo_sgdb)));
        input_msg_alert(done_msg);
    } else {
        const char *nerr = net_get_last_error();
        if (nerr && nerr[0]) {
            char msg[256];
            snprintf(msg, sizeof(msg), "SteamGridDB failed (using app art).\nNet: %s", nerr);
            input_msg_alert(msg);
        } else {
            const char *miss_msg = (mode == 0) ? lang_get(LK_No_SGDB_match_art)
                                 : ((mode == 1) ? lang_get(LK_No_SGDB_match_cover)
                                 : ((mode == 2) ? lang_get(LK_No_SGDB_match_bg)
                                                : lang_get(LK_No_SGDB_match_logo)));
            input_msg_alert(miss_msg);
        }
    }
}

static void apply_category_override(GameEntry *g, int target_apptype) {
    if (!g) return;
    cache_apply_category_override(g, target_apptype);
}

/* ---------- Themed Dropdown Callbacks & Openers for ALL Game Menus ---------- */

static int s_dd_art_kind = 0;
static int s_dd_adr_field = 0;

static void dd_game_dl_art(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > 4) return;
    s_det_imgcat = sel - 1;
    run_single_art_download(g, s_det_imgcat);
}

static void dd_game_ovr_cat(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > s_ovr_count) return;
    int target_t = s_ovr_apptypes[sel - 1];
    s_det_ovr_sel = target_t;
    apply_category_override(g, target_t);
}

static void dd_game_compat(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > 4) return;
    int tgt = sel - 1;
    for (int k = 0; k < 4 && g->compat_status != tgt; k++) {
        config_compat_cycle(g);
    }
}

static void dd_adr_opt(int sel, void *u) {
    (void)u;
    int v = sel - 1;
    if (v < 0) return;
    switch (s_dd_adr_field) {
        case 1: s_adr_edit.driver  = v % 4;  break;
        case 2: s_adr_edit.bin     = v % 4;  break;
        case 3: s_adr_edit.plugins = v % 3;  break;
        case 4: s_adr_edit.speed   = v % 15; break;
        case 5: s_adr_edit.hm      = v % 3;  break;
        case 6: s_adr_edit.nonpdrm = v % 3;  break;
        case 7: s_adr_edit.suspend = v % 2;  break;
        default: break;
    }
}

static void dd_col_pick(int sel, void *u)      { (void)u; if (sel >= 1) s_col_pick_idx = sel - 1; }
static void dd_rem_pick(int sel, void *u)      { (void)u; if (sel >= 1 && sel <= s_rem_col_count) s_rem_pick_idx = sel - 1; }
static void dd_edit_col_pick(int sel, void *u) { (void)u; if (sel >= 1 && sel <= g_app.collection_count) s_edit_col_idx = sel - 1; }
static void dd_gcore_pick(int sel, void *u)    { (void)u; if (sel >= 1) s_gcore_idx = sel - 1; }

static void dd_filter_pick(int sel, void *u) {
    (void)u;
    if (sel < 1 || sel > 5) return;
    s_filter_pick = sel - 1;
    g_app.cfg.filterGames = s_filter_pick;
    config_save();
    cache_rebuild_active_list();
    gback(0);
}

static void open_dl_art_dd(int menu_id, int row_idx) {
    MskinDdOpt opts[4];
    memset(opts, 0, sizeof(opts));
    snprintf(opts[0].label, 96, "%s", "All (Cover + BG + Logo)");
    snprintf(opts[1].label, 96, "%s", lang_get(LK_Download_Cover));
    snprintf(opts[2].label, 96, "%s", lang_get(LK_Download_Background));
    snprintf(opts[3].label, 96, "%s", "Download Title Logo");
    mskin_dd_open(menu_id, row_idx, opts, 4, s_det_imgcat + 1, false, true, dd_game_dl_art, NULL, NULL);
}

static const char *art_picker_src_label(int kind, int src) {
    if (kind == 2 && src == ART_SRC_STEAMGRID) return "SteamGridDB";
    return config_art_source_name(src);
}

static void art_picker_clamp_scroll(void) {
    const int vis = 7;
    if (s_art_pick_sel < s_art_pick_scroll) s_art_pick_scroll = s_art_pick_sel;
    if (s_art_pick_sel >= s_art_pick_scroll + vis) s_art_pick_scroll = s_art_pick_sel - vis + 1;
    if (s_art_pick_scroll < 0) s_art_pick_scroll = 0;
    if (s_art_pick_cnt > vis && s_art_pick_scroll > s_art_pick_cnt - vis) s_art_pick_scroll = s_art_pick_cnt - vis;
    if (s_art_pick_cnt <= vis) s_art_pick_scroll = 0;
}

static void open_art_src_dd(int menu_id, int row_idx, const GameEntry *g, int kind) {
    (void)menu_id;
    (void)row_idx;
    if (!g) return;
    s_dd_art_kind = kind;
    s_art_pick_kind = kind;
    s_art_pick_open = true;
    s_art_pick_cnt = 0;
    s_art_pick_scroll = 0;

    int cur = config_get_art_source(g->name, kind);
    if (kind == 2) {
        static const int logo_srcs[4] = { ART_SRC_AUTO, ART_SRC_ORIGINAL, ART_SRC_STEAMGRID, ART_SRC_CUSTOM };
        for (int i = 0; i < 4; i++) {
            s_art_pick_srcs[s_art_pick_cnt] = logo_srcs[i];
            ui_resolve_art_source_preview(g, kind, logo_srcs[i], 0,
                                          s_art_pick_paths[s_art_pick_cnt], sizeof(s_art_pick_paths[0]));
            s_art_pick_cnt++;
        }
    } else {
        static const int art_srcs[11] = {
            ART_SRC_AUTO, ART_SRC_ORIGINAL, ART_SRC_STEAMGRID, ART_SRC_SQUARE,
            ART_SRC_WIDE, ART_SRC_WIDE2, ART_SRC_WIDE3,
            ART_SRC_HERO, ART_SRC_HERO2, ART_SRC_HERO3,
            ART_SRC_CUSTOM
        };
        for (int i = 0; i < 11; i++) {
            int s = art_srcs[i];
            char tmp[512] = "";
            ui_resolve_art_source_preview(g, kind, s, 0, tmp, sizeof(tmp));
            bool is_extra = (s == ART_SRC_WIDE2 || s == ART_SRC_WIDE3 || s == ART_SRC_HERO2 || s == ART_SRC_HERO3);
            if (is_extra && !tmp[0] && s != cur) continue;
            s_art_pick_srcs[s_art_pick_cnt] = s;
            snprintf(s_art_pick_paths[s_art_pick_cnt], sizeof(s_art_pick_paths[0]), "%s", tmp);
            s_art_pick_cnt++;
        }
    }

    s_art_pick_sel = 0;
    for (int i = 0; i < s_art_pick_cnt; i++) {
        if (s_art_pick_srcs[i] == cur) s_art_pick_sel = i;
        if (s_art_pick_paths[i][0]) async_tex_request(s_art_pick_paths[i]);
    }
    art_picker_clamp_scroll();
}

static bool art_picker_update(GameEntry *g) {
    if (!s_art_pick_open) return false;
    if (!g) { s_art_pick_open = false; return true; }

    if (input_cancel_pressed()) {
        audio_play_click();
        s_art_pick_open = false;
        return true;
    }
    if (input_repeated(SCE_CTRL_UP)) {
        s_art_pick_sel = (s_art_pick_sel - 1 + s_art_pick_cnt) % s_art_pick_cnt;
        art_picker_clamp_scroll();
        audio_play_click();
    } else if (input_repeated(SCE_CTRL_DOWN)) {
        s_art_pick_sel = (s_art_pick_sel + 1) % s_art_pick_cnt;
        art_picker_clamp_scroll();
        audio_play_click();
    } else if (input_accept_pressed()) {
        audio_play_click();
        config_set_art_source(g->name, s_art_pick_kind, s_art_pick_srcs[s_art_pick_sel]);
        ui_invalidate_art_caches();
        ui_bg_request_crossfade();
        s_art_pick_open = false;
        return true;
    }

    const InputState *in = input_get();
    if (in->touch_just_released &&
        fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        float tx = (float)in->touch_x, ty = (float)in->touch_y;
        if (tx < 70.0f || tx > 890.0f || ty < 48.0f || ty > 496.0f) {
            audio_play_click();
            s_art_pick_open = false;
            return true;
        }
        const int vis = 7;
        float lx = 92.0f, lw = 266.0f, ly = 112.0f, row_h = 40.0f, gap = 6.0f;
        for (int vi = 0; vi < vis && (s_art_pick_scroll + vi) < s_art_pick_cnt; vi++) {
            int i = s_art_pick_scroll + vi;
            float ry = ly + (float)vi * (row_h + gap);
            if (tx >= lx && tx <= lx + lw && ty >= ry && ty <= ry + row_h) {
                audio_play_click();
                if (s_art_pick_sel == i) {
                    config_set_art_source(g->name, s_art_pick_kind, s_art_pick_srcs[i]);
                    ui_invalidate_art_caches();
                    ui_bg_request_crossfade();
                    s_art_pick_open = false;
                } else {
                    s_art_pick_sel = i;
                    art_picker_clamp_scroll();
                }
                return true;
            }
        }
    }
    return true;
}

static void art_picker_draw(const GameEntry *g) {
    if (!s_art_pick_open || !g) return;

    gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(6, 8, 14, 212));

    float mx = 70.0f, my = 48.0f, mw = 820.0f, mh = 448.0f;
    ui_ps5_round_rect(mx - 1.0f, my - 1.0f, mx + mw + 1.0f, my + mh + 1.0f, 15, gfx_rgba(255, 255, 255, 36));
    ui_ps5_round_rect(mx, my, mx + mw, my + mh, 14, gfx_rgba(20, 24, 34, 250));

    const char *hdr = (s_art_pick_kind == 0) ? "Choose Portrait Cover"
                    : ((s_art_pick_kind == 4) ? "Choose Square Cover"
                    : ((s_art_pick_kind == 1) ? "Choose Background Asset"
                    : ((s_art_pick_kind == 3) ? "Choose Enlarged Cover" : "Choose Logo Asset")));
    gfx_draw_text(mx + 24.0f, my + 18.0f, 22, gfx_rgba(255, 255, 255, 255), hdr);
    const char *gtitle = g->apptitle[0] ? g->apptitle : g->name;
    gfx_draw_text_clipped(mx + 340.0f, my + 22.0f, mw - 364.0f, 16, gfx_rgba(165, 178, 198, 255), gtitle);
    gfx_fill_rect(mx + 22.0f, my + 52.0f, mw - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 24));

    int cur_src = config_get_art_source(g->name, s_art_pick_kind);
    const int vis = 7;
    float lx = 92.0f, ly = 112.0f, lw = 266.0f, row_h = 40.0f, gap = 6.0f;
    for (int vi = 0; vi < vis && (s_art_pick_scroll + vi) < s_art_pick_cnt; vi++) {
        int i = s_art_pick_scroll + vi;
        float ry = ly + (float)vi * (row_h + gap);
        bool sel = (i == s_art_pick_sel);
        bool active = (s_art_pick_srcs[i] == cur_src);
        bool has_file = (s_art_pick_paths[i][0] != '\0');
        if (sel) {
            ui_ps5_round_rect(lx - 2.0f, ry - 2.0f, lx + lw + 2.0f, ry + row_h + 2.0f, 10, gfx_rgba(255, 255, 255, 255));
        }
        ui_ps5_round_rect(lx, ry, lx + lw, ry + row_h, 8,
                          sel ? gfx_rgba(230, 235, 244, 255) : gfx_rgba(38, 44, 58, 255));

        unsigned int fg = sel ? gfx_rgba(14, 18, 26, 255) : gfx_rgba(255, 255, 255, 255);
        unsigned int sub_c = has_file ? (sel ? gfx_rgba(28, 110, 58, 255) : gfx_rgba(125, 215, 155, 255))
                                      : (sel ? gfx_rgba(110, 118, 130, 255) : gfx_rgba(140, 150, 165, 255));
        gfx_draw_text_clipped(lx + 12.0f, ry + 5.0f, lw - 76.0f, 16, fg,
                              art_picker_src_label(s_art_pick_kind, s_art_pick_srcs[i]));
        gfx_draw_text(lx + 12.0f, ry + 22.0f, 11, sub_c, has_file ? "Available" : "Not found");
        if (active) {
            gfx_draw_text(lx + lw - 60.0f, ry + 12.0f, 13,
                          sel ? gfx_rgba(26, 98, 195, 255) : gfx_rgba(120, 188, 255, 255),
                          "Active");
        }
    }
    if (s_art_pick_cnt > vis) {
        float track_h = (float)vis * row_h + (float)(vis - 1) * gap;
        float sb_h = fmaxf(28.0f, track_h * ((float)vis / (float)s_art_pick_cnt));
        float sb_y = ly + (track_h - sb_h) * ((float)s_art_pick_scroll / (float)(s_art_pick_cnt - vis));
        gfx_draw_rounded_rect(lx + lw + 6.0f, ly, 4.0f, track_h, 2.0f, gfx_rgba(255, 255, 255, 24));
        gfx_draw_rounded_rect(lx + lw + 6.0f, sb_y, 4.0f, sb_h, 2.0f, gfx_rgba(255, 255, 255, 140));
    }

    /* Right preview card */
    float px = 382.0f, py = 112.0f, pw = 484.0f, ph = 322.0f;
    ui_ps5_round_rect(px - 1.0f, py - 1.0f, px + pw + 1.0f, py + ph + 1.0f, 11, gfx_rgba(255, 255, 255, 28));
    ui_ps5_round_rect(px, py, px + pw, py + ph, 10, gfx_rgba(11, 14, 20, 255));

    const char *pp = s_art_pick_paths[s_art_pick_sel];
    if (pp[0]) {
        vita2d_texture *ptex = async_tex_request(pp);
        if (ptex) {
            int tw = (int)vita2d_texture_get_width(ptex);
            int th = (int)vita2d_texture_get_height(ptex);
            if (tw > 0 && th > 0) {
                float box_w = pw - 24.0f, box_h = ph - 52.0f;
                float sc = fminf(box_w / (float)tw, box_h / (float)th);
                float dw = floorf((float)tw * sc + 0.5f);
                float dh = floorf((float)th * sc + 0.5f);
                float ix = floorf(px + (pw - dw) * 0.5f + 0.5f);
                float iy = floorf(py + 12.0f + (box_h - dh) * 0.5f + 0.5f);
                gfx_draw_image_scaled(ptex, ix, iy, dw, dh, gfx_rgba(255, 255, 255, 255));

                const char *fname = strrchr(pp, '/');
                fname = fname ? (fname + 1) : pp;
                char info[192];
                snprintf(info, sizeof(info), "%dx%d  |  %s", tw, th, fname);
                gfx_draw_text_clipped(px + 14.0f, py + ph - 28.0f, pw - 28.0f, 14, gfx_rgba(185, 198, 218, 255), info);
            }
        } else {
            gfx_draw_text(px + 170.0f, py + ph * 0.5f - 8.0f, 16, gfx_rgba(170, 182, 200, 255), lang_get(LK_Loading_preview));
        }
    } else {
        gfx_draw_text(px + 135.0f, py + ph * 0.5f - 8.0f, 16, gfx_rgba(150, 160, 178, 255), lang_get(LK_No_asset_for_source));
    }

    /* Footer */
    float fy = my + mh - 36.0f;
    if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, mx + 24.0f, fy, 20.0f, 20.0f, gfx_rgba(255,255,255,255));
    gfx_draw_text(mx + 50.0f, fy + 2.0f, 15, gfx_rgba(220, 228, 240, 255), "Apply");
    if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, mx + 136.0f, fy, 20.0f, 20.0f, gfx_rgba(255,255,255,255));
    gfx_draw_text(mx + 162.0f, fy + 2.0f, 15, gfx_rgba(220, 228, 240, 255), "Cancel");
}

static void open_ovr_cat_dd(int menu_id, int row_idx, const GameEntry *g) {
    if (!g) return;
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    memset(opts, 0, sizeof(opts));
    int cnt = 0;
    build_ovr_options(opts, &cnt);
    int cur_t = config_get_override_apptype(g->name);
    int cur_1based = 1;
    for (int i = 0; i < cnt; i++) {
        if (s_ovr_apptypes[i] == cur_t) { cur_1based = i + 1; break; }
    }
    mskin_dd_open(menu_id, row_idx, opts, cnt, cur_1based, false, true, dd_game_ovr_cat, NULL, NULL);
}

static void open_compat_dd(int menu_id, int row_idx, const GameEntry *g) {
    if (!g) return;
    MskinDdOpt opts[4];
    memset(opts, 0, sizeof(opts));
    for (int i = 0; i < 4; i++) {
        snprintf(opts[i].label, 96, "%s", ui_compat_label(i));
    }
    mskin_dd_open(menu_id, row_idx, opts, 4, (g->compat_status % 4) + 1, false, true, dd_game_compat, NULL, NULL);
}

static void open_adr_opt_dd(int row_idx) {
    static const char *speeds[15] = {
        NULL, "20/10", "50/25", "75/37", "100/50", "111/55", "122/61", "133/66",
        "166/83", "200/100", "222/111", "266/133", "288/144", "300/150", "333/166"
    };
    const char *drvs[4] = { lang_get(LK_Default), "INFERNO", "MARCH33", "NP9660" };
    const char *bins[4] = { lang_get(LK_Default), "EBOOT.BIN", "EBOOT.OLD", "BOOT.BIN" };
    const char *togs[3] = { lang_get(LK_Default), lang_get(LK_Enable), lang_get(LK_Disable) };
    MskinDdOpt opts[15];
    memset(opts, 0, sizeof(opts));
    s_dd_adr_field = row_idx;
    int cnt = 0, cur = 1;
    switch (row_idx) {
        case 1: cnt = 4; cur = (s_adr_edit.driver % 4) + 1; for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", drvs[i]); break;
        case 2: cnt = 4; cur = (s_adr_edit.bin % 4) + 1;    for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", bins[i]); break;
        case 3: cnt = 3; cur = (s_adr_edit.plugins % 3) + 1; for (int i = 0; i < 3; i++) snprintf(opts[i].label, 96, "%s", togs[i]); break;
        case 4:
            cnt = 15; cur = (s_adr_edit.speed % 15) + 1;
            for (int i = 0; i < 15; i++) snprintf(opts[i].label, 96, "%s", i == 0 ? lang_get(LK_Default) : speeds[i]);
            break;
        case 5: cnt = 3; cur = (s_adr_edit.hm % 3) + 1;      for (int i = 0; i < 3; i++) snprintf(opts[i].label, 96, "%s", togs[i]); break;
        case 6: cnt = 3; cur = (s_adr_edit.nonpdrm % 3) + 1; for (int i = 0; i < 3; i++) snprintf(opts[i].label, 96, "%s", togs[i]); break;
        case 7:
            cnt = 2; cur = (s_adr_edit.suspend ? 2 : 1);
            snprintf(opts[0].label, 96, "%s", lang_get(LK_No));
            snprintf(opts[1].label, 96, "%s", lang_get(LK_Yes));
            break;
        default: return;
    }
    mskin_dd_open(21, row_idx, opts, cnt, cur, false, true, dd_adr_opt, NULL, NULL);
}

/* Shared M20 action executor used by Menu 20 and the Details OPTIONS tabs */
static void exec_m20_action(GameEntry *g, M20Action act, bool from_details_tab) {
    if (!g) return;
    switch (act) {
        case M20_FAV:
            config_set_favorite(g->name, !g->is_favourite);
            g->is_favourite = !g->is_favourite;
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
            break;
        case M20_COMPAT: {
            int dd_menu = from_details_tab ? 1 : 20;
            int dd_row  = from_details_tab
                        ? (det_ps5_style() ? s_ps_tab_row : s_dk_opt_row)
                        : s_gsel;
            open_compat_dd(dd_menu, dd_row, g);
            break;
        }
        case M20_RENAME: {
            char out[256]; snprintf(out, sizeof(out), "%s", g->apptitle);
            if (input_ime_run(lang_get(LK_Rename), out, out, 128) && out[0]) {
                cache_set_renamed_game(g, out);
                cache_rebuild_all_and_favorites();
                cache_rebuild_active_list();
            }
            break;
        }
        case M20_HIDE:
            cache_set_hidden_game(g, !g->is_hidden);
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
            gback(0);
            return;
        case M20_ADD_COL:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if (g_app.cfg.ps5ViewStyle == VIEW_DECKISH) s_dk_behind = true;
            }
            g_app.show_menu = 22; menus_game_reset(22); return;
        case M20_REM_COL:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if (g_app.cfg.ps5ViewStyle == VIEW_DECKISH) s_dk_behind = true;
            }
            g_app.show_menu = 23; menus_game_reset(23); return;
        case M20_ADR_OPTS:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if (g_app.cfg.ps5ViewStyle == VIEW_DECKISH) s_dk_behind = true;
            }
            g_app.show_menu = 21; menus_game_reset(21); return;
        case M20_EMU_CORE:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if (g_app.cfg.ps5ViewStyle == VIEW_DECKISH) s_dk_behind = true;
            }
            g_app.show_menu = 27; menus_game_reset(27); return;
        case M20_DSVITA:
            if (sys_does_app_exist("DSVITA000")) {
                if (sys_launch_app("DSVITA000") >= 0) {
                    audio_stop_bgm();
                    sys_exit();
                }
            } else {
                input_msg_alert(lang_get(LK_Emulator_not_installed_DSVita));
            }
            break;
        case M20_REM_RECENT:
            cache_remove_from_recently_played(g);
            cache_rebuild_active_list();
            gback(0);
            return;
        case M20_UNINSTALL:
            perform_uninstall_game(g);
            return;
    }
}

/* ---------- Shared Details Tab Builder (INFO / ARTWORK / CATEGORY / OPTIONS) ---------- */

static int det_build_tabs(const GameEntry *g, const char *tabs[4]) {
    int nt = 0;
    tabs[nt++] = "INFO";
    if (g && g->app_type != 39 && g->app_type != 41 && g->app_type != 42) tabs[nt++] = "ARTWORK";
    if (can_override_category(g)) tabs[nt++] = "CATEGORY";
    tabs[nt++] = "OPTIONS";
    return nt;
}

/* Forward declaration for shared crisp 64x64 PS5/DECKish option row icons */
static void draw_ps5_opt_icon(M20Action act, float x, float y, unsigned int col, const GameEntry *g);

/* ---------- DECKish Details Page (dk_det_run) ---------- */

/* DECKish details: content layout shared by drawing and touch.
   CATEGORY: one wide row centred in the panel. OPTIONS: rows are stretched to fill the panel
   (and centred when there are few), and a last odd row spans the full width. */
static void dk_opt_rect(int cnt, int i, float *ox, float *oy, float *ow, float *oh) {
    const float area_y = 300.0f, area_h = 184.0f, gap = 5.0f;
    int rows = (cnt + 1) / 2;
    if (rows < 1) rows = 1;
    float h = (area_h - (float)(rows - 1) * gap) / (float)rows;
    if (h > 46.0f) h = 46.0f;
    if (h < 30.0f) h = 30.0f;
    float total = (float)rows * h + (float)(rows - 1) * gap;
    float y0 = area_y + floorf((area_h - total) * 0.5f);
    int col = i & 1, row = i >> 1;
    bool last_single = ((cnt & 1) == 1 && i == cnt - 1);
    *oh = floorf(h);
    *oy = y0 + (float)row * (floorf(h) + gap);
    if (last_single) { *ox = 78.0f; *ow = 804.0f; }
    else { *ox = (col == 0) ? 78.0f : 488.0f; *ow = 394.0f; }
}

static void add_to_new_category(GameEntry *g) {
    char cname[64] = "";
    if (!input_ime_run(lang_get(LK_New_collection_name), "", cname, 40) || !cname[0]) return;
    int nc = cache_create_collection(cname);
    if (nc < 0) return;
    cache_add_to_collection(nc, g);
    /* Make sure the new category shows up like the others */
    g_app.cfg.showCollections = 1;
    config_set_collection_visible(nc, true);
    config_save_hidden_collections();
    config_save();
}

static void dd_cat_col(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1) return;
    if (sel > g_app.collection_count || sel > MSKIN_DD_MAX_OPTS - 1) { add_to_new_category(g); return; }
    cache_add_to_collection(sel - 1, g);
    char msg[96];
    snprintf(msg, sizeof(msg), "Added to %s", g_app.collections[sel - 1].display_name);
    mskin_toast_show(msg, 2000);
}

static void open_cat_col_dd(const GameEntry *g) {
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    memset(opts, 0, sizeof(opts));
    int n = 0;
    for (int ci = 0; ci < g_app.collection_count && n < MSKIN_DD_MAX_OPTS - 1; ci++, n++)
        snprintf(opts[n].label, 96, "%s%s", g_app.collections[ci].display_name,
                 cache_is_in_collection(ci, g) ? "  (added)" : "");
    snprintf(opts[n].label, 96, "%s", "+ Add New");
    n++;
    mskin_dd_open(1, 1, opts, n, 1, false, true, dd_cat_col, NULL, NULL);
}

static void dk_cat_rect(int row, float *x, float *y, float *w, float *h) {
    *x = 84.0f; *w = 792.0f; *h = 56.0f; *y = 322.0f + (float)row * 70.0f;
}

static void dk_det_update(GameEntry *g) {
    if (!g) return;
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_dk_tab >= nt) s_dk_tab = 0;
    const char *tabname = tabs[s_dk_tab];
    bool has_content = (strcmp(tabname, "INFO") != 0);

    M20Row opt_rows[12];
    int opt_cnt = 0;
    build_m20_rows(g, opt_rows, &opt_cnt);
    if (opt_cnt > 0 && s_dk_opt_row >= opt_cnt) s_dk_opt_row = opt_cnt - 1;
    if (s_dk_opt_row < 0) s_dk_opt_row = 0;

    if (input_cancel_pressed()) { gback(0); return; }
    if (input_pressed(SCE_CTRL_TRIANGLE)) {
        audio_play_deck_tab();
        s_dk_tab = nt - 1; /* Jump straight to OPTIONS tab */
        s_dk_zone = 2;
        s_dk_opt_row = 0;
        return;
    }
    if (input_pressed(SCE_CTRL_SQUARE)) {
        audio_play_click();
        config_set_favorite(g->name, !g->is_favourite);
        g->is_favourite = !g->is_favourite;
        cache_rebuild_all_and_favorites();
        cache_rebuild_active_list();
    }
    if (input_repeated(SCE_CTRL_UP)) {
        if (s_dk_zone == 2) {
            if (strcmp(tabname, "ARTWORK") == 0 && s_dk_art_row >= 2) s_dk_art_row -= 2;
            else if (strcmp(tabname, "OPTIONS") == 0 && s_dk_opt_row >= 2) s_dk_opt_row -= 2;
            else if (strcmp(tabname, "CATEGORY") == 0 && s_dk_art_row == 1) s_dk_art_row = 0;
            else s_dk_zone = 1;
        } else if (s_dk_zone == 1) {
            s_dk_zone = 0;
        }
        audio_play_click();
    } else if (input_repeated(SCE_CTRL_DOWN)) {
        if (s_dk_zone == 0) {
            s_dk_zone = 1;
        } else if (s_dk_zone == 1 && has_content) {
            s_dk_zone = 2;
            s_dk_art_row = 0;
            s_dk_opt_row = 0;
        } else if (s_dk_zone == 2 && strcmp(tabname, "ARTWORK") == 0 && s_dk_art_row + 2 < 6) {
            s_dk_art_row += 2;
        } else if (s_dk_zone == 2 && strcmp(tabname, "CATEGORY") == 0) {
            s_dk_art_row = 1;
        } else if (s_dk_zone == 2 && strcmp(tabname, "OPTIONS") == 0 && s_dk_opt_row + 2 < opt_cnt) {
            s_dk_opt_row += 2;
        }
        audio_play_click();
    }
    int lr = 0;
    if (input_repeated(SCE_CTRL_LEFT)) lr = -1;
    else if (input_repeated(SCE_CTRL_RIGHT)) lr = 1;
    if (input_pressed(SCE_CTRL_LTRIGGER)) {
        s_dk_tab = (s_dk_tab - 1 + nt) % nt;
        if (s_dk_zone == 2 && strcmp(tabs[s_dk_tab], "INFO") == 0) s_dk_zone = 1;
        s_dk_art_row = 0; s_dk_opt_row = 0;
        audio_play_deck_tab();
    } else if (input_pressed(SCE_CTRL_RTRIGGER)) {
        s_dk_tab = (s_dk_tab + 1) % nt;
        if (s_dk_zone == 2 && strcmp(tabs[s_dk_tab], "INFO") == 0) s_dk_zone = 1;
        s_dk_art_row = 0; s_dk_opt_row = 0;
        audio_play_deck_tab();
    } else if (lr != 0) {
        if (s_dk_zone == 0) {
            int nc = s_dk_act_col + lr;
            if (nc < 0) nc = 0;
            if (nc > 2) nc = 2;
            if (nc != s_dk_act_col) { s_dk_act_col = nc; audio_play_click(); }
        } else if (s_dk_zone == 1) {
            s_dk_tab = (s_dk_tab + lr + nt) % nt;
            if (s_dk_zone == 2 && strcmp(tabs[s_dk_tab], "INFO") == 0) s_dk_zone = 1;
            s_dk_art_row = 0; s_dk_opt_row = 0;
            audio_play_deck_tab();
        } else if (s_dk_zone == 2 && strcmp(tabname, "ARTWORK") == 0) {
            int alt = s_dk_art_row ^ 1;
            if (alt < 6) { s_dk_art_row = alt; audio_play_click(); }
        } else if (s_dk_zone == 2 && strcmp(tabname, "OPTIONS") == 0) {
            int alt = s_dk_opt_row ^ 1;
            if (alt < opt_cnt) { s_dk_opt_row = alt; audio_play_click(); }
        }
    }

    if (input_accept_pressed()) {
        if (s_dk_zone == 0) {
            if (s_dk_act_col == 0) {
                audio_play_deck_launch();
                launcher_launch_game(g);
                return;
            } else if (s_dk_act_col == 1) {
                audio_play_click();
                config_set_favorite(g->name, !g->is_favourite);
                g->is_favourite = !g->is_favourite;
                cache_rebuild_all_and_favorites();
                cache_rebuild_active_list();
            } else {
                audio_play_deck_tab();
                s_dk_tab = nt - 1;
                s_dk_zone = 2;
                s_dk_opt_row = 0;
                return;
            }
        } else if (s_dk_zone == 1) {
            if (has_content) { s_dk_zone = 2; s_dk_art_row = 0; s_dk_opt_row = 0; audio_play_click(); }
        } else if (s_dk_zone == 2) {
            audio_play_click();
            if (strcmp(tabname, "ARTWORK") == 0) {
                static const int dk_kinds[6] = { -1, 0, 4, 3, 1, 2 };
                if (s_dk_art_row == 0) open_dl_art_dd(1, 0);
                else if (s_dk_art_row >= 1 && s_dk_art_row < 6) open_art_src_dd(1, s_dk_art_row, g, dk_kinds[s_dk_art_row]);
            } else if (strcmp(tabname, "CATEGORY") == 0) {
                if (s_dk_art_row == 1) open_cat_col_dd(g);
                else open_ovr_cat_dd(1, 0, g);
            } else if (strcmp(tabname, "OPTIONS") == 0 && s_dk_opt_row < opt_cnt) {
                exec_m20_action(g, opt_rows[s_dk_opt_row].act, true);
                return;
            }
        }
    }

    /* Touch handling */
    const InputState *in = input_get();
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        float tx = (float)in->touch_x, ty = (float)in->touch_y;
        if (tx >= 60.0f && tx <= 250.0f && ty >= 192.0f && ty <= 236.0f) {
            audio_play_deck_launch(); launcher_launch_game(g); return;
        } else if (tx >= 804.0f && tx <= 848.0f && ty >= 192.0f && ty <= 236.0f) {
            audio_play_click();
            config_set_favorite(g->name, !g->is_favourite);
            g->is_favourite = !g->is_favourite;
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
        } else if (tx >= 856.0f && tx <= 900.0f && ty >= 192.0f && ty <= 236.0f) {
            audio_play_deck_tab();
            s_dk_tab = nt - 1; s_dk_zone = 2; s_dk_opt_row = 0; return;
        } else if (ty >= 246.0f && ty <= 286.0f) {
            float pill_w = 136.0f, gap = 12.0f;
            float total = (float)nt * pill_w + (float)(nt - 1) * gap;
            float tabx = 480.0f - floorf(total * 0.5f);
            for (int i = 0; i < nt; i++) {
                if (tx >= tabx && tx <= tabx + pill_w) {
                    s_dk_tab = i; s_dk_zone = 1; s_dk_art_row = 0; s_dk_opt_row = 0;
                    audio_play_deck_tab();
                    break;
                }
                tabx += pill_w + gap;
            }
        } else if (strcmp(tabname, "ARTWORK") == 0) {
            static const float px0[6] = { 84.0f, 488.0f, 84.0f, 488.0f, 84.0f, 488.0f };
            static const float py0[6] = { 322.0f, 322.0f, 372.0f, 372.0f, 422.0f, 422.0f };
            static const int dk_kinds[6] = { -1, 0, 4, 3, 1, 2 };
            for (int i = 0; i < 6; i++) {
                if (tx >= px0[i] && tx <= px0[i] + 388.0f && ty >= py0[i] && ty <= py0[i] + 38.0f) {
                    s_dk_zone = 2; s_dk_art_row = i; audio_play_click();
                    if (i == 0) open_dl_art_dd(1, 0);
                    else open_art_src_dd(1, i, g, dk_kinds[i]);
                    break;
                }
            }
        } else if (strcmp(tabname, "CATEGORY") == 0) {
            for (int i = 0; i < 2; i++) {
                float cx_, cy_, cw_, ch_;
                dk_cat_rect(i, &cx_, &cy_, &cw_, &ch_);
                if (tx >= cx_ && tx <= cx_ + cw_ && ty >= cy_ && ty <= cy_ + ch_) {
                    s_dk_zone = 2; s_dk_art_row = i; audio_play_click();
                    if (i == 1) open_cat_col_dd(g);
                    else open_ovr_cat_dd(1, 0, g);
                    break;
                }
            }
        } else if (strcmp(tabname, "OPTIONS") == 0) {
            for (int i = 0; i < opt_cnt; i++) {
                float ox, oy, ow, oh;
                dk_opt_rect(opt_cnt, i, &ox, &oy, &ow, &oh);
                if (tx >= ox && tx <= ox + ow && ty >= oy && ty <= oy + oh) {
                    s_dk_zone = 2; s_dk_opt_row = i; audio_play_click();
                    exec_m20_action(g, opt_rows[i].act, true);
                    return;
                }
            }
        }
    }
}

static void dk_det_draw(GameEntry *g, bool inactive) {
    if (!g) return;
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_dk_tab >= nt) s_dk_tab = 0;
    const char *tabname = tabs[s_dk_tab];

    int zone = inactive ? -1 : s_dk_zone;
    /* Draw frame */
    ui_draw_background(g, 0.20f);
    for (int i = 0; i < 12; i++) {
        uint8_t a = (uint8_t)((238 * (i + 1)) / 12);
        gfx_fill_rect(0.0f, 114.0f + (float)i * 6.0f, 960.0f, 6.0f, gfx_rgba(13, 18, 25, a));
    }
    gfx_fill_rect(0.0f, 186.0f, 960.0f, 310.0f, gfx_rgba(13, 18, 25, 240));
    gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(0, 0, 0, 255));
    ui_draw_dk_top_status(-10.0f);

    /* Cover + title (compact top header so the tabbed panel is spacious) */
    float tx = 60.0f;
    const char *dk_cov_p = ui_game_cover_path(g, 0);
    const vita2d_texture *cov = dk_cov_p[0] ? async_tex_request(dk_cov_p) : NULL;
    if (!cov) cov = g_ui_assets.noimg;
    if (cov) {
        int iw = (int)vita2d_texture_get_width(cov), ih = (int)vita2d_texture_get_height(cov);
        if (iw > 0 && ih > 0) {
            float sc = fminf(104.0f / (float)iw, 130.0f / (float)ih);
            float dw = floorf((float)iw * sc + 0.5f);
            float dh = floorf((float)ih * sc + 0.5f);
            float cx = 60.0f, cy = 46.0f + (130.0f - dh);
            ui_ps5_round_rect(cx - 3.0f, cy - 1.0f, cx + dw + 3.0f, cy + dh + 7.0f, 9, gfx_rgba(0, 0, 0, 110));
            ui_ps5_round_rect(cx - 2.0f, cy - 2.0f, cx + dw + 2.0f, cy + dh + 2.0f, 8, gfx_rgba(52, 60, 72, 255));
            ui_draw_cover_rounded(cov, cx, cy, dw, dh, 0, 6, false, 0xFFFFFFFFU);
            tx = cx + dw + 22.0f;
        }
    }
    char tfit[128];
    gfx_fit_text(tfit, sizeof(tfit), g->apptitle, 24, 900.0f - tx);
    gfx_draw_text(tx + 1.0f, 123.0f, 24, gfx_rgba(0, 0, 0, 255), tfit);
    gfx_draw_text(tx, 122.0f, 24, gfx_rgba(255, 255, 255, 255), tfit);
    const char *kind = cat_get_label(apptype_to_showcat(g->app_type));
    gfx_draw_text(tx + 1.0f, 154.0f, 18, gfx_rgba(0, 0, 0, 255), kind);
    gfx_draw_text(tx, 153.0f, 18, gfx_rgba(236, 240, 246, 255), kind);

    /* Action row */
    float ry0 = 192.0f, ry1 = 236.0f;
    if (zone == 0 && s_dk_act_col == 0) ui_ps5_round_rect(58.0f, ry0 - 2.0f, 252.0f, ry1 + 2.0f, 11, ui_steam_hl(255));
    ui_ps5_round_rect(60.0f, ry0, 250.0f, ry1, 9, gfx_rgba(98, 200, 38, 255));
    const char *ptxt = lang_get(LK_Play_Game);
    float ptw = (float)gfx_text_width(ptxt, 22);
    float px = 60.0f + floorf((190.0f - (21.0f + ptw)) * 0.5f);
    for (int k = 0; k <= 8; k++) {
        gfx_fill_rect(px + (float)k, 205.0f + (float)k, 1.0f, 18.0f - 2.0f * (float)k, gfx_rgba(255, 255, 255, 255));
    }
    gfx_draw_text(px + 21.0f, 200.0f, 22, gfx_rgba(255, 255, 255, 255), ptxt);

    struct { const char *h; const char *v; float x; } cols[2] = {
        { lang_get(LK_PLAY_TIME),   s_cached_pt[0] ? s_cached_pt : "-", 282.0f },
        { "SIZE",        (g->app_type != 42 && s_cached_size[0]) ? s_cached_size : "-", 452.0f }
    };
    for (int i = 0; i < 2; i++) {
        gfx_draw_text(cols[i].x, 194.0f, 14, gfx_rgba(150, 160, 174, 255), cols[i].h);
        char vfit[64];
        gfx_fit_text(vfit, sizeof(vfit), cols[i].v, 20, 150.0f);
        gfx_draw_text(cols[i].x, 212.0f, 20, gfx_rgba(255, 255, 255, 255), vfit);
    }

    if (zone == 0 && s_dk_act_col == 1) ui_ps5_round_rect(802.0f, ry0 - 2.0f, 850.0f, ry1 + 2.0f, 11, ui_steam_hl(255));
    ui_ps5_round_rect(804.0f, ry0, 848.0f, ry1, 9, gfx_rgba(40, 48, 60, 240));
    if (zone == 0 && s_dk_act_col == 2) ui_ps5_round_rect(854.0f, ry0 - 2.0f, 902.0f, ry1 + 2.0f, 11, ui_steam_hl(255));
    ui_ps5_round_rect(856.0f, ry0, 900.0f, ry1, 9, gfx_rgba(40, 48, 60, 240));
    vita2d_texture *fimg = g->is_favourite ? g_ui_assets.fav_large_on : g_ui_assets.fav_large_off;
    if (fimg) {
        int fw = (int)vita2d_texture_get_width(fimg), fh = (int)vita2d_texture_get_height(fimg);
        gfx_draw_image(fimg, 804.0f + floorf((44.0f - (float)fw) * 0.5f), ry0 + floorf((44.0f - (float)fh) * 0.5f));
    }
    if (g_ui_assets.xish_gear) {
        gfx_draw_image_scaled(g_ui_assets.xish_gear, 866.0f, ry0 + 10.0f, 24.0f, 24.0f, gfx_rgba(255, 255, 255, 255));
    } else if (g_ui_assets.btn_triangle) {
        int tw_ = (int)vita2d_texture_get_width(g_ui_assets.btn_triangle), th_ = (int)vita2d_texture_get_height(g_ui_assets.btn_triangle);
        gfx_draw_image(g_ui_assets.btn_triangle, 856.0f + floorf((44.0f - (float)tw_) * 0.5f), ry0 + floorf((44.0f - (float)th_) * 0.5f));
    }

    /* Centered equal-width balanced pill tabs (INFO / ARTWORK / CATEGORY / OPTIONS) */
    float pill_w = 136.0f, gap = 12.0f;
    float total = (float)nt * pill_w + (float)(nt - 1) * gap;
    float tabx = 480.0f - floorf(total * 0.5f);
    for (int i = 0; i < nt; i++) {
        bool on = (i == s_dk_tab);
        unsigned int tcol = gfx_rgba(164, 174, 188, 255);
        if (on) {
            if (zone == 1) {
                ui_ps5_round_rect(tabx, 250.0f, tabx + pill_w, 282.0f, 16, gfx_rgba(228, 232, 240, 255));
                tcol = gfx_rgba(16, 22, 30, 255);
            } else {
                ui_ps5_round_rect(tabx, 250.0f, tabx + pill_w, 282.0f, 16, gfx_rgba(61, 68, 80, 255));
                tcol = gfx_rgba(255, 255, 255, 255);
            }
        } else {
            ui_ps5_round_rect(tabx, 250.0f, tabx + pill_w, 282.0f, 16, gfx_rgba(32, 39, 50, 210));
        }
        gfx_draw_text_center(tabx + pill_w * 0.5f, 255.0f, 18, tcol, tabs[i]);
        tabx += pill_w + gap;
    }

    /* Bigger Content panel (y = 294..488 = 194px tall!) */
    ui_ps5_round_rect(60.0f, 294.0f, 900.0f, 488.0f, 11, gfx_rgba(52, 60, 72, 255));
    ui_ps5_round_rect(61.0f, 295.0f, 899.0f, 487.0f, 10, gfx_rgba(22, 29, 39, 250));
    if (strcmp(tabname, "INFO") == 0) {
        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));

        /* Left column: Full cached game description (up to 8 lines); Right column: compact metadata */
        float dx = 80.0f, dy = 306.0f, dw_desc = 528.0f;
        if (dst == GDESC_READY && desc[0]) {
            gfx_draw_text_wrapped(dx, dy, dw_desc, 22.0f, 16, gfx_rgba(226, 232, 242, 255), desc, 8);
        } else if (dst == GDESC_LOADING) {
            gfx_draw_text(dx, dy + 6.0f, 16, gfx_rgba(150, 160, 174, 255), lang_get(LK_Loading_description));
        } else {
            gfx_draw_text(dx, dy + 6.0f, 16, gfx_rgba(130, 140, 156, 220), lang_get(LK_No_description));
        }

        gfx_fill_rect(622.0f, 308.0f, 1.0f, 166.0f, gfx_rgba(255, 255, 255, 26));

        struct { const char *k; const char *v; } rows[5];
        int nr = 0;
        rows[nr].k = "System"; rows[nr].v = kind; nr++;
        if ((g->app_type <= 3 || g->app_type == 39 || g->app_type == 40 || g->app_type == 42) && g->name[0]) {
            rows[nr].k = "App ID"; rows[nr].v = g->name; nr++;
        }
        rows[nr].k = "Compat"; rows[nr].v = ui_compat_label(g->compat_status); nr++;
        if (g->app_type <= 1 && s_cached_ver[0] && nr < 5) {
            rows[nr].k = "Version"; rows[nr].v = s_cached_ver; nr++;
        }
        if (g->game_path[0] && nr < 5) {
            rows[nr].k = "Path"; rows[nr].v = g->game_path; nr++;
        }
        for (int i = 0; i < nr; i++) {
            float ry = 310.0f + (float)(i * 32);
            gfx_draw_text(636.0f, ry, 13, gfx_rgba(150, 160, 174, 255), rows[i].k);
            char rf[128];
            gfx_fit_text(rf, sizeof(rf), rows[i].v, 15, 248.0f);
            gfx_draw_text(636.0f, ry + 14.0f, 15, gfx_rgba(255, 255, 255, 255), rf);
        }
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        char pills[6][128];
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background" : "Logo"));
        snprintf(pills[0], sizeof(pills[0]), "Download: %s", base_a);
        snprintf(pills[1], sizeof(pills[1]), "Portrait: %s", config_art_source_name(config_get_art_source(g->name, 0)));
        snprintf(pills[2], sizeof(pills[2]), "Square: %s",   config_art_source_name(config_get_art_source(g->name, 4)));
        snprintf(pills[3], sizeof(pills[3]), "Enlarged: %s", config_art_source_name(config_get_art_source(g->name, 3)));
        snprintf(pills[4], sizeof(pills[4]), "BG: %s",       config_art_source_name(config_get_art_source(g->name, 1)));
        snprintf(pills[5], sizeof(pills[5]), "Logo: %s",     art_picker_src_label(2, config_get_art_source(g->name, 2)));

        static const float px0[6] = { 84.0f, 488.0f, 84.0f, 488.0f, 84.0f, 488.0f };
        static const float py0[6] = { 322.0f, 322.0f, 372.0f, 372.0f, 422.0f, 422.0f };
        float pw = 388.0f, ph = 38.0f;
        for (int i = 0; i < 6; i++) {
            bool sel = (zone == 2 && s_dk_art_row == i);
            if (sel) ui_ps5_round_rect(px0[i] - 2.0f, py0[i] - 2.0f, px0[i] + pw + 2.0f, py0[i] + ph + 2.0f, 10, gfx_rgba(255, 255, 255, 255));
            ui_ps5_round_rect(px0[i], py0[i], px0[i] + pw, py0[i] + ph, 8,
                              sel ? gfx_rgba(228, 232, 240, 255) : gfx_rgba(61, 68, 80, 255));
            unsigned int fg = sel ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(255, 255, 255, 255);
            gfx_draw_text_clipped(px0[i] + 16.0f, py0[i] + 8.0f, pw - 42.0f, 18, fg, pills[i]);
            mskin_draw_dropdown_caret(px0[i] + pw - 24.0f, py0[i] + 16.0f, fg);
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        bool sel = (zone == 2 && s_dk_art_row == 0);
        float px_c, py_c, pw, ph;
        dk_cat_rect(0, &px_c, &py_c, &pw, &ph);
        if (sel) ui_ps5_round_rect(px_c - 2.0f, py_c - 2.0f, px_c + pw + 2.0f, py_c + ph + 2.0f, 12, gfx_rgba(255, 255, 255, 255));
        ui_ps5_round_rect(px_c, py_c, px_c + pw, py_c + ph, 10,
                          sel ? gfx_rgba(228, 232, 240, 255) : gfx_rgba(61, 68, 80, 255));
        unsigned int fg = sel ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(255, 255, 255, 255);
        const char *ov = ovr_name(cur_ov);
        gfx_draw_text(px_c + 22.0f, py_c + 17.0f, 20, fg, lang_get(LK_Override_Category_colon));
        int vw = gfx_text_width(ov, 20);
        gfx_draw_text(px_c + pw - 52.0f - (float)vw, py_c + 17.0f, 20, fg, ov);
        mskin_draw_dropdown_caret(px_c + pw - 34.0f, py_c + 24.0f, fg);
        {
            bool sel2 = (zone == 2 && s_dk_art_row == 1);
            float ax, ay, aw, ah;
            dk_cat_rect(1, &ax, &ay, &aw, &ah);
            if (sel2) ui_ps5_round_rect(ax - 2.0f, ay - 2.0f, ax + aw + 2.0f, ay + ah + 2.0f, 12, gfx_rgba(255, 255, 255, 255));
            ui_ps5_round_rect(ax, ay, ax + aw, ay + ah, 10, sel2 ? gfx_rgba(228, 232, 240, 255) : gfx_rgba(61, 68, 80, 255));
            gfx_draw_text(ax + 22.0f, ay + 17.0f, 20, sel2 ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(255, 255, 255, 255), lang_get(LK_Add_to_collection));
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        for (int i = 0; i < opt_cnt && i < 10; i++) {
            float ox, oy, ow, oh;
            dk_opt_rect(opt_cnt, i, &ox, &oy, &ow, &oh);
            bool sel = (zone == 2 && s_dk_opt_row == i);
            bool is_un = (opt_rows[i].act == M20_UNINSTALL);
            if (sel) ui_ps5_round_rect(ox - 2.0f, oy - 2.0f, ox + ow + 2.0f, oy + oh + 2.0f, 9,
                                       is_un ? gfx_rgba(255, 118, 130, 255) : gfx_rgba(255, 255, 255, 255));
            ui_ps5_round_rect(ox, oy, ox + ow, oy + oh, 7,
                              sel ? (is_un ? gfx_rgba(218, 56, 72, 255) : gfx_rgba(228, 232, 240, 255))
                                  : gfx_rgba(44, 52, 64, 240));
            unsigned int fg = is_un
                            ? (sel ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(255, 118, 130, 255))
                            : (sel ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(240, 244, 250, 255));
            draw_ps5_opt_icon(opt_rows[i].act, ox + 10.0f, oy + floorf((oh - 24.0f) * 0.5f), fg, g);

            char rlabel[160];
            bool is_dd = (opt_rows[i].act == M20_COMPAT);
            if (opt_rows[i].act == M20_COMPAT) {
                snprintf(rlabel, sizeof(rlabel), "Compatibility: %s", ui_compat_label(g->compat_status));
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                snprintf(rlabel, sizeof(rlabel), "Core: %s", cname[0] ? cname : lang_get(LK_Use_Global));
            } else {
                snprintf(rlabel, sizeof(rlabel), "%s", opt_rows[i].label);
            }
            gfx_draw_text_clipped(ox + 42.0f, oy + floorf((oh - 17.0f) * 0.5f) - 1.0f, ow - (is_dd ? 68.0f : 52.0f), 17, fg, rlabel);
            if (is_dd) mskin_draw_dropdown_caret(ox + ow - 20.0f, oy + floorf(oh * 0.5f) - 2.0f, fg);
        }
    }

    if (!inactive) {
        MskinFooterItem fitems[2] = {
            { g_ui_assets.btn_o, mskin_o_label() },
            { g_ui_assets.btn_x, (zone == 0 && s_dk_act_col == 0) ? lang_get(LK_Launch) : lang_get(LK_Select) }
        };
        mskin_draw_footer_hints(fitems, 2, true);
    }
}

/* ---------- PSish Details Page (PS5 smoked-glass matching PSish Home & Settings) ---------- */

static void draw_ps5_opt_icon(M20Action act, float x, float y, unsigned int col, const GameEntry *g) {
    float sz = 24.0f;
    vita2d_texture *ic = NULL;
    if (act == M20_FAV) {
        ic = (g && g->is_favourite) ? g_ui_assets.opt_heart_on : g_ui_assets.opt_heart_off;
        if (ic) {
            unsigned int hcol = (g && g->is_favourite) ? gfx_rgba(255, 92, 118, 255) : col;
            gfx_draw_image_scaled(ic, x, y, sz, sz, hcol);
            return;
        }
    } else if (act == M20_COMPAT) {
        if (g && g->compat_status >= 1 && g->compat_status <= 3 && g_ui_assets.compat[g->compat_status]) {
            gfx_draw_image_scaled(g_ui_assets.compat[g->compat_status], x, y, sz, sz, 0xFFFFFFFFU);
            return;
        }
        ic = g_ui_assets.opt_compat ? g_ui_assets.opt_compat : g_ui_assets.nsw_grid_controller;
    } else if (act == M20_RENAME) {
        ic = g_ui_assets.opt_rename;
    } else if (act == M20_HIDE) {
        ic = g_ui_assets.opt_hide ? g_ui_assets.opt_hide : g_ui_assets.hidden_large;
    } else if (act == M20_ADD_COL || act == M20_REM_COL) {
        ic = g_ui_assets.opt_folder ? g_ui_assets.opt_folder : g_ui_assets.fb_folder_closed;
    } else if (act == M20_ADR_OPTS || act == M20_EMU_CORE || act == M20_DSVITA) {
        ic = g_ui_assets.opt_core ? g_ui_assets.opt_core : g_ui_assets.xish_gear;
    } else if (act == M20_REM_RECENT) {
        ic = g_ui_assets.opt_trash;
    } else if (act == M20_UNINSTALL) {
        ic = g_ui_assets.opt_trash;
        if (ic) {
            gfx_draw_image_scaled(ic, x, y, sz, sz, gfx_rgba(255, 92, 108, 255));
            return;
        }
    }
    if (ic) {
        gfx_draw_image_scaled(ic, x, y, sz, sz, col);
        return;
    }
    gfx_draw_circle(x + sz * 0.5f, y + sz * 0.5f, 6.0f, col);
}

static void draw_ps5_row_pill(float x0, float y0, float x1, float y1) {
    ui_ps5_round_rect(x0, y0, x1, y1, det_r(8), gfx_rgba(255, 255, 255, 215));
    ui_ps5_round_rect(x0 + 2.0f, y0 + 2.0f, x1 - 2.0f, y1 - 2.0f, det_r(6), gfx_rgba(28, 30, 38, 252));
    ui_ps5_round_rect(x0 + 2.0f, y0 + 2.0f, x1 - 2.0f, y1 - 2.0f, det_r(6), gfx_rgba(255, 255, 255, 20));
}

/* Draws wrapped PS5 title (up to 2 lines) and returns heart X/Y right beside the title + bottom Y */
static float draw_ps5_wrapped_title_with_heart(float x, float y, float max_w, const GameEntry *g,
                                               float *out_hx, float *out_hy) {
    const unsigned int sz = 24;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int shad  = gfx_rgba(0, 0, 0, 175);
    const char *title = (g && g->apptitle[0]) ? g->apptitle : "";
    float text_max = max_w - 40.0f; /* leave clean room for the Heart right beside the title */
    float hx = x, hy = y + 2.0f, bot_y = y + 30.0f;

    if ((float)gfx_text_width(title, sz) <= text_max) {
        gfx_draw_text(x + 1.0f, y + 1.0f, sz, shad, title);
        gfx_draw_text(x, y, sz, white, title);
        hx = x + (float)gfx_text_width(title, sz) + 12.0f;
        hy = y + 2.0f;
        bot_y = y + 30.0f;
    } else {
        char line1[128] = "", line2[128] = "";
        size_t len = strlen(title), split = 0, last_space = 0;
        for (size_t i = 0; i < len && i < 120; i++) {
            line1[i] = title[i];
            line1[i + 1] = '\0';
            if (title[i] == ' ') last_space = i;
            if ((float)gfx_text_width(line1, sz) > text_max) {
                split = (last_space > 0) ? last_space : (i > 0 ? i : 1);
                break;
            }
        }
        if (split == 0) split = len;
        if (split >= sizeof(line1)) split = sizeof(line1) - 1;
        memcpy(line1, title, split);
        line1[split] = '\0';
        while (split > 0 && line1[split - 1] == ' ') line1[--split] = '\0';

        const char *rest = title + split;
        while (*rest == ' ') rest++;
        gfx_fit_text(line2, sizeof(line2), rest, sz, text_max);

        gfx_draw_text(x + 1.0f, y + 1.0f, sz, shad, line1);
        gfx_draw_text(x, y, sz, white, line1);
        if (line2[0]) {
            gfx_draw_text(x + 1.0f, y + 29.0f, sz, shad, line2);
            gfx_draw_text(x, y + 28.0f, sz, white, line2);
            hx = x + (float)gfx_text_width(line2, sz) + 12.0f;
            hy = y + 30.0f;
            bot_y = y + 58.0f;
        } else {
            hx = x + (float)gfx_text_width(line1, sz) + 12.0f;
            hy = y + 2.0f;
            bot_y = y + 30.0f;
        }
    }

    if (hx > x + max_w - 28.0f) hx = x + max_w - 28.0f;
    vita2d_texture *heart = (g && g->is_favourite)
        ? (g_ui_assets.opt_heart_on ? g_ui_assets.opt_heart_on : g_ui_assets.fav_large_on)
        : (g_ui_assets.opt_heart_off ? g_ui_assets.opt_heart_off : g_ui_assets.fav_large_off);
    if (heart) {
        unsigned int hcol = (g && g->is_favourite) ? gfx_rgba(255, 92, 118, 255) : gfx_rgba(255, 255, 255, 180);
        gfx_draw_image_scaled(heart, hx, hy, 24.0f, 24.0f, hcol);
    }
    if (out_hx) *out_hx = hx;
    if (out_hy) *out_hy = hy;
    return bot_y;
}

static float s_ps_heart_x = 0.0f, s_ps_heart_y = 0.0f;

static void ps5_det_update(GameEntry *g) {
    if (!g) return;
    refresh_game_meta_cache(g);

    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];

    M20Row opt_rows[12];
    int opt_cnt = 0;
    build_m20_rows(g, opt_rows, &opt_cnt);
    const int opt_vis = 6;

    int tab_row_cnt = (strcmp(tabname, "ARTWORK") == 0) ? 6
                    : ((strcmp(tabname, "CATEGORY") == 0) ? 2
                    : ((strcmp(tabname, "OPTIONS") == 0) ? opt_cnt : 0));
    if (tab_row_cnt == 0 && s_ps_zone == 2) s_ps_zone = 1;
    if (tab_row_cnt > 0 && s_ps_tab_row >= tab_row_cnt) s_ps_tab_row = tab_row_cnt - 1;
    if (s_ps_tab_row < 0) s_ps_tab_row = 0;
    if (strcmp(tabname, "OPTIONS") == 0) {
        if (s_ps_tab_row < s_ps_opt_scroll) s_ps_opt_scroll = s_ps_tab_row;
        if (s_ps_tab_row >= s_ps_opt_scroll + opt_vis) s_ps_opt_scroll = s_ps_tab_row - opt_vis + 1;
        if (s_ps_opt_scroll < 0) s_ps_opt_scroll = 0;
        if (opt_cnt > opt_vis && s_ps_opt_scroll > opt_cnt - opt_vis) s_ps_opt_scroll = opt_cnt - opt_vis;
        if (opt_cnt <= opt_vis) s_ps_opt_scroll = 0;
    }

    /* NSWish and XISH use their own wider layouts: one full-width tab row, taller panel */
    bool xs = (det_skin() == 1);
    bool nsw = (det_skin() == 2);
    bool wide_tabs = nsw || xs;
    const float btn_x = xs ? 40.0f : (nsw ? 34.0f : 56.0f);
    const float btn_w = xs ? 238.0f : (nsw ? 249.0f : 236.0f);
    const float btn_h = 48.0f;
    const float play_y = xs ? 432.0f : (nsw ? 424.0f : 432.0f);
    const float main_x = xs ? 304.0f : (nsw ? 303.0f : 316.0f);
    const float main_w = xs ? 615.0f : (nsw ? 621.0f : 588.0f);
    const float tab_pill_y = xs ? 132.0f : (nsw ? 94.0f : 126.0f);
    const float tab_pill_h = xs ? 31.0f : (nsw ? 35.0f : 32.0f);
    const float tab_pill_gap = xs ? 10.0f : (nsw ? 10.0f : 12.0f);
    const float tab_strip_x = xs ? 304.0f : 303.0f;
    const float tab_strip_w = xs ? 615.0f : 621.0f;
    const float tab_row_y0 = xs ? 190.0f : (nsw ? 154.0f : 180.0f);
    const float tab_row_h = xs ? 46.0f : (nsw ? 42.0f : 46.0f);
    const float art_rh = xs ? 46.0f : (nsw ? 42.0f : 36.0f);

    if (input_cancel_pressed()) { gback(0); return; }

    /* Controller shortcuts: Square=Favorite, Triangle=Jump to OPTIONS tab, L1/R1=Switch Tabs */
    if (input_pressed(SCE_CTRL_SQUARE)) {
        audio_play_click();
        config_set_favorite(g->name, !g->is_favourite);
        g->is_favourite = !g->is_favourite;
        cache_rebuild_all_and_favorites();
        cache_rebuild_active_list();
        return;
    }
    if (input_pressed(SCE_CTRL_TRIANGLE)) {
        audio_play_click();
        s_ps_tab = nt - 1; /* OPTIONS tab */
        s_ps_zone = 2;
        s_ps_tab_row = 0;
        s_ps_opt_scroll = 0;
        return;
    }
    if (input_pressed(SCE_CTRL_LTRIGGER) && nt > 1) {
        s_ps_tab = (s_ps_tab - 1 + nt) % nt;
        s_ps_tab_row = 0; s_ps_opt_scroll = 0;
        if (s_ps_zone == 2 && strcmp(tabs[s_ps_tab], "INFO") == 0) s_ps_zone = 1;
        audio_play_click();
        return;
    } else if (input_pressed(SCE_CTRL_RTRIGGER) && nt > 1) {
        s_ps_tab = (s_ps_tab + 1) % nt;
        s_ps_tab_row = 0; s_ps_opt_scroll = 0;
        if (s_ps_zone == 2 && strcmp(tabs[s_ps_tab], "INFO") == 0) s_ps_zone = 1;
        audio_play_click();
        return;
    }

    /* Full D-pad / Left-Stick navigation across ALL zones:
       0 = Left Play Game pill, 1 = Centered Tab Pills, 2 = Tab Content Rows, 3 = Favorite Heart */
    if (input_repeated(SCE_CTRL_UP)) {
        if (s_ps_zone == 1) {
            s_ps_zone = 3; /* up to Favorite Heart next to title */
            audio_play_click();
        } else if (s_ps_zone == 2) {
            if (s_ps_tab_row > 0) s_ps_tab_row--;
            else s_ps_zone = 1;
            audio_play_click();
        }
    } else if (input_repeated(SCE_CTRL_DOWN)) {
        if (s_ps_zone == 3) {
            s_ps_zone = 1; /* down from Favorite Heart to Tab Pills */
            audio_play_click();
        } else if (s_ps_zone == 1) {
            if (tab_row_cnt > 0) {
                s_ps_zone = 2;
                s_ps_tab_row = 0;
                s_ps_opt_scroll = 0;
                audio_play_click();
            }
        } else if (s_ps_zone == 2) {
            if (s_ps_tab_row + 1 < tab_row_cnt) {
                s_ps_tab_row++;
                audio_play_click();
            }
        }
    }

    if (input_repeated(SCE_CTRL_RIGHT)) {
        if (s_ps_zone == 0) {
            s_ps_zone = 1;
            audio_play_click();
        } else if (s_ps_zone == 1 && s_ps_tab + 1 < nt) {
            s_ps_tab++;
            s_ps_tab_row = 0; s_ps_opt_scroll = 0;
            audio_play_click();
        }
    } else if (input_repeated(SCE_CTRL_LEFT)) {
        if (s_ps_zone == 1) {
            if (s_ps_tab > 0) {
                s_ps_tab--;
                s_ps_tab_row = 0; s_ps_opt_scroll = 0;
            } else {
                s_ps_zone = 0;
            }
            audio_play_click();
        } else if (s_ps_zone == 2 || s_ps_zone == 3) {
            s_ps_zone = 0;
            audio_play_click();
        }
    }

    /* Keep OPTIONS scroll clamped right after navigation */
    if (strcmp(tabname, "OPTIONS") == 0) {
        if (s_ps_tab_row < s_ps_opt_scroll) s_ps_opt_scroll = s_ps_tab_row;
        if (s_ps_tab_row >= s_ps_opt_scroll + opt_vis) s_ps_opt_scroll = s_ps_tab_row - opt_vis + 1;
    }

    if (input_accept_pressed()) {
        if (s_ps_zone == 0) {
            audio_play_ps_click();
            launcher_launch_game(g);
            return;
        } else if (s_ps_zone == 1) {
            if (tab_row_cnt > 0) {
                s_ps_zone = 2;
                s_ps_tab_row = 0;
                s_ps_opt_scroll = 0;
                audio_play_click();
            }
        } else if (s_ps_zone == 2) {
            audio_play_click();
            if (strcmp(tabname, "ARTWORK") == 0) {
                static const int ps_kinds[6] = { -1, 0, 4, 3, 1, 2 };
                if (s_ps_tab_row == 0) open_dl_art_dd(1, 0);
                else if (s_ps_tab_row >= 1 && s_ps_tab_row < 6) open_art_src_dd(1, s_ps_tab_row, g, ps_kinds[s_ps_tab_row]);
            } else if (strcmp(tabname, "CATEGORY") == 0) {
                if (s_ps_tab_row == 1) open_cat_col_dd(g);
                else open_ovr_cat_dd(1, 0, g);
            } else if (strcmp(tabname, "OPTIONS") == 0 && s_ps_tab_row < opt_cnt) {
                exec_m20_action(g, opt_rows[s_ps_tab_row].act, true);
                return;
            }
        } else if (s_ps_zone == 3) {
            audio_play_click();
            config_set_favorite(g->name, !g->is_favourite);
            g->is_favourite = !g->is_favourite;
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
        }
    }

    /* Touch support */
    const InputState *in = input_get();
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        float tx = (float)in->touch_x, ty = (float)in->touch_y;
        if (tx >= s_ps_heart_x - 8.0f && tx <= s_ps_heart_x + 32.0f &&
            ty >= s_ps_heart_y - 8.0f && ty <= s_ps_heart_y + 32.0f) {
            s_ps_zone = 3;
            audio_play_click();
            config_set_favorite(g->name, !g->is_favourite);
            g->is_favourite = !g->is_favourite;
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
            return;
        }
        if (tx >= btn_x && tx <= btn_x + btn_w && ty >= play_y && ty <= play_y + btn_h) {
            audio_play_ps_click(); launcher_launch_game(g); return;
        } else if (ty >= tab_pill_y - 4.0f && ty <= tab_pill_y + tab_pill_h + 4.0f) {
            float tpw = wide_tabs ? (tab_strip_w - (float)(nt - 1) * tab_pill_gap) / (float)nt : 134.0f;
            float total_tw = (float)nt * tpw + (float)(nt - 1) * tab_pill_gap;
            float tab_cur_x = wide_tabs ? tab_strip_x
                                        : (main_x + floorf((main_w - total_tw) * 0.5f));
            for (int i = 0; i < nt; i++) {
                if (tx >= tab_cur_x && tx <= tab_cur_x + tpw) {
                    s_ps_tab = i; s_ps_tab_row = 0; s_ps_opt_scroll = 0;
                    s_ps_zone = 1;
                    audio_play_click();
                    break;
                }
                tab_cur_x += tpw + tab_pill_gap;
            }
        } else if (strcmp(tabname, "ARTWORK") == 0 && tx >= main_x && tx <= main_x + main_w &&
                   ty >= tab_row_y0 && ty <= tab_row_y0 + 6.0f * art_rh) {
            static const int ps_kinds[6] = { -1, 0, 4, 3, 1, 2 };
            int r = (int)((ty - tab_row_y0) / art_rh);
            if (r >= 0 && r < 6) {
                s_ps_zone = 2; s_ps_tab_row = r; audio_play_click();
                if (r == 0) open_dl_art_dd(1, 0);
                else open_art_src_dd(1, r, g, ps_kinds[r]);
            }
        } else if (strcmp(tabname, "CATEGORY") == 0 && tx >= main_x && tx <= main_x + main_w &&
                   ty >= tab_row_y0 && ty <= tab_row_y0 + 2.0f * tab_row_h) {
            s_ps_zone = 2; s_ps_tab_row = (ty >= tab_row_y0 + tab_row_h) ? 1 : 0; audio_play_click();
            if (s_ps_tab_row == 1) open_cat_col_dd(g);
            else open_ovr_cat_dd(1, 0, g);
        } else if (strcmp(tabname, "OPTIONS") == 0 && tx >= main_x && tx <= main_x + main_w &&
                   ty >= tab_row_y0 && ty <= tab_row_y0 + (float)opt_vis * tab_row_h) {
            int r = s_ps_opt_scroll + (int)((ty - tab_row_y0) / tab_row_h);
            if (r >= 0 && r < opt_cnt) {
                s_ps_zone = 2; s_ps_tab_row = r; audio_play_click();
                exec_m20_action(g, opt_rows[r].act, true);
                return;
            }
        }
    }
}

/* NSWish info row icons: 0=System, 1=App ID, 2=Compatibility, 3=Version, 4=Path */
static vita2d_texture *nsw_info_icon(int id, const GameEntry *g) {
    switch (id) {
        case 0: return g_ui_assets.nsw_grid_controller;
        case 1: return g_ui_assets.nsw_grid_icon;
        case 2: {
            int st = g ? g->compat_status : 0;
            if (st < 0 || st > 3) st = 0;
            return g_ui_assets.compat[st];
        }
        case 3: return g_ui_assets.opt_core;
        default: return g_ui_assets.fb_folder_closed ? g_ui_assets.fb_folder_closed : g_ui_assets.opt_folder;
    }
}

/* Flat light selection for NSWish rows: light fill plus a cyan outline highlight */
static void nsw_row_sel(float x0, float y0, float x1, float y1, unsigned int hl) {
    ui_ps5_round_rect(x0, y0, x1, y1, 4, gfx_rgba(255, 255, 255, 26));
    ui_mf_outline(x0, y0, x1 - x0, y1 - y0, 4, hl, 2, 0);
}

/* NSWish details page: Switch style layout.
   Header: game icon + title + heart, status on the right.
   Left: wide cover and a white Play pill. Right: one full-width tab row over a
   panel. The INFO tab keeps the top rows for metadata and gives the lower half
   of the panel to the game description. */
static void nsw_det_draw(GameEntry *g, bool inactive) {
    if (!g) return;
    refresh_game_meta_cache(g);

    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];

    const float cov_x = 34.0f, cov_y = 94.0f, cov_w = 249.0f, cov_h = 318.0f;
    const float btn_x = 34.0f, btn_w = 249.0f, btn_h = 48.0f, play_y = 424.0f;
    const float main_x = 303.0f, main_w = 621.0f;
    const float tab_x0 = 303.0f, tab_w = 621.0f;
    const float tab_y = 94.0f, tab_h = 35.0f, tab_gap = 10.0f;
    const float panel_y0 = 142.0f, panel_y1 = 472.0f;
    const float row_y0 = 148.0f, row_h = 42.0f, art_rh = 42.0f;

    int zone = inactive ? -1 : s_ps_zone;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int muted = gfx_rgba(200, 204, 208, 240);
    unsigned int dim   = gfx_rgba(152, 156, 160, 225);
    unsigned int hl    = gfx_rgba(38, 184, 226, 255);
    unsigned int panel_bg = gfx_rgba(30, 33, 37, 225);

    ui_draw_background(g, 0.0f);
    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(14, 16, 20, 150));
    /* NSWish margin lines */
    gfx_fill_rect(34.0f, 78.0f, 890.0f, 1.0f, gfx_rgba(150, 154, 160, 170));
    gfx_fill_rect(34.0f, 488.0f, 890.0f, 1.0f, gfx_rgba(150, 154, 160, 170));

    /* 2. Header: title and heart, as in the reference layout */
    draw_ps5_wrapped_title_with_heart(36.0f, 29.0f, 470.0f, g, &s_ps_heart_x, &s_ps_heart_y);
    if (zone == 3) {
        ui_mf_outline(s_ps_heart_x - 6.0f, s_ps_heart_y - 6.0f, 36.0f, 36.0f, 18, hl, 2, 2);
    }

    /* 3. Header status: everything centred on y=50, same slots as the mockup */
    {
        const float cy = 44.0f;
        if (sys_get_model() != 2) {
            vita2d_texture *bt = (sys_is_battery_charging() && g_ui_assets.bat_ch) ? g_ui_assets.bat_ch : g_ui_assets.bat;
            if (bt) {
                float by = floorf(cy - vita2d_texture_get_height(bt) * 0.5f);
                gfx_draw_image(bt, 924.0f - vita2d_texture_get_width(bt), by);
                if (bt == g_ui_assets.bat)
                    gfx_fill_rect(924.0f - vita2d_texture_get_width(bt) + 3.0f, by + 4.0f,
                                  (float)sys_get_battery_percent() / 5.2f, 8.0f, white);
            }
        }
        int yr, mo, dy, hh, mm, ss;
        sys_get_datetime(&yr, &mo, &dy, &hh, &mm, &ss);
        char tstr[16];
        const char *ap = "";
        if (g_app.cfg.setTime != 0) {
            ap = (hh >= 12) ? "PM" : "AM";
            hh = (hh % 12) ? hh % 12 : 12;
        }
        snprintf(tstr, sizeof(tstr), "%d:%02d", hh, mm);
        float rx = 884.0f;
        if (ap[0]) {
            rx -= (float)gfx_text_width(ap, 12);
            gfx_draw_text(rx, cy - 6.0f, 12, white, ap);
            rx -= 3.0f;
        }
        gfx_draw_text(rx - (float)gfx_text_width(tstr, 18), cy - 12.0f, 18, white, tstr);
        if (net_is_wifi_enabled() && g_ui_assets.wifi) {
            gfx_draw_image(g_ui_assets.wifi,
                           floorf(795.0f - vita2d_texture_get_width(g_ui_assets.wifi) * 0.5f),
                           floorf(cy - vita2d_texture_get_height(g_ui_assets.wifi) * 0.5f));
        }
    }

    /* 4. Wide cover art */
    ui_ps5_round_rect(cov_x + 2.0f, cov_y + 3.0f, cov_x + cov_w + 2.0f, cov_y + cov_h + 5.0f, 12, gfx_rgba(0, 0, 0, 110));
    {
        const char *ps_cov_p = ui_game_cover_path(g, 1);
        const vita2d_texture *cov = ps_cov_p[0] ? async_tex_request(ps_cov_p) : NULL;
        if (!cov) cov = g_ui_assets.noimg;
        if (cov) {
            ui_draw_cover_rounded(cov, cov_x, cov_y, cov_w, cov_h, 1, 12, false, 0xFFFFFFFFU);
        } else {
            ui_ps5_round_rect(cov_x, cov_y, cov_x + cov_w, cov_y + cov_h, 8, gfx_rgba(24, 26, 30, 230));
        }
    }
    ui_mf_outline(cov_x, cov_y, cov_w, cov_h, 12, gfx_rgba(255, 255, 255, 60), 1, 0);

    /* 5. White Play pill with an A badge */
    {
        bool play_sel = (zone == 0);
        if (play_sel) {
            ui_ps5_round_rect(btn_x - 2.0f, play_y - 1.0f, btn_x + btn_w + 2.0f, play_y + btn_h + 3.0f, 26, hl);
            ui_ps5_round_rect(btn_x - 0.0f, play_y + 1.0f, btn_x + btn_w, play_y + btn_h + 1.0f, 24, gfx_rgba(27, 29, 33, 255));
        }
        ui_ps5_round_rect(btn_x + 1.0f, play_y + 2.0f, btn_x + btn_w - 1.0f, play_y + btn_h, 23, play_sel ? white : gfx_rgba(48, 51, 56, 255));

        const char *pl = lang_get(LK_Play_Game);
        int lw = gfx_text_width(pl, 18);
        float gx = btn_x + floorf((btn_w - (20.0f + 10.0f + (float)lw)) * 0.5f);
        float cy = play_y + 1.0f + btn_h * 0.5f;
        if (g_ui_assets.btn_x)
            gfx_draw_image_scaled(g_ui_assets.btn_x, gx, cy - 10.0f, 20.0f, 20.0f, play_sel ? gfx_rgba(20, 22, 26, 255) : white);
        gfx_draw_text(gx + 30.0f, cy - 12.0f, 18, play_sel ? gfx_rgba(20, 22, 26, 255) : white, pl);
    }

    /* Small status badges in the footer margin */
    {
        float sx = btn_x + 4.0f, sy = 502.0f;
        if (g->is_cartridge && g_ui_assets.cart_on) {
            gfx_draw_image_scaled(g_ui_assets.cart_on, sx, sy, 22.0f, 22.0f, white);
            sx += 28.0f;
        }
        if (g->is_hidden && g_ui_assets.opt_hide) {
            gfx_draw_image_scaled(g_ui_assets.opt_hide, sx, sy, 22.0f, 22.0f, muted);
        } else if (g->is_hidden && g_ui_assets.hidden_large) {
            gfx_draw_image_scaled(g_ui_assets.hidden_large, sx, sy, 22.0f, 22.0f, white);
        }
    }

    /* 6. Tab row: four pills between the L and R shoulder hints */
    {
        float tpw = ((tab_w - (float)(nt - 1) * tab_gap) / (float)nt);
        float bx = tab_x0;

        for (int i = 0; i < nt; i++) {
            bool on = (i == s_ps_tab);
            bool foc = (on && zone == 1);
            unsigned int bg = foc ? gfx_rgba(244, 246, 248, 250) : (on ? gfx_rgba(86, 90, 97, 255) : gfx_rgba(48, 51, 56, 255));
            unsigned int fg = foc ? gfx_rgba(18, 20, 24, 255) : gfx_rgba(222, 226, 230, 250);
            if (foc) {
                ui_ps5_round_rect(bx - 3.0f, tab_y - 3.0f, bx + tpw + 3.0f, tab_y + tab_h + 3.0f, 20, hl);
                ui_ps5_round_rect(bx - 1.0f, tab_y - 1.0f, bx + tpw + 1.0f, tab_y + tab_h + 1.0f, 19, gfx_rgba(27, 29, 33, 255));
                ui_ps5_round_rect(bx + 1.0f, tab_y + 1.0f, bx + tpw - 1.0f, tab_y + tab_h - 1.0f, 17, bg);
            } else {
                ui_ps5_round_rect(bx, tab_y, bx + tpw, tab_y + tab_h, 17, bg);
            }
            gfx_draw_text_center(bx + tpw * 0.5f, tab_y + 8.0f, 15, fg, tabs[i]);
            bx += tpw + tab_gap;
        }
    }

    /* 7. Panel */
    ui_ps5_round_rect(main_x, panel_y0, main_x + main_w, panel_y1, 12, panel_bg);
    ui_mf_outline(main_x, panel_y0, main_w, panel_y1 - panel_y0, 12, gfx_rgba(160, 164, 168, 110), 1, 0);

    if (strcmp(tabname, "INFO") == 0) {
        const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
        if (!sys_lbl || !sys_lbl[0]) sys_lbl = "PS Vita";

        const char *k[5] = { "System", "App ID", "Compat", "Version", "Path" };
        const char *v[5] = { sys_lbl, g->name, ui_compat_label(g->compat_status),
                             s_cached_ver[0] ? s_cached_ver : "--",
                             g->game_path[0] ? g->game_path : "--" };
        int st = g->compat_status;
        unsigned int dot = st == 3 ? gfx_rgba(245, 96, 112, 255) : gfx_rgba(64, 214, 122, 255);
        for (int i = 0; i < 5; i++) {
            float ty = 160.0f + 31.0f * i;
            float vx = main_x + 164.0f;
            gfx_draw_text(main_x + 26.0f, ty, 16, dim, k[i]);
            if (i == 0) {
                vita2d_texture *ic = nsw_info_icon(0, g);
                if (ic) {
                    float iw = (float)vita2d_texture_get_width(ic), ih = (float)vita2d_texture_get_height(ic);
                    float k_ = fminf(26.0f / iw, 22.0f / ih);
                    gfx_draw_image_scaled(ic, vx, floorf(ty + 10.0f - ih * k_ * 0.5f), iw * k_, ih * k_, white);
                    vx += iw * k_ + 7.0f;
                }
            }
            gfx_draw_text_clipped(vx, ty, main_x + main_w - 24.0f - vx, 16, white, v[i]);
            if (i == 2 && st > 0) gfx_draw_circle(vx + gfx_text_width(v[i], 16) + 11.0f, ty + 10.0f, 4.0f, dot);
        }

        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
        const float dx = main_x + 26.0f, dw = main_w - 52.0f, dy0 = 328.0f;
        gfx_fill_rect(dx, 316.0f, dw, 1.0f, gfx_rgba(255, 255, 255, 36));
        if (dst == GDESC_READY && desc[0]) {
            gfx_draw_text_wrapped(dx, dy0, dw, 27.0f, 19, gfx_rgba(228, 232, 236, 250), desc, 5);
        } else {
            gfx_draw_text(dx, dy0, 19, dim, dst == GDESC_LOADING ? lang_get(LK_Loading_description) : lang_get(LK_No_description));
        }
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background" : "Logo"));
        const char *labels[6] = { lang_get(LK_Download_Artwork), lang_get(LK_Portrait_Cover), lang_get(LK_Square_Cover), lang_get(LK_Enlarged_Cover), lang_get(LK_Background_Source), lang_get(LK_Logo_Source) };
        const char *vals[6] = {
            base_a,
            config_art_source_name(config_get_art_source(g->name, 0)),
            config_art_source_name(config_get_art_source(g->name, 4)),
            config_art_source_name(config_get_art_source(g->name, 3)),
            config_art_source_name(config_get_art_source(g->name, 1)),
            art_picker_src_label(2, config_get_art_source(g->name, 2))
        };
        for (int r = 0; r < 6; r++) {
            float ry = row_y0 + 6.0f + (float)r * art_rh;
            bool sel = (zone == 2 && s_ps_tab_row == r);
            if (sel) {
                nsw_row_sel(main_x + 14.0f, ry, main_x + main_w - 14.0f, ry + art_rh - 4.0f, hl);
            } else if (r + 1 < 6) {
                gfx_fill_rect(main_x + 22.0f, ry + art_rh - 2.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 24));
            }
            gfx_draw_text(main_x + 30.0f, ry + 10.0f, 17, sel ? white : muted, labels[r]);
            int vw = gfx_text_width(vals[r], 16);
            gfx_draw_text(main_x + main_w - 46.0f - (float)vw, ry + 11.0f, 16, white, vals[r]);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 16.0f, sel ? white : muted);
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        float ry = row_y0 + 6.0f;
        bool sel = (zone == 2 && s_ps_tab_row == 0);
        if (sel) {
            nsw_row_sel(main_x + 14.0f, ry, main_x + main_w - 14.0f, ry + row_h - 4.0f, hl);
        }
        const char *val_s = ovr_name(cur_ov);
        gfx_draw_text(main_x + 30.0f, ry + 10.0f, 17, sel ? white : muted, "Override Category");
        int vw = gfx_text_width(val_s, 17);
        gfx_draw_text(main_x + main_w - 46.0f - (float)vw, ry + 10.0f, 17, white, val_s);
        mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 17.0f, sel ? white : muted);
        {
            float ay = ry + row_h;
            bool sel2 = (zone == 2 && s_ps_tab_row == 1);
            if (sel2) nsw_row_sel(main_x + 14.0f, ay, main_x + main_w - 14.0f, ay + row_h - 4.0f, hl);
            gfx_draw_text(main_x + 30.0f, ay + 10.0f, 17, sel2 ? white : muted, lang_get(LK_Add_to_collection));
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        const int opt_vis = 6;
        int end_opt = s_ps_opt_scroll + opt_vis;
        if (end_opt > opt_cnt) end_opt = opt_cnt;

        for (int i = s_ps_opt_scroll; i < end_opt; i++) {
            int vr = i - s_ps_opt_scroll;
            float ry = row_y0 + 6.0f + (float)vr * row_h;
            bool sel = (zone == 2 && s_ps_tab_row == i);
            if (sel) {
                nsw_row_sel(main_x + 14.0f, ry, main_x + main_w - 16.0f, ry + row_h - 4.0f, hl);
            } else if (i + 1 < end_opt) {
                gfx_fill_rect(main_x + 22.0f, ry + row_h - 2.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            }
            unsigned int rcol = (opt_rows[i].act == M20_UNINSTALL)
                              ? (sel ? gfx_rgba(255, 118, 130, 255) : gfx_rgba(245, 96, 112, 235))
                              : (sel ? white : muted);
            draw_ps5_opt_icon(opt_rows[i].act, main_x + 26.0f, ry + 10.0f, rcol, g);

            if (opt_rows[i].act == M20_COMPAT) {
                const char *cv = ui_compat_label(g->compat_status);
                gfx_draw_text(main_x + 62.0f, ry + 11.0f, 17, rcol, "Compatibility");
                int vw = gfx_text_width(cv, 17);
                gfx_draw_text(main_x + main_w - 48.0f - (float)vw, ry + 11.0f, 17, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 18.0f, rcol);
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                const char *cv = cname[0] ? cname : lang_get(LK_Use_Global);
                gfx_draw_text(main_x + 62.0f, ry + 11.0f, 17, rcol, lang_get(LK_Emulator_Core));
                int vw = gfx_text_width(cv, 16);
                gfx_draw_text(main_x + main_w - 34.0f - (float)vw, ry + 12.0f, 16, white, cv);
            } else {
                gfx_draw_text_clipped(main_x + 62.0f, ry + 11.0f, main_w - 92.0f, 17, rcol, opt_rows[i].label);
            }
        }
        if (opt_cnt > opt_vis) {
            float track_y = row_y0 + 8.0f;
            float track_h = (float)opt_vis * row_h - 14.0f;
            float thumb_h = fmaxf(28.0f, track_h * ((float)opt_vis / (float)opt_cnt));
            float frac = (float)s_ps_opt_scroll / (float)(opt_cnt - opt_vis);
            float thumb_y = track_y + frac * (track_h - thumb_h);
            ui_ps5_round_rect(main_x + main_w - 10.0f, track_y, main_x + main_w - 6.0f, track_y + track_h, 2, gfx_rgba(255, 255, 255, 24));
            ui_ps5_round_rect(main_x + main_w - 10.0f, thumb_y, main_x + main_w - 6.0f, thumb_y + thumb_h, 2, gfx_rgba(255, 255, 255, 130));
        }
    }

    /* 8. Footer hints */
    if (!inactive) {
        const char *xlbl = (zone == 0) ? lang_get(LK_Launch)
                         : ((zone == 3) ? lang_get(LK_Favorites) : lang_get(LK_Select));
        const vita2d_texture *ic[2] = { g_ui_assets.btn_o, g_ui_assets.btn_x };
        const char *lb[2] = { mskin_o_label(), xlbl };
        float xr = 924.0f;
        for (int i = 0; i < (zone == 0 ? 1 : 2); i++) {
            float tx = xr - (float)gfx_text_width(lb[i], 15);
            gfx_draw_text(tx, 505.0f, 15, white, lb[i]);
            if (ic[i]) gfx_draw_image_scaled(ic[i], tx - 25.0f, 506.0f, 18.0f, 18.0f, white);
            xr = tx - 25.0f - 24.0f;
        }
    }
}


/* XISH details page: Xbox style layout (see the user mockup).
   Left: tall cover + Play button. Right: title + heart, one tab row between LB / RB
   badges, and a dark panel. Same logic as the NSWish page (one highlight at a time,
   INFO / ARTWORK / CATEGORY / OPTIONS tabs, same touch zones in ps5_det_update). */
static void xish_det_draw(GameEntry *g, bool inactive) {
    if (!g) return;
    refresh_game_meta_cache(g);

    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];

    const float cov_x = 40.0f, cov_y = 80.0f, cov_w = 238.0f, cov_h = 336.0f;
    const float btn_x = 40.0f, btn_w = 238.0f, btn_h = 48.0f, play_y = 432.0f;
    const float main_x = 304.0f, main_w = 615.0f;
    const float tab_x0 = 304.0f, tab_w = 615.0f;
    const float tab_y = 132.0f, tab_h = 31.0f, tab_gap = 10.0f;
    const float panel_y0 = 178.0f, panel_y1 = 479.0f;
    const float row_y0 = 190.0f, row_h = 46.0f, art_rh = 46.0f;

    int zone = inactive ? -1 : s_ps_zone;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int muted = gfx_rgba(196, 202, 198, 240);
    unsigned int dim   = gfx_rgba(150, 158, 154, 230);
    unsigned int hl    = ui_xbox_hl(255);
    unsigned int panel_bg = gfx_rgba(20, 24, 22, 226);
    unsigned int line  = gfx_rgba(255, 255, 255, 30);

    /* Dark backdrop over the game background, fading darker at top and bottom */
    ui_draw_background(g, 0.0f);
    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(5, 9, 7, 168));
    gfx_draw_gradient_v(0.0f, 0.0f, SCREEN_W, 90.0f, gfx_rgba(2, 5, 3, 170), gfx_rgba(2, 5, 3, 0));
    gfx_draw_gradient_v(0.0f, SCREEN_H - 90.0f, SCREEN_W, 90.0f, gfx_rgba(2, 5, 3, 0), gfx_rgba(2, 5, 3, 190));

    /* Header: avatar left, status right (same slots as the XISH main screen) */
    {
        const float cy = 40.0f;
        vita2d_texture *av = g_ui_assets.xish_avatar ? g_ui_assets.xish_avatar : g_ui_assets.user_circle;
        if (av) gfx_draw_image_scaled(av, 40.0f, cy - 14.0f, 28.0f, 28.0f, white);
        float rx = 919.0f;
        if (sys_get_model() != 2) {
            vita2d_texture *bt = (sys_is_battery_charging() && g_ui_assets.bat_ch) ? g_ui_assets.bat_ch : g_ui_assets.bat;
            if (bt) {
                float by = floorf(cy - vita2d_texture_get_height(bt) * 0.5f);
                gfx_draw_image(bt, rx - vita2d_texture_get_width(bt), by);
                if (bt == g_ui_assets.bat)
                    gfx_fill_rect(rx - vita2d_texture_get_width(bt) + 3.0f, by + 4.0f,
                                  (float)sys_get_battery_percent() / 5.2f, 8.0f, white);
                rx -= vita2d_texture_get_width(bt) + 16.0f;
            }
        }
        int yr, mo, dy, hh, mm, ss;
        sys_get_datetime(&yr, &mo, &dy, &hh, &mm, &ss);
        char tstr[16];
        const char *ap = "";
        if (g_app.cfg.setTime != 0) {
            ap = (hh >= 12) ? "PM" : "AM";
            hh = (hh % 12) ? hh % 12 : 12;
        }
        snprintf(tstr, sizeof(tstr), "%d:%02d", hh, mm);
        if (ap[0]) {
            rx -= (float)gfx_text_width(ap, 12);
            gfx_draw_text(rx, cy - 6.0f, 12, white, ap);
            rx -= 4.0f;
        }
        rx -= (float)gfx_text_width(tstr, 18);
        gfx_draw_text(rx, cy - 12.0f, 18, white, tstr);
        if (net_is_wifi_enabled() && g_ui_assets.wifi) {
            gfx_draw_image(g_ui_assets.wifi,
                           floorf(rx - 18.0f - vita2d_texture_get_width(g_ui_assets.wifi) * 0.5f),
                           floorf(cy - vita2d_texture_get_height(g_ui_assets.wifi) * 0.5f));
        }
    }

    /* Left: tall cover */
    ui_ps5_round_rect(cov_x + 2.0f, cov_y + 3.0f, cov_x + cov_w + 2.0f, cov_y + cov_h + 5.0f, 10, gfx_rgba(0, 0, 0, 110));
    {
        const char *cp = ui_game_cover_path(g, 1);
        const vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
        if (!cov) cov = g_ui_assets.noimg;
        if (cov) ui_draw_cover_rounded(cov, cov_x, cov_y, cov_w, cov_h, 1, 10, false, 0xFFFFFFFFU);
        else ui_ps5_round_rect(cov_x, cov_y, cov_x + cov_w, cov_y + cov_h, 10, gfx_rgba(34, 38, 52, 235));
    }
    ui_mf_outline(cov_x, cov_y, cov_w, cov_h, 10, gfx_rgba(255, 255, 255, 50), 1, 0);

    /* Play button: dark, green ring when focused */
    {
        bool sel = (zone == 0);
        ui_ps5_round_rect(btn_x, play_y, btn_x + btn_w, play_y + btn_h, 8, gfx_rgba(30, 34, 38, 240));
        ui_mf_outline(btn_x, play_y, btn_w, btn_h, 8, sel ? hl : gfx_rgba(255, 255, 255, 34), sel ? 2 : 1, 0);
        const char *pl = lang_get(LK_Play_Game);
        int lw = gfx_text_width(pl, 18);
        float gx = btn_x + floorf((btn_w - (22.0f + 10.0f + (float)lw)) * 0.5f);
        float cy = play_y + btn_h * 0.5f;
        if (g_ui_assets.btn_x)
            gfx_draw_image_scaled(g_ui_assets.btn_x, gx, cy - 11.0f, 22.0f, 22.0f, sel ? hl : muted);
        gfx_draw_text(gx + 32.0f, cy - 12.0f, 18, white, pl);
    }

    /* Status badges (cartridge / hidden) under the cover area, left of the footer hints */
    {
        float sx = btn_x + 4.0f, sy = 500.0f;
        if (g->is_cartridge && g_ui_assets.cart_on) {
            gfx_draw_image_scaled(g_ui_assets.cart_on, sx, sy, 22.0f, 22.0f, white);
            sx += 28.0f;
        }
        if (g->is_hidden && g_ui_assets.opt_hide)
            gfx_draw_image_scaled(g_ui_assets.opt_hide, sx, sy, 22.0f, 22.0f, muted);
        else if (g->is_hidden && g_ui_assets.hidden_large)
            gfx_draw_image_scaled(g_ui_assets.hidden_large, sx, sy, 22.0f, 22.0f, white);
    }

    /* Title + heart (one line, so the tabs below never collide) */
    {
        char tt[160];
        const char *title = g->apptitle[0] ? g->apptitle : g->name;
        gfx_fit_text(tt, sizeof(tt), title, 26, main_w - 48.0f);
        gfx_draw_text(main_x + 1.0f, 85.0f, 26, gfx_rgba(0, 0, 0, 170), tt);
        gfx_draw_text(main_x, 84.0f, 26, white, tt);
        float hx = main_x + (float)gfx_text_width(tt, 26) + 12.0f;
        float hy = 86.0f;
        if (hx > main_x + main_w - 26.0f) hx = main_x + main_w - 26.0f;
        vita2d_texture *heart = g->is_favourite
            ? (g_ui_assets.opt_heart_on ? g_ui_assets.opt_heart_on : g_ui_assets.fav_large_on)
            : (g_ui_assets.opt_heart_off ? g_ui_assets.opt_heart_off : g_ui_assets.fav_large_off);
        if (heart)
            gfx_draw_image_scaled(heart, hx, hy, 24.0f, 24.0f,
                                  g->is_favourite ? gfx_rgba(255, 92, 118, 255) : gfx_rgba(255, 255, 255, 190));
        s_ps_heart_x = hx;
        s_ps_heart_y = hy;
        if (zone == 3) ui_mf_outline(hx - 6.0f, hy - 6.0f, 36.0f, 36.0f, 18, hl, 2, 2);
    }

    /* Tab row: rounded squares like the Play button */
    {
        float tpw = (tab_w - (float)(nt - 1) * tab_gap) / (float)nt;
        float bx = tab_x0;
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_ps_tab);
            bool foc = (on && zone == 1);
            unsigned int bg = on ? gfx_rgba(58, 66, 62, 250) : gfx_rgba(30, 35, 33, 240);
            ui_ps5_round_rect(bx, tab_y, bx + tpw, tab_y + tab_h, 8, bg);
            if (foc) ui_mf_outline(bx, tab_y, tpw, tab_h, 8, hl, 2, 0);
            else ui_mf_outline(bx, tab_y, tpw, tab_h, 8, gfx_rgba(255, 255, 255, on ? 60 : 34), 1, 0);
            gfx_draw_text_center(bx + tpw * 0.5f, tab_y + 7.0f, 15, on ? white : muted, tabs[i]);
            bx += tpw + tab_gap;
        }
    }

    /* Panel */
    ui_ps5_round_rect(main_x, panel_y0, main_x + main_w, panel_y1, 10, panel_bg);
    ui_mf_outline(main_x, panel_y0, main_w, panel_y1 - panel_y0, 10, gfx_rgba(255, 255, 255, 46), 1, 0);

    if (strcmp(tabname, "INFO") == 0) {
        const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
        if (!sys_lbl || !sys_lbl[0]) sys_lbl = "PS Vita";
        const char *k[5] = { "System", "App ID", "Compat", "Version", "Path" };
        const char *v[5] = { sys_lbl, g->name, ui_compat_label(g->compat_status),
                             s_cached_ver[0] ? s_cached_ver : "--",
                             g->game_path[0] ? g->game_path : "--" };
        int st = g->compat_status;
        unsigned int dot = st == 3 ? gfx_rgba(245, 96, 112, 255) : gfx_rgba(64, 214, 122, 255);
        const float lx = main_x + 24.0f, vx0 = main_x + 160.0f, rh = 40.0f, top = panel_y0 + 6.0f;
        for (int i = 0; i < 5; i++) {
            float ry = top + rh * (float)i;
            float ty = ry + 11.0f;
            float vx = vx0;
            gfx_draw_text(lx, ty, 16, dim, k[i]);
            if (i == 0) {
                vita2d_texture *ic = nsw_info_icon(0, g);
                if (ic) {
                    float iw = (float)vita2d_texture_get_width(ic), ih = (float)vita2d_texture_get_height(ic);
                    float kk = fminf(26.0f / iw, 20.0f / ih);
                    gfx_draw_image_scaled(ic, vx, floorf(ty + 10.0f - ih * kk * 0.5f), iw * kk, ih * kk, white);
                    vx += iw * kk + 8.0f;
                }
            } else if (i == 2 && st > 0) {
                gfx_draw_circle(vx + 5.0f, ty + 10.0f, 5.0f, dot);
                vx += 18.0f;
            }
            gfx_draw_text_clipped(vx, ty, main_x + main_w - 24.0f - vx, 17, white, v[i]);
            gfx_fill_rect(main_x + 18.0f, ry + rh - 1.0f, main_w - 36.0f, 1.0f, line);
        }
        /* Description row: label on the left, up to 3 lines on the right */
        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
        float dy = top + rh * 5.0f + 12.0f;
        gfx_draw_text(lx, dy, 16, dim, "Description");
        if (dst == GDESC_READY && desc[0])
            gfx_draw_text_wrapped(vx0, dy, main_x + main_w - 24.0f - vx0, 24.0f, 17, gfx_rgba(228, 232, 230, 250), desc, 3);
        else
            gfx_draw_text(vx0, dy, 17, dim, dst == GDESC_LOADING ? lang_get(LK_Loading_description) : lang_get(LK_No_description));
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background" : "Logo"));
        const char *labels[6] = { lang_get(LK_Download_Artwork), lang_get(LK_Portrait_Cover), lang_get(LK_Square_Cover), lang_get(LK_Enlarged_Cover), lang_get(LK_Background_Source), lang_get(LK_Logo_Source) };
        const char *vals[6] = {
            base_a,
            config_art_source_name(config_get_art_source(g->name, 0)),
            config_art_source_name(config_get_art_source(g->name, 4)),
            config_art_source_name(config_get_art_source(g->name, 3)),
            config_art_source_name(config_get_art_source(g->name, 1)),
            art_picker_src_label(2, config_get_art_source(g->name, 2))
        };
        for (int r = 0; r < 6; r++) {
            float ry = row_y0 + (float)r * art_rh;
            bool sel = (zone == 2 && s_ps_tab_row == r);
            if (sel) nsw_row_sel(main_x + 12.0f, ry + 1.0f, main_x + main_w - 12.0f, ry + art_rh - 2.0f, hl);
            else if (r + 1 < 6) gfx_fill_rect(main_x + 20.0f, ry + art_rh - 1.0f, main_w - 40.0f, 1.0f, line);
            gfx_draw_text(main_x + 28.0f, ry + 13.0f, 17, sel ? white : muted, labels[r]);
            int vw = gfx_text_width(vals[r], 16);
            gfx_draw_text(main_x + main_w - 46.0f - (float)vw, ry + 14.0f, 16, white, vals[r]);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 19.0f, sel ? white : muted);
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        float ry = row_y0;
        bool sel = (zone == 2 && s_ps_tab_row == 0);
        if (sel) nsw_row_sel(main_x + 12.0f, ry + 1.0f, main_x + main_w - 12.0f, ry + row_h - 2.0f, hl);
        const char *val_s = ovr_name(cur_ov);
        gfx_draw_text(main_x + 28.0f, ry + 13.0f, 17, sel ? white : muted, "Override Category");
        int vw = gfx_text_width(val_s, 17);
        gfx_draw_text(main_x + main_w - 46.0f - (float)vw, ry + 13.0f, 17, white, val_s);
        mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 20.0f, sel ? white : muted);
        {
            float ay = ry + row_h;
            bool sel2 = (zone == 2 && s_ps_tab_row == 1);
            if (sel2) nsw_row_sel(main_x + 12.0f, ay + 1.0f, main_x + main_w - 12.0f, ay + row_h - 2.0f, hl);
            gfx_draw_text(main_x + 28.0f, ay + 13.0f, 17, sel2 ? white : muted, lang_get(LK_Add_to_collection));
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        const int opt_vis = 6;
        int end_opt = s_ps_opt_scroll + opt_vis;
        if (end_opt > opt_cnt) end_opt = opt_cnt;
        for (int i = s_ps_opt_scroll; i < end_opt; i++) {
            int vr = i - s_ps_opt_scroll;
            float ry = row_y0 + (float)vr * row_h;
            bool sel = (zone == 2 && s_ps_tab_row == i);
            if (sel) nsw_row_sel(main_x + 12.0f, ry + 1.0f, main_x + main_w - 16.0f, ry + row_h - 2.0f, hl);
            else if (i + 1 < end_opt) gfx_fill_rect(main_x + 20.0f, ry + row_h - 1.0f, main_w - 40.0f, 1.0f, line);
            unsigned int rcol = (opt_rows[i].act == M20_UNINSTALL)
                              ? (sel ? gfx_rgba(255, 118, 130, 255) : gfx_rgba(245, 96, 112, 235))
                              : (sel ? white : muted);
            draw_ps5_opt_icon(opt_rows[i].act, main_x + 26.0f, ry + 11.0f, rcol, g);
            if (opt_rows[i].act == M20_COMPAT) {
                const char *cv = ui_compat_label(g->compat_status);
                gfx_draw_text(main_x + 62.0f, ry + 13.0f, 17, rcol, "Compatibility");
                int vw = gfx_text_width(cv, 17);
                gfx_draw_text(main_x + main_w - 48.0f - (float)vw, ry + 13.0f, 17, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 20.0f, rcol);
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                const char *cv = cname[0] ? cname : lang_get(LK_Use_Global);
                gfx_draw_text(main_x + 62.0f, ry + 13.0f, 17, rcol, lang_get(LK_Emulator_Core));
                int vw = gfx_text_width(cv, 16);
                gfx_draw_text(main_x + main_w - 34.0f - (float)vw, ry + 14.0f, 16, white, cv);
            } else {
                gfx_draw_text_clipped(main_x + 62.0f, ry + 13.0f, main_w - 92.0f, 17, rcol, opt_rows[i].label);
            }
        }
        if (opt_cnt > opt_vis) {
            float track_y = row_y0 + 4.0f;
            float track_h = (float)opt_vis * row_h - 10.0f;
            float thumb_h = fmaxf(28.0f, track_h * ((float)opt_vis / (float)opt_cnt));
            float frac = (float)s_ps_opt_scroll / (float)(opt_cnt - opt_vis);
            float thumb_y = track_y + frac * (track_h - thumb_h);
            ui_ps5_round_rect(main_x + main_w - 10.0f, track_y, main_x + main_w - 6.0f, track_y + track_h, 2, gfx_rgba(255, 255, 255, 24));
            ui_ps5_round_rect(main_x + main_w - 10.0f, thumb_y, main_x + main_w - 6.0f, thumb_y + thumb_h, 2, gfx_rgba(255, 255, 255, 130));
        }
    }

    /* Footer hints: Select, Back (right aligned) */
    if (!inactive) {
        const char *xlbl = (zone == 0) ? lang_get(LK_Launch)
                         : ((zone == 3) ? lang_get(LK_Favorites) : lang_get(LK_Select));
        const vita2d_texture *ic[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
        const char *lb[2] = { xlbl, mskin_o_label() };
        float xr = 919.0f;
        for (int i = 0; i < 2; i++) {
            float tx = xr - (float)gfx_text_width(lb[i], 15);
            gfx_draw_text(tx, 505.0f, 15, white, lb[i]);
            if (ic[i]) gfx_draw_image_scaled(ic[i], tx - 25.0f, 506.0f, 18.0f, 18.0f, white);
            xr = tx - 25.0f - 22.0f;
        }
    }
}

static void ps5_det_draw(GameEntry *g, bool inactive) {
    if (det_skin() == 1) { xish_det_draw(g, inactive); return; }
    if (det_skin() == 2) { nsw_det_draw(g, inactive); return; }
    if (!g) return;
    refresh_game_meta_cache(g);

    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];

    /* Roomier outer margins (56px sides), smaller cover, and the panel pulled up under the title block */
    const float cov_x = 56.0f, cov_y = 48.0f, cov_w = 236.0f, cov_h = 366.0f;
    const float btn_x = 56.0f, btn_w = 236.0f, btn_h = 48.0f;
    const float play_y = 432.0f;
    const float main_x = 316.0f, main_w = 588.0f;
    const float panel_y0 = 114.0f, panel_y1 = 480.0f;
    const float tab_pill_y = 126.0f, tab_pill_h = 32.0f, tab_pill_w = 134.0f, tab_pill_gap = 12.0f;
    const float tab_div_y = 168.0f, tab_row_y0 = 180.0f, tab_row_h = 46.0f;

    int zone = inactive ? -1 : s_ps_zone;
    bool sw = (det_skin() == 2);
    unsigned int white   = gfx_rgba(255, 255, 255, 255);
    unsigned int muted   = sw ? gfx_rgba(198, 202, 206, 240) : gfx_rgba(182, 188, 200, 235);
    unsigned int dim_txt = sw ? gfx_rgba(152, 156, 160, 225) : gfx_rgba(148, 154, 168, 215);
    unsigned int hl_col  = sw ? gfx_rgba(38, 184, 226, 255) : ui_ps5_hl(255);
    unsigned int pill_bg = sw ? gfx_rgba(74, 78, 82, 240) : gfx_rgba(182, 188, 198, 132);
    unsigned int panel_bg   = sw ? gfx_rgba(44, 46, 48, 246) : gfx_rgba(14, 15, 22, 218);
    unsigned int panel_edge = sw ? gfx_rgba(150, 154, 158, 150) : gfx_rgba(255, 255, 255, 50);

    /* 1. Smoked-Glass Backdrop over Live Game Background (NSWish uses flat grey) */
    ui_draw_background(g, 0.0f);
    if (sw) {
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(26, 28, 30, 208));
    } else {
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(8, 10, 16, 146));
        ui_draw_corner_vignette();
    }

    /* 2. Left Column: Large Sleek Cover + Single Play Game Capsule Pill */
    ui_ps5_round_rect(cov_x + 2.0f, cov_y + 4.0f, cov_x + cov_w + 4.0f, cov_y + cov_h + 6.0f, det_r(12), gfx_rgba(0, 0, 0, 115));
    const char *ps_cov_p = ui_game_cover_path(g, 1);
    const vita2d_texture *cov = ps_cov_p[0] ? async_tex_request(ps_cov_p) : NULL;
    if (!cov) cov = g_ui_assets.noimg;
    if (cov) {
        ui_draw_cover_rounded(cov, cov_x, cov_y, cov_w, cov_h, 1, det_r(10), false, 0xFFFFFFFFU);
    } else {
        ui_ps5_round_rect(cov_x, cov_y, cov_x + cov_w, cov_y + cov_h, det_r(10), gfx_rgba(24, 26, 36, 230));
    }
    ui_mf_outline(cov_x, cov_y, cov_w, cov_h, det_r(10), gfx_rgba(255, 255, 255, 65), 1, 0);

    /* Play Game capsule pill: same look as the PSish main view */
    bool play_sel = (zone == 0);
    if (play_sel) ui_mf_outline(btn_x, play_y, btn_w, btn_h, (int)(btn_h * 0.5f), hl_col, 2, 3);
    ui_ps5_round_rect(btn_x, play_y, btn_x + btn_w, play_y + btn_h, (int)(btn_h * 0.5f),
                      play_sel ? gfx_rgba(202, 208, 218, 168) : gfx_rgba(182, 188, 198, 132));
    {
        const unsigned int pf_ = 24;
        const float isz = 22.0f, igap = 9.0f;
        char ptxt_[64];
        gfx_fit_text(ptxt_, sizeof(ptxt_), lang_get(LK_Play_Game), pf_, btn_w - 70.0f);
        float tw_ = (float)gfx_text_width(ptxt_, pf_);
        float cw_ = (g_ui_assets.btn_x ? (isz + igap) : 0.0f) + tw_;
        float cx_ = btn_x + (btn_w - cw_) * 0.5f;
        float pcy_ = play_y + btn_h * 0.5f;
        if (g_ui_assets.btn_x) {
            gfx_draw_image_scaled(g_ui_assets.btn_x, floorf(cx_ + 0.5f), floorf(pcy_ - isz * 0.525f + 0.5f), isz, isz, gfx_rgba(255, 255, 255, 255));
            cx_ += isz + igap;
        }
        float ty_ = pcy_ - 0.6375f * (float)pf_;
        gfx_draw_text(cx_ + 1.0f, ty_ + 1.0f, pf_, gfx_rgba(0, 0, 0, 95), ptxt_);
        gfx_draw_text(cx_, ty_, pf_, gfx_rgba(255, 255, 255, 255), ptxt_);
    }

    /* Compact Cartridge / Hidden badges tucked cleanly in bottom-left footer margin if applicable */
    {
        float sx = cov_x + 8.0f, sy = cov_y + 8.0f;
        if (g->is_cartridge && g_ui_assets.cart_on) {
            gfx_draw_image_scaled(g_ui_assets.cart_on, sx, sy, 22.0f, 22.0f, white);
            sx += 28.0f;
        }
        if (g->is_hidden && g_ui_assets.opt_hide) {
            gfx_draw_image_scaled(g_ui_assets.opt_hide, sx, sy, 22.0f, 22.0f, muted);
        } else if (g->is_hidden && g_ui_assets.hidden_large) {
            gfx_draw_image_scaled(g_ui_assets.hidden_large, sx, sy, 22.0f, 22.0f, white);
        }
    }

    /* 3. Right/Main Area: Title + Focusable Favorite Heart + Compact Metadata Row */
    /* One-line titles start at the top margin; a wrapped title starts higher so the badge row still clears the panel */
    float title_y = ((float)gfx_text_width(g->apptitle, 24) > main_w - 40.0f) ? 28.0f : 48.0f;
    float after_title_y = draw_ps5_wrapped_title_with_heart(main_x, title_y, main_w, g, &s_ps_heart_x, &s_ps_heart_y);
    if (zone == 3) {
        ui_mf_outline(s_ps_heart_x - 6.0f, s_ps_heart_y - 6.0f, 36.0f, 36.0f, 18, hl_col, 2, 2);
    }

    /* PS5 white rounded system badge + single clean metadata line */
    {
        const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
        if (!sys_lbl || !sys_lbl[0]) sys_lbl = "PS Vita";
        char sys_up[48];
        int si = 0;
        for (; sys_lbl[si] && si < 47; si++) {
            char ch = sys_lbl[si];
            if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
            sys_up[si] = ch;
        }
        sys_up[si] = '\0';

        float by = after_title_y + 4.0f;
        float bh = 22.0f;
        int sw = gfx_text_width(sys_up, 13);
        float bw = (float)sw + 16.0f;
        ui_ps5_round_rect(main_x, by, main_x + bw, by + bh, det_r(4), gfx_rgba(242, 246, 252, 238));
        gfx_draw_text(main_x + 8.0f, by + 3.0f, 13, gfx_rgba(32, 36, 46, 255), sys_up);

        char mline[256] = "";
        if (s_cached_ver[0]) snprintf(mline, sizeof(mline), "v%s", s_cached_ver);
        if (s_cached_size[0] && g->app_type != 42) {
            if (mline[0]) strncat(mline, "   •   ", sizeof(mline) - strlen(mline) - 1);
            strncat(mline, s_cached_size, sizeof(mline) - strlen(mline) - 1);
        }
        if (s_cached_pt[0]) {
            if (mline[0]) strncat(mline, "   •   ", sizeof(mline) - strlen(mline) - 1);
            strncat(mline, s_cached_pt, sizeof(mline) - strlen(mline) - 1);
        }
        if (s_cached_lp[0]) {
            if (mline[0]) strncat(mline, "   •   ", sizeof(mline) - strlen(mline) - 1);
            strncat(mline, s_cached_lp, sizeof(mline) - strlen(mline) - 1);
        }
        if (mline[0]) {
            gfx_draw_text_clipped(main_x + bw + 14.0f, by + 1.0f, main_w - bw - 14.0f, 16, muted, mline);
        }
    }

    /* 4. Bigger PS5 Smoked-Glass Tabbed Panel (INFO / ARTWORK / CATEGORY / OPTIONS) */
    ui_ps5_round_rect(main_x, panel_y0, main_x + main_w, panel_y1, det_r(14), panel_bg);
    ui_mf_outline(main_x, panel_y0, main_w, panel_y1 - panel_y0, det_r(14), panel_edge, 1, 0);
    gfx_fill_rect(main_x + 18.0f, tab_div_y, main_w - 36.0f, 1.0f, gfx_rgba(255, 255, 255, 30));

    {
        float total_tw = (float)nt * tab_pill_w + (float)(nt - 1) * tab_pill_gap;
        float bx = main_x + floorf((main_w - total_tw) * 0.5f);
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_ps_tab);
            bool focused_pill = (on && zone == 1);
            unsigned int bg, fg;
            if (focused_pill) {
                ui_mf_outline(bx, tab_pill_y, tab_pill_w, tab_pill_h, det_r(16), hl_col, 2, 3);
                bg = sw ? gfx_rgba(38, 184, 226, 255) : gfx_rgba(232, 236, 244, 240);
                fg = gfx_rgba(16, 18, 26, 255);
            } else if (on) {
                bg = sw ? gfx_rgba(66, 70, 74, 255) : gfx_rgba(255, 255, 255, 44);
                fg = white;
            } else {
                bg = sw ? gfx_rgba(52, 54, 56, 240) : gfx_rgba(255, 255, 255, 14);
                fg = dim_txt;
            }
            ui_ps5_round_rect(bx, tab_pill_y, bx + tab_pill_w, tab_pill_y + tab_pill_h, det_r(16), bg);
            if (on && !focused_pill) {
                ui_mf_outline(bx, tab_pill_y, tab_pill_w, tab_pill_h, det_r(16), gfx_rgba(255, 255, 255, 96), 1, 0);
            }
            gfx_draw_text_center(bx + tab_pill_w * 0.5f, tab_pill_y + 6.0f, 16, fg, tabs[i]);
            bx += tab_pill_w + tab_pill_gap;
        }
    }

    /* Tab Content */
    if (strcmp(tabname, "INFO") == 0) {
        /* 1. Full cached / auto-fetched game description at top of INFO tab (up to 10 lines) */
        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
        float meta_y0 = tab_row_y0;
        if (dst == GDESC_READY && desc[0]) {
            int lines = gfx_draw_text_wrapped(main_x + 22.0f, tab_row_y0, main_w - 44.0f, 21.0f, 16,
                                              gfx_rgba(234, 240, 250, 248), desc, 10);
            if (lines < 1) lines = 1;
            float div_y = tab_row_y0 + (float)lines * 21.0f + 8.0f;
            if (div_y + 24.0f < panel_y1) {
                gfx_fill_rect(main_x + 22.0f, div_y, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 26));
                meta_y0 = div_y + 9.0f;
            } else {
                meta_y0 = panel_y1;
            }
        } else if (dst == GDESC_LOADING) {
            gfx_draw_text(main_x + 22.0f, tab_row_y0 + 2.0f, 16, dim_txt, lang_get(LK_Loading_description));
            gfx_fill_rect(main_x + 22.0f, tab_row_y0 + 28.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            meta_y0 = tab_row_y0 + 38.0f;
        } else {
            gfx_draw_text(main_x + 22.0f, tab_row_y0 + 2.0f, 16, dim_txt, lang_get(LK_No_description));
            gfx_fill_rect(main_x + 22.0f, tab_row_y0 + 28.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            meta_y0 = tab_row_y0 + 38.0f;
        }

        /* 2. Clean compact 2-column metadata grid below description */
        struct { const char *k; char v[256]; } irows[6];
        int nr = 0;
        if ((g->app_type <= 3 || g->app_type == 39 || g->app_type == 40 || g->app_type == 42) && g->name[0]) {
            irows[nr].k = "App ID";
            snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", g->name);
            nr++;
        }
        irows[nr].k = "Compatibility";
        snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", ui_compat_label(g->compat_status));
        nr++;
        if (g_app.cfg.setShowCores == 1 && cores_get_system_id_for_apptype(g->app_type) != NULL) {
            const char *sid = cores_get_system_id_for_apptype(g->app_type);
            const char *cov_id = cores_get_game_override(g->game_path);
            char cname[96] = "";
            if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
            irows[nr].k = "Emulator Core";
            snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", cname[0] ? cname : lang_get(LK_Use_Global));
            nr++;
        }
        {
            char cols_str[256] = "";
            for (int ci = 0; ci < g_app.collection_count; ci++) {
                if (cache_is_in_collection(ci, g)) {
                    if (cols_str[0]) strncat(cols_str, ", ", sizeof(cols_str) - strlen(cols_str) - 1);
                    strncat(cols_str, g_app.collections[ci].display_name, sizeof(cols_str) - strlen(cols_str) - 1);
                }
            }
            if (cols_str[0]) {
                irows[nr].k = "Collections";
                snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", cols_str);
                nr++;
            }
        }
        if (g->game_path[0] && nr < 6) {
            irows[nr].k = "Location";
            snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", g->game_path);
            nr++;
        }

        int grid_cnt = nr;
        bool has_loc_full = (nr > 0 && strcmp(irows[nr - 1].k, "Location") == 0);
        if (has_loc_full) grid_cnt = nr - 1;

        float col_w = (main_w - 56.0f) * 0.5f;
        int pairs = (grid_cnt + 1) / 2;
        for (int i = 0; i < grid_cnt; i++) {
            int c = i % 2;
            int r = i / 2;
            float rx = main_x + 22.0f + (float)c * (col_w + 16.0f);
            float ry = meta_y0 + (float)r * 34.0f;
            if (ry + 28.0f > panel_y1 - 6.0f) break;
            gfx_draw_text(rx, ry, 12, dim_txt, irows[i].k);
            gfx_draw_text_clipped(rx, ry + 13.0f, col_w - 4.0f, 15, white, irows[i].v);
        }
        if (has_loc_full) {
            float ly = meta_y0 + (float)pairs * 34.0f;
            if (ly + 28.0f <= panel_y1 - 6.0f) {
                gfx_draw_text(main_x + 22.0f, ly, 12, dim_txt, "Location");
                gfx_draw_text_clipped(main_x + 22.0f, ly + 13.0f, main_w - 44.0f, 14, muted, irows[nr - 1].v);
            }
        }
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background" : "Logo"));
        const char *labels[6] = { lang_get(LK_Download_Artwork), lang_get(LK_Portrait_Cover), lang_get(LK_Square_Cover), lang_get(LK_Enlarged_Cover), lang_get(LK_Background_Source), lang_get(LK_Logo_Source) };
        const char *vals[6] = {
            base_a,
            config_art_source_name(config_get_art_source(g->name, 0)),
            config_art_source_name(config_get_art_source(g->name, 4)),
            config_art_source_name(config_get_art_source(g->name, 3)),
            config_art_source_name(config_get_art_source(g->name, 1)),
            art_picker_src_label(2, config_get_art_source(g->name, 2))
        };
        float art_rh = 36.0f;
        for (int r = 0; r < 6; r++) {
            float ry = tab_row_y0 + (float)r * art_rh;
            bool sel = (zone == 2 && s_ps_tab_row == r);
            if (sel) {
                draw_ps5_row_pill(main_x + 16.0f, ry, main_x + main_w - 16.0f, ry + art_rh - 4.0f);
            } else if (r + 1 < 6) {
                gfx_fill_rect(main_x + 24.0f, ry + art_rh - 2.0f, main_w - 48.0f, 1.0f, gfx_rgba(255, 255, 255, 24));
            }
            gfx_draw_text(main_x + 30.0f, ry + 6.0f, 17, sel ? white : muted, labels[r]);
            int vw = gfx_text_width(vals[r], 17);
            float vx = main_x + main_w - 46.0f - (float)vw;
            gfx_draw_text(vx, ry + 6.0f, 17, white, vals[r]);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 14.0f, sel ? white : muted);
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        float ry = tab_row_y0;
        bool sel = (zone == 2 && s_ps_tab_row == 0);
        if (sel) {
            draw_ps5_row_pill(main_x + 16.0f, ry, main_x + main_w - 16.0f, ry + tab_row_h - 4.0f);
        }
        const char *lbl = "Override Category";
        const char *val_s = ovr_name(cur_ov);
        gfx_draw_text(main_x + 30.0f, ry + 10.0f, 18, sel ? white : muted, lbl);
        int vw = gfx_text_width(val_s, 18);
        gfx_draw_text(main_x + main_w - 46.0f - (float)vw, ry + 10.0f, 18, white, val_s);
        mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 19.0f, sel ? white : muted);
        {
            float ay = ry + tab_row_h;
            bool sel2 = (zone == 2 && s_ps_tab_row == 1);
            if (sel2) draw_ps5_row_pill(main_x + 16.0f, ay, main_x + main_w - 16.0f, ay + tab_row_h - 4.0f);
            gfx_draw_text(main_x + 30.0f, ay + 10.0f, 18, sel2 ? white : muted, lang_get(LK_Add_to_collection));
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        const int opt_vis = 6;
        int end_opt = s_ps_opt_scroll + opt_vis;
        if (end_opt > opt_cnt) end_opt = opt_cnt;

        for (int i = s_ps_opt_scroll; i < end_opt; i++) {
            int vr = i - s_ps_opt_scroll;
            float ry = tab_row_y0 + (float)vr * tab_row_h;
            bool sel = (zone == 2 && s_ps_tab_row == i);
            if (sel) {
                draw_ps5_row_pill(main_x + 16.0f, ry, main_x + main_w - 18.0f, ry + tab_row_h - 4.0f);
            } else if (i + 1 < end_opt) {
                gfx_fill_rect(main_x + 24.0f, ry + tab_row_h - 2.0f, main_w - 48.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            }
            unsigned int rcol = (opt_rows[i].act == M20_UNINSTALL)
                              ? (sel ? gfx_rgba(255, 118, 130, 255) : gfx_rgba(245, 96, 112, 235))
                              : (sel ? white : muted);
            draw_ps5_opt_icon(opt_rows[i].act, main_x + 28.0f, ry + 9.0f, rcol, g);

            if (opt_rows[i].act == M20_COMPAT) {
                const char *cv = ui_compat_label(g->compat_status);
                gfx_draw_text(main_x + 64.0f, ry + 10.0f, 18, rcol, "Compatibility");
                int vw = gfx_text_width(cv, 18);
                gfx_draw_text(main_x + main_w - 48.0f - (float)vw, ry + 10.0f, 18, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 19.0f, rcol);
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                const char *cv = cname[0] ? cname : lang_get(LK_Use_Global);
                gfx_draw_text(main_x + 64.0f, ry + 10.0f, 18, rcol, lang_get(LK_Emulator_Core));
                int vw = gfx_text_width(cv, 17);
                gfx_draw_text(main_x + main_w - 34.0f - (float)vw, ry + 11.0f, 17, white, cv);
            } else {
                gfx_draw_text_clipped(main_x + 64.0f, ry + 10.0f, main_w - 94.0f, 18, rcol, opt_rows[i].label);
            }
        }

        /* Subtle vertical scrollbar when options exceed 6 rows */
        if (opt_cnt > opt_vis) {
            float track_y = tab_row_y0 + 4.0f;
            float track_h = (float)opt_vis * tab_row_h - 12.0f;
            float thumb_h = fmaxf(28.0f, track_h * ((float)opt_vis / (float)opt_cnt));
            float frac = (float)s_ps_opt_scroll / (float)(opt_cnt - opt_vis);
            float thumb_y = track_y + frac * (track_h - thumb_h);
            ui_ps5_round_rect(main_x + main_w - 10.0f, track_y, main_x + main_w - 6.0f, track_y + track_h, 2, gfx_rgba(255, 255, 255, 24));
            ui_ps5_round_rect(main_x + main_w - 10.0f, thumb_y, main_x + main_w - 6.0f, thumb_y + thumb_h, 2, gfx_rgba(255, 255, 255, 130));
        }
    }

    /* 5. Clean Minimal PSish Footer Hints */
    if (!inactive) {
        const char *xlbl = (zone == 0) ? lang_get(LK_Launch)
                         : ((zone == 3) ? lang_get(LK_Favorites) : lang_get(LK_Select));
        MskinFooterItem fitems[2] = {
            { g_ui_assets.btn_x, xlbl },
            { g_ui_assets.btn_o, mskin_o_label() }
        };
        mskin_draw_footer_hints(fitems, 2, false);
    }
}

/* Bigger floating PS5 smoked-glass Options popup with crisp 64x64 vector icons (shown only when m==20) */
static void ps5_draw_options_popup(const GameEntry *g, const M20Row *rows, int cnt) {
    const float card_x = 474.0f, card_y = 32.0f, card_w = 446.0f, card_h = 456.0f;
    const float opt_y0 = 100.0f, opt_rh = 46.0f;
    const int   opt_vis = 8;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int muted = gfx_rgba(196, 202, 214, 240);

    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 118));

    ui_ps5_round_rect(card_x + 5.0f, card_y + 7.0f, card_x + card_w + 7.0f, card_y + card_h + 9.0f, 18, gfx_rgba(0, 0, 0, 155));
    ui_ps5_round_rect(card_x, card_y, card_x + card_w, card_y + card_h, 16, gfx_rgba(16, 17, 24, 248));
    ui_mf_outline(card_x, card_y, card_w, card_h, 16, gfx_rgba(255, 255, 255, 68), 1, 0);

    gfx_draw_text_center(card_x + card_w * 0.5f, card_y + 18.0f, 23, white, lang_get(LK_Options));
    gfx_fill_rect(card_x + 22.0f, card_y + 56.0f, card_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 38));

    int end_opt = s_gscroll + opt_vis;
    if (end_opt > cnt) end_opt = cnt;
    for (int i = s_gscroll; i < end_opt; i++) {
        int vr = i - s_gscroll;
        float ry = opt_y0 + (float)vr * opt_rh;
        bool sel = (s_gsel == i);
        if (sel) {
            draw_ps5_row_pill(card_x + 14.0f, ry, card_x + card_w - 14.0f, ry + opt_rh - 4.0f);
        }

        unsigned int rcol = sel ? white : muted;
        draw_ps5_opt_icon(rows[i].act, card_x + 28.0f, ry + 9.0f, rcol, g);

        char rlabel[160];
        bool is_dd = (rows[i].act == M20_COMPAT);
        if (rows[i].act == M20_COMPAT) {
            snprintf(rlabel, sizeof(rlabel), "Compatibility: %s", ui_compat_label(g->compat_status));
        } else if (rows[i].act == M20_EMU_CORE) {
            const char *sid = cores_get_system_id_for_apptype(g->app_type);
            const char *cov_id = cores_get_game_override(g->game_path);
            char cname[64] = "";
            if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
            snprintf(rlabel, sizeof(rlabel), "Emulator Core: %s", cname[0] ? cname : lang_get(LK_Use_Global));
        } else {
            snprintf(rlabel, sizeof(rlabel), "%s", rows[i].label);
        }
        gfx_draw_text_clipped(card_x + 66.0f, ry + 10.0f, card_w - (is_dd ? 106.0f : 86.0f), 20, rcol, rlabel);
        if (is_dd) {
            mskin_draw_dropdown_caret(card_x + card_w - 34.0f, ry + 19.0f, rcol);
        }
    }

    MskinFooterItem fitems[2] = {
        { g_ui_assets.btn_x, lang_get(LK_Select) },
        { g_ui_assets.btn_o, mskin_o_label() }
    };
    mskin_draw_footer_hints(fitems, 2, false);
}

/* ---------- Update ---------- */

void menus_game_update(void) {
    if (mskin_dd_update()) return;
    if (art_picker_update(focused_game_mut())) return;

    int m = g_app.show_menu;
    GameEntry *g = focused_game_mut();
    if (!g && m != 24 && m != 25 && m != 26) { gback(0); return; }

    const InputState *in = input_get();
    int touched_row = -1;
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        touched_row = mskin_check_row_hit(in->touch_x, in->touch_y);
    }

    if (m == 1) {
        if (g_app.cfg.ps5ViewStyle == VIEW_DECKISH) { dk_det_update(g); return; }
        if (det_ps5_style()) { ps5_det_update(g); return; }

        if (input_cancel_pressed()) {
            gback(0);
            return;
        }
        if (input_pressed(SCE_CTRL_TRIANGLE)) {
            audio_play_click();
            g_app.show_menu = 20;
            menus_game_reset(20);
            return;
        }
        if (input_pressed(SCE_CTRL_SQUARE)) {
            audio_play_click();
            config_set_favorite(g->name, !g->is_favourite);
            g->is_favourite = !g->is_favourite;
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
            return;
        }

        bool has_ovr = can_override_category(g);
        bool has_art = (g->app_type != 39 && g->app_type != 41 && g->app_type != 42);
        bool has_un  = can_uninstall_game(g);
        /* Row 0 = Play Game; if has_art: 1..6; if has_ovr: Override; if has_un: Uninstall */
        int row_cnt = 1 + (has_art ? 6 : 0) + (has_ovr ? 1 : 0) + (has_un ? 1 : 0);
        int ovr_row = 1 + (has_art ? 6 : 0);
        int un_row  = ovr_row + (has_ovr ? 1 : 0);

        if (s_gsel >= row_cnt) s_gsel = row_cnt - 1;
        if (s_gsel < 0) s_gsel = 0;
        if (input_repeated(SCE_CTRL_UP)) {
            s_gsel = (s_gsel > 0) ? (s_gsel - 1) : (row_cnt - 1);
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_DOWN)) {
            s_gsel = (s_gsel + 1) % row_cnt;
            audio_play_click();
        }

        /* Touch hit on rows or favorite heart beside title */
        bool accept_touch = false;
        if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            bool wide = lang_is_wide_info_screen(g_app.cfg.setLanguage);
            float px1 = wide ? 494.0f : 470.0f;
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            if (tx >= px1 - 62.0f && tx <= px1 - 12.0f && ty >= 164.0f && ty <= 206.0f) {
                audio_play_click();
                config_set_favorite(g->name, !g->is_favourite);
                g->is_favourite = !g->is_favourite;
                cache_rebuild_all_and_favorites();
                cache_rebuild_active_list();
                return;
            }
            if (tx >= 24.0f && tx <= px1 && ty >= 244.0f && ty <= 244.0f + (float)row_cnt * 26.0f) {
                int r = (int)((ty - 244.0f) / 26.0f);
                if (r >= 0 && r < row_cnt) {
                    s_gsel = r;
                    accept_touch = true;
                }
            }
        }

        if (input_accept_pressed() || accept_touch) {
            audio_play_click();
            if (s_gsel == 0) {
                launcher_launch_game(g);
                return;
            } else if (has_art && s_gsel == 1) {
                open_dl_art_dd(1, 1);
            } else if (has_art && s_gsel >= 2 && s_gsel <= 6) {
                static const int std_kinds[5] = { 0, 4, 3, 1, 2 };
                open_art_src_dd(1, s_gsel, g, std_kinds[s_gsel - 2]);
            } else if (has_ovr && s_gsel == ovr_row) {
                open_ovr_cat_dd(1, ovr_row, g);
            } else if (has_un && s_gsel == un_row) {
                perform_uninstall_game(g);
                return;
            }
        }
    } else if (m == 20) {
        M20Row rows[12];
        int cnt = 0;
        build_m20_rows(g, rows, &cnt);
        bool ps_pop = (s_ps_behind && det_ps5_style());
        gnav(cnt, ps_pop ? 8 : 10);
        if (ps_pop && in->touch_just_released &&
            fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            if (tx >= 474.0f && tx <= 920.0f && ty >= 100.0f && ty <= 488.0f) {
                int r = s_gscroll + (int)((ty - 100.0f) / 46.0f);
                if (r >= 0 && r < cnt) touched_row = r;
            } else {
                gback(1);
                return;
            }
        }
        if (touched_row >= 0 && touched_row < cnt) s_gsel = touched_row;
        if (input_cancel_pressed() || (ps_pop && input_pressed(SCE_CTRL_TRIANGLE))) {
            gback((s_dk_behind || s_ps_behind) ? 1 : s_m20_parent);
            return;
        }

        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            exec_m20_action(g, rows[s_gsel].act, false);
            return;
        }
    } else if (m == 21) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        gnav(8, 8);
        if (touched_row >= 0 && touched_row < 8) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) {
                launcher_set_adrenaline_opts(g->name, &s_adr_edit);
                gback(opt_ret);
                return;
            }
            if (s_gsel >= 1 && s_gsel <= 7) {
                open_adr_opt_dd(s_gsel);
            }
        }
    } else if (m == 22) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        gnav(3, 3);
        if (touched_row >= 0 && touched_row < 3) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        int total_opts = 1 + g_app.collection_count; /* 0=New, 1..count=existing */
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { gback(opt_ret); return; }
            if (s_gsel == 1) {
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                memset(opts, 0, sizeof(opts));
                int cnt = (total_opts < MSKIN_DD_MAX_OPTS) ? total_opts : MSKIN_DD_MAX_OPTS;
                snprintf(opts[0].label, 96, "%s", lang_get(LK_New_collection));
                for (int i = 1; i < cnt; i++) {
                    snprintf(opts[i].label, 96, "%s", g_app.collections[i - 1].display_name);
                }
                mskin_dd_open(22, 1, opts, cnt, s_col_pick_idx + 1, false, true, dd_col_pick, NULL, NULL);
            } else if (s_gsel == 2) {
                if (s_col_pick_idx == 0) {
                    char cname[64] = "";
                    if (input_ime_run(lang_get(LK_New_collection_name), "", cname, 40) && cname[0]) {
                        int nc = cache_create_collection(cname);
                        if (nc >= 0) {
                            cache_add_to_collection(nc, g);
                            gback(opt_ret);
                            return;
                        }
                    }
                } else {
                    int ci = s_col_pick_idx - 1;
                    if (ci >= 0 && ci < g_app.collection_count) {
                        cache_add_to_collection(ci, g);
                        gback(opt_ret);
                        return;
                    }
                }
            }
        }
    } else if (m == 23) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        gnav(3, 3);
        if (touched_row >= 0 && touched_row < 3) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { gback(opt_ret); return; }
            if (s_gsel == 1 && s_rem_col_count > 0) {
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                memset(opts, 0, sizeof(opts));
                int cnt = (s_rem_col_count < MSKIN_DD_MAX_OPTS) ? s_rem_col_count : MSKIN_DD_MAX_OPTS;
                for (int i = 0; i < cnt; i++) {
                    snprintf(opts[i].label, 96, "%s", g_app.collections[s_rem_col_indices[i]].display_name);
                }
                mskin_dd_open(23, 1, opts, cnt, s_rem_pick_idx + 1, false, true, dd_rem_pick, NULL, NULL);
            } else if (s_gsel == 2 && s_rem_pick_idx >= 0 && s_rem_pick_idx < s_rem_col_count) {
                cache_remove_from_collection(s_rem_col_indices[s_rem_pick_idx], g);
                gback(opt_ret);
                return;
            }
        }
    } else if (m == 24) {
        gnav(5, 5);
        if (touched_row >= 0 && touched_row < 5) s_gsel = touched_row;
        if (input_cancel_pressed()) { g_app.show_menu = 3; menus_settings_reset(3); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { g_app.show_menu = 3; menus_settings_reset(3); return; }
            if (g_app.collection_count == 0) return;
            if (s_gsel == 1) {
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                memset(opts, 0, sizeof(opts));
                int cnt = (g_app.collection_count < MSKIN_DD_MAX_OPTS) ? g_app.collection_count : MSKIN_DD_MAX_OPTS;
                for (int i = 0; i < cnt; i++) {
                    snprintf(opts[i].label, 96, "%s", g_app.collections[i].display_name);
                }
                mskin_dd_open(24, 1, opts, cnt, s_edit_col_idx + 1, false, false, dd_edit_col_pick, NULL, NULL);
            } else if (s_gsel == 2) {
                s_sort_col_idx = s_edit_col_idx;
                g_app.show_menu = 26;
                menus_game_reset(26);
            } else if (s_gsel == 3) {
                char nn[64]; snprintf(nn, sizeof(nn), "%s", g_app.collections[s_edit_col_idx].display_name);
                if (input_ime_run(lang_get(LK_Rename), nn, nn, 40) && nn[0]) {
                    cache_rename_collection(s_edit_col_idx, nn);
                }
            } else if (s_gsel == 4) {
                if (input_msg_confirm(lang_get(LK_Delete_collection_q))) {
                    cache_delete_collection(s_edit_col_idx);
                    if (s_edit_col_idx >= g_app.collection_count && s_edit_col_idx > 0) s_edit_col_idx--;
                }
            }
        }
    } else if (m == 25) {
        gnav(6, 6);
        if (touched_row >= 0 && touched_row < 6) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(0); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            switch (s_gsel) {
                case 0: {
                    const char *fnames[5] = {
                        lang_get(LK_All_Games), lang_get(LK_Favorites_Only), lang_get(LK_Hidden_Games), lang_get(LK_Missing_Covers), lang_get(LK_Compatibility_Tagged)
                    };
                    MskinDdOpt opts[5];
                    memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 5; i++) snprintf(opts[i].label, 96, "%s", fnames[i]);
                    mskin_dd_open(25, 0, opts, 5, (s_filter_pick % 5) + 1, false, true, dd_filter_pick, NULL, NULL);
                    return;
                }
                case 1:
                    gback(0);
                    ui_open_random_game();
                    return;
                case 2: ui_select_category(47); gback(0); return;
                case 3: ui_select_category(48); gback(0); return;
                case 4: ui_select_category(2);  gback(0); return;
                case 5:
                    if (g) { g_app.show_menu = 22; menus_game_reset(22); }
                    else gback(0);
                    return;
            }
        }
    } else if (m == 26) {
        if (s_sort_col_idx < 0 || s_sort_col_idx >= g_app.collection_count) { gback(24); return; }
        GameList *gl = &g_app.collections[s_sort_col_idx].games;
        int cnt = gl->count + 1;
        if (input_cancel_pressed()) {
            s_sort_grabbed = false;
            cache_save_collection(s_sort_col_idx);
            gback(24);
            return;
        }
        if (input_repeated(SCE_CTRL_UP) && cnt > 1) {
            if (s_sort_grabbed && s_gsel >= 2) {
                GameEntry tmp = gl->items[s_gsel - 1];
                gl->items[s_gsel - 1] = gl->items[s_gsel - 2];
                gl->items[s_gsel - 2] = tmp;
                s_gsel--;
            } else {
                s_gsel = (s_gsel > 0) ? (s_gsel - 1) : (cnt - 1);
            }
            audio_play_click();
        }
        if (input_repeated(SCE_CTRL_DOWN) && cnt > 1) {
            if (s_sort_grabbed && s_gsel >= 1 && s_gsel < cnt - 1) {
                GameEntry tmp = gl->items[s_gsel - 1];
                gl->items[s_gsel - 1] = gl->items[s_gsel];
                gl->items[s_gsel] = tmp;
                s_gsel++;
            } else {
                s_gsel = (s_gsel + 1) % cnt;
            }
            audio_play_click();
        }
        if (s_gsel < s_gscroll) s_gscroll = s_gsel;
        if (s_gsel >= s_gscroll + 8) s_gscroll = s_gsel - 7;
        if (input_accept_pressed() || touched_row >= 0) {
            if (touched_row >= 0 && touched_row < cnt) s_gsel = touched_row;
            audio_play_click();
            if (s_gsel == 0) {
                s_sort_grabbed = false;
                cache_save_collection(s_sort_col_idx);
                gback(24);
                return;
            }
            s_sort_grabbed = !s_sort_grabbed;
        }
    } else if (m == 27) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        const char *sys_id = cores_get_system_id_for_apptype(g->app_type);
        const char *avail[16];
        int acnt = sys_id ? cores_get_available(sys_id, avail, 16) : 0;
        gnav(4, 4);
        if (touched_row >= 0 && touched_row < 4) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { gback(opt_ret); return; }
            if (s_gsel == 1 && acnt > 0) {
                MskinDdOpt opts[17];
                memset(opts, 0, sizeof(opts));
                snprintf(opts[0].label, 96, "%s", lang_get(LK_Use_Global));
                for (int i = 0; i < acnt && i < 16; i++) {
                    cores_format_display_name(sys_id, avail[i], opts[i + 1].label, 96);
                }
                mskin_dd_open(27, 1, opts, acnt + 1, s_gcore_idx + 1, false, true, dd_gcore_pick, NULL, NULL);
            } else if (s_gsel == 3) {
                if (s_gcore_idx == 0) cores_set_game_override(g->game_path, NULL);
                else if (s_gcore_idx - 1 < acnt) cores_set_game_override(g->game_path, avail[s_gcore_idx - 1]);
                gback(opt_ret);
                return;
            }
        }
    }
}

/* ---------- Draw ---------- */

void menus_game_draw(void) {
    int m = g_app.show_menu;
    GameEntry *g = focused_game_mut();
    char val[256];

    /* DECKish Details behind Menus 20..23 & 27 when entered from Menu 1 */
    if (s_dk_behind && ((m >= 20 && m <= 23) || m == 27) && g_app.cfg.ps5ViewStyle == VIEW_DECKISH && g) {
        dk_det_draw(g, true);
    }
    /* PSish-style Details behind Options popup (m==20) & its submenus (21..23, 27) */
    if (s_ps_behind && ((m >= 20 && m <= 23) || m == 27) && det_ps5_style() && g) {
        ps5_det_draw(g, true);
    }

    if (m == 1 && g) {
        if (g_app.cfg.ps5ViewStyle == VIEW_DECKISH) {
            dk_det_draw(g, false);
        } else if (det_ps5_style()) {
            ps5_det_draw(g, false);
        } else {
            refresh_game_meta_cache(g);
            ui_draw_background(g, 0.35f);
            int st = g_app.cfg.ps5ViewStyle;
            bool wide = lang_is_wide_info_screen(g_app.cfg.setLanguage);
            float px1 = wide ? 494.0f : 470.0f;

            if (st == VIEW_NSWISH) {
                gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(45, 45, 45, 220));
                gfx_fill_rect(23.0f, 33.0f, (px1 - 24.0f) + 2.0f, 434.0f, gfx_rgba(84, 84, 84, 255));
                gfx_fill_rect(24.0f, 34.0f, px1 - 24.0f, 432.0f, gfx_rgba(36, 36, 36, 250));
                gfx_fill_rect(46.0f, 488.0f, 868.0f, 1.0f, gfx_rgba(120, 120, 120, 255));
                if (g_ui_assets.nsw_grid_controller) gfx_draw_image(g_ui_assets.nsw_grid_controller, 40.0f, 501.0f);
            } else {
                gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(0, 0, 0, 110));
                ui_ps5_round_rect(23.0f, 33.0f, px1 + 1.0f, 467.0f, 12, ui_theme_color(160));
                ui_ps5_round_rect(24.0f, 34.0f, px1, 466.0f, 11, ui_panel_color(230));
            }

            /* Centered cover */
            const char *std_cov_p = ui_game_cover_path(g, 0);
            const vita2d_texture *cov = std_cov_p[0] ? async_tex_request(std_cov_p) : NULL;
            if (!cov) cov = g_ui_assets.noimg;
            if (cov) {
                int cw = (int)vita2d_texture_get_width(cov), ch = (int)vita2d_texture_get_height(cov);
                if (cw > 0 && ch > 0) {
                    float sc = fminf(170.0f / (float)cw, 116.0f / (float)ch);
                    float dw = floorf((float)cw * sc + 0.5f), dh = floorf((float)ch * sc + 0.5f);
                    gfx_draw_image_scaled(cov, 24.0f + floorf(((px1 - 24.0f) - dw) * 0.5f),
                                          46.0f + floorf((116.0f - dh) * 0.5f), dw, dh, 0xFFFFFFFFU);
                }
            }

            /* Top-right badges (cart / hidden) */
            float ix = wide ? 444.0f : 420.0f;
            if (g->is_cartridge && g_ui_assets.cart_on) {
                gfx_draw_image(g_ui_assets.cart_on, ix, 46.0f);
                ix -= 37.0f;
            }
            if (g->is_hidden && g_ui_assets.hidden_large) { gfx_draw_image(g_ui_assets.hidden_large, ix, 46.0f); }

            /* Title + Favorite Heart right next to the title */
            char tfit[128];
            gfx_fit_text(tfit, sizeof(tfit), g->apptitle, 22, px1 - 108.0f);
            gfx_draw_text(46.0f, 170.0f, 22, gfx_rgba(255, 255, 255, 255), tfit);
            float tw_t = (float)gfx_text_width(tfit, 22);
            float hx = fminf(46.0f + tw_t + 10.0f, px1 - 44.0f);
            vita2d_texture *fimg = g->is_favourite ? g_ui_assets.fav_large_on : g_ui_assets.fav_large_off;
            if (fimg) {
                unsigned int hcol = g->is_favourite ? gfx_rgba(255, 92, 118, 255) : gfx_rgba(255, 255, 255, 130);
                gfx_draw_image_scaled(fimg, hx, 170.0f, 24.0f, 24.0f, hcol);
            }

            /* Compact metadata lines */
            float my = 200.0f;
            const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
            char meta1[192];
            if (g->app_type <= 3 || g->app_type == 39 || g->app_type == 40 || g->app_type == 42) {
                snprintf(meta1, sizeof(meta1), "%s  ·  %s", sys_lbl, g->name);
            } else {
                snprintf(meta1, sizeof(meta1), "%s", sys_lbl);
            }
            gfx_draw_text_clipped(46.0f, my, px1 - 64.0f, 17, gfx_rgba(220, 225, 232, 255), meta1);
            my += 21.0f;

            char meta2[192] = "";
            if (s_cached_ver[0]) snprintf(meta2, sizeof(meta2), "v%s", s_cached_ver);
            if (s_cached_size[0] && g->app_type != 42) {
                if (meta2[0]) strncat(meta2, "  ·  ", sizeof(meta2) - strlen(meta2) - 1);
                strncat(meta2, s_cached_size, sizeof(meta2) - strlen(meta2) - 1);
            }
            if (s_cached_pt[0]) {
                if (meta2[0]) strncat(meta2, "  ·  ", sizeof(meta2) - strlen(meta2) - 1);
                strncat(meta2, s_cached_pt, sizeof(meta2) - strlen(meta2) - 1);
            }
            if (meta2[0]) {
                gfx_draw_text_clipped(46.0f, my, px1 - 64.0f, 16, gfx_rgba(190, 198, 212, 255), meta2);
            }

            /* Row 0 = Play Game; followed by Artwork dropdowns, Override Category, & Uninstall */
            bool has_art = (g->app_type != 39 && g->app_type != 41 && g->app_type != 42);
            bool has_ovr = can_override_category(g);
            bool has_un  = can_uninstall_game(g);
            int row_cnt = 1 + (has_art ? 6 : 0) + (has_ovr ? 1 : 0) + (has_un ? 1 : 0);
            int ovr_row = 1 + (has_art ? 6 : 0);
            int un_row  = ovr_row + (has_ovr ? 1 : 0);
            float row_y0 = 244.0f;
            float row_h  = 26.0f;

            for (int r = 0; r < row_cnt; r++) {
                float ry = row_y0 + (float)r * row_h;
                bool sel = (s_gsel == r);
                bool is_un = (has_un && r == un_row);
                if (sel) {
                    if (is_un) {
                        if (st == VIEW_NSWISH) gfx_fill_rect(24.0f, ry, px1 - 24.0f, 24.0f, gfx_rgba(220, 62, 78, 255));
                        else ui_ps5_round_rect(28.0f, ry, px1 - 4.0f, ry + 24.0f, 7, gfx_rgba(215, 58, 74, 245));
                    } else if (st == VIEW_NSWISH) {
                        gfx_fill_rect(24.0f, ry, px1 - 24.0f, 24.0f, gfx_rgba(38, 184, 226, 255));
                    } else {
                        ui_ps5_round_rect(28.0f, ry, px1 - 4.0f, ry + 24.0f, 7, ui_theme_color(240));
                    }
                } else if (r == 0) {
                    if (st == VIEW_NSWISH) gfx_fill_rect(24.0f, ry, px1 - 24.0f, 24.0f, gfx_rgba(52, 54, 60, 230));
                    else ui_ps5_round_rect(28.0f, ry, px1 - 4.0f, ry + 24.0f, 7, gfx_rgba(255, 255, 255, 26));
                }

                unsigned int fg = is_un
                    ? (sel ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(255, 110, 122, 255))
                    : ((sel && st == VIEW_NSWISH) ? gfx_rgba(16, 20, 24, 255) : gfx_rgba(255, 255, 255, 255));
                if (r == 0) {
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 68.0f, 17, fg, lang_get(LK_Play_Game));
                } else if (has_art && r == 1) {
                    const char *imgt = (s_det_imgcat == 0) ? "All"
                                     : ((s_det_imgcat == 1) ? "Cover"
                                     : ((s_det_imgcat == 2) ? "Background" : "Logo"));
                    snprintf(val, sizeof(val), "Download Artwork:  %s", imgt);
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 90.0f, 16, fg, val);
                    mskin_draw_dropdown_caret(px1 - 26.0f, ry + 10.0f, fg);
                } else if (has_art && r >= 2 && r <= 6) {
                    static const char *slbls[5] = { "Portrait Cover:  ", "Square Cover:  ", "Enlarged Cover:  ", "BG Source:  ", "Logo Source:  " };
                    static const int std_kinds[5] = { 0, 4, 3, 1, 2 };
                    snprintf(val, sizeof(val), "%s%s", slbls[r - 2],
                             art_picker_src_label(std_kinds[r - 2], config_get_art_source(g->name, std_kinds[r - 2])));
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 90.0f, 16, fg, val);
                    mskin_draw_dropdown_caret(px1 - 26.0f, ry + 10.0f, fg);
                } else if (has_ovr && r == ovr_row) {
                    int cur_ov = config_get_override_apptype(g->name);
                    snprintf(val, sizeof(val), "%s%s", lang_get(LK_Override_Category_colon), ovr_name(cur_ov));
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 90.0f, 16, fg, val);
                    mskin_draw_dropdown_caret(px1 - 26.0f, ry + 10.0f, fg);
                } else if (is_un) {
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 68.0f, 16, fg, "Uninstall");
                }
            }

            /* Right-hand themed Game Description card for Xish, NSWish, & Cartridge */
            {
                float dx0 = px1 + 18.0f, dx1 = 936.0f, dw_c = dx1 - dx0;
                if (st == VIEW_NSWISH) {
                    gfx_fill_rect(dx0 - 1.0f, 33.0f, dw_c + 2.0f, 434.0f, gfx_rgba(84, 84, 84, 255));
                    gfx_fill_rect(dx0, 34.0f, dw_c, 432.0f, gfx_rgba(36, 36, 36, 250));
                } else {
                    ui_ps5_round_rect(dx0 - 1.0f, 33.0f, dx1 + 1.0f, 467.0f, 12, ui_theme_color(160));
                    ui_ps5_round_rect(dx0, 34.0f, dx1, 466.0f, 11, ui_panel_color(230));
                }
                gfx_draw_text(dx0 + 22.0f, 52.0f, 20, gfx_rgba(255, 255, 255, 255), "About");
                gfx_fill_rect(dx0 + 22.0f, 82.0f, dw_c - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 42));

                char desc[768] = "";
                GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
                if (dst == GDESC_READY && desc[0]) {
                    gfx_draw_text_wrapped(dx0 + 22.0f, 98.0f, dw_c - 44.0f, 24.0f, 17,
                                          gfx_rgba(232, 238, 246, 255), desc, 13);
                } else if (dst == GDESC_LOADING) {
                    gfx_draw_text(dx0 + 22.0f, 98.0f, 17, gfx_rgba(180, 188, 202, 235), lang_get(LK_Loading_description));
                } else {
                    gfx_draw_text(dx0 + 22.0f, 98.0f, 17, gfx_rgba(160, 168, 182, 215), lang_get(LK_No_description));
                }
            }

            MskinFooterItem fitems[4] = {
                { g_ui_assets.btn_o, mskin_o_label() },
                { g_ui_assets.btn_triangle, lang_get(LK_Options) },
                { g_ui_assets.btn_square, lang_get(LK_Favorites) },
                { g_ui_assets.btn_x, (s_gsel == 0) ? lang_get(LK_Play_Game) : lang_get(LK_Select) }
            };
            mskin_draw_footer_hints(fitems, 4, false);
        }
    } else if (m == 20 && g) {
        M20Row rows[12];
        int cnt = 0;
        build_m20_rows(g, rows, &cnt);
        if (s_ps_behind && det_ps5_style()) {
            ps5_draw_options_popup(g, rows, cnt);
        } else {
            mskin_begin_mini(20, g->apptitle, cnt, s_gsel, 0.0f);
            for (int i = 0; i < cnt; i++) {
                mskin_draw_mini_row(i, rows[i].label, NULL, s_gsel == i, NULL, rows[i].compat);
            }
            mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
            mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
            mskin_end_mini();
        }
    } else if (m == 21) {
        static const char *speeds[15] = {
            NULL, "20/10", "50/25", "75/37", "100/50", "111/55", "122/61", "133/66",
            "166/83", "200/100", "222/111", "266/133", "288/144", "300/150", "333/166"
        };
        const char *drvs[4] = { lang_get(LK_Default), "INFERNO", "MARCH33", "NP9660" };
        const char *bins[4] = { lang_get(LK_Default), "EBOOT.BIN", "EBOOT.OLD", "BOOT.BIN" };
        const char *togs[3] = { lang_get(LK_Default), lang_get(LK_Enable), lang_get(LK_Disable) };
        mskin_begin_mini(21, lang_get(LK_Adrenaline_options), 8, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);

        mskin_mark_dropdown();
        mskin_draw_mini_row(1, lang_get(LK_Driver_colon), drvs[s_adr_edit.driver % 4], s_gsel == 1, NULL, -1);

        mskin_mark_dropdown();
        mskin_draw_mini_row(2, lang_get(LK_Execute_colon), bins[s_adr_edit.bin % 4], s_gsel == 2, NULL, -1);

        mskin_mark_dropdown();
        mskin_draw_mini_row(3, lang_get(LK_Plugins_colon), togs[s_adr_edit.plugins % 3], s_gsel == 3, NULL, -1);

        const char *sp = (s_adr_edit.speed == 0) ? lang_get(LK_Default) : speeds[s_adr_edit.speed % 15];
        mskin_mark_dropdown();
        mskin_draw_mini_row(4, lang_get(LK_CPU_speed_colon), sp ? sp : lang_get(LK_Default), s_gsel == 4, NULL, -1);

        mskin_mark_dropdown();
        mskin_draw_mini_row(5, lang_get(LK_High_memory_colon), togs[s_adr_edit.hm % 3], s_gsel == 5, NULL, -1);

        mskin_mark_dropdown();
        mskin_draw_mini_row(6, lang_get(LK_NoDRM_engine_colon), togs[s_adr_edit.nonpdrm % 3], s_gsel == 6, NULL, -1);

        mskin_mark_dropdown();
        mskin_draw_mini_row(7, lang_get(LK_Suspend_threads_colon), s_adr_edit.suspend ? lang_get(LK_Yes) : lang_get(LK_No), s_gsel == 7, NULL, -1);

        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, (s_gsel == 0) ? lang_get(LK_Save) : lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 22) {
        mskin_begin_mini(22, lang_get(LK_Add_to_collection), 3, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);
        const char *cname = (s_col_pick_idx == 0) ? lang_get(LK_New_collection)
                                                  : g_app.collections[s_col_pick_idx - 1].display_name;
        mskin_mark_dropdown();
        mskin_draw_mini_row(1, lang_get(LK_Collections_colon), cname, s_gsel == 1, NULL, -1);
        mskin_draw_mini_row(2, lang_get(LK_Add_to_collection), NULL, s_gsel == 2, NULL, -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 23) {
        mskin_begin_mini(23, lang_get(LK_Remove_from_collection), 3, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);
        if (s_rem_col_count == 0) {
            snprintf(val, sizeof(val), "%s", lang_get(LK_No_collections));
        } else {
            int ci = s_rem_col_indices[s_rem_pick_idx];
            snprintf(val, sizeof(val), "%s", g_app.collections[ci].display_name);
            mskin_mark_dropdown();
        }
        mskin_draw_mini_row(1, lang_get(LK_Collections_colon), val, s_gsel == 1, NULL, -1);
        mskin_draw_mini_row(2, lang_get(LK_Remove_from_collection), NULL, s_gsel == 2, NULL, -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 24) {
        mskin_begin_page(24, lang_get(LK_Edit_collections), s_gsel, 5, 1, false);
        bool has_c = (g_app.collection_count > 0);
        if (has_c) snprintf(val, sizeof(val), "%s", g_app.collections[s_edit_col_idx].display_name);
        else snprintf(val, sizeof(val), "%s", lang_get(LK_No_collections));
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, false);
        if (has_c) mskin_mark_dropdown();
        mskin_draw_row(1, 139.0f, lang_get(LK_Collections_colon), val, s_gsel == 1, NULL, !has_c);
        mskin_draw_row(2, 186.0f, lang_get(LK_Customise_game_order), NULL, s_gsel == 2, NULL, !has_c);
        mskin_draw_row(3, 233.0f, lang_get(LK_Rename), NULL, s_gsel == 3, NULL, !has_c);
        mskin_draw_row(4, 280.0f, lang_get(LK_Delete), NULL, s_gsel == 4, NULL, !has_c);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 5);
    } else if (m == 25) {
        const char *fnames[5] = {
            lang_get(LK_All_Games), lang_get(LK_Favorites_Only), lang_get(LK_Hidden_Games), lang_get(LK_Missing_Covers), lang_get(LK_Compatibility_Tagged)
        };
        mskin_begin_mini(25, lang_get(LK_Category), 6, s_gsel, 0.0f);
        mskin_mark_dropdown();
        mskin_draw_mini_row(0, fnames[s_filter_pick % 5], NULL, s_gsel == 0, g_ui_assets.setting_icon[SET_IC_FILTER], -1);
        mskin_draw_mini_row(1, lang_get(LK_Random_Game), NULL, s_gsel == 1, g_ui_assets.setting_icon[SET_IC_RANDOM], -1);
        mskin_draw_mini_row(2, lang_get(LK_System_Apps), NULL, s_gsel == 2, g_ui_assets.setting_icon[SET_IC_CATEGORIES], -1);
        mskin_draw_mini_row(3, lang_get(LK_Favorites), NULL, s_gsel == 3, g_ui_assets.setting_icon[SET_IC_HEART], -1);
        mskin_draw_mini_row(4, lang_get(LK_Homebrews), NULL, s_gsel == 4, g_ui_assets.setting_icon[SET_IC_CATEGORIES], -1);
        mskin_draw_mini_row(5, lang_get(LK_Add_to_collection), NULL, s_gsel == 5, g_ui_assets.setting_icon[SET_IC_CATEGORIES], -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 26) {
        const char *ctitle = (s_sort_col_idx >= 0 && s_sort_col_idx < g_app.collection_count)
                           ? g_app.collections[s_sort_col_idx].display_name : lang_get(LK_Customise_game_order);
        GameList *gl = (s_sort_col_idx >= 0 && s_sort_col_idx < g_app.collection_count)
                     ? &g_app.collections[s_sort_col_idx].games : NULL;
        int cnt = gl ? (gl->count + 1) : 1;
        mskin_begin_page(26, ctitle, s_gsel, cnt, 1, false);
        int win = (!mskin_is_sidebar_style() || g_app.cfg.ps5ViewStyle == VIEW_DECKISH) ? s_gscroll : 0;
        for (int r = 0; r < cnt; r++) {
            if (win > 0 && (r < win || r >= win + 8)) continue;
            float y = (!mskin_is_sidebar_style() || g_app.cfg.ps5ViewStyle == VIEW_DECKISH)
                    ? (92.0f + (float)(r - win) * 47.0f) : (92.0f + (float)r * 47.0f);
            if (r == 0) {
                mskin_draw_row(0, y, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, false);
            } else if (gl) {
                snprintf(val, sizeof(val), "#%d%s", r, (s_sort_grabbed && s_gsel == r) ? "  [MOVING]" : "");
                mskin_draw_row(r, y, gl->items[r - 1].apptitle, val, s_gsel == r, NULL, false);
            }
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, s_sort_grabbed ? "Drop" : "Move");
        mskin_end_page(8, win, cnt);
    } else if (m == 27 && g) {
        const char *sys_id = cores_get_system_id_for_apptype(g->app_type);
        const char *avail[16];
        int acnt = sys_id ? cores_get_available(sys_id, avail, 16) : 0;
        const char *glob_id = sys_id ? cores_get_global_core(sys_id) : NULL;
        char glob_name[96] = "-", pick_name[128] = "-";
        if (sys_id && glob_id) cores_format_display_name(sys_id, glob_id, glob_name, sizeof(glob_name));
        if (s_gcore_idx == 0) {
            snprintf(pick_name, sizeof(pick_name), "%s", lang_get(LK_Use_Global));
        } else if (sys_id && s_gcore_idx - 1 < acnt) {
            cores_format_display_name(sys_id, avail[s_gcore_idx - 1], pick_name, sizeof(pick_name));
        }
        mskin_begin_mini(27, lang_get(LK_Emulator_core), 4, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);
        if (acnt > 0) mskin_mark_dropdown();
        mskin_draw_mini_row(1, lang_get(LK_Core_colon), pick_name, s_gsel == 1, NULL, -1);
        mskin_draw_mini_row(2, lang_get(LK_Global_core_colon), glob_name, s_gsel == 2, NULL, -1);
        mskin_draw_mini_row(3, lang_get(LK_Save), NULL, s_gsel == 3, NULL, -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, (s_gsel == 3) ? lang_get(LK_Save) : lang_get(LK_Select));
        mskin_end_mini();
    }

    /* Always draw themed dropdown popup & artwork asset picker on top of ALL game menus & details pages */
    art_picker_draw(g);
    mskin_dd_draw();
}
