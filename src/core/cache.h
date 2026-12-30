#ifndef MODERNFLOW_CORE_CACHE_H
#define MODERNFLOW_CORE_CACHE_H
#include "core/types.h"
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
void cache_init(void);
void cache_shutdown(void);
bool cache_native_exists(void);
bool cache_load_all(void);
void cache_prefetch_start(void);
extern unsigned long cache_prefetch_ms;
bool cache_save_all(void);
void cache_load_recently_played(void);
void cache_rebuild_recently_played(void);
void cache_save_recently_played(void);
void cache_push_recently_played(const GameEntry *g);
void cache_remove_from_recently_played(const GameEntry *g);
void cache_load_renamed_games(void);
void cache_set_renamed_game(const GameEntry *g, const char *new_title);
void cache_set_renamed_game_deferred(const GameEntry *g, const char *new_title);
void cache_flush_renamed_games(void);
void cache_load_hidden_games(void);
void cache_set_hidden_game(GameEntry *g, bool hidden);
void cache_apply_category_override(const GameEntry *g, int target_apptype);
void cache_remove_game_everywhere(const GameEntry *g);
void cache_load_collections(void);
void cache_save_collections_manifest(void);
void cache_save_collection(int col_idx);
int  cache_create_collection(const char *display_name);
const char *cache_original_title(const GameEntry *g);
const char *cache_art_title(const GameEntry *g);
int64_t cache_get_game_size(const GameEntry *g);
void cache_set_game_size(const GameEntry *g, int64_t bytes);
void cache_remove_game_size(const GameEntry *g);
void cache_format_size(int64_t bytes, char *out, size_t max_len);
void cache_rename_collection(int col_idx, const char *new_name);
void cache_delete_collection(int col_idx);
void cache_add_to_collection(int col_idx, const GameEntry *g);
void cache_add_to_collection_deferred(int col_idx, const GameEntry *g);
void cache_remove_from_collection(int col_idx, const GameEntry *g);
bool cache_is_in_collection(int col_idx, const GameEntry *g);
void cache_toggle_favorite(GameEntry *g);
void cache_migrate_game_key(int app_type, const char *old_name, const char *new_name);
void cache_rebuild_all_and_favorites(void);
void cache_rebuild_active_list(void);
GameList *cache_get_raw_category_list(int showcat);
#ifdef __cplusplus
}
#endif
#endif
