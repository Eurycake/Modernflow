#ifndef MODERNFLOW_SCANNER_STEAMGRID_H
#define MODERNFLOW_SCANNER_STEAMGRID_H
#include "core/types.h"
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef void (*SgdbStageCb)(const char *what, int idx, int count);
void sgdb_set_stage_cb(SgdbStageCb cb);
void sgdb_set_search_override(const char *title);
void sgdb_set_platform_override(const char *platform_text, bool active);
const char *sgdb_resolve_platform_fuzzy(const char *input);
const char *sgdb_platform_short_name(int app_type);
#define MF_SGDB_KEY_FILE MF_DATA_DIR "/steamgriddb_key.txt"
bool sgdb_get_api_key(char *out, size_t max_len);
bool sgdb_set_api_key(const char *key);
bool sgdb_has_api_key(void);
bool sgdb_test_api_key(const char *api_key);
bool sgdb_download_fallback_cover(GameEntry *g);
bool sgdb_download_fallback_bg(GameEntry *g);
bool sgdb_download_cover(GameEntry *g);
bool sgdb_download_hero(GameEntry *g);
bool sgdb_download_extra_wallpapers(GameEntry *g);
bool sgdb_download_logo(GameEntry *g);
bool sgdb_download_all(GameEntry *g, bool want_cover, bool want_bg, bool want_logo);
bool sgdb_download_all_ex(GameEntry *g, bool want_cover, bool want_bg, bool want_logo, bool include_extra_wallpapers);
bool sgdb_download_cart_art(GameEntry *g);
#ifdef __cplusplus
}
#endif
#endif
