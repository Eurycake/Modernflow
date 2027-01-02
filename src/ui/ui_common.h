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
    vita2d_texture *compat[4];
    vita2d_texture *user;
    vita2d_texture *user_circle;
    vita2d_texture *user_avatar;
    vita2d_texture *xish_avatar;
    vita2d_texture *xish_search;
    vita2d_texture *xish_gear;
    vita2d_texture *xish_grid;
    vita2d_texture *xish_lib;
    vita2d_texture *nsw_logo;
    vita2d_texture *xish_logo;
    vita2d_texture *nsw_eshop;
    vita2d_texture *nsw_album;
    vita2d_texture *nsw_grid_icon;
    vita2d_texture *nsw_grid_controller;
    vita2d_texture *nsw_grid_l_badge;
    vita2d_texture *nsw_grid_r_badge;
    vita2d_texture *nsw_cat_shadow;
    vita2d_texture *nsw_cat_ring_hl;
    vita2d_texture *nsw_cat[NSW_CAT_ICON_COUNT][2];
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
    int focus;
    int rsel;
    int top;
    bool lib;
    float lib_t;
    bool lib_ret;
    bool grid_mode;
    float gt;
    int gt_dir;
    bool gt_peek;
    int grid_p;
    int grid_scroll;
    float dk_scroll_pos;
    bool gtab;
    int gtab_i;
    int tab_scroll;
    bool grid_lib_focus;
    float hdr_a;
    int steam_tab;
    int steam_focus;
    int steam_rsel;
    int steam_roff;
    float steam_hoff;
    float steam_ha;
    int steam_hz;
    float steam_hero_drop;
    float steam_yoff;
    float dk_tab_fade;
    float dk_hdr_dy;
    int xbox_focus;
    int xbox_rsel;
    float xbox_hoff;
    float xbox_ha;
    bool xg_side_focus;
    int xg_side_sel;
    bool xg_strip_focus;
    int xg_strip_sel;
    int nsw_focus;
    int nsw_rsel;
    int nsw_csel;
    int nsw_csel_cat;
    int nsw_carousel_item;
    int nsw_carousel_cat;
    int nsw_carousel_total;
    float nsw_hoff;
    float nsw_ha;
    float cart_scroll_vel;
    float cart_tilt;
    bool store_open;
    float store_px;
    int store_item;
    bool store_cm;
    int store_cm_sel;
    int store_cm_top;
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
    UiFlingState fling;
    bool touch_down;
    int touch_mode;
    float touch_sx, touch_sy;
    float touch_lx, touch_ly;
    float touch_vx, touch_vy;
    bool touch_moved;
    uint32_t touch_down_ms;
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
    UiHitRect top_media_hit;
    int sb_x0, sb_x1, sb_y0, sb_y1;
    int sb_max_row, sb_rows_vis;
} UiViewState;
extern UiViewState g_ui;
void ui_common_init(void);
void ui_common_shutdown(void);
void ui_ensure_view_assets(int view_style);
void ui_ensure_menu_assets(void);
void ui_ensure_view_icons(void);
void ui_ensure_compat_assets(void);
void ui_common_refresh_button_icons(void);
void ui_common_begin_frame(void);
void ui_apply_view_wallpaper(void);
const char *ui_resolve_game_bg_path(const GameEntry *g, char *buf, size_t max_len);
const char *ui_resolve_game_logo_path(const GameEntry *g, char *buf, size_t max_len);
const char *ui_get_cached_logo_path(const GameEntry *g);
const char *ui_get_cached_wide_cover_path(const GameEntry *g);
const char *ui_get_effective_bg_path(const GameEntry *g);
const char *ui_get_deckish_enlarged_path(const GameEntry *g);
const char *ui_hd_tex_key(const char *path, char *buf, size_t max_len);
const char *ui_resolve_art_source_preview(const GameEntry *g, int kind, int src, int cover_shape, char *buf, size_t max_len);
bool ui_is_fast_scrolling(void);
float ui_intro_dt(void);
void ui_boot_preload(void);
void ui_boot_preload_async(void);
void ui_batch_preload_check(void (*draw_view_cb)(void));
bool ui_boot_wait_update(void);
void ui_draw_zoom_tex(vita2d_texture *tex, float ox, float oy, float k, unsigned int fill, bool do_fill);
void ui_free_mask(vita2d_texture **t);
void ui_mask_add_span(float *cov, int tw, float x1, float x2, int S);
bool ui_boot_anim_done(void);
bool ui_boot_loading(void);
void ui_set_no_resolve(bool on);
void ui_set_resolve_budget(int max_per_frame);
bool ui_boot_must_ready(void);
void ui_boot_wait_draw(void);
void ui_category_preloader_tick(void);
void ui_invalidate_logo_cache(void);
void ui_invalidate_art_caches(void);
void ui_sync_audio_mode(void);
void ui_bg_request_crossfade(void);
void ui_draw_background(const GameEntry *focused_game, float darken_alpha);
void ui_draw_corner_vignette(void);
void ui_shade_ps5(void);
unsigned int ui_fade_color(unsigned int c, float k);
unsigned int ui_ps5_panel_col(int idx);
unsigned int ui_ps5_hl_idx(int idx, uint8_t a);
unsigned int ui_ps5_hl(uint8_t a);
unsigned int ui_steam_accent(uint8_t a);
unsigned int ui_steam_hl(uint8_t a);
unsigned int ui_xbox_accent(uint8_t a);
unsigned int ui_xbox_hl(uint8_t a);
extern bool g_ui_cover_subpixel;
unsigned int ui_nsw_accent(uint8_t a);
unsigned int ui_nsw_theme(uint8_t a);
unsigned int ui_nsw_hl(uint8_t a);
unsigned int ui_nsw_panel(void);
bool         ui_nsw_is_light(void);
void         ui_nsw_draw_card_icon(float x, float y);
const char  *ui_hl_label(int idx);
unsigned int ui_theme_color(uint8_t alpha);
unsigned int ui_panel_color(uint8_t alpha);
unsigned int ui_text_primary(void);
unsigned int ui_text_muted(void);
void ui_ps5_round_rect(float x1, float y1, float x2, float y2, int r, unsigned int color);
void ui_mf_outline(float ix, float iy, float dw, float dh, int cr, unsigned int color, int thick, int gap);
void ui_mf_cover_outline(float ix, float iy, float dw, float dh, int cr, unsigned int color, int thick, int gap);
void ui_cover_shape_bounds(float x, float y, float w, float h, int iw, int ih, int shape,
                           float *ox, float *oy, float *ow, float *oh);
int  ui_cover_radius(float w, float h);
float ui_cover_size_mul(void);
float ui_focus_zoom_mul(void);
typedef struct {
    bool is_light;
    unsigned int backdrop;
    unsigned int shadow;
    unsigned int border;
    unsigned int panel;
    unsigned int surface;
    unsigned int divider;
    unsigned int ink_primary;
    unsigned int ink_muted;
    unsigned int sel_border;
    unsigned int sel_fill;
    unsigned int sel_text;
    unsigned int accent;
    unsigned int warn_bg;
    unsigned int warn_text;
    int radius;
} UiPopupPalette;
#define UI_DIM_PAD_X        24.0f
#define UI_DIM_PAD_Y        24.0f
#define UI_DIM_PAD_IN       16.0f
#define UI_DIM_GAP_SM        8.0f
#define UI_DIM_GAP_MD       16.0f
#define UI_DIM_HDR_H        56.0f
#define UI_DIM_HDR_SUB_H    76.0f
#define UI_DIM_FOOT_H       48.0f
#define UI_DIM_CTRL_H       44.0f
#define UI_DIM_ROW2_H       52.0f

int ui_concentric_radius(int outer_r, float inset, int min_r);
bool ui_modal_uses_bottom_bar(void);
void ui_popup_palette(UiPopupPalette *out);
unsigned int ui_contrast_fg(unsigned int bg_rgba);
float ui_theme_open_anim(uint64_t open_ms, float *out_sc, float *out_dy);
float ui_btn_hint_icon_width(const vita2d_texture *ic, float h);
void ui_draw_btn_hint_icon(const vita2d_texture *ic, float x, float y, float h,
                           unsigned int ink_col, unsigned int bg_col, float alpha);
void ui_theme_draw_modal_panel(float px, float py, float pw, float ph, const UiPopupPalette *p, float alpha);
void ui_theme_draw_modal_header(float px, float py, float pw, const char *title, const char *subtitle,
                                const UiPopupPalette *p, float alpha);
void ui_theme_draw_item_bg(float x, float y, float w, float h, bool is_action_btn,
                           const UiPopupPalette *p, float alpha);
void ui_theme_draw_focus_overlay(float x, float y, float w, float h, bool is_action_btn,
                                 const UiPopupPalette *p, float alpha);
unsigned int ui_theme_focus_text_color(const UiPopupPalette *p);
void ui_theme_draw_modal_footer(float px, float py, float pw, float ph,
                                vita2d_texture *const *icons, const char *const *labels,
                                int count, const UiPopupPalette *p, float alpha);
void ui_draw_pill_hint_bar(float cx, float pill_y, float pill_h,
                           vita2d_texture *const *icons, const char *const *labels,
                           int count, const UiPopupPalette *p, float alpha);
void ui_themed_alert(const char *title, const char *msg);
bool ui_themed_confirm(const char *title, const char *msg, const char *opt0, const char *opt1);
int  ui_pick_art_sources_popup(int *mask_io);
int  ui_dl_error_prompt(const char *game_title, const char *reason, bool is_batch, bool is_404,
                        const char *disable_src_name);
void ui_no_connection_popup(void);
void ui_draw_cover_with_shape(const vita2d_texture *tex, float x, float y, float w, float h, int shape, unsigned int tint);
void ui_draw_skeleton_cover(float x, float y, float w, float h, int cr, float alpha);
void ui_draw_cover_shine(float x, float y, float w, float h, int cr, float alpha);
void ui_apply_uv_crop(int iw, int ih, const CartLabelCrop *crop, float *sx, float *sy, float *sw, float *sh);
void ui_draw_cover_with_shape_ex(const vita2d_texture *tex, float x, float y, float w, float h,
                                 int shape, const CartLabelCrop *crop, unsigned int tint);
void ui_draw_cover_rounded_ex(const vita2d_texture *tex, float x, float y, float w, float h,
                              int shape, int r, bool coarse, const CartLabelCrop *crop, unsigned int tint);
void ui_draw_cover_rounded_game(const GameEntry *g, const vita2d_texture *tex, float x, float y, float w, float h,
                                int shape, int r, bool coarse, int crop_kind, unsigned int tint);
void ui_draw_cropped_tex(const vita2d_texture *tex, float x, float y, float w, float h,
                         const CartLabelCrop *crop, unsigned int tint);
void ui_draw_logo_cropped(const GameEntry *g, const vita2d_texture *tex, float x, float y, float w, float h, unsigned int tint);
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
void ui_format_time(char *out, int max_len);
void ui_draw_dk_top_status(float dy);
void ui_draw_media_icon(float cx, float cy, float size, unsigned int col);
void ui_draw_ps5_top_status(float he, float hdy);
void ui_select_category(int showcat);
void ui_step_category(int dir);
void ui_jump_alpha(int dir);
bool ui_open_search(void);
bool ui_clear_search(void);
extern bool g_dk_search_focus;
void ui_open_random_game(void);
bool ui_launch_default_app(const char *kind);
bool ui_launch_default_app_at(const char *kind, float ax0, float ay0, float ax1, float ay1, bool right_flyout);
void ui_fling_reset(void);
void ui_fling_release(int view, int focus);
void ui_fling_tick(int seq_total);
float ui_ps5_ie(float delay, float dur, bool full);
float ui_ps5_tile_off(float x);
float ui_ease_out_cubic(float t);
float ui_ease_in_out_cubic(float t);
unsigned int ui_alpha_mul(unsigned int col, float alpha);
bool ui_hint_is_pressed(const vita2d_texture *icon);
float ui_press_scale(bool active);
float ui_glide_alpha(float speed);
void ui_glide_rect_ex(float *sx, float *sy, float *sw, float *sh,
                      float tx, float ty, float tw, float th, float speed);
void ui_glide_rect(float *sx, float *sy, float *sw, float *sh, float tx, float ty, float tw, float th);
void ui_music_scan_and_start(void);
void ui_music_tick(void);
const char *ui_game_cover_path(const GameEntry *g, int shape);
const char *ui_game_cart_art_path(const GameEntry *g);
const char *ui_game_cart_label_path(const GameEntry *g, const CartLabelCrop *crop);
const char *ui_game_cart_label_tex(const GameEntry *g, const CartLabelCrop *crop);
bool ui_download_game_extra_wallpapers(GameEntry *g);
bool ui_download_game_logo(GameEntry *g);
bool ui_download_game_cart(GameEntry *g);
void ui_download_all_missing_artwork(int mode);
void ui_download_missing_artwork_for_cat(int mode, int cat);
void ui_download_missing_artwork_for_cats(int mode, const int *cats, int n_cats);
bool ui_ensure_sgdb_api_key(void);
void ui_purge_all_artwork(void);
void ui_build_fast_cache(void);
void ui_maybe_prompt_fast_cache(void);
void ui_render_scan_progress(int done, int total, const char *status_text);
void ui_dl_progress_item(int base, int total, const char *name);
void ui_dl_progress_item_label(int base, int total, const char *name, const char *label);
void ui_dl_progress_end(void);
void ui_dl_set_cancelable(bool c);
bool ui_dl_was_cancelled(void);
void ui_set_initial_setup_mode(bool on);
void ui_show_initial_boot_splash(void);
void ui_boot_cover_bg(void);
void ui_show_boot_background(void);
void ui_run_initial_artwork_setup(void);
void ui_views_reset_for_style_change(void);
typedef struct {
    bool is_dark;
    unsigned int bg;
    uint8_t pat_r, pat_g, pat_b;
    unsigned int ink_primary;
    unsigned int ink_muted;
    unsigned int pill_bg;
    unsigned int pill_text;
    unsigned int surface_bg;
    unsigned int surface_alt;
    unsigned int surface_border;
    unsigned int backdrop;
} CartThemePalette;
void ui_cart_palette(CartThemePalette *out);
void ui_hidden_open_request(void);
void ui_hidden_pin_set_flow(void);
void ui_hidden_pin_change_flow(void);
void ui_hidden_pin_remove_flow(void);
bool ui_hidden_exit_if_active(void);
bool ui_hidden_update(void);
void ui_hidden_draw(void);
#ifdef __cplusplus
}
#endif
void ui_jump_alpha(int dir);
bool ui_launch_default_app_at(const char *kind, float ax0, float ay0, float ax1, float ay1, bool right_flyout);
#endif
