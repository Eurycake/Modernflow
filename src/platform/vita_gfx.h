#ifndef MODERNFLOW_VITA_GFX_H
#define MODERNFLOW_VITA_GFX_H

#include <vita2d.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCREEN_W 960
#define SCREEN_H 544

typedef enum {
    FONT_MAIN = 0,
    FONT_ITALIC,
    FONT_CJK_SC,
    FONT_CJK_TC,
    FONT_CJK_KR,
    FONT_COUNT
} MfFontId;

/* Top y that centres a line of text on cy (caps/digits). */
#define GFX_TEXT_MID(cy, size) ((cy) - 0.64f * (float)(size))

void gfx_init(void);
void gfx_shutdown(void);

void gfx_begin_frame(void);
void gfx_end_frame(void);
void gfx_end_frame_dialog(void);

void gfx_set_clip(int x, int y, int w, int h);
void gfx_clear_clip(void);

/* Color helpers (vita2d ABGR8888: RGBA8 macro) */
static inline unsigned int gfx_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return RGBA8(r, g, b, a);
}
static inline unsigned int gfx_color_alpha(unsigned int c, uint8_t a) {
    return (c & 0x00FFFFFFU) | ((unsigned int)a << 24);
}

/* Image loading & saving */
bool gfx_is_valid_image_file(const char *path);
vita2d_texture *gfx_load_image(const char *path);
vita2d_texture *gfx_load_image_mem(const uint8_t *buf, size_t sz);
void gfx_free_image(vita2d_texture *tex);
bool gfx_save_png(const char *path, const vita2d_texture *tex);

/* 2D Primitives */
void gfx_fill_rect(float x, float y, float w, float h, unsigned int color);
void gfx_draw_rect_outline(float x, float y, float w, float h, float thickness, unsigned int color);
void gfx_draw_rounded_rect(float x, float y, float w, float h, float r, unsigned int color);
void gfx_draw_rounded_rect_outline(float x, float y, float w, float h, float r, float thickness, unsigned int color);
void gfx_draw_rounded_rect_outline_shimmer(float x, float y, float w, float h, float r, float thickness,
                                           unsigned int base_color, unsigned int hi_color, float phase, bool halo, bool wide_bright);
void gfx_draw_circle(float cx, float cy, float r, unsigned int color);
void gfx_draw_ring(float cx, float cy, float r_outer, float r_inner, float start_deg, float end_deg, unsigned int color);
void gfx_draw_gradient_v(float x, float y, float w, float h, unsigned int top_col, unsigned int bot_col);
void gfx_draw_gradient_h(float x, float y, float w, float h, unsigned int left_col, unsigned int right_col);
void gfx_draw_line(float x0, float y0, float x1, float y1, unsigned int color);

/* Images */
void gfx_draw_image(const vita2d_texture *tex, float x, float y);
void gfx_draw_image_tint(const vita2d_texture *tex, float x, float y, unsigned int color);
void gfx_draw_image_scaled(const vita2d_texture *tex, float x, float y, float target_w, float target_h, unsigned int color);
void gfx_draw_image_part(const vita2d_texture *tex, float x, float y,
                         float src_x, float src_y, float src_w, float src_h,
                         float target_w, float target_h, unsigned int color);
void gfx_draw_image_extended(const vita2d_texture *tex, float x, float y,
                             float src_x, float src_y, float src_w, float src_h,
                             float scale_x, float scale_y, float rad, unsigned int color);

/* Fonts & Text */
void gfx_set_active_font(MfFontId id);
void gfx_set_font_by_lang(const char *lang_code);
int gfx_text_width(const char *text, unsigned int size);
int gfx_text_width_font(MfFontId id, const char *text, unsigned int size);
int gfx_text_height(const char *text, unsigned int size);
void gfx_draw_text(float x, float y, unsigned int size, unsigned int color, const char *text);
void gfx_draw_text_font(MfFontId id, float x, float y, unsigned int size, unsigned int color, const char *text);
void gfx_draw_text_center(float cx, float y, unsigned int size, unsigned int color, const char *text);
void gfx_draw_text_right(float rx, float y, unsigned int size, unsigned int color, const char *text);
void gfx_draw_text_clipped(float x, float y, float max_w, unsigned int size, unsigned int color, const char *text);
void gfx_fit_text(char *out, size_t out_sz, const char *text, unsigned int size, float max_w);
int gfx_wrap2(const char *text, unsigned int size, float max_w, char *line1, size_t s1, char *line2, size_t s2);
int gfx_draw_text_wrapped(float x, float y, float max_w, float line_h, unsigned int size, unsigned int color, const char *text, int max_lines);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_VITA_GFX_H */
