#ifndef MODERNFLOW_DXT_CACHE_H
#define MODERNFLOW_DXT_CACHE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <vita2d.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize CACHE/dxt1 directory on startup. */
void dxt_cache_init(void);

/* Skip DXT1 disk caching for BACKGROUNDS/ so full 32-bit RGBA is used. */
void dxt_cache_set_skip_bg(bool skip);
bool dxt_cache_get_skip_bg(void);
bool dxt_cache_is_bg_path(const char *path);

/* True if this image path is eligible for DXT1 disk caching (COVERS/ or BACKGROUNDS/, not LOGOS/). */
bool dxt_cache_eligible_path(const char *path);

/* True if an RGBA buffer is fully opaque (safe for DXT1 without losing smooth alpha). */

/*
 * Fast raw-syscall read of a cached swizzled DXT1 file.
 * Verifies magic, version, and source file size.
 * Returns malloc'd swizzled DXT1 block bytes on hit, NULL on miss.
 */
/* True if the sharded .mfd cache file exists (single stat, no header read or source stat). */

uint8_t *dxt_cache_load(const char *src_path, uint32_t *out_w, uint32_t *out_h, size_t *out_bytes);

/*
 * Compress an opaque RGBA buffer to swizzled DXT1 and atomically write to CACHE/dxt1/.
 * Intended to be called from a low-priority idle background worker.
 * Returns true on success.
 */
bool dxt_cache_save_from_rgba(const char *src_path, const uint8_t *rgba, uint32_t w, uint32_t h);

/*
 * Create a vita2d_texture backed by SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR using USER_RW
 * mapped memory (4 KB aligned, avoiding 256 KB CDRAM padding waste).
 * Copies `bytes` of swizzled DXT1 block data into the texture.
 */
vita2d_texture *dxt_cache_create_texture(uint32_t w, uint32_t h, const uint8_t *swizzled_dxt1, size_t bytes);

/* Delete the cached DXT1 file for src_path (and its ?lr variant if any). */
void dxt_cache_invalidate(const char *src_path);

/* Delete all cached DXT1 files in CACHE/dxt1/. */
void dxt_cache_clear_all(void);
void dxt_cache_drop_if_stale(const char *src_path);

/* Quick check whether a cache file already exists for src_path (no decode). */
bool dxt_cache_has_entry(const char *src_path);

/* Count how many .mfd files currently exist in CACHE/dxt1/. */
int dxt_cache_count_entries(void);

#ifdef __cplusplus
}
#endif

#endif
