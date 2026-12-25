#ifndef MODERNFLOW_SCANNER_GAMEDESC_H
#define MODERNFLOW_SCANNER_GAMEDESC_H
#include "core/types.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
    GDESC_NONE = 0,
    GDESC_LOADING,
    GDESC_READY,
    GDESC_UNAVAILABLE
} GameDescState;
void gamedesc_init(void);
void gamedesc_shutdown(void);
GameDescState gamedesc_get(const GameEntry *g, char *out_buf, size_t max_len);
#ifdef __cplusplus
}
#endif
bool gamedesc_peek(const GameEntry *g, char *out_buf, size_t max_len);
void gamedesc_preload(const GameEntry *g);
#endif
