#include "core/plugins.h"
#include "ui/art_index.h"
#include "ui/ui_common.h"
#include <psp2/io/dirent.h>
#include "ui/cart_3d.h"
#include "ui/cam_apikey.h"
#include "ui/phone_key.h"
#include "core/retroflow_import.h"
#include "ui/menus_skin.h"
#include "ui/menus_settings.h"
#include "ui/view_psish.h"
#include "ui/view_deckish.h"
#include "ui/view_flixish.h"
#include "ui/view_xish.h"
#include "ui/view_nswish.h"
#include "ui/view_cartridge.h"
#include "core/config.h"
#include "core/systems.h"
#include "core/cache.h"
#include "core/lang.h"
#include "scanner/scanner.h"
#include "scanner/launcher.h"
#include "scanner/scanner.h"
#include "scanner/steamgrid.h"
#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_net.h"
#include "platform/async_tex.h"
#include "platform/dxt_cache.h"
#include "scanner/gamedesc.h"
#include "core/debug_log.h"
#include <psp2/kernel/processmgr.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
UiAssets g_ui_assets;
UiViewState g_ui;
static vita2d_texture *s_wall_tex = NULL;
static char s_wall_path[512] = "";
typedef struct {
    int kind;
    char path[512];
    vita2d_texture *tex;
    uint8_t tint;
    bool has_crop;
    CartLabelCrop crop;
} BgLayer;
static BgLayer s_bg_cur = {0};
static BgLayer s_bg_old = {0};
static uint64_t s_bg_wipe_t0 = 0;
static int s_bg_wipe_dir = 1;
static bool s_bg_wipe_active = false;
static bool s_bg_crossfade_pending = false;
static bool s_bg_is_fade = false;
static char s_bg_pending_path[512] = "";
static char s_bg_id_name[256] = "";
static char s_bg_id_path[512] = "";
static int  s_bg_id_type = -999;
static bool s_bg_id_valid = false;
static int s_bg_settle_frames = 0;
static bool s_bg_path_resolved = false;
static char s_bg_resolved_path[512] = "";
static bool s_loaded_ps5_assets = false;
static bool s_loaded_deck_assets = false;
static bool s_loaded_xish_assets = false;
static bool s_loaded_nsw_assets = false;
static bool s_loaded_menu_assets = false;
static bool s_loaded_compat_assets = false;
static char (*s_music_tracks)[512] = NULL;
static int s_music_count = 0;
static int s_music_idx = 0;
static vita2d_texture *s_rr_tex[41][4];
static bool s_rr_tried[41];
static vita2d_texture *s_ring_tex[41][5][4];
static bool s_ring_tried[41][5];
static vita2d_texture *s_nsw_sys_tex[50];
static bool s_nsw_sys_tried[50];
static vita2d_texture *load_data_tex(const char *name) {
    char p[256];
    snprintf(p, sizeof(p), "app0:/DATA/%s", name);
    return gfx_load_image(p);
}
void ui_common_refresh_button_icons(void) {
    vita2d_wait_rendering_done();
    gfx_free_image(g_ui_assets.btn_x);
    gfx_free_image(g_ui_assets.btn_o);
    if (g_app.cfg.setSwap_X_O_buttons) {
        g_ui_assets.btn_x = load_data_tex("o.png");
        g_ui_assets.btn_o = load_data_tex("x.png");
    } else {
        g_ui_assets.btn_x = load_data_tex("x.png");
        g_ui_assets.btn_o = load_data_tex("o.png");
    }
}
static void ensure_tex(vita2d_texture **slot, const char *name) {
    if (!*slot) *slot = load_data_tex(name);
}
void ui_ensure_compat_assets(void) {
    if (s_loaded_compat_assets) return;
    s_loaded_compat_assets = true;
    ensure_tex(&g_ui_assets.compat[0], "compat-unknown.png");
    ensure_tex(&g_ui_assets.compat[1], "compat-verified.png");
    ensure_tex(&g_ui_assets.compat[2], "compat-playable.png");
    ensure_tex(&g_ui_assets.compat[3], "compat-unsupported.png");
}

void ui_ensure_view_icons(void) {
    static bool done = false;
    if (done) return;
    done = true;
    ensure_tex(&g_ui_assets.mf_ic_exit,         "mf_ic_exit.png");
    ensure_tex(&g_ui_assets.fb_file,            "file-browser-file.png");
    ensure_tex(&g_ui_assets.fb_folder_closed,   "file-browser-folder-closed.png");
    ensure_tex(&g_ui_assets.fb_folder_open,     "file-browser-folder-open.png");
    ensure_tex(&g_ui_assets.square,             "square.png");
    ensure_tex(&g_ui_assets.square_check,       "square-check.png");
    ensure_tex(&g_ui_assets.cart_off,           "icon-cart.png");
    ensure_tex(&g_ui_assets.cart_on,            "icon-cart-inserted.png");
    ensure_tex(&g_ui_assets.nsw_grid_controller,"nsw_grid_controller.png");
    ensure_tex(&g_ui_assets.xish_gear,          "xish_ic_gear.png");
    ensure_tex(&g_ui_assets.user,               "user.png");
    static const char *set_names[SET_IC_COUNT] = {
        "theme", "artwork", "categories", "language", "scanning",
        "search", "sounds", "about", "other", "heart",
        "filter", "random", "sort", "sort-up", "sort-down"
    };
    for (int i = 0; i < SET_IC_COUNT; i++) {
        char fn[64];
        snprintf(fn, sizeof(fn), "setting-icon-%s.png", set_names[i]);
        ensure_tex(&g_ui_assets.setting_icon[i], fn);
    }
}
void ui_ensure_menu_assets(void) {
    if (s_loaded_menu_assets) return;
    s_loaded_menu_assets = true;
    ui_ensure_view_icons();
    ui_ensure_compat_assets();
    ensure_tex(&g_ui_assets.fav_large_on,       "fav-large-on.png");
    ensure_tex(&g_ui_assets.fav_large_off,      "fav-large-off.png");
    ensure_tex(&g_ui_assets.hidden_large,       "hidden-large-on.png");
    ensure_tex(&g_ui_assets.opt_heart_on,       "opt_heart_on.png");
    ensure_tex(&g_ui_assets.opt_heart_off,      "opt_heart_off.png");
    ensure_tex(&g_ui_assets.opt_compat,         "opt_compat.png");
    ensure_tex(&g_ui_assets.opt_rename,         "opt_rename.png");
    ensure_tex(&g_ui_assets.opt_hide,           "opt_hide.png");
    ensure_tex(&g_ui_assets.opt_folder,         "opt_folder.png");
    ensure_tex(&g_ui_assets.opt_core,           "opt_core.png");
    ensure_tex(&g_ui_assets.opt_trash,          "opt_trash.png");
}
void ui_ensure_view_assets(int view_style) {
    if (view_style == VIEW_PSISH) {
        if (s_loaded_ps5_assets) return;
        s_loaded_ps5_assets = true;
        ensure_tex(&g_ui_assets.ps5_lib_bg,   "ps5_lib_bg.png");
        ensure_tex(&g_ui_assets.ps5_lib_icon, "ps5_lib_icon.png");
        ensure_tex(&g_ui_assets.lib_glyph,    "lib_glyph.png");
        ensure_tex(&g_ui_assets.user_circle,  "user_circle.png");
        ensure_tex(&g_ui_assets.user_avatar,  "user_circle36.png");
        ensure_tex(&g_ui_assets.xish_search,    "xish_search.png");
        ensure_tex(&g_ui_assets.xish_gear,      "xish_ic_gear.png");
        ensure_tex(&g_ui_assets.badge_new_excl, "badge_new_excl.png");
        ensure_tex(&g_ui_assets.bat_deck,       "bat_deck.png");
        ensure_tex(&g_ui_assets.wifi_deck,      "wifi_deck.png");
        ensure_tex(&g_ui_assets.user,           "user.png");
        return;
    }
    if (view_style == VIEW_DECKISH || view_style == VIEW_FLIXISH || view_style == VIEW_CARTRIDGE) {
        if (!s_loaded_deck_assets) {
            s_loaded_deck_assets = true;
            ensure_tex(&g_ui_assets.bat_deck,         "bat_deck.png");
            ensure_tex(&g_ui_assets.wifi_deck,        "wifi_deck.png");
            ensure_tex(&g_ui_assets.xish_search,      "xish_search.png");
            ensure_tex(&g_ui_assets.xish_gear,        "xish_ic_gear.png");
            ensure_tex(&g_ui_assets.xish_grid,        "xish_ic_grid.png");
            ensure_tex(&g_ui_assets.xish_lib,         "xish_ic_lib.png");
            ensure_tex(&g_ui_assets.fb_folder_closed, "file-browser-folder-closed.png");
            ensure_tex(&g_ui_assets.mf_ic_exit,       "mf_ic_exit.png");
            ensure_tex(&g_ui_assets.setting_icon[SET_IC_FILTER], "setting-icon-filter.png");
            ensure_tex(&g_ui_assets.setting_icon[SET_IC_SORT],   "setting-icon-sort.png");
            ensure_tex(&g_ui_assets.setting_icon[SET_IC_HEART],  "setting-icon-heart.png");
            ensure_tex(&g_ui_assets.setting_icon[SET_IC_SEARCH], "setting-icon-search.png");
            ensure_tex(&g_ui_assets.setting_icon[SET_IC_OTHER],  "setting-icon-other.png");
        }
    }
    if (view_style == VIEW_XISH) {
        if (s_loaded_xish_assets) return;
        s_loaded_xish_assets = true;
        ensure_tex(&g_ui_assets.bat_deck,         "bat_deck.png");
        ensure_tex(&g_ui_assets.wifi_deck,        "wifi_deck.png");
        ensure_tex(&g_ui_assets.sh_wg_l,          "sh_wg_l.png");
        ensure_tex(&g_ui_assets.sh_wg_r,          "sh_wg_r.png");
        ensure_tex(&g_ui_assets.xish_avatar,      "xish_avatar.png");
        ensure_tex(&g_ui_assets.xish_search,      "xish_search.png");
        ensure_tex(&g_ui_assets.xish_gear,        "xish_ic_gear.png");
        ensure_tex(&g_ui_assets.xish_grid,        "xish_ic_grid.png");
        ensure_tex(&g_ui_assets.xish_lib,         "xish_ic_lib.png");
        ensure_tex(&g_ui_assets.fb_folder_closed, "file-browser-folder-closed.png");
        ensure_tex(&g_ui_assets.nsw_cat_ring_hl,  "nsw-cat-ring-hl.png");
        ensure_tex(&g_ui_assets.xish_logo,        "xish_logo_256.png");
    } else if (view_style == VIEW_NSWISH || view_style == VIEW_CARTRIDGE) {
        if (s_loaded_nsw_assets) return;
        s_loaded_nsw_assets = true;
        ensure_tex(&g_ui_assets.xish_search, "xish_search.png");
        ensure_tex(&g_ui_assets.user,                "user.png");
        ensure_tex(&g_ui_assets.user_avatar,         "user_circle36.png");
        ensure_tex(&g_ui_assets.nsw_logo,            "nsw_logo_256.png");
        ensure_tex(&g_ui_assets.nsw_eshop,           "nsw-eshop.png");
        ensure_tex(&g_ui_assets.nsw_album,           "nsw-album.png");
        ensure_tex(&g_ui_assets.nsw_grid_icon,       "nsw_grid_icon.png");
        ensure_tex(&g_ui_assets.nsw_grid_controller, "nsw_grid_controller.png");
        ensure_tex(&g_ui_assets.nsw_grid_l_badge,    "nsw_grid_l_badge.png");
        ensure_tex(&g_ui_assets.nsw_grid_r_badge,    "nsw_grid_r_badge.png");
        ensure_tex(&g_ui_assets.nsw_cat_shadow,      "nsw-cat-shadow.png");
        ensure_tex(&g_ui_assets.nsw_cat_ring_hl,     "nsw-cat-ring-hl.png");
        static const char *nsw_cat_names[NSW_CAT_ICON_COUNT] = {
            "ring", "cube", "crown", "diamond", "cylinder",
            "dice1", "dice2", "dice3", "dice4", "dice5", "dice6", "settings"
        };
        for (int i = 0; i < NSW_CAT_ICON_COUNT; i++) {
            char fn[64];
            snprintf(fn, sizeof(fn), "nsw-cat-%s.png", nsw_cat_names[i]);
            ensure_tex(&g_ui_assets.nsw_cat[i][0], fn);
            snprintf(fn, sizeof(fn), "nsw-cat-%s-dark.png", nsw_cat_names[i]);
            ensure_tex(&g_ui_assets.nsw_cat[i][1], fn);
        }
    }
}
void ui_common_init(void) {
    rf_clear_dir_cache();
    vita2d_texture *early_bg = g_ui_assets.default_bg;
    memset(&g_ui_assets, 0, sizeof(g_ui_assets));
    g_ui_assets.default_bg = early_bg;
    memset(&g_ui, 0, sizeof(g_ui));
    memset(s_rr_tex, 0, sizeof(s_rr_tex));
    memset(s_rr_tried, 0, sizeof(s_rr_tried));
    memset(s_ring_tex, 0, sizeof(s_ring_tex));
    memset(s_ring_tried, 0, sizeof(s_ring_tried));
    memset(s_nsw_sys_tex, 0, sizeof(s_nsw_sys_tex));
    memset(s_nsw_sys_tried, 0, sizeof(s_nsw_sys_tried));
    s_loaded_ps5_assets = false;
    s_loaded_deck_assets = false;
    s_loaded_xish_assets = false;
    s_loaded_nsw_assets = false;
    s_loaded_menu_assets = false;
    s_loaded_compat_assets = false;
    g_ui.rsel = 1;
    g_ui.steam_tab = 1;
    g_ui.steam_rsel = 1;
    g_ui.steam_hero_drop = 1.0f;
    g_ui.xbox_rsel = 1;
    g_ui.nsw_carousel_item = 1;
    g_ui.store_px = -300.0f;
    g_ui.hdr_a = 1.0f;
    g_ui.dk_tab_fade = 1.0f;
    g_ui.xg_side_sel = 1;
    ui_common_refresh_button_icons();
    g_ui_assets.btn_square   = load_data_tex("s.png");
    g_ui_assets.btn_triangle = load_data_tex("t.png");
    g_ui_assets.btn_select   = load_data_tex("select.png");
    g_ui_assets.btn_start    = load_data_tex("start.png");
    g_ui_assets.btn_l        = load_data_tex("l.png");
    g_ui_assets.btn_r        = load_data_tex("r.png");
    g_ui_assets.cat_l        = load_data_tex("cat_l.png");
    g_ui_assets.cat_r        = load_data_tex("cat_r.png");
    g_ui_assets.bat          = load_data_tex("bat.png");
    g_ui_assets.bat_ch       = load_data_tex("bat_ch.png");
    g_ui_assets.wifi         = load_data_tex("wifi.png");
    g_ui_assets.fav_small    = load_data_tex("fav-small-on.png");
    g_ui_assets.hidden_small = load_data_tex("hidden-small-on.png");
    g_ui_assets.shade_tl    = load_data_tex("shade_tl.png");
    g_ui_assets.shade_tr    = load_data_tex("shade_tr.png");
    g_ui_assets.shade_bl    = load_data_tex("shade_bl.png");
    g_ui_assets.shade_br    = load_data_tex("shade_br.png");
    g_ui_assets.footer_grad = load_data_tex("footer_gradient.png");
    g_ui_assets.noimg       = load_data_tex("noimg.png");
    if (!g_ui_assets.default_bg) g_ui_assets.default_bg = load_data_tex("BG_Default.png");
    ui_ensure_view_assets(g_app.cfg.ps5ViewStyle);
    audio_set_sfx_enabled(g_app.cfg.setSounds != 0);
    ui_sync_audio_mode();
    ui_apply_view_wallpaper();
    ui_music_scan_and_start();
}
void ui_common_shutdown(void) {
    art_index_save();
    rf_clear_dir_cache();
    gfx_free_image(s_wall_tex); s_wall_tex = NULL;
    free(s_music_tracks); s_music_tracks = NULL;
    for (int r = 0; r <= 40; r++) {
        for (int c = 0; c < 4; c++) {
            gfx_free_image(s_rr_tex[r][c]);
            s_rr_tex[r][c] = NULL;
        }
        for (int t = 0; t <= 4; t++) {
            for (int c = 0; c < 4; c++) {
                gfx_free_image(s_ring_tex[r][t][c]);
                s_ring_tex[r][t][c] = NULL;
            }
        }
    }
    for (int i = 0; i < 50; i++) {
        gfx_free_image(s_nsw_sys_tex[i]);
        s_nsw_sys_tex[i] = NULL;
    }
    vita2d_texture **ptrs = (vita2d_texture **)&g_ui_assets;
    int cnt = (int)(sizeof(UiAssets) / sizeof(vita2d_texture *));
    for (int i = 0; i < cnt; i++) {
        gfx_free_image(ptrs[i]);
        ptrs[i] = NULL;
    }
}
void ui_common_begin_frame(void) {
    g_ui.frame++;
    g_ui.tile_hit_count = 0;
    g_ui.recent_hit_count = 0;
    g_ui.tab_hit_count = 0;
    g_ui.cat_hit_count = 0;
    g_ui.grid_hit_count = 0;
    memset(g_ui.pill_hits, 0, sizeof(g_ui.pill_hits));
    memset(&g_ui.layout_btn_hit, 0, sizeof(g_ui.layout_btn_hit));
    memset(&g_ui.top_search_hit, 0, sizeof(g_ui.top_search_hit));
    memset(&g_ui.top_gear_hit, 0, sizeof(g_ui.top_gear_hit));
    memset(&g_ui.top_cat_hit, 0, sizeof(g_ui.top_cat_hit));
    memset(&g_ui.top_store_hit, 0, sizeof(g_ui.top_store_hit));
    memset(&g_ui.top_files_hit, 0, sizeof(g_ui.top_files_hit));
}
void ui_apply_view_wallpaper(void) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    int widx = g_app.cfg.viewWall[st];
    g_app.cfg.setBackground = widx;
    if (widx <= 0 || g_app.wallpaper_count == 0) {
        if (s_wall_tex) {
            gfx_free_image(s_wall_tex);
            s_wall_tex = NULL;
        }
        s_wall_path[0] = '\0';
        memset(&s_bg_cur, 0, sizeof(s_bg_cur));
        memset(&s_bg_old, 0, sizeof(s_bg_old));
        s_bg_wipe_active = false;
        return;
    }
    int arr_i = widx - 1;
    if (arr_i >= g_app.wallpaper_count) arr_i = 0;
    const char *target = g_app.wallpapers[arr_i].path;
    if (strcmp(target, s_wall_path) == 0 && s_wall_tex) return;
    if (s_wall_tex) {
        gfx_free_image(s_wall_tex);
        s_wall_tex = NULL;
    }
    memset(&s_bg_cur, 0, sizeof(s_bg_cur));
    memset(&s_bg_old, 0, sizeof(s_bg_old));
    s_bg_wipe_active = false;
    snprintf(s_wall_path, sizeof(s_wall_path), "%s", target);
    s_wall_tex = gfx_load_image(target);
}
static void sanitize_bg_name(const char *src, char *dst, size_t max_len) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < max_len; i++) {
        char c = src[i];
        if (c == '&' || c == '*' || c == '/' || c == ':' || c == '`' ||
            c == '<' || c == '>' || c == '?' || c == '\\' || c == '|' ||
            c == '"' || c == '\r' || c == '\n') {
            dst[j++] = '_';
        } else {
            dst[j++] = c;
        }
    }
    dst[j] = '\0';
    while (j > 0 && (dst[j - 1] == ' ' || dst[j - 1] == '\t')) dst[--j] = '\0';
}
typedef struct {
    char game_path[512];
    int  app_type;
    int  shape;
    int  src;
    char path[512];
    uint32_t last_used;
    bool valid;
} ArtPathCacheSlot;
#define ART_PATH_CACHE_SIZE 1536
#define ART_CACHE_WAYS 4
#define ART_CACHE_BUCKETS (ART_PATH_CACHE_SIZE / ART_CACHE_WAYS)
static int art_cache_bucket_base(const char *key) {
    uint32_t h = 2166136261u;
    if (key) {
        for (const unsigned char *p = (const unsigned char *)key; *p; p++) {
            h ^= *p;
            h *= 16777619u;
        }
    }
    return (int)(h % (uint32_t)ART_CACHE_BUCKETS) * ART_CACHE_WAYS;
}

static SceKernelLwMutexWork s_art_mtx;
static bool s_art_mtx_ok = false;
static void art_lock(void) {
    if (!s_art_mtx_ok)
        s_art_mtx_ok = sceKernelCreateLwMutex(&s_art_mtx, "mf_art_mtx", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL) >= 0;
    sceKernelLockLwMutex(&s_art_mtx, 1, NULL);
}
static void art_unlock(void) { sceKernelUnlockLwMutex(&s_art_mtx, 1); }
static ArtPathCacheSlot s_logo_cache[ART_PATH_CACHE_SIZE];
static ArtPathCacheSlot s_wide_cache[ART_PATH_CACHE_SIZE];
static ArtPathCacheSlot s_cov_ovr_cache[ART_PATH_CACHE_SIZE];
static ArtPathCacheSlot s_enl_cache[ART_PATH_CACHE_SIZE];
static ArtPathCacheSlot s_eff_bg_cache[ART_PATH_CACHE_SIZE];
static ArtPathCacheSlot s_cart_lbl_cache[ART_PATH_CACHE_SIZE];
static char s_cart_lr[ART_PATH_CACHE_SIZE][520];
static uint32_t s_art_cache_tick = 1;
static uint32_t s_art_cache_gen  = 1;
void ui_sync_audio_mode(void) {
    bool dk = (g_app.cfg.ps5ViewStyle == VIEW_DECKISH && g_app.cfg.deckUiSounds != 0);
    audio_set_deck_mode(dk);
    audio_set_view_style(g_app.cfg.ps5ViewStyle);
    audio_set_theme_sfx_enabled(g_app.cfg.themeUiSounds != 0);
    audio_set_sfx_volume(g_app.cfg.sfxVolume);
}
void ui_invalidate_logo_cache(void) {
    memset(s_logo_cache, 0, sizeof(s_logo_cache));
    memset(s_wide_cache, 0, sizeof(s_wide_cache));
    memset(s_cov_ovr_cache, 0, sizeof(s_cov_ovr_cache));
    memset(s_enl_cache, 0, sizeof(s_enl_cache));
    memset(s_eff_bg_cache, 0, sizeof(s_eff_bg_cache));
    memset(s_cart_lbl_cache, 0, sizeof(s_cart_lbl_cache));
    memset(s_cart_lr, 0, sizeof(s_cart_lr));
    s_art_cache_tick = 1;
    s_art_cache_gen++;
}
#define ART_DIR_CACHE_MAX 128
typedef struct {
    char dir[256];
    uint64_t *hashes;
    int count;
    bool valid;
} ArtDirEntry;
static ArtDirEntry s_art_dirs[ART_DIR_CACHE_MAX];

static uint64_t art_fnv1a_lower(const char *s) {
    uint64_t h = 14695981039346656037ULL;
    if (!s) return h;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        h ^= (uint64_t)c;
        h *= 1099511628211ULL;
    }
    return h;
}

static int art_u64_cmp(const void *a, const void *b) {
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    return (va < vb) ? -1 : ((va > vb) ? 1 : 0);
}

static void art_dir_cache_clear(void) {
    for (int i = 0; i < ART_DIR_CACHE_MAX; i++) {
        if (s_art_dirs[i].hashes) {
            free(s_art_dirs[i].hashes);
            s_art_dirs[i].hashes = NULL;
        }
        s_art_dirs[i].dir[0] = '\0';
        s_art_dirs[i].count = 0;
        s_art_dirs[i].valid = false;
    }
}

static bool art_file_exists(const char *full_path) {
    if (!full_path || !full_path[0]) return false;
    const char *slash = strrchr(full_path, '/');
    if (!slash || slash == full_path || !slash[1]) return sys_does_file_exist(full_path);
    size_t dlen = (size_t)(slash - full_path);
    if (dlen >= 255) return sys_does_file_exist(full_path);
    char dir[256];
    memcpy(dir, full_path, dlen);
    dir[dlen] = '\0';
    const char *fname = slash + 1;

    int slot = -1;
    for (int i = 0; i < ART_DIR_CACHE_MAX; i++) {
        if (s_art_dirs[i].valid) {
            if (strcmp(s_art_dirs[i].dir, dir) == 0) {
                slot = i;
                break;
            }
        } else if (slot < 0) {
            slot = i;
        }
    }
    if (slot < 0) return sys_does_file_exist(full_path);

    ArtDirEntry *e = &s_art_dirs[slot];
    if (!e->valid) {
        e->valid = true;
        e->count = 0;
        e->hashes = NULL;
        snprintf(e->dir, sizeof(e->dir), "%s", dir);
        SceUID dfd = sceIoDopen(dir);
        if (dfd >= 0) {
            int cap = 0;
            SceIoDirent ent;
            while (sceIoDread(dfd, &ent) > 0) {
                if (!ent.d_name[0] || ent.d_name[0] == '.') continue;
                if (e->count >= cap) {
                    int ncap = (cap == 0) ? 128 : (cap * 2);
                    if (ncap > 8192) break;
                    uint64_t *nh = (uint64_t *)realloc(e->hashes, (size_t)ncap * sizeof(uint64_t));
                    if (!nh) break;
                    e->hashes = nh;
                    cap = ncap;
                }
                e->hashes[e->count++] = art_fnv1a_lower(ent.d_name);
            }
            sceIoDclose(dfd);
            if (e->count > 1) qsort(e->hashes, (size_t)e->count, sizeof(uint64_t), art_u64_cmp);
        }
    }
    if (e->count <= 0) return false;
    uint64_t target = art_fnv1a_lower(fname);
    int lo = 0, hi = e->count - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        uint64_t v = e->hashes[mid];
        if (v == target) return true;
        if (v < target) lo = mid + 1;
        else hi = mid - 1;
    }
    return false;
}

void ui_invalidate_art_caches(void) {
    ui_invalidate_logo_cache();
    art_dir_cache_clear();
    rf_clear_dir_cache();
    s_bg_path_resolved = false;
    s_bg_resolved_path[0] = '\0';
    s_bg_id_valid = false;
    s_bg_settle_frames = 0;
}
static bool cand_is_dup(const char *const cands[], int ci) {
    if (!cands[ci] || !cands[ci][0]) return true;
    for (int pj = 0; pj < ci; pj++) {
        if (cands[pj] && strcmp(cands[pj], cands[ci]) == 0) return true;
    }
    return false;
}
static bool probe_custom_art_t(const char *sub, const GameEntry *g, const char *title, const char *suffix, char *out, size_t max_len) {
    char san[256];
    sanitize_bg_name(title, san, sizeof(san));
    const char *cands[4] = { san, title, g->name, g->name_title_search };
    static const char *exts[2] = { ".png", ".jpg" };
    for (int ci = 0; ci < 4; ci++) {
        if (cand_is_dup(cands, ci)) continue;
        for (int ei = 0; ei < 2; ei++) {
            snprintf(out, max_len, "%s/%s/%s%s%s", MF_CUSTOM_ART_DIR, sub, cands[ci], suffix ? suffix : "", exts[ei]);
            if (art_file_exists(out)) return true;
        }
    }
    return false;
}
static bool probe_custom_art(const char *sub, const GameEntry *g, const char *suffix, char *out, size_t max_len) {
    if (!g) return false;
    const char *at = cache_art_title(g);
    if (probe_custom_art_t(sub, g, at, suffix, out, max_len)) return true;
    if (g->apptitle[0] && strcmp(g->apptitle, at) != 0) {
        return probe_custom_art_t(sub, g, g->apptitle, suffix, out, max_len);
    }
    return false;
}
static bool probe_sgdb_cover_file_t(const GameEntry *g, const char *title, const char *suffix, char *out, size_t max_len) {
    char fallback_dir[256] = "";
    const char *cdir = g->cover_path_local;
    if (!cdir[0]) {
        const SystemDef *sd = sys_def_by_apptype(g->app_type);
        if (sd && sd->cover_folder) {
            snprintf(fallback_dir, sizeof(fallback_dir), "%s/%s/", MF_COVERS_DIR, sd->cover_folder);
            cdir = fallback_dir;
        }
    }
    if (!cdir[0]) return false;
    char san[256], alt_id[32];
    sanitize_bg_name(title, san, sizeof(san));
    alt_id[0] = '\0';
    if (g->app_type == 2 || g->app_type == 3) {
        size_t nlen = strlen(g->name);
        if (nlen == 9) {
            bool ok = true;
            for (int k = 0; k < 4; k++) if (!isalpha((unsigned char)g->name[k])) ok = false;
            for (int k = 4; k < 9; k++) if (!isdigit((unsigned char)g->name[k])) ok = false;
            if (ok) snprintf(alt_id, sizeof(alt_id), "%.4s-%s", g->name, g->name + 4);
        } else if (nlen == 10 && g->name[4] == '-') {
            bool ok = true;
            for (int k = 0; k < 4; k++) if (!isalpha((unsigned char)g->name[k])) ok = false;
            for (int k = 5; k < 10; k++) if (!isdigit((unsigned char)g->name[k])) ok = false;
            if (ok) snprintf(alt_id, sizeof(alt_id), "%.4s%s", g->name, g->name + 5);
        }
    }
    const char *cands[5] = { san, title, g->name_title_search, g->name, alt_id };
    static const char *exts[2] = { ".jpg", ".png" };
    for (int ci = 0; ci < 5; ci++) {
        if (cand_is_dup(cands, ci)) continue;
        for (int ei = 0; ei < 2; ei++) {
            snprintf(out, max_len, "%s%s%s%s", cdir, cands[ci], suffix ? suffix : "", exts[ei]);
            if (art_file_exists(out)) return true;
        }
    }
    return false;
}
static bool probe_sgdb_cover_file(const GameEntry *g, const char *suffix, char *out, size_t max_len) {
    if (!g) return false;
    const char *at = cache_art_title(g);
    if (probe_sgdb_cover_file_t(g, at, suffix, out, max_len)) return true;
    if (g->apptitle[0] && strcmp(g->apptitle, at) != 0) {
        return probe_sgdb_cover_file_t(g, g->apptitle, suffix, out, max_len);
    }
    return false;
}
static bool probe_original_app_cover(const GameEntry *g, char *out, size_t max_len) {
    if (g->name[0]) {
        snprintf(out, max_len, "ur0:/appmeta/%s/icon0.png", g->name);
        if (sys_does_file_exist(out)) return true;
    }
    if (g->game_path[0]) {
        snprintf(out, max_len, "%s/sce_sys/icon0.png", g->game_path);
        if (sys_does_file_exist(out)) return true;
    }
    if (g->icon_path[0] && strncmp(g->icon_path, MF_COVERS_DIR, strlen(MF_COVERS_DIR)) != 0) {
        snprintf(out, max_len, "%s", g->icon_path);
        return true;
    }
    return false;
}
static bool probe_sgdb_hero_variant_t(const GameEntry *g, const char *title, int variant, char *out, size_t max_len) {
    if (!g || !g->snap_path_local[0] || !out || max_len == 0) return false;
    char san[256];
    sanitize_bg_name(title, san, sizeof(san));
    const char *cands[4] = { title, san, g->name_title_search, g->name };
    const char *suf = (variant == 1) ? "_2"
                    : ((variant == 2) ? "_3"
                    : ((variant == 3) ? "_4"
                    : ((variant == 4) ? "_5" : "")));
    static const char *exts[2] = { ".png", ".jpg" };
    for (int ci = 0; ci < 4; ci++) {
        if (cand_is_dup(cands, ci)) continue;
        for (int ei = 0; ei < 2; ei++) {
            snprintf(out, max_len, "%s%s%s%s", g->snap_path_local, cands[ci], suf, exts[ei]);
            if (art_file_exists(out)) return true;
        }
    }
    return false;
}
static bool probe_sgdb_hero_variant(const GameEntry *g, int variant, char *out, size_t max_len) {
    if (!g) return false;
    const char *at = cache_art_title(g);
    if (probe_sgdb_hero_variant_t(g, at, variant, out, max_len)) return true;
    if (g->apptitle[0] && strcmp(g->apptitle, at) != 0) {
        return probe_sgdb_hero_variant_t(g, g->apptitle, variant, out, max_len);
    }
    return false;
}
static bool probe_sgdb_hero_file(const GameEntry *g, char *out, size_t max_len) {
    return probe_sgdb_hero_variant(g, 0, out, max_len);
}
static bool probe_original_app_bg(const GameEntry *g, char *out, size_t max_len) {
    if (!g || !out || max_len == 0) return false;
    if (g->app_type == 0 || g->app_type == 1) {
        snprintf(out, max_len, "%s/sce_sys/livearea/contents/bg.png", g->game_path);
        if (sys_does_file_exist(out)) return true;
        snprintf(out, max_len, "%s/sce_sys/livearea/contents/bg0.png", g->game_path);
        if (sys_does_file_exist(out)) return true;
        snprintf(out, max_len, "ur0:/appmeta/%s/pic0.png", g->name);
        if (sys_does_file_exist(out)) return true;
        snprintf(out, max_len, "%s/sce_sys/pic0.png", g->game_path);
        if (sys_does_file_exist(out)) return true;
    }
    return false;
}
static bool probe_sgdb_logo_file_t(const GameEntry *g, const char *title, char *out, size_t max_len) {
    if (!g || !out || max_len == 0) return false;
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd || !sd->cover_folder) return false;
    char san[256];
    sanitize_bg_name(title, san, sizeof(san));
    const char *cands[4] = { san, title, g->name_title_search, g->name };
    for (int ci = 0; ci < 4; ci++) {
        if (cand_is_dup(cands, ci)) continue;
        snprintf(out, max_len, "%s/%s/%s.png", MF_LOGOS_DIR, sd->cover_folder, cands[ci]);
        if (art_file_exists(out)) return true;
    }
    return false;
}
static bool probe_sgdb_logo_file(const GameEntry *g, char *out, size_t max_len) {
    if (!g) return false;
    const char *at = cache_art_title(g);
    if (probe_sgdb_logo_file_t(g, at, out, max_len)) return true;
    if (g->apptitle[0] && strcmp(g->apptitle, at) != 0) {
        return probe_sgdb_logo_file_t(g, g->apptitle, out, max_len);
    }
    return false;
}
static bool s_no_resolve = false;
static int s_resolve_budget = -1;
void ui_set_no_resolve(bool on) { s_no_resolve = on; }
void ui_set_resolve_budget(int max_per_frame) { s_resolve_budget = max_per_frame; }
static bool try_consume_resolve(void) {
    if (s_no_resolve || s_resolve_budget == 0) return false;
    if (s_resolve_budget > 0) s_resolve_budget--;
    return true;
}
static bool cover_path_usable(const char *p) {
    return p && p[0] && !strstr(p, "noimg.png") && !async_tex_is_failed(p);
}
static void resolve_any_cover_fallback(const GameEntry *g, int shape, char *out, size_t max_len) {
    out[0] = '\0';
    if (shape == 2 && probe_sgdb_cover_file(g, "_sq", out, max_len) && cover_path_usable(out)) return;
    if (probe_sgdb_cover_file(g, "", out, max_len) && cover_path_usable(out)) return;
    if (probe_sgdb_cover_file(g, "_libretro", out, max_len) && cover_path_usable(out)) return;
    if (probe_sgdb_cover_file(g, "_hexflow", out, max_len) && cover_path_usable(out)) return;
    if (probe_sgdb_cover_file(g, "_lb", out, max_len) && cover_path_usable(out)) return;
    if (shape != 2 && probe_sgdb_cover_file(g, "_sq", out, max_len) && cover_path_usable(out)) return;
    if (g_app.cfg.useRetroFlowArt && rf_find_cover(g, out, max_len) && cover_path_usable(out)) return;
    if (ra_find_local_thumb(g, false, out, max_len) && cover_path_usable(out)) return;
    if (probe_sgdb_cover_file(g, "_wide", out, max_len) && cover_path_usable(out)) return;
    if (probe_sgdb_hero_variant(g, 0, out, max_len) && cover_path_usable(out)) return;
    if (ra_find_local_thumb(g, true, out, max_len) && cover_path_usable(out)) return;
    if (probe_original_app_cover(g, out, max_len) && cover_path_usable(out)) return;
    snprintf(out, max_len, "app0:/DATA/noimg.png");
}
static const char *ui_game_cover_path_nl(const GameEntry *g, int shape) {
    if (!g) return "";
    if (g->app_type == 42) return g->icon_path;
    int kind = (shape == 2) ? 4 : 0;
    int src = config_get_art_source(g->name, kind);
    if (src == ART_SRC_AUTO) {
        if (shape == 2 && cover_path_usable(g->icon2_path)) return g->icon2_path;
        if (shape == 2) {
            int psrc = config_get_art_source(g->name, 0);
            if (psrc != ART_SRC_AUTO) src = psrc;
        }
        if (src == ART_SRC_AUTO && cover_path_usable(g->icon_path)) {
            return g->icon_path;
        }
    }
    s_art_cache_tick++;
    int b0 = art_cache_bucket_base(g->game_path);
    int empty = -1, oldest = b0;
    uint32_t oldest_tick = UINT32_MAX;
    for (int i = b0; i < b0 + ART_CACHE_WAYS; i++) {
        if (s_cov_ovr_cache[i].valid) {
            if (s_cov_ovr_cache[i].app_type == g->app_type &&
                s_cov_ovr_cache[i].shape == shape &&
                s_cov_ovr_cache[i].src == src &&
                strcmp(s_cov_ovr_cache[i].game_path, g->game_path) == 0) {
                if (s_cov_ovr_cache[i].path[0] && !async_tex_is_failed(s_cov_ovr_cache[i].path)) {
                    s_cov_ovr_cache[i].last_used = s_art_cache_tick;
                    return s_cov_ovr_cache[i].path;
                }
                s_cov_ovr_cache[i].valid = false;
                empty = i;
                continue;
            }
            if (s_cov_ovr_cache[i].last_used < oldest_tick) {
                oldest_tick = s_cov_ovr_cache[i].last_used;
                oldest = i;
            }
        } else if (empty < 0) {
            empty = i;
        }
    }
    ArtPathCacheSlot *s = &s_cov_ovr_cache[(empty >= 0) ? empty : oldest];
    s->valid = true;
    s->app_type = g->app_type;
    s->shape = shape;
    s->src = src;
    s->last_used = s_art_cache_tick;
    snprintf(s->game_path, sizeof(s->game_path), "%s", g->game_path);
    s->path[0] = '\0';
    if (art_index_get(0, shape, src, g, s->path, sizeof(s->path))) {
        if (cover_path_usable(s->path)) return s->path;
        s->path[0] = '\0';
    }
    if (!try_consume_resolve()) { s->valid = false; return ""; }
    if (src == ART_SRC_AUTO) {
        resolve_any_cover_fallback(g, shape, s->path, sizeof(s->path));
    } else if (src == ART_SRC_ORIGINAL) {
        if (!probe_original_app_cover(g, s->path, sizeof(s->path))) {
            snprintf(s->path, sizeof(s->path), "%s", g->icon_path);
        }
    } else if (src == ART_SRC_STEAMGRID) {
        if (!probe_sgdb_cover_file(g, "", s->path, sizeof(s->path))) {
            snprintf(s->path, sizeof(s->path), "%s", g->icon_path);
        }
    } else if (src == ART_SRC_SQUARE) {
        if (!probe_sgdb_cover_file(g, "_sq", s->path, sizeof(s->path))) {
            snprintf(s->path, sizeof(s->path), "%s", g->icon2_path[0] ? g->icon2_path : g->icon_path);
        }
    } else if (src == ART_SRC_CUSTOM) {
        bool ok = false;
        if (shape == 2) ok = probe_custom_art("COVERS", g, "_sq", s->path, sizeof(s->path));
        if (!ok) ok = probe_custom_art("COVERS", g, "", s->path, sizeof(s->path));
        if (!ok) snprintf(s->path, sizeof(s->path), "%s", (shape == 2 && g->icon2_path[0]) ? g->icon2_path : g->icon_path);
    } else {
        ui_resolve_art_source_preview(g, 0, src, shape, s->path, sizeof(s->path));
        if (!s->path[0]) {
            snprintf(s->path, sizeof(s->path), "%s", (shape == 2 && g->icon2_path[0]) ? g->icon2_path : g->icon_path);
        }
    }
    if (!cover_path_usable(s->path)) {
        resolve_any_cover_fallback(g, shape, s->path, sizeof(s->path));
    }
    if (cover_path_usable(s->path)) art_index_put(0, shape, src, g, s->path);
    return s->path;
}
const char *ui_game_cover_path(const GameEntry *g, int shape) {
    art_lock();
    const char *r = ui_game_cover_path_nl(g, shape);
    art_unlock();
    return r;
}
static const char *ui_game_cart_art_path_nl(const GameEntry *g) {
    if (!g || g->app_type == 42) return "";
    static char s_cart_p[512];
    s_cart_p[0] = '\0';
    if (probe_sgdb_cover_file(g, "_cart", s_cart_p, sizeof(s_cart_p))) return s_cart_p;
    return "";
}
const char *ui_game_cart_art_path(const GameEntry *g) {
    art_lock();
    const char *r = ui_game_cart_art_path_nl(g);
    art_unlock();
    return r;
}
static bool ui_game_cart_art_path_buf(const GameEntry *g, char *out, size_t max_len) {
    if (out && max_len > 0) out[0] = '\0';
    if (!g || g->app_type == 42 || !out || max_len == 0) return false;
    art_lock();
    bool ok = probe_sgdb_cover_file(g, "_cart", out, max_len);
    art_unlock();
    return ok;
}
static const char *cart_label_resolve(const GameEntry *g, const CartLabelCrop *crop) {
    if (!g) return "";
    static char s_lbl_p[512];
    s_lbl_p[0] = '\0';
    int cfg_src = config_get_art_source(g->name, 5);
    if (cfg_src != ART_SRC_AUTO || !crop || crop->art_src == 0) {
        ui_resolve_art_source_preview(g, 5, cfg_src, 2, s_lbl_p, sizeof(s_lbl_p));
        if (cover_path_usable(s_lbl_p)) return s_lbl_p;
        if (cfg_src != ART_SRC_AUTO) {
            ui_resolve_art_source_preview(g, 5, ART_SRC_AUTO, 2, s_lbl_p, sizeof(s_lbl_p));
            if (cover_path_usable(s_lbl_p)) return s_lbl_p;
        }
    }
    int src = crop ? (int)crop->art_src : 0;
    if (src == 1) {
        const char *p = ui_game_cover_path(g, 0);
        if (p && p[0]) return p;
    } else if (src == 2) {
        const char *p = ui_game_cart_art_path(g);
        if (p && p[0]) return p;
    } else if (src == 3) {
        const char *p = ui_get_cached_wide_cover_path(g);
        if (p && p[0]) return p;
    }
    return ui_game_cover_path(g, 2);
}
static int cart_lbl_slot(const GameEntry *g, const CartLabelCrop *crop) {
    const char *key = g->game_path[0] ? g->game_path : g->name;
    int ksrc = config_get_art_source(g->name, 5) * 8 + (crop ? (int)crop->art_src : 0);
    s_art_cache_tick++;
    int b0 = art_cache_bucket_base(key);
    int empty = -1, oldest = b0;
    uint32_t oldest_tick = UINT32_MAX;
    for (int i = b0; i < b0 + ART_CACHE_WAYS; i++) {
        ArtPathCacheSlot *c = &s_cart_lbl_cache[i];
        if (c->valid) {
            if (c->app_type == g->app_type && c->src == ksrc && strcmp(c->game_path, key) == 0) {
                c->last_used = s_art_cache_tick;
                return i;
            }
            if (c->last_used < oldest_tick) { oldest_tick = c->last_used; oldest = i; }
        } else if (empty < 0) {
            empty = i;
        }
    }
    char saved[512];
    bool have = art_index_get(4, 0, ksrc, g, saved, sizeof(saved));
    if (!have && !try_consume_resolve()) return -1;
    int si = (empty >= 0) ? empty : oldest;
    ArtPathCacheSlot *s = &s_cart_lbl_cache[si];
    s->valid = true;
    s->app_type = g->app_type;
    s->shape = 5;
    s->src = ksrc;
    s->last_used = s_art_cache_tick;
    snprintf(s->game_path, sizeof(s->game_path), "%s", key);
    if (have) {
        snprintf(s->path, sizeof(s->path), "%s", saved);
    } else {
        snprintf(s->path, sizeof(s->path), "%s", cart_label_resolve(g, crop));
        art_index_put(4, 0, ksrc, g, s->path);
    }
    s_cart_lr[si][0] = '\0';
    return si;
}
static const char *ui_game_cart_label_path_nl(const GameEntry *g, const CartLabelCrop *crop) {
    if (!g) return "";
    if (g->app_type == 39 || g->app_type == 42) {
        if (g->icon2_path[0] && sys_does_file_exist(g->icon2_path)) return g->icon2_path;
        return g->icon_path;
    }
    int si = cart_lbl_slot(g, crop);
    return si < 0 ? "" : s_cart_lbl_cache[si].path;
}
const char *ui_game_cart_label_path(const GameEntry *g, const CartLabelCrop *crop) {
    art_lock();
    const char *r = ui_game_cart_label_path_nl(g, crop);
    art_unlock();
    return r;
}
static const char *ui_game_cart_label_tex_nl(const GameEntry *g, const CartLabelCrop *crop) {
    if (!g) return "";
    if (g->app_type == 39 || g->app_type == 42) return ui_game_cart_label_path(g, crop);
    int si = cart_lbl_slot(g, crop);
    if (si < 0 || !s_cart_lbl_cache[si].path[0]) return "";
    if (!s_cart_lr[si][0]) snprintf(s_cart_lr[si], sizeof(s_cart_lr[si]), "%s?lr", s_cart_lbl_cache[si].path);
    return s_cart_lr[si];
}
const char *ui_game_cart_label_tex(const GameEntry *g, const CartLabelCrop *crop) {
    art_lock();
    const char *r = ui_game_cart_label_tex_nl(g, crop);
    art_unlock();
    return r;
}
static const char *ui_get_cached_wide_cover_path_nl(const GameEntry *g) {
    if (!g || !g->game_path[0]) return "";
    int src = config_get_art_source(g->name, 0);
    s_art_cache_tick++;
    int b0 = art_cache_bucket_base(g->game_path);
    int empty = -1, oldest = b0;
    uint32_t oldest_tick = UINT32_MAX;
    for (int i = b0; i < b0 + ART_CACHE_WAYS; i++) {
        if (s_wide_cache[i].valid) {
            if (s_wide_cache[i].app_type == g->app_type &&
                s_wide_cache[i].src == src &&
                strcmp(s_wide_cache[i].game_path, g->game_path) == 0) {
                s_wide_cache[i].last_used = s_art_cache_tick;
                return s_wide_cache[i].path;
            }
            if (s_wide_cache[i].last_used < oldest_tick) {
                oldest_tick = s_wide_cache[i].last_used;
                oldest = i;
            }
        } else if (empty < 0) {
            empty = i;
        }
    }
    ArtPathCacheSlot *s = &s_wide_cache[(empty >= 0) ? empty : oldest];
    s->valid = true;
    s->app_type = g->app_type;
    s->shape = 0;
    s->src = src;
    s->last_used = s_art_cache_tick;
    snprintf(s->game_path, sizeof(s->game_path), "%s", g->game_path);
    s->path[0] = '\0';
    if (src == ART_SRC_CUSTOM && probe_custom_art("COVERS", g, "_wide", s->path, sizeof(s->path))) {
        return s->path;
    }
    if (src != ART_SRC_AUTO && src != ART_SRC_ORIGINAL && src != ART_SRC_STEAMGRID && src != ART_SRC_CUSTOM) {
        ui_resolve_art_source_preview(g, 0, src, 0, s->path, sizeof(s->path));
        if (s->path[0]) return s->path;
    }
    probe_sgdb_cover_file(g, "_wide", s->path, sizeof(s->path));
    return s->path;
}
const char *ui_get_cached_wide_cover_path(const GameEntry *g) {
    art_lock();
    const char *r = ui_get_cached_wide_cover_path_nl(g);
    art_unlock();
    return r;
}
static const char *ui_resolve_game_logo_path_nl(const GameEntry *g, char *buf, size_t max_len) {
    if (!g || !buf || max_len == 0) return NULL;
    buf[0] = '\0';
    int src = config_get_art_source(g->name, 2);
    if (src == ART_SRC_ORIGINAL) return NULL;
    if (src == ART_SRC_CUSTOM && probe_custom_art("LOGOS", g, "", buf, max_len)) {
        return buf;
    }
    if (probe_sgdb_logo_file(g, buf, max_len)) return buf;
    buf[0] = '\0';
    return NULL;
}
const char *ui_resolve_game_logo_path(const GameEntry *g, char *buf, size_t max_len) {
    art_lock();
    const char *r = ui_resolve_game_logo_path_nl(g, buf, max_len);
    art_unlock();
    return r;
}
static const char *ui_get_cached_logo_path_nl(const GameEntry *g) {
    if (!g || !g->game_path[0]) return "";
    int src = config_get_art_source(g->name, 2);
    if (src == ART_SRC_ORIGINAL) return "";
    s_art_cache_tick++;
    int b0 = art_cache_bucket_base(g->game_path);
    int empty = -1;
    int oldest = b0;
    uint32_t oldest_tick = UINT32_MAX;
    for (int i = b0; i < b0 + ART_CACHE_WAYS; i++) {
        if (s_logo_cache[i].valid) {
            if (s_logo_cache[i].app_type == g->app_type &&
                s_logo_cache[i].src == src &&
                strcmp(s_logo_cache[i].game_path, g->game_path) == 0) {
                s_logo_cache[i].last_used = s_art_cache_tick;
                return s_logo_cache[i].path;
            }
            if (s_logo_cache[i].last_used < oldest_tick) {
                oldest_tick = s_logo_cache[i].last_used;
                oldest = i;
            }
        } else if (empty < 0) {
            empty = i;
        }
    }
    int slot = (empty >= 0) ? empty : oldest;
    ArtPathCacheSlot *s = &s_logo_cache[slot];
    s->valid = true;
    s->app_type = g->app_type;
    s->shape = 0;
    s->src = src;
    s->last_used = s_art_cache_tick;
    snprintf(s->game_path, sizeof(s->game_path), "%s", g->game_path);
    if (art_index_get(2, 0, src, g, s->path, sizeof(s->path))) return s->path;
    if (!try_consume_resolve()) { s->valid = false; return ""; }
    if (!ui_resolve_game_logo_path(g, s->path, sizeof(s->path))) {
        s->path[0] = '\0';
    }
    art_index_put(2, 0, src, g, s->path);
    return s->path;
}
const char *ui_get_cached_logo_path(const GameEntry *g) {
    art_lock();
    const char *r = ui_get_cached_logo_path_nl(g);
    art_unlock();
    return r;
}
static const char *ui_resolve_game_bg_path_nl(const GameEntry *g, char *buf, size_t max_len) {
    if (!g || !buf || max_len == 0) return NULL;
    buf[0] = '\0';
    int src = config_get_art_source(g->name, 1);
    if (src != ART_SRC_AUTO) {
        ui_resolve_art_source_preview(g, 1, src, 0, buf, max_len);
        if (buf[0]) return buf;
    }
    if (src == ART_SRC_CUSTOM && probe_custom_art("BACKGROUNDS", g, "", buf, max_len)) {
        return buf;
    }
    if (src != ART_SRC_ORIGINAL && probe_sgdb_hero_file(g, buf, max_len)) {
        return buf;
    }
    if (probe_original_app_bg(g, buf, max_len)) {
        return buf;
    }
    buf[0] = '\0';
    return NULL;
}
const char *ui_resolve_game_bg_path(const GameEntry *g, char *buf, size_t max_len) {
    art_lock();
    const char *r = ui_resolve_game_bg_path_nl(g, buf, max_len);
    art_unlock();
    return r;
}
static const char *ui_get_effective_bg_path_nl(const GameEntry *g) {
    if (!g || !g->game_path[0]) return "";
    int bg_src = config_get_art_source(g->name, 1);
    s_art_cache_tick++;
    int b0 = art_cache_bucket_base(g->game_path);
    int empty = -1, oldest = b0;
    uint32_t oldest_tick = UINT32_MAX;
    for (int i = b0; i < b0 + ART_CACHE_WAYS; i++) {
        if (s_eff_bg_cache[i].valid) {
            if (s_eff_bg_cache[i].app_type == g->app_type &&
                s_eff_bg_cache[i].src == bg_src &&
                strcmp(s_eff_bg_cache[i].game_path, g->game_path) == 0) {
                s_eff_bg_cache[i].last_used = s_art_cache_tick;
                return s_eff_bg_cache[i].path;
            }
            if (s_eff_bg_cache[i].last_used < oldest_tick) {
                oldest_tick = s_eff_bg_cache[i].last_used;
                oldest = i;
            }
        } else if (empty < 0) {
            empty = i;
        }
    }
    ArtPathCacheSlot *s = &s_eff_bg_cache[(empty >= 0) ? empty : oldest];
    s->valid = true;
    s->app_type = g->app_type;
    s->shape = 0;
    s->src = bg_src;
    s->last_used = s_art_cache_tick;
    snprintf(s->game_path, sizeof(s->game_path), "%s", g->game_path);
    if (art_index_get(1, 0, bg_src, g, s->path, sizeof(s->path))) return s->path;
    if (!try_consume_resolve()) { s->valid = false; return ""; }
    ui_resolve_art_source_preview(g, 1, bg_src, 0, s->path, sizeof(s->path));
    if (!s->path[0] && bg_src != ART_SRC_ORIGINAL && bg_src != ART_SRC_CUSTOM) {
        ui_resolve_art_source_preview(g, 1, ART_SRC_AUTO, 0, s->path, sizeof(s->path));
    }
    art_index_put(1, 0, bg_src, g, s->path);
    return s->path;
}
const char *ui_get_effective_bg_path(const GameEntry *g) {
    art_lock();
    const char *r = ui_get_effective_bg_path_nl(g);
    art_unlock();
    return r;
}
static const char *ui_get_deckish_enlarged_path_nl(const GameEntry *g) {
    if (!g || !g->game_path[0]) return "";
    int enl_src = config_get_art_source(g->name, 3);
    int bg_src  = config_get_art_source(g->name, 1);
    s_art_cache_tick++;
    int b0 = art_cache_bucket_base(g->game_path);
    int empty = -1, oldest = b0;
    uint32_t oldest_tick = UINT32_MAX;
    for (int i = b0; i < b0 + ART_CACHE_WAYS; i++) {
        if (s_enl_cache[i].valid) {
            if (s_enl_cache[i].app_type == g->app_type &&
                s_enl_cache[i].src == enl_src &&
                s_enl_cache[i].shape == bg_src &&
                strcmp(s_enl_cache[i].game_path, g->game_path) == 0) {
                s_enl_cache[i].last_used = s_art_cache_tick;
                return s_enl_cache[i].path;
            }
            if (s_enl_cache[i].last_used < oldest_tick) {
                oldest_tick = s_enl_cache[i].last_used;
                oldest = i;
            }
        } else if (empty < 0) {
            empty = i;
        }
    }
    ArtPathCacheSlot *s = &s_enl_cache[(empty >= 0) ? empty : oldest];
    s->valid = true;
    s->app_type = g->app_type;
    s->shape = bg_src;
    s->src = enl_src;
    s->last_used = s_art_cache_tick;
    snprintf(s->game_path, sizeof(s->game_path), "%s", g->game_path);
    if (art_index_get(3, bg_src, enl_src, g, s->path, sizeof(s->path))) return s->path;
    if (!try_consume_resolve()) { s->valid = false; return ""; }
    ui_resolve_art_source_preview(g, 3, enl_src, 0, s->path, sizeof(s->path));
    if (!s->path[0] && g->icon_path[0] && strstr(g->icon_path, "noimg.png") == NULL) {
        snprintf(s->path, sizeof(s->path), "%s", g->icon_path);
    }
    art_index_put(3, bg_src, enl_src, g, s->path);
    return s->path;
}
const char *ui_get_deckish_enlarged_path(const GameEntry *g) {
    art_lock();
    const char *r = ui_get_deckish_enlarged_path_nl(g);
    art_unlock();
    return r;
}
const char *ui_hd_tex_key(const char *path, char *buf, size_t max_len) {
    if (!path || !path[0] || !g_app.cfg.hdBackgrounds || !buf || max_len < 5) return path;
    size_t len = strlen(path);
    if (len > 3 && memcmp(path + len - 3, "?hd", 3) == 0) return path;
    if (len + 4 > max_len) return path;
    memcpy(buf, path, len);
    memcpy(buf + len, "?hd", 4);
    return buf;
}
static bool resolve_specific_art_variant(const GameEntry *g, int kind, int src, char *buf, size_t max_len) {
    if (src == ART_SRC_STEAMGRID) {
        return (kind == 0 || kind == 3) ? probe_sgdb_cover_file(g, "", buf, max_len)
                                         : probe_sgdb_hero_variant(g, 0, buf, max_len);
    }
    if (src == ART_SRC_SQUARE) return probe_sgdb_cover_file(g, "_sq", buf, max_len);
    if (src == ART_SRC_WIDE)   return probe_sgdb_cover_file(g, "_wide", buf, max_len);
    if (src == ART_SRC_WIDE2)  return probe_sgdb_cover_file(g, "_wide_2", buf, max_len);
    if (src == ART_SRC_WIDE3)  return probe_sgdb_cover_file(g, "_wide_3", buf, max_len);
    if (src == ART_SRC_WIDE4)  return probe_sgdb_cover_file(g, "_wide_4", buf, max_len);
    if (src == ART_SRC_WIDE5)  return probe_sgdb_cover_file(g, "_wide_5", buf, max_len);
    if (src == ART_SRC_HERO)   return probe_sgdb_hero_variant(g, 0, buf, max_len);
    if (src == ART_SRC_HERO2)  return probe_sgdb_hero_variant(g, 1, buf, max_len);
    if (src == ART_SRC_HERO3)  return probe_sgdb_hero_variant(g, 2, buf, max_len);
    if (src == ART_SRC_HERO4)  return probe_sgdb_hero_variant(g, 3, buf, max_len);
    if (src == ART_SRC_HERO5)  return probe_sgdb_hero_variant(g, 4, buf, max_len);
    if (src == ART_SRC_LIBRETRO)  return probe_sgdb_cover_file(g, "_libretro", buf, max_len);
    if (src == ART_SRC_HEXFLOW)   return probe_sgdb_cover_file(g, "_hexflow", buf, max_len);
    if (src == ART_SRC_LAUNCHBOX) return probe_sgdb_cover_file(g, "_lb", buf, max_len);
    return false;
}
static const char *ui_resolve_art_source_preview_nl(const GameEntry *g, int kind, int src, int cover_shape, char *buf, size_t max_len) {
    if (!g || !buf || max_len == 0) return "";
    buf[0] = '\0';
    if (kind == 0 || kind == 4) {
        int eff_shape = (kind == 4) ? 2 : cover_shape;
        if (src == ART_SRC_ORIGINAL) {
            probe_original_app_cover(g, buf, max_len);
        } else if (src == ART_SRC_CUSTOM) {
            bool ok = (eff_shape == 2) ? probe_custom_art("COVERS", g, "_sq", buf, max_len) : false;
            if (!ok) ok = probe_custom_art("COVERS", g, "", buf, max_len);
            if (!ok) buf[0] = '\0';
        } else if (src == ART_SRC_AUTO) {
            const char *ap = (eff_shape == 2 && g->icon2_path[0]) ? g->icon2_path : g->icon_path;
            bool is_dl = ap && (strstr(ap, MF_COVERS_DIR) != NULL || strstr(ap, "/COVERS/") != NULL);
            if (is_dl && sys_does_file_exist(ap)) {
                snprintf(buf, max_len, "%s", ap);
            } else if (g_app.cfg.useRetroFlowArt && rf_find_cover(g, buf, max_len)) {
            } else if (ap && ap[0] && sys_does_file_exist(ap)) {
                snprintf(buf, max_len, "%s", ap);
            }
        } else {
            if (!resolve_specific_art_variant(g, 0, src, buf, max_len)) buf[0] = '\0';
        }
    } else if (kind == 1) {
        if (src == ART_SRC_ORIGINAL) {
            if (!probe_original_app_bg(g, buf, max_len)) buf[0] = '\0';
        } else if (src == ART_SRC_CUSTOM) {
            if (!probe_custom_art("BACKGROUNDS", g, "", buf, max_len)) buf[0] = '\0';
        } else if (src == ART_SRC_AUTO) {
            if (!probe_sgdb_cover_file(g, "_wide", buf, max_len) &&
                !probe_sgdb_hero_variant(g, 0, buf, max_len) &&
                !(g_app.cfg.useRetroFlowArt && rf_find_bg(g, buf, max_len)) &&
                !ra_find_local_thumb(g, true, buf, max_len) &&
                !probe_original_app_bg(g, buf, max_len)) {
                buf[0] = '\0';
            }
        } else {
            if (!resolve_specific_art_variant(g, 1, src, buf, max_len)) buf[0] = '\0';
        }
    } else if (kind == 2) {
        if (src == ART_SRC_ORIGINAL) {
            buf[0] = '\0';
        } else if (src == ART_SRC_CUSTOM) {
            if (!probe_custom_art("LOGOS", g, "", buf, max_len)) buf[0] = '\0';
        } else {
            if (!probe_sgdb_logo_file(g, buf, max_len)) buf[0] = '\0';
        }
    } else if (kind == 3) {
        if (src == ART_SRC_ORIGINAL) {
            if (!probe_original_app_bg(g, buf, max_len) &&
                !probe_original_app_cover(g, buf, max_len)) buf[0] = '\0';
        } else if (src == ART_SRC_CUSTOM) {
            if (!probe_custom_art("COVERS", g, "_wide", buf, max_len) &&
                !probe_custom_art("BACKGROUNDS", g, "", buf, max_len)) buf[0] = '\0';
        } else if (src == ART_SRC_AUTO) {
            int bg_src = config_get_art_source(g->name, 1);
            if (bg_src == ART_SRC_HERO || bg_src == ART_SRC_HERO2 || bg_src == ART_SRC_HERO3 ||
                bg_src == ART_SRC_HERO4 || bg_src == ART_SRC_HERO5) {
                if (!probe_sgdb_cover_file(g, "_wide", buf, max_len) &&
                    !probe_sgdb_hero_variant(g, 0, buf, max_len)) buf[0] = '\0';
            } else {
                if (!probe_sgdb_hero_variant(g, 0, buf, max_len) &&
                    !probe_sgdb_cover_file(g, "_wide", buf, max_len) &&
                    !(g_app.cfg.useRetroFlowArt && rf_find_bg(g, buf, max_len)) &&
                    !ra_find_local_thumb(g, true, buf, max_len) &&
                    !probe_original_app_bg(g, buf, max_len)) buf[0] = '\0';
            }
        } else {
            if (!resolve_specific_art_variant(g, 3, src, buf, max_len)) buf[0] = '\0';
        }
    } else if (kind == 5) {
        if (src == ART_SRC_ORIGINAL) {
            probe_original_app_cover(g, buf, max_len);
        } else if (src == ART_SRC_CART_LB) {
            if (!probe_sgdb_cover_file(g, "_cart", buf, max_len)) buf[0] = '\0';
        } else if (src == ART_SRC_WIDE) {
            static const int wide_chain[] = {
                ART_SRC_WIDE, ART_SRC_WIDE2, ART_SRC_WIDE3, ART_SRC_WIDE4, ART_SRC_WIDE5,
                ART_SRC_HERO, ART_SRC_HERO2, ART_SRC_HERO3, ART_SRC_HERO4, ART_SRC_HERO5
            };
            buf[0] = '\0';
            for (int wi = 0; wi < 10 && !buf[0]; wi++) {
                if (!resolve_specific_art_variant(g, 0, wide_chain[wi], buf, max_len)) buf[0] = '\0';
            }
        } else if (src == ART_SRC_BG_CART) {
            char bgtmp[512] = "";
            const char *bgp = ui_resolve_game_bg_path(g, bgtmp, sizeof(bgtmp));
            if (bgp && bgp[0]) snprintf(buf, max_len, "%s", bgp); else buf[0] = '\0';
        } else if (src == ART_SRC_CUSTOM) {
            if (!probe_custom_art("COVERS", g, "_cart", buf, max_len) &&
                !probe_custom_art("COVERS", g, "_sq", buf, max_len)) {
                probe_custom_art("COVERS", g, "", buf, max_len);
            }
        } else if (src == ART_SRC_AUTO) {
            if (!probe_sgdb_cover_file(g, "_cart", buf, max_len) &&
                !probe_sgdb_cover_file(g, "_sq", buf, max_len)) {
                const char *ap = g->icon2_path[0] ? g->icon2_path : g->icon_path;
                bool is_dl = ap && (strstr(ap, MF_COVERS_DIR) != NULL || strstr(ap, "/COVERS/") != NULL);
                if (is_dl && sys_does_file_exist(ap)) snprintf(buf, max_len, "%s", ap);
                else if (g_app.cfg.useRetroFlowArt && rf_find_cover(g, buf, max_len)) {}
                else if (ap && ap[0] && sys_does_file_exist(ap)) snprintf(buf, max_len, "%s", ap);
            }
        } else {
            if (!resolve_specific_art_variant(g, 0, src, buf, max_len)) buf[0] = '\0';
        }
    }
    return buf;
}
const char *ui_resolve_art_source_preview(const GameEntry *g, int kind, int src, int cover_shape, char *buf, size_t max_len) {
    art_lock();
    const char *r = ui_resolve_art_source_preview_nl(g, kind, src, cover_shape, buf, max_len);
    art_unlock();
    return r;
}
static uint64_t s_last_scroll_input_ms = 0;
bool ui_is_fast_scrolling(void) {
    uint32_t btns = SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER;
    if (g_ui.grid_mode) btns |= SCE_CTRL_UP | SCE_CTRL_DOWN;
    if (input_pressed(btns) || input_held(btns)) {
        s_last_scroll_input_ms = sys_get_time_ms();
        return true;
    }
    if ((sys_get_time_ms() - s_last_scroll_input_ms) < 180) return true;
    if (g_ui.fling.active) return true;
    if (fabsf(g_ui.scroll - (float)g_ui.target) > 0.35f) return true;
    if (g_ui.grid_mode && fabsf((float)g_ui.grid_scroll - g_ui.dk_scroll_pos) > 0.35f) return true;
    const InputState *in = input_get();
    if (in && (in->lx < -64 || in->lx > 64)) return true;
    if (g_ui.grid_mode && in && (in->ly < -64 || in->ly > 64)) return true;
    return false;
}

static bool preloader_cat_selectable(int sc) {
    if (!config_is_category_visible(sc)) return false;
    if (sc == 0) return true;
    GameList *gl = cache_get_raw_category_list(sc);
    return gl && gl->count > 0;
}
static int preloader_find_adjacent_cat(int cur_cat, int dir) {
    int total_cats = 50 + g_app.collection_count;
    if (total_cats <= 0) return -1;
    int cur = cur_cat;
    if (cur >= 51) cur = 50 + (cur - 51);
    for (int step = 1; step <= total_cats; step++) {
        int cand_pos = (cur + dir * step) % total_cats;
        if (cand_pos < 0) cand_pos += total_cats;
        int sc = (cand_pos >= 50) ? (51 + (cand_pos - 50)) : cand_pos;
        if (sc == 50 || sc == cur_cat) continue;
        if (preloader_cat_selectable(sc)) return sc;
    }
    return -1;
}
static bool preloader_entry_visible(const GameEntry *g) {
    if (!g) return false;
    if (!g_app.cfg.showHidden && g->is_hidden) return false;
    if (!g_app.cfg.showMissingCovers && !g->has_cover) return false;
    return true;
}
static int preloader_outward_idx(int anchor, int k, int count) {
    if (count <= 0) return -1;
    if (anchor < 0) anchor = 0;
    if (anchor >= count) anchor = count - 1;
    if (k == 0) return anchor;
    int step = (k + 1) / 2;
    int off = (k & 1) ? step : -step;
    int idx = anchor + off;
    if (idx < 0 || idx >= count) {
        int alt = anchor - off;
        if (alt >= 0 && alt < count) return alt;
        return -1;
    }
    return idx;
}
static int s_pre_cat = -999;
static int s_pre_style = -999;
static int s_pre_count = -1;
static int s_pre_anchor = 0;
static int s_pre_phase = 7;
static int s_pre_cursor = 0;
static int s_pre_next_cat = -1;
static int s_pre_prev_cat = -1;
static void preloader_reset_state(void) {
    s_pre_cat = g_app.current_category;
    s_pre_style = g_app.cfg.ps5ViewStyle;
    s_pre_count = g_app.active_view_list.count;
    s_pre_anchor = g_app.selected_index;
    s_pre_phase = 0;
    s_pre_cursor = 0;
    s_pre_next_cat = preloader_find_adjacent_cat(s_pre_cat, 1);
    s_pre_prev_cat = preloader_find_adjacent_cat(s_pre_cat, -1);
    if (s_pre_prev_cat == s_pre_next_cat) s_pre_prev_cat = -1;
}
static bool preloader_enqueue_path(const char *path) {
    if (!path || !path[0]) return false;
    if (async_tex_get_cached(path) != NULL || async_tex_is_failed(path)) return false;
    async_tex_preload(path);
    return true;
}
static bool s_boot_wait = false;
static uint64_t s_boot_anim_end = 0;
void ui_category_preloader_tick(void) {
    if (g_app.show_menu != 0) return;
    if (input_held(SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER)) {
        s_last_scroll_input_ms = sys_get_time_ms();
        return;
    }
    if (!s_boot_wait && ui_is_fast_scrolling()) return;
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    bool cat_changed = (s_pre_cat != g_app.current_category ||
                        s_pre_style != st ||
                        s_pre_count != g_app.active_view_list.count);
    int drift = g_app.selected_index - s_pre_anchor;
    if (drift < 0) drift = -drift;
    bool moved = (!s_boot_wait && drift >= 1);
    if (cat_changed || moved) {
        if (cat_changed || drift >= 5) async_tex_clear_preload_queue();
        preloader_reset_state();
    }
    if (s_pre_phase >= 7) return;
    bool bst = async_tex_is_burst();
    if (async_tex_pending_count() >= (bst ? 48 : 16)) return;
    size_t vram_used = async_tex_vram_used();
    size_t vram_max  = async_tex_vram_max();
    size_t cur_cap   = (vram_max > 4 * 1024 * 1024) ? (vram_max - 4 * 1024 * 1024) : vram_max;
    size_t adj_cap   = (vram_max > 8 * 1024 * 1024) ? (vram_max - 8 * 1024 * 1024) : vram_max;
    int shape = g_app.cfg.viewCoverShape[st];
    bool want_bg = (st != VIEW_CARTRIDGE && g_app.cfg.viewBgMode[st] == 0 && g_app.cfg.Game_Backgrounds != 0);
    int queued_this_frame = 0;
    int scanned_this_frame = 0;
    uint64_t pre_t0 = sys_get_time_ms();
    while (s_pre_phase < 7 && queued_this_frame < (bst ? 12 : 2) && scanned_this_frame < (bst ? 48 : 4)) {
        if (!bst && (sys_get_time_ms() - pre_t0) >= 2ULL) break;
        if (async_tex_pending_count() >= (bst ? 52 : 18)) break;
        if (s_pre_phase >= 2 && s_pre_phase <= 5 && vram_used >= adj_cap) {
            s_pre_phase = 6;
            s_pre_cursor = 0;
            continue;
        }
        if (s_pre_phase <= 1 && vram_used >= cur_cap) {
            s_pre_phase = 6;
            s_pre_cursor = 0;
            continue;
        }
        const GameList *list = NULL;
        bool is_current = false;
        bool is_bg_phase = false;
        int limit = 0;
        switch (s_pre_phase) {
            case 0: list = &g_app.active_view_list; is_current = true;  is_bg_phase = false; break;
            case 1: list = &g_app.active_view_list; is_current = true;  is_bg_phase = true;  break;
            case 2: list = (s_pre_next_cat >= 0) ? cache_get_raw_category_list(s_pre_next_cat) : NULL; is_bg_phase = false; break;
            case 3: list = (s_pre_prev_cat >= 0) ? cache_get_raw_category_list(s_pre_prev_cat) : NULL; is_bg_phase = false; break;
            case 4: s_pre_phase = 6; s_pre_cursor = 0; continue;
            case 5: s_pre_phase = 6; s_pre_cursor = 0; continue;
            case 6: list = &g_app.recently_played;  is_bg_phase = false; break;
            default: break;
        }
        if (!list || list->count <= 0) {
            s_pre_phase++;
            s_pre_cursor = 0;
            continue;
        }
        if (is_current) {
            int max_g = is_bg_phase ? 4 : 24;
            if (max_g > list->count) max_g = list->count;
            limit = max_g * 2;
        } else {
            limit = list->count;
            if (s_pre_phase == 2 && limit > 20) limit = 20;
            if (s_pre_phase == 3 && limit > 12) limit = 12;
            if (s_pre_phase == 6 && limit > 8)  limit = 8;
        }
        if (s_pre_cursor >= limit) {
            s_pre_phase++;
            s_pre_cursor = 0;
            continue;
        }
        int idx = is_current ? preloader_outward_idx(s_pre_anchor, s_pre_cursor, list->count) : s_pre_cursor;
        s_pre_cursor++;
        if (idx < 0 || idx >= list->count) continue;
        const GameEntry *g = &list->items[idx];
        if (!is_current && s_pre_phase != 6 && !preloader_entry_visible(g)) continue;
        scanned_this_frame++;
        bool want_logo = (st == VIEW_PSISH || st == VIEW_DECKISH || st == VIEW_FLIXISH || st == VIEW_CARTRIDGE);
        if (!is_bg_phase) {
            const char *cp;
            if (st == VIEW_CARTRIDGE) {
                CartLabelCrop crop;
                bool has = config_cart_crop_get(g, &crop);
                cp = ui_game_cart_label_tex(g, has ? &crop : NULL);
            } else {
                cp = ui_game_cover_path(g, shape);
            }
            if (preloader_enqueue_path(cp)) queued_this_frame++;
            if (want_logo) {
                const char *lp = ui_get_cached_logo_path(g);
                if (preloader_enqueue_path(lp)) queued_this_frame++;
            }
        } else {
            if (want_bg) {
                const char *bp = ui_get_effective_bg_path(g);
                if (preloader_enqueue_path(bp)) queued_this_frame++;
                if (st == VIEW_DECKISH) {
                    const char *ep = ui_get_deckish_enlarged_path(g);
                    if (preloader_enqueue_path(ep)) queued_this_frame++;
                }
            }
        }
    }
}
static char s_boot_must[16][512];
static int s_boot_must_cnt = 0;
static void boot_preload_impl(bool block);
void ui_boot_preload(void) { boot_preload_impl(true); }
void ui_boot_preload_async(void) {
    async_tex_set_chunk_bake(true);
    boot_preload_impl(false);
    s_boot_wait = true;
    s_boot_anim_end = 0;
    input_set_blocked(true);
}

static int s_chunk_cat = -1;
static int s_chunk_style = -1;
static int s_chunk_count = -1;

void ui_batch_preload_check(void (*draw_view_cb)(void)) {
    (void)draw_view_cb;
    if (g_app.show_menu != 0 || s_boot_wait) return;
    GameList *list = &g_app.active_view_list;
    if (!list || list->count <= 0) return;
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    if (g_app.current_category == s_chunk_cat &&
        st == s_chunk_style &&
        list->count == s_chunk_count) {
        return;
    }
    s_chunk_cat = g_app.current_category;
    s_chunk_style = st;
    s_chunk_count = list->count;
    async_tex_clear_preload_queue();
    preloader_reset_state();
}
static void draw_8dot_spinner(float cx, float cy, float ring_r, float dot_r, unsigned int col);
static bool boot_anim_done(void) {
    switch (g_app.cfg.ps5ViewStyle) {
        case VIEW_DECKISH:   return g_ui.dk_veil_t <= 0.0f;
        case VIEW_FLIXISH:   return true;
        case VIEW_XISH:      return g_ui.xish_veil_t <= 0.0f;
        case VIEW_NSWISH:    return g_ui.nsw_veil_t <= 0.0f;
        default:
            return !g_ui.ps5_intro_active ||
                   (g_ui.ps5_intro_rev_set && ui_intro_dt() >= (g_ui.ps5_intro_is_cat ? 40.0f : 72.0f));
    }
}
void ui_draw_zoom_tex(vita2d_texture *tex, float ox, float oy, float k, unsigned int fill, bool do_fill) {
    if (!tex || k <= 0.0f) return;
    float tw = (float)vita2d_texture_get_width(tex), th = (float)vita2d_texture_get_height(tex);
    float x0 = ox, y0 = oy, x1 = ox + tw * k, y1 = oy + th * k;
    float W = (float)SCREEN_W, H = (float)SCREEN_H;
    if (do_fill) {
        float ya = fmaxf(y0, 0.0f), yb = fminf(y1, H);
        if (y0 > 0.0f) gfx_fill_rect(0.0f, 0.0f, W, fminf(y0, H) + 1.0f, fill);
        if (y1 < H) { float b = fmaxf(y1, 0.0f) - 1.0f; gfx_fill_rect(0.0f, b, W, H - b, fill); }
        if (yb > ya) {
            if (x0 > 0.0f) gfx_fill_rect(0.0f, ya, fminf(x0, W) + 1.0f, yb - ya, fill);
            if (x1 < W) { float l = fmaxf(x1, 0.0f) - 1.0f; gfx_fill_rect(l, ya, W - l, yb - ya, fill); }
        }
    }
    float u0 = floorf(fmaxf(0.0f, -ox / k)), u1 = ceilf(fminf(tw, (W - ox) / k));
    float v0 = floorf(fmaxf(0.0f, -oy / k)), v1 = ceilf(fminf(th, (H - oy) / k));
    if (u1 <= u0 || v1 <= v0) return;
    vita2d_draw_texture_part_scale(tex, ox + u0 * k, oy + v0 * k, u0, v0, u1 - u0, v1 - v0, k, k);
}
void ui_free_mask(vita2d_texture **t) {
    if (t && *t) { vita2d_wait_rendering_done(); vita2d_free_texture(*t); *t = NULL; }
}
void ui_mask_add_span(float *cov, int tw, float x1, float x2, int S) {
    if (x2 <= x1) return;
    int i0 = (int)floorf(x1 * S), i1 = (int)ceilf(x2 * S);
    if (i0 < 0) i0 = 0;
    if (i1 > tw) i1 = tw;
    for (int i = i0; i < i1; i++) {
        float a = fmaxf(x1 * S, (float)i), b = fminf(x2 * S, (float)(i + 1));
        if (b > a) cov[i] += b - a;
    }
}
bool ui_boot_anim_done(void) { return boot_anim_done(); }
bool ui_boot_loading(void) { return s_boot_wait || !boot_anim_done(); }

bool ui_boot_must_ready(void) {
    for (int i = 0; i < s_boot_must_cnt; i++) {
        if (async_tex_get_cached(s_boot_must[i]) == NULL && !async_tex_is_failed(s_boot_must[i])) return false;
    }
    return true;
}
bool ui_boot_wait_update(void) {
    if (!s_boot_wait) return false;
    uint64_t now = sys_get_time_ms();
    if (!s_boot_anim_end && boot_anim_done()) s_boot_anim_end = now;
    bool timed_out = s_boot_anim_end && (now - s_boot_anim_end >= 3500);
    if ((s_boot_anim_end && ui_boot_must_ready()) || timed_out) {
        s_boot_wait = false;
        async_tex_set_chunk_bake(false);
        input_set_blocked(false);
        preloader_reset_state();
        return false;
    }
    return true;
}
void ui_boot_wait_draw(void) {
    if (!s_boot_wait) return;
    if (boot_anim_done()) gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 70));
    draw_8dot_spinner(SCREEN_W * 0.5f, SCREEN_H * 0.5f, 22.0f, 4.0f, gfx_rgba(255, 255, 255, 255));
}
void mf_boot_mark(const char *name);
static void boot_preload_impl(bool block) {
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) cart_3d_init();
    preloader_reset_state();
    mf_boot_mark("preload_start");
    const GameList *list = &g_app.active_view_list;
    int total = list->count;
    s_boot_must_cnt = 0;
    if (total <= 0) return;
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    int shape = g_app.cfg.viewCoverShape[st];
    bool want_bg = (st != VIEW_CARTRIDGE && g_app.cfg.viewBgMode[st] == 0 && g_app.cfg.Game_Backgrounds != 0);
    int sel = g_app.selected_index;
    if (sel < 0 || sel >= total) sel = 0;
    char (*must_paths)[512] = s_boot_must;
    int must_count = 0;
    s_boot_must_cnt = 0;
    int max_vis = (total < 7) ? total : 7;
    for (int k = max_vis - 1; k >= 1; k--) {
        int ni = (sel + k) % total;
        const GameEntry *ng = &list->items[ni];
        const char *cp;
        if (st == VIEW_CARTRIDGE) {
            CartLabelCrop crop;
            bool has = config_cart_crop_get(ng, &crop);
            cp = ui_game_cart_label_tex(ng, has ? &crop : NULL);
        } else {
            cp = ui_game_cover_path(ng, shape);
        }
        if (cp[0] && must_count < 16) {
            snprintf(must_paths[must_count++], 512, "%s", cp);
            async_tex_request(cp);
        }
    }
    if (total > 1) {
        int li = (sel - 1 + total) % total;
        const GameEntry *lg = &list->items[li];
        const char *cp;
        if (st == VIEW_CARTRIDGE) {
            CartLabelCrop crop;
            bool has = config_cart_crop_get(lg, &crop);
            cp = ui_game_cart_label_tex(lg, has ? &crop : NULL);
        } else {
            cp = ui_game_cover_path(lg, shape);
        }
        if (cp[0] && must_count < 16) {
            snprintf(must_paths[must_count++], 512, "%s", cp);
            async_tex_request(cp);
        }
    }
    mf_boot_mark("preload_covers");
    if (want_bg) {
        for (int k = 2; k >= 1; k--) {
            if (k >= total) continue;
            int ni = (sel + k) % total;
            const char *bp = ui_get_effective_bg_path(&list->items[ni]);
            if (bp[0]) async_tex_request(bp);
        }
    }
    {
        const GameEntry *fg = &list->items[sel];
        const char *flp = ui_get_cached_logo_path(fg);
        if (flp[0] && must_count < 16) {
            snprintf(must_paths[must_count++], 512, "%s", flp);
            async_tex_request(flp);
        }
        if (want_bg) {
            const char *fbp = ui_get_effective_bg_path(fg);
            if (fbp[0] && must_count < 16) {
                snprintf(must_paths[must_count++], 512, "%s", fbp);
                async_tex_request(fbp);
            }
        }
        const char *fcp;
        if (st == VIEW_CARTRIDGE) {
            CartLabelCrop crop;
            bool has = config_cart_crop_get(fg, &crop);
            fcp = ui_game_cart_label_tex(fg, has ? &crop : NULL);
        } else {
            fcp = ui_game_cover_path(fg, shape);
        }
        if (fcp[0] && must_count < 16) {
            snprintf(must_paths[must_count++], 512, "%s", fcp);
            async_tex_request(fcp);
        }
    }
    mf_boot_mark("preload_focus_art");
    s_boot_must_cnt = must_count;
    if (!block) return;
    uint64_t t0 = sys_get_time_ms();
    vita2d_texture *boot_bg = g_ui_assets.default_bg;
    while (sys_get_time_ms() - t0 < 8000ULL) {
        async_tex_tick_ex(16, 16 * 1024 * 1024);
        if (ui_boot_must_ready()) break;
        gfx_begin_frame();
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(8, 10, 16, 255));
        if (boot_bg) {
            int bw_i = (int)vita2d_texture_get_width(boot_bg);
            int bh_i = (int)vita2d_texture_get_height(boot_bg);
            if (bw_i > 0 && bh_i > 0) {
                float kx = (float)SCREEN_W / (float)bw_i;
                float ky = (float)SCREEN_H / (float)bh_i;
                float s = (kx > ky) ? kx : ky;
                float ox = ((float)SCREEN_W - (float)bw_i * s) * 0.5f;
                float oy = ((float)SCREEN_H - (float)bh_i * s) * 0.5f;
                gfx_draw_image_scaled(boot_bg, ox, oy, (float)bw_i * s, (float)bh_i * s, gfx_rgba(255, 255, 255, 255));
            }
        }
        gfx_end_frame();
    }
}

unsigned int ui_fade_color(unsigned int c, float k) {
    if (k >= 1.0f) return c;
    if (k <= 0.0f) return (c & 0x00FFFFFFU);
    uint8_t a = (uint8_t)((c >> 24) & 0xFFU);
    uint8_t na = (uint8_t)(a * k + 0.5f);
    return (c & 0x00FFFFFFU) | ((unsigned int)na << 24);
}
unsigned int ui_ps5_panel_col(int idx) {
    if (idx <= 0 || idx > MF_COLOR_WHEEL_COUNT) return gfx_rgba(8, 8, 12, 140);
    return config_color_wheel_rgba(idx - 1, 190);
}
unsigned int ui_ps5_hl_idx(int idx, uint8_t a) {
    if (idx <= 0 || idx > MF_COLOR_WHEEL_COUNT) return gfx_rgba(255, 255, 255, a);
    return config_color_wheel_rgba(idx - 1, a);
}
unsigned int ui_ps5_hl(uint8_t a) {
    return ui_ps5_hl_idx(g_app.cfg.ps5HighlightColor, a);
}
unsigned int ui_steam_accent(uint8_t a) {
    if (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        return (g_app.cfg.flixThemeColor == 0) ? gfx_rgba(229, 9, 20, a)
                                               : config_color_wheel_rgba(g_app.cfg.flixThemeColor, a);
    }
    return config_color_wheel_rgba(g_app.cfg.deckThemeColor, a);
}
unsigned int ui_steam_hl(uint8_t a) {
    if (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        if (g_app.cfg.flixHighlightColor == 0) return ui_steam_accent(a);
        return ui_ps5_hl_idx(g_app.cfg.flixHighlightColor, a);
    }
    if (g_app.cfg.deckHighlightColor == 0) return ui_steam_accent(a);
    return ui_ps5_hl_idx(g_app.cfg.deckHighlightColor, a);
}
unsigned int ui_xbox_accent(uint8_t a) {
    return config_color_wheel_rgba(g_app.cfg.xishThemeColor, a);
}
unsigned int ui_xbox_hl(uint8_t a) {
    if (g_app.cfg.xishHighlightColor == 0) return ui_xbox_accent(a);
    return ui_ps5_hl_idx(g_app.cfg.xishHighlightColor, a);
}
unsigned int ui_nsw_accent(uint8_t a) {
    return config_color_wheel_rgba(g_app.cfg.nswThemeColor, a);
}
unsigned int ui_nsw_theme(uint8_t a) {
    return ui_nsw_accent(a);
}
unsigned int ui_nsw_hl(uint8_t a) {
    if (g_app.cfg.nswHighlightColor == 0) return ui_ps5_hl_idx(0, a);
    return ui_ps5_hl_idx(g_app.cfg.nswHighlightColor, a);
}
unsigned int ui_nsw_panel(void) {
    return ui_ps5_panel_col(g_app.cfg.nswPanelColor);
}
bool ui_nsw_is_light(void) {
    return false;
}
const char *ui_hl_label(int idx) {
    if (idx <= 0 || idx > MF_COLOR_WHEEL_COUNT) {
        if (g_app.cfg.ps5ViewStyle == VIEW_DECKISH) return COLOR_WHEEL_NAMES[g_app.cfg.deckThemeColor];
        if (g_app.cfg.ps5ViewStyle == VIEW_XISH)    return COLOR_WHEEL_NAMES[g_app.cfg.xishThemeColor];
        return "Snow";
    }
    return COLOR_WHEEL_NAMES[idx - 1];
}
unsigned int ui_theme_color(uint8_t alpha) {
    return config_color_wheel_rgba(config_active_view_theme_color(), alpha);
}
unsigned int ui_panel_color(uint8_t alpha) {
    int idx = config_active_view_panel_color();
    if (idx <= 0 || idx > MF_COLOR_WHEEL_COUNT) return gfx_rgba(12, 14, 20, alpha);
    return config_color_wheel_rgba(idx - 1, alpha);
}

unsigned int ui_text_primary(void) { return gfx_rgba(245, 247, 252, 255); }
unsigned int ui_text_muted(void)   { return gfx_rgba(175, 182, 198, 255); }
void ui_draw_corner_vignette(void) {
    if (g_ui_assets.shade_tl) gfx_draw_image(g_ui_assets.shade_tl, 0, 0);
    if (g_ui_assets.shade_tr) gfx_draw_image(g_ui_assets.shade_tr, 780, 0);
    if (g_ui_assets.shade_bl) gfx_draw_image(g_ui_assets.shade_bl, 0, 434);
    if (g_ui_assets.shade_br) gfx_draw_image(g_ui_assets.shade_br, 780, 434);
}
void ui_shade_ps5(void) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st == VIEW_FLIXISH) return;
    if (st != VIEW_PSISH && st != VIEW_DECKISH) {
        ui_draw_corner_vignette();
        return;
    }
    enum { GX = 12, GY = 8 };
    vita2d_color_vertex *vs = (vita2d_color_vertex *)vita2d_pool_memalign(
        (size_t)(GX * GY * 6) * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!vs) {
        ui_draw_corner_vignette();
        return;
    }
    unsigned int grid_col[GY + 1][GX + 1];
    for (int iy = 0; iy <= GY; iy++) {
        float v = (float)iy / (float)GY;
        float a_top = 0.66f * powf(fmaxf(0.0f, 1.0f - v / 0.30f), 1.8f);
        float bot_v = powf(fmaxf(0.0f, (v - 0.44f) / 0.56f), 1.55f);
        for (int ix = 0; ix <= GX; ix++) {
            float u = (float)ix / (float)GX;
            float a_left = 0.84f * powf(fmaxf(0.0f, 1.0f - u / 0.68f), 1.65f);
            float a_bot  = 0.82f * bot_v * (1.0f - 0.32f * u);
            float a = 1.0f - (1.0f - a_top) * (1.0f - a_left) * (1.0f - a_bot);
            if (a < 0.0f) a = 0.0f;
            if (a > 0.97f) a = 0.97f;
            uint8_t alpha = (uint8_t)(a * 255.0f + 0.5f);
            grid_col[iy][ix] = gfx_rgba(4, 6, 12, alpha);
        }
    }
    int n = 0;
    for (int iy = 0; iy < GY; iy++) {
        float y0 = (float)iy * ((float)SCREEN_H / (float)GY);
        float y1 = (float)(iy + 1) * ((float)SCREEN_H / (float)GY);
        for (int ix = 0; ix < GX; ix++) {
            float x0 = (float)ix * ((float)SCREEN_W / (float)GX);
            float x1 = (float)(ix + 1) * ((float)SCREEN_W / (float)GX);
            unsigned int c00 = grid_col[iy][ix];
            unsigned int c10 = grid_col[iy][ix + 1];
            unsigned int c01 = grid_col[iy + 1][ix];
            unsigned int c11 = grid_col[iy + 1][ix + 1];
            vs[n++] = (vita2d_color_vertex){ x0, y0, 0.5f, c00 };
            vs[n++] = (vita2d_color_vertex){ x1, y0, 0.5f, c10 };
            vs[n++] = (vita2d_color_vertex){ x0, y1, 0.5f, c01 };
            vs[n++] = (vita2d_color_vertex){ x1, y0, 0.5f, c10 };
            vs[n++] = (vita2d_color_vertex){ x1, y1, 0.5f, c11 };
            vs[n++] = (vita2d_color_vertex){ x0, y1, 0.5f, c01 };
        }
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, vs, n);
}
static bool bg_crop_geom(const BgLayer *L, int iw, int ih, float bx, float by, float bw, float bh, float yf,
                         float *sx_out, float *sy_out, float *ox, float *oy) {
    if (!L->has_crop) return false;
    float sx, sy, sw, sh;
    if (L->crop.fit_fill) {
        sx = 0.0f;
        sy = 0.0f;
        sw = (float)iw;
        sh = (float)ih;
        ui_apply_uv_crop(iw, ih, &L->crop, &sx, &sy, &sw, &sh);
        *sx_out = bw / sw;
        *sy_out = bh / sh;
    } else {
        float s0 = fmaxf(bw / (float)iw, bh / (float)ih);
        sw = bw / s0;
        sh = bh / s0;
        sx = ((float)iw - sw) * 0.5f;
        sy = ((float)ih - sh) * yf;
        ui_apply_uv_crop(iw, ih, &L->crop, &sx, &sy, &sw, &sh);
        *sx_out = bw / sw;
        *sy_out = bw / sw;
    }
    *ox = bx - sx * (*sx_out);
    *oy = by - sy * (*sy_out);
    return true;
}
static void draw_bg_layer_cols(const BgLayer *L, float x0, float x1, uint8_t alpha, float nsw_k) {
    if (x1 <= x0 || alpha == 0) return;
    const vita2d_texture *tex = NULL;
    if (L->kind == 1 || L->kind == 2) {
        char key_buf[516];
        const char *key = L->path[0] ? ui_hd_tex_key(L->path, key_buf, sizeof(key_buf)) : NULL;
        tex = (key && key[0]) ? async_tex_get_cached(key) : NULL;
    } else if (L->kind == 3) {
        tex = L->tex;
    }
    if (L->kind == 0 || !tex) {
        gfx_fill_rect(x0, 0, x1 - x0, SCREEN_H, gfx_rgba(0, 0, 0, alpha));
        return;
    }
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    bool fx = (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH);
    float im = fx ? view_flixish_idle_mix() : 0.0f;
    float bx = fx ? (280.0f * (1.0f - im)) : 0.0f;
    float by = fx ? (44.0f * (1.0f - im)) : 0.0f;
    float bw = fx ? (680.0f + (960.0f - 680.0f) * im) : (float)SCREEN_W;
    float bh = fx ? (296.0f + (544.0f - 296.0f) * im) : (float)SCREEN_H;
    float kx = bw / (float)iw;
    float ky = bh / (float)ih;
    float s_x = (kx > ky) ? kx : ky;
    float s_y = s_x;
    float ox = bx + (bw - iw * s_x) * 0.5f;
    float oy = by + (bh - ih * s_y) * (fx ? (0.25f + 0.25f * im) : 0.5f);
    bg_crop_geom(L, iw, ih, bx, by, bw, bh, fx ? (0.25f + 0.25f * im) : 0.5f, &s_x, &s_y, &ox, &oy);
    float ua = (x0 - ox) / s_x;
    float ub = (x1 - ox) / s_x;
    if (ua < 0.0f) ua = 0.0f;
    if (ub > (float)iw) ub = (float)iw;
    float sw = ub - ua;
    if (sw <= 0.5f) return;
    uint8_t a = (uint8_t)(alpha * nsw_k + 0.5f);
    unsigned int col = gfx_rgba(L->tint, L->tint, L->tint, a);
    vita2d_draw_texture_tint_part_scale(tex, ox + ua * s_x, oy, ua, 0.0f, sw, (float)ih, s_x, s_y, col);
}
static void bg_draw_xf(const BgLayer *L, float dx, float zoom, uint8_t alpha, float nsw_k) {
    if (alpha == 0) return;
    const vita2d_texture *tex = NULL;
    if (L->kind == 1 || L->kind == 2) {
        char key_buf[516];
        const char *key = L->path[0] ? ui_hd_tex_key(L->path, key_buf, sizeof(key_buf)) : NULL;
        tex = (key && key[0]) ? async_tex_get_cached(key) : NULL;
    }
    else if (L->kind == 3) tex = L->tex;
    if (L->kind == 0 || !tex) { gfx_fill_rect(dx, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, alpha)); return; }
    int iw = (int)vita2d_texture_get_width(tex), ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    bool fx = (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH);
    float im = fx ? view_flixish_idle_mix() : 0.0f;
    float bx = fx ? (280.0f * (1.0f - im)) : 0.0f;
    float by = fx ? (44.0f * (1.0f - im)) : 0.0f;
    float bw = fx ? (680.0f + (960.0f - 680.0f) * im) : (float)SCREEN_W;
    float bh = fx ? (296.0f + (544.0f - 296.0f) * im) : (float)SCREEN_H;
    float kx = bw / iw, ky = bh / ih;
    float s_x = ((kx > ky) ? kx : ky) * zoom;
    float s_y = s_x;
    float ox = bx + (bw - iw * s_x) * 0.5f + dx;
    float oy = by + (bh - ih * s_y) * (fx ? (0.25f + 0.25f * im) : 0.5f);
    {
        float yf = fx ? (0.25f + 0.25f * im) : 0.5f;
        float sx1 = s_x, sy1 = s_y, ox1 = 0.0f, oy1 = 0.0f;
        if (bg_crop_geom(L, iw, ih, bx, by, bw, bh, yf, &sx1, &sy1, &ox1, &oy1)) {
            float cxs = bx + bw * 0.5f, cys = by + bh * 0.5f;
            s_x = sx1 * zoom;
            s_y = sy1 * zoom;
            ox = cxs + (ox1 - cxs) * zoom + dx;
            oy = cys + (oy1 - cys) * zoom;
        }
    }
    uint8_t a = (uint8_t)(alpha * nsw_k + 0.5f);
    vita2d_draw_texture_tint_scale(tex, ox, oy, s_x, s_y, gfx_rgba(L->tint, L->tint, L->tint, a));
}
static void bg_draw_blur(const BgLayer *L, float r, uint8_t alpha, float nsw_k) {
    bg_draw_xf(L, 0, 1.0f, alpha, nsw_k);
    if (r < 0.5f) return;
    uint8_t a2 = (uint8_t)(alpha * 0.35f);
    bg_draw_xf(L, -r, 1.0f, a2, nsw_k);
    bg_draw_xf(L,  r, 1.0f, a2, nsw_k);
    bg_draw_xf(L, 0, 1.0f + r * 0.004f, a2, nsw_k);
    bg_draw_xf(L, 0, 1.0f - r * 0.004f, a2, nsw_k);
}
static float bg_trans_dur(int tm, bool fade) {
    if (fade) return 260.0f;
    switch (tm) { case 1: return 350.0f; case 2: return 300.0f; case 3: return 400.0f;
                  case 4: return 400.0f; case 5: return 380.0f; case 6: return 350.0f; }
    return 200.0f;
}
static void bg_draw_special(int tm, float p, float nsw_k) {
    float e = p * p * (3.0f - 2.0f * p);
    uint8_t ae = (uint8_t)(255.0f * e + 0.5f);
    float W = (float)SCREEN_W;
    switch (tm) {
    case 1:
        bg_draw_xf(&s_bg_old, 0, 1.0f, 255, nsw_k);
        bg_draw_xf(&s_bg_cur, 0, 1.0f, ae, nsw_k);
        break;
    case 2:
        bg_draw_xf(&s_bg_old, s_bg_wipe_dir * W * e, 1.0f, 255, nsw_k);
        bg_draw_xf(&s_bg_cur, s_bg_wipe_dir * W * (e - 1.0f), 1.0f, 255, nsw_k);
        break;
    case 3:
        if (p < 0.5f) {
            float q = p * 2.0f; q = q * q * (3.0f - 2.0f * q);
            bg_draw_xf(&s_bg_old, 0, 1.0f, (uint8_t)(255.0f * (1.0f - q) + 0.5f), nsw_k);
        } else {
            float q = p * 2.0f - 1.0f; q = q * q * (3.0f - 2.0f * q);
            bg_draw_xf(&s_bg_cur, 0, 1.0f, (uint8_t)(255.0f * q + 0.5f), nsw_k);
        }
        break;
    case 4:
        bg_draw_xf(&s_bg_old, 0, 1.0f, 255, nsw_k);
        bg_draw_xf(&s_bg_cur, 0, 1.05f - 0.05f * e, ae, nsw_k);
        break;
    case 6:
        bg_draw_blur(&s_bg_old, 10.0f * e, 255, nsw_k);
        bg_draw_blur(&s_bg_cur, 10.0f * (1.0f - e), ae, nsw_k);
        break;
    }
}
float ui_cover_size_mul(void) {
    static const float v[4] = { 0.7f, 1.0f, 1.25f, 1.5f };
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    int i = g_app.cfg.coverSize[st];
    return v[(i < 0 || i > 3) ? 1 : i];
}
float ui_focus_zoom_mul(void) {
    static const float v[5] = { 0.0f, 0.6f, 1.0f, 2.0f, 3.0f };
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    int i = g_app.cfg.focusZoom[st];
    return v[(i < 0 || i > 4) ? 2 : i];
}
void ui_bg_request_crossfade(void) {
    s_bg_crossfade_pending = true;
}
void ui_draw_background(const GameEntry *focused_game, float darken_alpha) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    if (st == VIEW_CARTRIDGE) {
        darken_alpha = fmaxf(darken_alpha, 0.55f);
    }
    int bg_mode = g_app.cfg.viewBgMode[st];
    bool lib_bg = (st == VIEW_PSISH) && ((g_ui.lib && !g_ui.grid_mode) || (g_ui.grid_mode && g_ui.gt_dir == -1 && g_ui.lib_ret));
    BgLayer target = {0};
    bool game_changed = false;
    if (!focused_game) {
        game_changed = s_bg_id_valid;
    } else if (!s_bg_id_valid ||
               focused_game->app_type != s_bg_id_type ||
               strcmp(focused_game->name, s_bg_id_name) != 0 ||
               strcmp(focused_game->game_path, s_bg_id_path) != 0) {
        game_changed = true;
    }
    bool fast_scroll = ui_is_fast_scrolling() ||
                       ((sys_get_time_ms() - s_last_scroll_input_ms) < 120);
    if (game_changed) {
        if (focused_game) {
            s_bg_id_valid = true;
            s_bg_id_type = focused_game->app_type;
            snprintf(s_bg_id_name, sizeof(s_bg_id_name), "%s", focused_game->name);
            snprintf(s_bg_id_path, sizeof(s_bg_id_path), "%s", focused_game->game_path);
        } else {
            s_bg_id_valid = false;
            s_bg_id_type = -999;
            s_bg_id_name[0] = '\0';
            s_bg_id_path[0] = '\0';
        }
        s_bg_settle_frames = 0;
        s_bg_pending_path[0] = '\0';
        s_bg_path_resolved = false;
        s_bg_resolved_path[0] = '\0';
        s_bg_wipe_dir = (g_ui.bg_dir == -1) ? 1 : -1;
    } else if (fast_scroll) {
        s_bg_settle_frames = 0;
    } else {
        s_bg_settle_frames++;
    }
    vita2d_texture *bg_tex = NULL;
    char bgp[512] = "";
    bool waiting_async_bg = false;
    bool bg_already_cached = false;
    if (!lib_bg && bg_mode == 0 && g_app.cfg.Game_Backgrounds && focused_game) {
        if (fast_scroll || s_bg_settle_frames < 5) {
            waiting_async_bg = true;
        } else {
            if (!s_bg_path_resolved) {
                s_bg_path_resolved = true;
                const char *res = ui_get_effective_bg_path(focused_game);
                snprintf(s_bg_resolved_path, sizeof(s_bg_resolved_path), "%s", (res && res[0]) ? res : "");
            }
            if (s_bg_resolved_path[0]) {
                snprintf(bgp, sizeof(bgp), "%s", s_bg_resolved_path);
                char bg_key_buf[516];
                const char *bg_key = ui_hd_tex_key(s_bg_resolved_path, bg_key_buf, sizeof(bg_key_buf));
                bg_tex = async_tex_get_cached(bg_key);
                if (bg_tex) {
                    bg_already_cached = true;
                } else {
                    bg_tex = async_tex_request(bg_key);
                    if (!bg_tex && !async_tex_is_failed(bg_key)) {
                        waiting_async_bg = true;
                    }
                }
            }
        }
    }
    if (lib_bg) {
        target.kind = 3;
        target.tex = NULL;
        target.tint = 255;
        snprintf(target.path, sizeof(target.path), "__ps5_lib__");
        bg_already_cached = true;
    } else if (bg_tex) {
        target.kind = 1;
        snprintf(target.path, sizeof(target.path), "%s", bgp);
        target.tex = bg_tex;
        target.tint = (st == VIEW_PSISH || st == VIEW_FLIXISH) ? 255 : 215;
        if (focused_game) target.has_crop = config_art_crop_get(focused_game, ART_CROP_BG, &target.crop);
    } else if (waiting_async_bg && s_bg_cur.kind != 0) {
        target = s_bg_cur;
    } else if (bg_mode == 0 && g_app.cfg.Game_Backgrounds && focused_game && focused_game->icon_path[0]) {
        char ic_key_buf[516];
        const char *ic_key = ui_hd_tex_key(focused_game->icon_path, ic_key_buf, sizeof(ic_key_buf));
        vita2d_texture *cov = async_tex_request(ic_key);
        if (cov) {
            target.kind = 2;
            snprintf(target.path, sizeof(target.path), "%s", focused_game->icon_path);
            target.tex = cov;
            target.tint = 150;
        }
    }
    if (target.kind == 0) {
        target.kind = 3;
        target.tint = 255;
        if (g_app.cfg.viewWall[st] > 0 && s_wall_tex) {
            target.tex = s_wall_tex;
            snprintf(target.path, sizeof(target.path), "%s", s_wall_path);
        } else if (g_ui_assets.default_bg) {
            target.tex = g_ui_assets.default_bg;
            snprintf(target.path, sizeof(target.path), "__default__");
        }
    }
    if (s_bg_cur.kind == 0) {
        s_bg_cur = target;
    } else if (target.kind == s_bg_cur.kind && strcmp(target.path, s_bg_cur.path) == 0) {
        s_bg_cur.has_crop = target.has_crop;
        s_bg_cur.crop = target.crop;
    } else if (target.kind != s_bg_cur.kind || strcmp(target.path, s_bg_cur.path) != 0) {
        if (!g_ui.fling.active && (bg_already_cached || s_bg_settle_frames >= 2 || target.kind == 3)) {
            bool want_fade = s_bg_crossfade_pending ||
                             (st == VIEW_PSISH && (g_ui.gt_dir != 0 || lib_bg || strcmp(s_bg_cur.path, "__ps5_lib__") == 0));
            s_bg_crossfade_pending = false;
            s_bg_old = s_bg_cur;
            s_bg_cur = target;
            s_bg_wipe_t0 = sys_get_time_ms();
            s_bg_wipe_active = true;
            s_bg_is_fade = want_fade;
        }
    }
    gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(8, 10, 16, 255));
    float nsw_k = 1.0f;
    if (s_bg_wipe_active) {
        uint64_t el = sys_get_time_ms() - s_bg_wipe_t0;
        int tm = s_bg_is_fade ? 0 : g_app.cfg.bgTransition;
        float dur = bg_trans_dur(tm, s_bg_is_fade);
        float p = (float)el / dur;
        if (p >= 1.0f) {
            s_bg_wipe_active = false;
            s_bg_is_fade = false;
            draw_bg_layer_cols(&s_bg_cur, 0, SCREEN_W, 255, nsw_k);
        } else if (tm == 1 || tm == 2 || tm == 3 || tm == 4 || tm == 6) {
            bg_draw_special(tm, p, nsw_k);
        } else if (s_bg_is_fade) {
            float e = p * p * (3.0f - 2.0f * p);
            uint8_t a_out = (uint8_t)(255.0f * (1.0f - e) + 0.5f);
            uint8_t a_in  = (uint8_t)(255.0f * e + 0.5f);
            if (a_out > 0) draw_bg_layer_cols(&s_bg_old, 0, SCREEN_W, a_out, nsw_k);
            if (a_in  > 0) draw_bg_layer_cols(&s_bg_cur, 0, SCREEN_W, a_in,  nsw_k);
        } else {
            float u = 1.0f - p;
            float e = 1.0f - u * sqrtf(u);
            float F = (tm == 5) ? 96.0f : 48.0f;
            float solid = e * (SCREEN_W + F) - F;
            float from = solid < 0.0f ? 0.0f : solid;
            if (s_bg_wipe_dir == 1) {
                draw_bg_layer_cols(&s_bg_old, from, SCREEN_W, 255, nsw_k);
                if (solid > 0.0f) draw_bg_layer_cols(&s_bg_cur, 0, fminf(solid, SCREEN_W), 255, nsw_k);
                for (int j = 0; j < 3; j++) {
                    float xa = solid + j * (F / 3.0f);
                    float xb = solid + (j + 1) * (F / 3.0f);
                    if (xb > 0.0f && xa < SCREEN_W) {
                        if (xa < 0.0f) xa = 0.0f;
                        if (xb > SCREEN_W) xb = SCREEN_W;
                        uint8_t fa = (uint8_t)(255.0f * (1.0f - (j + 0.5f) / 3.0f) + 0.5f);
                        draw_bg_layer_cols(&s_bg_cur, xa, xb, fa, nsw_k);
                    }
                }
            } else {
                draw_bg_layer_cols(&s_bg_old, 0, SCREEN_W - from, 255, nsw_k);
                if (solid > 0.0f) draw_bg_layer_cols(&s_bg_cur, fmaxf(0.0f, SCREEN_W - solid), SCREEN_W, 255, nsw_k);
                for (int j = 0; j < 3; j++) {
                    float xa = SCREEN_W - (solid + (j + 1) * (F / 3.0f));
                    float xb = SCREEN_W - (solid + j * (F / 3.0f));
                    if (xb > 0.0f && xa < SCREEN_W) {
                        if (xa < 0.0f) xa = 0.0f;
                        if (xb > SCREEN_W) xb = SCREEN_W;
                        uint8_t fa = (uint8_t)(255.0f * (1.0f - (j + 0.5f) / 3.0f) + 0.5f);
                        draw_bg_layer_cols(&s_bg_cur, xa, xb, fa, nsw_k);
                    }
                }
            }
        }
    } else if (st == VIEW_FLIXISH && view_flixish_idle_mix() > 0.005f) {
        static char s_fx_enl_path[512] = "";
        static float s_fx_enl_fade = 0.0f;
        float im = view_flixish_idle_mix();
        draw_bg_layer_cols(&s_bg_cur, 0, SCREEN_W, 255, nsw_k);
        if (bg_mode == 0 && g_app.cfg.Game_Backgrounds && focused_game) {
            const char *enlp = ui_get_deckish_enlarged_path(focused_game);
            if (enlp && enlp[0] && strcmp(enlp, s_bg_cur.path) != 0) {
                if (strcmp(s_fx_enl_path, enlp) != 0) {
                    snprintf(s_fx_enl_path, sizeof(s_fx_enl_path), "%s", enlp);
                    s_fx_enl_fade = 0.0f;
                }
                char enl_key_buf[516];
                const char *enl_key = ui_hd_tex_key(enlp, enl_key_buf, sizeof(enl_key_buf));
                vita2d_texture *etex = async_tex_request(enl_key);
                if (etex) {
                    s_fx_enl_fade = fminf(1.0f, s_fx_enl_fade + 0.045f);
                    float alpha_k = fminf(im, s_fx_enl_fade);
                    BgLayer enl_L = {0};
                    enl_L.kind = 3;
                    enl_L.tex = etex;
                    enl_L.tint = 255;
                    enl_L.has_crop = config_art_crop_get(focused_game, ART_CROP_ENLARGED, &enl_L.crop);
                    bg_draw_xf(&enl_L, 0.0f, 1.0f, (uint8_t)(255.0f * alpha_k + 0.5f), nsw_k);
                }
            } else {
                s_fx_enl_path[0] = '\0';
                s_fx_enl_fade = 0.0f;
            }
        } else {
            s_fx_enl_path[0] = '\0';
            s_fx_enl_fade = 0.0f;
        }
    } else {
        draw_bg_layer_cols(&s_bg_cur, 0, SCREEN_W, 255, nsw_k);
    }
    if (st == VIEW_NSWISH) {
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(8, 10, 16, 199));
    }
    ui_shade_ps5();
    if (darken_alpha > 0.01f) {
        uint8_t da = (uint8_t)(darken_alpha * 255.0f);
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(8, 10, 16, da));
    }
}
void ui_ps5_round_rect(float x1, float y1, float x2, float y2, int r, unsigned int color) {
    float w = x2 - x1;
    float h = y2 - y1;
    if (w <= 0.0f || h <= 0.0f || (color >> 24) == 0) return;
    if (r * 2 > (int)h) r = (int)(h * 0.5f);
    if (r * 2 > (int)w) r = (int)(w * 0.5f);
    if (r < 1) {
        gfx_fill_rect(x1, y1, w, h, color);
        return;
    }
    gfx_draw_rounded_rect(x1, y1, w, h, (float)r, color);
}
static void mf_outline_impl(float ix, float iy, float dw, float dh, int cr, unsigned int color, int thick, int gap, bool halo) {
    if (thick > 4) thick = 4;
    if (thick < 1 || (color >> 24) == 0) return;
    if (gap < 0) gap = 0;
    float x1 = ix - (float)(gap + thick);
    float y1 = iy - (float)(gap + thick);
    float x2 = ix + dw + (float)(gap + thick);
    float y2 = iy + dh + (float)(gap + thick);
    float fw = x2 - x1;
    float fh = y2 - y1;
    int min_half = (int)((fw < fh ? fw : fh) * 0.5f);
    int R = (cr > 0) ? (cr + gap + thick) : 0;
    if (R > min_half) R = min_half;
    int ca = (int)((color >> 24) & 0xFF);
    if (thick >= 1 && ca >= 100) {
        int cr_r = (int)(color & 0xFF), cr_g = (int)((color >> 8) & 0xFF), cr_b = (int)((color >> 16) & 0xFF);
        unsigned int base_col = gfx_rgba((uint8_t)(cr_r * 0.56f), (uint8_t)(cr_g * 0.56f), (uint8_t)(cr_b * 0.56f), (uint8_t)(ca * 0.48f));
        uint8_t hr = (uint8_t)(cr_r + (255 - cr_r) * 0.15f);
        uint8_t hg = (uint8_t)(cr_g + (255 - cr_g) * 0.15f);
        uint8_t hb = (uint8_t)(cr_b + (255 - cr_b) * 0.15f);
        unsigned int hi_col = gfx_rgba(hr, hg, hb, (uint8_t)ca);
        float speed = (g_app.cfg.ps5ViewStyle == VIEW_PSISH) ? 0.0028f : 0.0011f;
        float phase = fmodf((float)sys_get_time_ms() * speed, 6.2831853f);
        bool wide_bright = (g_app.cfg.ps5ViewStyle != VIEW_PSISH);
        gfx_draw_rounded_rect_outline_shimmer(x1, y1, fw, fh, (R >= 2) ? (float)R : 0.0f,
                                            (float)thick, base_col, hi_col, phase, halo, wide_bright);
        return;
    }
    if (R >= 2) {
        gfx_draw_rounded_rect_outline(x1, y1, fw, fh, (float)R, (float)thick, color);
        return;
    }
    float tf = (float)thick;
    gfx_fill_rect(x1, y1, fw, tf, color);
    gfx_fill_rect(x1, y2 - tf, fw, tf, color);
    gfx_fill_rect(x1, y1 + tf, tf, fh - 2.0f * tf, color);
    gfx_fill_rect(x2 - tf, y1 + tf, tf, fh - 2.0f * tf, color);
}
void ui_mf_outline(float ix, float iy, float dw, float dh, int cr, unsigned int color, int thick, int gap) {
    mf_outline_impl(ix, iy, dw, dh, cr, color, thick, gap, false);
}
void ui_mf_cover_outline(float ix, float iy, float dw, float dh, int cr, unsigned int color, int thick, int gap) {
    mf_outline_impl(ix, iy, dw, dh, cr, color, thick, gap, true);
}
static int active_cover_shape(void) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    return g_app.cfg.viewCoverShape[st];
}
static int active_cover_edge(void) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st < 0 || st >= MF_VIEW_COUNT) st = 0;
    return g_app.cfg.viewCoverEdge[st];
}
bool g_ui_cover_subpixel = false;
static float cov_snap(float v) { return g_ui_cover_subpixel ? v : floorf(v); }
int ui_cover_radius(float w, float h) {
    int edge = active_cover_edge();
    float m = w < h ? w : h;
    if (edge == 2) {
        int r = (int)(m * 0.08f + 0.5f);
        return r < 4 ? 4 : r;
    }
    if (edge == 1) {
        int r = (int)(m * 0.04f + 0.5f);
        return r < 3 ? 3 : r;
    }
    return 0;
}
void ui_cover_shape_bounds(float x, float y, float w, float h, int iw, int ih, int shape,
                           float *ox, float *oy, float *ow, float *oh) {
    if (shape < 0) shape = active_cover_shape();
    if (shape == 0 && iw > 0 && ih > 0) {
        float sc = fminf(w / (float)iw, h / (float)ih);
        float dw = g_ui_cover_subpixel ? (float)iw * sc : floorf((float)iw * sc + 0.5f);
        float dh = g_ui_cover_subpixel ? (float)ih * sc : floorf((float)ih * sc + 0.5f);
        *ox = x + cov_snap((w - dw) * 0.5f);
        *oy = y + cov_snap((h - dh) * 0.5f);
        *ow = dw;
        *oh = dh;
        return;
    }
    if (shape == 2) {
        float side = w < h ? w : h;
        *ox = x + cov_snap((w - side) * 0.5f);
        *oy = y + cov_snap((h - side) * 0.5f);
        *ow = side;
        *oh = side;
        return;
    }
    *ox = x; *oy = y; *ow = w; *oh = h;
}
static void compute_cover_rect_and_uv(const vita2d_texture *tex, float x, float y, float w, float h, int shape,
                                      float *dx, float *dy, float *dw, float *dh,
                                      float *sx, float *sy, float *sw, float *sh) {
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (shape < 0) shape = active_cover_shape();
    *dx = x; *dy = y; *dw = w; *dh = h;
    *sx = 0.0f; *sy = 0.0f; *sw = (float)iw; *sh = (float)ih;
    if (shape == 0) {
        float sc = fminf(w / (float)iw, h / (float)ih);
        *dw = (g_ui_cover_subpixel ? (float)iw * sc : floorf((float)iw * sc + 0.5f));
        *dh = (g_ui_cover_subpixel ? (float)ih * sc : floorf((float)ih * sc + 0.5f));
        *dx = x + cov_snap((w - *dw) * 0.5f);
        *dy = y + cov_snap((h - *dh) * 0.5f);
    } else {
        if (shape == 2) {
            float side = g_ui_cover_subpixel ? (w < h ? w : h) : floorf((w < h ? w : h) + 0.5f);
            *dx = x + floorf((w - side) * 0.5f);
            *dy = y + floorf((h - side) * 0.5f);
            *dw = side;
            *dh = side;
        }
        float ratio = *dw / *dh;
        if ((float)iw / (float)ih > ratio) {
            *sw = fmaxf(1.0f, floorf((float)ih * ratio + 0.5f));
        } else {
            *sh = fmaxf(1.0f, floorf((float)iw / ratio + 0.5f));
        }
        *sx = floorf(((float)iw - *sw) * 0.5f);
        *sy = floorf(((float)ih - *sh) * 0.5f);
    }
}
void ui_apply_uv_crop(int iw, int ih, const CartLabelCrop *crop, float *sx, float *sy, float *sw, float *sh) {
    if (!crop || iw <= 0 || ih <= 0) return;
    float z = (crop->zoom > 0.05f) ? crop->zoom : 1.0f;
    float nsw = *sw / z;
    float nsh = *sh / z;
    if (nsw > (float)iw) nsw = (float)iw;
    if (nsh > (float)ih) nsh = (float)ih;
    float cx = *sx + *sw * 0.5f + crop->off_x * (*sw);
    float cy = *sy + *sh * 0.5f + crop->off_y * (*sh);
    float nsx = cx - nsw * 0.5f;
    float nsy = cy - nsh * 0.5f;
    if (nsx < 0.0f) nsx = 0.0f;
    if (nsy < 0.0f) nsy = 0.0f;
    if (nsx + nsw > (float)iw) nsx = (float)iw - nsw;
    if (nsy + nsh > (float)ih) nsy = (float)ih - nsh;
    *sx = nsx; *sy = nsy; *sw = fmaxf(1.0f, nsw); *sh = fmaxf(1.0f, nsh);
}
void ui_draw_cropped_tex(const vita2d_texture *tex, float x, float y, float w, float h,
                         const CartLabelCrop *crop, unsigned int tint) {
    if (!tex || w <= 0.0f || h <= 0.0f || (tint >> 24) == 0) return;
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    float sx = 0.0f, sy = 0.0f, sw = (float)iw, sh = (float)ih;
    ui_apply_uv_crop(iw, ih, crop, &sx, &sy, &sw, &sh);
    vita2d_draw_texture_tint_part_scale(tex, x, y, sx, sy, sw, sh, w / sw, h / sh, tint);
}
void ui_draw_cover_with_shape_ex(const vita2d_texture *tex, float x, float y, float w, float h,
                                 int shape, const CartLabelCrop *crop, unsigned int tint) {
    if (!tex || w <= 0.0f || h <= 0.0f || (tint >> 24) == 0) return;
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    float dx, dy, dw, dh, sx, sy, sw, sh;
    compute_cover_rect_and_uv(tex, x, y, w, h, shape, &dx, &dy, &dw, &dh, &sx, &sy, &sw, &sh);
    if (crop && crop->fit_fill) {
        if (shape == 0 || (shape < 0 && active_cover_shape() == 0)) {
            dx = x; dy = y; dw = w; dh = h;
        }
        sx = 0.0f; sy = 0.0f; sw = (float)iw; sh = (float)ih;
    }
    ui_apply_uv_crop(iw, ih, crop, &sx, &sy, &sw, &sh);
    vita2d_draw_texture_tint_part_scale(tex, dx, dy, sx, sy, sw, sh, dw / sw, dh / sh, tint);
}
void ui_draw_cover_with_shape(const vita2d_texture *tex, float x, float y, float w, float h, int shape, unsigned int tint) {
    ui_draw_cover_with_shape_ex(tex, x, y, w, h, shape, NULL, tint);
}
void ui_draw_cover_rounded_ex(const vita2d_texture *tex, float x, float y, float w, float h,
                              int shape, int r, bool coarse, const CartLabelCrop *crop, unsigned int tint) {
    if (!tex || w <= 0.0f || h <= 0.0f || (tint >> 24) == 0) return;
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    float dx, dy, dw, dh, sx, sy, sw, sh;
    compute_cover_rect_and_uv(tex, x, y, w, h, shape, &dx, &dy, &dw, &dh, &sx, &sy, &sw, &sh);
    if (crop && crop->fit_fill) {
        if (shape == 0 || (shape < 0 && active_cover_shape() == 0)) {
            dx = x; dy = y; dw = w; dh = h;
        }
        sx = 0.0f; sy = 0.0f; sw = (float)iw; sh = (float)ih;
    }
    ui_apply_uv_crop(iw, ih, crop, &sx, &sy, &sw, &sh);
    int max_r = (int)(fminf(dw, dh) * 0.5f);
    if (r > max_r) r = max_r;
    if (r < 2 || dw < 4.0f || dh < 4.0f) {
        vita2d_draw_texture_tint_part_scale(tex, dx, dy, sx, sy, sw, sh, dw / sw, dh / sh, tint);
        return;
    }
    enum { SEG_FINE = 24, SEG_COARSE = 6, MAX_V = 4 * (SEG_FINE + 1) + 2 };
    static bool s_lut_init = false;
    static float s_cos_f[4][SEG_FINE + 1], s_sin_f[4][SEG_FINE + 1];
    static float s_cos_c[4][SEG_COARSE + 1], s_sin_c[4][SEG_COARSE + 1];
    if (!s_lut_init) {
        for (int q = 0; q < 4; q++) {
            for (int k = 0; k <= SEG_FINE; k++) {
                float a = ((float)q + (float)k / (float)SEG_FINE) * 1.5707963f;
                s_cos_f[q][k] = cosf(a);
                s_sin_f[q][k] = sinf(a);
            }
            for (int k = 0; k <= SEG_COARSE; k++) {
                float a = ((float)q + (float)k / (float)SEG_COARSE) * 1.5707963f;
                s_cos_c[q][k] = cosf(a);
                s_sin_c[q][k] = sinf(a);
            }
        }
        s_lut_init = true;
    }
    int seg = coarse ? SEG_COARSE : SEG_FINE;
    int vcnt = 4 * (seg + 1) + 2;
    vita2d_texture_vertex *v = (vita2d_texture_vertex *)vita2d_pool_memalign(
        (size_t)vcnt * sizeof(vita2d_texture_vertex), sizeof(vita2d_texture_vertex));
    if (!v) return;
    float fr = (float)r;
    const float ccx[4] = { dx + dw - fr, dx + fr,      dx + fr, dx + dw - fr };
    const float ccy[4] = { dy + dh - fr, dy + dh - fr, dy + fr, dy + fr      };
    int n = 0;
    v[n].x = dx + dw * 0.5f; v[n].y = dy + dh * 0.5f; n++;
    for (int q = 0; q < 4; q++) {
        const float *ct = coarse ? s_cos_c[q] : s_cos_f[q];
        const float *st = coarse ? s_sin_c[q] : s_sin_f[q];
        for (int k = 0; k <= seg; k++) {
            v[n].x = ccx[q] + ct[k] * fr;
            v[n].y = ccy[q] + st[k] * fr;
            n++;
        }
    }
    v[n] = v[1]; n++;
    float inv_dw = 1.0f / dw, inv_dh = 1.0f / dh;
    float inv_iw = 1.0f / (float)iw, inv_ih = 1.0f / (float)ih;
    for (int k = 0; k < n; k++) {
        v[k].z = 0.5f;
        v[k].u = (sx + (v[k].x - dx) * inv_dw * sw) * inv_iw;
        v[k].v = (sy + (v[k].y - dy) * inv_dh * sh) * inv_ih;
    }
    vita2d_draw_array_textured(tex, SCE_GXM_PRIMITIVE_TRIANGLE_FAN, v, n, tint);
}

void ui_draw_cover_rounded_game(const GameEntry *g, const vita2d_texture *tex, float x, float y, float w, float h,
                                int shape, int r, bool coarse, int crop_kind, unsigned int tint) {
    if (!g) {
        ui_draw_cover_rounded_ex(tex, x, y, w, h, shape, r, coarse, NULL, tint);
        return;
    }
    if (crop_kind < 0) crop_kind = (shape == 2) ? ART_CROP_SQUARE : ART_CROP_PORTRAIT;
    CartLabelCrop crop;
    bool has = config_art_crop_get(g, crop_kind, &crop);
    ui_draw_cover_rounded_ex(tex, x, y, w, h, shape, r, coarse, has ? &crop : NULL, tint);
}
void ui_draw_logo_cropped(const GameEntry *g, const vita2d_texture *tex, float x, float y, float w, float h, unsigned int tint) {
    if (!g) {
        ui_draw_cropped_tex(tex, x, y, w, h, NULL, tint);
        return;
    }
    CartLabelCrop crop;
    bool has = config_art_crop_get(g, ART_CROP_LOGO, &crop);
    ui_draw_cropped_tex(tex, x, y, w, h, has ? &crop : NULL, tint);
}
void ui_draw_skeleton_cover(float x, float y, float w, float h, int cr, float alpha) {
    if (w <= 2.0f || h <= 2.0f || alpha <= 0.01f) return;
    unsigned int fill_col, rim_col;
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        CartThemePalette cp;
        ui_cart_palette(&cp);
        if (!cp.is_dark) {
            fill_col = ui_alpha_mul(cp.surface_alt, alpha);
            rim_col  = ui_alpha_mul(cp.surface_border, alpha);
        } else {
            fill_col = gfx_rgba(255, 255, 255, (uint8_t)(22.0f * alpha));
            rim_col  = gfx_rgba(255, 255, 255, (uint8_t)(52.0f * alpha));
        }
    } else {
        fill_col = gfx_rgba(255, 255, 255, (uint8_t)(22.0f * alpha));
        rim_col  = gfx_rgba(255, 255, 255, (uint8_t)(52.0f * alpha));
    }
    if (cr > 1) {
        ui_ps5_round_rect(x, y, x + w, y + h, cr, fill_col);
        ui_mf_outline(x, y, w, h, cr, rim_col, 1, 0);
    } else {
        gfx_fill_rect(x, y, w, h, fill_col);
        gfx_draw_rect_outline(x, y, w, h, 1.0f, rim_col);
    }
}
void ui_draw_cover_shine(float x, float y, float w, float h, int cr, float alpha) {
    if (w <= 4.0f || h <= 4.0f || alpha <= 0.02f) return;
    int max_r = (int)(fminf(w, h) * 0.5f);
    if (cr > max_r) cr = max_r;
    if (cr < 0) cr = 0;
    static int s_shine_sel = -999, s_shine_cat = -999, s_shine_st = -999;
    static uint64_t s_shine_t0 = 0;
    uint64_t now = sys_get_time_ms();
    if (s_shine_sel != g_app.selected_index || s_shine_cat != g_app.current_category || s_shine_st != g_app.cfg.ps5ViewStyle) {
        s_shine_sel = g_app.selected_index;
        s_shine_cat = g_app.current_category;
        s_shine_st  = g_app.cfg.ps5ViewStyle;
        s_shine_t0  = now;
    }
    uint64_t dt = now - s_shine_t0;
    if (dt >= 650ULL) return;
    float p = (float)dt / 650.0f;
    p = p * p * (3.0f - 2.0f * p);
    float sweep_pos = -0.25f + p * 1.50f;
    enum { G = 10 };
    float fr = (float)cr;
    float inv_w = 1.0f / w, inv_h = 1.0f / h;
    for (int gy = 0; gy < G; gy++) {
        int sv_cnt = (G + 1) * 2;
        vita2d_color_vertex *sv = (vita2d_color_vertex *)vita2d_pool_memalign(
            (size_t)sv_cnt * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
        if (!sv) return;
        float v0 = (float)gy / (float)G;
        float v1 = (float)(gy + 1) / (float)G;
        for (int gx = 0; gx <= G; gx++) {
            float u = (float)gx / (float)G;
            for (int row = 0; row < 2; row++) {
                float px = x + u * w;
                float py = y + ((row == 0) ? v0 : v1) * h;
                if (fr >= 2.0f) {
                    float cx = (px < x + fr) ? (x + fr) : ((px > x + w - fr) ? (x + w - fr) : px);
                    float cy = (py < y + fr) ? (y + fr) : ((py > y + h - fr) ? (y + h - fr) : py);
                    float dx = px - cx, dy = py - cy;
                    float dist2 = dx * dx + dy * dy;
                    if (dist2 > fr * fr && dist2 > 0.0001f) {
                        float sc = fr / sqrtf(dist2);
                        px = cx + dx * sc;
                        py = cy + dy * sc;
                    }
                }
                float d = ((px - x) * inv_w) * 0.68f + ((py - y) * inv_h) * 0.32f;
                float band = fmaxf(0.0f, 1.0f - fabsf(d - sweep_pos) * 5.2f);
                band = band * band * (3.0f - 2.0f * band);
                int a = (int)(band * 86.0f * alpha + 0.5f);
                if (a > 96) a = 96;
                if (a < 0) a = 0;
                int idx = gx * 2 + row;
                sv[idx].x = px;
                sv[idx].y = py;
                sv[idx].z = 0.5f;
                sv[idx].color = gfx_rgba(255, 255, 255, (uint8_t)a);
            }
        }
        vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, sv, sv_cnt);
    }
}
void ui_compat_draw(float x, float y, float size, int status, unsigned int color) {
    ui_ensure_compat_assets();
    if (status < 0 || status > 3) status = 0;
    vita2d_texture *img = g_ui_assets.compat[status];
    if (!img) return;
    float iw = (float)vita2d_texture_get_width(img);
    float ih = (float)vita2d_texture_get_height(img);
    if (iw > 0.0f && ih > 0.0f) {
        vita2d_draw_texture_tint_scale(img, x, y, size / iw, size / ih, color);
    }
}
const char *ui_compat_label(int status) {
    switch (status) {
        case 1:  return "Verified";
        case 2:  return "Playable";
        case 3:  return "Unsupported";
        default: return "Unknown";
    }
}
void ui_draw_compat_pill(float ix, float iy, float dw, float dh, const GameEntry *g, uint8_t alpha) {
    if (!g) return;
    int v = g->compat_status;
    if (v < 0 || v > 3) v = 0;
    bool fav = g->is_favourite && (g_ui_assets.fav_small != NULL);
    float h = 28.0f, b = 20.0f;
    float hwid = 23.0f;
    if (fav && g_ui_assets.fav_small) {
        float iw0 = (float)vita2d_texture_get_width(g_ui_assets.fav_small);
        float ih0 = (float)vita2d_texture_get_height(g_ui_assets.fav_small);
        if (iw0 > 0 && ih0 > 0) hwid = floorf(iw0 * b / ih0 + 0.5f);
    }
    float w = fav ? (5.0f + hwid + 5.0f + b + 5.0f) : h;
    float x2 = ix + dw - 6.0f, y2 = iy + dh - 6.0f;
    float x1 = x2 - w, y1 = y2 - h;
    uint8_t bga = (uint8_t)(170 * (int)alpha / 255);
    ui_ps5_round_rect(x1, y1, x2, y2, (int)(h * 0.5f), gfx_rgba(95, 95, 95, bga));
    float bx = fav ? (x2 - 5.0f - b) : (x2 - (h - b) * 0.5f - b);
    float by = y1 + (h - b) * 0.5f;
    unsigned int col = gfx_rgba(255, 255, 255, alpha);
    ui_compat_draw(floorf(bx + 0.5f), floorf(by + 0.5f), b, v, col);
    if (fav && g_ui_assets.fav_small) {
        float hw = (float)vita2d_texture_get_width(g_ui_assets.fav_small);
        float hh = (float)vita2d_texture_get_height(g_ui_assets.fav_small);
        if (hw > 0 && hh > 0) {
            float sc = b / hh;
            vita2d_draw_texture_tint_scale(g_ui_assets.fav_small, x1 + 5.0f,
                                           floorf(y1 + (h - hh * sc) * 0.5f + 0.5f), sc, sc, col);
        }
    }
}
void ui_draw_fav_pill(float ix, float iy, float dw, float dh, const GameEntry *g, uint8_t alpha, const char *corner) {
    if (!g || !g->is_favourite || !g_ui_assets.fav_small) return;
    float hw = (float)vita2d_texture_get_width(g_ui_assets.fav_small);
    float hh = (float)vita2d_texture_get_height(g_ui_assets.fav_small);
    if (hw <= 0 || hh <= 0) return;
    float h = 28.0f, b = 20.0f;
    float sc = b / hh;
    float hwid = floorf(hw * sc + 0.5f);
    float w = 5.0f + hwid + 5.0f;
    float x1, y1;
    if (corner && strcmp(corner, "tl") == 0) {
        x1 = ix + 6.0f; y1 = iy + 6.0f;
    } else if (corner && strcmp(corner, "tr") == 0) {
        x1 = ix + dw - 6.0f - w; y1 = iy + 6.0f;
    } else {
        x1 = ix + dw - 6.0f - w; y1 = iy + dh - 6.0f - h;
    }
    uint8_t bga = (uint8_t)(170 * (int)alpha / 255);
    ui_ps5_round_rect(x1, y1, x1 + w, y1 + h, (int)(h * 0.5f), gfx_rgba(95, 95, 95, bga));
    vita2d_draw_texture_tint_scale(g_ui_assets.fav_small, x1 + 5.0f,
                                   floorf(y1 + (h - hh * sc) * 0.5f + 0.5f), sc, sc,
                                   gfx_rgba(255, 255, 255, alpha));
}
vita2d_texture *ui_nsw_sys_icon(int cat) {
    if (cat < 0 || cat >= 50) return NULL;
    if (!s_nsw_sys_tried[cat]) {
        s_nsw_sys_tried[cat] = true;
        char fn[64];
        snprintf(fn, sizeof(fn), "nsw-sys-%d.png", cat);
        s_nsw_sys_tex[cat] = load_data_tex(fn);
    }
    return s_nsw_sys_tex[cat];
}
vita2d_texture *ui_compat_sys_icon(int app_type) {
    int cat = apptype_to_showcat(app_type);
    return ui_nsw_sys_icon(cat);
}
void ui_format_time(char *out, int max_len) {
    int y, m, d, hh, mm, ss;
    sys_get_datetime(&y, &m, &d, &hh, &mm, &ss);
    if (g_app.cfg.setTime == 1) {
        const char *ampm = (hh >= 12) ? "PM" : "AM";
        int h12 = hh % 12;
        if (h12 == 0) h12 = 12;
        snprintf(out, (size_t)max_len, "%d:%02d %s", h12, mm, ampm);
    } else {
        snprintf(out, (size_t)max_len, "%02d:%02d", hh, mm);
    }
}
void ui_draw_dk_top_status(float dy) {
    float dk_user_x = 914.0f;
    if (g_ui_assets.user) {
        gfx_fill_rect(dk_user_x - 1, 34 + dy, 24, 24, gfx_rgba(95, 110, 130, 190));
        gfx_draw_image(g_ui_assets.user, dk_user_x, 35 + dy);
    }
    int y, m, d, hh, mm, ss;
    sys_get_datetime(&y, &m, &d, &hh, &mm, &ss);
    char tstr[16];
    const char *ampm = NULL;
    if (g_app.cfg.setTime == 0) {
        snprintf(tstr, sizeof(tstr), "%02d:%02d", hh, mm);
    } else {
        ampm = (hh < 12) ? "AM" : "PM";
        int h12 = hh % 12;
        if (h12 == 0) h12 = 12;
        snprintf(tstr, sizeof(tstr), "%d:%02d", h12, mm);
    }
    int tw = gfx_text_width(tstr, 25) + 1;
    int ampm_w = ampm ? (4 + gfx_text_width(ampm, 25) + 1) : 0;
    float time_y = 31.0f + dy;
    float time_x = dk_user_x - 16.0f - (float)tw - (float)ampm_w;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    gfx_draw_text(time_x, time_y, 25, white, tstr);
    gfx_draw_text(time_x + 1, time_y, 25, white, tstr);
    if (ampm) {
        gfx_draw_text(time_x + tw + 4, time_y, 25, white, ampm);
        gfx_draw_text(time_x + tw + 5, time_y, 25, white, ampm);
    }
    float left = time_x;
    if (sys_get_model() != 2 && g_ui_assets.bat_deck) {
        float bx = time_x - 16.0f - 40.0f;
        float by = 36.0f + dy;
        int life = sys_get_battery_percent();
        gfx_draw_image(g_ui_assets.bat_deck, bx, by);
        unsigned int fcol = sys_is_battery_charging() ? gfx_rgba(80, 220, 100, 170) : gfx_rgba(255, 255, 255, 90);
        if (life > 0) {
            gfx_fill_rect(bx + 4, by + 4, 28.0f * (float)life / 100.0f, 10.0f, fcol);
        }
        char bt[8];
        snprintf(bt, sizeof(bt), "%d", life);
        int bw = gfx_text_width(bt, 13);
        float btx = floorf(bx + 18.0f - (float)bw * 0.5f + 0.5f);
        float bty = floorf(by + 9.0f - 0.66f * 13.0f + 0.5f);
        unsigned int black = gfx_rgba(0, 0, 0, 255);
        gfx_draw_text(btx - 1, bty, 13, black, bt);
        gfx_draw_text(btx + 1, bty, 13, black, bt);
        gfx_draw_text(btx, bty - 1, 13, black, bt);
        gfx_draw_text(btx, bty + 1, 13, black, bt);
        gfx_draw_text(btx, bty, 13, white, bt);
        left = bx;
    }
    if (net_is_wifi_enabled() && g_ui_assets.wifi_deck) {
        float wx = left - 14.0f - 20.0f;
        gfx_draw_image(g_ui_assets.wifi_deck, wx, 35.0f + dy);
        left = wx;
    }
    if (g_ui_assets.xish_search) {
        float isz = 18.0f;
        float sx = left - 16.0f - isz;
        float sy = 36.0f + dy;
        gfx_draw_image_scaled(g_ui_assets.xish_search, sx, sy, isz, isz, white);
        if (g_dk_search_focus)
            gfx_draw_rounded_rect_outline(sx - 7, sy - 7, isz + 14, isz + 14, 7, 2.0f, white);
        g_ui.top_search_hit = (UiHitRect){(int)(sx - 8), (int)fmaxf(0, sy - 8), (int)(sx + isz + 8), (int)(sy + isz + 8), 4};
    }
}
void ui_draw_media_icon(float cx, float cy, float size, unsigned int col) {
    float w = size;
    float h = size * 0.78f;
    float r = size * 0.18f;
    float t = fmaxf(1.8f, size * 0.085f);
    gfx_draw_rounded_rect_outline(cx - w * 0.5f, cy - h * 0.5f, w, h, r, t, col);
    float px = cx + size * 0.04f;
    float hs = size * 0.21f;
    float lx = px - size * 0.17f;
    float rx = px + size * 0.20f;
    vita2d_color_vertex *vs = (vita2d_color_vertex *)vita2d_pool_memalign(
        3 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (vs) {
        vs[0] = (vita2d_color_vertex){ lx, cy - hs, 0.5f, col };
        vs[1] = (vita2d_color_vertex){ rx, cy,      0.5f, col };
        vs[2] = (vita2d_color_vertex){ lx, cy + hs, 0.5f, col };
        vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, vs, 3);
    }
}
void ui_draw_ps5_top_status(float he, float hdy) {
    unsigned int hw = ui_fade_color(gfx_rgba(255, 255, 255, 255), he);
    unsigned int hb = ui_fade_color(gfx_rgba(0, 0, 0, 255), he);
    int y, m, d, hh, mm, ss;
    sys_get_datetime(&y, &m, &d, &hh, &mm, &ss);
    char tstr[16];
    const char *ampm = NULL;
    if (g_app.cfg.setTime == 0) {
        snprintf(tstr, sizeof(tstr), "%02d:%02d", hh, mm);
    } else {
        ampm = (hh < 12) ? "AM" : "PM";
        int h12 = hh % 12;
        if (h12 == 0) h12 = 12;
        snprintf(tstr, sizeof(tstr), "%d:%02d", h12, mm);
    }
    int tw = gfx_text_width(tstr, 25) + 1;
    int ampm_w = ampm ? (4 + gfx_text_width(ampm, 25) + 1) : 0;
    float time_x = 916.0f - (float)tw - (float)ampm_w;
    float time_y = 19.0f + hdy;
    gfx_draw_text(time_x, time_y, 25, hw, tstr);
    gfx_draw_text(time_x + 1, time_y, 25, hw, tstr);
    if (ampm) {
        gfx_draw_text(time_x + tw + 4, time_y, 25, hw, ampm);
        gfx_draw_text(time_x + tw + 5, time_y, 25, hw, ampm);
    }
    float left = time_x;
    float cl = 21.0f + hdy + 15.0f;
    if (sys_get_model() != 2 && g_ui_assets.bat_deck) {
        int ih = (int)vita2d_texture_get_height(g_ui_assets.bat_deck);
        if (ih <= 0) ih = 18;
        float bx = left - 24.0f - 40.0f;
        float by = cl - (float)(ih / 2);
        int life = sys_get_battery_percent();
        gfx_draw_image_tint(g_ui_assets.bat_deck, bx, by, hw);
        unsigned int fcol = sys_is_battery_charging() ? gfx_rgba(80, 220, 100, 170) : gfx_rgba(255, 255, 255, 90);
        if (life > 0) gfx_fill_rect(bx + 4, by + 4, 28.0f * (float)life / 100.0f, 10.0f, ui_fade_color(fcol, he));
        char bt[8];
        snprintf(bt, sizeof(bt), "%d", life);
        int bw = gfx_text_width(bt, 13);
        float btx = floorf(bx + 18.0f - (float)bw * 0.5f + 0.5f);
        float bty = floorf(by + 9.0f - 0.66f * 13.0f + 0.5f);
        gfx_draw_text(btx - 1, bty, 13, hb, bt);
        gfx_draw_text(btx + 1, bty, 13, hb, bt);
        gfx_draw_text(btx, bty - 1, 13, hb, bt);
        gfx_draw_text(btx, bty + 1, 13, hb, bt);
        gfx_draw_text(btx, bty, 13, hw, bt);
        left = bx;
    }
    if (net_is_wifi_enabled() && g_ui_assets.wifi_deck) {
        int ih = (int)vita2d_texture_get_height(g_ui_assets.wifi_deck);
        if (ih <= 0) ih = 20;
        float wx = left - 16.0f - 20.0f;
        gfx_draw_image_tint(g_ui_assets.wifi_deck, wx, cl - (float)(ih / 2), hw);
        left = wx;
    }
    if (g_ui_assets.user) {
        int ih = (int)vita2d_texture_get_height(g_ui_assets.user);
        if (ih <= 0) ih = 22;
        float ax = left - 28.0f - 22.0f;
        gfx_draw_image_tint(g_ui_assets.user, ax, cl - (float)(ih / 2), hw);
        left = ax;
    }
    unsigned int pill_c = ui_fade_color(gfx_rgba(255, 255, 255, 55), he);
    float isz = 28.0f;
    float gx = left - 24.0f - isz;
    if (g_ui.top == 6) {
        ui_ps5_round_rect(gx - 9, 21 + hdy - 2, gx + isz + 9, 21 + hdy + 31, 16, pill_c);
    }
    if (g_ui_assets.xish_gear) {
        gfx_draw_image_scaled(g_ui_assets.xish_gear, gx, cl - isz * 0.5f, isz, isz, hw);
    }
    g_ui.top_gear_hit = (UiHitRect){(int)(gx - 12), 8, (int)(gx + isz + 12), 56, 6};
    left = gx;
    float sx = left - 24.0f - isz;
    if (g_ui.top == 5) {
        ui_ps5_round_rect(sx - 9, 21 + hdy - 2, sx + isz + 9, 21 + hdy + 31, 16, pill_c);
    }
    if (g_ui_assets.xish_search) {
        gfx_draw_image_scaled(g_ui_assets.xish_search, sx, cl - isz * 0.5f, isz, isz, hw);
    }
    g_ui.top_search_hit = (UiHitRect){(int)(sx - 12), 8, (int)(sx + isz + 12), 56, 5};
}
float ui_intro_dt(void) {
    float dt = (float)(g_ui.frame - g_ui.ps5_intro_rev_frame);
    return g_ui.ps5_intro_is_cat ? dt : dt * 0.7f;
}
float ui_ps5_ie(float delay, float dur, bool full) {
    if (!g_ui.ps5_intro_active || (g_app.cfg.ps5ViewStyle != VIEW_PSISH && g_app.cfg.ps5ViewStyle != VIEW_CARTRIDGE)) return 1.0f;
    if (!g_ui.ps5_intro_rev_set) return 0.0f;
    if (g_ui.ps5_intro_is_cat) {
        if (full) return 1.0f;
        delay *= 0.4f;
        dur *= 0.7f;
    }
    float x = (ui_intro_dt() - delay) / dur;
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    float u = 1.0f - x;
    return 1.0f - u * u * u;
}
float ui_ps5_tile_off(float x) {
    static const float curve[28] = {
        1.000f, 0.843f, 0.687f, 0.554f, 0.422f, 0.313f, 0.229f, 0.145f, 0.096f, 0.048f,
        0.012f, -0.012f, -0.036f, -0.048f, -0.048f, -0.048f, -0.048f, -0.048f, -0.048f,
        -0.036f, -0.036f, -0.024f, -0.024f, -0.024f, -0.012f, -0.012f, -0.012f, 0.000f
    };
    if (x <= 0.0f) return 1.0f;
    if (x >= 1.0f) return 0.0f;
    float f = x * 27.0f;
    int i = (int)f;
    if (i >= 27) return 0.0f;
    float fr = f - (float)i;
    return curve[i] + (curve[i + 1] - curve[i]) * fr;
}
float ui_ease_out_cubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}
float ui_ease_in_out_cubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return (t < 0.5f) ? (4.0f * t * t * t) : (1.0f - powf(-2.0f * t + 2.0f, 3.0f) * 0.5f);
}
unsigned int ui_alpha_mul(unsigned int col, float alpha) {
    if (alpha <= 0.0f) return col & 0x00FFFFFFU;
    if (alpha >= 1.0f) return col;
    unsigned int a = (unsigned int)(((col >> 24) & 0xFFU) * alpha);
    return (col & 0x00FFFFFFU) | ((a & 0xFFU) << 24);
}
bool ui_hint_is_pressed(const vita2d_texture *icon) {
    if (!icon) return false;
    bool swap = (g_app.cfg.setSwap_X_O_buttons != 0);
    if (icon == g_ui_assets.btn_x)        return input_held(swap ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS);
    if (icon == g_ui_assets.btn_o)        return input_held(swap ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE);
    if (icon == g_ui_assets.btn_square)   return input_held(SCE_CTRL_SQUARE);
    if (icon == g_ui_assets.btn_triangle) return input_held(SCE_CTRL_TRIANGLE);
    if (icon == g_ui_assets.btn_l)        return input_held(SCE_CTRL_LTRIGGER);
    if (icon == g_ui_assets.btn_r)        return input_held(SCE_CTRL_RTRIGGER);
    return false;
}
float ui_press_scale(bool active) {
    static uint64_t s_pulse_ms = 0;
    if (input_accept_pressed()) s_pulse_ms = sys_get_time_ms();
    if (!active) return 1.0f;
    uint32_t acc_btn = g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS;
    if (input_held(acc_btn)) return 0.97f;
    if (s_pulse_ms > 0 && (sys_get_time_ms() - s_pulse_ms) < 120) return 0.97f;
    return 1.0f;
}
float ui_glide_alpha(float speed) {
    float a = 1.0f - expf(-speed * gfx_frame_dt());
    if (a < 0.08f) a = 0.08f;
    if (a > 0.92f) a = 0.92f;
    return a;
}
void ui_glide_rect_ex(float *sx, float *sy, float *sw, float *sh,
                      float tx, float ty, float tw, float th, float speed) {
    if (*sx < -900.0f || fabsf(tx - *sx) > 650.0f || fabsf(ty - *sy) > 400.0f) {
        *sx = tx; *sy = ty; *sw = tw; *sh = th;
        return;
    }
    float a = ui_glide_alpha(speed);
    float dx = tx - *sx, dy = ty - *sy, dw = tw - *sw, dh = th - *sh;
    *sx = (fabsf(dx) < 0.5f) ? tx : (*sx + dx * a);
    *sy = (fabsf(dy) < 0.5f) ? ty : (*sy + dy * a);
    *sw = (fabsf(dw) < 0.5f) ? tw : (*sw + dw * a);
    *sh = (fabsf(dh) < 0.5f) ? th : (*sh + dh * a);
}
void ui_glide_rect(float *sx, float *sy, float *sw, float *sh, float tx, float ty, float tw, float th) {
    ui_glide_rect_ex(sx, sy, sw, sh, tx, ty, tw, th, 26.0f);
}
void ui_fling_reset(void) {
    memset(&g_ui.fling, 0, sizeof(g_ui.fling));
}
static float wheel_dist(float v0, float k, float mu) {
    return v0 / k - (mu / (k * k)) * logf(1.0f + k * v0 / mu);
}
static void wheel_eval(const UiFlingState *f, float t, float *ox, float *ov) {
    if (t >= f->t_s) {
        *ox = f->x_end;
        *ov = 0.0f;
        return;
    }
    float e = expf(-f->k * t);
    *ox = f->A * (1.0f - e) - f->mk * t;
    float v = (f->v0 + f->mk) * e - f->mk;
    *ov = v < 0.0f ? 0.0f : v;
}
void ui_fling_release(int view, int focus) {
    if (g_ui.touch_mode != 1 || !g_ui.touch_moved || focus != 0) return;
    float vx = g_ui.touch_vx;
    float speed = fabsf(vx);
    if (speed < 7.5f) return;
    int dir = (-vx >= 0.0f) ? 1 : -1;
    float base = g_ui.scroll;
    float lag = (g_ui.target - base) * (float)dir;
    if (lag > 0.9f) lag = 0.9f;
    else if (lag < -0.3f) lag = -0.3f;
    float k = 0.010f;
    float v0 = speed / 110.0f;
    if (v0 > 0.24f) v0 = 0.24f;
    int N = (int)floorf(wheel_dist(v0, k, 0.000625f) - lag + 0.5f);
    int reach = (int)floorf(v0 / k * 0.97f - lag);
    if (N > reach) N = reach;
    if (N > 18) N = 18;
    if (N < 1) N = 1;
    float target = (float)N + lag;
    if (target >= v0 / k * 0.999f) target = v0 / k * 0.999f;
    float lo = 1e-8f, hi = 1.0f;
    for (int it = 0; it < 36; it++) {
        float mid = sqrtf(lo * hi);
        if (wheel_dist(v0, k, mid) > target) lo = mid;
        else hi = mid;
    }
    float mu = sqrtf(lo * hi);
    UiFlingState *f = &g_ui.fling;
    memset(f, 0, sizeof(*f));
    f->active = true;
    f->view = view;
    f->direct = (view == VIEW_PSISH);
    f->base = base;
    f->scroll = base;
    f->k = k;
    f->mu = mu;
    f->v0 = v0;
    f->A = (v0 + mu / k) / k;
    f->mk = mu / k;
    f->t_s = logf(1.0f + k * v0 / mu) / k;
    f->x_end = target;
    f->N = N;
    f->lag = lag;
    f->dir = dir;
    f->interval = 10.0f;
}
void ui_fling_tick(int seq_total) {
    UiFlingState *f = &g_ui.fling;
    if (!f->active) return;
    if (g_app.cfg.ps5ViewStyle != f->view || g_app.show_menu != 0 || g_ui.grid_mode) {
        f->active = false;
        return;
    }
    int focus = 0;
    if (f->view == VIEW_PSISH) focus = g_ui.focus;
    else if (f->view == VIEW_DECKISH || f->view == VIEW_FLIXISH) focus = g_ui.steam_focus;
    else if (f->view == VIEW_XISH) focus = g_ui.xbox_focus;
    else focus = g_ui.nsw_focus;
    if (focus != 0) {
        f->active = false;
        return;
    }
    int total = g_app.active_view_list.count;
    if (total < 2 || seq_total < 2) {
        f->active = false;
        return;
    }
    f->t += 1.0f;
    float x = 0.0f, v = 0.0f;
    wheel_eval(f, f->t, &x, &v);
    if (f->done < f->N && x >= (float)f->done + 0.5f + f->lag - 0.0001f) {
        int np = g_app.selected_index + f->dir;
        if (f->view == VIEW_PSISH || f->view == VIEW_NSWISH) {
            if (np < 0 || np >= total) { f->active = false; return; }
        } else {
            if (np < 0) np += total;
            if (np >= total) np -= total;
        }
        g_app.selected_index = np;
        f->done++;
        audio_play_click();
    }
    f->scroll = f->base + (float)f->dir * x;
    if (f->done >= f->N) {
        f->active = false;
    }
}
static bool is_category_selectable_now(int sc) {
    if (!config_is_category_visible(sc)) return false;
    if (sc == 0) return true;
    GameList *gl = cache_get_raw_category_list(sc);
    return gl && gl->count > 0;
}
void ui_select_category(int showcat) {
    int prev = g_app.current_category;
    g_ui.bg_dir = (showcat >= prev) ? 1 : -1;
    g_app.current_category = showcat;
    g_app.selected_index = 0;
    g_ui.lib = false;
    g_ui.grid_scroll = 0;
    g_ui.dk_scroll_pos = 0.0f;
    g_ui.nsw_carousel_item = 1;
    async_tex_bump_generation();
    cache_rebuild_active_list();
}
void ui_step_category(int dir) {
    if (g_app.current_category == MF_CAT_HIDDEN) {
        ui_hidden_exit_if_active();
        audio_play_click();
        return;
    }
    int total_cats = 50 + g_app.collection_count;
    int cur = g_app.current_category;
    if (cur >= 51) cur = 50 + (cur - 51);
    for (int step = 1; step <= total_cats; step++) {
        int cand_pos = (cur + dir * step) % total_cats;
        if (cand_pos < 0) cand_pos += total_cats;
        int sc = (cand_pos >= 50) ? (51 + (cand_pos - 50)) : cand_pos;
        if (sc == 50) continue;
        if (is_category_selectable_now(sc)) {
            ui_select_category(sc);
            audio_play_deck_tab();
            return;
        }
    }
}
void ui_jump_alpha(int dir) {
    int n = g_app.active_view_list.count;
    if (n <= 1) return;
    int i = g_app.selected_index;
    char cur_c = (char)toupper((unsigned char)g_app.active_view_list.items[i].apptitle[0]);
    for (int s = 1; s < n; s++) {
        int ni = (i + dir * s) % n;
        if (ni < 0) ni += n;
        char c = (char)toupper((unsigned char)g_app.active_view_list.items[ni].apptitle[0]);
        if (c != cur_c) {
            g_app.selected_index = ni;
            audio_play_click();
            return;
        }
    }
}
static int s_pre_search_cat = 0;
bool g_dk_search_focus = false;
bool ui_clear_search(void) {
    if (g_app.current_category != 50 || !g_app.search_query[0]) return false;
    g_app.search_query[0] = '\0';
    g_app.current_category = s_pre_search_cat;
    g_app.selected_index = 0;
    g_ui.focus = g_ui.steam_focus = g_ui.xbox_focus = g_ui.nsw_focus = 0;
    g_ui.xg_strip_focus = false;
    g_ui.grid_scroll = 0;
    g_ui.settle = 0;
    async_tex_bump_generation();
    cache_rebuild_active_list();
    audio_play_click();
    return true;
}
bool ui_open_search(void) {
    char q[128] = "";
    snprintf(q, sizeof(q), "%s", g_app.search_query);
    if (input_ime_run(lang_get(LK_Search), q, q, sizeof(q))) {
        g_ui.lib = false;
        g_ui.focus = 0;
        g_ui.steam_focus = 0;
        g_ui.xbox_focus = 0;
        g_ui.nsw_focus = 0;
        g_ui.xg_strip_focus = false;
        g_ui.grid_scroll = 0;
        g_ui.settle = 0;
        g_app.selected_index = 0;
        async_tex_bump_generation();
        if (!q[0]) {
            g_app.search_query[0] = '\0';
            g_app.current_category = 0;
        } else {
            snprintf(g_app.search_query, sizeof(g_app.search_query), "%s", q);
            gamelist_clear(&g_app.search_results);
            for (int i = 0; i < g_app.all_games.count; i++) {
                gamelist_add(&g_app.search_results, &g_app.all_games.items[i]);
            }
            if (g_app.current_category != 50) s_pre_search_cat = g_app.current_category;
            g_app.current_category = 50;
        }
        cache_rebuild_active_list();
        return true;
    }
    return false;
}
void ui_open_random_game(void) {
    int n = g_app.active_view_list.count;
    if (n <= 0) return;
    int r = (int)(sys_get_time_ms() % (uint64_t)n);
    g_app.selected_index = r;
    audio_play_click();
}
static char s_def_dd_ids[8][32];
static int  s_def_dd_cnt = 0;
static const GameEntry *s_pick_apps[MSKIN_DD_MAX_OPTS];
static int s_pick_app_cnt = 0;
static int cmp_pick_app(const void *a, const void *b) {
    const GameEntry *ga = *(const GameEntry *const *)a;
    const GameEntry *gb = *(const GameEntry *const *)b;
    return strcasecmp(ga->apptitle, gb->apptitle);
}
static int build_pick_apps_list(MskinDdOpt *opts, int max_opts) {
    static const int types[4] = { 0, 42, 1, 39 };
    s_pick_app_cnt = 0;
    for (int ti = 0; ti < 4 && s_pick_app_cnt < max_opts; ti++) {
        const GameList *gl = &g_app.by_apptype[types[ti]];
        for (int i = 0; i < gl->count && s_pick_app_cnt < max_opts; i++) {
            const GameEntry *g = &gl->items[i];
            if (!g->name[0]) continue;
            bool dup = false;
            for (int k = 0; k < s_pick_app_cnt; k++) {
                if (strcmp(s_pick_apps[k]->name, g->name) == 0) { dup = true; break; }
            }
            if (!dup) s_pick_apps[s_pick_app_cnt++] = g;
        }
    }
    if (s_pick_app_cnt > 1) {
        qsort(s_pick_apps, (size_t)s_pick_app_cnt, sizeof(s_pick_apps[0]), cmp_pick_app);
    }
    for (int i = 0; i < s_pick_app_cnt; i++) {
        memset(&opts[i], 0, sizeof(MskinDdOpt));
        snprintf(opts[i].label, sizeof(opts[i].label), "%s", s_pick_apps[i]->apptitle);
    }
    return s_pick_app_cnt;
}
static void dd_toggle_pick_default_app(const MskinDdOpt *opts, int count, void *u) {
    int kind_idx = (int)(intptr_t)u;
    char (*dst)[32] = (kind_idx == 0) ? g_app.cfg.def_store
                    : (kind_idx == 1) ? g_app.cfg.def_files : g_app.cfg.def_media;
    int *dst_cnt = (kind_idx == 0) ? &g_app.cfg.def_store_count
                 : (kind_idx == 1) ? &g_app.cfg.def_files_count : &g_app.cfg.def_media_count;
    int n = 0;
    for (int i = 0; i < count && i < s_pick_app_cnt && n < 8; i++) {
        if (opts[i].checked && s_pick_apps[i]) {
            snprintf(dst[n++], 32, "%s", s_pick_apps[i]->name);
        }
    }
    *dst_cnt = n;
    config_save_default_apps();
}
static void dd_close_pick_default_app(int checked_count, void *u) {
    (void)u;
    if (checked_count > 0) {
        mskin_toast_show("Default app(s) set. You can change this in Settings > Default Apps.", 3200);
    }
}
static const char *lookup_app_title_for_dd(const char *id) {
    if (!id || !id[0]) return "";
    static const int types[4] = { 0, 42, 1, 39 };
    for (int ti = 0; ti < 4; ti++) {
        const GameList *gl = &g_app.by_apptype[types[ti]];
        for (int i = 0; i < gl->count; i++) {
            if (strcmp(gl->items[i].name, id) == 0) return gl->items[i].apptitle;
        }
    }
    return id;
}
static void dd_launch_picked_default_app(int sel_1based, void *u) {
    (void)u;
    if (sel_1based >= 1 && sel_1based <= s_def_dd_cnt && s_def_dd_ids[sel_1based - 1][0]) {
        g_ui.store_open = false;
        launcher_launch_default_app(s_def_dd_ids[sel_1based - 1]);
    }
}
bool ui_launch_default_app_at(const char *kind, float ax0, float ay0, float ax1, float ay1, bool right_flyout) {
    char (*ids)[32] = NULL;
    int count = 0;
    if (kind && strcmp(kind, "store") == 0) {
        ids = g_app.cfg.def_store;
        count = g_app.cfg.def_store_count;
    } else if (kind && strcmp(kind, "files") == 0) {
        ids = g_app.cfg.def_files;
        count = g_app.cfg.def_files_count;
    } else if (kind && strcmp(kind, "media") == 0) {
        ids = g_app.cfg.def_media;
        count = g_app.cfg.def_media_count;
    }
    if (!ids || count <= 0) {
        int kind_idx = (kind && strcmp(kind, "files") == 0) ? 1
                     : (kind && strcmp(kind, "media") == 0) ? 2 : 0;
        static MskinDdOpt pick_opts[MSKIN_DD_MAX_OPTS];
        int pcnt = build_pick_apps_list(pick_opts, MSKIN_DD_MAX_OPTS);
        if (pcnt <= 0) {
            mskin_toast_show("No default app is set, and no installed apps were found.", 3000);
            return false;
        }
        mskin_dd_open_at_multi(ax0, ay0, ax1, ay1, right_flyout, pick_opts, pcnt, 1,
                               dd_toggle_pick_default_app, dd_close_pick_default_app, (void *)(intptr_t)kind_idx);
        mskin_dd_set_header("No default app is set - select below:");
        return true;
    }
    if (count == 1) {
        g_ui.store_open = false;
        return launcher_launch_default_app(ids[0]);
    }
    MskinDdOpt opts[8];
    s_def_dd_cnt = 0;
    for (int i = 0; i < count && i < 8; i++) {
        if (!ids[i][0]) continue;
        snprintf(s_def_dd_ids[s_def_dd_cnt], 32, "%s", ids[i]);
        memset(&opts[s_def_dd_cnt], 0, sizeof(MskinDdOpt));
        snprintf(opts[s_def_dd_cnt].label, sizeof(opts[s_def_dd_cnt].label), "%s", lookup_app_title_for_dd(ids[i]));
        s_def_dd_cnt++;
    }
    if (s_def_dd_cnt <= 0) {
        g_ui.store_open = false;
        g_app.show_menu = 31;
        menus_settings_reset(31);
        return false;
    }
    if (s_def_dd_cnt == 1) {
        g_ui.store_open = false;
        return launcher_launch_default_app(s_def_dd_ids[0]);
    }
    mskin_dd_open_at(ax0, ay0, ax1, ay1, right_flyout, opts, s_def_dd_cnt, 1, dd_launch_picked_default_app, NULL);
    return true;
}
bool ui_launch_default_app(const char *kind) {
    UiHitRect r = {420, 40, 540, 80, 0};
    if (kind && strcmp(kind, "store") == 0 && g_ui.top_store_hit.x1 > g_ui.top_store_hit.x0) {
        r = g_ui.top_store_hit;
    } else if (kind && strcmp(kind, "files") == 0 && g_ui.top_files_hit.x1 > g_ui.top_files_hit.x0) {
        r = g_ui.top_files_hit;
    } else if (kind && strcmp(kind, "media") == 0 && g_ui.top_media_hit.x1 > g_ui.top_media_hit.x0) {
        r = g_ui.top_media_hit;
    }
    return ui_launch_default_app_at(kind, (float)r.x0, (float)r.y0, (float)r.x1, (float)r.y1, false);
}
void ui_music_scan_and_start(void) {
    free(s_music_tracks);
    s_music_tracks = NULL;
    s_music_count = 0;
    s_music_idx = 0;
    if (!g_app.cfg.setMusic) {
        audio_stop_bgm();
        return;
    }
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(MF_MUSIC_DIR, &ents);
    if (n > 0) {
        s_music_tracks = malloc((size_t)n * 512);
        for (int i = 0; i < n; i++) {
            if (ents[i].is_dir) continue;
            const char *ext = strrchr(ents[i].name, '.');
            if (ext && (strcasecmp(ext, ".ogg") == 0 || strcasecmp(ext, ".mp3") == 0)) {
                snprintf(s_music_tracks[s_music_count++], 512, "%s/%s", MF_MUSIC_DIR, ents[i].name);
            }
        }
    }
    sys_free_dir_list(ents);
    if (s_music_count > 0) {
        if (g_app.cfg.setMusicShuffle) {
            s_music_idx = (int)(sys_get_time_ms() % (uint64_t)s_music_count);
        }
        audio_play_bgm(s_music_tracks[s_music_idx]);
    }
}
void ui_music_tick(void) {
    if (!g_app.cfg.setMusic) {
        if (audio_is_bgm_playing()) audio_stop_bgm();
        return;
    }
    if (s_music_count > 0 && !audio_is_bgm_playing()) {
        if (g_app.cfg.setMusicShuffle && s_music_count > 1) {
            s_music_idx = (s_music_idx + 1 + (int)(sys_get_time_ms() % (uint64_t)(s_music_count - 1))) % s_music_count;
        } else {
            s_music_idx = (s_music_idx + 1) % s_music_count;
        }
        audio_play_bgm(s_music_tracks[s_music_idx]);
    }
}
static bool game_has_downloaded_cover(const GameEntry *g) {
    if (!g) return false;
    size_t pfx_len = strlen(MF_COVERS_DIR);
    return (strncmp(g->icon_path, MF_COVERS_DIR, pfx_len) == 0 && sys_does_file_exist(g->icon_path));
}
static bool game_has_downloaded_bg_t(const GameEntry *g, const char *title) {
    if (!g || !g->snap_path_local[0]) return false;
    char san[256];
    sanitize_bg_name(title, san, sizeof(san));
    const char *cands[4] = { title, san, g->name_title_search, g->name };
    static const char *exts[2] = { ".png", ".jpg" };
    for (int ci = 0; ci < 4; ci++) {
        if (!cands[ci] || !cands[ci][0]) continue;
        for (int ei = 0; ei < 2; ei++) {
            char probe[512];
            snprintf(probe, sizeof(probe), "%s%s%s", g->snap_path_local, cands[ci], exts[ei]);
            if (sys_does_file_exist(probe)) return true;
        }
    }
    return false;
}
static bool game_has_extra_wallpapers_t(const GameEntry *g, const char *title) {
    if (!g || !g->snap_path_local[0]) return false;
    char san[256];
    sanitize_bg_name((title && title[0]) ? title : g->name, san, sizeof(san));
    if (!san[0]) return false;
    static const char *exts[2] = { ".png", ".jpg" };
    for (int ei = 0; ei < 2; ei++) {
        char probe[512];
        snprintf(probe, sizeof(probe), "%s%s_2%s", g->snap_path_local, san, exts[ei]);
        if (sys_does_file_exist(probe)) return true;
    }
    return false;
}
static bool game_has_extra_wallpapers(const GameEntry *g) {
    if (!g) return false;
    const char *at = cache_art_title(g);
    if (game_has_extra_wallpapers_t(g, at)) return true;
    if (g->apptitle[0] && strcmp(g->apptitle, at) != 0) {
        return game_has_extra_wallpapers_t(g, g->apptitle);
    }
    return false;
}
static bool game_has_downloaded_bg(const GameEntry *g) {
    if (!g) return false;
    const char *at = cache_art_title(g);
    if (game_has_downloaded_bg_t(g, at)) return true;
    if (g->apptitle[0] && strcmp(g->apptitle, at) != 0) {
        return game_has_downloaded_bg_t(g, g->apptitle);
    }
    return false;
}
static void sync_entry_in_list(GameList *gl, const GameEntry *src) {
    if (!gl || !src) return;
    for (int i = 0; i < gl->count; i++) {
        GameEntry *it = &gl->items[i];
        if ((it->app_type == src->app_type && strcmp(it->name, src->name) == 0) ||
            (it->game_path[0] && src->game_path[0] && strcmp(it->game_path, src->game_path) == 0)) {
            if (it->icon_path[0] && strcmp(it->icon_path, src->icon_path) != 0) {
                async_tex_evict_path(it->icon_path);
            }
            if (it->icon2_path[0] && strcmp(it->icon2_path, src->icon2_path) != 0) {
                async_tex_evict_path(it->icon2_path);
            }
            snprintf(it->icon_path, sizeof(it->icon_path), "%s", src->icon_path);
            snprintf(it->icon2_path, sizeof(it->icon2_path), "%s", src->icon2_path);
            snprintf(it->cover_path_local, sizeof(it->cover_path_local), "%s", src->cover_path_local);
            snprintf(it->snap_path_local, sizeof(it->snap_path_local), "%s", src->snap_path_local);
            it->has_cover = src->has_cover;
        }
    }
}
static void sync_game_cover_lists(const GameEntry *src) {
    if (!src) return;
    if (src->app_type >= 0 && src->app_type < 48) {
        sync_entry_in_list(&g_app.by_apptype[src->app_type], src);
    } else {
        for (int t = 0; t < 48; t++) sync_entry_in_list(&g_app.by_apptype[t], src);
    }
    sync_entry_in_list(&g_app.all_games, src);
    sync_entry_in_list(&g_app.active_view_list, src);
    sync_entry_in_list(&g_app.recently_played, src);
    sync_entry_in_list(&g_app.favorites, src);
    for (int c = 0; c < g_app.collection_count; c++) {
        sync_entry_in_list(&g_app.collections[c].games, src);
    }
    g_tab_vis_rev++;
}
static bool themed_choice_confirm_ex(const char *title, const char *msg, const char *opt0, const char *opt1) {
    return ui_themed_confirm(title, msg, opt0, opt1);
}
static volatile bool s_dl_workers_active = false;
bool ui_download_game_extra_wallpapers(GameEntry *g) {
    if (!g) return false;
    if (!g->snap_path_local[0]) scanner_resolve_artwork_paths(g);
    if (!g->snap_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    if (!sgdb_has_api_key()) return false;
    if (sgdb_download_extra_wallpapers(g)) {
        if (!s_dl_workers_active) {
            s_bg_path_resolved = false;
            s_bg_resolved_path[0] = '\0';
            s_bg_id_valid = false;
            art_index_forget(g);
            ui_invalidate_art_caches();
        }
        return true;
    }
    return false;
}
bool ui_download_game_logo(GameEntry *g) {
    if (!g) return false;
    if (!net_is_wifi_enabled()) return false;
    if (!sgdb_has_api_key()) return false;
    bool ok = sgdb_download_logo(g);
    if (!s_dl_workers_active) {
        art_index_forget(g);
        if (ok) ui_invalidate_logo_cache();
    }
    return ok;
}
bool ui_download_game_cart(GameEntry *g) {
    if (!g || g->app_type == 42) return false;
    if (!g->cover_path_local[0]) scanner_resolve_artwork_paths(g);
    if (!g->cover_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    if (sgdb_download_cart_art(g)) {
        if (!s_dl_workers_active) {
            art_index_forget(g);
            ui_invalidate_art_caches();
        }
        return true;
    }
    return false;
}
static bool s_dl_progress_cancelable = false;
static bool s_dl_cancelled = false;
void ui_dl_set_cancelable(bool c) {
    s_dl_progress_cancelable = c;
    if (c) s_dl_cancelled = false;
}
bool ui_dl_was_cancelled(void) { return s_dl_cancelled; }
static struct {
    int base, total, stage, stages;
    float file;
    uint64_t last;
    char name[96];
    const char *what;
} s_dl;
static void dl_draw(size_t got, bool force) {
    if (s_dl_progress_cancelable && !s_dl_cancelled) {
        uint32_t cancel_btn = g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE;
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed() || input_held(cancel_btn)) {
            s_dl_cancelled = true;
            net_request_cancel();
            return;
        }
    }
    uint64_t now = sys_get_time_ms();
    if (!force && now - s_dl.last < 100) return;
    s_dl.last = now;
    float sub = s_dl.stages > 0 ? ((float)s_dl.stage + s_dl.file) / (float)s_dl.stages : s_dl.file;
    if (sub > 1.0f) sub = 1.0f;
    char t[192];
    if (got) snprintf(t, sizeof(t), "%s - %s %u KB", s_dl.name, s_dl.what, (unsigned)(got / 1024));
    else snprintf(t, sizeof(t), "%s - %s", s_dl.name, s_dl.what);
    ui_render_scan_progress(s_dl.base * 1000 + (int)(sub * 1000.0f), s_dl.total * 1000, t);
}
static void dl_on_bytes(size_t got, int64_t total) {
    if (total >= 0 && total < 32 * 1024) return;
    if (total > 0) s_dl.file = (float)got / (float)total;
    dl_draw(got, total > 0 && (int64_t)got >= total);
}
static void dl_on_stage(const char *what, int idx, int count) {
    s_dl.what = what;
    s_dl.stage = idx;
    s_dl.stages = count;
    s_dl.file = 0.0f;
    dl_draw(0, true);
}
static uint64_t s_last_awake_ms = 0;
static void keep_awake_tick(void) {
    uint64_t now = sys_get_time_ms();
    if (now - s_last_awake_ms >= 2000) {
        s_last_awake_ms = now;
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
    }
}
void ui_dl_progress_item_label(int base, int total, const char *name, const char *label) {
    keep_awake_tick();
    s_dl.base = base;
    s_dl.total = total > 0 ? total : 1;
    s_dl.stage = s_dl.stages = 0;
    s_dl.file = 0.0f;
    s_dl.what = (label && label[0]) ? label : "Downloading";
    snprintf(s_dl.name, sizeof(s_dl.name), "%s", name ? name : "");
    net_set_progress_cb(dl_on_bytes);
    sgdb_set_stage_cb(dl_on_stage);
    dl_draw(0, true);
}
void ui_dl_progress_item(int base, int total, const char *name) {
    ui_dl_progress_item_label(base, total, name, "Downloading");
}
void ui_dl_progress_end(void) {
    net_set_progress_cb(NULL);
    sgdb_set_stage_cb(NULL);
}
#define DL_WORKERS 3
typedef struct {
    GameEntry **jobs;
    uint8_t *updated;
    int total;
    int mode;
    int source_mask;
    bool has_key;
    bool redownload;
    bool cart_replace;
    int next_idx;
    int done_cnt;
    int got_cnt;
    volatile bool stop;
    volatile bool err_pending;
    volatile bool err_resolved;
    volatile bool skip_all_404;
    bool err_is_404;
    int err_rl_bit;
    char err_rl_name[32];
    char err_game[128];
    char err_msg[220];
    char cur_name[128];
    SceUID mtx;
} DlBatchCtx;

static int dl_worker_thread(SceSize args, void *argp) {
    (void)args;
    DlBatchCtx *ctx = *(DlBatchCtx **)argp;
    char lprobe[512];
    while (!ctx->stop && !s_dl_cancelled && !net_is_cancelled()) {
        while (ctx->err_pending && !ctx->stop && !s_dl_cancelled && !net_is_cancelled()) {
            sys_sleep_ms(20);
        }
        sceKernelLockMutex(ctx->mtx, 1, NULL);
        if (ctx->next_idx >= ctx->total || ctx->stop) {
            sceKernelUnlockMutex(ctx->mtx, 1);
            break;
        }
        int idx = ctx->next_idx++;
        GameEntry *g = ctx->jobs[idx];
        snprintf(ctx->cur_name, sizeof(ctx->cur_name), "%s", g->apptitle);
        sceKernelUnlockMutex(ctx->mtx, 1);

        bool any = false;
        if (g->app_type != 39 && g->app_type != 42) {
            scanner_resolve_artwork_paths(g);
            if (ctx->mode == 0 || ctx->mode == 1 || ctx->mode == 2 || ctx->mode == 5) {
                int hit = 0;
                char cart_buf[512];
                bool do_cart = (ctx->mode == 0) && (ctx->cart_replace || !ui_game_cart_art_path_buf(g, cart_buf, sizeof(cart_buf)));
                any = sgdb_download_sources_for_game(g, ctx->mode, ctx->source_mask,
                                                     ctx->has_key, ctx->redownload, do_cart, &hit);
                bool rate_lim = net_was_rate_limited();
                if ((!any || rate_lim) && !ctx->stop && !s_dl_cancelled && !net_is_cancelled()) {
                    int hst = net_get_last_http_status();
                    const char *raw_err = net_get_last_error();
                    bool is_404 = (hst == 404);
                    bool should_prompt = rate_lim || (!any && (hst > 0 || (raw_err && raw_err[0])) && !(is_404 && ctx->skip_all_404));
                    if (should_prompt) {
                        char user_err[220];
                        net_format_user_error(user_err, sizeof(user_err));
                        int rl_bit = 0;
                        const char *rl_name = "";
                        if (rate_lim) {
                            const char *lh = net_get_last_host();
                            if (lh && strstr(lh, "github")) { rl_bit = ART_DL_LIBRETRO; rl_name = "Libretro"; }
                            else if (lh && strstr(lh, "steamgriddb")) { rl_bit = ART_DL_SGDB; rl_name = "SteamGridDB"; }
                            else if (lh && strstr(lh, "launchbox")) { rl_bit = ART_DL_LAUNCHBOX; rl_name = "LaunchBox"; }
                        }
                        sceKernelLockMutex(ctx->mtx, 1, NULL);
                        if (!ctx->err_pending && !ctx->stop) {
                            ctx->err_is_404 = is_404;
                            if (rl_bit && (ctx->source_mask & ~rl_bit) != 0) {
                                ctx->err_rl_bit = rl_bit;
                                snprintf(ctx->err_rl_name, sizeof(ctx->err_rl_name), "%s", rl_name);
                            } else {
                                ctx->err_rl_bit = 0;
                                ctx->err_rl_name[0] = '\0';
                            }
                            snprintf(ctx->err_game, sizeof(ctx->err_game), "%s", g->apptitle);
                            snprintf(ctx->err_msg, sizeof(ctx->err_msg), "%s", user_err);
                            ctx->err_resolved = false;
                            ctx->err_pending = true;
                        }
                        sceKernelUnlockMutex(ctx->mtx, 1);
                    }
                }
            } else if (ctx->mode == 3) {
                if ((ctx->redownload || !ui_resolve_game_logo_path(g, lprobe, sizeof(lprobe))) && ui_download_game_logo(g)) any = true;
            } else if (ctx->mode == 6) {
                char cart_buf[512];
                if ((ctx->cart_replace || !ui_game_cart_art_path_buf(g, cart_buf, sizeof(cart_buf))) && ui_download_game_cart(g)) any = true;
            } else {
                if ((ctx->redownload || !game_has_extra_wallpapers(g)) && ui_download_game_extra_wallpapers(g)) any = true;
            }
        }
        sceKernelLockMutex(ctx->mtx, 1, NULL);
        ctx->done_cnt++;
        if (any) {
            ctx->updated[idx] = 1;
            ctx->got_cnt++;
        }
        sceKernelUnlockMutex(ctx->mtx, 1);
    }
    return 0;
}

void ui_download_missing_artwork_for_cats(int mode, const int *cats, int n_cats) {
    bool lost = false;
    if (!net_is_wifi_enabled()) {
        ui_no_connection_popup();
        return;
    }
    int src_mask = g_app.cfg.artSourcesMask ? g_app.cfg.artSourcesMask : ART_DL_DEFAULT;
    if (mode == 0 || mode == 1 || mode == 2 || mode == 5) {
        if (ui_pick_art_sources_popup(&src_mask) < 0) return;
        g_app.cfg.artSourcesMask = src_mask;
        config_save();
    }
    bool has_key = sgdb_has_api_key();
    if (mode != 6 && ((src_mask & ART_DL_SGDB) || mode == 3 || mode == 4) && !has_key) {
        has_key = ui_ensure_sgdb_api_key();
    }
    if ((mode == 3 || mode == 4) && !has_key) {
        ui_themed_alert("API Key Required", lang_get(LK_Download_no_key_note));
        return;
    }
    bool want_all = (n_cats <= 0);
    if (!want_all) {
        for (int i = 0; i < n_cats; i++) {
            if (cats[i] == 0) { want_all = true; break; }
        }
    }
    int cap = 0, total = 0;
    GameEntry **jobs = NULL;
    if (want_all) {
        for (int t = 0; t < 48; t++) cap += g_app.by_apptype[t].count;
        if (cap > 0) jobs = (GameEntry **)malloc((size_t)cap * sizeof(GameEntry *));
        if (jobs) {
            for (int t = 0; t < 48; t++) {
                GameList *lst = &g_app.by_apptype[t];
                for (int i = 0; i < lst->count; i++) jobs[total++] = &lst->items[i];
            }
        }
    } else {
        for (int ci = 0; ci < n_cats; ci++) {
            GameList *cl = cache_get_raw_category_list(cats[ci]);
            if (cl) cap += cl->count;
        }
        if (cap > 0) jobs = (GameEntry **)malloc((size_t)cap * sizeof(GameEntry *));
        if (jobs) {
            for (int ci = 0; ci < n_cats; ci++) {
                GameList *cl = cache_get_raw_category_list(cats[ci]);
                if (!cl) continue;
                for (int i = 0; i < cl->count; i++) {
                    GameEntry *cand = &cl->items[i];
                    bool dup = false;
                    for (int k = 0; k < total; k++) {
                        if (jobs[k]->app_type == cand->app_type && strcmp(jobs[k]->game_path, cand->game_path) == 0) {
                            dup = true; break;
                        }
                    }
                    if (!dup) jobs[total++] = cand;
                }
            }
        }
    }
    if (total <= 0 || !jobs) {
        free(jobs);
        ui_themed_alert("Download Artwork", "No games in selected categories.");
        return;
    }
    uint8_t *updated = (uint8_t *)calloc((size_t)total, 1);
    if (!updated) {
        free(jobs);
        ui_themed_alert("Download Artwork", "Out of memory.");
        return;
    }
    bool some_exist = false;
    char lchk[512];
    for (int i = 0; i < total && !some_exist; i++) {
        GameEntry *g = jobs[i];
        if (g->app_type == 39 || g->app_type == 42) continue;
        scanner_resolve_artwork_paths(g);
        if (mode == 0 || mode == 5) {
            if (game_has_downloaded_cover(g) || game_has_downloaded_bg(g) ||
                ui_resolve_game_logo_path(g, lchk, sizeof(lchk)) ||
                (mode == 0 && ui_game_cart_art_path(g)[0])) some_exist = true;
        } else if (mode == 1) {
            if (game_has_downloaded_cover(g)) some_exist = true;
        } else if (mode == 2) {
            if (game_has_downloaded_bg(g)) some_exist = true;
        } else if (mode == 3) {
            if (ui_resolve_game_logo_path(g, lchk, sizeof(lchk))) some_exist = true;
        } else if (mode == 6) {
            if (ui_game_cart_art_path(g)[0]) some_exist = true;
        } else {
            if (game_has_extra_wallpapers(g)) some_exist = true;
        }
    }
    bool redownload = false;
    if (some_exist) {
        bool skip_existing = themed_choice_confirm_ex(
            "Existing Artwork",
            "Some games already have artwork.\nDo you want to skip them or redownload?",
            "Skip", "Redownload");
        redownload = !skip_existing;
    }
    bool cart_replace = redownload;
    if (!redownload) {
        int kept = 0;
        for (int i = 0; i < total; i++) {
            GameEntry *g = jobs[i];
            if (g->app_type == 39 || g->app_type == 42) continue;
            bool need = false;
            if (mode == 0 || mode == 5) {
                need = (!game_has_downloaded_cover(g) || !g->icon2_path[0] || !ui_get_cached_wide_cover_path(g)[0]) ||
                       !game_has_downloaded_bg(g) ||
                       (has_key && !ui_resolve_game_logo_path(g, lchk, sizeof(lchk))) ||
                       (mode == 0 && !ui_game_cart_art_path(g)[0]);
            } else if (mode == 1) {
                need = (!game_has_downloaded_cover(g) || !g->icon2_path[0] || !ui_get_cached_wide_cover_path(g)[0]);
            } else if (mode == 2) {
                need = !game_has_downloaded_bg(g);
            } else if (mode == 3) {
                need = !ui_resolve_game_logo_path(g, lchk, sizeof(lchk));
            } else if (mode == 6) {
                need = !ui_game_cart_art_path(g)[0];
            } else {
                need = !game_has_extra_wallpapers(g);
            }
            if (need) jobs[kept++] = g;
        }
        total = kept;
        if (total <= 0) {
            free(updated);
            free(jobs);
            ui_themed_alert("Download Artwork", "All selected games already have artwork.");
            return;
        }
    }
    net_clear_last_error();
    net_clear_cancel();
    net_set_progress_cb(NULL);
    sgdb_set_stage_cb(NULL);
    ui_dl_set_cancelable(true);

    DlBatchCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.jobs = jobs;
    ctx.updated = updated;
    ctx.total = total;
    ctx.mode = mode;
    ctx.source_mask = src_mask;
    ctx.has_key = has_key;
    ctx.redownload = redownload;
    ctx.cart_replace = cart_replace;
    ctx.mtx = sceKernelCreateMutex("mf_dl_mtx", 0, 0, NULL);

    int nworkers = (total < DL_WORKERS) ? total : DL_WORKERS;
    SceUID thids[DL_WORKERS];
    s_dl_workers_active = true;
    for (int w = 0; w < nworkers; w++) {
        char tname[32];
        snprintf(tname, sizeof(tname), "mf_dl_w%d", w);
        DlBatchCtx *ptr = &ctx;
        thids[w] = sceKernelCreateThread(tname, dl_worker_thread, 0x10000108, 0x30000, 0, 0, NULL);
        if (thids[w] >= 0) sceKernelStartThread(thids[w], sizeof(ptr), &ptr);
    }

    uint32_t cancel_btn = g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE;
    bool cancelled = false;
    for (;;) {
        if (ctx.err_pending) {
            char eg[128], em[220], rln[32];
            bool is404 = ctx.err_is_404;
            int rl_bit = 0;
            sceKernelLockMutex(ctx.mtx, 1, NULL);
            snprintf(eg, sizeof(eg), "%s", ctx.err_game);
            snprintf(em, sizeof(em), "%s", ctx.err_msg);
            rl_bit = ctx.err_rl_bit;
            snprintf(rln, sizeof(rln), "%s", ctx.err_rl_name);
            sceKernelUnlockMutex(ctx.mtx, 1);
            int choice = ui_dl_error_prompt(eg, em, true, is404, (rl_bit && rln[0]) ? rln : NULL);
            if (choice == 3 && rl_bit) {
                sceKernelLockMutex(ctx.mtx, 1, NULL);
                ctx.source_mask &= ~rl_bit;
                sceKernelUnlockMutex(ctx.mtx, 1);
            } else if (choice == 2) {
                ctx.skip_all_404 = true;
            } else if (choice == 1) {
                cancelled = true;
                ctx.stop = true;
                net_request_cancel();
            }
            ctx.err_rl_bit = 0;
            ctx.err_rl_name[0] = '\0';
            ctx.err_resolved = true;
            ctx.err_pending = false;
            net_clear_last_error();
        }
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (s_dl_cancelled || input_cancel_pressed() || input_held(cancel_btn)) {
            cancelled = true;
            ctx.stop = true;
            net_request_cancel();
        }
        if (!net_is_wifi_enabled()) {
            lost = true;
            cancelled = true;
            ctx.stop = true;
            net_request_cancel();
        }
        int done = 0;
        char cname[128] = "";
        sceKernelLockMutex(ctx.mtx, 1, NULL);
        done = ctx.done_cnt;
        snprintf(cname, sizeof(cname), "%s", ctx.cur_name);
        sceKernelUnlockMutex(ctx.mtx, 1);

        char msg[192];
        snprintf(msg, sizeof(msg), "Downloading (%d/%d) [%dx]: %s", done, total, nworkers, cname);
        ui_render_scan_progress(done, total, msg);
        if (done >= total || ctx.stop) break;
        sys_sleep_ms(16);
    }

    for (int w = 0; w < nworkers; w++) {
        if (thids[w] >= 0) {
            sceKernelWaitThreadEnd(thids[w], NULL, NULL);
            sceKernelDeleteThread(thids[w]);
        }
    }
    s_dl_workers_active = false;
    int got = ctx.got_cnt;
    if (ctx.mtx >= 0) sceKernelDeleteMutex(ctx.mtx);

    for (int i = 0; i < total; i++) {
        if (updated[i]) sync_game_cover_lists(jobs[i]);
    }
    free(updated);
    art_index_forget_batch(jobs, total);
    free(jobs);

    ui_dl_progress_end();
    ui_dl_set_cancelable(false);
    net_clear_cancel();
    s_bg_path_resolved = false;
    s_bg_id_valid = false;
    ui_invalidate_art_caches();
    async_tex_clear_all();
    cache_rebuild_all_and_favorites();
    cache_rebuild_active_list();
    cache_save_all();
    char msg[360];
    const char *what = (mode == 0 || mode == 5) ? (has_key ? "games (all artwork)" : "games (covers & backgrounds)")
                     : ((mode == 1) ? "covers"
                     : ((mode == 2) ? "backgrounds"
                     : ((mode == 3) ? "logos"
                     : ((mode == 6) ? "cartridge art" : "extra wallpapers"))));
    if (cancelled) {
        snprintf(msg, sizeof(msg), "Cancelled. Saved %d %s downloaded so far.", got, what);
    } else if (got == 0 && (net_get_last_http_status() > 0 || net_get_last_error()[0])) {
        char uerr[220];
        net_format_user_error(uerr, sizeof(uerr));
        snprintf(msg, sizeof(msg), "Downloaded 0 %s.\n%s", what, uerr);
    } else {
        snprintf(msg, sizeof(msg), "Updated %d %s.\nGames without an online match keep their app art.",
                 got, what);
    }
    if (lost) ui_no_connection_popup();
    else ui_themed_alert("Download Complete", msg);
}
void ui_download_missing_artwork_for_cat(int mode, int cat) {
    ui_download_missing_artwork_for_cats(mode, &cat, 1);
}
void ui_download_all_missing_artwork(int mode) {
    ui_download_missing_artwork_for_cat(mode, 0);
}
void ui_purge_all_artwork(void) {
    art_index_mark_stale();
    ui_invalidate_logo_cache();
    async_tex_clear_all();
    dxt_cache_clear_all();
    sys_delete_dir_recursive(MF_COVERS_DIR);
    sys_delete_dir_recursive(MF_BACKGROUNDS_DIR);
    sys_delete_dir_recursive(MF_LOGOS_DIR);
    sys_create_dir_recursive(MF_COVERS_DIR);
    sys_create_dir_recursive(MF_BACKGROUNDS_DIR);
    sys_create_dir_recursive(MF_LOGOS_DIR);
    {
        DirEntryInfo *ents = NULL;
        int n = sys_list_dir(MF_CACHE_DIR, &ents);
        for (int i = 0; i < n; i++) {
            if (!ents[i].is_dir && strncmp(ents[i].name, "libretro_", 9) == 0) {
                char p[512];
                snprintf(p, sizeof(p), "%s/%s", MF_CACHE_DIR, ents[i].name);
                sys_delete_file(p);
            }
        }
        sys_free_dir_list(ents);
    }
    g_app.need_rescan = true;
}
static void opt_collect_dir(const char *dir, char (**list)[512], int *cnt, int *cap) {
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(dir, &ents);
    for (int i = 0; i < n; i++) {
        if (ents[i].name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir, ents[i].name);
        if (ents[i].is_dir) {
            opt_collect_dir(full, list, cnt, cap);
            continue;
        }
        const char *ext = strrchr(ents[i].name, '.');
        if (!ext) continue;
        if (strcasecmp(ext, ".png") != 0 && strcasecmp(ext, ".jpg") != 0 && strcasecmp(ext, ".jpeg") != 0) continue;
        if (*cnt >= *cap) {
            int ncap = (*cap == 0) ? 128 : (*cap * 2);
            char (*nl)[512] = (char (*)[512])realloc(*list, (size_t)ncap * sizeof(*nl));
            if (!nl) break;
            *list = nl;
            *cap = ncap;
        }
        snprintf((*list)[(*cnt)++], 512, "%s", full);
    }
    sys_free_dir_list(ents);
}
void ui_build_fast_cache(void) {
    char (*paths)[512] = NULL;
    int count = 0, cap = 0;
    opt_collect_dir(MF_COVERS_DIR, &paths, &count, &cap);
    opt_collect_dir(MF_BACKGROUNDS_DIR, &paths, &count, &cap);
    opt_collect_dir(MF_LOGOS_DIR, &paths, &count, &cap);
    if (count <= 0) {
        free(paths);
        input_msg_alert("No covers, backgrounds, or logos found.");
        return;
    }
    dxt_cache_init();
    int baked = 0, skipped = 0;
    bool cancelled = false;
    uint32_t cancel_btn = g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE;
    ui_dl_set_cancelable(true);
    for (int i = 0; i < count; i++) {
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed() || input_held(cancel_btn)) { cancelled = true; break; }
        if (dxt_cache_has_entry(paths[i])) {
            skipped++;
            if ((i & 15) == 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Checking cache (%d/%d)...", i + 1, count);
                ui_render_scan_progress(i, count, msg);
            }
            continue;
        }
        const char *fn = strrchr(paths[i], '/');
        char msg[192];
        snprintf(msg, sizeof(msg), "Building fast cache (%d/%d): %s", i + 1, count, fn ? (fn + 1) : paths[i]);
        ui_render_scan_progress(i, count, msg);
        uint32_t w = 0, h = 0;
        uint8_t *rgba = async_tex_decode_rgba(paths[i], &w, &h);
        if (rgba) {
            if (dxt_cache_save_from_rgba(paths[i], rgba, w, h)) {
                baked++;
            } else {
                skipped++;
            }
            free(rgba);
        } else {
            skipped++;
        }
    }
    free(paths);
    ui_dl_set_cancelable(false);
    async_tex_clear_all();
    char out[256];
    if (cancelled) {
        snprintf(out, sizeof(out), "Cancelled. Built %d cached texture(s), skipped %d.", baked, skipped);
    } else {
        snprintf(out, sizeof(out), "Fast cache ready.\nBuilt %d texture(s), skipped %d.", baked, skipped);
    }
    input_msg_alert(out);
}
void ui_maybe_prompt_fast_cache(void) {
    const char *marker = MF_CACHE_DIR "/dxt_prompt.done";
    if (sys_does_file_exist(marker)) return;
    if (g_app.all_games.count < 200) return;
    int cached = dxt_cache_count_entries();
    if (cached >= 50) {
        FILE *done = fopen(marker, "wb");
        if (done) fclose(done);
        return;
    }
    sys_create_dir_recursive(MF_CACHE_DIR);
    FILE *mf = fopen(marker, "wb");
    if (mf) {
        fputc('1', mf);
        fclose(mf);
    }
    char prompt[256];
    snprintf(prompt, sizeof(prompt),
             "You have %d games.\nBuild fast texture cache now for smoother scrolling?\n(You can cancel anytime.)",
             g_app.all_games.count);
    if (input_msg_confirm(prompt)) {
        ui_build_fast_cache();
    }
}
static bool s_initial_setup_mode = false;
static void draw_8dot_spinner(float cx, float cy, float ring_r, float dot_r, unsigned int col) {
    static const uint8_t alphas[8] = { 255, 200, 155, 115, 85, 62, 44, 32 };
    float head = (float)(sys_get_time_ms() % 600ULL) / 600.0f * 8.0f;
    for (int dist = 0; dist < 8; dist++) {
        float ang = (head - (float)dist) * (2.0f * (float)M_PI / 8.0f) - (float)M_PI * 0.5f;
        float dx = cx + cosf(ang) * ring_r;
        float dy = cy + sinf(ang) * ring_r;
        gfx_draw_circle(dx, dy, dot_r, ui_alpha_mul(col, (float)alphas[dist] / 255.0f));
    }
}
void ui_set_initial_setup_mode(bool on) {
    s_initial_setup_mode = on;
}
static void draw_default_vita_bg_frame(float dim_alpha);
void ui_run_initial_artwork_setup(void) {
    if (!net_is_wifi_enabled()) {
        for (int i = 0; i < 30 && !net_is_wifi_enabled(); i++) {
            sys_sleep_ms(100);
        }
    }
    if (!net_is_wifi_enabled()) {
        if (rf_is_installed()) {
            if (ui_themed_confirm(lang_get(LK_RetroFlow_Detected),
                                  "Use existing art and import collections,\nfavorites, and renames from RetroFlow?",
                                  "Import & Use", "Skip")) {
                char sum[256];
                g_app.cfg.useRetroFlowArt = 1;
                config_save();
                rf_import_data(sum, sizeof(sum));
                ui_themed_alert(lang_get(LK_RetroFlow_Integration), sum);
            }
        }
        ui_no_connection_popup();
        return;
    }
    if (rf_is_installed()) {
        if (ui_themed_confirm(lang_get(LK_RetroFlow_Detected),
                              "Use existing art and import collections,\nfavorites, and renames from RetroFlow?",
                              "Import & Use", "Skip")) {
            char sum[256];
            g_app.cfg.useRetroFlowArt = 1;
            config_save();
            rf_import_data(sum, sizeof(sum));
            ui_themed_alert(lang_get(LK_RetroFlow_Integration), sum);
        }
    }
    int sel = 0;
    uint64_t open_ms = sys_get_time_ms();
    float gx = -1000.0f, gy = 0.0f, gw = 0.0f, gh = 0.0f;
    while (1) {
        bool has_key = sgdb_has_api_key();
        const char *opts[6];
        int opt_cnt = 0;
        if (!has_key) {
            opts[opt_cnt++] = "Send from Phone (QR Code)";
            opts[opt_cnt++] = lang_get(LK_Scan_with_Camera);
            opts[opt_cnt++] = "Read from .txt file";
            opts[opt_cnt++] = lang_get(LK_Enter_Manually);
            opts[opt_cnt++] = lang_get(LK_Download_without_key);
            opts[opt_cnt++] = lang_get(LK_Skip_for_Now);
        } else {
            opts[opt_cnt++] = lang_get(LK_Download_Artwork_Now);
            opts[opt_cnt++] = lang_get(LK_Skip_for_Now);
        }
        if (sel >= opt_cnt) sel = opt_cnt - 1;
        if (sel < 0) sel = 0;
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) {
            audio_play_click();
            break;
        }
        if (input_repeated(SCE_CTRL_UP)) {
            sel = (sel - 1 + opt_cnt) % opt_cnt;
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_DOWN)) {
            sel = (sel + 1) % opt_cnt;
            audio_play_click();
        } else if (input_accept_pressed()) {
            audio_play_click();
            if (!has_key) {
                if (sel == 0) {
                    if (ui_phone_sgdb_key_popup() && sgdb_has_api_key()) {
                        ui_download_all_missing_artwork(5);
                        break;
                    }
                    continue;
                } else if (sel == 1) {
                    char key[128] = "";
                    if (cam_scan_sgdb_api_key(key, sizeof(key)) && sgdb_has_api_key()) {
                        ui_download_all_missing_artwork(5);
                        break;
                    }
                    continue;
                } else if (sel == 2) {
                    char found[160] = "";
                    if (sgdb_reload_api_key_from_txt(found, sizeof(found)) && sgdb_has_api_key()) {
                        char smsg[240];
                        snprintf(smsg, sizeof(smsg), "Loaded API key from:\n%s", found);
                        ui_themed_alert("SteamGridDB API Key", smsg);
                        ui_download_all_missing_artwork(5);
                        break;
                    } else {
                        ui_themed_alert("SteamGridDB API Key", "No steamgriddb_key.txt found in\nux0:/data/ModernFlow/ or ux0:/");
                    }
                    continue;
                } else if (sel == 3) {
                    char key[128] = "";
                    if (input_ime_run("SteamGridDB API Key", key, key, sizeof(key))) {
                        sgdb_set_api_key(key);
                        if (sgdb_has_api_key()) {
                            ui_download_all_missing_artwork(5);
                            break;
                        }
                    }
                    continue;
                } else if (sel == 4) {
                    ui_download_all_missing_artwork(5);
                    break;
                } else {
                    break;
                }
            } else {
                if (sel == 0) {
                    ui_download_all_missing_artwork(5);
                }
                break;
            }
        }
        UiPopupPalette pal;
        ui_popup_palette(&pal);
        float sc = 1.0f, dy = 0.0f;
        float anim_t = ui_theme_open_anim(open_ms, &sc, &dy);
        gfx_begin_frame();
        draw_default_vita_bg_frame(0.42f);
        bool bar_footer = ui_modal_uses_bottom_bar();
        float foot_h = bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H;
        float avail_h = bar_footer ? 496.0f : SCREEN_H;
        float base_pw = 624.0f;
        float base_ph = UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD + (float)opt_cnt * UI_DIM_CTRL_H + (float)(opt_cnt > 1 ? opt_cnt - 1 : 0) * UI_DIM_GAP_SM + foot_h;
        float pw = base_pw * sc, ph = base_ph * sc;
        float px = (SCREEN_W - pw) * 0.5f;
        float py = (avail_h - ph) * 0.5f + dy;
        ui_theme_draw_modal_panel(px, py, pw, ph, &pal, anim_t);
        ui_theme_draw_modal_header(px, py, pw, "Wi-Fi Connected - Download Artwork?",
                                   has_key ? "SteamGridDB key detected. Download HD covers, backgrounds, and logos now?"
                                           : "Add a SteamGridDB API key for HD art & logos, or download basic covers.",
                                   &pal, anim_t);
        float oy0 = py + (UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD) * sc;
        float rx = px + UI_DIM_PAD_X * sc, rw = pw - UI_DIM_PAD_X * 2.0f * sc, rh = UI_DIM_CTRL_H * sc;
        float pitch = (UI_DIM_CTRL_H + UI_DIM_GAP_SM) * sc;
        for (int i = 0; i < opt_cnt; i++) {
            float ry = oy0 + (float)i * pitch;
            ui_theme_draw_item_bg(rx, ry, rw, rh, false, &pal, anim_t);
        }
        {
            float tgt_y = oy0 + (float)sel * pitch;
            ui_glide_rect_ex(&gx, &gy, &gw, &gh, rx, tgt_y, rw, rh, 24.0f);
            ui_theme_draw_focus_overlay(gx, gy, gw, gh, false, &pal, anim_t);
        }
        unsigned int foc_fg = ui_theme_focus_text_color(&pal);
        for (int i = 0; i < opt_cnt; i++) {
            float ry = oy0 + (float)i * pitch;
            bool is_sel = (i == sel);
            gfx_draw_text_center(SCREEN_W * 0.5f, GFX_TEXT_MID(ry + rh * 0.5f, 17), 17,
                                 ui_alpha_mul(is_sel ? foc_fg : pal.ink_primary, anim_t),
                                 opts[i]);
        }
        vita2d_texture *footer_ics[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
        const char *footer_lbls[2] = { lang_get(LK_Select), lang_get(LK_Skip_for_Now) };
        ui_theme_draw_modal_footer(px, py, pw, ph, footer_ics, footer_lbls, 2, &pal, anim_t);
        gfx_end_frame();
    }
}
static void draw_default_vita_bg_frame(float dim_alpha) {
    if (g_ui_assets.default_bg) {
        gfx_draw_image_scaled(g_ui_assets.default_bg, 0.0f, 0.0f, SCREEN_W, SCREEN_H, 0xFFFFFFFFU);
        if (dim_alpha > 0.01f) {
            gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(6, 10, 22, (uint8_t)(255.0f * dim_alpha)));
        }
    } else {
        ui_draw_background(NULL, dim_alpha);
    }
}
void ui_show_boot_background(void) {
    if (!g_ui_assets.default_bg) g_ui_assets.default_bg = load_data_tex("BG_Default.png");
    gfx_begin_frame();
    if (g_ui_assets.default_bg) {
        gfx_draw_image_scaled(g_ui_assets.default_bg, 0.0f, 0.0f, SCREEN_W, SCREEN_H, 0xFFFFFFFFU);
    } else {
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(14, 19, 32, 255));
    }
    gfx_end_frame();
}
void ui_boot_cover_bg(void) {
    if (g_ui_assets.default_bg) gfx_draw_image_scaled(g_ui_assets.default_bg, 0.0f, 0.0f, SCREEN_W, SCREEN_H, 0xFFFFFFFFU);
    else gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(14, 19, 32, 255));
}
void ui_show_initial_boot_splash(void) {
    s_initial_setup_mode = true;
    for (int f = 0; f < 14; f++) {
    gfx_begin_frame();
    draw_default_vita_bg_frame(0.38f);
    float pw = 600.0f, ph = 190.0f;
    float px = (SCREEN_W - pw) * 0.5f;
    float py = (SCREEN_H - ph) * 0.5f;
    ui_ps5_round_rect(px + 4.0f, py + 6.0f, px + pw + 6.0f, py + ph + 8.0f, 18, gfx_rgba(0, 0, 0, 115));
    ui_ps5_round_rect(px - 1.0f, py - 1.0f, px + pw + 1.0f, py + ph + 1.0f, 17, gfx_rgba(255, 255, 255, 58));
    ui_ps5_round_rect(px, py, px + pw, py + ph, 16, gfx_rgba(14, 19, 32, 232));
    draw_8dot_spinner(SCREEN_W * 0.5f, py + 36.0f, 13.0f, 3.0f, gfx_rgba(255, 255, 255, 255));
    {
        const char *t1 = lang_get(LK_Setting_up);
        const char *t2 = lang_get(LK_Preparing_scan);
        const char *t3 = lang_get(LK_Runs_once_note);
        if (!t1 || !t1[0]) t1 = "Setting up ModernFlow...";
        if (!t2 || !t2[0]) t2 = "Preparing to scan your games. Please wait...";
        if (!t3 || !t3[0]) t3 = "This only runs once on first launch.";
        gfx_draw_text_center(SCREEN_W * 0.5f, py + 62.0f, 23, gfx_rgba(255, 255, 255, 255), t1);
        gfx_draw_text_center(SCREEN_W * 0.5f, py + 94.0f, 16, gfx_rgba(196, 212, 236, 255), t2);
        gfx_fill_rect(px + 32.0f, py + 128.0f, pw - 64.0f, 1.0f, gfx_rgba(255, 255, 255, 24));
        gfx_draw_text_center(SCREEN_W * 0.5f, py + 148.0f, 15, gfx_rgba(164, 184, 214, 255), t3);
    }
    gfx_end_frame();
    sys_sleep_ms(70);
    }
}
unsigned int ui_contrast_fg(unsigned int bg_rgba) {
    unsigned int r = bg_rgba & 0xFFU;
    unsigned int g = (bg_rgba >> 8) & 0xFFU;
    unsigned int b = (bg_rgba >> 16) & 0xFFU;
    unsigned int lum = (r * 2126U + g * 7152U + b * 722U) / 10000U;
    return (lum >= 160U) ? gfx_rgba(16, 18, 24, 255) : gfx_rgba(255, 255, 255, 255);
}
static int ui_item_radius_for_view(int view, float h) {
    if (view == VIEW_XISH)      return 0;
    if (view == VIEW_NSWISH)    return 2;
    if (view == VIEW_DECKISH)   return 4;
    if (view == VIEW_FLIXISH)   return 6;
    if (view == VIEW_CARTRIDGE) return (int)(h * 0.5f);
    return 10;
}
static bool ui_is_keycap_icon(const vita2d_texture *ic, const char **out_txt, float *out_w) {
    if (!ic) return false;
    if (ic == g_ui_assets.btn_start)  { if (out_txt) *out_txt = "START";  if (out_w) *out_w = 46.0f; return true; }
    if (ic == g_ui_assets.btn_select) { if (out_txt) *out_txt = "SELECT"; if (out_w) *out_w = 54.0f; return true; }
    if (ic == g_ui_assets.btn_l)      { if (out_txt) *out_txt = "L";      if (out_w) *out_w = 24.0f; return true; }
    if (ic == g_ui_assets.btn_r)      { if (out_txt) *out_txt = "R";      if (out_w) *out_w = 24.0f; return true; }
    return false;
}
static bool ui_use_native_keycap(const vita2d_texture *ic, unsigned int ink_col) {
    if (!ui_is_keycap_icon(ic, NULL, NULL)) return false;
    unsigned int r = ink_col & 0xFFU;
    unsigned int g = (ink_col >> 8) & 0xFFU;
    unsigned int b = (ink_col >> 16) & 0xFFU;
    unsigned int lum = (r * 2126U + g * 7152U + b * 722U) / 10000U;
    return (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) || (lum < 140U);
}
int ui_concentric_radius(int outer_r, float inset, int min_r) {
    if (outer_r <= 0) return 0;
    int r = outer_r - (int)(inset + 0.5f);
    return (r < min_r) ? min_r : r;
}
bool ui_modal_uses_bottom_bar(void) {
    int view = g_app.cfg.ps5ViewStyle;
    return (view == VIEW_DECKISH || view == VIEW_FLIXISH || view == VIEW_XISH);
}
static float ui_btn_hint_icon_width_for(const vita2d_texture *ic, float h, unsigned int ink_col) {
    if (!ic) return 0.0f;
    float kw = 0.0f;
    if (ui_use_native_keycap(ic, ink_col) && ui_is_keycap_icon(ic, NULL, &kw)) {
        return kw;
    }
    int tw = (int)vita2d_texture_get_width(ic);
    int th = (int)vita2d_texture_get_height(ic);
    float iw = (tw > 0 && th > 0) ? (h * ((float)tw / (float)th)) : h;
    if (iw < h) iw = h;
    if (iw > h * 2.4f) iw = h * 2.4f;
    return iw;
}
float ui_btn_hint_icon_width(const vita2d_texture *ic, float h) {
    return ui_btn_hint_icon_width_for(ic, h, (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? 0U : 0xFFFFFFFFU);
}
void ui_draw_btn_hint_icon(const vita2d_texture *ic, float x, float y, float h,
                           unsigned int ink_col, unsigned int bg_col, float alpha) {
    if (!ic) return;
    const char *ktxt = NULL;
    float kw = 0.0f;
    if (ui_is_keycap_icon(ic, &ktxt, &kw)) {
        if (ui_use_native_keycap(ic, ink_col)) {
            int r = (int)(h * 0.5f);
            ui_ps5_round_rect(x, y, x + kw, y + h, r, ui_alpha_mul(ink_col, alpha));
            int fsz = (kw > 30.0f) ? 11 : 12;
            gfx_draw_text_center(x + kw * 0.5f, GFX_TEXT_MID(y + h * 0.5f, fsz), fsz,
                                 ui_alpha_mul(bg_col, alpha), ktxt);
            return;
        }
        float iw = ui_btn_hint_icon_width(ic, h);
        gfx_draw_image_scaled(ic, x, y, iw, h, ui_alpha_mul(0xFFFFFFFFU, alpha));
        return;
    }
    float iw = ui_btn_hint_icon_width(ic, h);
    gfx_draw_image_scaled(ic, x, y, iw, h, ui_alpha_mul(ink_col, alpha));
}
float ui_theme_open_anim(uint64_t open_ms, float *out_sc, float *out_dy) {
    int view = g_app.cfg.ps5ViewStyle;
    float dur = 140.0f;
    if (view == VIEW_XISH) dur = 110.0f;
    uint64_t now = sys_get_time_ms();
    float p = (now >= open_ms) ? ((float)(now - open_ms) / dur) : 1.0f;
    float t = ui_ease_out_cubic(p);
    float sc = 0.97f + 0.03f * t;
    if (out_sc) *out_sc = sc;
    if (out_dy) *out_dy = 0.0f;
    return t;
}
void ui_theme_draw_modal_panel(float px, float py, float pw, float ph, const UiPopupPalette *p, float alpha) {
    if (!p) return;
    int view = g_app.cfg.ps5ViewStyle;
    if (view == VIEW_XISH) {
        gfx_fill_rect(px, py + 6.0f, pw, ph, ui_alpha_mul(p->shadow, alpha));
        gfx_fill_rect(px - 1.0f, py - 1.0f, pw + 2.0f, ph + 2.0f, ui_alpha_mul(p->border, alpha));
        gfx_fill_rect(px, py, pw, ph, ui_alpha_mul(p->panel, alpha));
    } else {
        int r = p->radius;
        ui_ps5_round_rect(px - 2.0f, py + 5.0f, px + pw + 2.0f, py + ph + 9.0f, r + 2, ui_alpha_mul(p->shadow, alpha));
        ui_ps5_round_rect(px - 1.0f, py - 1.0f, px + pw + 1.0f, py + ph + 1.0f, r + 1, ui_alpha_mul(p->border, alpha));
        ui_ps5_round_rect(px, py, px + pw, py + ph, r, ui_alpha_mul(p->panel, alpha));
    }
}
void ui_theme_draw_modal_header(float px, float py, float pw, const char *title, const char *subtitle,
                                const UiPopupPalette *p, float alpha) {
    if (!p) return;
    int view = g_app.cfg.ps5ViewStyle;
    bool has_sub = (subtitle && subtitle[0]);
    float div_y = py + (has_sub ? UI_DIM_HDR_SUB_H : UI_DIM_HDR_H);
    float title_cy = py + (has_sub ? 24.0f : UI_DIM_HDR_H * 0.5f);
    float sub_cy = py + 52.0f;
    if (view == VIEW_PSISH) {
        if (title && title[0]) {
            gfx_draw_text_center(px + pw * 0.5f, GFX_TEXT_MID(title_cy, 20), 20, ui_alpha_mul(p->ink_primary, alpha), title);
        }
        if (has_sub) {
            gfx_draw_text_center(px + pw * 0.5f, GFX_TEXT_MID(sub_cy, 14), 14, ui_alpha_mul(p->ink_muted, alpha), subtitle);
        }
    } else {
        if (title && title[0]) {
            float max_tw = (view == VIEW_XISH) ? (pw - UI_DIM_PAD_X * 2.0f - 52.0f) : (pw - UI_DIM_PAD_X * 2.0f);
            gfx_draw_text_clipped(px + UI_DIM_PAD_X, GFX_TEXT_MID(title_cy, 20), max_tw, 20, ui_alpha_mul(p->ink_primary, alpha), title);
        }
        if (view == VIEW_XISH) {
            int mw = gfx_text_width("MENU", 12);
            gfx_draw_text(px + pw - UI_DIM_PAD_X - (float)mw, GFX_TEXT_MID(title_cy, 12), 12, ui_alpha_mul(p->accent, alpha), "MENU");
        }
        if (has_sub) {
            gfx_draw_text_clipped(px + UI_DIM_PAD_X, GFX_TEXT_MID(sub_cy, 14), pw - UI_DIM_PAD_X * 2.0f, 14, ui_alpha_mul(p->ink_muted, alpha), subtitle);
        }
    }
    gfx_fill_rect(px + UI_DIM_PAD_X, div_y, pw - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(p->divider, alpha));
}
void ui_theme_draw_item_bg(float x, float y, float w, float h, bool is_action_btn,
                           const UiPopupPalette *p, float alpha) {
    if (!p) return;
    int view = g_app.cfg.ps5ViewStyle;
    int r = ui_item_radius_for_view(view, h);
    unsigned int bd = is_action_btn ? p->accent : p->border;
    if (view == VIEW_CARTRIDGE && !p->is_light && is_action_btn) bd = p->border;
    if (view == VIEW_XISH) {
        if (is_action_btn) {
            gfx_fill_rect(x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, ui_alpha_mul(bd, alpha));
        }
        gfx_fill_rect(x, y, w, h, ui_alpha_mul(p->surface, alpha));
    } else {
        if (is_action_btn) {
            ui_ps5_round_rect(x - 1.0f, y - 1.0f, x + w + 1.0f, y + h + 1.0f, r + 1, ui_alpha_mul(bd, alpha));
        } else {
            ui_ps5_round_rect(x - 1.0f, y - 1.0f, x + w + 1.0f, y + h + 1.0f, r + 1, ui_alpha_mul(p->divider, alpha * 0.70f));
        }
        ui_ps5_round_rect(x, y, x + w, y + h, r, ui_alpha_mul(p->surface, alpha));
    }
}
void ui_theme_draw_focus_overlay(float x, float y, float w, float h, bool is_action_btn,
                                 const UiPopupPalette *p, float alpha) {
    if (!p) return;
    int view = g_app.cfg.ps5ViewStyle;
    int r = ui_item_radius_for_view(view, h);
    if (view == VIEW_PSISH) {
        ui_ps5_round_rect(x - 2.0f, y - 2.0f, x + w + 2.0f, y + h + 2.0f, r + 2, ui_alpha_mul(gfx_rgba(255, 255, 255, 232), alpha));
        ui_ps5_round_rect(x, y, x + w, y + h, r, ui_alpha_mul(gfx_rgba(30, 34, 48, 252), alpha));
    } else if (view == VIEW_DECKISH) {
        ui_ps5_round_rect(x - 1.0f, y - 1.0f, x + w + 1.0f, y + h + 1.0f, r + 1, ui_alpha_mul(gfx_rgba(255, 255, 255, 42), alpha));
        ui_ps5_round_rect(x, y, x + w, y + h, r, ui_alpha_mul(gfx_rgba(78, 84, 94, 255), alpha));
    } else if (view == VIEW_FLIXISH) {
        if (is_action_btn) {
            ui_ps5_round_rect(x - 1.5f, y - 1.5f, x + w + 1.5f, y + h + 1.5f, r + 1, ui_alpha_mul(gfx_rgba(255, 255, 255, 224), alpha));
        }
        ui_ps5_round_rect(x, y, x + w, y + h, r, ui_alpha_mul(gfx_rgba(32, 36, 46, 255), alpha));
        gfx_fill_rect(x, y, 4.0f, h, ui_alpha_mul(p->accent, alpha));
    } else if (view == VIEW_XISH) {
        gfx_fill_rect(x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, ui_alpha_mul(p->sel_border, alpha));
        gfx_fill_rect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, ui_alpha_mul(gfx_rgba(66, 66, 66, 255), alpha));
    } else if (view == VIEW_NSWISH) {
        ui_ps5_round_rect(x - 2.0f, y - 2.0f, x + w + 2.0f, y + h + 2.0f, r + 2, ui_alpha_mul(p->sel_border, alpha));
        ui_ps5_round_rect(x + 1.0f, y + 1.0f, x + w - 1.0f, y + h - 1.0f, r, ui_alpha_mul(gfx_rgba(16, 20, 24, 255), alpha));
        ui_ps5_round_rect(x + 3.0f, y + 3.0f, x + w - 3.0f, y + h - 3.0f, r > 0 ? r - 1 : 0, ui_alpha_mul(gfx_rgba(26, 30, 34, 255), alpha));
    } else {
        ui_ps5_round_rect(x, y, x + w, y + h, r, ui_alpha_mul(p->sel_fill, alpha));
    }
}
unsigned int ui_theme_focus_text_color(const UiPopupPalette *p) {
    if (!p) return gfx_rgba(255, 255, 255, 255);
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) return p->sel_text;
    return gfx_rgba(255, 255, 255, 255);
}
void ui_theme_draw_modal_footer(float px, float py, float pw, float ph,
                                vita2d_texture *const *icons, const char *const *labels,
                                int count, const UiPopupPalette *p, float alpha) {
    if (count <= 0 || !p) return;
    if (count > 6) count = 6;
    int view = g_app.cfg.ps5ViewStyle;
    const int font_sz = 14;
    const float icon_h = 18.0f;
    const float gap_ic = 8.0f;
    const float gap_item = 24.0f;
    float iws[6], lws[6], tot_w = 0.0f;
    for (int i = 0; i < count; i++) {
        iws[i] = (icons && icons[i]) ? ui_btn_hint_icon_width_for(icons[i], icon_h, p->ink_primary) : 0.0f;
        lws[i] = (labels && labels[i]) ? (float)gfx_text_width(labels[i], font_sz) : 0.0f;
        tot_w += (iws[i] > 0.0f ? (iws[i] + gap_ic) : 0.0f) + lws[i];
    }
    tot_w += gap_item * (float)(count - 1);

    if ((view == VIEW_DECKISH || view == VIEW_FLIXISH || view == VIEW_XISH) && (py + ph <= 500.0f)) {
        unsigned int bar_bg = (view == VIEW_DECKISH) ? gfx_rgba(0, 0, 0, 255)
                            : (view == VIEW_FLIXISH) ? gfx_rgba(10, 11, 15, 248)
                            : gfx_rgba(20, 20, 20, 255);
        unsigned int bar_bd = (view == VIEW_XISH) ? gfx_rgba(62, 62, 62, 255) : gfx_rgba(255, 255, 255, 24);
        gfx_fill_rect(0.0f, 496.0f, SCREEN_W, 48.0f, ui_alpha_mul(bar_bg, alpha));
        gfx_fill_rect(0.0f, 496.0f, SCREEN_W, 1.0f, ui_alpha_mul(bar_bd, alpha));
        float cy = 520.0f;
        float x = SCREEN_W - UI_DIM_PAD_X - tot_w;
        for (int i = 0; i < count; i++) {
            if (icons && icons[i]) {
                ui_draw_btn_hint_icon(icons[i], x, cy - icon_h * 0.5f, icon_h, p->ink_primary, bar_bg, alpha);
                x += iws[i] + gap_ic;
            }
            if (labels && labels[i]) {
                gfx_draw_text(x, GFX_TEXT_MID(cy, font_sz), font_sz, ui_alpha_mul(p->ink_primary, alpha), labels[i]);
                x += lws[i];
            }
            x += gap_item;
        }
        return;
    }

    if (view == VIEW_NSWISH) {
        float div_y = py + ph - UI_DIM_FOOT_H + 8.0f;
        gfx_fill_rect(px + UI_DIM_PAD_X, div_y, pw - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(p->divider, alpha));
        float cy = div_y + (UI_DIM_FOOT_H - 8.0f) * 0.5f;
        float x = px + pw - UI_DIM_PAD_X - tot_w;
        for (int i = 0; i < count; i++) {
            if (icons && icons[i]) {
                ui_draw_btn_hint_icon(icons[i], x, cy - icon_h * 0.5f, icon_h, p->ink_primary, p->panel, alpha);
                x += iws[i] + gap_ic;
            }
            if (labels && labels[i]) {
                gfx_draw_text(x, GFX_TEXT_MID(cy, font_sz), font_sz, ui_alpha_mul(p->ink_primary, alpha), labels[i]);
                x += lws[i];
            }
            x += gap_item;
        }
        return;
    }

    float cy = py + ph - UI_DIM_FOOT_H * 0.5f;
    float x = px + (pw - tot_w) * 0.5f;
    for (int i = 0; i < count; i++) {
        if (icons && icons[i]) {
            ui_draw_btn_hint_icon(icons[i], x, cy - icon_h * 0.5f, icon_h, p->ink_primary, p->panel, alpha);
            x += iws[i] + gap_ic;
        }
        if (labels && labels[i]) {
            gfx_draw_text(x, GFX_TEXT_MID(cy, font_sz), font_sz, ui_alpha_mul(p->ink_primary, alpha), labels[i]);
            x += lws[i];
        }
        x += gap_item;
    }
}
void ui_popup_palette(UiPopupPalette *p) {
    memset(p, 0, sizeof(*p));
    int view = g_app.cfg.ps5ViewStyle;
    p->backdrop = gfx_rgba(0, 0, 0, 118);
    p->shadow = gfx_rgba(0, 0, 0, 140);
    p->warn_bg = gfx_rgba(235, 165, 38, 46);
    p->warn_text = gfx_rgba(255, 214, 128, 255);
    p->radius = 16;
    if (view == VIEW_CARTRIDGE) {
        CartThemePalette cp;
        ui_cart_palette(&cp);
        p->is_light = !cp.is_dark;
        p->backdrop = cp.is_dark ? gfx_rgba(0, 0, 0, 118) : gfx_rgba(24, 24, 34, 72);
        p->shadow = cp.is_dark ? gfx_rgba(0, 0, 0, 145) : gfx_rgba(24, 24, 34, 52);
        p->border = cp.surface_border;
        p->panel = cp.surface_bg;
        p->surface = cp.surface_alt;
        p->divider = cp.surface_border;
        p->ink_primary = cp.ink_primary;
        p->ink_muted = cp.ink_muted;
        p->sel_border = cp.pill_bg;
        p->sel_fill = cp.pill_bg;
        p->sel_text = cp.pill_text;
        p->accent = cp.pill_bg;
        p->warn_bg = cp.is_dark ? gfx_rgba(235, 165, 38, 52) : gfx_rgba(218, 132, 18, 36);
        p->warn_text = cp.is_dark ? gfx_rgba(255, 214, 128, 255) : gfx_rgba(148, 82, 6, 255);
        p->radius = 22;
    } else if (view == VIEW_NSWISH) {
        bool lt = ui_nsw_is_light();
        p->is_light = lt;
        p->panel = lt ? gfx_rgba(238, 238, 238, 250) : gfx_rgba(45, 45, 45, 250);
        p->surface = lt ? gfx_rgba(218, 218, 218, 255) : gfx_rgba(56, 56, 56, 255);
        p->border = lt ? gfx_rgba(160, 160, 160, 255) : gfx_rgba(92, 92, 92, 255);
        p->divider = lt ? gfx_rgba(170, 170, 170, 255) : gfx_rgba(122, 122, 122, 255);
        p->ink_primary = lt ? gfx_rgba(36, 36, 36, 255) : gfx_rgba(255, 255, 255, 255);
        p->ink_muted = lt ? gfx_rgba(92, 92, 92, 255) : gfx_rgba(196, 196, 196, 255);
        p->sel_border = ui_nsw_hl(255);
        p->sel_fill = ui_nsw_accent(255);
        p->sel_text = ui_contrast_fg(p->sel_fill);
        p->accent = ui_nsw_accent(255);
        p->warn_bg = lt ? gfx_rgba(218, 132, 18, 34) : gfx_rgba(235, 165, 38, 48);
        p->warn_text = lt ? gfx_rgba(140, 78, 0, 255) : gfx_rgba(255, 214, 128, 255);
        p->radius = 4;
    } else if (view == VIEW_FLIXISH) {
        p->panel = gfx_rgba(16, 18, 24, 250);
        p->surface = gfx_rgba(24, 27, 36, 255);
        p->border = gfx_rgba(42, 47, 61, 255);
        p->divider = gfx_rgba(255, 255, 255, 26);
        p->ink_primary = gfx_rgba(248, 249, 252, 255);
        p->ink_muted = gfx_rgba(164, 174, 192, 255);
        p->sel_border = ui_steam_accent(255);
        p->sel_fill = ui_steam_accent(255);
        p->sel_text = ui_contrast_fg(p->sel_fill);
        p->accent = ui_steam_accent(255);
        p->radius = 12;
    } else if (view == VIEW_DECKISH) {
        p->panel = gfx_rgba(27, 30, 36, 250);
        p->surface = gfx_rgba(38, 43, 52, 255);
        p->border = gfx_rgba(56, 60, 67, 255);
        p->divider = gfx_rgba(255, 255, 255, 28);
        p->ink_primary = gfx_rgba(240, 244, 250, 255);
        p->ink_muted = gfx_rgba(164, 176, 194, 255);
        p->sel_border = ui_steam_accent(255);
        p->sel_fill = gfx_rgba(78, 84, 94, 255);
        p->sel_text = gfx_rgba(255, 255, 255, 255);
        p->accent = ui_steam_accent(255);
        p->radius = 8;
    } else if (view == VIEW_XISH) {
        p->panel = gfx_rgba(30, 30, 30, 252);
        p->surface = gfx_rgba(46, 46, 46, 255);
        p->border = gfx_rgba(72, 72, 72, 255);
        p->divider = gfx_rgba(64, 64, 64, 255);
        p->ink_primary = gfx_rgba(255, 255, 255, 255);
        p->ink_muted = gfx_rgba(184, 188, 196, 255);
        p->sel_border = ui_xbox_hl(255);
        p->sel_fill = gfx_rgba(66, 66, 66, 255);
        p->sel_text = gfx_rgba(255, 255, 255, 255);
        p->accent = ui_xbox_hl(255);
        p->radius = 0;
    } else {
        p->panel = gfx_rgba(18, 22, 34, 232);
        p->surface = gfx_rgba(34, 38, 52, 255);
        p->border = gfx_rgba(255, 255, 255, 68);
        p->divider = gfx_rgba(255, 255, 255, 34);
        p->ink_primary = gfx_rgba(246, 248, 255, 255);
        p->ink_muted = gfx_rgba(174, 184, 204, 255);
        p->sel_border = ui_ps5_hl(255);
        p->sel_fill = ui_panel_color(255);
        p->sel_text = gfx_rgba(255, 255, 255, 255);
        p->accent = ui_theme_color(255);
        p->radius = 16;
    }
}
void ui_draw_pill_hint_bar(float cx, float pill_y, float pill_h,
                           vita2d_texture *const *icons, const char *const *labels,
                           int count, const UiPopupPalette *p, float alpha) {
    if (count <= 0 || !p) return;
    const int font_sz = 15;
    const float icon_sz = 17.0f;
    const float gap_ic = 6.0f;
    const float pad_x = 12.0f;
    const float gap_pill = 12.0f;
    float widths[6];
    float icon_ws[6];
    float total_w = 0.0f;
    if (count > 6) count = 6;
    for (int i = 0; i < count; i++) {
        float iw_px = (icons && icons[i]) ? ui_btn_hint_icon_width_for(icons[i], icon_sz, p->ink_primary) : 0.0f;
        icon_ws[i] = iw_px;
        float lw = (labels && labels[i]) ? (float)gfx_text_width(labels[i], font_sz) : 0.0f;
        float iw = (iw_px > 0.0f) ? (iw_px + gap_ic) : 0.0f;
        widths[i] = pad_x * 2.0f + iw + lw;
        total_w += widths[i];
    }
    total_w += gap_pill * (float)(count - 1);
    float x = cx - total_w * 0.5f;
    int r = (g_app.cfg.ps5ViewStyle == VIEW_XISH) ? 0 : (int)(pill_h * 0.5f);
    for (int i = 0; i < count; i++) {
        float w = widths[i];
        ui_ps5_round_rect(x, pill_y, x + w, pill_y + pill_h, r, ui_alpha_mul(p->surface, alpha));
        float ix = x + pad_x;
        float cy = pill_y + pill_h * 0.5f;
        if (icons && icons[i]) {
            ui_draw_btn_hint_icon(icons[i], ix, cy - icon_sz * 0.5f, icon_sz, p->ink_primary, p->surface, alpha);
            ix += icon_ws[i] + gap_ic;
        }
        if (labels && labels[i]) {
            gfx_draw_text(ix, GFX_TEXT_MID(cy, font_sz), font_sz, ui_alpha_mul(p->ink_primary, alpha), labels[i]);
        }
        x += w + gap_pill;
    }
}
static int ui_themed_popup_ex(const char *title, const char *msg,
                              const char *const *opts, int opt_count, int *sel_io,
                              uint32_t auto_ms) {
    int sel = sel_io ? *sel_io : 0;
    if (sel < 0 || sel >= opt_count) sel = 0;
    int lines = 1;
    for (const char *p = msg ? msg : ""; *p; p++) {
        if (*p == '\n') lines++;
    }
    uint64_t open_ms = sys_get_time_ms();
    bool auto_active = (auto_ms > 0 && opt_count > 0);
    bool closing = false;
    uint64_t close_ms = 0;
    int result = -1;
    float gx = -1000.0f, gy = 0.0f, gw = 0.0f, gh = 0.0f;
    UiPopupPalette pal;
    ui_popup_palette(&pal);
    while (1) {
        uint64_t now = sys_get_time_ms();
        uint64_t elapsed = (now >= open_ms) ? (now - open_ms) : 0;
        uint32_t rem_ms = (auto_active && elapsed < auto_ms) ? (uint32_t)(auto_ms - elapsed) : 0;
        float anim_t = 1.0f;
        float sc = 1.0f, dy = 0.0f;
        if (closing) {
            float p = (float)(now - close_ms) / 110.0f;
            if (p >= 1.0f) {
                if (sel_io) *sel_io = sel;
                return result;
            }
            anim_t = 1.0f - ui_ease_in_out_cubic(p);
            sc = 0.96f + 0.04f * anim_t;
        } else {
            anim_t = ui_theme_open_anim(open_ms, &sc, &dy);
        }
        if (!closing) {
            input_update(g_app.cfg.setSwap_X_O_buttons != 0);
            if (input_cancel_pressed()) {
                audio_play_click();
                closing = true;
                close_ms = now;
                result = -1;
            } else if (opt_count > 1 && (input_repeated(SCE_CTRL_UP) || input_repeated(SCE_CTRL_LEFT))) {
                sel = (sel + opt_count - 1) % opt_count;
                auto_active = false;
                audio_play_click();
            } else if (opt_count > 1 && (input_repeated(SCE_CTRL_DOWN) || input_repeated(SCE_CTRL_RIGHT))) {
                sel = (sel + 1) % opt_count;
                auto_active = false;
                audio_play_click();
            } else if (input_accept_pressed()) {
                audio_play_click();
                closing = true;
                close_ms = now;
                result = sel;
            } else if (auto_active && rem_ms == 0) {
                closing = true;
                close_ms = now;
                result = 0;
            }
        }
        bool bar_footer = ui_modal_uses_bottom_bar();
        float pw = 560.0f * sc;
        float foot_h = bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H;
        float msg_h = (float)lines * 24.0f;
        float opts_h = (float)opt_count * UI_DIM_CTRL_H + (float)(opt_count > 0 ? opt_count - 1 : 0) * UI_DIM_GAP_SM;
        float base_ph = UI_DIM_HDR_H + UI_DIM_GAP_MD + msg_h + UI_DIM_GAP_MD + opts_h + foot_h;
        float ph = base_ph * sc;
        float px = (SCREEN_W - pw) * 0.5f;
        float avail_h = bar_footer ? 496.0f : SCREEN_H;
        float py = (avail_h - ph) * 0.5f + dy;
        gfx_begin_frame();
        ui_draw_background(NULL, 0.62f);
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, ui_alpha_mul(pal.backdrop, anim_t));
        ui_theme_draw_modal_panel(px, py, pw, ph, &pal, anim_t);
        ui_theme_draw_modal_header(px, py, pw, title ? title : "", NULL, &pal, anim_t);
        {
            const char *p = msg ? msg : "";
            for (int i = 0; i < lines; i++) {
                char line[192];
                size_t n = 0;
                while (*p && *p != '\n' && n + 1 < sizeof(line)) line[n++] = *p++;
                line[n] = '\0';
                if (*p == '\n') p++;
                gfx_draw_text_center(SCREEN_W * 0.5f,
                                     GFX_TEXT_MID(py + (UI_DIM_HDR_H + UI_DIM_GAP_MD + 12.0f + (float)i * 24.0f) * sc, 15), 15,
                                     ui_alpha_mul(pal.ink_muted, anim_t), line);
            }
        }
        float oy0 = py + (UI_DIM_HDR_H + UI_DIM_GAP_MD + msg_h + UI_DIM_GAP_MD) * sc;
        float bw = pw - UI_DIM_PAD_X * 2.0f * sc;
        float bh = UI_DIM_CTRL_H * sc;
        float pitch = (UI_DIM_CTRL_H + UI_DIM_GAP_SM) * sc;
        float bx = (SCREEN_W - bw) * 0.5f;
        for (int i = 0; i < opt_count; i++) {
            float ry = oy0 + (float)i * pitch;
            ui_theme_draw_item_bg(bx, ry, bw, bh, false, &pal, anim_t);
        }
        {
            float tgt_y = oy0 + (float)sel * pitch;
            float btn_sc = (closing && result == sel) ? 0.97f : 1.0f;
            float fbw = bw * btn_sc;
            float fbx = (SCREEN_W - fbw) * 0.5f;
            ui_glide_rect_ex(&gx, &gy, &gw, &gh, fbx, tgt_y, fbw, bh, 24.0f);
            ui_theme_draw_focus_overlay(gx, gy, gw, gh, true, &pal, anim_t);
        }
        unsigned int foc_fg = ui_theme_focus_text_color(&pal);
        for (int i = 0; i < opt_count; i++) {
            float ry = oy0 + (float)i * pitch;
            bool is_sel = (i == sel);
            char lbl_buf[160];
            const char *lbl = opts[i] ? opts[i] : "";
            if (i == 0 && auto_active && !closing) {
                int secs = (int)((rem_ms + 999U) / 1000U);
                snprintf(lbl_buf, sizeof(lbl_buf), "%s (%ds)", lbl, secs);
                lbl = lbl_buf;
            }
            gfx_draw_text_center(SCREEN_W * 0.5f, GFX_TEXT_MID(ry + bh * 0.5f, 16), 16,
                                 ui_alpha_mul(is_sel ? foc_fg : pal.ink_primary, anim_t), lbl);
        }
        if (opt_count > 1) {
            vita2d_texture *ics[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
            const char *lbs[2] = { lang_get(LK_Select), lang_get(LK_Back) };
            ui_theme_draw_modal_footer(px, py, pw, ph, ics, lbs, 2, &pal, anim_t);
        } else {
            vita2d_texture *ics[1] = { g_ui_assets.btn_x };
            const char *lbs[1] = { "OK" };
            ui_theme_draw_modal_footer(px, py, pw, ph, ics, lbs, 1, &pal, anim_t);
        }
        gfx_end_frame();
    }
}
static int ui_themed_popup(const char *title, const char *msg,
                           const char *const *opts, int opt_count, int *sel_io) {
    return ui_themed_popup_ex(title, msg, opts, opt_count, sel_io, 0);
}
void ui_themed_alert(const char *title, const char *msg) {
    static const char *const ok_row[1] = { "OK" };
    int sel = 0;
    ui_themed_popup(title, msg, ok_row, 1, &sel);
}
bool ui_themed_confirm(const char *title, const char *msg, const char *opt0, const char *opt1) {
    const char *opts[2] = { opt0 ? opt0 : lang_get(LK_Yes), opt1 ? opt1 : lang_get(LK_No) };
    int sel = 0;
    return ui_themed_popup(title, msg, opts, 2, &sel) == 0;
}
int ui_pick_art_sources_popup(int *mask_io) {
    static const int bits[4] = { ART_DL_SGDB, ART_DL_HEXFLOW, ART_DL_LIBRETRO, ART_DL_LAUNCHBOX };
    static const char *const names[4] = {
        "SteamGridDB",
        "HexFlow Covers",
        "Libretro Thumbnails",
        "LaunchBox GamesDB"
    };
    const char *const descs[4] = {
        lang_get(LK_Desc_SGDB),
        lang_get(LK_Desc_HexFlow),
        lang_get(LK_Desc_Libretro),
        lang_get(LK_Desc_LaunchBox)
    };
    int mask = (mask_io && *mask_io > 0) ? *mask_io : ART_DL_DEFAULT;
    int sel = 0;
    uint64_t open_ms = sys_get_time_ms();
    float gx = -1000.0f, gy = 0.0f, gw = 0.0f, gh = 0.0f;
    UiPopupPalette pal;
    ui_popup_palette(&pal);
    while (1) {
        int checked_cnt = 0;
        for (int i = 0; i < 4; i++) if (mask & bits[i]) checked_cnt++;
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) { audio_play_click(); return -1; }
        if (input_repeated(SCE_CTRL_UP)) { sel = (sel + 4) % 5; audio_play_click(); }
        if (input_repeated(SCE_CTRL_DOWN)) { sel = (sel + 1) % 5; audio_play_click(); }
        if (input_pressed(SCE_CTRL_START)) {
            if (checked_cnt == 0) {
                ui_themed_alert(lang_get(LK_Choose_Artwork_Sources), lang_get(LK_Select_one_source_msg));
                continue;
            }
            audio_play_click();
            if (mask_io) *mask_io = mask;
            return mask;
        }
        if (input_accept_pressed()) {
            audio_play_click();
            if (sel < 4) {
                mask ^= bits[sel];
            } else {
                if (checked_cnt == 0) {
                    ui_themed_alert(lang_get(LK_Choose_Artwork_Sources), lang_get(LK_Select_one_source_msg));
                    continue;
                }
                if (mask_io) *mask_io = mask;
                return mask;
            }
        }
        float sc = 1.0f, dy = 0.0f;
        float anim_t = ui_theme_open_anim(open_ms, &sc, &dy);
        bool bar_footer = ui_modal_uses_bottom_bar();
        float base_pw = 656.0f;
        bool show_warn = (checked_cnt >= 2);
        float warn_block = show_warn ? (36.0f + 12.0f) : 0.0f;
        float rows_h = 4.0f * UI_DIM_ROW2_H + 3.0f * UI_DIM_GAP_SM;
        float foot_h = bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H;
        float base_ph = UI_DIM_HDR_H + UI_DIM_GAP_MD + warn_block + rows_h + UI_DIM_GAP_MD + UI_DIM_CTRL_H + foot_h;
        float pw = base_pw * sc, ph = base_ph * sc;
        float px = (SCREEN_W - pw) * 0.5f;
        float avail_h = bar_footer ? 496.0f : SCREEN_H;
        float py = (avail_h - ph) * 0.5f + dy;
        gfx_begin_frame();
        ui_draw_background(NULL, 0.62f);
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, ui_alpha_mul(pal.backdrop, anim_t));
        ui_theme_draw_modal_panel(px, py, pw, ph, &pal, anim_t);
        ui_theme_draw_modal_header(px, py, pw, lang_get(LK_Choose_Artwork_Sources), NULL, &pal, anim_t);
        float y = py + (UI_DIM_HDR_H + UI_DIM_GAP_MD) * sc;
        float rx = px + UI_DIM_PAD_X * sc, rw = pw - UI_DIM_PAD_X * 2.0f * sc;
        float row_h = UI_DIM_ROW2_H * sc;
        float pitch = (UI_DIM_ROW2_H + UI_DIM_GAP_SM) * sc;
        float btn_h = UI_DIM_CTRL_H * sc;
        if (show_warn) {
            int wr = ui_concentric_radius(pal.radius, 8.0f, 4);
            ui_ps5_round_rect(rx, y, rx + rw, y + 36.0f * sc, wr, ui_alpha_mul(pal.warn_bg, anim_t));
            gfx_draw_text_center(SCREEN_W * 0.5f, GFX_TEXT_MID(y + 18.0f * sc, 13), 13,
                                 ui_alpha_mul(pal.warn_text, anim_t), lang_get(LK_Multi_source_warn));
            y += 48.0f * sc;
        }
        for (int i = 0; i < 4; i++) {
            float ry = y + (float)i * pitch;
            ui_theme_draw_item_bg(rx, ry, rw, row_h, false, &pal, anim_t);
        }
        float btn_y = y + rows_h * sc + UI_DIM_GAP_MD * sc;
        ui_theme_draw_item_bg(rx, btn_y, rw, btn_h, true, &pal, anim_t);
        {
            float tgt_y = (sel < 4) ? (y + (float)sel * pitch) : btn_y;
            float tgt_h = (sel < 4) ? row_h : btn_h;
            ui_glide_rect_ex(&gx, &gy, &gw, &gh, rx, tgt_y, rw, tgt_h, 24.0f);
            ui_theme_draw_focus_overlay(gx, gy, gw, gh, sel == 4, &pal, anim_t);
        }
        unsigned int foc_fg = ui_theme_focus_text_color(&pal);
        for (int i = 0; i < 4; i++) {
            float ry = y + (float)i * pitch;
            bool is_sel = (sel == i);
            bool on = (mask & bits[i]) != 0;
            unsigned int fg = is_sel ? foc_fg : pal.ink_primary;
            unsigned int sub = is_sel ? ui_alpha_mul(foc_fg, 0.78f) : pal.ink_muted;
            float csz = 20.0f * sc;
            float bx = rx + UI_DIM_PAD_IN * sc, by = ry + (row_h - csz) * 0.5f;
            int cr = (g_app.cfg.ps5ViewStyle == VIEW_XISH) ? 0 : 5;
            if (on) {
                unsigned int chk_fill = pal.accent;
                if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
                    chk_fill = is_sel ? foc_fg : pal.ink_primary;
                }
                unsigned int tick_col = ui_contrast_fg(chk_fill);
                ui_ps5_round_rect(bx, by, bx + csz, by + csz, cr, ui_alpha_mul(chk_fill, anim_t));
                float pw_t = 2.4f * sc;
                for (int kk = 0; kk <= 3; kk++) {
                    gfx_fill_rect(bx + (4.5f + (float)kk) * sc, by + (9.5f + (float)kk) * sc,
                                  pw_t, pw_t, ui_alpha_mul(tick_col, anim_t));
                }
                for (int kk = 0; kk <= 7; kk++) {
                    gfx_fill_rect(bx + (7.5f + (float)kk) * sc, by + (12.5f - (float)kk) * sc,
                                  pw_t, pw_t, ui_alpha_mul(tick_col, anim_t));
                }
            } else {
                unsigned int bd_col = ui_alpha_mul(fg, anim_t * 0.72f);
                unsigned int inner_fill = is_sel
                    ? ((g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) ? pal.sel_fill : gfx_rgba(24, 28, 38, 255))
                    : pal.surface;
                ui_ps5_round_rect(bx, by, bx + csz, by + csz, cr, bd_col);
                ui_ps5_round_rect(bx + 2.0f, by + 2.0f, bx + csz - 2.0f, by + csz - 2.0f,
                                  cr > 0 ? cr - 1 : 0, ui_alpha_mul(inner_fill, anim_t));
            }
            float tx = bx + csz + 12.0f * sc;
            gfx_draw_text(tx, GFX_TEXT_MID(ry + 17.0f * sc, 16), 16, ui_alpha_mul(fg, anim_t), names[i]);
            gfx_draw_text(tx, GFX_TEXT_MID(ry + 36.0f * sc, 13), 13, ui_alpha_mul(sub, anim_t), descs[i]);
        }
        gfx_draw_text_center(SCREEN_W * 0.5f, GFX_TEXT_MID(btn_y + btn_h * 0.5f, 16), 16,
                             ui_alpha_mul((sel == 4) ? foc_fg : pal.ink_primary, anim_t), lang_get(LK_Start_Download));
        vita2d_texture *ics[3] = { g_ui_assets.btn_x, g_ui_assets.btn_start, g_ui_assets.btn_o };
        const char *lbs[3] = { lang_get(LK_Toggle), lang_get(LK_Start), lang_get(LK_Cancel) };
        ui_theme_draw_modal_footer(px, py, pw, ph, ics, lbs, 3, &pal, anim_t);
        gfx_end_frame();
    }
}
int ui_dl_error_prompt(const char *game_title, const char *reason, bool is_batch, bool is_404,
                       const char *disable_src_name) {
    char msg[360];
    snprintf(msg, sizeof(msg), "%s\n%s",
             (game_title && game_title[0]) ? game_title : "Download error",
             (reason && reason[0]) ? reason : "Could not download artwork.");
    uint32_t auto_ms = is_batch ? 3000U : 0U;
    if (is_batch && disable_src_name && disable_src_name[0]) {
        char dis_lbl[80];
        snprintf(dis_lbl, sizeof(dis_lbl), lang_get(LK_Disable_and_Continue), disable_src_name);
        const char *opts[2] = { dis_lbl, lang_get(LK_Cancel) };
        int sel = 0;
        return (ui_themed_popup_ex(lang_get(LK_Rate_Limit_Reached), msg, opts, 2, &sel, auto_ms) == 0) ? 3 : 1;
    }
    if (is_batch && is_404) {
        const char *opts[3] = { lang_get(LK_Continue), lang_get(LK_Skip_all_not_found), lang_get(LK_Cancel) };
        int sel = 0;
        int r = ui_themed_popup_ex(lang_get(LK_Download_Error), msg, opts, 3, &sel, auto_ms);
        if (r == 0) return 0;
        if (r == 1) return 2;
        return 1;
    }
    const char *opts[2] = { lang_get(LK_Continue), lang_get(LK_Cancel) };
    int sel = 0;
    return (ui_themed_popup_ex(lang_get(LK_Download_Error), msg, opts, 2, &sel, auto_ms) == 0) ? 0 : 1;
}
bool ui_ensure_sgdb_api_key(void) {
    if (sgdb_has_api_key()) return true;
    const char *yes_no[2] = { lang_get(LK_Yes), lang_get(LK_No) };
    const char *methods[4] = {
        lang_get(LK_Scan_QR_On_Phone),
        lang_get(LK_Scan_with_Camera),
        lang_get(LK_Read_Key_Txt),
        lang_get(LK_Enter_Manually)
    };
    int sel = 0;
    if (ui_themed_popup("SteamGridDB API Key",
                        "The API key is not set.\nSet it now and download the artwork?",
                        yes_no, 2, &sel) != 0) {
        return false;
    }
    sel = 0;
    if (ui_themed_popup("Set SteamGridDB API Key",
                        "A key is needed for HD covers,\nbackgrounds and logos.",
                        methods, 4, &sel) < 0) {
        return false;
    }
    char key[128] = "";
    sgdb_get_api_key(key, sizeof(key));
    if (sel == 0) {
        return ui_phone_sgdb_key_popup();
    } else if (sel == 1) {
        cam_scan_sgdb_api_key(key, sizeof(key));
        return sgdb_has_api_key();
    } else if (sel == 2) {
        char found[160] = "";
        if (sgdb_reload_api_key_from_txt(found, sizeof(found))) {
            char smsg[240];
            snprintf(smsg, sizeof(smsg), "Loaded API key from:\n%s", found);
            ui_themed_alert("SteamGridDB API Key", smsg);
            return true;
        }
        ui_themed_alert("SteamGridDB API Key", lang_get(LK_No_Key_Txt_Found));
        return false;
    } else if (input_ime_run("SteamGridDB API Key", key, key, sizeof(key))) {
        sgdb_set_api_key(key);
    }
    if (!sgdb_has_api_key()) return false;
    ui_themed_alert("SteamGridDB API Key", lang_get(LK_API_key_saved));
    return true;
}
void ui_no_connection_popup(void) {
    static const char *const ok_row[1] = { "OK" };
    int sel = 0;
    ui_themed_popup(lang_get(LK_No_Connection_Title), lang_get(LK_No_Connection_Msg), ok_row, 1, &sel);
}
static void draw_cancel_hint_inline(float y, const UiPopupPalette *pal) {
    const char *clbl = lang_get(LK_Hold_O_cancel_save);
    if (!clbl || !clbl[0]) clbl = "Hold O to Cancel & Save Progress";
    const char *tok = strstr(clbl, " O ");
    const float icon_sz = 18.0f;
    const float gap = 6.0f;
    const unsigned int col = pal ? pal->ink_muted : gfx_rgba(196, 212, 236, 255);
    const unsigned int ic_col = pal ? pal->ink_primary : gfx_rgba(255, 255, 255, 255);
    const unsigned int bg_col = pal ? pal->panel : gfx_rgba(14, 19, 32, 255);
    if (tok && g_ui_assets.btn_o) {
        size_t pre_len = (size_t)(tok - clbl);
        if (pre_len > 127) pre_len = 127;
        char pre[128];
        memcpy(pre, clbl, pre_len);
        pre[pre_len] = '\0';
        const char *suf = tok + 3;
        float w_pre = (float)gfx_text_width(pre, 15);
        float w_suf = (float)gfx_text_width(suf, 15);
        float total_w = w_pre + gap + icon_sz + gap + w_suf;
        float x = SCREEN_W * 0.5f - total_w * 0.5f;
        gfx_draw_text(x, y, 15, col, pre);
        ui_draw_btn_hint_icon(g_ui_assets.btn_o, x + w_pre + gap, y - 1.0f, icon_sz, ic_col, bg_col, 1.0f);
        gfx_draw_text(x + w_pre + gap + icon_sz + gap, y, 15, col, suf);
    } else {
        float tw = (float)gfx_text_width(clbl, 15);
        float tx = SCREEN_W * 0.5f - tw * 0.5f + 12.0f;
        if (g_ui_assets.btn_o) {
            ui_draw_btn_hint_icon(g_ui_assets.btn_o, tx - 24.0f, y - 1.0f, icon_sz, ic_col, bg_col, 1.0f);
        }
        gfx_draw_text(tx, y, 15, col, clbl);
    }
}
static uint64_t s_eta_t0_ms = 0;
static int s_eta_last_total = -1;
static int s_eta_last_done = 999999;

static void format_eta_text(int done, int total, char *out, size_t cap) {
    out[0] = '\0';
    uint64_t now = sys_get_time_ms();
    if (total <= 0 || done < 0) return;
    if (total != s_eta_last_total || done < s_eta_last_done || done == 0) {
        s_eta_t0_ms = now;
        s_eta_last_total = total;
    }
    s_eta_last_done = done;
    if (done < 5 || done >= total) return;
    uint64_t elapsed = now - s_eta_t0_ms;
    if (elapsed < 8000ULL) return;
    uint64_t rem_ms = (elapsed * (uint64_t)(total - done)) / (uint64_t)done;
    uint64_t rem_s = (rem_ms + 500ULL) / 1000ULL;
    if (rem_s >= 3600ULL) {
        snprintf(out, cap, "ETA ~%lluh %llum", (unsigned long long)(rem_s / 3600ULL),
                 (unsigned long long)((rem_s % 3600ULL) / 60ULL));
    } else if (rem_s >= 60ULL) {
        snprintf(out, cap, "ETA ~%llum %llus", (unsigned long long)(rem_s / 60ULL),
                 (unsigned long long)(rem_s % 60ULL));
    } else {
        snprintf(out, cap, "ETA ~%llus", (unsigned long long)rem_s);
    }
}

void ui_render_scan_progress(int done, int total, const char *status_text) {
    keep_awake_tick();
    gfx_begin_frame();
    if (s_initial_setup_mode) {
        draw_default_vita_bg_frame(0.38f);
    } else {
        ui_draw_background(NULL, 0.48f);
    }
    float pw = s_initial_setup_mode ? 600.0f : 544.0f;
    float ph = s_initial_setup_mode ? 196.0f : (s_dl_progress_cancelable ? 152.0f : 120.0f);
    float px = (SCREEN_W - pw) * 0.5f;
    float py = (SCREEN_H - ph) * 0.5f;
    UiPopupPalette pal;
    ui_popup_palette(&pal);
    if (s_initial_setup_mode) {
        ui_ps5_round_rect(px + 4.0f, py + 6.0f, px + pw + 6.0f, py + ph + 8.0f, 18, gfx_rgba(0, 0, 0, 115));
        ui_ps5_round_rect(px - 1.0f, py - 1.0f, px + pw + 1.0f, py + ph + 1.0f, 17, gfx_rgba(255, 255, 255, 58));
        ui_ps5_round_rect(px, py, px + pw, py + ph, 16, gfx_rgba(14, 19, 32, 236));
        draw_8dot_spinner(SCREEN_W * 0.5f, py + 34.0f, 13.0f, 3.0f, gfx_rgba(255, 255, 255, 255));
        gfx_draw_text_center(SCREEN_W * 0.5f, py + 58.0f, 22, gfx_rgba(255, 255, 255, 255), "ModernFlow - Initial Setup");
        {
            char st[160];
            snprintf(st, sizeof(st), "%s", status_text ? status_text : "");
            while (st[0] && (float)gfx_text_width(st, 16) > pw - 64.0f) st[strlen(st) - 1] = '\0';
            gfx_draw_text_center(SCREEN_W * 0.5f, py + 90.0f, 16, gfx_rgba(196, 212, 236, 255), st);
        }
        float bx = px + 32.0f, by = py + 124.0f, bw = pw - 64.0f, bh = 10.0f;
        ui_ps5_round_rect(bx, by, bx + bw, by + bh, 5, gfx_rgba(255, 255, 255, 36));
        float frac = (total > 0) ? ((float)done / (float)total) : 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        if (frac > 0.01f) {
            ui_ps5_round_rect(bx, by, bx + bw * frac, by + bh, 5, gfx_rgba(74, 178, 255, 255));
        }
        if (total > 0) {
            char pc[48], eta[32];
            format_eta_text(done, total, eta, sizeof(eta));
            if (eta[0]) snprintf(pc, sizeof(pc), "%s  %d%%", eta, (int)(frac * 100.0f));
            else snprintf(pc, sizeof(pc), "%d%%", (int)(frac * 100.0f));
            float tw = (float)gfx_text_width(pc, 16);
            gfx_draw_text(px + pw - 28.0f - tw, py + 22.0f, 16, gfx_rgba(255, 255, 255, 255), pc);
        }
        if (s_dl_progress_cancelable) {
            draw_cancel_hint_inline(py + 156.0f, NULL);
        } else {
            gfx_draw_text_center(SCREEN_W * 0.5f, py + 156.0f, 15, gfx_rgba(164, 184, 214, 255),
                                 lang_get(LK_Runs_once_note));
        }
    } else {
        ui_theme_draw_modal_panel(px, py, pw, ph, &pal, 1.0f);
        draw_8dot_spinner(px + 36.0f, py + 38.0f, 10.0f, 2.5f, pal.ink_primary);
        gfx_draw_text(px + 60.0f, GFX_TEXT_MID(py + 28.0f, 20), 20, pal.ink_primary, "ModernFlow");
        gfx_draw_text_clipped(px + 60.0f, GFX_TEXT_MID(py + 52.0f, 15), pw - 84.0f, 15, pal.ink_muted, status_text ? status_text : "");
        float bx = px + UI_DIM_PAD_X, by = py + 84.0f, bw = pw - UI_DIM_PAD_X * 2.0f, bh = 8.0f;
        int br = (g_app.cfg.ps5ViewStyle == VIEW_XISH) ? 0 : 4;
        ui_ps5_round_rect(bx, by, bx + bw, by + bh, br, pal.surface);
        float frac = (total > 0) ? ((float)done / (float)total) : 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        if (frac > 0.01f) {
            ui_ps5_round_rect(bx, by, bx + bw * frac, by + bh, br, pal.accent);
        }
        if (total > 0) {
            char pc[48], eta[32];
            format_eta_text(done, total, eta, sizeof(eta));
            if (eta[0]) snprintf(pc, sizeof(pc), "%s  %d%%", eta, (int)(frac * 100.0f));
            else snprintf(pc, sizeof(pc), "%d%%", (int)(frac * 100.0f));
            float tw = (float)gfx_text_width(pc, 15);
            gfx_draw_text(px + pw - UI_DIM_PAD_X - tw, GFX_TEXT_MID(py + 28.0f, 15), 15, pal.ink_primary, pc);
        }
        if (s_dl_progress_cancelable) {
            draw_cancel_hint_inline(py + 114.0f, &pal);
        }
    }
    gfx_end_frame();
}
void ui_views_reset_for_style_change(void) {
    ui_ensure_view_assets(g_app.cfg.ps5ViewStyle);
    ui_sync_audio_mode();
    ui_apply_view_wallpaper();
    g_ui.grid_mode = false;
    g_ui.gt = 0.0f;
    g_ui.gt_dir = 0;
    g_ui.lib = false;
    g_ui.focus = 0;
    g_ui.top = 0;
    g_ui.steam_focus = 0;
    g_ui.xbox_focus = 0;
    g_ui.nsw_focus = 0;
    g_ui.store_open = false;
    g_ui.store_cm = false;
    g_ui.fling.active = false;
    g_ui.ps5_intro_active = (g_app.cfg.ps5ViewStyle == VIEW_PSISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    g_ui.ps5_intro_rev_set = false;
    g_ui.ps5_intro_is_cat = false;
    g_ui.ps5_intro_frame0 = g_ui.frame;
    g_ui.ps5_intro_rev_frame = g_ui.frame;
    g_ui.dk_veil_t = (g_app.cfg.ps5ViewStyle == VIEW_DECKISH || g_app.cfg.ps5ViewStyle == VIEW_FLIXISH) ? 1.0f : 0.0f;
    g_ui.nsw_veil_t = (g_app.cfg.ps5ViewStyle == VIEW_NSWISH) ? 1.0f : 0.0f;
    g_ui.xish_veil_t = (g_app.cfg.ps5ViewStyle == VIEW_XISH) ? 1.0f : 0.0f;
    view_psish_reset();
    view_deckish_reset();
    view_flixish_reset();
    view_xish_reset();
    view_nswish_reset();
    view_cartridge_reset();
}
static char s_ps5_viewing_new_key[300] = "";
void ui_draw_new_badge(float ix, float iy, float dw, float dh, const GameEntry *g, float alpha) {
    (void)dh;
    if (!g || alpha <= 0.05f) return;
    if (!config_is_game_new(g)) return;
    if (!g_ui_assets.badge_new_excl) {
        g_ui_assets.badge_new_excl = load_data_tex("badge_new_excl.png");
        if (!g_ui_assets.badge_new_excl) return;
    }
    float h = 28.0f, icon_sz = 20.0f;
    float w = h;
    float x1 = ix + dw - 6.0f - w;
    float y1 = iy + 6.0f;
    uint8_t a255 = (uint8_t)fminf(255.0f, fmaxf(0.0f, floorf(alpha * 255.0f + 0.5f)));
    uint8_t bga  = (uint8_t)(170 * (int)a255 / 255);
    ui_ps5_round_rect(x1, y1, x1 + w, y1 + h, (int)(h * 0.5f), gfx_rgba(95, 95, 95, bga));
    gfx_draw_image_scaled(g_ui_assets.badge_new_excl,
                          floorf(x1 + (w - icon_sz) * 0.5f + 0.5f),
                          floorf(y1 + (h - icon_sz) * 0.5f + 0.5f),
                          icon_sz, icon_sz,
                          gfx_rgba(255, 255, 255, a255));
}
void ui_ps5_track_new_game_view(const GameEntry *focused, bool force_clear) {
    (void)focused;
    (void)force_clear;
    (void)s_ps5_viewing_new_key;
}
static int find_new_key_in_list(const GameList *gl, const char *new_key) {
    if (!gl || !new_key || !new_key[0]) return -1;
    for (int i = 0; i < gl->count; i++) {
        char k[300];
        config_make_game_new_key(&gl->items[i], k, sizeof(k));
        if (strcmp(k, new_key) == 0) return i;
    }
    return -1;
}
bool ui_focus_game_by_new_key(const char *new_key) {
    if (!new_key || !new_key[0]) return false;
    int idx = find_new_key_in_list(&g_app.active_view_list, new_key);
    if (idx >= 0) {
        g_app.selected_index = idx;
        g_ui.lib = false;
        return true;
    }
    if (g_app.cfg.startCategory != 0) return false;
    int game_cat = -1;
    for (int t = 0; t < 48 && game_cat < 0; t++) {
        if (find_new_key_in_list(&g_app.by_apptype[t], new_key) >= 0) {
            game_cat = apptype_to_showcat(t);
        }
    }
    if (game_cat < 0) return false;
    int tries[2] = { 0, game_cat };
    for (int k = 0; k < 2; k++) {
        int c = tries[k];
        if (c < 0 || c == g_app.current_category) continue;
        int prev_cat = g_app.current_category;
        g_app.current_category = c;
        cache_rebuild_active_list();
        idx = find_new_key_in_list(&g_app.active_view_list, new_key);
        if (idx >= 0) {
            g_app.selected_index = idx;
            g_ui.lib = false;
            return true;
        }
        g_app.current_category = prev_cat;
        cache_rebuild_active_list();
    }
    return false;
}
static int find_entry_in_list(const GameList *gl, const char *name, const char *gpath) {
    if (!gl) return -1;
    if (gpath && gpath[0]) {
        for (int i = 0; i < gl->count; i++) {
            if (strcmp(gl->items[i].game_path, gpath) == 0) return i;
        }
    }
    if (name && name[0]) {
        for (int i = 0; i < gl->count; i++) {
            if (strcmp(gl->items[i].name, name) == 0) return i;
        }
    }
    return -1;
}
bool ui_open_game_details(const GameEntry *g) {
    if (!g || (!g->name[0] && !g->game_path[0])) return false;
    char name_cp[256], path_cp[512];
    snprintf(name_cp, sizeof(name_cp), "%s", g->name);
    snprintf(path_cp, sizeof(path_cp), "%s", g->game_path);
    int idx = find_entry_in_list(&g_app.active_view_list, name_cp, path_cp);
    if (idx >= 0) {
        g_app.selected_index = idx;
        g_app.show_menu = 1;
        return true;
    }
    int game_cat = -1;
    for (int t = 0; t < 48 && game_cat < 0; t++) {
        if (find_entry_in_list(&g_app.by_apptype[t], name_cp, path_cp) >= 0) {
            game_cat = apptype_to_showcat(t);
        }
    }
    int tries[3] = { 0, game_cat, 49 };
    for (int k = 0; k < 3; k++) {
        int c = tries[k];
        if (c < 0 || c == g_app.current_category) continue;
        int prev_cat = g_app.current_category;
        g_app.current_category = c;
        cache_rebuild_active_list();
        idx = find_entry_in_list(&g_app.active_view_list, name_cp, path_cp);
        if (idx >= 0) {
            g_app.selected_index = idx;
            g_app.show_menu = 1;
            return true;
        }
        g_app.current_category = prev_cat;
        cache_rebuild_active_list();
    }
    return false;
}
void ui_cart_palette(CartThemePalette *out) {
    if (!out) return;
    int m = g_app.cfg.cartThemeMode;
    if (m == 1) {
        out->is_dark        = false;
        out->bg             = gfx_rgba(243, 239, 228, 255);
        out->pat_r          = 68; out->pat_g = 58; out->pat_b = 42;
        out->ink_primary    = gfx_rgba(37, 33, 27, 255);
        out->ink_muted      = gfx_rgba(110, 101, 89, 245);
        out->pill_bg        = gfx_rgba(37, 33, 27, 255);
        out->pill_text      = gfx_rgba(247, 244, 236, 255);
        out->surface_bg     = gfx_rgba(255, 253, 247, 248);
        out->surface_alt    = gfx_rgba(243, 239, 228, 255);
        out->surface_border = gfx_rgba(37, 33, 27, 36);
        out->backdrop       = gfx_rgba(20, 18, 26, 110);
    } else if (m == 2) {
        out->is_dark        = false;
        out->bg             = gfx_rgba(255, 255, 255, 255);
        out->pat_r          = 31; out->pat_g = 31; out->pat_b = 36;
        out->ink_primary    = gfx_rgba(31, 31, 36, 255);
        out->ink_muted      = gfx_rgba(90, 87, 99, 245);
        out->pill_bg        = gfx_rgba(31, 31, 36, 255);
        out->pill_text      = gfx_rgba(255, 255, 255, 255);
        out->surface_bg     = gfx_rgba(255, 255, 255, 248);
        out->surface_alt    = gfx_rgba(244, 244, 246, 255);
        out->surface_border = gfx_rgba(31, 31, 36, 36);
        out->backdrop       = gfx_rgba(20, 18, 26, 110);
    } else if (m == 3) {
        out->is_dark        = true;
        out->bg             = gfx_rgba(22, 22, 27, 255);
        out->pat_r          = 255; out->pat_g = 255; out->pat_b = 255;
        out->ink_primary    = gfx_rgba(242, 241, 245, 255);
        out->ink_muted      = gfx_rgba(154, 150, 166, 245);
        out->pill_bg        = gfx_rgba(242, 241, 245, 255);
        out->pill_text      = gfx_rgba(22, 22, 27, 255);
        out->surface_bg     = gfx_rgba(30, 30, 38, 248);
        out->surface_alt    = gfx_rgba(42, 42, 52, 255);
        out->surface_border = gfx_rgba(255, 255, 255, 36);
        out->backdrop       = gfx_rgba(10, 10, 14, 155);
    } else {
        out->is_dark        = false;
        out->bg             = gfx_rgba(233, 230, 236, 255);
        out->pat_r          = 45; out->pat_g = 42; out->pat_b = 54;
        out->ink_primary    = gfx_rgba(31, 31, 36, 255);
        out->ink_muted      = gfx_rgba(90, 87, 99, 245);
        out->pill_bg        = gfx_rgba(31, 31, 36, 255);
        out->pill_text      = gfx_rgba(247, 246, 249, 255);
        out->surface_bg     = gfx_rgba(255, 255, 255, 246);
        out->surface_alt    = gfx_rgba(236, 234, 241, 255);
        out->surface_border = gfx_rgba(31, 31, 36, 36);
        out->backdrop       = gfx_rgba(20, 18, 26, 110);
    }
}

enum {
    PIN_MODE_NONE = 0,
    PIN_MODE_UNLOCK,
    PIN_MODE_SET_NEW,
    PIN_MODE_CONFIRM_NEW,
    PIN_MODE_VERIFY_CHANGE,
    PIN_MODE_VERIFY_REMOVE
};
static int      s_hid_prev_cat = 0;
static uint64_t s_hid_lr_t0    = 0;
static bool     s_hid_lr_fired = false;
static uint64_t s_hid_last_ms  = 0;
static int      s_pin_mode     = PIN_MODE_NONE;
static char     s_pin_buf[8]   = "";
static char     s_pin_first[8] = "";
static int      s_pin_len      = 0;
static int      s_pin_sel      = 4;
static char     s_pin_err[64]  = "";
static uint64_t s_pin_err_t0   = 0;

static int count_hidden_games(void) {
    int n = 0;
    for (int i = 0; i < g_app.all_games.count; i++) {
        if (g_app.all_games.items[i].is_hidden) n++;
    }
    return n;
}
static void hidden_enter_category(void) {
    if (g_app.current_category != MF_CAT_HIDDEN) s_hid_prev_cat = g_app.current_category;
    g_app.show_menu = 0;
    ui_select_category(MF_CAT_HIDDEN);
}
bool ui_hidden_exit_if_active(void) {
    if (g_app.current_category != MF_CAT_HIDDEN) return false;
    ui_select_category((s_hid_prev_cat == MF_CAT_HIDDEN) ? 0 : s_hid_prev_cat);
    return true;
}
static uint64_t s_pin_open_ms = 0;
static float s_pin_gx = -1000.0f, s_pin_gy = 0.0f, s_pin_gw = 0.0f, s_pin_gh = 0.0f;
static void pin_modal_open(int mode) {
    s_pin_mode = mode;
    s_pin_buf[0] = '\0';
    s_pin_len = 0;
    s_pin_sel = 4;
    s_pin_err[0] = '\0';
    s_pin_err_t0 = 0;
    s_pin_open_ms = sys_get_time_ms();
    s_pin_gx = -1000.0f;
}
void ui_hidden_open_request(void) {
    if (count_hidden_games() == 0) {
        ui_themed_alert("Hidden Games", "No hidden games yet.");
        return;
    }
    if (config_hidden_pin_is_set()) {
        pin_modal_open(PIN_MODE_UNLOCK);
    } else {
        hidden_enter_category();
    }
}
void ui_hidden_pin_set_flow(void) {
    s_pin_first[0] = '\0';
    pin_modal_open(PIN_MODE_SET_NEW);
}
void ui_hidden_pin_change_flow(void) {
    s_pin_first[0] = '\0';
    pin_modal_open(PIN_MODE_VERIFY_CHANGE);
}
void ui_hidden_pin_remove_flow(void) {
    pin_modal_open(PIN_MODE_VERIFY_REMOVE);
}
static void pin_submit(void) {
    if (s_pin_mode == PIN_MODE_UNLOCK) {
        if (config_hidden_pin_verify(s_pin_buf)) {
            s_pin_mode = PIN_MODE_NONE;
            hidden_enter_category();
        } else {
            snprintf(s_pin_err, sizeof(s_pin_err), "Wrong PIN");
            s_pin_err_t0 = sys_get_time_ms();
            s_pin_len = 0; s_pin_buf[0] = '\0';
        }
    } else if (s_pin_mode == PIN_MODE_SET_NEW) {
        snprintf(s_pin_first, sizeof(s_pin_first), "%s", s_pin_buf);
        pin_modal_open(PIN_MODE_CONFIRM_NEW);
    } else if (s_pin_mode == PIN_MODE_CONFIRM_NEW) {
        if (strcmp(s_pin_first, s_pin_buf) == 0) {
            config_hidden_pin_set(s_pin_buf);
            s_pin_mode = PIN_MODE_NONE;
            ui_themed_alert("Hidden Games PIN", "PIN saved to ux0:/data/ModernFlow/hidden_pin.txt");
        } else {
            snprintf(s_pin_err, sizeof(s_pin_err), "PINs do not match");
            s_pin_err_t0 = sys_get_time_ms();
            s_pin_mode = PIN_MODE_SET_NEW;
            s_pin_len = 0; s_pin_buf[0] = '\0';
        }
    } else if (s_pin_mode == PIN_MODE_VERIFY_CHANGE) {
        if (config_hidden_pin_verify(s_pin_buf)) {
            s_pin_first[0] = '\0';
            pin_modal_open(PIN_MODE_SET_NEW);
        } else {
            snprintf(s_pin_err, sizeof(s_pin_err), "Wrong PIN");
            s_pin_err_t0 = sys_get_time_ms();
            s_pin_len = 0; s_pin_buf[0] = '\0';
        }
    } else if (s_pin_mode == PIN_MODE_VERIFY_REMOVE) {
        if (config_hidden_pin_verify(s_pin_buf)) {
            config_hidden_pin_set(NULL);
            s_pin_mode = PIN_MODE_NONE;
            ui_themed_alert("Hidden Games PIN", "PIN removed.");
        } else {
            snprintf(s_pin_err, sizeof(s_pin_err), "Wrong PIN");
            s_pin_err_t0 = sys_get_time_ms();
            s_pin_len = 0; s_pin_buf[0] = '\0';
        }
    }
}
static void pin_press_key(int idx) {
    static const char keys[12] = { '1','2','3','4','5','6','7','8','9','C','0','<' };
    char k = keys[idx];
    if (k == 'C') {
        s_pin_len = 0; s_pin_buf[0] = '\0'; s_pin_err[0] = '\0';
    } else if (k == '<') {
        if (s_pin_len > 0) { s_pin_buf[--s_pin_len] = '\0'; s_pin_err[0] = '\0'; }
    } else if (s_pin_len < 4) {
        s_pin_buf[s_pin_len++] = k;
        s_pin_buf[s_pin_len] = '\0';
        s_pin_err[0] = '\0';
        if (s_pin_len == 4) pin_submit();
    }
}
bool ui_hidden_update(void) {
    uint64_t now = sys_get_time_ms();
    if (s_hid_last_ms > 0 && now > s_hid_last_ms + 2500ULL) {
        if (g_app.current_category == MF_CAT_HIDDEN) ui_hidden_exit_if_active();
    }
    s_hid_last_ms = now;

    if (s_pin_mode != PIN_MODE_NONE) {
        if (input_cancel_pressed()) {
            audio_play_click();
            s_pin_mode = PIN_MODE_NONE;
            return true;
        }
        if (input_pressed(SCE_CTRL_SQUARE)) {
            audio_play_click();
            pin_press_key(11);
            return true;
        }
        int r = s_pin_sel / 3, c = s_pin_sel % 3;
        if (input_repeated(SCE_CTRL_LEFT))  { c = (c + 2) % 3; s_pin_sel = r * 3 + c; audio_play_click(); return true; }
        if (input_repeated(SCE_CTRL_RIGHT)) { c = (c + 1) % 3; s_pin_sel = r * 3 + c; audio_play_click(); return true; }
        if (input_repeated(SCE_CTRL_UP))    { r = (r + 3) % 4; s_pin_sel = r * 3 + c; audio_play_click(); return true; }
        if (input_repeated(SCE_CTRL_DOWN))  { r = (r + 1) % 4; s_pin_sel = r * 3 + c; audio_play_click(); return true; }
        if (input_accept_pressed()) {
            audio_play_click();
            pin_press_key(s_pin_sel);
            return true;
        }
        const InputState *in = input_get();
        if (in->touch_just_released &&
            fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            bool bar_footer = ui_modal_uses_bottom_bar();
            float mw = 360.0f, mh = 348.0f + (bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H);
            float avail_h = bar_footer ? 496.0f : 544.0f;
            float mx = floorf((960.0f - mw) * 0.5f), my = floorf((avail_h - mh) * 0.5f);
            if (tx < mx || tx > mx + mw || ty < my || ty > my + mh) {
                audio_play_click();
                s_pin_mode = PIN_MODE_NONE;
                return true;
            }
            float bw = 96.0f, bh = UI_DIM_CTRL_H, gap = 12.0f;
            float gx0 = floorf(mx + UI_DIM_PAD_X);
            float gy0 = my + 136.0f;
            for (int i = 0; i < 12; i++) {
                float bx = gx0 + (float)(i % 3) * (bw + gap);
                float by = gy0 + (float)(i / 3) * (bh + gap);
                if (tx >= bx && tx <= bx + bw && ty >= by && ty <= by + bh) {
                    s_pin_sel = i;
                    audio_play_click();
                    pin_press_key(i);
                    return true;
                }
            }
        }
        return true;
    }

    if (g_app.show_menu == 0 && !mskin_dd_is_open()) {
        if (g_app.current_category == MF_CAT_HIDDEN && input_cancel_pressed()) {
            audio_play_click();
            ui_hidden_exit_if_active();
            return true;
        }
        if (g_app.cfg.hiddenShortcut && g_app.current_category != MF_CAT_HIDDEN) {
            if (input_held(SCE_CTRL_LTRIGGER) && input_held(SCE_CTRL_RTRIGGER)) {
                if (s_hid_lr_t0 == 0) { s_hid_lr_t0 = now; s_hid_lr_fired = false; }
                if (!s_hid_lr_fired && (now - s_hid_lr_t0) >= 1500ULL) {
                    s_hid_lr_fired = true;
                    audio_play_click();
                    ui_hidden_open_request();
                }
                return true;
            } else {
                s_hid_lr_t0 = 0;
                s_hid_lr_fired = false;
            }
        } else {
            s_hid_lr_t0 = 0;
            s_hid_lr_fired = false;
        }
    } else {
        s_hid_lr_t0 = 0;
        s_hid_lr_fired = false;
    }
    return false;
}
static unsigned int hid_contrast_fg(unsigned int bg) {
    unsigned int r = bg & 0xFFu;
    unsigned int g = (bg >> 8) & 0xFFu;
    unsigned int b = (bg >> 16) & 0xFFu;
    unsigned int lum = (r * 299u + g * 587u + b * 114u) / 1000u;
    return (lum > 145u) ? gfx_rgba(14, 18, 24, 255) : gfx_rgba(255, 255, 255, 255);
}
typedef struct {
    unsigned int dim_bg;
    unsigned int panel_bg;
    unsigned int panel_bd;
    unsigned int ink_pri;
    unsigned int ink_mut;
    unsigned int key_bg;
    unsigned int sel_bg;
    unsigned int sel_fg;
    unsigned int track_bg;
    float cr;
    float bcr;
    float pill_r;
} HidTheme;
static void hid_get_theme(HidTheme *t) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st == VIEW_CARTRIDGE) {
        CartThemePalette cp;
        ui_cart_palette(&cp);
        t->dim_bg   = !cp.is_dark ? gfx_rgba(20, 24, 30, 115) : gfx_rgba(0, 0, 0, 175);
        t->panel_bg = (cp.surface_alt | 0xFF000000U);
        t->panel_bd = cp.surface_border;
        t->ink_pri  = cp.ink_primary;
        t->ink_mut  = cp.ink_muted;
        t->key_bg   = (cp.surface_bg | 0xFF000000U);
        t->sel_bg   = (cp.pill_bg | 0xFF000000U);
        t->sel_fg   = cp.pill_text;
        t->track_bg = !cp.is_dark ? gfx_rgba(20, 24, 30, 38) : gfx_rgba(255, 255, 255, 42);
        t->cr = 12.0f; t->bcr = 8.0f; t->pill_r = 10.0f;
    } else if (st == VIEW_NSWISH) {
        bool light = ui_nsw_is_light();
        t->dim_bg   = light ? gfx_rgba(20, 24, 30, 105) : gfx_rgba(0, 0, 0, 170);
        t->panel_bg = light ? gfx_rgba(240, 240, 242, 252) : gfx_rgba(45, 45, 48, 252);
        t->panel_bd = light ? gfx_rgba(30, 30, 36, 48) : gfx_rgba(255, 255, 255, 52);
        t->ink_pri  = light ? gfx_rgba(28, 28, 32, 255) : gfx_rgba(255, 255, 255, 255);
        t->ink_mut  = light ? gfx_rgba(92, 92, 102, 255) : gfx_rgba(182, 184, 192, 255);
        t->key_bg   = light ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(64, 64, 68, 255);
        t->sel_bg   = (ui_nsw_accent(255) | 0xFF000000U);
        t->sel_fg   = hid_contrast_fg(t->sel_bg);
        t->track_bg = light ? gfx_rgba(28, 28, 32, 38) : gfx_rgba(255, 255, 255, 45);
        t->cr = 12.0f; t->bcr = 8.0f; t->pill_r = 10.0f;
    } else if (st == VIEW_XISH) {
        t->dim_bg   = gfx_rgba(0, 0, 0, 175);
        t->panel_bg = gfx_rgba(38, 38, 38, 252);
        t->panel_bd = gfx_rgba(255, 255, 255, 55);
        t->ink_pri  = gfx_rgba(255, 255, 255, 255);
        t->ink_mut  = gfx_rgba(176, 180, 188, 255);
        t->key_bg   = gfx_rgba(54, 54, 54, 255);
        t->sel_bg   = (ui_xbox_accent(255) | 0xFF000000U);
        t->sel_fg   = hid_contrast_fg(t->sel_bg);
        t->track_bg = gfx_rgba(255, 255, 255, 45);
        t->cr = 0.0f; t->bcr = 0.0f; t->pill_r = 0.0f;
    } else if (st == VIEW_FLIXISH) {
        t->dim_bg   = gfx_rgba(0, 0, 0, 175);
        t->panel_bg = gfx_rgba(24, 27, 34, 252);
        t->panel_bd = gfx_rgba(48, 54, 68, 255);
        t->ink_pri  = gfx_rgba(244, 247, 252, 255);
        t->ink_mut  = gfx_rgba(170, 176, 186, 255);
        t->key_bg   = gfx_rgba(36, 42, 54, 255);
        t->sel_bg   = (ui_steam_accent(255) | 0xFF000000U);
        t->sel_fg   = hid_contrast_fg(t->sel_bg);
        t->track_bg = gfx_rgba(255, 255, 255, 45);
        t->cr = 12.0f; t->bcr = 8.0f; t->pill_r = 10.0f;
    } else if (st == VIEW_DECKISH) {
        t->dim_bg   = gfx_rgba(0, 0, 0, 175);
        t->panel_bg = gfx_rgba(32, 36, 44, 252);
        t->panel_bd = gfx_rgba(255, 255, 255, 52);
        t->ink_pri  = gfx_rgba(244, 247, 252, 255);
        t->ink_mut  = gfx_rgba(172, 178, 190, 255);
        t->key_bg   = gfx_rgba(48, 54, 66, 255);
        t->sel_bg   = (ui_steam_accent(255) | 0xFF000000U);
        t->sel_fg   = hid_contrast_fg(t->sel_bg);
        t->track_bg = gfx_rgba(255, 255, 255, 45);
        t->cr = 12.0f; t->bcr = 8.0f; t->pill_r = 10.0f;
    } else {
        t->dim_bg   = gfx_rgba(0, 0, 0, 175);
        t->panel_bg = gfx_rgba(24, 28, 38, 252);
        t->panel_bd = gfx_rgba(255, 255, 255, 52);
        t->ink_pri  = gfx_rgba(244, 247, 252, 255);
        t->ink_mut  = gfx_rgba(170, 178, 194, 255);
        t->key_bg   = gfx_rgba(40, 46, 62, 255);
        t->sel_bg   = (ui_theme_color(240) | 0xFF000000U);
        t->sel_fg   = hid_contrast_fg(t->sel_bg);
        t->track_bg = gfx_rgba(255, 255, 255, 45);
        t->cr = 12.0f; t->bcr = 8.0f; t->pill_r = 10.0f;
    }
}
void ui_hidden_draw(void) {
    bool draw_pill = (s_hid_lr_t0 > 0 && !s_hid_lr_fired && s_pin_mode == PIN_MODE_NONE);
    if (!draw_pill && s_pin_mode == PIN_MODE_NONE) return;
    HidTheme th;
    hid_get_theme(&th);
    if (draw_pill) {
        uint64_t el = sys_get_time_ms() - s_hid_lr_t0;
        float pct = (float)el / 1500.0f;
        if (pct > 1.0f) pct = 1.0f;
        float pw = 228.0f, ph = 46.0f;
        float px = floorf((960.0f - pw) * 0.5f), py = 474.0f;
        gfx_draw_rounded_rect(px - 1.0f, py - 1.0f, pw + 2.0f, ph + 2.0f, th.pill_r + (th.pill_r > 0.0f ? 1.0f : 0.0f), th.panel_bd);
        gfx_draw_rounded_rect(px, py, pw, ph, th.pill_r, th.panel_bg);
        const char *lbl = "Hidden Games";
        int lw = gfx_text_width(lbl, 14);
        gfx_draw_text(floorf(px + (pw - (float)lw) * 0.5f + 0.5f),
                      floorf(GFX_TEXT_MID(py + 16.0f, 14) + 0.5f),
                      14, th.ink_pri, lbl);
        float bx = px + 18.0f, bw_bar = pw - 36.0f, by = py + 31.0f, bh_bar = 6.0f;
        float br = (th.pill_r > 0.0f) ? 3.0f : 0.0f;
        gfx_draw_rounded_rect(bx, by, bw_bar, bh_bar, br, th.track_bg);
        if (pct > 0.02f) {
            gfx_draw_rounded_rect(bx, by, bw_bar * pct, bh_bar, br, th.sel_bg);
        }
        return;
    }

    UiPopupPalette pal;
    ui_popup_palette(&pal);
    float sc = 1.0f, dy = 0.0f;
    float anim_t = ui_theme_open_anim(s_pin_open_ms, &sc, &dy);
    gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, ui_alpha_mul(pal.backdrop, anim_t));
    bool bar_footer = ui_modal_uses_bottom_bar();
    float mw = 360.0f, mh = 348.0f + (bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H);
    float avail_h = bar_footer ? 496.0f : 544.0f;
    float mx = floorf((960.0f - mw) * 0.5f), my = floorf((avail_h - mh) * 0.5f + dy);
    ui_theme_draw_modal_panel(mx, my, mw, mh, &pal, anim_t);

    const char *title = (s_pin_mode == PIN_MODE_SET_NEW)       ? "Set Hidden PIN"
                      : (s_pin_mode == PIN_MODE_CONFIRM_NEW)   ? "Confirm Hidden PIN"
                      : (s_pin_mode == PIN_MODE_VERIFY_CHANGE) ? "Enter Current PIN"
                      : (s_pin_mode == PIN_MODE_VERIFY_REMOVE) ? "Enter PIN to Remove"
                      : "Enter Hidden PIN";
    int tw = gfx_text_width(title, 18);
    gfx_draw_text(floorf(mx + (mw - (float)tw) * 0.5f + 0.5f),
                  floorf(GFX_TEXT_MID(my + 28.0f, 18) + 0.5f),
                  18, ui_alpha_mul(pal.ink_primary, anim_t), title);

    float dbw = 48.0f, dbh = 48.0f, dgap = 12.0f;
    uint64_t now_ms = sys_get_time_ms();
    bool err_active = (s_pin_err[0] != '\0' && (now_ms - s_pin_err_t0) < 2500ULL);
    float shake_x = 0.0f;
    if (err_active && (now_ms - s_pin_err_t0) < 240ULL) {
        float el = (float)(now_ms - s_pin_err_t0);
        shake_x = sinf(el * 0.055f) * 6.0f * (1.0f - el / 240.0f);
    }
    float dx0 = floorf(mx + (mw - (dbw * 4.0f + dgap * 3.0f)) * 0.5f + shake_x);
    float dy0 = my + 56.0f;
    int dcr = ui_concentric_radius(pal.radius, 8.0f, 4);
    for (int i = 0; i < 4; i++) {
        float bx = dx0 + (float)i * (dbw + dgap);
        unsigned int bd = err_active ? gfx_rgba(235, 72, 72, 255) : pal.border;
        if (g_app.cfg.ps5ViewStyle == VIEW_XISH) {
            gfx_fill_rect(bx - 1.0f, dy0 - 1.0f, dbw + 2.0f, dbh + 2.0f, ui_alpha_mul(bd, anim_t));
            gfx_fill_rect(bx, dy0, dbw, dbh, ui_alpha_mul(pal.surface, anim_t));
        } else {
            ui_ps5_round_rect(bx - 1.0f, dy0 - 1.0f, bx + dbw + 1.0f, dy0 + dbh + 1.0f, dcr + 1, ui_alpha_mul(bd, anim_t));
            ui_ps5_round_rect(bx, dy0, bx + dbw, dy0 + dbh, dcr, ui_alpha_mul(pal.surface, anim_t));
        }
        if (i < s_pin_len) {
            float dot_sz = 10.0f;
            float dot_x = floorf(bx + (dbw - dot_sz) * 0.5f + 0.5f);
            float dot_y = floorf(dy0 + (dbh - dot_sz) * 0.5f + 0.5f);
            ui_ps5_round_rect(dot_x, dot_y, dot_x + dot_sz, dot_y + dot_sz, 5, ui_alpha_mul(pal.ink_primary, anim_t));
        }
    }
    if (err_active) {
        int ew = gfx_text_width(s_pin_err, 13);
        gfx_draw_text(floorf(mx + (mw - (float)ew) * 0.5f + 0.5f),
                      floorf(GFX_TEXT_MID(my + 118.0f, 13) + 0.5f),
                      13, ui_alpha_mul(gfx_rgba(235, 85, 85, 255), anim_t), s_pin_err);
    }

    static const char *const klbls[12] = { "1","2","3","4","5","6","7","8","9","Clear","0","Del" };
    float bw = 96.0f, bh = UI_DIM_CTRL_H, gap = 12.0f;
    float gx0 = floorf(mx + UI_DIM_PAD_X);
    float gy0 = my + 136.0f;
    for (int i = 0; i < 12; i++) {
        float bx = gx0 + (float)(i % 3) * (bw + gap);
        float by = gy0 + (float)(i / 3) * (bh + gap);
        ui_theme_draw_item_bg(bx, by, bw, bh, false, &pal, anim_t);
    }
    {
        float tbx = gx0 + (float)(s_pin_sel % 3) * (bw + gap);
        float tby = gy0 + (float)(s_pin_sel / 3) * (bh + gap);
        ui_glide_rect_ex(&s_pin_gx, &s_pin_gy, &s_pin_gw, &s_pin_gh, tbx, tby, bw, bh, 28.0f);
        ui_theme_draw_focus_overlay(s_pin_gx, s_pin_gy, s_pin_gw, s_pin_gh, false, &pal, anim_t);
    }
    unsigned int foc_fg = ui_theme_focus_text_color(&pal);
    for (int i = 0; i < 12; i++) {
        float bx = gx0 + (float)(i % 3) * (bw + gap);
        float by = gy0 + (float)(i / 3) * (bh + gap);
        bool sel = (s_pin_sel == i);
        int fsz = (i == 9 || i == 11) ? 14 : 18;
        int lw = gfx_text_width(klbls[i], fsz);
        gfx_draw_text(floorf(bx + (bw - (float)lw) * 0.5f + 0.5f),
                      floorf(GFX_TEXT_MID(by + bh * 0.5f, fsz) + 0.5f),
                      fsz, ui_alpha_mul(sel ? foc_fg : pal.ink_primary, anim_t), klbls[i]);
    }

    vita2d_texture *f_ics[3] = { g_ui_assets.btn_x, g_ui_assets.btn_square, g_ui_assets.btn_o };
    const char *f_lbs[3] = { lang_get(LK_Select), "Del", mskin_o_label() };
    ui_theme_draw_modal_footer(mx, my, mw, mh, f_ics, f_lbs, 3, &pal, anim_t);
}
