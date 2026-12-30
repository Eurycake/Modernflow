#ifndef MODERNFLOW_SCANNER_SCANNER_H
#define MODERNFLOW_SCANNER_SCANNER_H
#include "core/types.h"
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef void (*ScanProgressCb)(int done, int total, const char *status_text);
void scanner_run_full_scan(ScanProgressCb progress_cb);
void scanner_scan_system(int app_type, const char *old_dir, ScanProgressCb progress_cb);
void scanner_scan_single_folder(int app_type, const char *dir_path, ScanProgressCb progress_cb);
void scanner_scan_auto_roots(const char *old_dir, ScanProgressCb progress_cb);
void scanner_remove_folder_entries(int app_type, const char *removed_dir);
bool scanner_quick_detect_new_vita_apps(void);
bool scanner_get_inserted_cartridge_id(char *out_id, int max_len);
void scanner_poll_cartridge(void);
void scanner_resolve_artwork_paths(GameEntry *g);
int  scanner_backfill_psp_disc_ids(void);
#ifdef __cplusplus
}
#endif
#endif
