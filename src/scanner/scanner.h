#ifndef MODERNFLOW_SCANNER_SCANNER_H
#define MODERNFLOW_SCANNER_SCANNER_H

#include "core/types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ScanProgressCb)(int done, int total, const char *status_text);

void scanner_run_full_scan(ScanProgressCb progress_cb);
bool scanner_quick_detect_new_vita_apps(void);
bool scanner_get_inserted_cartridge_id(char *out_id, int max_len);
void scanner_poll_cartridge(void);

/* Re-evaluates cover & background paths for a single entry */
void scanner_resolve_artwork_paths(GameEntry *g);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_SCANNER_SCANNER_H */
