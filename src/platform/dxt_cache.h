#ifndef MODERNFLOW_DXT_CACHE_H
#define MODERNFLOW_DXT_CACHE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <vita2d.h>

#ifdef __cplusplus
extern "C" {
#endif

void dxt_cache_init(void);
void dxt_cache_set_skip_bg(bool skip);
bool dxt_cache_get_skip_bg(void);
bool dxt_cache_is_bg_path(const char *path);
bool dxt_cache_eligible_path(const char *path);
uint8_t *dxt_cache_load(const char *src_path, uint32_t *out_w, uint32_t *out_h, size_t *out_bytes);
bool dxt_cache_save_from_rgba(const char *src_path, const uint8_t *rgba, uint32_t w, uint32_t h);
vita2d_texture *dxt_cache_create_texture(uint32_t w, uint32_t h, const uint8_t *swizzled_dxt1, size_t bytes);
void dxt_cache_invalidate(const char *src_path);
void dxt_cache_clear_all(void);
void dxt_cache_drop_if_stale(const char *src_path);
bool dxt_cache_has_entry(const char *src_path);
int dxt_cache_count_entries(void);

#ifdef __cplusplus
}
#endif

#endif
