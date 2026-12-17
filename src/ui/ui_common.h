#ifndef MODERNFLOW_UI_COMMON_H
#define MODERNFLOW_UI_COMMON_H

#include "core/types.h"
#include "core/config.h"
#include <vita2d.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SET_IC_THEME = 0,
    SET_IC_ARTWORK,
    SET_IC_CATEGORIES,
    SET_IC_LANGUAGE,
    SET_IC_SCANNING,
    SET_IC_SEARCH,
    SET_IC_SOUNDS,
    SET_IC_ABOUT,
    SET_IC_OTHER,
    SET_IC_HEART,
    SET_IC_FILTER,
    SET_IC_RANDOM,
    SET_IC_SORT,
    SET_IC_SORT_UP,
    SET_IC_SORT_DOWN,
    SET_IC_COUNT
} SettingIconId;

typedef enum {
    NSW_CAT_RING = 0,
    NSW_CAT_CUBE,
    NSW_CAT_CROWN,
    NSW_CAT_DIAMOND,
    NSW_CAT_CYLINDER,
    NSW_CAT_DICE1,
    NSW_CAT_DICE2,
    NSW_CAT_DICE3,
    NSW_CAT_DICE4,
    NSW_CAT_DICE5,
    NSW_CAT_DICE6,
    NSW_CAT_SETTINGS,
    NSW_CAT_ICON_COUNT
} NswCatIconId;

typedef struct {
    vita2d_texture *btn_x;
    vita2d_texture *btn_select;
    vita2d_texture *btn_start;
    vita2d_texture *btn_o;
    vita2d_texture *btn_square;
    vita2d_texture *btn_triangle;
    vita2d_texture *btn_l;
    vita2d_texture *btn_r;
    vita2d_texture *cat_l;
    vita2d_texture *cat_r;
    vita2d_texture *bat;
    vita2d_texture *bat_ch;
    vita2d_texture *bat_deck;
    vita2d_texture *wifi;
    vita2d_texture *wifi_deck;
    vita2d_texture *fav_small;
    vita2d_texture *fav_large_on;
    vita2d_texture *fav_large_off;
    vita2d_texture *hidden_small;
    vita2d_texture *hidden_large;
    vita2d_texture *compat[4]; /* 0=unknown, 1=verified, 2=playable, 3=unsupported */
    vita2d_texture *user;
    vita2d_texture *user_circle;
    vita2d_texture *user_avatar; /* user_circle36.png */
    vita2d_texture *xish_avatar;
    vita2d_texture *xish_search;
    vita2d_texture *xish_gear;
    vita2d_texture *xish_grid;
    vita2d_texture *xish_lib;
    vita2d_texture *nsw_logo;
    vita2d_texture *xish_logo;
    vita2d_texture *nsw_eshop;
    vita2d_texture *nsw_grid_icon;
    vita2d_texture *nsw_grid_controller;
    vita2d_texture *nsw_grid_l_badge;
    vita2d_texture *nsw_grid_r_badge;
    vita2d_texture *nsw_cat_shadow;
    vita2d_texture *nsw_cat_ring_hl;
    vita2d_texture *nsw_cat[NSW_CAT_ICON_COUNT][2]; /* [id][0=light, 1=dark] */
    vita2d_texture *ps5_lib_bg;
    vita2d_texture *ps5_lib_icon;
    vita2d_texture *lib_glyph;
    vita2d_texture *mf_ic_exit;
    vita2d_texture *fb_file;
    vita2d_texture *fb_folder_closed;
    vita2d_texture *fb_folder_open;
    vita2d_texture *square;
    vita2d_texture *square_check;
    vita2d_texture *cart_off;
    vita2d_texture *cart_on;
    vita2d_texture *setting_icon[SET_IC_COUNT];
    vita2d_texture *shade_tl;
    vita2d_texture *shade_tr;
    vita2d_texture *shade_bl;
    vita2d_texture *shade_br;
    vita2d_texture *sh_wg_l;
    vita2d_texture *sh_wg_r;
    vita2d_texture *floor_img;
    vita2d_texture *footer_grad;
    vita2d_texture *noimg;
    vita2d_texture *default_bg;
    vita2d_texture *opt_heart_on;
    vita2d_texture *opt_heart_off;
    vita2d_texture *opt_compat;
    vita2d_texture *opt_rename;
    vita2d_texture *opt_hide;
    vita2d_texture *opt_folder;
    vita2d_texture *opt_core;
    vita2d_texture *opt_trash;
    vita2d_texture *badge_new_excl;
} UiAssets;

extern UiAssets g_ui_assets;

typedef struct {
    bool active;
    int view;
    bool direct;
    float base;
    float scroll;
    float k, mu, v0, A, mk, t_s, x_end, lag;
    int N, done, dir;
    float t;
    float interval;
} UiFlingState;

typedef struct {
    int x0, y0, x1, y1;
    int val;
} UiHitRect;

typedef struct {
    uint32_t frame;

    /* Shared carousel scroll & category tracking */
    float scroll;
    float target;
    int prev_p;
    int scroll_cat;
    int scroll_total;
    int settle;
    int last_p;
    int last_cat;
    const GameEntry *last_bg_file;
    int bg_dir;

    /* PSish / Shared Grid state */
    int focus;            /* 0 = carousel, 1 = recent row */
    int rsel;             /* 1-based recent index */
    int top;              /* 0 = none, 1..5 = top bar focus */
    bool lib;             /* PS5 Game Library virtual tile focused */
    float lib_t;          /* 0..1 peek animation */
    bool lib_ret;
    bool grid_mode;
    float gt;             /* 0..1 grid transition */
    int gt_dir;           /* -1, 0, +1 */
    bool gt_peek;
    int grid_p;
    int grid_scroll;      /* first visible row (0-based) */
    float dk_scroll_pos;  /* smooth vertical scroll row */
    bool gtab;            /* grid tabs focused */
    int gtab_i;           /* 0-based tab index */
    int tab_scroll;       /* first visible tab index */
    bool grid_lib_focus;
    float hdr_a;

    /* DECKish state */
    int steam_tab;        /* 1=Recent, 2=Favs, 3=Homebrews, 4=SysApps */
    int steam_focus;      /* 0=Recent hero row, 1=Categories row */
    int steam_rsel;       /* 1-based */
    int steam_roff;
    float steam_hoff;
    float steam_ha;
    int steam_hz;
    float steam_hero_drop;
    float steam_yoff;
    float dk_tab_fade;
    float dk_hdr_dy;

    /* Xish state */
    int xbox_focus;       /* 0=carousel, 1=recent/cats */
    int xbox_rsel;
    float xbox_hoff;
    float xbox_ha;
    bool xg_side_focus;
    int xg_side_sel;
    bool xg_strip_focus;
    int xg_strip_sel;     /* 1..5 */

    /* NSWish & Cartridge state */
    int nsw_focus;        /* 0=carousel, 1=recents, 2=circle bar */
    int nsw_rsel;         /* 1-based recents index */
    int nsw_csel;         /* 0-based index into circle items */
    int nsw_csel_cat;
    int nsw_carousel_item; /* 1-based, total+1 = virtual All Software */
    int nsw_carousel_cat;
    int nsw_carousel_total;
    float nsw_hoff;
    float nsw_ha;
    float cart_scroll_vel;
    float cart_tilt;

    /* Store & Category quick overlay */
    bool store_open;
    float store_px;
    int store_item;
    bool store_cm;
    int store_cm_sel;
    int store_cm_top;

    /* Intro / Veils */
    bool ps5_intro_active;
    bool ps5_intro_rev_set;
    bool ps5_intro_is_cat;
    uint32_t ps5_intro_frame0;
    uint32_t ps5_intro_rev_frame;
    float dk_veil_t;
    int dk_veil_dir;
    float nsw_veil_t;
    int nsw_veil_dir;
    float xish_veil_t;
    int xish_veil_dir;

    /* Fling & Touch */
    UiFlingState fling;
    bool touch_down;
    int touch_mode;       /* 0=none, 1='h', 2='v', 3='sb' */
    float touch_sx, touch_sy;
    float touch_lx, touch_ly;
    float touch_vx, touch_vy;
    bool touch_moved;
    uint32_t touch_down_ms;

    /* Recorded hitboxes from last draw frame */
    UiHitRect tile_hits[32];
    int tile_hit_count;
    UiHitRect recent_hits[16];
    int recent_hit_count;
    UiHitRect tab_hits[64];
    int tab_hit_count;
    UiHitRect cat_hits[64];
    int cat_hit_count;
    UiHitRect pill_hits[16];
    UiHitRect grid_hits[64];
    int grid_hit_count;
    UiHitRect layout_btn_hit;
    UiHitRect top_search_hit;
    UiHitRect top_gear_hit;
    UiHitRect top_cat_hit;
    UiHitRect top_store_hit;
    UiHitRect top_files_hit;
    int sb_x0, sb_x1, sb_y0, sb_y1;
    int sb_max_row, sb_rows_vis;
} UiViewState;

extern UiViewState g_ui;

void ui_common_init(void);
void ui_common_shutdown(void);
void ui_ensure_view_assets(int view_style);
void ui_ensure_menu_assets(void);
void ui_ensure_compat_assets(void);
void ui_common_refresh_button_icons(void);
void ui_common_begin_frame(void);

/* Background & wallpaper management */
void ui_apply_view_wallpaper(void);
const char *ui_resolve_game_bg_path(const GameEntry *g, char *buf, size_t max_len);
const char *ui_resolve_game_logo_path(const GameEntry *g, char *buf, size_t max_len);
/* Fast RAM-cached logo, background & wide cover path lookups (zero per-frame disk stats); returns "" if none */
const char *ui_get_cached_logo_path(const GameEntry *g);
const char *ui_get_cached_bg_path(const GameEntry *g);
const char *ui_get_cached_wide_cover_path(const GameEntry *g);
const char *ui_get_effective_bg_path(const GameEntry *g);
const char *ui_get_deckish_enlarged_path(const GameEntry *g);
const char *ui_resolve_art_source_preview(const GameEntry *g, int kind, int src, int cover_shape, char *buf, size_t max_len);
void ui_preload_nearby_art(const GameList *list, int sel_idx, int cover_shape, bool wrap);
bool ui_is_fast_scrolling(void);
float ui_intro_dt(void);
void ui_boot_preload(void);
void ui_boot_preload_async(void);
bool ui_boot_wait_update(void);
void ui_draw_zoom_tex(vita2d_texture *tex, float ox, float oy, float k, unsigned int fill, bool do_fill);
void ui_free_mask(vita2d_texture **t);
void ui_mask_add_span(float *cov, int tw, float x1, float x2, int S);
bool ui_boot_anim_done(void);
bool ui_boot_must_ready(void);
bool ui_boot_preload_done(void);
void ui_boot_wait_draw(void);
void ui_category_preloader_tick(void);
void ui_invalidate_logo_cache(void);
void ui_invalidate_art_caches(void);
void ui_sync_audio_mode(void);
void ui_bg_request_crossfade(void);
void ui_draw_background(const GameEntry *focused_game, float darken_alpha);
void ui_draw_corner_vignette(void);
void ui_shade_ps5(void);

/* Exact view colors matching index.lua */
unsigned int ui_fade_color(unsigned int c, float k);
unsigned int ui_ps5_panel_col(int idx);
unsigned int ui_ps5_psish_panel_col(int idx);
unsigned int ui_ps5_hl_idx(int idx, uint8_t a);
unsigned int ui_ps5_hl(uint8_t a);
unsigned int ui_steam_accent(uint8_t a);
unsigned int ui_steam_hl(uint8_t a);
unsigned int ui_xbox_accent(uint8_t a);
unsigned int ui_xbox_hl(uint8_t a);
extern bool g_ui_cover_subpixel; /* true: draw covers without pixel snapping */
unsigned int ui_nsw_accent(uint8_t a);
unsigned int ui_nsw_theme(uint8_t a);
unsigned int ui_nsw_hl(uint8_t a);
unsigned int ui_nsw_panel(void);
bool         ui_nsw_is_light(void);
void         ui_nsw_draw_card_icon(float x, float y);
const char  *ui_hl_label(int idx);

/* Legacy/generic skin color helpers */
unsigned int ui_theme_color(uint8_t alpha);
unsigned int ui_panel_color(uint8_t alpha);
unsigned int ui_highlight_color(uint8_t alpha);
unsigned int ui_text_primary(void);
unsigned int ui_text_muted(void);

/* Sprite-based anti-aliased rounded rects, outlines & rounded covers */
void ui_ps5_round_rect(float x1, float y1, float x2, float y2, int r, unsigned int color);
void ui_mf_outline(float ix, float iy, float dw, float dh, int cr, unsigned int color, int thick, int gap);
void ui_mf_cover_outline(float ix, float iy, float dw, float dh, int cr, unsigned int color, int thick, int gap);
void ui_cover_shape_bounds(float x, float y, float w, float h, int iw, int ih, int shape,
                           float *ox, float *oy, float *ow, float *oh);
int  ui_cover_radius(float w, float h);
float ui_cover_size_mul(void);
float ui_focus_zoom_mul(void);
void ui_no_connection_popup(void);
void ui_draw_cover_with_shape(const vita2d_texture *tex, float x, float y, float w, float h, int shape, unsigned int tint);
void ui_draw_cover_rounded(const vita2d_texture *tex, float x, float y, float w, float h,
                           int shape, int r, bool coarse, unsigned int tint);
void ui_draw_skeleton_cover(float x, float y, float w, float h, int cr, float alpha);
void ui_draw_cover_shine(float x, float y, float w, float h, int cr, float alpha);

/* Shared cover tile drawing (fallback / menus) */
void ui_draw_cover_tile(const GameEntry *g, float x, float y, float w, float h,
                        bool selected, bool draw_reflection, bool draw_badges, float alpha);
void ui_apply_uv_crop(int iw, int ih, const CartLabelCrop *crop, float *sx, float *sy, float *sw, float *sh);
void ui_draw_cover_with_shape_ex(const vita2d_texture *tex, float x, float y, float w, float h,
                                 int shape, const CartLabelCrop *crop, unsigned int tint);
void ui_draw_cover_rounded_ex(const vita2d_texture *tex, float x, float y, float w, float h,
                              int shape, int r, bool coarse, const CartLabelCrop *crop, unsigned int tint);
void ui_draw_cropped_tex(const vita2d_texture *tex, float x, float y, float w, float h,
                         const CartLabelCrop *crop, unsigned int tint);

/* Pills & system icons matching index.lua */
void ui_draw_compat_pill(float ix, float iy, float dw, float dh, const GameEntry *g, uint8_t alpha);
void ui_draw_fav_pill(float ix, float iy, float dw, float dh, const GameEntry *g, uint8_t alpha, const char *corner);
void ui_draw_new_badge(float ix, float iy, float dw, float dh, const GameEntry *g, float alpha);
void ui_ps5_track_new_game_view(const GameEntry *focused, bool force_clear);
bool ui_focus_game_by_new_key(const char *new_key);
bool ui_open_game_details(const GameEntry *g);
vita2d_texture *ui_compat_sys_icon(int app_type);
vita2d_texture *ui_nsw_sys_icon(int cat);
void ui_compat_draw(float x, float y, float size, int status, unsigned int color);
const char *ui_compat_label(int status);

/* Status bars */
void ui_format_time(char *out, int max_len);
void ui_draw_dk_top_status(float dy);
void ui_draw_ps5_top_status(float he, float hdy);
void ui_draw_footer_hint(float x, float y, vita2d_texture *icon, const char *label, unsigned int col);

/* Category navigation & search */
void ui_select_category(int showcat);
void ui_step_category(int dir);
void ui_jump_alpha(int dir); /* Down + L / R */
bool ui_open_search(void);
bool ui_clear_search(void);
extern bool g_dk_search_focus;
void ui_open_random_game(void);
bool ui_launch_default_app(const char *kind);
bool ui_launch_default_app_at(const char *kind, float ax0, float ay0, float ax1, float ay1, bool right_flyout); /* "store" / "files" */

/* Fling & glide physics */
void ui_fling_reset(void);
void ui_fling_release(int view, int focus);
void ui_fling_tick(int seq_total);

/* Shared PS5 intro easing (L16347-L16380) */
float ui_ps5_ie(float delay, float dur, bool full);
float ui_ps5_tile_off(float x);

/* Micro-interaction animation helpers */
float ui_ease_out_cubic(float t);
float ui_ease_in_out_cubic(float t);
float ui_rubber_band(float over, float limit);
unsigned int ui_alpha_mul(unsigned int col, float alpha);
bool ui_hint_is_pressed(const vita2d_texture *icon);
float ui_press_scale(bool active);
void ui_glide_rect(float *sx, float *sy, float *sw, float *sh, float tx, float ty, float tw, float th);

/* Music playback manager */
void ui_music_scan_and_start(void);
void ui_music_tick(void);

/* Resolves square cover (icon2_path) when shape==2 if available, else icon_path */
const char *ui_game_cover_path(const GameEntry *g, int shape);
const char *ui_game_cart_art_path(const GameEntry *g);
const char *ui_game_cart_label_path(const GameEntry *g, const CartLabelCrop *crop);

/* Artwork downloader & cache purge (mode: 0=All, 1=Covers, 2=Backgrounds, 3=Logos, 4=Extra, 6=Cartridge Art) */
bool ui_download_game_all(GameEntry *g);
bool ui_download_game_cover(GameEntry *g);
bool ui_download_game_bg(GameEntry *g);
bool ui_download_game_extra_wallpapers(GameEntry *g);
bool ui_download_game_logo(GameEntry *g);
bool ui_download_game_cart(GameEntry *g);
void ui_download_all_missing_artwork(int mode);
/* If no SteamGridDB key is set, asks the user to set one now (camera scan or manual entry).
   Returns true when a key is set afterwards. */
bool ui_ensure_sgdb_api_key(void);
void ui_purge_all_artwork(void);

/* Live scan progress callback */
void ui_render_scan_progress(int done, int total, const char *status_text);
void ui_render_download_wait(const char *status_text);
void ui_dl_progress_item(int base, int total, const char *name);
void ui_dl_progress_end(void);
void ui_dl_set_cancelable(bool c);
bool ui_dl_was_cancelled(void);
void ui_set_initial_setup_mode(bool on);
void ui_show_initial_boot_splash(void);
void ui_show_boot_background(void);
void ui_run_initial_artwork_setup(void);

/* Common view switcher */
bool ui_handle_global_game_actions(void);

/* Active view entry points */
void ui_views_reset_for_style_change(void);

/* Cartridge (Socket) theme palette */
typedef struct {
    bool is_dark;
    unsigned int bg;            /* --bg-color */
    uint8_t pat_r, pat_g, pat_b;/* --pat-rgb */
    unsigned int ink_primary;   /* --ink-primary */
    unsigned int ink_muted;     /* --ink-muted */
    unsigned int pill_bg;       /* --pill-bg */
    unsigned int pill_text;     /* --pill-text */
    unsigned int surface_bg;    /* --surface-bg (opaque / high-alpha card) */
    unsigned int surface_alt;   /* subtle alt surface / input / track */
    unsigned int surface_border;/* --surface-border */
    unsigned int backdrop;      /* modal backdrop dim */
} CartThemePalette;

void ui_cart_palette(CartThemePalette *out);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_UI_COMMON_H */
