#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"
#include "core/debug_log.h"
#include <psp2/io/fcntl.h>
#include <png.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define MAIN_FONT_CACHE_MAX 40
typedef struct {
    unsigned int size;
    vita2d_font *font;
} SizedFontEntry;
static vita2d_font   *s_fonts[FONT_COUNT] = { NULL };
static SizedFontEntry s_main_sized[MAIN_FONT_CACHE_MAX];
static int            s_main_sized_count = 0;
#define CJK_FONT_CACHE_MAX 2
static SizedFontEntry s_cjk_sized[FONT_COUNT][CJK_FONT_CACHE_MAX];
static int            s_cjk_sized_count[FONT_COUNT] = { 0 };
static void          *s_cjk_buf[FONT_COUNT] = { NULL };
static size_t         s_cjk_sz[FONT_COUNT] = { 0 };
static void          *s_main_ttf_buf = NULL;
static size_t         s_main_ttf_sz = 0;
static void          *s_italic_ttf_buf = NULL;
static size_t         s_italic_ttf_sz = 0;
static vita2d_pgf    *s_pgf_fallback = NULL;
static MfFontId       s_active_font = FONT_MAIN;
static const char *s_font_paths[FONT_COUNT] = {
    "app0:/DATA/font-SawarabiGothic-Regular.ttf",
    "app0:/DATA/font-LiberationSans-Italic.ttf",
    "app0:/DATA/font-NotoSansCJKsc-Regular-Slim.otf",
    "app0:/DATA/font-NotoSansCJKtc-Regular.otf",
    "app0:/DATA/font-NotoSansCJKkr-Regular-Slim.otf"
};
static bool s_main_warm_done = false;
#define PENDING_FREE_MAX 64
static bool s_in_frame = false;
static vita2d_texture *s_pend_tex[PENDING_FREE_MAX];
static vita2d_font *s_pend_font[PENDING_FREE_MAX];
static int s_pend_tex_n = 0, s_pend_font_n = 0;
static void flush_pending_frees(void) {
    if (!s_pend_tex_n && !s_pend_font_n) return;
    vita2d_wait_rendering_done();
    while (s_pend_tex_n) vita2d_free_texture(s_pend_tex[--s_pend_tex_n]);
    while (s_pend_font_n) vita2d_free_font(s_pend_font[--s_pend_font_n]);
}
static void free_font_safe(vita2d_font *f) {
    if (s_in_frame && s_pend_font_n < PENDING_FREE_MAX) {
        s_pend_font[s_pend_font_n++] = f;
        return;
    }
    vita2d_wait_rendering_done();
    vita2d_free_font(f);
}
static vita2d_font *get_or_alloc_main_sized(unsigned int size) {
    if (size == 0) size = 20;
    for (int i = 0; i < s_main_sized_count; i++) {
        if (s_main_sized[i].size == size) return s_main_sized[i].font;
    }
    if (s_main_warm_done && s_main_sized_count > 0) {
        int best = 0;
        unsigned int bd = 0xFFFFFFFFu;
        for (int i = 0; i < s_main_sized_count; i++) {
            unsigned int d = s_main_sized[i].size > size ? s_main_sized[i].size - size : size - s_main_sized[i].size;
            if (d < bd) { bd = d; best = i; }
        }
        return s_main_sized[best].font;
    }
    if (s_main_ttf_buf && s_main_ttf_sz > 0 && s_main_sized_count < MAIN_FONT_CACHE_MAX) {
        vita2d_font *f = vita2d_load_font_mem(s_main_ttf_buf, (unsigned int)s_main_ttf_sz);
        if (f) {
            s_main_sized[s_main_sized_count].size = size;
            s_main_sized[s_main_sized_count].font = f;
            s_main_sized_count++;
            return f;
        }
    }
    return (s_main_sized_count > 0) ? s_main_sized[0].font : s_fonts[FONT_MAIN];
}
void gfx_init(void) {
    vita2d_init_advanced_with_msaa(24 * 1024 * 1024, SCE_GXM_MULTISAMPLE_4X);
    vita2d_set_clear_color(RGBA8(16, 18, 24, 255));
    vita2d_set_vblank_wait(1);
}
void gfx_fonts_init(void) {
    memset(s_main_sized, 0, sizeof(s_main_sized));
    s_main_sized_count = 0;
    s_main_ttf_buf = sys_read_file_all(s_font_paths[FONT_MAIN], &s_main_ttf_sz);
    if (s_main_ttf_buf && s_main_ttf_sz > 0) {
        static const unsigned int warm_sizes[] = { 14, 16, 18, 20, 22, 24, 25, 15, 17, 13, 12, 11, 19, 21, 23, 26, 27, 28, 29, 10, 34, 36, 39, 42, 59, 60 };
        for (size_t i = 0; i < sizeof(warm_sizes) / sizeof(warm_sizes[0]); i++) {
            get_or_alloc_main_sized(warm_sizes[i]);
        }
        s_fonts[FONT_MAIN] = get_or_alloc_main_sized(20);
        s_main_warm_done = true;
    }
    if (!s_fonts[FONT_MAIN]) {
        s_fonts[FONT_MAIN] = vita2d_load_font_file(s_font_paths[FONT_MAIN]);
    }
    if (!s_fonts[FONT_MAIN]) {
        s_pgf_fallback = vita2d_load_default_pgf();
    }
    s_italic_ttf_buf = sys_read_file_all(s_font_paths[FONT_ITALIC], &s_italic_ttf_sz);
    if (s_italic_ttf_buf && s_italic_ttf_sz > 0) {
        s_fonts[FONT_ITALIC] = vita2d_load_font_mem(s_italic_ttf_buf, (unsigned int)s_italic_ttf_sz);
    }
}
void gfx_shutdown(void) {
    for (int i = 0; i < s_main_sized_count; i++) {
        if (s_main_sized[i].font) {
            if (s_fonts[FONT_MAIN] == s_main_sized[i].font) s_fonts[FONT_MAIN] = NULL;
            vita2d_free_font(s_main_sized[i].font);
            s_main_sized[i].font = NULL;
        }
    }
    s_main_sized_count = 0;
    free(s_main_ttf_buf);
    s_main_ttf_buf = NULL;
    s_main_ttf_sz = 0;
    for (int i = 0; i < FONT_COUNT; i++) {
        for (int j = 0; j < s_cjk_sized_count[i]; j++) {
            if (s_cjk_sized[i][j].font) {
                if (s_fonts[i] == s_cjk_sized[i][j].font) s_fonts[i] = NULL;
                vita2d_free_font(s_cjk_sized[i][j].font);
                s_cjk_sized[i][j].font = NULL;
            }
        }
        s_cjk_sized_count[i] = 0;
        free(s_cjk_buf[i]);
        s_cjk_buf[i] = NULL;
        s_cjk_sz[i] = 0;
        if (s_fonts[i]) {
            vita2d_free_font(s_fonts[i]);
            s_fonts[i] = NULL;
        }
    }
    free(s_italic_ttf_buf);
    s_italic_ttf_buf = NULL;
    s_italic_ttf_sz = 0;
    if (s_pgf_fallback) {
        vita2d_free_pgf(s_pgf_fallback);
        s_pgf_fallback = NULL;
    }
    flush_pending_frees();
    vita2d_fini();
}
static volatile bool s_gxm_need_recovery = false;
static volatile uint32_t s_gxm_reserve_fails = 0;
static volatile uint32_t s_gxm_draws_skipped = 0;
static volatile int s_gxm_last_rc = 0;
void gfx_mark_gpu_recovery(void) {
    s_gxm_need_recovery = true;
}
int __real_sceGxmReserveFragmentDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer);
int __wrap_sceGxmReserveFragmentDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer) {
    if (uniformBuffer) *uniformBuffer = NULL;
    int rc = __real_sceGxmReserveFragmentDefaultUniformBuffer(context, uniformBuffer);
    if (rc != SCE_OK) {
        if (uniformBuffer) *uniformBuffer = NULL;
        s_gxm_last_rc = rc;
        s_gxm_reserve_fails++;
        s_gxm_need_recovery = true;
    }
    return rc;
}
int __real_sceGxmReserveVertexDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer);
int __wrap_sceGxmReserveVertexDefaultUniformBuffer(SceGxmContext *context, void **uniformBuffer) {
    if (uniformBuffer) *uniformBuffer = NULL;
    int rc = __real_sceGxmReserveVertexDefaultUniformBuffer(context, uniformBuffer);
    if (rc != SCE_OK) {
        if (uniformBuffer) *uniformBuffer = NULL;
        s_gxm_last_rc = rc;
        s_gxm_reserve_fails++;
        s_gxm_need_recovery = true;
    }
    return rc;
}
int __real_sceGxmDraw(SceGxmContext *context, SceGxmPrimitiveType primType, SceGxmIndexFormat indexType, const void *indexData, unsigned int indexCount);
int __wrap_sceGxmDraw(SceGxmContext *context, SceGxmPrimitiveType primType, SceGxmIndexFormat indexType, const void *indexData, unsigned int indexCount) {
    if (s_gxm_need_recovery) {
        s_gxm_draws_skipped++;
        return SCE_OK;
    }
    return __real_sceGxmDraw(context, primType, indexType, indexData, indexCount);
}
int __real_sceGxmSetUniformDataF(void *uniformBuffer, const SceGxmProgramParameter *parameter,
                                 unsigned int componentOffset, unsigned int componentCount,
                                 const float *sourceData);
int __wrap_sceGxmSetUniformDataF(void *uniformBuffer, const SceGxmProgramParameter *parameter,
                                 unsigned int componentOffset, unsigned int componentCount,
                                 const float *sourceData) {
    if (!uniformBuffer) return SCE_GXM_ERROR_INVALID_POINTER;
    return __real_sceGxmSetUniformDataF(uniformBuffer, parameter, componentOffset, componentCount, sourceData);
}
static uint64_t s_frame_last_ms = 0;
static float s_frame_dt = 1.0f / 60.0f;
float gfx_frame_dt(void) {
    return s_frame_dt;
}
void gfx_begin_frame(void) {
    uint64_t now_ms = sys_get_time_ms();
    if (s_frame_last_ms > 0 && now_ms >= s_frame_last_ms) {
        float dt = (float)(now_ms - s_frame_last_ms) * 0.001f;
        if (dt < 0.004f) dt = 0.004f;
        if (dt > 0.050f) dt = 0.050f;
        s_frame_dt = dt;
    } else {
        s_frame_dt = 1.0f / 60.0f;
    }
    s_frame_last_ms = now_ms;
    flush_pending_frees();
    if (s_gxm_need_recovery || vita2d_pool_free_space() < 3 * 1024 * 1024) {
        s_gxm_need_recovery = false;
        vita2d_wait_rendering_done();
        vita2d_pool_reset();
    }
    vita2d_start_drawing_advanced(NULL, 0);
    vita2d_clear_screen();
    s_in_frame = true;
}
void gfx_end_frame(void) {
    s_in_frame = false;
    vita2d_end_drawing();
    vita2d_swap_buffers();
    if (s_gxm_reserve_fails > 0) {
        uint32_t fails = s_gxm_reserve_fails;
        uint32_t skipped = s_gxm_draws_skipped;
        int rc = s_gxm_last_rc;
        s_gxm_reserve_fails = 0;
        s_gxm_draws_skipped = 0;
        debug_log_flush("gxm_reserve_fail: fails=%lu skipped=%lu rc=0x%08x pool_free=%u",
                        (unsigned long)fails, (unsigned long)skipped,
                        (unsigned int)rc, (unsigned int)vita2d_pool_free_space());
    }
}
void gfx_end_frame_dialog(void) {
    s_in_frame = false;
    vita2d_end_drawing();
    vita2d_common_dialog_update();
    vita2d_swap_buffers();
}
void gfx_set_clip(int x, int y, int w, int h) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w;
    int y1 = y + h;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    vita2d_enable_clipping();
    vita2d_set_clip_rectangle(x0, y0, x1, y1);
}
void gfx_clear_clip(void) {
    vita2d_disable_clipping();
}
vita2d_texture *gfx_load_image_mem(const uint8_t *buf, size_t sz);
vita2d_texture *gfx_load_image(const char *path) {
    if (!path || !path[0]) return NULL;
    size_t sz = 0;
    uint8_t *buf = (uint8_t *)sys_read_file_all(path, &sz);
    if (!buf || sz < 4) {
        free(buf);
        return NULL;
    }
    vita2d_texture *tex = gfx_load_image_mem(buf, sz);
    free(buf);
    return tex;
}
vita2d_texture *gfx_load_image_mem(const uint8_t *buf, size_t sz) {
    if (!buf || sz < 4) return NULL;
    vita2d_texture *tex = NULL;
    if (sz >= 8 && buf[0] == 0x89 && buf[1] == 0x50 && buf[2] == 0x4E && buf[3] == 0x47) {
        tex = vita2d_load_PNG_buffer(buf);
    } else if (buf[0] == 0xFF && buf[1] == 0xD8) {
        tex = vita2d_load_JPEG_buffer(buf, (unsigned long)sz);
    } else if (buf[0] == 'B' && buf[1] == 'M') {
        tex = vita2d_load_BMP_buffer(buf);
    }
    if (tex) {
        vita2d_texture_set_filters(tex, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    }
    return tex;
}
void gfx_free_image(vita2d_texture *tex) {
    if (!tex) return;
    if (s_in_frame && s_pend_tex_n < PENDING_FREE_MAX) {
        s_pend_tex[s_pend_tex_n++] = tex;
        return;
    }
    vita2d_wait_rendering_done();
    vita2d_free_texture(tex);
}
void gfx_fill_rect(float x, float y, float w, float h, unsigned int color) {
    if (w <= 0.0f || h <= 0.0f || (color >> 24) == 0) return;
    vita2d_draw_rectangle(x, y, w, h, color);
}
void gfx_draw_rect_outline(float x, float y, float w, float h, float t, unsigned int color) {
    if (w <= 0.0f || h <= 0.0f || t <= 0.0f) return;
    vita2d_draw_rectangle(x, y, w, t, color);
    vita2d_draw_rectangle(x, y + h - t, w, t, color);
    vita2d_draw_rectangle(x, y + t, t, h - 2.0f * t, color);
    vita2d_draw_rectangle(x + w - t, y + t, t, h - 2.0f * t, color);
}
static void draw_quarter_fan(float cx, float cy, float r, int quad, unsigned int color) {
    int segs = (int)(r * 0.9f) + 6;
    if (segs < 8) segs = 8;
    if (segs > 32) segs = 32;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        (size_t)(segs + 2) * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    static const float sx_e[4] = {  1.0f,  0.0f, -1.0f,  0.0f };
    static const float sy_e[4] = {  0.0f,  1.0f,  0.0f, -1.0f };
    static const float ex_e[4] = {  0.0f, -1.0f,  0.0f,  1.0f };
    static const float ey_e[4] = {  1.0f,  0.0f, -1.0f,  0.0f };
    float start_ang = (float)quad * ((float)M_PI * 0.5f);
    v[0].x = cx; v[0].y = cy; v[0].z = 0.5f; v[0].color = color;
    for (int i = 0; i <= segs; i++) {
        if (i == 0) {
            v[i + 1].x = cx + sx_e[quad] * r;
            v[i + 1].y = cy + sy_e[quad] * r;
        } else if (i == segs) {
            v[i + 1].x = cx + ex_e[quad] * r;
            v[i + 1].y = cy + ey_e[quad] * r;
        } else {
            float a = start_ang + ((float)i / (float)segs) * ((float)M_PI * 0.5f);
            v[i + 1].x = cx + cosf(a) * r;
            v[i + 1].y = cy + sinf(a) * r;
        }
        v[i + 1].z = 0.5f;
        v[i + 1].color = color;
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_FAN, v, segs + 2);
}
void gfx_draw_rounded_rect(float x, float y, float w, float h, float r, unsigned int color) {
    if (w <= 0.0f || h <= 0.0f || (color >> 24) == 0) return;
    if (r <= 1.0f) {
        vita2d_draw_rectangle(x, y, w, h, color);
        return;
    }
    if (r * 2.0f > w) r = w * 0.5f;
    if (r * 2.0f > h) r = h * 0.5f;
    float mid_w = w - 2.0f * r;
    float mid_h = h - 2.0f * r;
    if (mid_w > 0.0f) {
        vita2d_draw_rectangle(x + r, y, mid_w, h, color);
    }
    if (mid_h > 0.0f) {
        vita2d_draw_rectangle(x, y + r, r, mid_h, color);
        vita2d_draw_rectangle(x + w - r, y + r, r, mid_h, color);
    }
    draw_quarter_fan(x + r,     y + r,     r, 2, color);
    draw_quarter_fan(x + w - r, y + r,     r, 3, color);
    draw_quarter_fan(x + w - r, y + h - r, r, 0, color);
    draw_quarter_fan(x + r,     y + h - r, r, 1, color);
}
void gfx_draw_rounded_rect_outline(float x, float y, float w, float h, float r, float t, unsigned int color) {
    if (w <= 0.0f || h <= 0.0f || t <= 0.0f || (color >> 24) == 0) return;
    if (r <= 1.0f) {
        gfx_draw_rect_outline(x, y, w, h, t, color);
        return;
    }
    if (r * 2.0f > w) r = w * 0.5f;
    if (r * 2.0f > h) r = h * 0.5f;
    float mid_w = w - 2.0f * r;
    float mid_h = h - 2.0f * r;
    if (mid_w > 0.0f) {
        vita2d_draw_rectangle(x + r, y, mid_w, t, color);
        vita2d_draw_rectangle(x + r, y + h - t, mid_w, t, color);
    }
    if (mid_h > 0.0f) {
        vita2d_draw_rectangle(x, y + r, t, mid_h, color);
        vita2d_draw_rectangle(x + w - t, y + r, t, mid_h, color);
    }
    gfx_draw_ring(x + r,     y + r,     r, r - t, 180.0f, 270.0f, color);
    gfx_draw_ring(x + w - r, y + r,     r, r - t, 270.0f, 360.0f, color);
    gfx_draw_ring(x + w - r, y + h - r, r, r - t,   0.0f,  90.0f, color);
    gfx_draw_ring(x + r,     y + h - r, r, r - t,  90.0f, 180.0f, color);
}
static unsigned int lerp_rgba(unsigned int c0, unsigned int c1, float t, float alpha_mul) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    int r0 = (int)(c0 & 0xFF), g0 = (int)((c0 >> 8) & 0xFF), b0 = (int)((c0 >> 16) & 0xFF), a0 = (int)((c0 >> 24) & 0xFF);
    int r1 = (int)(c1 & 0xFF), g1 = (int)((c1 >> 8) & 0xFF), b1 = (int)((c1 >> 16) & 0xFF), a1 = (int)((c1 >> 24) & 0xFF);
    int r = r0 + (int)((r1 - r0) * t + 0.5f);
    int g = g0 + (int)((g1 - g0) * t + 0.5f);
    int b = b0 + (int)((b1 - b0) * t + 0.5f);
    int a = (int)((a0 + (a1 - a0) * t) * alpha_mul + 0.5f);
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return ((unsigned int)r) | ((unsigned int)g << 8) | ((unsigned int)b << 16) | ((unsigned int)a << 24);
}
static void draw_shimmer_ring(float x, float y, float w, float h, float r, float t,
                              unsigned int base_col, unsigned int hi_col, float phase, float alpha_mul, bool wide_bright) {
    if (w <= 0.0f || h <= 0.0f || t <= 0.0f) return;
    if (r < 0.0f) r = 0.0f;
    if (r * 2.0f > w) r = w * 0.5f;
    if (r * 2.0f > h) r = h * 0.5f;
    enum { CSEG = 8 };
    static bool s_lut = false;
    static float s_cos[4][CSEG + 1], s_sin[4][CSEG + 1];
    if (!s_lut) {
        const float q0[4] = { 3.14159265f, 4.71238898f, 0.0f, 1.57079633f };
        for (int q = 0; q < 4; q++) {
            for (int k = 0; k <= CSEG; k++) {
                float a = q0[q] + ((float)k / (float)CSEG) * 1.57079633f;
                s_cos[q][k] = cosf(a);
                s_sin[q][k] = sinf(a);
            }
        }
        s_lut = true;
    }
    int seg_per_corner = (r > 1.5f) ? CSEG : 0;
    int pts = 4 * (seg_per_corner + 1);
    int nverts = (pts + 1) * 2;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        (size_t)nverts * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    float cx_mid = x + w * 0.5f;
    float cy_mid = y + h * 0.5f;
    float ri = r - t;
    if (ri < 0.0f) ri = 0.0f;
    const float qx[4] = { x + r,     x + w - r, x + w - r, x + r     };
    const float qy[4] = { y + r,     y + r,     y + h - r, y + h - r };
    const float sx_n[4] = { -1.0f,  1.0f,  1.0f, -1.0f };
    const float sy_n[4] = { -1.0f, -1.0f,  1.0f,  1.0f };
    int vi = 0;
    for (int q = 0; q < 4; q++) {
        for (int k = 0; k <= seg_per_corner; k++) {
            float ox, oy, ix, iy;
            if (seg_per_corner > 0) {
                float cs = s_cos[q][k], sn = s_sin[q][k];
                ox = qx[q] + cs * r;
                oy = qy[q] + sn * r;
                ix = qx[q] + cs * ri;
                iy = qy[q] + sn * ri;
            } else {
                ox = qx[q];
                oy = qy[q];
                ix = qx[q] - sx_n[q] * t;
                iy = qy[q] - sy_n[q] * t;
            }
            float ang = atan2f(oy - cy_mid, ox - cx_mid);
            float s = 0.5f + 0.5f * cosf(ang - phase);
            float sh;
            if (wide_bright) {
                float inv = 1.0f - s;
                sh = 1.0f - inv * inv * inv;
            } else {
                sh = s * s * s;
            }
            unsigned int col = lerp_rgba(base_col, hi_col, sh, alpha_mul);
            v[vi].x = ox; v[vi].y = oy; v[vi].z = 0.5f; v[vi].color = col; vi++;
            v[vi].x = ix; v[vi].y = iy; v[vi].z = 0.5f; v[vi].color = col; vi++;
        }
    }
    v[vi] = v[0]; vi++;
    v[vi] = v[1]; vi++;
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, vi);
}
void gfx_draw_rounded_rect_outline_shimmer(float x, float y, float w, float h, float r, float t,
                                           unsigned int base_color, unsigned int hi_color, float phase, bool halo, bool wide_bright) {
    if (w <= 0.0f || h <= 0.0f || t <= 0.0f) return;
    if (((base_color >> 24) == 0) && ((hi_color >> 24) == 0)) return;
    if (halo) {
        float ex = 1.8f;
        draw_shimmer_ring(x - ex, y - ex, w + ex * 2.0f, h + ex * 2.0f,
                          (r > 1.5f) ? (r + ex) : 0.0f, t + ex * 1.4f,
                          base_color, hi_color, phase, 0.22f, wide_bright);
    }
    draw_shimmer_ring(x, y, w, h, r, t, base_color, hi_color, phase, 1.0f, wide_bright);
}
void gfx_draw_circle(float cx, float cy, float r, unsigned int color) {
    if (r <= 0.0f || (color >> 24) == 0) return;
    vita2d_draw_fill_circle(cx, cy, r, color);
}
void gfx_draw_ring(float cx, float cy, float r_outer, float r_inner, float start_deg, float end_deg, unsigned int color) {
    if (r_outer <= 0.0f || r_inner >= r_outer || (color >> 24) == 0) return;
    if (r_inner < 0.0f) r_inner = 0.0f;
    float span = end_deg - start_deg;
    if (fabsf(span) < 0.1f) return;
    int segs = (int)(fabsf(span) / 2.5f);
    if (segs < 8) segs = 8;
    if (segs > 144) segs = 144;
    size_t nverts = (size_t)(segs + 1) * 2;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        nverts * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    float deg2rad = (float)M_PI / 180.0f;
    for (int i = 0; i <= segs; i++) {
        float a = (start_deg + span * ((float)i / (float)segs)) * deg2rad;
        float ca = cosf(a);
        float sa = sinf(a);
        v[i * 2 + 0].x = cx + ca * r_outer;
        v[i * 2 + 0].y = cy + sa * r_outer;
        v[i * 2 + 0].z = 0.5f;
        v[i * 2 + 0].color = color;
        v[i * 2 + 1].x = cx + ca * r_inner;
        v[i * 2 + 1].y = cy + sa * r_inner;
        v[i * 2 + 1].z = 0.5f;
        v[i * 2 + 1].color = color;
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, nverts);
}
void gfx_draw_gradient_v(float x, float y, float w, float h, unsigned int top_col, unsigned int bot_col) {
    if (w <= 0.0f || h <= 0.0f) return;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        4 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    v[0] = (vita2d_color_vertex){ x,     y,     0.5f, top_col };
    v[1] = (vita2d_color_vertex){ x + w, y,     0.5f, top_col };
    v[2] = (vita2d_color_vertex){ x,     y + h, 0.5f, bot_col };
    v[3] = (vita2d_color_vertex){ x + w, y + h, 0.5f, bot_col };
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4);
}
void gfx_draw_gradient_h(float x, float y, float w, float h, unsigned int left_col, unsigned int right_col) {
    if (w <= 0.0f || h <= 0.0f) return;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        4 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    v[0] = (vita2d_color_vertex){ x,     y,     0.5f, left_col };
    v[1] = (vita2d_color_vertex){ x + w, y,     0.5f, right_col };
    v[2] = (vita2d_color_vertex){ x,     y + h, 0.5f, left_col };
    v[3] = (vita2d_color_vertex){ x + w, y + h, 0.5f, right_col };
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4);
}
void gfx_draw_line(float x0, float y0, float x1, float y1, unsigned int color) {
    vita2d_draw_line(x0, y0, x1, y1, color);
}
void gfx_draw_image(const vita2d_texture *tex, float x, float y) {
    if (!tex) return;
    vita2d_draw_texture(tex, x, y);
}
void gfx_draw_image_tint(const vita2d_texture *tex, float x, float y, unsigned int color) {
    if (!tex) return;
    vita2d_draw_texture_tint(tex, x, y, color);
}
void gfx_draw_image_scaled(const vita2d_texture *tex, float x, float y, float target_w, float target_h, unsigned int color) {
    if (!tex) return;
    float tw = (float)vita2d_texture_get_width(tex);
    float th = (float)vita2d_texture_get_height(tex);
    if (tw <= 0.0f || th <= 0.0f) return;
    vita2d_draw_texture_tint_scale(tex, x, y, target_w / tw, target_h / th, color);
}
void gfx_set_active_font(MfFontId id) {
    if (id < 0 || id >= FONT_COUNT) id = FONT_MAIN;
    if (id != FONT_MAIN && id != FONT_ITALIC && s_active_font != id) {
        for (int i = 0; i < FONT_COUNT; i++) {
            if (i == id || (i != FONT_CJK_SC && i != FONT_CJK_TC && i != FONT_CJK_KR)) continue;
            if (s_cjk_sized_count[i] > 1) {
                for (int j = 1; j < s_cjk_sized_count[i]; j++) {
                    if (s_cjk_sized[i][j].font) {
                        free_font_safe(s_cjk_sized[i][j].font);
                        s_cjk_sized[i][j].font = NULL;
                    }
                }
                s_cjk_sized_count[i] = 1;
                s_fonts[i] = s_cjk_sized[i][0].font;
            }
        }
    }
    if (id == FONT_CJK_SC || id == FONT_CJK_TC || id == FONT_CJK_KR) {
        s_active_font = id;
        return;
    }
    if (!s_fonts[id] && sys_does_file_exist(s_font_paths[id])) {
        s_fonts[id] = vita2d_load_font_file(s_font_paths[id]);
    }
    s_active_font = s_fonts[id] ? id : FONT_MAIN;
}
void gfx_set_font_by_lang(const char *lang_code) {
    if (!lang_code) { gfx_set_active_font(FONT_MAIN); return; }
    if (strcmp(lang_code, "CN_S") == 0) gfx_set_active_font(FONT_CJK_SC);
    else if (strcmp(lang_code, "CN_T") == 0) gfx_set_active_font(FONT_CJK_TC);
    else if (strcmp(lang_code, "KO") == 0) gfx_set_active_font(FONT_CJK_KR);
    else gfx_set_active_font(FONT_MAIN);
}
static vita2d_font *font_ptr_for_size(MfFontId id, unsigned int size) {
    if (id < 0 || id >= FONT_COUNT) id = s_active_font;
    if (id == FONT_MAIN) {
        vita2d_font *mf = get_or_alloc_main_sized(size);
        if (mf) return mf;
    }
    if (id == FONT_CJK_SC || id == FONT_CJK_TC || id == FONT_CJK_KR) {
        if (size == 0) size = 20;
        unsigned int bucket = (id != s_active_font) ? 21 : ((size <= 17) ? 15 : 22);
        for (int i = 0; i < s_cjk_sized_count[id]; i++) {
            if (s_cjk_sized[id][i].size == bucket) return s_cjk_sized[id][i].font;
        }
        int max_slots = (id == s_active_font) ? CJK_FONT_CACHE_MAX : 1;
        if (s_cjk_sized_count[id] < max_slots) {
            static bool s_cjk_missing[FONT_COUNT];
            if (!s_cjk_buf[id] && !s_cjk_missing[id]) {
                if (sys_does_file_exist(s_font_paths[id])) {
                    s_cjk_buf[id] = sys_read_file_all(s_font_paths[id], &s_cjk_sz[id]);
                }
                if (!s_cjk_buf[id] || s_cjk_sz[id] == 0) s_cjk_missing[id] = true;
            }
            if (s_cjk_buf[id] && s_cjk_sz[id] > 0) {
                vita2d_font *cf = vita2d_load_font_mem(s_cjk_buf[id], (unsigned int)s_cjk_sz[id]);
                if (cf) {
                    s_cjk_sized[id][s_cjk_sized_count[id]].size = bucket;
                    s_cjk_sized[id][s_cjk_sized_count[id]].font = cf;
                    s_cjk_sized_count[id]++;
                    if (!s_fonts[id]) s_fonts[id] = cf;
                    return cf;
                }
            }
        }
        if (s_cjk_sized_count[id] > 0) {
            int best = 0;
            unsigned int bd = 0xFFFFFFFFu;
            for (int i = 0; i < s_cjk_sized_count[id]; i++) {
                unsigned int d = s_cjk_sized[id][i].size > bucket ? s_cjk_sized[id][i].size - bucket : bucket - s_cjk_sized[id][i].size;
                if (d < bd) { bd = d; best = i; }
            }
            return s_cjk_sized[id][best].font;
        }
    }
    if (!s_fonts[id] && sys_does_file_exist(s_font_paths[id])) {
        s_fonts[id] = vita2d_load_font_file(s_font_paths[id]);
    }
    if (s_fonts[id]) return s_fonts[id];
    return get_or_alloc_main_sized(size);
}
static bool is_ascii_only(const char *s) {
    if (!s) return true;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p >= 0x80) return false;
    }
    return true;
}
int gfx_text_width_font(MfFontId id, const char *text, unsigned int size) {
    if (!text || !text[0]) return 0;
    if ((id == FONT_CJK_SC || id == FONT_CJK_TC || id == FONT_CJK_KR) && is_ascii_only(text)) {
        id = FONT_MAIN;
    }
    vita2d_font *f = font_ptr_for_size(id, size);
    if (f) return vita2d_font_text_width(f, size, text);
    if (s_pgf_fallback) return vita2d_pgf_text_width(s_pgf_fallback, (float)size / 20.0f, text);
    return (int)(strlen(text) * (size / 2));
}
int gfx_text_width(const char *text, unsigned int size) {
    return gfx_text_width_font(s_active_font, text, size);
}
void gfx_draw_text_font(MfFontId id, float x, float y, unsigned int size, unsigned int color, const char *text) {
    if (!text || !text[0] || (color >> 24) == 0) return;
    if ((id == FONT_CJK_SC || id == FONT_CJK_TC || id == FONT_CJK_KR) && is_ascii_only(text)) {
        id = FONT_MAIN;
    }
    int px = (int)floorf(x + 0.5f);
    int py = (int)floorf(y + (float)size + 0.5f);
    vita2d_font *f = font_ptr_for_size(id, size);
    if (f) {
        vita2d_font_draw_text(f, px, py, color, size, text);
    } else if (s_pgf_fallback) {
        vita2d_pgf_draw_text(s_pgf_fallback, px, py, color, (float)size / 20.0f, text);
    }
}
void gfx_draw_text(float x, float y, unsigned int size, unsigned int color, const char *text) {
    gfx_draw_text_font(s_active_font, x, y, size, color, text);
}
void gfx_fit_text(char *out, size_t out_sz, const char *text, unsigned int size, float max_w) {
    if (!out || out_sz == 0) return;
    if (!text || !text[0] || max_w <= 4.0f) { out[0] = '\0'; return; }
    if ((float)gfx_text_width(text, size) <= max_w) {
        snprintf(out, out_sz, "%s", text);
        return;
    }
    char buf[512];
    snprintf(buf, sizeof(buf), "%s", text);
    size_t len = strlen(buf);
    while (len > 0) {
        while (len > 0 && ((unsigned char)buf[len - 1] & 0xC0) == 0x80) len--;
        if (len > 0) len--;
        buf[len] = '\0';
        char tmp[520];
        snprintf(tmp, sizeof(tmp), "%s...", buf);
        if ((float)gfx_text_width(tmp, size) <= max_w) {
            snprintf(out, out_sz, "%s", tmp);
            return;
        }
    }
    snprintf(out, out_sz, "...");
}
static uint32_t next_utf8_cp(const char *s, size_t *step) {
    const unsigned char *p = (const unsigned char *)s;
    if (p[0] < 0x80) { *step = 1; return p[0]; }
    if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        *step = 2;
        return ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    }
    if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        *step = 3;
        return ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    }
    if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        *step = 4;
        return ((uint32_t)(p[0] & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) | ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    }
    *step = 1;
    return p[0];
}
static bool is_cjk_cp(uint32_t cp) {
    return (cp >= 0x3000 && cp <= 0x30FF) ||
           (cp >= 0x3400 && cp <= 0x9FFF) ||
           (cp >= 0xAC00 && cp <= 0xD7AF) ||
           (cp >= 0xF900 && cp <= 0xFAFF) ||
           (cp >= 0xFF00 && cp <= 0xFFEF);
}
static size_t fit_utf8_chars_width(const char *s, unsigned int size, float max_w) {
    size_t len = 0;
    size_t best = 0;
    char tmp[512];
    while (s[len] && s[len] != '\n') {
        size_t st = 1;
        next_utf8_cp(s + len, &st);
        if (len + st >= sizeof(tmp)) break;
        memcpy(tmp + len, s + len, st);
        tmp[len + st] = '\0';
        if (len > 0 && (float)gfx_text_width(tmp, size) > max_w) break;
        len += st;
        best = len;
    }
    return best > 0 ? best : len;
}
static bool text_has_cjk(const char *s) {
    if (!s) return false;
    while (*s) {
        size_t st = 1;
        uint32_t cp = next_utf8_cp(s, &st);
        if (is_cjk_cp(cp)) return true;
        s += st;
    }
    return false;
}
int gfx_wrap2(const char *text, unsigned int size, float max_w, char *line1, size_t s1, char *line2, size_t s2) {
    if (line1 && s1 > 0) line1[0] = '\0';
    if (line2 && s2 > 0) line2[0] = '\0';
    if (!text || !text[0]) return 0;
    if ((float)gfx_text_width(text, size) <= max_w) {
        snprintf(line1, s1, "%s", text);
        return 1;
    }
    if (text_has_cjk(text) && !strchr(text, ' ')) {
        size_t cut = fit_utf8_chars_width(text, size, max_w);
        if (cut == 0) { gfx_fit_text(line1, s1, text, size, max_w); return 1; }
        size_t c1 = cut < (s1 - 1) ? cut : (s1 - 1);
        memcpy(line1, text, c1);
        line1[c1] = '\0';
        const char *rem = text + cut;
        if (*rem) {
            gfx_fit_text(line2, s2, rem, size, max_w);
            return 2;
        }
        return 1;
    }
    char copy[512];
    snprintf(copy, sizeof(copy), "%s", text);
    char l1[256] = "";
    char *p = copy;
    char *rem = NULL;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        char *sp = strchr(p, ' ');
        char word[128];
        if (sp) {
            size_t wl = (size_t)(sp - p);
            if (wl >= sizeof(word)) wl = sizeof(word) - 1;
            memcpy(word, p, wl);
            word[wl] = '\0';
        } else {
            snprintf(word, sizeof(word), "%s", p);
        }
        char cand[256];
        if (l1[0]) snprintf(cand, sizeof(cand), "%s %s", l1, word);
        else snprintf(cand, sizeof(cand), "%s", word);
        if (l1[0] && (float)gfx_text_width(cand, size) > max_w) {
            rem = p;
            break;
        }
        snprintf(l1, sizeof(l1), "%s", cand);
        p = sp ? (sp + 1) : (p + strlen(p));
    }
    if (!l1[0]) {
        if (text_has_cjk(text)) {
            size_t cut = fit_utf8_chars_width(text, size, max_w);
            if (cut > 0) {
                size_t c1 = cut < (s1 - 1) ? cut : (s1 - 1);
                memcpy(line1, text, c1);
                line1[c1] = '\0';
                if (text[cut]) {
                    gfx_fit_text(line2, s2, text + cut, size, max_w);
                    return 2;
                }
                return 1;
            }
        }
        gfx_fit_text(line1, s1, text, size, max_w);
        return 1;
    }
    gfx_fit_text(line1, s1, l1, size, max_w);
    if (rem && *rem) {
        gfx_fit_text(line2, s2, rem, size, max_w);
        return 2;
    }
    return 1;
}
void gfx_draw_text_center(float cx, float y, unsigned int size, unsigned int color, const char *text) {
    int w = gfx_text_width(text, size);
    gfx_draw_text(cx - (float)w * 0.5f, y, size, color, text);
}
void gfx_draw_text_clipped(float x, float y, float max_w, unsigned int size, unsigned int color, const char *text) {
    if (!text || !text[0] || max_w <= 4.0f) return;
    if ((float)gfx_text_width(text, size) <= max_w) {
        gfx_draw_text(x, y, size, color, text);
        return;
    }
    char buf[512];
    snprintf(buf, sizeof(buf), "%s", text);
    size_t len = strlen(buf);
    while (len > 0) {
        while (len > 0 && ((unsigned char)buf[len - 1] & 0xC0) == 0x80) len--;
        if (len > 0) len--;
        buf[len] = '\0';
        char tmp[520];
        snprintf(tmp, sizeof(tmp), "%s...", buf);
        if ((float)gfx_text_width(tmp, size) <= max_w) {
            gfx_draw_text(x, y, size, color, tmp);
            return;
        }
    }
}
int gfx_draw_text_wrapped(float x, float y, float max_w, float line_h, unsigned int size, unsigned int color, const char *text, int max_lines) {
    if (!text || !text[0]) return 0;
    enum { WC_MAX_LINES = 16 };
    static bool s_wc_valid = false;
    static float s_wc_max_w = 0.0f;
    static unsigned int s_wc_size = 0;
    static int s_wc_max_lines = 0;
    static char s_wc_text[2048];
    static char s_wc_lines[WC_MAX_LINES][512];
    static int s_wc_nlines = 0;
    if (s_wc_valid && s_wc_max_w == max_w && s_wc_size == size &&
        s_wc_max_lines == max_lines && strcmp(s_wc_text, text) == 0) {
        for (int i = 0; i < s_wc_nlines; i++) {
            gfx_draw_text(x, y + (float)i * line_h, size, color, s_wc_lines[i]);
        }
        return s_wc_nlines;
    }
    char copy[2048];
    snprintf(copy, sizeof(copy), "%s", text);
    int drawn = 0;
    char line[512] = "";
    char *p = copy;
    bool can_cache = (strlen(text) < sizeof(s_wc_text)) && (max_lines > 0 && max_lines <= WC_MAX_LINES);
    int cn = 0;
    while (*p && (max_lines <= 0 || drawn < max_lines)) {
        char *nl = strchr(p, '\n');
        char *sp = strchr(p, ' ');
        char word[256];
        bool has_nl = false;
        if (nl && (!sp || nl < sp)) {
            size_t wl = (size_t)(nl - p);
            if (wl >= sizeof(word)) wl = sizeof(word) - 1;
            memcpy(word, p, wl);
            word[wl] = '\0';
            p = nl + 1;
            has_nl = true;
        } else if (sp) {
            size_t wl = (size_t)(sp - p);
            if (wl >= sizeof(word)) wl = sizeof(word) - 1;
            memcpy(word, p, wl);
            word[wl] = '\0';
            p = sp + 1;
        } else {
            snprintf(word, sizeof(word), "%s", p);
            p += strlen(p);
        }
        char cand[512];
        if (line[0]) snprintf(cand, sizeof(cand), "%s %s", line, word);
        else snprintf(cand, sizeof(cand), "%s", word);
        if ((float)gfx_text_width(word, size) > max_w && text_has_cjk(word)) {
            if (line[0] && (max_lines <= 0 || drawn < max_lines)) {
                if (can_cache && cn < WC_MAX_LINES) snprintf(s_wc_lines[cn++], sizeof(s_wc_lines[0]), "%s", line);
                gfx_draw_text(x, y + drawn * line_h, size, color, line);
                drawn++;
                line[0] = '\0';
            }
            const char *wp = word;
            while (*wp && (max_lines <= 0 || drawn < max_lines)) {
                size_t cut = fit_utf8_chars_width(wp, size, max_w);
                if (cut == 0) break;
                char chunk[512];
                size_t cl = cut < (sizeof(chunk) - 1) ? cut : (sizeof(chunk) - 1);
                memcpy(chunk, wp, cl);
                chunk[cl] = '\0';
                wp += cut;
                if (*wp) {
                    if (can_cache && cn < WC_MAX_LINES) snprintf(s_wc_lines[cn++], sizeof(s_wc_lines[0]), "%s", chunk);
                    gfx_draw_text(x, y + drawn * line_h, size, color, chunk);
                    drawn++;
                } else {
                    snprintf(line, sizeof(line), "%s", chunk);
                }
            }
        } else if (line[0] && (float)gfx_text_width(cand, size) > max_w) {
            if (can_cache && cn < WC_MAX_LINES) snprintf(s_wc_lines[cn++], sizeof(s_wc_lines[0]), "%s", line);
            gfx_draw_text(x, y + drawn * line_h, size, color, line);
            drawn++;
            snprintf(line, sizeof(line), "%s", word);
        } else {
            snprintf(line, sizeof(line), "%s", cand);
        }
        if (has_nl && (max_lines <= 0 || drawn < max_lines)) {
            if (can_cache && cn < WC_MAX_LINES) snprintf(s_wc_lines[cn++], sizeof(s_wc_lines[0]), "%s", line);
            gfx_draw_text(x, y + drawn * line_h, size, color, line);
            drawn++;
            line[0] = '\0';
        }
    }
    if (line[0] && (max_lines <= 0 || drawn < max_lines)) {
        if (can_cache && cn < WC_MAX_LINES) snprintf(s_wc_lines[cn++], sizeof(s_wc_lines[0]), "%s", line);
        gfx_draw_text(x, y + drawn * line_h, size, color, line);
        drawn++;
    }
    if (can_cache) {
        s_wc_valid = true;
        s_wc_max_w = max_w;
        s_wc_size = size;
        s_wc_max_lines = max_lines;
        snprintf(s_wc_text, sizeof(s_wc_text), "%s", text);
        s_wc_nlines = cn;
    }
    return drawn;
}
