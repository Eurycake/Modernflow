#ifndef MODERNFLOW_ASYNC_TEX_H
#define MODERNFLOW_ASYNC_TEX_H
#include <vita2d.h>
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
void async_tex_init(size_t max_vram_bytes);
void async_tex_shutdown(void);
void async_tex_bump_generation(void);
vita2d_texture *async_tex_request(const char *path);
void async_tex_preload(const char *path);
vita2d_texture *async_tex_get_cached(const char *path);
bool async_tex_is_failed(const char *path);
void async_tex_set_burst(bool on);
bool async_tex_is_burst(void);
void async_tex_set_defer_requests(bool on);
void async_tex_clear_preload_queue(void);
void async_tex_set_chunk_bake(bool on);
void async_tex_tick_ex(int max_uploads_per_frame, size_t max_bytes_per_frame);
void async_tex_evict_path(const char *path);
void async_tex_clear_all(void);
int  async_tex_pending_count(void);
size_t async_tex_vram_used(void);
size_t async_tex_vram_max(void);
uint8_t *async_tex_decode_rgba(const char *path, uint32_t *out_w, uint32_t *out_h);
uint8_t *async_tex_decode_rgba_mem(const uint8_t *buf, size_t sz, uint32_t max_w, uint32_t max_h,
                                   uint32_t *out_w, uint32_t *out_h);
#ifdef __cplusplus
}
#endif
#endif
