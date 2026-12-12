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

/* Bumps generation (cancels pending queued loads from prior category/view) */
void async_tex_bump_generation(void);

/* Request texture load (high priority, top of LIFO stack); returns immediately if cached */
vita2d_texture *async_tex_request(const char *path);

/* Queue low-priority background preload (bottom of stack; never preempts visible requests) */
void async_tex_preload(const char *path);

/* Synchronously check cache without queueing */
vita2d_texture *async_tex_get_cached(const char *path);
bool async_tex_is_failed(const char *path);

/* Call once per frame on main thread to upload decoded textures to GPU */
void async_tex_tick(int max_uploads_per_frame);
void async_tex_set_burst(bool on);
bool async_tex_is_burst(void);
void async_tex_tick_ex(int max_uploads_per_frame, size_t max_bytes_per_frame);

void async_tex_evict_path(const char *path);
void async_tex_clear_all(void);
int  async_tex_pending_count(void);
size_t async_tex_vram_used(void);
size_t async_tex_vram_max(void);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_ASYNC_TEX_H */
