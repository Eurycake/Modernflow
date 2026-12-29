#ifndef MODERNFLOW_CORE_RETROFLOW_IMPORT_H
#define MODERNFLOW_CORE_RETROFLOW_IMPORT_H
#include "core/types.h"
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
bool rf_is_installed(void);
bool rf_find_cover(const GameEntry *g, char *out, size_t max_len);
bool rf_find_bg(const GameEntry *g, char *out, size_t max_len);
bool ra_find_local_thumb(const GameEntry *g, bool is_snap, char *out, size_t max_len);
void rf_clear_dir_cache(void);
int  rf_import_data(char *summary, size_t cap);
int  rf_copy_art_to_modernflow(void);
#ifdef __cplusplus
}
#endif
#endif
