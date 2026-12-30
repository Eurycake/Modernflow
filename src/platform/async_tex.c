#include "platform/async_tex.h"
#include "core/debug_log.h"
#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"
#include "platform/dxt_cache.h"
#include "core/types.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <png.h>
#include <jpeglib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MAX_TEX_CACHE    512
#define MAX_REQ_QUEUE    512
#define NUM_TEX_WORKERS  4
typedef struct {
    char path[512];
    uint32_t hash;
    vita2d_texture *tex;
    size_t vram_bytes;
    uint64_t last_used;
    bool failed;
} TexCacheSlot;
static uint32_t fnv1a_path(const char *s) {
    uint32_t h = 2166136261u;
    if (!s) return h;
    for (; *s; s++) {
        h ^= (uint8_t)*s;
        h *= 16777619u;
    }
    return h;
}
typedef struct {
    char path[512];
    uint32_t gen;
    uint8_t *rgba;
    uint32_t w;
    uint32_t h;
    size_t data_bytes;
    bool is_dxt1;
    bool decoded;
    bool failed;
} TexJob;
static TexCacheSlot s_cache[MAX_TEX_CACHE];
static size_t s_total_vram = 0;
static size_t s_max_vram = 85 * 1024 * 1024;
static uint64_t s_frame_tick = 1;
#define DEFER_FREE_MAX 64
static struct { vita2d_texture *tex; uint64_t retire_tick; } s_defer_free[DEFER_FREE_MAX];
static int s_defer_count = 0;
static void drain_deferred_frees(bool force_all) {
    if (s_defer_count <= 0) return;
    if (force_all) {
        debug_log_ram("gpu_stall: drain_deferred_frees force_all (%d textures, vram=%lu)",
                      s_defer_count, (unsigned long)s_total_vram);
        vita2d_wait_rendering_done();
    }
    int keep = 0;
    for (int i = 0; i < s_defer_count; i++) {
        if (force_all || s_frame_tick >= s_defer_free[i].retire_tick) {
            if (s_defer_free[i].tex) vita2d_free_texture(s_defer_free[i].tex);
        } else {
            s_defer_free[keep++] = s_defer_free[i];
        }
    }
    s_defer_count = keep;
}
static void defer_free_texture(vita2d_texture *t) {
    if (!t) return;
    if (s_defer_count >= DEFER_FREE_MAX) {
        drain_deferred_frees(true);
    }
    s_defer_free[s_defer_count].tex = t;
    s_defer_free[s_defer_count].retire_tick = s_frame_tick + 4;
    s_defer_count++;
}
static TexJob s_queue[MAX_REQ_QUEUE];
static int s_q_count = 0;
static TexJob s_pqueue[MAX_REQ_QUEUE];
static int s_pq_head = 0;
static int s_pq_tail = 0;
static int s_pq_count = 0;
static char s_in_flight[NUM_TEX_WORKERS][512];
static TexJob *s_done_list[MAX_REQ_QUEUE];
static int s_done_count = 0;
static volatile uint32_t s_generation = 1;
static volatile bool s_running = false;
static SceUID s_mutex = -1;
static SceUID s_sema = -1;
static SceUID s_threads[NUM_TEX_WORKERS];
typedef struct {
    const uint8_t *data;
    size_t size;
    size_t pos;
} PngMemReader;
static void png_mem_read_cb(png_structp png_ptr, png_bytep out, png_size_t count) {
    PngMemReader *r = (PngMemReader *)png_get_io_ptr(png_ptr);
    if (!r || r->pos + count > r->size) {
        png_error(png_ptr, "EOF");
        return;
    }
    memcpy(out, r->data + r->pos, count);
    r->pos += count;
}
static uint8_t *downsample_rgba_2x(uint8_t *rgba, uint32_t *io_w, uint32_t *io_h) {
    uint32_t w = *io_w, h = *io_h;
    uint32_t nw = w / 2, nh = h / 2;
    if (nw < 1 || nh < 1) return rgba;
    uint8_t *out = (uint8_t *)malloc((size_t)nw * (size_t)nh * 4);
    if (!out) return rgba;
    for (uint32_t y = 0; y < nh; y++) {
        const uint8_t *r0 = rgba + ((size_t)(y * 2) * w) * 4;
        const uint8_t *r1 = rgba + ((size_t)(y * 2 + 1) * w) * 4;
        uint8_t *dst = out + (size_t)y * nw * 4;
        for (uint32_t x = 0; x < nw; x++) {
            size_t o0 = (size_t)(x * 2) * 4;
            size_t o1 = o0 + 4;
            dst[x * 4 + 0] = (uint8_t)(((uint32_t)r0[o0 + 0] + r0[o1 + 0] + r1[o0 + 0] + r1[o1 + 0]) >> 2);
            dst[x * 4 + 1] = (uint8_t)(((uint32_t)r0[o0 + 1] + r0[o1 + 1] + r1[o0 + 1] + r1[o1 + 1]) >> 2);
            dst[x * 4 + 2] = (uint8_t)(((uint32_t)r0[o0 + 2] + r0[o1 + 2] + r1[o0 + 2] + r1[o1 + 2]) >> 2);
            dst[x * 4 + 3] = (uint8_t)(((uint32_t)r0[o0 + 3] + r0[o1 + 3] + r1[o0 + 3] + r1[o1 + 3]) >> 2);
        }
    }
    free(rgba);
    *io_w = nw;
    *io_h = nh;
    return out;
}
static uint8_t *decode_png_mem(const uint8_t *buf, size_t sz, uint32_t *out_w, uint32_t *out_h) {
    if (!buf || sz < 8 || png_sig_cmp(buf, 0, 8) != 0) return NULL;
    png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info_ptr = png_ptr ? png_create_info_struct(png_ptr) : NULL;
    if (!png_ptr || !info_ptr) {
        if (png_ptr) png_destroy_read_struct(&png_ptr, info_ptr ? &info_ptr : NULL, NULL);
        return NULL;
    }
    uint8_t *volatile pixels = NULL;
    png_bytep *volatile rows = NULL;
    if (setjmp(png_jmpbuf(png_ptr))) {
        free(rows);
        free(pixels);
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return NULL;
    }
    PngMemReader mr = { buf, sz, 8 };
    png_set_read_fn(png_ptr, &mr, png_mem_read_cb);
    png_set_sig_bytes(png_ptr, 8);
    png_read_info(png_ptr, info_ptr);
    png_uint_32 w = png_get_image_width(png_ptr, info_ptr);
    png_uint_32 h = png_get_image_height(png_ptr, info_ptr);
    png_byte color_type = png_get_color_type(png_ptr, info_ptr);
    png_byte bit_depth = png_get_bit_depth(png_ptr, info_ptr);
    if (w == 0 || h == 0 || w > 2048 || h > 2048) {
        longjmp(png_jmpbuf(png_ptr), 1);
    }
    bool has_trns = (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS) != 0);
    if (bit_depth == 16) png_set_strip_16(png_ptr);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png_ptr);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png_ptr);
    if (has_trns) png_set_tRNS_to_alpha(png_ptr);
    if (!has_trns && (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_PALETTE))
        png_set_filler(png_ptr, 0xFF, PNG_FILLER_AFTER);
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png_ptr);
    png_set_interlace_handling(png_ptr);
    png_read_update_info(png_ptr, info_ptr);
    if (png_get_rowbytes(png_ptr, info_ptr) != (size_t)w * 4) {
        longjmp(png_jmpbuf(png_ptr), 1);
    }
    pixels = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!pixels) longjmp(png_jmpbuf(png_ptr), 1);
    rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rows) { free(pixels); pixels = NULL; longjmp(png_jmpbuf(png_ptr), 1); }
    for (png_uint_32 y = 0; y < h; y++) rows[y] = pixels + (size_t)y * w * 4;
    png_read_image(png_ptr, rows);
    free(rows);
    rows = NULL;
    png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
    *out_w = w;
    *out_h = h;
    return pixels;
}
typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf env;
} JpegErr;
static void jpeg_err_exit(j_common_ptr cinfo) {
    JpegErr *e = (JpegErr *)cinfo->err;
    longjmp(e->env, 1);
}
static uint8_t *decode_jpeg_mem(const uint8_t *buf, size_t sz, uint32_t max_w, uint32_t max_h,
                                uint32_t *out_w, uint32_t *out_h) {
    if (!buf || sz < 4 || buf[0] != 0xFF || buf[1] != 0xD8) return NULL;
    struct jpeg_decompress_struct cinfo;
    JpegErr jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpeg_err_exit;
    uint8_t *volatile pixels = NULL;
    if (setjmp(jerr.env)) {
        free(pixels);
        jpeg_destroy_decompress(&cinfo);
        return NULL;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, buf, (unsigned long)sz);
    jpeg_read_header(&cinfo, TRUE);
    cinfo.out_color_space = JCS_EXT_RGBA;
    cinfo.dct_method = JDCT_IFAST;
    uint32_t denom = 1;
    if (cinfo.image_width > 2048 || cinfo.image_height > 2048) {
        while (denom < 8 && ((cinfo.image_width / denom) > 2048 || (cinfo.image_height / denom) > 2048)) {
            denom *= 2;
        }
    }
    if (max_w > 0 && max_h > 0) {
        while (denom < 8 &&
               (cinfo.image_width / (denom * 2)) >= max_w &&
               (cinfo.image_height / (denom * 2)) >= max_h) {
            denom *= 2;
        }
    }
    if (denom > 1) {
        cinfo.scale_num = 1;
        cinfo.scale_denom = denom;
    }
    jpeg_start_decompress(&cinfo);
    uint32_t w = cinfo.output_width;
    uint32_t h = cinfo.output_height;
    if (w == 0 || h == 0 || w > 2048 || h > 2048 || cinfo.output_components != 4) {
        longjmp(jerr.env, 1);
    }
    pixels = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!pixels) longjmp(jerr.env, 1);
    while (cinfo.output_scanline < h) {
        JSAMPROW row = pixels + (size_t)cinfo.output_scanline * w * 4;
        jpeg_read_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    *out_w = w;
    *out_h = h;
    return pixels;
}
static uint8_t *trim_transparent_rgba(uint8_t *rgba, uint32_t *io_w, uint32_t *io_h) {
    if (!rgba || !io_w || !io_h) return rgba;
    uint32_t w = *io_w, h = *io_h;
    if (w < 4 || h < 4) return rgba;
    uint32_t min_x = w, max_x = 0, min_y = h, max_y = 0;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = rgba + (size_t)y * w * 4;
        for (uint32_t x = 0; x < w; x++) {
            if (row[x * 4 + 3] > 20) {
                if (x < min_x) min_x = x;
                if (x > max_x) max_x = x;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (min_x > max_x || min_y > max_y) return rgba;
    if (min_x > 0) min_x--;
    if (min_y > 0) min_y--;
    if (max_x + 1 < w) max_x++;
    if (max_y + 1 < h) max_y++;
    uint32_t nw = max_x - min_x + 1;
    uint32_t nh = max_y - min_y + 1;
    if (nw == w && nh == h) return rgba;
    uint8_t *cropped = (uint8_t *)malloc((size_t)nw * (size_t)nh * 4);
    if (!cropped) return rgba;
    for (uint32_t y = 0; y < nh; y++) {
        memcpy(cropped + (size_t)y * nw * 4,
               rgba + ((size_t)(min_y + y) * w + min_x) * 4,
               (size_t)nw * 4);
    }
    free(rgba);
    *io_w = nw;
    *io_h = nh;
    return cropped;
}
static uint8_t *decode_image_file(const char *path, uint32_t *out_w, uint32_t *out_h) {
    char clean[512];
    bool lowres = false;
    bool force_hd = false;
    size_t plen = path ? strlen(path) : 0;
    if (plen > 3 && plen < sizeof(clean) && memcmp(path + plen - 3, "?lr", 3) == 0) {
        memcpy(clean, path, plen - 3);
        clean[plen - 3] = '\0';
        path = clean;
        lowres = true;
    } else if (plen > 3 && plen < sizeof(clean) && memcmp(path + plen - 3, "?hd", 3) == 0) {
        memcpy(clean, path, plen - 3);
        clean[plen - 3] = '\0';
        path = clean;
        force_hd = true;
    }
    size_t sz = 0;
    uint8_t *buf = (uint8_t *)sys_read_file_all(path, &sz);
    if (!buf || sz < 8) {
        free(buf);
        return NULL;
    }
    bool is_logo = (path && (strncmp(path, MF_LOGOS_DIR, strlen(MF_LOGOS_DIR)) == 0 ||
                             strstr(path, "/LOGOS/") != NULL));
    bool is_wide = (path && strstr(path, "_wide.") != NULL);
    bool is_cover = !is_wide && (path && (strncmp(path, MF_COVERS_DIR, strlen(MF_COVERS_DIR)) == 0 ||
                                          strstr(path, "/COVERS/") != NULL));
    bool is_bg_hd = force_hd || (dxt_cache_get_skip_bg() && dxt_cache_is_bg_path(path));
    uint32_t cap_w = lowres ? 192 : (is_bg_hd ? 1920 : (is_cover ? 512 : 960));
    uint32_t cap_h = lowres ? 192 : (is_bg_hd ? 1080 : (is_cover ? 512 : 544));
    uint8_t *rgba = NULL;
    if (buf[0] == 0xFF && buf[1] == 0xD8) {
        rgba = decode_jpeg_mem(buf, sz, cap_w, cap_h, out_w, out_h);
    } else if (buf[0] == 0x89 && buf[1] == 0x50 && buf[2] == 0x4E && buf[3] == 0x47) {
        rgba = decode_png_mem(buf, sz, out_w, out_h);
        if (rgba) {
            for (int pass = 0; pass < 2; pass++) {
                bool over_hw = (*out_w > 2048 || *out_h > 2048);
                bool can_half = !is_logo && ((*out_w / 2) * 100 >= cap_w * 95 && (*out_h / 2) * 100 >= cap_h * 95);
                if (!over_hw && !can_half) break;
                rgba = downsample_rgba_2x(rgba, out_w, out_h);
            }
        }
    }
    free(buf);
    if (rgba && is_logo) {
        rgba = trim_transparent_rgba(rgba, out_w, out_h);
    }
    return rgba;
}
static volatile bool s_burst = false;
static volatile bool s_defer_new_req = false;
static volatile bool s_chunk_bake = false;
void async_tex_set_defer_requests(bool on) { s_defer_new_req = on; }
void async_tex_clear_preload_queue(void) {
    if (s_mutex < 0) return;
    sceKernelLockMutex(s_mutex, 1, NULL);
    s_pq_head = 0;
    s_pq_tail = 0;
    s_pq_count = 0;
    sceKernelUnlockMutex(s_mutex, 1);
}
void async_tex_set_chunk_bake(bool on) { s_chunk_bake = on; }
volatile uint32_t g_tex_read_us = 0;
static int async_worker(SceSize args, void *argp) {
    int wid = (args >= sizeof(int) && argp) ? *(int *)argp : 0;
    if (wid < 0 || wid >= NUM_TEX_WORKERS) wid = 0;
    while (s_running) {
        sceKernelWaitSema(s_sema, 1, NULL);
        if (!s_running) break;
        TexJob job;
        bool has_job = false;
        sceKernelLockMutex(s_mutex, 1, NULL);
        if (s_q_count > 0) {
            job = s_queue[--s_q_count];
            snprintf(s_in_flight[wid], sizeof(s_in_flight[wid]), "%s", job.path);
            has_job = true;
        } else if (s_pq_count > 0) {
            job = s_pqueue[s_pq_head];
            s_pq_head = (s_pq_head + 1) % MAX_REQ_QUEUE;
            s_pq_count--;
            snprintf(s_in_flight[wid], sizeof(s_in_flight[wid]), "%s", job.path);
            has_job = true;
        }
        sceKernelUnlockMutex(s_mutex, 1);
        if (!has_job) continue;
        if (job.gen != s_generation) {
            sceKernelLockMutex(s_mutex, 1, NULL);
            s_in_flight[wid][0] = '\0';
            sceKernelUnlockMutex(s_mutex, 1);
            continue;
        }
        uint32_t w = 0, h = 0;
        size_t dbytes = 0;
        bool is_dxt1 = false;
        uint64_t rd0 = sceKernelGetProcessTimeWide();
        size_t jlen = strlen(job.path);
        bool req_hd = (jlen > 3 && memcmp(job.path + jlen - 3, "?hd", 3) == 0);
        uint8_t *rgba = req_hd ? NULL : dxt_cache_load(job.path, &w, &h, &dbytes);
        if (rgba) {
            is_dxt1 = true;
        } else {
            rgba = decode_image_file(job.path, &w, &h);
            if (!req_hd && rgba && s_chunk_bake && dxt_cache_eligible_path(job.path)) {
                if (dxt_cache_save_from_rgba(job.path, rgba, w, h)) {
                    uint8_t *dxt = dxt_cache_load(job.path, &w, &h, &dbytes);
                    if (dxt) {
                        free(rgba);
                        rgba = dxt;
                        is_dxt1 = true;
                    }
                }
            }
        }
        if (s_chunk_bake) __sync_add_and_fetch(&g_tex_read_us, (uint32_t)(sceKernelGetProcessTimeWide() - rd0));
        if (job.gen != s_generation) {
            free(rgba);
            sceKernelLockMutex(s_mutex, 1, NULL);
            s_in_flight[wid][0] = '\0';
            sceKernelUnlockMutex(s_mutex, 1);
            continue;
        }
        TexJob *done = (TexJob *)malloc(sizeof(TexJob));
        if (!done) {
            free(rgba);
            sceKernelLockMutex(s_mutex, 1, NULL);
            s_in_flight[wid][0] = '\0';
            sceKernelUnlockMutex(s_mutex, 1);
            continue;
        }
        *done = job;
        done->rgba = rgba;
        done->w = w;
        done->h = h;
        done->data_bytes = dbytes;
        done->is_dxt1 = is_dxt1;
        done->decoded = (rgba != NULL);
        done->failed = (rgba == NULL);
        sceKernelLockMutex(s_mutex, 1, NULL);
        if (s_done_count < MAX_REQ_QUEUE && done->gen == s_generation) {
            s_done_list[s_done_count++] = done;
        } else {
            free(done->rgba);
            free(done);
        }
        s_in_flight[wid][0] = '\0';
        sceKernelUnlockMutex(s_mutex, 1);
    }
    return 0;
}
void async_tex_init(size_t max_vram_bytes) {
    if (s_running) return;
    if (max_vram_bytes > 0) s_max_vram = max_vram_bytes;
    memset(s_cache, 0, sizeof(s_cache));
    memset(s_in_flight, 0, sizeof(s_in_flight));
    s_total_vram = 0;
    s_q_count = 0;
    s_pq_head = 0;
    s_pq_tail = 0;
    s_pq_count = 0;
    s_done_count = 0;
    s_generation = 1;
    s_running = true;
    s_mutex = sceKernelCreateMutex("mf_tex_mtx", 0, 0, NULL);
    s_sema = sceKernelCreateSema("mf_tex_sem", 0, 0, MAX_REQ_QUEUE * 2, NULL);
    dxt_cache_init();
    for (int i = 0; i < NUM_TEX_WORKERS; i++) {
        char tname[32];
        snprintf(tname, sizeof(tname), "mf_tex_w%d", i);
        int wid = i;
        s_threads[i] = sceKernelCreateThread(tname, async_worker, 0x10000108, 0x20000, 0, 0x00070000 /* all 3 app cores */, NULL);
        if (s_threads[i] >= 0) {
            sceKernelStartThread(s_threads[i], sizeof(wid), &wid);
        }
    }
}
void async_tex_shutdown(void) {
    if (!s_running) return;
    s_running = false;
    if (s_sema >= 0) sceKernelSignalSema(s_sema, NUM_TEX_WORKERS);
    for (int i = 0; i < NUM_TEX_WORKERS; i++) {
        if (s_threads[i] >= 0) {
            sceKernelWaitThreadEnd(s_threads[i], NULL, NULL);
            sceKernelDeleteThread(s_threads[i]);
            s_threads[i] = -1;
        }
    }
    async_tex_clear_all();
    if (s_sema >= 0) { sceKernelDeleteSema(s_sema); s_sema = -1; }
    if (s_mutex >= 0) { sceKernelDeleteMutex(s_mutex); s_mutex = -1; }
}
void async_tex_bump_generation(void) {
    sceKernelLockMutex(s_mutex, 1, NULL);
    s_generation++;
    s_q_count = 0;
    s_pq_head = 0;
    s_pq_tail = 0;
    s_pq_count = 0;
    for (int i = 0; i < s_done_count; i++) {
        free(s_done_list[i]->rgba);
        free(s_done_list[i]);
    }
    s_done_count = 0;
    sceKernelUnlockMutex(s_mutex, 1);
}
static void evict_lru_if_needed(size_t needed_bytes) {
    while (s_total_vram + needed_bytes > s_max_vram) {
        int victim = -1;
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < MAX_TEX_CACHE; i++) {
            if (s_cache[i].tex && s_cache[i].last_used < oldest) {
                oldest = s_cache[i].last_used;
                victim = i;
            }
        }
        if (victim < 0) break;
        defer_free_texture(s_cache[victim].tex);
        s_total_vram -= s_cache[victim].vram_bytes;
        memset(&s_cache[victim], 0, sizeof(TexCacheSlot));
    }
}
static int find_cache_slot(const char *path) {
    uint32_t h = fnv1a_path(path);
    for (int i = 0; i < MAX_TEX_CACHE; i++) {
        if (s_cache[i].path[0] && s_cache[i].hash == h && strcmp(s_cache[i].path, path) == 0) {
            return i;
        }
    }
    return -1;
}
static int alloc_cache_slot(void) {
    for (int i = 0; i < MAX_TEX_CACHE; i++) {
        if (!s_cache[i].path[0]) return i;
    }
    int victim = 0;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < MAX_TEX_CACHE; i++) {
        if (s_cache[i].last_used < oldest) {
            oldest = s_cache[i].last_used;
            victim = i;
        }
    }
    if (s_cache[victim].tex) {
        defer_free_texture(s_cache[victim].tex);
        s_total_vram -= s_cache[victim].vram_bytes;
    }
    memset(&s_cache[victim], 0, sizeof(TexCacheSlot));
    return victim;
}
static bool s_up_active_path(const char *path);
static bool is_inflight_or_done_locked(const char *path) {
    if (s_up_active_path(path)) return true;
    for (int w = 0; w < NUM_TEX_WORKERS; w++) {
        if (s_in_flight[w][0] && strcmp(s_in_flight[w], path) == 0) return true;
    }
    for (int i = 0; i < s_done_count; i++) {
        if (s_done_list[i] && strcmp(s_done_list[i]->path, path) == 0) return true;
    }
    return false;
}
vita2d_texture *async_tex_get_cached(const char *path) {
    if (!path || !path[0]) return NULL;
    int idx = find_cache_slot(path);
    if (idx >= 0) {
        s_cache[idx].last_used = s_frame_tick;
        return s_cache[idx].tex;
    }
    return NULL;
}
bool async_tex_is_failed(const char *path) {
    if (!path || !path[0]) return false;
    int idx = find_cache_slot(path);
    return (idx >= 0) ? s_cache[idx].failed : false;
}
vita2d_texture *async_tex_request(const char *path) {
    if (!path || !path[0]) return NULL;
    int idx = find_cache_slot(path);
    if (idx >= 0) {
        s_cache[idx].last_used = s_frame_tick;
        return s_cache[idx].tex;
    }
    if (s_defer_new_req) return NULL;
    sceKernelLockMutex(s_mutex, 1, NULL);
    if (is_inflight_or_done_locked(path)) {
        sceKernelUnlockMutex(s_mutex, 1);
        return NULL;
    }
    int found_q = -1;
    for (int i = 0; i < s_q_count; i++) {
        if (strcmp(s_queue[i].path, path) == 0) { found_q = i; break; }
    }
    if (found_q >= 0) {
        if (found_q < s_q_count - 1) {
            TexJob tmp = s_queue[found_q];
            memmove(&s_queue[found_q], &s_queue[found_q + 1], (size_t)(s_q_count - 1 - found_q) * sizeof(TexJob));
            s_queue[s_q_count - 1] = tmp;
        }
    } else {
        if (s_q_count >= MAX_REQ_QUEUE) {
            memmove(&s_queue[0], &s_queue[1], (size_t)(MAX_REQ_QUEUE - 1) * sizeof(TexJob));
            s_q_count = MAX_REQ_QUEUE - 1;
        }
        TexJob *j = &s_queue[s_q_count++];
        memset(j, 0, sizeof(*j));
        snprintf(j->path, sizeof(j->path), "%s", path);
        j->gen = s_generation;
            sceKernelSignalSema(s_sema, 1);
    }
    sceKernelUnlockMutex(s_mutex, 1);
    return NULL;
}
void async_tex_preload(const char *path) {
    if (!path || !path[0]) return;
    int idx = find_cache_slot(path);
    if (idx >= 0) {
        s_cache[idx].last_used = s_frame_tick;
        return;
    }
    sceKernelLockMutex(s_mutex, 1, NULL);
    if (s_pq_count >= MAX_REQ_QUEUE - 8 || is_inflight_or_done_locked(path)) {
        sceKernelUnlockMutex(s_mutex, 1);
        return;
    }
    for (int i = 0; i < s_q_count; i++) {
        if (strcmp(s_queue[i].path, path) == 0) {
            sceKernelUnlockMutex(s_mutex, 1);
            return;
        }
    }
    for (int i = 0; i < s_pq_count; i++) {
        int qi = (s_pq_head + i) % MAX_REQ_QUEUE;
        if (strcmp(s_pqueue[qi].path, path) == 0) {
            sceKernelUnlockMutex(s_mutex, 1);
            return;
        }
    }
    TexJob *j = &s_pqueue[s_pq_tail];
    memset(j, 0, sizeof(*j));
    snprintf(j->path, sizeof(j->path), "%s", path);
    j->gen = s_generation;
    s_pq_tail = (s_pq_tail + 1) % MAX_REQ_QUEUE;
    s_pq_count++;
    sceKernelSignalSema(s_sema, 1);
    sceKernelUnlockMutex(s_mutex, 1);
}
static struct { TexJob *job; vita2d_texture *tex; uint32_t row; size_t bytes; } s_up = { NULL, NULL, 0, 0 };
static void up_abort(void) {
    if (s_up.tex) { defer_free_texture(s_up.tex); }
    if (s_up.job) { free(s_up.job->rgba); free(s_up.job); }
    s_up.job = NULL; s_up.tex = NULL; s_up.row = 0; s_up.bytes = 0;
}
void async_tex_set_burst(bool on) { s_burst = on; }
bool async_tex_is_burst(void) { return s_burst; }
static bool s_up_active_path(const char *path) {
    if (!s_up.job) return false;
    return !path || strcmp(s_up.job->path, path) == 0;
}
void async_tex_tick_ex(int max_uploads_per_frame, size_t max_bytes_per_frame) {
    s_frame_tick++;
    drain_deferred_frees(false);
    if (max_uploads_per_frame <= 0) max_uploads_per_frame = 4;
    if (max_bytes_per_frame == 0) max_bytes_per_frame = 2 * 1024 * 1024;
    size_t slice = max_bytes_per_frame;
    if (!s_burst) {
        if (slice > 768 * 1024) slice = 768 * 1024;
        if (slice < 128 * 1024) slice = 128 * 1024;
    } else if (slice < 4 * 1024 * 1024) slice = 4 * 1024 * 1024;
    SceUInt64 t0 = sceKernelGetProcessTimeWide();
    SceUInt64 time_budget_us = s_burst ? 10000ULL : 6000ULL;
    size_t copied = 0;
    int finished = 0;
    while ((s_burst || finished < max_uploads_per_frame) && copied < slice) {
        if (copied > 0 && (sceKernelGetProcessTimeWide() - t0) >= time_budget_us) break;
        if (s_up.job && s_up.job->gen != s_generation) up_abort();
        if (!s_up.job) {
            TexJob *done = NULL;
            sceKernelLockMutex(s_mutex, 1, NULL);
            if (s_done_count > 0) {
                done = s_done_list[0];
                memmove(&s_done_list[0], &s_done_list[1], (size_t)(s_done_count - 1) * sizeof(TexJob *));
                s_done_count--;
            }
            sceKernelUnlockMutex(s_mutex, 1);
            if (!done) break;
            if (done->gen != s_generation || find_cache_slot(done->path) >= 0) {
                free(done->rgba); free(done);
                continue;
            }
            if (done->decoded && done->rgba && done->w > 0 && done->h > 0) {
                if (done->is_dxt1 && done->data_bytes > 0) {
                    evict_lru_if_needed(done->data_bytes);
                    vita2d_texture *tex = dxt_cache_create_texture(done->w, done->h, done->rgba, done->data_bytes);
                    if (tex) {
                        vita2d_texture_set_filters(tex, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
                        int slot = alloc_cache_slot();
                        snprintf(s_cache[slot].path, sizeof(s_cache[slot].path), "%s", done->path);
                        s_cache[slot].hash = fnv1a_path(done->path);
                        s_cache[slot].tex = tex;
                        s_cache[slot].vram_bytes = done->data_bytes;
                        s_cache[slot].last_used = s_frame_tick;
                        s_cache[slot].failed = false;
                        s_total_vram += done->data_bytes;
                        copied += done->data_bytes;
                        finished++;
                    }
                    free(done->rgba); free(done);
                    continue;
                }
                size_t bytes = (size_t)done->w * (size_t)done->h * 4;
                evict_lru_if_needed(bytes);
                vita2d_texture *tex = vita2d_create_empty_texture_format(done->w, done->h, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
                if (!tex) { free(done->rgba); free(done); continue; }
                s_up.job = done; s_up.tex = tex; s_up.row = 0; s_up.bytes = bytes;
            } else {
                int slot = alloc_cache_slot();
                snprintf(s_cache[slot].path, sizeof(s_cache[slot].path), "%s", done->path);
                s_cache[slot].hash = fnv1a_path(done->path);
                s_cache[slot].tex = NULL;
                s_cache[slot].vram_bytes = 0;
                s_cache[slot].last_used = s_frame_tick;
                s_cache[slot].failed = true;
                free(done->rgba); free(done);
                continue;
            }
        }
        uint8_t *dst = (uint8_t *)vita2d_texture_get_datap(s_up.tex);
        uint32_t stride = vita2d_texture_get_stride(s_up.tex);
        size_t rowb = (size_t)s_up.job->w * 4;
        while (s_up.row < s_up.job->h && copied < slice) {
            memcpy(dst + (size_t)s_up.row * stride, s_up.job->rgba + (size_t)s_up.row * rowb, rowb);
            s_up.row++;
            copied += rowb;
            if ((s_up.row & 15) == 0 && (sceKernelGetProcessTimeWide() - t0) >= time_budget_us) break;
        }
        if (s_up.row >= s_up.job->h) {
            vita2d_texture_set_filters(s_up.tex, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
            int slot = alloc_cache_slot();
            snprintf(s_cache[slot].path, sizeof(s_cache[slot].path), "%s", s_up.job->path);
            s_cache[slot].hash = fnv1a_path(s_up.job->path);
            s_cache[slot].tex = s_up.tex;
            s_cache[slot].vram_bytes = s_up.bytes;
            s_cache[slot].last_used = s_frame_tick;
            s_cache[slot].failed = false;
            s_total_vram += s_up.bytes;
            free(s_up.job->rgba); free(s_up.job);
            s_up.job = NULL; s_up.tex = NULL; s_up.row = 0; s_up.bytes = 0;
            finished++;
        }
    }
}
static void evict_exact_path(const char *path) {
    int idx = find_cache_slot(path);
    if (idx >= 0) {
        if (s_cache[idx].tex) {
            vita2d_wait_rendering_done();
            vita2d_free_texture(s_cache[idx].tex);
            s_total_vram -= s_cache[idx].vram_bytes;
        }
        memset(&s_cache[idx], 0, sizeof(TexCacheSlot));
    }
}
void async_tex_evict_path(const char *path) {
    if (!path || !path[0]) return;
    dxt_cache_invalidate(path);
    evict_exact_path(path);
    size_t plen = strlen(path);
    if (plen > 3 && memcmp(path + plen - 3, "?lr", 3) != 0 && plen + 4 < 520) {
        char lr[520];
        snprintf(lr, sizeof(lr), "%s?lr", path);
        evict_exact_path(lr);
    }
}
void async_tex_clear_all(void) {
    async_tex_bump_generation();
    bool waited = false;
    for (int i = 0; i < MAX_TEX_CACHE; i++) {
        if (s_cache[i].tex) {
            if (!waited) {
                vita2d_wait_rendering_done();
                waited = true;
            }
            vita2d_free_texture(s_cache[i].tex);
        }
        memset(&s_cache[i], 0, sizeof(TexCacheSlot));
    }
    s_total_vram = 0;
}
int async_tex_pending_count(void) {
    int n = 0;
    sceKernelLockMutex(s_mutex, 1, NULL);
    n = s_q_count + s_pq_count + s_done_count + (s_up_active_path(NULL) ? 1 : 0);
    for (int w = 0; w < NUM_TEX_WORKERS; w++) {
        if (s_in_flight[w][0]) n++;
    }
    sceKernelUnlockMutex(s_mutex, 1);
    return n;
}
size_t async_tex_vram_used(void) {
    return s_total_vram;
}
size_t async_tex_vram_max(void) {
    return s_max_vram;
}
uint8_t *async_tex_decode_rgba(const char *path, uint32_t *out_w, uint32_t *out_h) {
    if (!path || !path[0]) return NULL;
    return decode_image_file(path, out_w, out_h);
}
uint8_t *async_tex_decode_rgba_mem(const uint8_t *buf, size_t sz, uint32_t max_w, uint32_t max_h,
                                   uint32_t *out_w, uint32_t *out_h) {
    if (!buf || sz < 8 || !out_w || !out_h) return NULL;
    *out_w = 0;
    *out_h = 0;
    if (buf[0] == 0x89 && buf[1] == 0x50 && buf[2] == 0x4E && buf[3] == 0x47) {
        return decode_png_mem(buf, sz, out_w, out_h);
    }
    if (buf[0] == 0xFF && buf[1] == 0xD8) {
        return decode_jpeg_mem(buf, sz, max_w, max_h, out_w, out_h);
    }
    return NULL;
}
