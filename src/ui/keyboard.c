#include "ui/keyboard.h"
#include "ui/ui_common.h"
#include "core/systems.h"
#include "platform/async_tex.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_sys.h"
#include <psp2/kernel/processmgr.h>
#include <psp2/display.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
enum { K_CHAR, K_SHIFT, K_BKSP, K_SPACE, K_DONE, K_LEFT, K_RIGHT, K_SYM, K_ACC };
typedef struct { float x, y, w, h; int type; char ch[4], up[4]; const char *label, *hint; } Key;
#define KB_TOP 150.0f
static Key s_k[64];
static int s_n, s_sel, s_shift, s_page, s_caps;
static char s_buf[512];
static size_t s_len, s_cur, s_max;
static const char *SYM[] = {"!","@","#","$","%","^","&","*","(",")","-","_","=","+","[","]","{","}",
    "\\","|",";",":","'","\"",",",".","<",">","/","?","`","~"};
static const char *ACC[] = {"à","á","â","ä","ã","å","æ","ç","è","é","ê","ë","ì","í","î","ï","ñ","ò","ó","ô","ö","õ","ø",
    "ù","ú","û","ü","ý","ÿ","ß","¿","¡","€","£","¥"};
static Key *add(float x, float y, float w, float h, int type, const char *label, const char *hint) {
    Key *k = &s_k[s_n++];
    memset(k, 0, sizeof(*k));
    k->x = x; k->y = y; k->w = w; k->h = h; k->type = type; k->label = label; k->hint = hint;
    return k;
}
static void chr(float x, float y, float w, float h, const char *c, const char *up) {
    Key *k = add(x, y, w, h, K_CHAR, NULL, NULL);
    snprintf(k->ch, sizeof(k->ch), "%s", c);
    if (up) snprintf(k->up, sizeof(k->up), "%s", up);
    else {
        snprintf(k->up, sizeof(k->up), "%s", c);
        if (c[0] >= 'a' && c[0] <= 'z' && !c[1]) k->up[0] = c[0] - 32;
    }
}
static void row(const char *chars, float x, float y, float pitch, float w, float h) {
    for (int i = 0; chars[i]; i++) { char c[2] = {chars[i], 0}; chr(x + i * pitch, y, w, h, c, NULL); }
}
static void build(int view) {
    s_n = 0;
    if (view == VIEW_PSISH) {
        const char *r[4] = {"1234567890@", "qwertyuiop#", "asdfghjkl\"/", "zxcvbnm-_?!"};
        for (int i = 0; i < 4; i++) row(r[i], 40, 228 + i * 52, 80, 80, 50);
        add(40, 440, 108, 48, K_SHIFT, "Shift", "SELECT");
        add(150, 440, 108, 48, K_SYM, "ABC", NULL);
        add(260, 440, 440, 48, K_SPACE, "Space", "tri");
        add(702, 440, 108, 48, K_SYM, "@#:", NULL);
        add(812, 440, 108, 48, K_BKSP, "Delete", "sq");
        add(40, 490, 218, 48, K_LEFT, "<", "L");
        add(260, 490, 218, 48, K_RIGHT, ">", "R");
        add(480, 490, 218, 48, K_ACC, "à", NULL);
        add(700, 490, 220, 48, K_DONE, "Done", "START");
    } else if (view == VIEW_DECKISH || (view == VIEW_FLIXISH || view == VIEW_CARTRIDGE)) {
        const char *n = "`1234567890-=", *nu = "~!@#$%^&*()_+";
        for (int i = 0; n[i]; i++) { char a[2] = {n[i], 0}, b[2] = {nu[i], 0}; chr(4 + i * 62, 232, 60, 60, a, b); }
        add(810, 232, 146, 60, K_BKSP, "Delete", "sq");
        add(4, 294, 92, 60, K_SPACE, "Tab", NULL);
        row("qwertyuiop", 98, 294, 66, 64, 60);
        chr(758, 294, 64, 60, "[", "{"); chr(824, 294, 64, 60, "]", "}"); chr(890, 294, 66, 60, "\\", "|");
        add(4, 356, 114, 60, K_SHIFT, "Caps", NULL);
        row("asdfghjkl", 120, 356, 66, 64, 60);
        chr(714, 356, 64, 60, ";", ":"); chr(780, 356, 64, 60, "'", "\"");
        add(846, 356, 110, 60, K_DONE, "Enter", "START");
        add(4, 418, 148, 60, K_SHIFT, "Shift", "SELECT");
        row("zxcvbnm", 154, 418, 66, 64, 60);
        chr(616, 418, 64, 60, ",", "<"); chr(682, 418, 64, 60, ".", ">"); chr(748, 418, 64, 60, "/", "?");
        add(814, 418, 142, 60, K_SHIFT, "Shift", "SELECT");
        add(4, 480, 110, 60, K_SYM, "#+=", NULL);
        add(116, 480, 110, 60, K_ACC, "à", NULL);
        add(228, 480, 504, 60, K_SPACE, "", "tri");
        add(734, 480, 60, 60, K_LEFT, "<", "L");
        add(796, 480, 60, 60, K_RIGHT, ">", "R");
        add(858, 480, 98, 60, K_DONE, "Done", "START");
    } else if (view == VIEW_NSWISH) {
        const char *r[4] = {"1234567890-", "qwertyuiop/", "asdfghjkl:'", "zxcvbnm,.?!"};
        for (int i = 0; i < 4; i++) row(r[i], 35, 238 + i * 52, 72, 70, 50);
        add(829, 238, 96, 50, K_BKSP, "Del", "sq");
        add(829, 290, 96, 102, K_DONE, "Return", NULL);
        add(829, 394, 96, 102, K_DONE, "OK", "START");
        add(35, 446, 70, 50, K_SYM, "ABC", NULL);
        add(107, 446, 70, 50, K_SHIFT, "Shift", NULL);
        add(179, 446, 70, 50, K_SYM, "#+=", NULL);
        add(251, 446, 70, 50, K_ACC, "à", NULL);
        add(323, 446, 502, 50, K_SPACE, "Space", "tri");
    } else {
        add(30, 242, 110, 52, K_SYM, "#+=", NULL);
        add(30, 296, 110, 52, K_LEFT, "<", "L");
        add(30, 350, 110, 52, K_ACC, "à", NULL);
        add(30, 404, 110, 52, K_SHIFT, "Shift", "SELECT");
        const char *r[4] = {"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.?"};
        for (int i = 0; i < 4; i++) row(r[i], 142, 242 + i * 54, 68, 66, 52);
        add(822, 242, 108, 52, K_BKSP, "Del", "sq");
        add(822, 296, 108, 106, K_RIGHT, ">", "R");
        add(822, 404, 108, 106, K_DONE, "Done", "START");
        add(142, 458, 678, 52, K_SPACE, "Space", "tri");
    }
}
static const char *key_text(int i) {
    if (s_page == 0) {
        int a = (s_k[i].ch[0] >= 'a' && s_k[i].ch[0] <= 'z');
        return (a ? (s_shift ^ s_caps) : s_shift) ? s_k[i].up : s_k[i].ch;
    }
    int c = 0;
    for (int j = 0; j < i; j++) if (s_k[j].type == K_CHAR) c++;
    const char **t = s_page == 1 ? SYM : ACC;
    int n = s_page == 1 ? (int)(sizeof(SYM) / sizeof(SYM[0])) : (int)(sizeof(ACC) / sizeof(ACC[0]));
    return c < n ? t[c] : "";
}
static void ins(const char *s) {
    size_t n = strlen(s);
    if (!n || s_len + n >= s_max) return;
    memmove(s_buf + s_cur + n, s_buf + s_cur, s_len - s_cur + 1);
    memcpy(s_buf + s_cur, s, n);
    s_cur += n; s_len += n;
}
static size_t prev_pos(size_t p) { if (p) p--; while (p && (s_buf[p] & 0xC0) == 0x80) p--; return p; }
static size_t next_pos(size_t p) { if (p < s_len) p++; while (p < s_len && (s_buf[p] & 0xC0) == 0x80) p++; return p; }
static void bksp(void) {
    size_t p = prev_pos(s_cur);
    memmove(s_buf + p, s_buf + s_cur, s_len - s_cur + 1);
    s_len -= s_cur - p; s_cur = p;
}
static void shift_press(void) {
    if (s_caps) { s_caps = 0; s_shift = 0; }
    else if (s_shift) { s_shift = 0; s_caps = 1; }
    else s_shift = 1;
}
static bool activate(int i) {
    audio_play_click();
    switch (s_k[i].type) {
    case K_CHAR: ins(key_text(i)); s_shift = 0; break;
    case K_SHIFT:
        if (!strcmp(s_k[i].label, "Caps")) { s_caps = !s_caps; s_shift = 0; }
        else shift_press();
        break;
    case K_BKSP: bksp(); break;
    case K_SPACE: ins(" "); break;
    case K_DONE: return true;
    case K_LEFT: s_cur = prev_pos(s_cur); break;
    case K_RIGHT: s_cur = next_pos(s_cur); break;
    case K_SYM:
        if (!strcmp(s_k[i].label, "ABC")) s_page = 0;
        else s_page = s_page == 1 ? 0 : 1;
        break;
    case K_ACC: s_page = s_page == 2 ? 0 : 2; break;
    }
    return false;
}
static float s_nx, s_ny;
static bool usable(int i) { return !(s_k[i].type == K_CHAR && !key_text(i)[0]); }
static void navigate(int dx, int dy) {
    Key *a = &s_k[s_sel];
    float rows[8], h = 1e9f;
    int nr = 0, old = s_sel;
    if (s_nx < a->x || s_nx > a->x + a->w) s_nx = a->x + a->w / 2;
    if (s_ny < a->y || s_ny > a->y + a->h) s_ny = a->y + a->h / 2;
    for (int i = 0; i < s_n; i++) if (s_k[i].h < h) h = s_k[i].h;
    for (int i = 0; i < s_n; i++) {
        if (s_k[i].h > h * 1.3f) continue;
        float y = s_k[i].y + s_k[i].h / 2;
        int j = 0;
        while (j < nr && rows[j] < y - 4) j++;
        if (j < nr && rows[j] < y + 4) continue;
        if (nr >= 8) continue;
        memmove(&rows[j + 1], &rows[j], (size_t)(nr - j) * sizeof(float));
        rows[j] = y; nr++;
    }
    if (dx) {
        float best = 1e9f, wrap = 1e9f;
        int bi = -1, wi = -1;
        for (int i = 0; i < s_n; i++) {
            Key *b = &s_k[i];
            if (i == s_sel || !usable(i) || s_ny < b->y || s_ny > b->y + b->h) continue;
            float d = (b->x + b->w / 2 - (a->x + a->w / 2)) * dx;
            if (d > 0 && d < best) { best = d; bi = i; }
            if (d < wrap) { wrap = d; wi = i; }
        }
        if (bi >= 0) s_sel = bi; else if (wi >= 0) s_sel = wi;
        if (s_sel != old) s_nx = s_k[s_sel].x + s_k[s_sel].w / 2;
    } else if (nr) {
        int r = 0;
        for (int j = 1; j < nr; j++) if (fabsf(rows[j] - s_ny) < fabsf(rows[r] - s_ny)) r = j;
        for (int step = 0; step < nr && s_sel == old; step++) {
            r = (r + dy + nr) % nr;
            float best = 1e9f;
            int bi = -1;
            for (int i = 0; i < s_n; i++) {
                Key *b = &s_k[i];
                if (!usable(i) || rows[r] < b->y || rows[r] > b->y + b->h) continue;
                float d = s_nx < b->x ? b->x - s_nx : (s_nx > b->x + b->w ? s_nx - b->x - b->w : 0);
                if (d < best) { best = d; bi = i; }
            }
            if (bi >= 0) { s_sel = bi; s_ny = rows[r]; }
        }
    }
    if (s_sel != old) audio_play_click();
}
static void fit(void) {
    float x0 = 1e9f, y0 = 1e9f, x1 = 0, y1 = 0;
    for (int i = 0; i < s_n; i++) {
        Key *k = &s_k[i];
        if (k->x < x0) x0 = k->x;
        if (k->y < y0) y0 = k->y;
        if (k->x + k->w > x1) x1 = k->x + k->w;
        if (k->y + k->h > y1) y1 = k->y + k->h;
    }
    float sx = (SCREEN_W - 4) / (x1 - x0), sy = (540 - KB_TOP) / (y1 - y0);
    for (int i = 0; i < s_n; i++) {
        Key *k = &s_k[i];
        k->x = 2 + (k->x - x0) * sx; k->w *= sx;
        k->y = KB_TOP + (k->y - y0) * sy; k->h *= sy;
    }
}
#define BW 120
#define BH 68
static vita2d_texture *make_blur(void) {
    SceDisplayFrameBuf fb;
    memset(&fb, 0, sizeof(fb));
    fb.size = sizeof(fb);
    if (sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0 || !fb.base ||
        fb.width < SCREEN_W || fb.height < SCREEN_H) return NULL;
    static uint32_t a[BW * BH], b[BW * BH];
    const uint32_t *src = (const uint32_t *)fb.base;
    for (int y = 0; y < BH; y++)
        for (int x = 0; x < BW; x++) {
            unsigned r = 0, g = 0, bl = 0;
            for (int j = 0; j < 8; j += 2)
                for (int i = 0; i < 8; i += 2) {
                    uint32_t c = src[(y * 8 + j) * fb.pitch + x * 8 + i];
                    r += c & 255; g += (c >> 8) & 255; bl += (c >> 16) & 255;
                }
            a[y * BW + x] = RGBA8(r / 16, g / 16, bl / 16, 255);
        }
    for (int pass = 0; pass < 4; pass++) {
        int horiz = !(pass & 1);
        for (int y = 0; y < BH; y++)
            for (int x = 0; x < BW; x++) {
                unsigned r = 0, g = 0, bl = 0;
                for (int d = -2; d <= 2; d++) {
                    int xx = horiz ? x + d : x, yy = horiz ? y : y + d;
                    xx = xx < 0 ? 0 : xx >= BW ? BW - 1 : xx;
                    yy = yy < 0 ? 0 : yy >= BH ? BH - 1 : yy;
                    uint32_t c = a[yy * BW + xx];
                    r += c & 255; g += (c >> 8) & 255; bl += (c >> 16) & 255;
                }
                b[y * BW + x] = RGBA8(r / 5, g / 5, bl / 5, 255);
            }
        memcpy(a, b, sizeof(a));
    }
    vita2d_texture *t = vita2d_create_empty_texture_format(BW, BH, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
    if (!t) return NULL;
    uint8_t *d = vita2d_texture_get_datap(t);
    unsigned stride = vita2d_texture_get_stride(t);
    for (int y = 0; y < BH; y++) memcpy(d + y * stride, a + y * BW, BW * 4);
    vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    return t;
}
static bool s_glyph_back = false;
static struct { const vita2d_texture *src; vita2d_texture *inv; } s_inv[16];
static vita2d_texture *inv_tex(vita2d_texture *t) {
    for (int i = 0; i < 16; i++) if (s_inv[i].src == t && s_inv[i].inv) return s_inv[i].inv;
    int w = vita2d_texture_get_width(t), h = vita2d_texture_get_height(t);
    vita2d_texture *n = vita2d_create_empty_texture(w, h);
    if (!n) return t;
    const uint8_t *a = vita2d_texture_get_datap(t); uint8_t *d = vita2d_texture_get_datap(n);
    unsigned sa = vita2d_texture_get_stride(t), sd = vita2d_texture_get_stride(n);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const uint8_t *p = a + y * sa + x * 4; uint8_t *q = d + y * sd + x * 4;
        q[0] = 255 - p[0]; q[1] = 255 - p[1]; q[2] = 255 - p[2]; q[3] = p[3];
    }
    vita2d_texture_set_filters(n, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    for (int i = 0; i < 16; i++) if (!s_inv[i].inv) { s_inv[i].src = t; s_inv[i].inv = n; return n; }
    return t;
}
static void inv_free(void) {
    vita2d_wait_rendering_done();
    for (int i = 0; i < 16; i++) { if (s_inv[i].inv) vita2d_free_texture(s_inv[i].inv); s_inv[i].inv = NULL; s_inv[i].src = NULL; }
}
static void glyph(const char *h, float cx, float cy, unsigned int c) {
    vita2d_texture *t = NULL;
    float w = 18, ht = 18;
    if (!strcmp(h, "tri")) t = g_ui_assets.btn_triangle;
    else if (!strcmp(h, "sq")) t = g_ui_assets.btn_square;
    else if (!strcmp(h, "x")) t = g_ui_assets.btn_x;
    else if (!strcmp(h, "cir")) t = g_ui_assets.btn_o;
    else if (!strcmp(h, "L")) t = g_ui_assets.btn_l;
    else if (!strcmp(h, "R")) t = g_ui_assets.btn_r;
    else if (!strcmp(h, "SELECT")) { t = g_ui_assets.btn_select; w = 36; ht = 16; }
    else if (!strcmp(h, "START")) { t = g_ui_assets.btn_start; w = 36; ht = 16; }
    if (!t) return;
    if (!strcmp(h, "L") || !strcmp(h, "R"))
        w = ht * (float)vita2d_texture_get_width(t) / (float)vita2d_texture_get_height(t);
    if (s_glyph_back) t = inv_tex(t);
    gfx_draw_image_scaled(t, cx - w / 2, cy - ht / 2, w, ht, c);
}
static float s_kb_gx = -1000.0f, s_kb_gy = 0.0f, s_kb_gw = 0.0f, s_kb_gh = 0.0f;
static int s_kb_last_page = -1;
static uint64_t s_kb_open_ms = 0;
static void draw(int view, const char *title, vita2d_texture *blur) {
    bool ct = view == VIEW_CARTRIDGE;
    bool light = view == VIEW_NSWISH && ui_nsw_is_light();
    CartThemePalette ct_pal;
    if (ct) ui_cart_palette(&ct_pal);
    float kb_el = (s_kb_open_ms > 0) ? (float)(sys_get_time_ms() - s_kb_open_ms) : 200.0f;
    float kb_t = ui_ease_out_cubic(kb_el / 150.0f);
    float kb_dy = (1.0f - kb_t) * 90.0f;
    if (s_kb_last_page != s_page) { s_kb_gx = -1000.0f; s_kb_last_page = s_page; }
    unsigned int panel, key, alt, fg, sub, acc, W = gfx_rgba(255, 255, 255, 255);
    unsigned int selbg = W, seltxt = gfx_rgba(10, 10, 10, 255), box = gfx_rgba(10, 10, 12, 255), boxln = gfx_rgba(90, 100, 115, 255), shiftbg = gfx_rgba(90, 100, 120, 255);
    if (ct && ct_pal.is_dark) {
        panel = gfx_rgba(0, 0, 0, 255); key = gfx_rgba(38, 38, 42, 255); alt = gfx_rgba(22, 22, 25, 255);
        fg = W; sub = gfx_rgba(185, 185, 190, 255); acc = W;
        box = gfx_rgba(0, 0, 0, 255); boxln = gfx_rgba(120, 120, 128, 255); shiftbg = gfx_rgba(95, 95, 102, 255);
    } else if (ct) {
        panel = gfx_rgba(246, 246, 246, 255); key = gfx_rgba(226, 226, 229, 255); alt = gfx_rgba(210, 210, 214, 255);
        fg = gfx_rgba(12, 12, 12, 255); sub = gfx_rgba(80, 80, 86, 255); acc = fg;
        selbg = gfx_rgba(12, 12, 12, 255); seltxt = W;
        box = gfx_rgba(255, 255, 255, 255); boxln = gfx_rgba(120, 120, 128, 255); shiftbg = gfx_rgba(165, 165, 172, 255);
    } else if (view == VIEW_PSISH) {
        panel = gfx_rgba(16, 18, 24, 255); key = panel;
        alt = gfx_rgba(48, 50, 58, 255); fg = W; sub = gfx_rgba(170, 172, 180, 255); acc = gfx_rgba(190, 190, 215, 255);
    } else if ((view == VIEW_FLIXISH || view == VIEW_CARTRIDGE)) {
        panel = gfx_rgba(13, 15, 20, 255); key = gfx_rgba(26, 29, 36, 255);
        alt = gfx_rgba(18, 21, 28, 255); fg = W; sub = gfx_rgba(160, 166, 178, 255); acc = ui_steam_accent(255);
    } else if (view == VIEW_DECKISH) {
        panel = gfx_rgba(14, 20, 27, 255); key = gfx_rgba(35, 38, 46, 255);
        alt = gfx_rgba(0, 0, 0, 255); fg = W; sub = gfx_rgba(150, 156, 168, 255); acc = W;
    } else if (view == VIEW_NSWISH) {
        panel = light ? gfx_rgba(235, 235, 235, 255) : gfx_rgba(45, 45, 45, 255);
        key = light ? gfx_rgba(218, 218, 218, 255) : gfx_rgba(70, 70, 70, 255);
        alt = light ? gfx_rgba(195, 195, 195, 255) : gfx_rgba(58, 58, 58, 255);
        fg = light ? gfx_rgba(40, 40, 40, 255) : W; sub = light ? gfx_rgba(90, 90, 90, 255) : gfx_rgba(180, 180, 180, 255);
        acc = gfx_rgba(0, 195, 210, 255);
    } else {
        panel = gfx_rgba(32, 32, 32, 255); key = gfx_rgba(58, 58, 58, 255);
        alt = gfx_rgba(44, 44, 44, 255); fg = W; sub = gfx_rgba(170, 170, 170, 255); acc = gfx_rgba(70, 210, 70, 255);
    }
    if (blur && !ct) gfx_draw_image_scaled(blur, 0, 0, SCREEN_W, SCREEN_H, 0xFFFFFFFFu);
    if (ct) gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, panel);
    else gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, ((view == VIEW_FLIXISH)) ? (blur ? 95 : 190) : (blur ? 215 : 255)));
    if (view == VIEW_FLIXISH) {
        gfx_fill_rect(0, 224 + kb_dy, SCREEN_W, SCREEN_H - 224, ui_alpha_mul(gfx_rgba(13, 15, 20, 225), kb_t));
        gfx_fill_rect(36, 48, 888, 48, gfx_rgba(12, 14, 18, 210));
        gfx_draw_rect_outline(36, 48, 888, 48, 2, acc);
        if (g_ui_assets.xish_search) gfx_draw_image_scaled(g_ui_assets.xish_search, 50, 62, 20, 20, acc);
        char left_f[512];
        memcpy(left_f, s_buf, s_cur); left_f[s_cur] = 0;
        float cwf = (float)gfx_text_width(left_f, 22);
        float offf = cwf > 810 ? cwf - 810 : 0;
        gfx_set_clip(78, 50, 834, 44);
        if (s_len > 0) gfx_draw_text(80 - offf, 59, 22, fg, s_buf);
        else gfx_draw_text(80, 61, 17, sub, "Search titles, IDs... (press Done to apply)");
        if ((sceKernelGetProcessTimeWide() / 500000) & 1) gfx_fill_rect(80 - offf + cwf, 59, 2, 26, fg);
        gfx_clear_clip();
    } else {
        gfx_fill_rect(0, KB_TOP - 4 + kb_dy, SCREEN_W, SCREEN_H - KB_TOP + 4, ui_alpha_mul(panel, kb_t));
        gfx_draw_text(80, 14, 24, ct ? fg : W, title);
        if (view == VIEW_NSWISH && light) box = gfx_rgba(245, 245, 245, 255);
        gfx_fill_rect(80, 48, 800, 56, box);
        gfx_draw_rect_outline(80, 48, 800, 56, 2, (view == VIEW_DECKISH || ct) ? boxln : acc);
        char left[512];
        memcpy(left, s_buf, s_cur); left[s_cur] = 0;
        float cw = (float)gfx_text_width(left, 26);
        float off = cw > 760 ? cw - 760 : 0;
        gfx_set_clip(96, 50, 768, 52);
        gfx_draw_text(100 - off, 60, 26, fg, s_buf);
        if ((sceKernelGetProcessTimeWide() / 500000) & 1) gfx_fill_rect(100 - off + cw, 60, 2, 32, fg);
        gfx_clear_clip();
        bool pl = ct && (((panel & 0xFF) * 299 + ((panel >> 8) & 0xFF) * 587 + ((panel >> 16) & 0xFF) * 114) / 1000 > 127);
        unsigned int hint_c = ct ? (pl ? gfx_rgba(0, 0, 0, 255) : W) : W;
        unsigned int gc = ct ? W : hint_c;
        s_glyph_back = pl;
        glyph("cir", 700, 126, gc); gfx_draw_text(714, 116, 18, hint_c, "Cancel");
        glyph("x", 805, 126, gc); gfx_draw_text(819, 116, 18, hint_c, "Select");
        s_glyph_back = false;
    }
    for (int i = 0; i < s_n; i++) {
        Key *k = &s_k[i];
        bool sel = i == s_sel;
        if (k->type == K_CHAR && !key_text(i)[0]) continue;
        unsigned int f = k->type == K_CHAR ? key : alt, t = fg, h = sub;
        if (view == VIEW_NSWISH && k->type == K_DONE && !strcmp(k->label, "OK")) { f = gfx_rgba(50, 80, 220, 255); t = h = W; }
        bool shift_on = false;
        if (k->type == K_SHIFT) {
            bool has_caps = false;
            for (int q = 0; q < s_n; q++) if (s_k[q].type == K_SHIFT && !strcmp(s_k[q].label, "Caps")) has_caps = true;
            shift_on = !strcmp(k->label, "Caps") ? s_caps : (s_shift || (s_caps && !has_caps));
        }
        if (shift_on) f = view == VIEW_NSWISH ? gfx_rgba(120, 190, 200, 255) : shiftbg;
        float g = view == VIEW_PSISH ? 1 : 0;
        if (sel && (view == VIEW_DECKISH || ct)) { f = selbg; t = h = seltxt; }
        if (sel && view == VIEW_FLIXISH) { f = acc; t = h = W; }
        if (view == VIEW_FLIXISH && k->type == K_DONE) { f = gfx_rgba(28, 32, 42, 255); t = acc; }
        gfx_fill_rect(k->x + g, k->y + g + kb_dy, k->w - g * 2, k->h - g * 2, f);
        if (ct) {
            unsigned int lum = ((f & 0xFF) * 299 + ((f >> 8) & 0xFF) * 587 + ((f >> 16) & 0xFF) * 114) / 1000;
            t = h = lum > 127 ? gfx_rgba(0, 0, 0, 255) : W;
        }
        if ((view == VIEW_PSISH && k->type == K_SYM) &&
            ((s_page == 0 && !strcmp(k->label, "ABC")) || (s_page == 1 && !strcmp(k->label, "@#:"))))
            gfx_fill_rect(k->x + 8, k->y + k->h - 5 + kb_dy, k->w - 16, 3, acc);
        const char *lab = k->type == K_CHAR ? key_text(i) : k->label;
        unsigned int sz = k->type == K_CHAR ? 32 : 24;
        gfx_draw_text(k->x + k->w / 2 - gfx_text_width(lab, sz) / 2.0f, k->y + k->h / 2 - sz / 2.0f - 3 + kb_dy, sz, t, lab);
        if (k->hint) {
            float hw = !strcmp(k->hint, "START") || !strcmp(k->hint, "SELECT") ? 18 : 12;
            if (hw < 14) hw = 14;
            if (ct) {
                unsigned int fl = ((f & 0xFF) * 299 + ((f >> 8) & 0xFF) * 587 + ((f >> 16) & 0xFF) * 114) / 1000;
                s_glyph_back = fl > 127;
                glyph(k->hint, k->x + k->w - hw - 3, k->y + 12 + kb_dy, W);
                s_glyph_back = false;
            } else glyph(k->hint, k->x + k->w - hw - 3, k->y + 12 + kb_dy, h);
        }
    }
    if (s_sel >= 0 && s_sel < s_n) {
        Key *sk = &s_k[s_sel];
        if (s_kb_gx < -900.0f || fabsf(sk->x - s_kb_gx) > 360.0f || fabsf(sk->y - s_kb_gy) > 180.0f) {
            s_kb_gx = sk->x; s_kb_gy = sk->y; s_kb_gw = sk->w; s_kb_gh = sk->h;
        } else {
            ui_glide_rect_ex(&s_kb_gx, &s_kb_gy, &s_kb_gw, &s_kb_gh, sk->x, sk->y, sk->w, sk->h, 32.0f);
        }
        if (view == VIEW_FLIXISH || view == VIEW_CARTRIDGE) {
            gfx_draw_rect_outline(s_kb_gx, s_kb_gy + kb_dy, s_kb_gw, s_kb_gh, 2, ct ? selbg : W);
        } else if (view == VIEW_PSISH) {
            gfx_draw_rounded_rect_outline(s_kb_gx, s_kb_gy + kb_dy, s_kb_gw, s_kb_gh, 6, 2.0f, acc);
        } else if (view == VIEW_DECKISH) {
            gfx_draw_rect_outline(s_kb_gx, s_kb_gy + kb_dy, s_kb_gw, s_kb_gh, 2, selbg);
        } else {
            gfx_draw_rect_outline(s_kb_gx - 1, s_kb_gy - 1 + kb_dy, s_kb_gw + 2, s_kb_gh + 2, view == VIEW_NSWISH ? 4 : 3, acc);
        }
    }
}
bool keyboard_run(int view, const char *title, const char *initial, char *out, size_t max_len) {
    s_max = max_len < sizeof(s_buf) ? max_len : sizeof(s_buf);
    if (s_max > 256) s_max = 256;
    snprintf(s_buf, s_max, "%s", initial ? initial : "");
    s_len = s_cur = strlen(s_buf);
    s_shift = s_page = s_caps = 0;
    build(view);
    fit();
    vita2d_texture *blur = make_blur();
    s_sel = 0;
    s_nx = s_ny = -1.0f;
    s_kb_gx = -1000.0f;
    s_kb_last_page = s_page;
    s_kb_open_ms = sys_get_time_ms();
    for (int i = 0; i < s_n; i++) if (s_k[i].type == K_CHAR && !strcmp(s_k[i].ch, "g")) s_sel = i;
    bool swap = input_get()->accept_btn == SCE_CTRL_CIRCLE, ok = false;
    int touch_key = -1;
    input_update(swap);
    for (;;) {
        input_update(swap);
        const InputState *in = input_get();
        if (input_repeated(SCE_CTRL_LEFT)) navigate(-1, 0);
        if (input_repeated(SCE_CTRL_RIGHT)) navigate(1, 0);
        if (input_repeated(SCE_CTRL_UP)) navigate(0, -1);
        if (input_repeated(SCE_CTRL_DOWN)) navigate(0, 1);
        if (input_cancel_pressed()) { audio_play_click(); break; }
        if (input_pressed(SCE_CTRL_START)) { ok = true; break; }
        if (input_pressed(SCE_CTRL_SELECT)) { shift_press(); audio_play_click(); }
        if (input_repeated(SCE_CTRL_SQUARE)) { bksp(); audio_play_click(); }
        if (input_repeated(SCE_CTRL_TRIANGLE)) { ins(" "); audio_play_click(); }
        if (input_repeated(SCE_CTRL_LTRIGGER)) { s_cur = prev_pos(s_cur); audio_play_click(); }
        if (input_repeated(SCE_CTRL_RTRIGGER)) { s_cur = next_pos(s_cur); audio_play_click(); }
        if ((in->repeated & in->accept_btn) && activate(s_sel)) { ok = true; break; }
        if (in->touch_just_pressed) {
            touch_key = -1;
            for (int i = 0; i < s_n; i++)
                if (usable(i) && input_touch_in_rect(s_k[i].x, s_k[i].y, s_k[i].w, s_k[i].h)) touch_key = i;
            if (touch_key >= 0) s_sel = touch_key;
        }
        if (in->touch_just_released && touch_key >= 0 &&
            input_touch_in_rect(s_k[touch_key].x, s_k[touch_key].y, s_k[touch_key].w, s_k[touch_key].h) &&
            activate(touch_key)) { ok = true; break; }
        gfx_begin_frame();
        draw(view, title ? title : "", blur);
        gfx_end_frame();
    }
    if (blur) { vita2d_wait_rendering_done(); vita2d_free_texture(blur); }
    inv_free();
    if (ok) snprintf(out, max_len, "%s", s_buf);
    return ok;
}
