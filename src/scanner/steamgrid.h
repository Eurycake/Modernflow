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

#define MF_SGDB_KEY_FILE MF_DATA_DIR "/steamgriddb_key.txt"

/* Reads the configured SteamGridDB API key from ux0:/data/ModernFlow/steamgriddb_key.txt */
bool sgdb_get_api_key(char *out, size_t max_len);

/* Saves (or clears if empty) the SteamGridDB API key */
bool sgdb_set_api_key(const char *key);

/* True when a non-empty API key is configured */
bool sgdb_has_api_key(void);

/* Verifies a SteamGridDB API key against the API (requires Wi-Fi) */
bool sgdb_test_api_key(const char *api_key);

/* Fallback downloads from regular HexFlow / Libretro artwork repos (no SteamGridDB key required) */
bool sgdb_download_fallback_cover(GameEntry *g);
bool sgdb_download_fallback_bg(GameEntry *g);

/* Downloads BOTH portrait (600x900) and square (512x512/1024x1024) covers from SteamGridDB
   into g->cover_path_local (saving portrait as <title>.png/.jpg and square as <title>_sq.png/.jpg).
   Returns true if at least one cover was downloaded; if false, caller falls back to app art. */
bool sgdb_download_cover(GameEntry *g);

/* Downloads a wide hero background from SteamGridDB into g->snap_path_local.
   Returns true on success; if false, caller falls back to app LiveArea bg.png / pic0.png. */
bool sgdb_download_hero(GameEntry *g);

/* Downloads up to 5 hero & wide wallpaper variants from SteamGridDB. */
bool sgdb_download_extra_wallpapers(GameEntry *g);

/* Downloads a transparent game title logo PNG from SteamGridDB into MF_LOGOS_DIR/<system>/.
   Returns true on success; if false, UI keeps the text title label. */
bool sgdb_download_logo(GameEntry *g);

/* Downloads any combination of covers, hero background, and title logo in a single
   App ID / SteamGridDB lookup pass. Returns true if at least one requested asset succeeded. */
bool sgdb_download_all(GameEntry *g, bool want_cover, bool want_bg, bool want_logo);
bool sgdb_download_all_ex(GameEntry *g, bool want_cover, bool want_bg, bool want_logo, bool include_extra_wallpapers);

/* Downloads physical cartridge / disc art from LaunchBox GamesDB (no API key required) as <title>_cart.png/.jpg */
bool sgdb_download_cart_art(GameEntry *g);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_SCANNER_STEAMGRID_H */
