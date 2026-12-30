#include "ui/art_picker.h"
#include "ui/ui_common.h"
#include "ui/art_index.h"
#include "core/config.h"
#include "core/lang.h"
#include "scanner/steamgrid.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_net.h"
#include "platform/vita_sys.h"
#include "platform/async_tex.h"
#include <psp2/kernel/threadmgr.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PICKER_MAX_CANDS    64
#define PICKER_MAX_GAMES    16
#define PICKER_PAGE_SZ       6
#define PICKER_WORKERS       4
#define PICKER_THUMB_MAX   180
#define PICKER_MAX_LIVE_TEX 12
#define PICKER_QUEUE_MAX    PICKER_MAX_CANDS

typedef enum {
    PREV_IDLE = 0,
    PREV_QUEUED,
    PREV_LOADING,
    PREV_READY,
    PREV_LOADED,
    PREV_FAILED
} PrevState;

typedef struct {
    vita2d_texture *tex;
    uint8_t *ram_rgba;
    uint32_t rw;
    uint32_t rh;
    uint32_t last_used;
    uint8_t *pending_rgba;
    uint32_t pw;
    uint32_t ph;
    PrevState state;
    bool used_alt;
} PreviewCacheEntry;

typedef struct {
    int cand_idx;
    uint32_t gen;
    uint32_t epoch;
    char thumb_url[512];
    char alt_url[512];
    bool valid;
} PreviewJob;

static PreviewCacheEntry s_cache[PICKER_MAX_CANDS];
static PreviewJob s_jobs[PICKER_QUEUE_MAX];
static int s_job_count = 0;
static uint32_t s_gen = 2;
static uint32_t s_cache_gen = 1;
static uint32_t s_use_tick = 1;
static volatile bool s_stop = false;
static bool s_workers_running = false;
static SceUID s_mtx = -1;
static SceUID s_sema = -1;
static SceUID s_threads[PICKER_WORKERS] = { -1, -1, -1, -1 };

static void lock_picker(void) {
    if (s_mtx >= 0) sceKernelLockMutex(s_mtx, 1, NULL);
}
static void unlock_picker(void) {
    if (s_mtx >= 0) sceKernelUnlockMutex(s_mtx, 1);
}

static uint8_t *downscale_rgba_180(uint8_t *rgba, uint32_t sw, uint32_t sh,
                                   uint32_t *out_w, uint32_t *out_h) {
    if (!rgba || sw == 0 || sh == 0) {
        free(rgba);
        return NULL;
    }
    if (sw <= PICKER_THUMB_MAX && sh <= PICKER_THUMB_MAX) {
        *out_w = sw;
        *out_h = sh;
        return rgba;
    }
    float sc = fminf((float)PICKER_THUMB_MAX / (float)sw, (float)PICKER_THUMB_MAX / (float)sh);
    uint32_t tw = (uint32_t)fmaxf(1.0f, floorf((float)sw * sc + 0.5f));
    uint32_t th = (uint32_t)fmaxf(1.0f, floorf((float)sh * sc + 0.5f));
    uint8_t *dst = (uint8_t *)malloc((size_t)tw * (size_t)th * 4);
    if (!dst) {
        free(rgba);
        return NULL;
    }
    uint32_t max_x = sw - 1;
    uint32_t max_y = sh - 1;
    uint32_t x_step = (tw > 1) ? (((sw - 1) << 16) / (tw - 1)) : 0;
    uint32_t y_step = (th > 1) ? (((sh - 1) << 16) / (th - 1)) : 0;
    uint32_t sy_fp = 0;
    for (uint32_t y = 0; y < th; y++, sy_fp += y_step) {
        uint32_t y0 = sy_fp >> 16;
        uint32_t y1 = (y0 < max_y) ? (y0 + 1) : max_y;
        uint32_t fy = (sy_fp >> 8) & 0xFF;
        uint32_t ify = 256 - fy;
        const uint8_t *row0 = rgba + (size_t)y0 * sw * 4;
        const uint8_t *row1 = rgba + (size_t)y1 * sw * 4;
        uint8_t *row_out = dst + (size_t)y * tw * 4;
        uint32_t sx_fp = 0;
        for (uint32_t x = 0; x < tw; x++, sx_fp += x_step) {
            uint32_t x0 = sx_fp >> 16;
            uint32_t x1 = (x0 < max_x) ? (x0 + 1) : max_x;
            uint32_t fx = (sx_fp >> 8) & 0xFF;
            uint32_t ifx = 256 - fx;
            const uint8_t *p00 = row0 + (size_t)x0 * 4;
            const uint8_t *p10 = row0 + (size_t)x1 * 4;
            const uint8_t *p01 = row1 + (size_t)x0 * 4;
            const uint8_t *p11 = row1 + (size_t)x1 * 4;
            uint32_t w00 = ifx * ify;
            uint32_t w10 = fx  * ify;
            uint32_t w01 = ifx * fy;
            uint32_t w11 = fx  * fy;
            row_out[x * 4 + 0] = (uint8_t)((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11) >> 16);
            row_out[x * 4 + 1] = (uint8_t)((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11) >> 16);
            row_out[x * 4 + 2] = (uint8_t)((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11) >> 16);
            row_out[x * 4 + 3] = (uint8_t)((p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11) >> 16);
        }
    }
    free(rgba);
    *out_w = tw;
    *out_h = th;
    return dst;
}

static int picker_worker_main(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    for (;;) {
        if (s_sema >= 0) {
            sceKernelWaitSema(s_sema, 1, NULL);
        } else {
            sceKernelDelayThread(8000);
        }
        if (s_stop) break;

        PreviewJob job;
        memset(&job, 0, sizeof(job));
        bool got_job = false;

        lock_picker();
        if (!s_stop && s_job_count > 0) {
            int best = -1;
            uint32_t best_gen = 0;
            for (int i = 0; i < PICKER_QUEUE_MAX; i++) {
                if (!s_jobs[i].valid) continue;
                if (best < 0 || s_jobs[i].gen > best_gen) {
                    best = i;
                    best_gen = s_jobs[i].gen;
                }
            }
            if (best >= 0) {
                job = s_jobs[best];
                s_jobs[best].valid = false;
                s_job_count--;
                if (job.epoch == s_cache_gen && job.cand_idx >= 0 && job.cand_idx < PICKER_MAX_CANDS) {
                    s_cache[job.cand_idx].state = PREV_LOADING;
                    got_job = true;
                }
            }
        }
        unlock_picker();

        if (!got_job) {
            if (s_stop) break;
            continue;
        }

        uint8_t *img_buf = NULL;
        size_t img_len = 0;
        bool used_alt = false;

        if (!s_stop && !net_is_cancelled() && job.thumb_url[0]) {
            img_buf = net_download_image_mem(job.thumb_url, &img_len);
        }
        if (!img_buf && !s_stop && !net_is_cancelled() && job.alt_url[0]) {
            img_buf = net_download_image_mem(job.alt_url, &img_len);
            if (img_buf) used_alt = true;
        }

        uint8_t *thumb_rgba = NULL;
        uint32_t tw = 0, th = 0;
        if (img_buf && !s_stop) {
            uint32_t sw = 0, sh = 0;
            uint8_t *full_rgba = async_tex_decode_rgba_mem(img_buf, img_len,
                                                           PICKER_THUMB_MAX, PICKER_THUMB_MAX,
                                                           &sw, &sh);
            free(img_buf);
            img_buf = NULL;
            if (full_rgba && !s_stop) {
                thumb_rgba = downscale_rgba_180(full_rgba, sw, sh, &tw, &th);
            } else {
                free(full_rgba);
            }
        } else {
            free(img_buf);
        }

        lock_picker();
        if (s_stop || job.epoch != s_cache_gen || job.cand_idx < 0 || job.cand_idx >= PICKER_MAX_CANDS) {
            free(thumb_rgba);
        } else if (thumb_rgba && tw > 0 && th > 0) {
            free(s_cache[job.cand_idx].pending_rgba);
            s_cache[job.cand_idx].pending_rgba = thumb_rgba;
            s_cache[job.cand_idx].pw = tw;
            s_cache[job.cand_idx].ph = th;
            s_cache[job.cand_idx].used_alt = used_alt;
            s_cache[job.cand_idx].state = PREV_READY;
        } else {
            s_cache[job.cand_idx].state = PREV_FAILED;
        }
        unlock_picker();
    }
    return 0;
}

static void picker_workers_start(void) {
    if (s_workers_running) return;
    net_init();
    net_clear_cancel();
    s_stop = false;
    s_job_count = 0;
    memset(s_jobs, 0, sizeof(s_jobs));
    s_mtx = sceKernelCreateMutex("mf_artprev_mtx", 0, 0, NULL);
    s_sema = sceKernelCreateSema("mf_artprev_sem", 0, 0, 256, NULL);
    for (int i = 0; i < PICKER_WORKERS; i++) {
        char tname[24];
        snprintf(tname, sizeof(tname), "mf_artprev_%d", i);
        s_threads[i] = sceKernelCreateThread(tname, picker_worker_main, 0x10000108, 0x30000, 0, 0x00070000, NULL);
        if (s_threads[i] >= 0) {
            if (sceKernelStartThread(s_threads[i], 0, NULL) < 0) {
                sceKernelDeleteThread(s_threads[i]);
                s_threads[i] = -1;
            }
        }
    }
    s_workers_running = true;
}

static void picker_workers_stop(void) {
    if (!s_workers_running) return;
    s_stop = true;
    net_request_cancel();
    if (s_sema >= 0) {
        sceKernelSignalSema(s_sema, PICKER_WORKERS * 2);
    }
    for (int i = 0; i < PICKER_WORKERS; i++) {
        if (s_threads[i] >= 0) {
            sceKernelWaitThreadEnd(s_threads[i], NULL, NULL);
            sceKernelDeleteThread(s_threads[i]);
            s_threads[i] = -1;
        }
    }
    lock_picker();
    s_job_count = 0;
    memset(s_jobs, 0, sizeof(s_jobs));
    for (int i = 0; i < PICKER_MAX_CANDS; i++) {
        if (s_cache[i].pending_rgba) {
            free(s_cache[i].pending_rgba);
            s_cache[i].pending_rgba = NULL;
        }
        if (s_cache[i].state == PREV_QUEUED || s_cache[i].state == PREV_LOADING || s_cache[i].state == PREV_READY) {
            s_cache[i].state = PREV_IDLE;
        }
    }
    unlock_picker();
    if (s_sema >= 0) {
        sceKernelDeleteSema(s_sema);
        s_sema = -1;
    }
    if (s_mtx >= 0) {
        sceKernelDeleteMutex(s_mtx);
        s_mtx = -1;
    }
    net_clear_cancel();
    s_workers_running = false;
}

static void clear_all_cache_textures(void) {
    lock_picker();
    s_cache_gen++;
    s_gen += 2;
    s_job_count = 0;
    memset(s_jobs, 0, sizeof(s_jobs));
    for (int i = 0; i < PICKER_MAX_CANDS; i++) {
        if (s_cache[i].pending_rgba) {
            free(s_cache[i].pending_rgba);
            s_cache[i].pending_rgba = NULL;
        }
        s_cache[i].pw = 0;
        s_cache[i].ph = 0;
        s_cache[i].used_alt = false;
        s_cache[i].state = PREV_IDLE;
    }
    unlock_picker();
    for (int i = 0; i < PICKER_MAX_CANDS; i++) {
        if (s_cache[i].tex) {
            gfx_free_image(s_cache[i].tex);
            s_cache[i].tex = NULL;
        }
        if (s_cache[i].ram_rgba) {
            free(s_cache[i].ram_rgba);
            s_cache[i].ram_rgba = NULL;
        }
        s_cache[i].rw = 0;
        s_cache[i].rh = 0;
        s_cache[i].last_used = 0;
    }
}

static int count_live_tex(void) {
    int cnt = 0;
    for (int i = 0; i < PICKER_MAX_CANDS; i++) {
        if (s_cache[i].tex) cnt++;
    }
    return cnt;
}

static bool evict_lru_tex_not_on_page(const bool *on_page) {
    int victim = -1;
    uint32_t oldest = UINT32_MAX;
    for (int i = 0; i < PICKER_MAX_CANDS; i++) {
        if (!s_cache[i].tex) continue;
        if (on_page && on_page[i]) continue;
        if (s_cache[i].last_used < oldest) {
            oldest = s_cache[i].last_used;
            victim = i;
        }
    }
    if (victim < 0) return false;
    gfx_free_image(s_cache[victim].tex);
    s_cache[victim].tex = NULL;
    return true;
}

static vita2d_texture *upload_rgba_to_tex(const uint8_t *rgba, uint32_t w, uint32_t h, const bool *on_page) {
    if (!rgba || w == 0 || h == 0) return NULL;
    while (count_live_tex() >= PICKER_MAX_LIVE_TEX) {
        if (!evict_lru_tex_not_on_page(on_page)) break;
    }
    vita2d_texture *tex = vita2d_create_empty_texture_format((unsigned int)w, (unsigned int)h,
                                                              SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
    if (!tex) return NULL;
    vita2d_texture_set_filters(tex, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    uint8_t *dst = (uint8_t *)vita2d_texture_get_datap(tex);
    uint32_t stride = vita2d_texture_get_stride(tex);
    for (uint32_t y = 0; y < h; y++) {
        memcpy(dst + (size_t)y * stride, rgba + (size_t)y * w * 4, (size_t)w * 4);
    }
    return tex;
}

static void drop_unstarted_offpage_jobs(const int *tab_idx, int tab_cnt, int page) {
    bool on_page[PICKER_MAX_CANDS];
    memset(on_page, 0, sizeof(on_page));
    int start = page * PICKER_PAGE_SZ;
    int page_cnt = tab_cnt - start;
    if (page_cnt > PICKER_PAGE_SZ) page_cnt = PICKER_PAGE_SZ;
    for (int s = 0; s < page_cnt; s++) {
        int ci = tab_idx[start + s];
        if (ci >= 0 && ci < PICKER_MAX_CANDS) on_page[ci] = true;
    }
    lock_picker();
    for (int j = 0; j < PICKER_QUEUE_MAX; j++) {
        if (!s_jobs[j].valid) continue;
        int ci = s_jobs[j].cand_idx;
        if (ci < 0 || ci >= PICKER_MAX_CANDS || !on_page[ci]) {
            s_jobs[j].valid = false;
            s_job_count--;
            if (ci >= 0 && ci < PICKER_MAX_CANDS && s_cache[ci].state == PREV_QUEUED) {
                s_cache[ci].state = PREV_IDLE;
            }
        }
    }
    unlock_picker();
}

static void queue_page_with_prio(const ArtCandidate *cands, const int *tab_idx, int tab_cnt, int page, uint32_t prio_gen) {
    if (!cands || tab_cnt <= 0 || page < 0) return;
    int start = page * PICKER_PAGE_SZ;
    if (start >= tab_cnt) return;
    int page_cnt = tab_cnt - start;
    if (page_cnt > PICKER_PAGE_SZ) page_cnt = PICKER_PAGE_SZ;
    int signaled = 0;

    lock_picker();
    uint32_t cur_epoch = s_cache_gen;
    for (int s = 0; s < page_cnt; s++) {
        int ci = tab_idx[start + s];
        if (ci < 0 || ci >= PICKER_MAX_CANDS) continue;
        if (s_cache[ci].state == PREV_QUEUED) {
            for (int j = 0; j < PICKER_QUEUE_MAX; j++) {
                if (s_jobs[j].valid && s_jobs[j].cand_idx == ci) {
                    if (prio_gen > s_jobs[j].gen) s_jobs[j].gen = prio_gen;
                    break;
                }
            }
            continue;
        }
        if (s_cache[ci].state != PREV_IDLE) continue;
        if (!cands[ci].thumb_url[0] && !cands[ci].alt_url[0]) {
            s_cache[ci].state = PREV_FAILED;
            continue;
        }
        int slot = -1;
        for (int j = 0; j < PICKER_QUEUE_MAX; j++) {
            if (!s_jobs[j].valid) { slot = j; break; }
        }
        if (slot < 0) continue;
        s_jobs[slot].cand_idx = ci;
        s_jobs[slot].gen = prio_gen;
        s_jobs[slot].epoch = cur_epoch;
        snprintf(s_jobs[slot].thumb_url, sizeof(s_jobs[slot].thumb_url), "%s", cands[ci].thumb_url);
        snprintf(s_jobs[slot].alt_url, sizeof(s_jobs[slot].alt_url), "%s", cands[ci].alt_url);
        s_jobs[slot].valid = true;
        s_job_count++;
        s_cache[ci].state = PREV_QUEUED;
        signaled++;
    }
    unlock_picker();

    if (signaled > 0 && s_sema >= 0) {
        sceKernelSignalSema(s_sema, signaled);
    }
}

static void drain_ready_previews(ArtCandidate *cands, int n_cands, int max_uploads,
                                 const int *tab_idx, int tab_cnt, int page) {
    bool on_page[PICKER_MAX_CANDS];
    memset(on_page, 0, sizeof(on_page));
    int start = page * PICKER_PAGE_SZ;
    int page_cnt = tab_cnt - start;
    if (page_cnt > PICKER_PAGE_SZ) page_cnt = PICKER_PAGE_SZ;
    for (int s = 0; s < page_cnt; s++) {
        int ci = tab_idx[start + s];
        if (ci >= 0 && ci < PICKER_MAX_CANDS) {
            on_page[ci] = true;
            if (s_cache[ci].tex) {
                s_cache[ci].last_used = ++s_use_tick;
            }
        }
    }

    for (int s = 0; s < page_cnt; s++) {
        int ci = tab_idx[start + s];
        if (ci < 0 || ci >= PICKER_MAX_CANDS) continue;
        if (s_cache[ci].state == PREV_LOADED && !s_cache[ci].tex && s_cache[ci].ram_rgba) {
            vita2d_texture *tex = upload_rgba_to_tex(s_cache[ci].ram_rgba, s_cache[ci].rw, s_cache[ci].rh, on_page);
            if (tex) {
                s_cache[ci].tex = tex;
                s_cache[ci].last_used = ++s_use_tick;
            }
        }
    }

    for (int u = 0; u < max_uploads; u++) {
        int ci = -1;
        uint8_t *rgba = NULL;
        uint32_t w = 0, h = 0;
        bool used_alt = false;

        lock_picker();
        for (int i = 0; i < n_cands && i < PICKER_MAX_CANDS; i++) {
            if (s_cache[i].state == PREV_READY && s_cache[i].pending_rgba) {
                ci = i;
                rgba = s_cache[i].pending_rgba;
                w = s_cache[i].pw;
                h = s_cache[i].ph;
                used_alt = s_cache[i].used_alt;
                s_cache[i].pending_rgba = NULL;
                s_cache[i].pw = 0;
                s_cache[i].ph = 0;
                s_cache[i].state = PREV_LOADED;
                break;
            }
        }
        unlock_picker();

        if (ci < 0 || !rgba) break;

        free(s_cache[ci].ram_rgba);
        s_cache[ci].ram_rgba = rgba;
        s_cache[ci].rw = w;
        s_cache[ci].rh = h;

        if (on_page[ci] || count_live_tex() < PICKER_MAX_LIVE_TEX) {
            vita2d_texture *tex = upload_rgba_to_tex(rgba, w, h, on_page);
            if (tex) {
                if (s_cache[ci].tex) gfx_free_image(s_cache[ci].tex);
                s_cache[ci].tex = tex;
                s_cache[ci].last_used = ++s_use_tick;
            }
        }
        if (used_alt && cands[ci].alt_url[0]) {
            snprintf(cands[ci].thumb_url, sizeof(cands[ci].thumb_url), "%s", cands[ci].alt_url);
            snprintf(cands[ci].full_url, sizeof(cands[ci].full_url), "%s", cands[ci].alt_url);
        }
    }

    for (int i = 0; i < n_cands && i < PICKER_MAX_CANDS; i++) {
        if (s_cache[i].state == PREV_FAILED && cands[i].checked) {
            cands[i].checked = false;
        }
    }
}

static const char *kind_tab_name(ArtCandidateKind k) {
    if (k == ART_KIND_COVER) return lang_get(LK_Covers);
    if (k == ART_KIND_WIDE)  return lang_get(LK_Wide_tab);
    if (k == ART_KIND_BG)    return lang_get(LK_Backgrounds);
    if (k == ART_KIND_LOGO)  return lang_get(LK_Logos);
    return lang_get(LK_Cart_tab);
}
static int count_checked_total(const ArtCandidate *cands, int n) {
    int c = 0;
    for (int i = 0; i < n; i++) if (cands[i].checked) c++;
    return c;
}
static int build_tab_indices(const ArtCandidate *cands, int n, ArtCandidateKind k, int *out_idx, int cap) {
    int cnt = 0;
    for (int i = 0; i < n && cnt < cap; i++) {
        if (cands[i].kind == k) out_idx[cnt++] = i;
    }
    return cnt;
}
static void draw_checkmark_badge(float cx, float cy, bool checked, const UiPopupPalette *pal) {
    float sz = 24.0f;
    float x = cx - sz * 0.5f;
    float y = cy - sz * 0.5f;
    if (checked) {
        ui_ps5_round_rect(x - 1.0f, y - 1.0f, x + sz + 1.0f, y + sz + 1.0f, 6, gfx_rgba(255, 255, 255, 235));
        ui_ps5_round_rect(x, y, x + sz, y + sz, 5, pal->accent);
        unsigned int wc = gfx_rgba(255, 255, 255, 255);
        for (int t = -1; t <= 1; t++) {
            float dy = (float)t * 0.7f;
            gfx_draw_line(x + 6.0f,  y + 12.5f + dy, x + 10.5f, y + 17.0f + dy, wc);
            gfx_draw_line(x + 10.5f, y + 17.0f + dy, x + 18.5f, y + 7.5f + dy,  wc);
        }
    } else {
        ui_ps5_round_rect(x, y, x + sz, y + sz, 5, gfx_rgba(0, 0, 0, 145));
        gfx_draw_rounded_rect_outline(x + 1.0f, y + 1.0f, sz - 2.0f, sz - 2.0f, 5.0f, 1.8f,
                                      gfx_rgba(255, 255, 255, 195));
    }
}
static void draw_aspect_fit(const vita2d_texture *tex, float x, float y, float w, float h) {
    if (!tex) return;
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    float s = fminf(w / (float)iw, h / (float)ih);
    float dw = (float)iw * s;
    float dh = (float)ih * s;
    float dx = floorf(x + (w - dw) * 0.5f + 0.5f);
    float dy = floorf(y + (h - dh) * 0.5f + 0.5f);
    gfx_draw_image_scaled(tex, dx, dy, dw, dh, gfx_rgba(255, 255, 255, 255));
}
static void draw_picker_frame(const UiPopupPalette *pal, const char *header_title,
                              const ArtCandidate *cands, int n_cands,
                              const ArtCandidateKind *tabs, int n_tabs, int cur_tab,
                              const int *tab_idx, int tab_cnt,
                              int page, int total_pages, int focus_in_page) {
    bool bar_footer = ui_modal_uses_bottom_bar();
    float avail_h = bar_footer ? 496.0f : SCREEN_H;
    float pw = 880.0f;
    float ph = bar_footer ? 468.0f : 488.0f;
    float px = (SCREEN_W - pw) * 0.5f;
    float py = (avail_h - ph) * 0.5f;
    static uint64_t s_ap_open_ms = 0, s_ap_last_frame_ms = 0;
    static int s_ap_last_tab = -1, s_ap_last_page = -1;
    static float s_ap_gx = -1000.0f, s_ap_gy = 0.0f, s_ap_gw = 0.0f, s_ap_gh = 0.0f;
    static float s_ap_tx = -1000.0f, s_ap_ty = 0.0f, s_ap_tw = 0.0f, s_ap_th = 0.0f;
    uint64_t ap_now = sys_get_time_ms();
    if (s_ap_last_frame_ms == 0 || (ap_now - s_ap_last_frame_ms) > 500ULL) {
        s_ap_open_ms = ap_now;
        s_ap_gx = -1000.0f;
        s_ap_tx = -1000.0f;
    }
    s_ap_last_frame_ms = ap_now;
    if (s_ap_last_tab != cur_tab || s_ap_last_page != page) {
        s_ap_gx = -1000.0f;
        s_ap_last_tab = cur_tab;
        s_ap_last_page = page;
    }
    float ap_sc = 1.0f, ap_dy = 0.0f;
    float ap_t = ui_theme_open_anim(s_ap_open_ms, &ap_sc, &ap_dy);
    py += ap_dy;
    gfx_begin_frame();
    ui_draw_background(NULL, 0.62f);
    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, ui_alpha_mul(pal->backdrop, ap_t));
    ui_theme_draw_modal_panel(px, py, pw, ph, pal, ap_t);
    int total_sel = count_checked_total(cands, n_cands);
    char right_info[64];
    if (total_pages > 1) {
        snprintf(right_info, sizeof(right_info), "%d %s  |  %s %d/%d", total_sel, lang_get(LK_Checked_word), lang_get(LK_Page_word), page + 1, total_pages);
    } else {
        snprintf(right_info, sizeof(right_info), "%d %s", total_sel, lang_get(LK_Checked_word));
    }
    int rw = gfx_text_width(right_info, 14);
    gfx_draw_text_clipped(px + UI_DIM_PAD_X, GFX_TEXT_MID(py + UI_DIM_HDR_H * 0.5f, 20), pw - (float)rw - UI_DIM_PAD_X * 2.0f - 16.0f, 20, ui_alpha_mul(pal->ink_primary, ap_t), header_title);
    gfx_draw_text(px + pw - UI_DIM_PAD_X - (float)rw, GFX_TEXT_MID(py + UI_DIM_HDR_H * 0.5f, 14), 14, ui_alpha_mul(pal->ink_muted, ap_t), right_info);
    gfx_fill_rect(px + UI_DIM_PAD_X, py + UI_DIM_HDR_H, pw - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(pal->divider, ap_t));
    float grid_top = py + UI_DIM_HDR_H + UI_DIM_GAP_MD;
    if (n_tabs > 1) {
        char tlbls[5][48];
        int tws_14[5];
        int tot_14 = 0;
        for (int t = 0; t < n_tabs; t++) {
            int tcnt = 0, tchk = 0;
            for (int i = 0; i < n_cands; i++) {
                if (cands[i].kind == tabs[t]) {
                    tcnt++;
                    if (cands[i].checked) tchk++;
                }
            }
            snprintf(tlbls[t], sizeof(tlbls[t]), "%s (%d/%d)", kind_tab_name(tabs[t]), tchk, tcnt);
            tws_14[t] = gfx_text_width(tlbls[t], 14) + 28;
            tot_14 += tws_14[t] + (t > 0 ? 10 : 0);
        }
        bool compact = ((float)tot_14 > (pw - UI_DIM_PAD_X * 2.0f));
        unsigned int tab_fs = compact ? 12 : 14;
        float tab_pad = compact ? 20.0f : 28.0f;
        float tab_gap = compact ? 8.0f : 12.0f;
        float tx = px + UI_DIM_PAD_X;
        float act_tx = tx, act_tw = 80.0f;
        float tab_y = py + UI_DIM_HDR_H + 12.0f;
        for (int t = 0; t < n_tabs; t++) {
            float tw = compact ? ((float)gfx_text_width(tlbls[t], tab_fs) + tab_pad) : (float)tws_14[t];
            ui_theme_draw_item_bg(tx, tab_y, tw, 32.0f, false, pal, ap_t);
            if (t == cur_tab) { act_tx = tx; act_tw = tw; }
            tx += tw + tab_gap;
        }
        ui_glide_rect_ex(&s_ap_tx, &s_ap_ty, &s_ap_tw, &s_ap_th, act_tx, tab_y, act_tw, 32.0f, 24.0f);
        ui_theme_draw_focus_overlay(s_ap_tx, s_ap_ty, s_ap_tw, s_ap_th, false, pal, ap_t);
        unsigned int foc_fg = ui_theme_focus_text_color(pal);
        tx = px + UI_DIM_PAD_X;
        for (int t = 0; t < n_tabs; t++) {
            float tw = compact ? ((float)gfx_text_width(tlbls[t], tab_fs) + tab_pad) : (float)tws_14[t];
            bool act = (t == cur_tab);
            gfx_draw_text_center(tx + tw * 0.5f, GFX_TEXT_MID(tab_y + 16.0f, tab_fs), tab_fs,
                                 ui_alpha_mul(act ? foc_fg : pal->ink_primary, ap_t), tlbls[t]);
            tx += tw + tab_gap;
        }
        grid_top = py + 112.0f;
    }
    float grid_bot = py + ph - (bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H);
    float grid_h = grid_bot - grid_top;
    if (tab_cnt <= 0) {
        gfx_draw_text_center(SCREEN_W * 0.5f, grid_top + grid_h * 0.42f, 18, ui_alpha_mul(pal->ink_primary, ap_t),
                             lang_get(LK_No_art_candidates));
        gfx_draw_text_center(SCREEN_W * 0.5f, grid_top + grid_h * 0.42f + 30.0f, 14, ui_alpha_mul(pal->ink_muted, ap_t),
                             lang_get(LK_Press_tri_custom_search));
    } else {
        int cols = 3;
        int rows = 2;
        float gap = UI_DIM_GAP_MD;
        float gx = px + UI_DIM_PAD_X;
        float gw = pw - UI_DIM_PAD_X * 2.0f;
        float cw = (gw - gap * (float)(cols - 1)) / (float)cols;
        float ch = (grid_h - gap * (float)(rows - 1)) / (float)rows;
        int start = page * PICKER_PAGE_SZ;
        int cr_card = ui_concentric_radius(pal->radius, 8.0f, 4);
        if (focus_in_page >= 0 && (start + focus_in_page) < tab_cnt) {
            float fx = gx + (float)(focus_in_page % cols) * (cw + gap);
            float fy = grid_top + (float)(focus_in_page / cols) * (ch + gap);
            ui_glide_rect_ex(&s_ap_gx, &s_ap_gy, &s_ap_gw, &s_ap_gh, fx - 3.0f, fy - 3.0f, cw + 6.0f, ch + 6.0f, 26.0f);
            if (g_app.cfg.ps5ViewStyle == VIEW_XISH) {
                gfx_fill_rect(s_ap_gx, s_ap_gy, s_ap_gw, s_ap_gh, ui_alpha_mul(pal->sel_border, ap_t));
            } else {
                ui_ps5_round_rect(s_ap_gx, s_ap_gy, s_ap_gx + s_ap_gw, s_ap_gy + s_ap_gh, cr_card + 3, ui_alpha_mul(pal->sel_border, ap_t));
            }
        }
        unsigned int foc_fg = ui_theme_focus_text_color(pal);
        for (int s = 0; s < PICKER_PAGE_SZ; s++) {
            int pos = start + s;
            if (pos >= tab_cnt) break;
            int ci = tab_idx[pos];
            const ArtCandidate *c = &cands[ci];
            int col = s % cols;
            int row = s / cols;
            float cx = gx + (float)col * (cw + gap);
            float cy = grid_top + (float)row * (ch + gap);
            bool foc = (s == focus_in_page);
            if (g_app.cfg.ps5ViewStyle == VIEW_XISH) {
                gfx_fill_rect(cx, cy, cw, ch, ui_alpha_mul(pal->surface, ap_t));
            } else {
                ui_ps5_round_rect(cx, cy, cx + cw, cy + ch, cr_card, ui_alpha_mul(pal->surface, ap_t));
            }
            float pad = 8.0f;
            float img_h = ch - 30.0f;
            float ix = cx + pad;
            float iy = cy + pad;
            float iw = cw - pad * 2.0f;
            float ih = img_h - pad;
            if (c->kind == ART_KIND_LOGO) {
                ui_ps5_round_rect(ix, iy, ix + iw, iy + ih, cr_card > 2 ? 6 : 0, ui_alpha_mul(gfx_rgba(24, 28, 36, 220), ap_t));
            }
            if (ci >= 0 && ci < PICKER_MAX_CANDS && s_cache[ci].tex) {
                draw_aspect_fit(s_cache[ci].tex, ix + 2.0f, iy + 2.0f, iw - 4.0f, ih - 4.0f);
            } else if (ci >= 0 && ci < PICKER_MAX_CANDS && s_cache[ci].state == PREV_FAILED) {
                gfx_draw_text_center(cx + cw * 0.5f, GFX_TEXT_MID(iy + ih * 0.5f, 13), 13,
                                     ui_alpha_mul(pal->ink_muted, ap_t), lang_get(LK_Unavailable));
            } else {
                gfx_draw_text_center(cx + cw * 0.5f, GFX_TEXT_MID(iy + ih * 0.5f, 13), 13,
                                     ui_alpha_mul(pal->ink_muted, ap_t), lang_get(LK_Loading_previews));
            }
            draw_checkmark_badge(cx + cw - 18.0f, cy + 18.0f, c->checked, pal);
            if (foc) {
                ui_theme_draw_focus_overlay(cx + 4.0f, cy + ch - 25.0f, cw - 8.0f, 21.0f, false, pal, ap_t);
            } else {
                int cap_r = ui_concentric_radius(cr_card, 4.0f, 2);
                ui_ps5_round_rect(cx + 4.0f, cy + ch - 25.0f, cx + cw - 4.0f, cy + ch - 4.0f, cap_r,
                                  ui_alpha_mul(gfx_rgba(0, 0, 0, pal->is_light ? 24 : 90), ap_t));
            }
            gfx_draw_text_center(cx + cw * 0.5f, GFX_TEXT_MID(cy + ch - 14.5f, 12), 12,
                                 ui_alpha_mul(foc ? foc_fg : pal->ink_primary, ap_t), c->label);
        }
    }
    vita2d_texture *ics[5];
    const char *lbs[5];
    int hc = 0;
    ics[hc] = g_ui_assets.btn_x;
    lbs[hc] = lang_get(LK_Toggle);
    hc++;
    ics[hc] = g_ui_assets.btn_start;
    lbs[hc] = lang_get(LK_Download);
    hc++;
    if (n_tabs > 1) {
        ics[hc] = g_ui_assets.btn_r;
        lbs[hc] = lang_get(LK_Tab);
        hc++;
    }
    ics[hc] = g_ui_assets.btn_triangle;
    lbs[hc] = lang_get(LK_Game);
    hc++;
    ics[hc] = g_ui_assets.btn_o;
    lbs[hc] = lang_get(LK_Cancel);
    hc++;
    ui_theme_draw_modal_footer(px, py, pw, ph, ics, lbs, hc, pal, ap_t);
    gfx_end_frame();
}
/* >=0 game, -2 custom search, -1 cancel */
static int pick_game_match_modal(const UiPopupPalette *pal, const SgdbGameCandidate *games, int n_games,
                                 const char *current_query) {
    int total = n_games + 1;
    int sel = 0;
    int top = 0;
    int vis = 7;
    uint64_t open_ms = sys_get_time_ms();
    float gx = -1000.0f, gy = 0.0f, gw = 0.0f, gh = 0.0f;
    while (1) {
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) { audio_play_click(); return -1; }
        if (input_repeated(SCE_CTRL_UP)) {
            sel = (sel - 1 + total) % total;
            audio_play_click();
        }
        if (input_repeated(SCE_CTRL_DOWN)) {
            sel = (sel + 1) % total;
            audio_play_click();
        }
        if (sel < top) top = sel;
        if (sel >= top + vis) top = sel - vis + 1;
        if (top < 0) top = 0;
        if (input_accept_pressed()) {
            audio_play_click();
            return (sel == n_games) ? -2 : sel;
        }
        bool bar_footer = ui_modal_uses_bottom_bar();
        float avail_h = bar_footer ? 496.0f : SCREEN_H;
        float foot_h = bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H;
        float sc = 1.0f, dy = 0.0f;
        float anim_t = ui_theme_open_anim(open_ms, &sc, &dy);
        float pw = 656.0f * sc;
        float base_ph = UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD + (7.0f * 36.0f + 6.0f * UI_DIM_GAP_SM) + foot_h;
        float ph = base_ph * sc;
        float px = (SCREEN_W - pw) * 0.5f;
        float py = (avail_h - ph) * 0.5f + dy;
        gfx_begin_frame();
        ui_draw_background(NULL, 0.62f);
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, ui_alpha_mul(pal->backdrop, anim_t));
        ui_theme_draw_modal_panel(px, py, pw, ph, pal, anim_t);
        char qline[192];
        snprintf(qline, sizeof(qline), "Search: %s", (current_query && current_query[0]) ? current_query : "-");
        ui_theme_draw_modal_header(px, py, pw, lang_get(LK_Choose_Game_Match), qline, pal, anim_t);
        float y0 = py + (UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD) * sc;
        float pitch = (36.0f + UI_DIM_GAP_SM) * sc;
        float rx = px + UI_DIM_PAD_X * sc, rw = pw - UI_DIM_PAD_X * 2.0f * sc, rbh = 36.0f * sc;
        for (int r = 0; r < vis && (top + r) < total; r++) {
            float ry = y0 + (float)r * pitch;
            ui_theme_draw_item_bg(rx, ry, rw, rbh, false, pal, anim_t);
        }
        {
            int sr = sel - top;
            if (sr >= 0 && sr < vis) {
                float ry = y0 + (float)sr * pitch;
                ui_glide_rect_ex(&gx, &gy, &gw, &gh, rx, ry, rw, rbh, 24.0f);
                ui_theme_draw_focus_overlay(gx, gy, gw, gh, false, pal, anim_t);
            }
        }
        unsigned int foc_fg = ui_theme_focus_text_color(pal);
        for (int r = 0; r < vis && (top + r) < total; r++) {
            int idx = top + r;
            float ry = y0 + (float)r * pitch;
            bool is_sel = (idx == sel);
            unsigned int fg = is_sel ? foc_fg : pal->ink_primary;
            char row[192];
            if (idx == n_games) {
                snprintf(row, sizeof(row), "%s", lang_get(LK_Custom_Search));
            } else if (games[idx].year > 0) {
                snprintf(row, sizeof(row), "%s (%d)", games[idx].name, games[idx].year);
            } else {
                snprintf(row, sizeof(row), "%s", games[idx].name);
            }
            gfx_draw_text_clipped(rx + UI_DIM_PAD_IN * sc, GFX_TEXT_MID(ry + rbh * 0.5f, 15), rw - UI_DIM_PAD_IN * 2.0f * sc, 15, ui_alpha_mul(fg, anim_t), row);
        }
        vita2d_texture *ics[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
        const char *lbs[2] = { lang_get(LK_Select), lang_get(LK_Cancel) };
        ui_theme_draw_modal_footer(px, py, pw, ph, ics, lbs, 2, pal, anim_t);
        gfx_end_frame();
    }
}
static void format_header_title(char *out, size_t cap, const SgdbGameCandidate *cur_game,
                                const char *query, const GameEntry *g) {
    if (cur_game && cur_game->id > 0 && cur_game->name[0]) {
        if (cur_game->year > 0) snprintf(out, cap, "%s (%d)", cur_game->name, cur_game->year);
        else snprintf(out, cap, "%s", cur_game->name);
    } else if (query && query[0]) {
        snprintf(out, cap, "%s", query);
    } else if (g && g->apptitle[0]) {
        snprintf(out, cap, "%s", g->apptitle);
    } else {
        snprintf(out, cap, "Artwork Preview");
    }
}
static int collect_all_for_query(const GameEntry *g, int mode, int source_mask, bool has_key,
                                 bool include_cart, const char *query, SgdbGameCandidate *games, int *n_games,
                                 int *cur_game_idx, ArtCandidate *cands) {
    *n_games = 0;
    *cur_game_idx = -1;
    int sgdb_id = 0;
    net_clear_last_error();
    net_clear_cancel();
    ui_dl_set_cancelable(true);
    ui_dl_progress_item_label(0, 1, query, lang_get(LK_Loading_previews));
    if ((source_mask & ART_DL_SGDB) && has_key) {
        *n_games = sgdb_search_game_candidates(query, g->app_type, games, PICKER_MAX_GAMES);
        if (*n_games > 0) {
            *cur_game_idx = 0;
            sgdb_id = games[0].id;
        }
    }
    int n_cands = sgdb_collect_art_candidates(g, sgdb_id, mode, source_mask, include_cart, query, cands, PICKER_MAX_CANDS);
    ui_dl_progress_end();
    ui_dl_set_cancelable(false);
    return n_cands;
}
int ui_art_picker_run(GameEntry *g, int mode, int source_mask, bool has_key,
                      bool include_cart, const char *initial_query, int *out_hit_mask) {
    if (out_hit_mask) *out_hit_mask = 0;
    if (!g) return 0;
    char query[160];
    snprintf(query, sizeof(query), "%s",
             (initial_query && initial_query[0]) ? initial_query
             : (g->apptitle[0] ? g->apptitle : g->name));
    SgdbGameCandidate *games = (SgdbGameCandidate *)calloc(PICKER_MAX_GAMES, sizeof(SgdbGameCandidate));
    ArtCandidate *cands = (ArtCandidate *)calloc(PICKER_MAX_CANDS, sizeof(ArtCandidate));
    if (!games || !cands) {
        free(games);
        free(cands);
        return 0;
    }
    memset(s_cache, 0, sizeof(s_cache));
    int n_games = 0;
    int cur_game_idx = -1;
    int n_cands = collect_all_for_query(g, mode, source_mask, has_key, include_cart, query, games, &n_games, &cur_game_idx, cands);
    picker_workers_start();
    UiPopupPalette pal;
    ui_popup_palette(&pal);
    int cur_tab = 0;
    int page = 0;
    int focus_in_page = 0;
    int last_tab = -1;
    int last_page = -1;
    int result = -1;
    while (1) {
        ArtCandidateKind tabs[5];
        int n_tabs = 0;
        ArtCandidateKind order[5] = { ART_KIND_COVER, ART_KIND_WIDE, ART_KIND_BG, ART_KIND_LOGO, ART_KIND_CART };
        for (int i = 0; i < 5; i++) {
            for (int j = 0; j < n_cands; j++) {
                if (cands[j].kind == order[i]) { tabs[n_tabs++] = order[i]; break; }
            }
        }
        if (cur_tab >= n_tabs) cur_tab = (n_tabs > 0) ? (n_tabs - 1) : 0;
        int tab_idx[PICKER_MAX_CANDS];
        int tab_cnt = (n_tabs > 0) ? build_tab_indices(cands, n_cands, tabs[cur_tab], tab_idx, PICKER_MAX_CANDS) : 0;
        int total_pages = (tab_cnt > 0) ? ((tab_cnt + PICKER_PAGE_SZ - 1) / PICKER_PAGE_SZ) : 1;
        if (page >= total_pages) page = total_pages - 1;
        if (page < 0) page = 0;
        int page_cnt = tab_cnt - page * PICKER_PAGE_SZ;
        if (page_cnt > PICKER_PAGE_SZ) page_cnt = PICKER_PAGE_SZ;
        if (page_cnt <= 0) focus_in_page = 0;
        else if (focus_in_page >= page_cnt) focus_in_page = page_cnt - 1;

        uint32_t cur_gen_val;
        if (cur_tab != last_tab || page != last_page) {
            drop_unstarted_offpage_jobs(tab_idx, tab_cnt, page);
            lock_picker();
            s_gen += 2;
            cur_gen_val = s_gen;
            unlock_picker();
            last_tab = cur_tab;
            last_page = page;
        } else {
            cur_gen_val = s_gen;
        }
        drain_ready_previews(cands, n_cands, 6, tab_idx, tab_cnt, page);
        queue_page_with_prio(cands, tab_idx, tab_cnt, page, cur_gen_val);
        if (page + 1 < total_pages) {
            bool page_done = true;
            int pstart = page * PICKER_PAGE_SZ;
            for (int s = 0; s < page_cnt; s++) {
                int ci = tab_idx[pstart + s];
                if (ci >= 0 && ci < PICKER_MAX_CANDS &&
                    s_cache[ci].state != PREV_LOADED && s_cache[ci].state != PREV_FAILED) {
                    page_done = false;
                    break;
                }
            }
            if (page_done) {
                queue_page_with_prio(cands, tab_idx, tab_cnt, page + 1, cur_gen_val - 1);
            }
        }

        char header[192];
        const SgdbGameCandidate *cur_g = (cur_game_idx >= 0 && cur_game_idx < n_games) ? &games[cur_game_idx] : NULL;
        format_header_title(header, sizeof(header), cur_g, query, g);
        draw_picker_frame(&pal, header, cands, n_cands, tabs, n_tabs, cur_tab,
                          tab_idx, tab_cnt, page, total_pages, focus_in_page);
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) {
            audio_play_click();
            result = -1;
            break;
        }
        if (input_pressed(SCE_CTRL_TRIANGLE)) {
            audio_play_click();
            picker_workers_stop();
            int pick = pick_game_match_modal(&pal, games, n_games, query);
            if (pick == -2) {
                char custom[160] = "";
                if (input_ime_run("Search game title", query, custom, sizeof(custom)) && custom[0]) {
                    clear_all_cache_textures();
                    snprintf(query, sizeof(query), "%s", custom);
                    n_cands = collect_all_for_query(g, mode, source_mask, has_key, include_cart, query,
                                                    games, &n_games, &cur_game_idx, cands);
                    cur_tab = 0;
                    page = 0;
                    focus_in_page = 0;
                    last_tab = -1;
                    last_page = -1;
                }
            } else if (pick >= 0 && pick < n_games) {
                clear_all_cache_textures();
                cur_game_idx = pick;
                net_clear_last_error();
                net_clear_cancel();
                ui_dl_set_cancelable(true);
                ui_dl_progress_item_label(0, 1, games[cur_game_idx].name, lang_get(LK_Loading_previews));
                n_cands = sgdb_collect_art_candidates(g, games[cur_game_idx].id, mode, source_mask,
                                                      include_cart, query, cands, PICKER_MAX_CANDS);
                ui_dl_progress_end();
                ui_dl_set_cancelable(false);
                cur_tab = 0;
                page = 0;
                focus_in_page = 0;
                last_tab = -1;
                last_page = -1;
            }
            picker_workers_start();
            continue;
        }
        if (input_pressed(SCE_CTRL_START)) {
            if (count_checked_total(cands, n_cands) == 0) {
                ui_themed_alert(lang_get(LK_Nothing_Selected), lang_get(LK_Check_one_artwork_msg));
                continue;
            }
            audio_play_click();
            picker_workers_stop();
            clear_all_cache_textures();
            net_clear_last_error();
            net_clear_cancel();
            ui_dl_set_cancelable(true);
            ui_dl_progress_item(0, 1, header);
            bool ok = sgdb_apply_picked_candidates(g, cands, n_cands, out_hit_mask);
            ui_dl_progress_end();
            ui_dl_set_cancelable(false);
            if (ok) {
                art_index_forget(g);
                ui_invalidate_art_caches();
                ui_invalidate_logo_cache();
                result = 1;
            } else {
                result = ui_dl_was_cancelled() || net_is_cancelled() ? -1 : 0;
            }
            break;
        }
        if (n_tabs > 1 && input_pressed(SCE_CTRL_LTRIGGER)) {
            cur_tab = (cur_tab - 1 + n_tabs) % n_tabs;
            page = 0;
            focus_in_page = 0;
            audio_play_click();
            continue;
        }
        if (n_tabs > 1 && input_pressed(SCE_CTRL_RTRIGGER)) {
            cur_tab = (cur_tab + 1) % n_tabs;
            page = 0;
            focus_in_page = 0;
            audio_play_click();
            continue;
        }
        if (tab_cnt > 0) {
            if (input_repeated(SCE_CTRL_LEFT)) {
                if (focus_in_page > 0) {
                    focus_in_page--;
                } else if (page > 0) {
                    page--;
                    focus_in_page = PICKER_PAGE_SZ - 1;
                }
                audio_play_click();
            } else if (input_repeated(SCE_CTRL_RIGHT)) {
                if (focus_in_page + 1 < page_cnt) {
                    focus_in_page++;
                } else if (page + 1 < total_pages) {
                    page++;
                    focus_in_page = 0;
                }
                audio_play_click();
            } else if (input_repeated(SCE_CTRL_UP)) {
                if (focus_in_page >= 3) {
                    focus_in_page -= 3;
                } else if (page > 0) {
                    page--;
                    focus_in_page = focus_in_page + 3;
                }
                audio_play_click();
            } else if (input_repeated(SCE_CTRL_DOWN)) {
                if (focus_in_page + 3 < page_cnt) {
                    focus_in_page += 3;
                } else if (page + 1 < total_pages) {
                    page++;
                    int next_cnt = tab_cnt - page * PICKER_PAGE_SZ;
                    if (next_cnt > PICKER_PAGE_SZ) next_cnt = PICKER_PAGE_SZ;
                    int tgt = focus_in_page % 3;
                    focus_in_page = (tgt < next_cnt) ? tgt : (next_cnt - 1);
                }
                audio_play_click();
            } else if (input_accept_pressed()) {
                int ci = tab_idx[page * PICKER_PAGE_SZ + focus_in_page];
                if (ci >= 0 && ci < PICKER_MAX_CANDS && s_cache[ci].state == PREV_FAILED) {
                    audio_play_click();
                    continue;
                }
                if (cands[ci].kind == ART_KIND_COVER) {
                    if (cands[ci].checked) {
                        cands[ci].checked = false;
                    } else {
                        for (int j = 0; j < n_cands; j++) {
                            if (cands[j].kind == ART_KIND_COVER && cands[j].source_bit == cands[ci].source_bit) {
                                cands[j].checked = false;
                            }
                        }
                        cands[ci].checked = true;
                    }
                } else if (cands[ci].kind == ART_KIND_LOGO || cands[ci].kind == ART_KIND_CART) {
                    if (cands[ci].checked) {
                        cands[ci].checked = false;
                    } else {
                        for (int j = 0; j < n_cands; j++) {
                            if (cands[j].kind == cands[ci].kind) cands[j].checked = false;
                        }
                        cands[ci].checked = true;
                    }
                } else {
                    if (cands[ci].checked) {
                        cands[ci].checked = false;
                    } else {
                        int kchk = 0;
                        for (int j = 0; j < n_cands; j++) {
                            if (cands[j].kind == cands[ci].kind && cands[j].checked) kchk++;
                        }
                        if (kchk < 5) cands[ci].checked = true;
                    }
                }
                audio_play_click();
            }
        }
    }
    picker_workers_stop();
    clear_all_cache_textures();
    free(games);
    free(cands);
    return result;
}
