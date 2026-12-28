#ifndef MODERNFLOW_UI_ART_PICKER_H
#define MODERNFLOW_UI_ART_PICKER_H
#include "core/types.h"
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* 1=downloaded, 0=none/fail, -1=cancel */
int ui_art_picker_run(GameEntry *g, int mode, int source_mask, bool has_key,
                      bool include_cart, const char *initial_query, int *out_hit_mask);
#ifdef __cplusplus
}
#endif
#endif
