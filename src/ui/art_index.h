#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "core/types.h"
bool art_index_get(int kind, int shape, int src, const GameEntry *g, char *out, size_t max);
void art_index_put(int kind, int shape, int src, const GameEntry *g, const char *path);
void art_index_save(void);
void art_index_rescan(void);
void art_index_forget(const GameEntry *g);
void art_index_forget_batch(GameEntry *const *games, int count);
void art_index_mark_stale(void);
