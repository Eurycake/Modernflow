#ifndef MODERNFLOW_UI_CAM_APIKEY_H
#define MODERNFLOW_UI_CAM_APIKEY_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

bool cam_scan_sgdb_api_key(char *out_key, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif
