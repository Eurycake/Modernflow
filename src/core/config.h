#ifndef MODERNFLOW_CORE_CONFIG_H
#define MODERNFLOW_CORE_CONFIG_H

#include "core/types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const uint8_t COLOR_WHEEL_RGB[MF_COLOR_WHEEL_COUNT][3];
extern const char *COLOR_WHEEL_NAMES[MF_COLOR_WHEEL_COUNT];

void config_init(void);
void config_theme_defaults(AppConfig *cfg);
void config_reset_theme(void);
void config_load(void);
void config_save(void);

int  config_active_view_theme_color(void);
int  config_active_view_panel_color(void);
int  config_active_view_highlight_color(void);
void config_set_active_view_panel_color(int val);
void config_set_active_view_highlight_color(int val);
void config_advance_active_view_theme_color(void);
unsigned int config_color_wheel_rgba(int idx, uint8_t alpha);

void config_load_username(void);
void config_save_username(void);
void config_load_default_apps(void);
void config_save_default_apps(void);

/* Compatibility tags (compat.dat) */
void config_load_compat(void);
void config_save_compat(void);
int  config_compat_get(const GameEntry *g);
void config_compat_cycle(GameEntry *g);

/* Category & collection visibility */
void config_load_hidden_categories(void);
void config_save_hidden_categories(void);
bool config_is_category_visible(int showcat);
void config_set_category_visible(int showcat, bool visible);

void config_load_hidden_collections(void);
void config_save_hidden_collections(void);
bool config_is_collection_visible(int col_idx);
void config_set_collection_visible(int col_idx, bool visible);

/* Favorites (favorites.dat) */
void config_load_favorites(void);
void config_save_favorites(void);
bool config_is_favorite(const char *name);
void config_set_favorite(const char *name, bool fav);

/* Overrides (overrides.dat: per-game category override to any supported app_type 0..47, or -1 for Default) */
void config_load_overrides(void);
int  config_get_override_apptype(const char *name); /* -1 = Default, 0..47 = target app_type */
void config_set_override_apptype(const char *name, int app_type);

/* Per-game cartridge color override (cart_colors.dat: 0 = Default, 1..16 = preset) */
void config_load_cart_colors(void);
void config_save_cart_colors(void);
int  config_cart_color_get(const GameEntry *g);
void config_cart_color_set(const GameEntry *g, int color_idx);

/* Per-game artwork crop & pan override (cart_crops.dat) */
enum {
    ART_CROP_CART     = 0,
    ART_CROP_PORTRAIT = 1,
    ART_CROP_SQUARE   = 2,
    ART_CROP_ENLARGED = 3,
    ART_CROP_BG       = 4,
    ART_CROP_LOGO     = 5,
    ART_CROP_COUNT    = 6
};

typedef struct {
    float   zoom;     /* 1.0f = default (0.5f..4.0f) */
    float   off_x;    /* UV horizontal offset (-0.75f..0.75f) */
    float   off_y;    /* UV vertical offset (-0.75f..0.75f) */
    uint8_t fit_fill; /* 0 = Stretch/Default, 1 = Auto-Fill (aspect-correct crop) */
    uint8_t art_src;  /* 0 = Square (Default), 1 = Portrait, 2 = Cart/Disc (LaunchBox), 3 = Enlarged */
} CartLabelCrop;

void config_load_cart_crops(void);
void config_save_cart_crops(void);
bool config_art_crop_get(const GameEntry *g, int crop_kind, CartLabelCrop *out);
void config_art_crop_set(const GameEntry *g, int crop_kind, const CartLabelCrop *crop);
static inline bool config_cart_crop_get(const GameEntry *g, CartLabelCrop *out) {
    return config_art_crop_get(g, ART_CROP_CART, out);
}
static inline void config_cart_crop_set(const GameEntry *g, const CartLabelCrop *crop) {
    config_art_crop_set(g, ART_CROP_CART, crop);
}

/* Per-game "Show Info in Main Screen" (info_hidden.dat lists games with info hidden) */
bool config_show_info_get(const GameEntry *g);
void config_show_info_toggle(const GameEntry *g);

/* Newly installed game detection & unread badge tracking (known_games.dat / new_games.dat / whats_new.dat) */
void config_load_new_games(void);
void config_make_game_new_key(const GameEntry *g, char *out, size_t max_len);
bool config_sync_new_games_after_scan(char *out_first_new_key, size_t max_len);
bool config_is_game_new(const GameEntry *g);
void config_mark_game_seen(const GameEntry *g);
void config_mark_game_seen_key(const char *key);
bool config_has_whats_new(void);
int  config_get_whats_new_games(GameList *out);

/* Per-game artwork source overrides (art_sources.dat: kind 0=cover, 1=bg, 2=logo) */
void config_load_art_sources(void);
void config_save_art_sources(void);
int  config_get_art_source(const char *game_id, int kind);
void config_set_art_source(const char *game_id, int kind, int src);
const char *config_art_source_name(int src);

/* Wallpapers */
void config_scan_wallpapers(void);

/* Backups */
bool config_backup_data(void);
bool config_restore_data(void);
bool config_delete_all_data(void);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_CORE_CONFIG_H */
