#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"

#include <psp2/io/fcntl.h>
#include <png.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MAIN_FONT_CACHE_MAX 16

typedef struct {
    unsigned int size;
    vita2d_font *font;
} SizedFontEntry;

static vita2d_font   *s_fonts[FONT_COUNT] = { NULL };
static SizedFontEntry s_main_sized[MAIN_FONT_CACHE_MAX];
static int            s_main_sized_count = 0;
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

static vita2d_font *get_or_alloc_main_sized(unsigned int size) {
    if (size == 0) size = 20;
    for (int i = 0; i < s_main_sized_count; i++) {
        if (s_main_sized[i].size == size) return s_main_sized[i].font;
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
    /* 4x MSAA smooths every polygon edge (uses more GPU and video memory). */
    vita2d_init_advanced_with_msaa(24 * 1024 * 1024, SCE_GXM_MULTISAMPLE_4X);
    vita2d_set_clear_color(RGBA8(16, 18, 24, 255));
    vita2d_set_vblank_wait(1);

    memset(s_main_sized, 0, sizeof(s_main_sized));
    s_main_sized_count = 0;
    s_main_ttf_buf = sys_read_file_all(s_font_paths[FONT_MAIN], &s_main_ttf_sz);
    if (s_main_ttf_buf && s_main_ttf_sz > 0) {
        static const unsigned int warm_sizes[] = { 14, 16, 18, 20, 22, 24, 25 };
        for (size_t i = 0; i < sizeof(warm_sizes) / sizeof(warm_sizes[0]); i++) {
            get_or_alloc_main_sized(warm_sizes[i]);
        }
        s_fonts[FONT_MAIN] = get_or_alloc_main_sized(20);
    }
    if (!s_fonts[FONT_MAIN]) {
        s_fonts[FONT_MAIN] = vita2d_load_font_file(s_font_paths[FONT_MAIN]);
    }
    if (!s_fonts[FONT_MAIN]) {
        s_pgf_fallback = vita2d_load_default_pgf();
    }
    /* Pre-load italic font used by "Continue Playing" so first highlight move never hits disk.
       Keep buffer alive until gfx_shutdown(): vita2d_load_font_mem() retains the pointer for FTC_Manager_LookupFace. */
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
    vita2d_fini();
}

void gfx_begin_frame(void) {
    /* vita2d_start_drawing() resets pool_index = 0 every frame even while the SGX543 GPU
       is still asynchronously reading the previous frame's triple-buffered vertices from
       the same pool, causing graphical flickering whenever tiles animate/scroll.
       Instead, advance continuously through the 16 MB vertex pool and only wait + wrap
       when < 4 MB remains. */
    if (vita2d_pool_free_space() < 3 * 1024 * 1024) {
        vita2d_wait_rendering_done();
        vita2d_pool_reset();
    }
    vita2d_start_drawing_advanced(NULL, 0);
    vita2d_clear_screen();
}

void gfx_end_frame(void) {
    vita2d_end_drawing();
    vita2d_swap_buffers();
}

void gfx_end_frame_dialog(void) {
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

bool gfx_is_valid_image_file(const char *path) {
    if (!path || !path[0]) return false;
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return false;
    uint8_t hdr[16];
    int rd = sceIoRead(fd, hdr, sizeof(hdr));
    sceIoClose(fd);
    if (rd < 8) return false;

    /* PNG */
    if (hdr[0] == 0x89 && hdr[1] == 0x50 && hdr[2] == 0x4E && hdr[3] == 0x47 &&
        hdr[4] == 0x0D && hdr[5] == 0x0A && hdr[6] == 0x1A && hdr[7] == 0x0A) {
        return true;
    }
    /* JPEG */
    if (hdr[0] == 0xFF && hdr[1] == 0xD8 && hdr[2] == 0xFF) {
        return true;
    }
    /* BMP */
    if (hdr[0] == 'B' && hdr[1] == 'M') {
        return true;
    }
    return false;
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
    if (tex) {
        vita2d_wait_rendering_done();
        vita2d_free_texture(tex);
    }
}

bool gfx_save_png(const char *path, const vita2d_texture *tex) {
    if (!path || !tex) return false;
    uint32_t w = vita2d_texture_get_width(tex);
    uint32_t h = vita2d_texture_get_height(tex);
    uint32_t stride = vita2d_texture_get_stride(tex);
    const uint8_t *data = (const uint8_t *)vita2d_texture_get_datap(tex);
    if (!data || w == 0 || h == 0) return false;

    FILE *fp = fopen(path, "wb");
    if (!fp) return false;

    png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info_ptr = png_ptr ? png_create_info_struct(png_ptr) : NULL;
    if (!png_ptr || !info_ptr || setjmp(png_jmpbuf(png_ptr))) {
        if (png_ptr) png_destroy_write_struct(&png_ptr, info_ptr ? &info_ptr : NULL);
        fclose(fp);
        return false;
    }

    png_init_io(png_ptr, fp);
    png_set_IHDR(png_ptr, info_ptr, w, h, 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png_ptr, info_ptr);

    for (uint32_t y = 0; y < h; y++) {
        png_write_row(png_ptr, (png_bytep)(data + y * stride));
    }
    png_write_end(png_ptr, NULL);
    png_destroy_write_struct(&png_ptr, &info_ptr);
    fclose(fp);
    return true;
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
    int segs = (int)(r * 0.9f) + 6; /* radius-based: same look, far fewer vertices on small corners */
    if (segs < 8) segs = 8;
    if (segs > 32) segs = 32;
    vita2d_color_vertex *v = (vita2d_color_vertex *)vita2d_pool_memalign(
        (size_t)(segs + 2) * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!v) return;
    /* quad: 0=BR(0..90), 1=BL(90..180), 2=TL(180..270), 3=TR(270..360) */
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
        /* Quadrants: 0=[180..270] TL, 1=[270..360] TR, 2=[0..90] BR, 3=[90..180] BL */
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
    /* Sharp corner unit normals when r <= 1.5f */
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

void gfx_draw_image_part(const vita2d_texture *tex, float x, float y,
                         float src_x, float src_y, float src_w, float src_h,
                         float target_w, float target_h, unsigned int color) {
    if (!tex || src_w <= 0.0f || src_h <= 0.0f) return;
    vita2d_draw_texture_tint_part_scale(tex, x, y, src_x, src_y, src_w, src_h,
                                        target_w / src_w, target_h / src_h, color);
}

void gfx_draw_image_extended(const vita2d_texture *tex, float x, float y,
                             float src_x, float src_y, float src_w, float src_h,
                             float scale_x, float scale_y, float rad, unsigned int color) {
    if (!tex) return;
    if (src_w <= 0.0f || src_h <= 0.0f) {
        src_w = (float)vita2d_texture_get_width(tex);
        src_h = (float)vita2d_texture_get_height(tex);
    }
    vita2d_draw_texture_part_tint_scale_rotate(tex, x, y, src_x, src_y, src_w, src_h,
                                               scale_x, scale_y, rad, color);
}

void gfx_set_active_font(MfFontId id) {
    if (id < 0 || id >= FONT_COUNT) id = FONT_MAIN;
    if (!s_fonts[id] && sys_does_file_exist(s_font_paths[id])) {
        s_fonts[id] = vita2d_load_font_file(s_font_paths[id]);
    }
    s_active_font = s_fonts[id] ? id : FONT_MAIN;
}

void gfx_set_font_by_lang(const char *lang_code) {
    if (!lang_code) { gfx_set_active_font(FONT_MAIN); return; }
    if (strcmp(lang_code, "CN_S") == 0) gfx_set_active_font(FONT_CJK_SC);
    else if (strcmp(lang_code, "CN_T") == 0 || strcmp(lang_code, "JA") == 0 || strcmp(lang_code, "JA_ryu") == 0)
        gfx_set_active_font(FONT_CJK_TC);
    else if (strcmp(lang_code, "KO") == 0) gfx_set_active_font(FONT_CJK_KR);
    else gfx_set_active_font(FONT_MAIN);
}

static vita2d_font *font_ptr_for_size(MfFontId id, unsigned int size) {
    if (id < 0 || id >= FONT_COUNT) id = s_active_font;
    if (id == FONT_MAIN) {
        vita2d_font *mf = get_or_alloc_main_sized(size);
        if (mf) return mf;
    }
    if (!s_fonts[id] && sys_does_file_exist(s_font_paths[id])) {
        s_fonts[id] = vita2d_load_font_file(s_font_paths[id]);
    }
    if (s_fonts[id]) return s_fonts[id];
    return get_or_alloc_main_sized(size);
}

int gfx_text_width_font(MfFontId id, const char *text, unsigned int size) {
    if (!text || !text[0]) return 0;
    vita2d_font *f = font_ptr_for_size(id, size);
    if (f) return vita2d_font_text_width(f, size, text);
    if (s_pgf_fallback) return vita2d_pgf_text_width(s_pgf_fallback, (float)size / 20.0f, text);
    return (int)(strlen(text) * (size / 2));
}

int gfx_text_width(const char *text, unsigned int size) {
    return gfx_text_width_font(s_active_font, text, size);
}

int gfx_text_height(const char *text, unsigned int size) {
    if (!text || !text[0]) return (int)size;
    vita2d_font *f = font_ptr_for_size(s_active_font, size);
    if (f) return vita2d_font_text_height(f, size, text);
    if (s_pgf_fallback) return vita2d_pgf_text_height(s_pgf_fallback, (float)size / 20.0f, text);
    return (int)size;
}

void gfx_draw_text_font(MfFontId id, float x, float y, unsigned int size, unsigned int color, const char *text) {
    if (!text || !text[0] || (color >> 24) == 0) return;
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

int gfx_wrap2(const char *text, unsigned int size, float max_w, char *line1, size_t s1, char *line2, size_t s2) {
    if (line1 && s1 > 0) line1[0] = '\0';
    if (line2 && s2 > 0) line2[0] = '\0';
    if (!text || !text[0]) return 0;
    if ((float)gfx_text_width(text, size) <= max_w) {
        snprintf(line1, s1, "%s", text);
        return 1;
    }
    /* Word-wrap into up to 2 lines matching xbox_wrap2 */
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
        /* Single huge word: split cleanly via fit */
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

void gfx_draw_text_right(float rx, float y, unsigned int size, unsigned int color, const char *text) {
    int w = gfx_text_width(text, size);
    gfx_draw_text(rx - (float)w, y, size, color, text);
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
        /* Step back one UTF-8 character */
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
    char copy[2048];
    snprintf(copy, sizeof(copy), "%s", text);

    int drawn = 0;
    char line[512] = "";
    char *p = copy;

    while (*p && (max_lines <= 0 || drawn < max_lines)) {
        /* Handle explicit newline */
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

        if (line[0] && (float)gfx_text_width(cand, size) > max_w) {
            gfx_draw_text(x, y + drawn * line_h, size, color, line);
            drawn++;
            snprintf(line, sizeof(line), "%s", word);
        } else {
            snprintf(line, sizeof(line), "%s", cand);
        }

        if (has_nl && (max_lines <= 0 || drawn < max_lines)) {
            gfx_draw_text(x, y + drawn * line_h, size, color, line);
            drawn++;
            line[0] = '\0';
        }
    }
    if (line[0] && (max_lines <= 0 || drawn < max_lines)) {
        gfx_draw_text(x, y + drawn * line_h, size, color, line);
        drawn++;
    }
    return drawn;
}
