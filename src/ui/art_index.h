#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "core/types.h"
/* Resolved art paths saved on the card, so they are not searched for again after a restart. */
bool art_index_get(int kind, int shape, int src, const GameEntry *g, char *out, size_t max);
void art_index_put(int kind, int shape, int src, const GameEntry *g, const char *path);
void art_index_save(void);
void art_index_rescan(void);
void art_index_forget(const GameEntry *g); /* this game's art changed */
bool art_index_complete(void);
void art_index_set_complete(void);
void art_index_mark_stale(void); /* art changed or rescan: forget all saved paths */
