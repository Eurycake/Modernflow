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
void mf_fold_accents_utf8(const char *src, char *dst, size_t max_len);
int mf_detect_region_tag(const char *title);
bool sgdb_get_api_key(char *out, size_t max_len);
bool sgdb_set_api_key(const char *key);
bool sgdb_reload_api_key_from_txt(char *found_path, size_t path_cap);
bool sgdb_has_api_key(void);
bool sgdb_test_api_key(const char *api_key);
bool sgdb_download_fallback_cover(GameEntry *g);
bool sgdb_download_fallback_bg(GameEntry *g);
bool sgdb_download_libretro_cover(GameEntry *g);
bool sgdb_download_launchbox_cover(GameEntry *g);
bool sgdb_download_extra_wallpapers(GameEntry *g);
bool sgdb_download_logo(GameEntry *g);
bool sgdb_download_all_ex(GameEntry *g, bool want_cover, bool want_bg, bool want_logo, bool include_extra_wallpapers);
bool sgdb_download_cart_art(GameEntry *g);
bool sgdb_download_sources_for_game(GameEntry *g, int mode, int source_mask, bool has_key,
                                    bool redownload, bool cart_replace, int *out_sources_hit);
typedef struct {
    int id;
    char name[128];
    int year;
    bool verified;
} SgdbGameCandidate;
typedef enum {
    ART_KIND_COVER = 0,
    ART_KIND_WIDE  = 1,
    ART_KIND_BG    = 2,
    ART_KIND_LOGO  = 3,
    ART_KIND_CART  = 4
} ArtCandidateKind;
typedef struct {
    ArtCandidateKind kind;
    int source_bit;
    char label[64];
    char thumb_url[512];
    char full_url[512];
    char alt_url[512];
    int width;
    int height;
    bool checked;
} ArtCandidate;
int sgdb_search_game_candidates(const char *term, int app_type, SgdbGameCandidate *out, int max_out);
int sgdb_collect_art_candidates(const GameEntry *g, int sgdb_game_id, int mode, int source_mask,
                                bool include_cart, const char *search_term, ArtCandidate *out, int max_out);
bool sgdb_apply_picked_candidates(GameEntry *g, const ArtCandidate *items, int count, int *out_hit_mask);
#ifdef __cplusplus
}
#endif
#endif
