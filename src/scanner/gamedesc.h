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

/* Non-blocking lookup: checks RAM cache -> disk cache -> queues async Wikipedia fetch
   (no API key, no login) if Wi-Fi is connected. Returns current state and fills out_buf
   when GDESC_READY. */
GameDescState gamedesc_get(const GameEntry *g, char *out_buf, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_SCANNER_GAMEDESC_H */
