#include <stdlib.h>
#include "ui/view_psish.h"
#include "ui/ps5_logo_data.h"
#include "ui/ui_common.h"
#include "ui/ui_grid.h"
#include "core/config.h"
#include "core/systems.h"
#include "core/cache.h"
#include "core/plugins.h"
#include "core/lang.h"
#include "scanner/launcher.h"
#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/async_tex.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PS5_TILE_Y (84.0f - fminf(fmaxf(PS5_MAXH - 200.0f, 0.0f) * 0.5f, 56.0f))
#define PS5_MAXW (PS5_MAXH * 0.78f)
#define PS5_MAXH fmaxf(PS5_SMALL, fminf(PS5_SMALL * (1.0f + 0.3333f * ui_focus_zoom_mul()), 290.0f))
#define PS5_SMALL (150.0f * ui_cover_size_mul())
#define PS5_GAP     10.0f
#define PS5_LEFT    48.0f
#define PS5_TILE_X (176.0f - fminf(fmaxf(PS5_MAXW - 156.0f, 0.0f) * 0.5f, 100.0f))
#define PS5_RIGHT   912.0f

/* Future layout dimensions (MyShell-inspired horizontal hero focus + square neighbors) */
#define PS5_FUT_TILE_X 136.0f
#define PS5_FUT_TILE_Y 88.0f
#define PS5_FUT_SMALL  132.0f
#define PS5_FUT_WIDE_W 296.0f
#define PS5_FUT_WIDE_H 166.0f
#define PS5_FUT_LIB_SZ 166.0f
#define PS5_FUT_GAP    12.0f

/* Size cache for current focused game */
static const GameEntry *s_size_game = NULL;
static char s_size_str[32] = "-";

/* Cached hero background fallback for Future selected tile (avoids per-frame disk stats) */
static const GameEntry *s_fut_bg_game = NULL;
static char s_fut_bg_path[512] = "";

/* Smooth Bounce spring velocity */
static float s_scroll_vel = 0.0f;

/* Hold-repeat timer for carousel */
static int s_row_hold_dir = 0;
static uint64_t s_row_hold_t0 = 0;
static uint64_t s_row_hold_next = 0;

/* Store category dropdown hitboxes */
static UiHitRect s_cm_rows[16];
static int s_cm_row_cnt = 0;
static UiHitRect s_cm_panel = {0};
static UiHitRect s_cat_prev_hit = {0};
static UiHitRect s_cat_next_hit = {0};

static float s_yoff_smooth = 0.0f;

void view_psish_reset(void) {
    int total = g_app.active_view_list.count;
    int nav_p = (g_ui.lib && total > 0) ? (total + 1) : (g_app.selected_index + 1);
    g_ui.scroll = (float)nav_p;
    g_ui.target = (float)nav_p;
    g_ui.prev_p = nav_p;
    g_ui.scroll_cat = g_app.current_category;
    g_ui.scroll_total = total;
    g_ui.focus = 0;
    g_ui.top = 0;
    s_yoff_smooth = 0.0f;
    s_size_game = NULL;
    s_fut_bg_game = NULL;
    s_fut_bg_path[0] = '\0';
    s_scroll_vel = 0.0f;
    ui_fling_reset();
}

/* Hardware-accelerated PS5-style Dynamic Themes (Waves / Particles / Both) */
static void draw_ps5_dynamic_theme(void) {
    int mode = g_app.cfg.ps5DynamicTheme;
    if (mode <= 0 || g_ui.grid_mode) return;

    float sec = (float)(sys_get_time_ms() % 600000ULL) * 0.001f;
    int tc = g_app.cfg.themeColor;
    if (tc < 0 || tc >= MF_COLOR_WHEEL_COUNT) tc = 12; /* PlayStation Blue fallback */
    uint8_t tr = COLOR_WHEEL_RGB[tc][0];
    uint8_t tg = COLOR_WHEEL_RGB[tc][1];
    uint8_t tb = COLOR_WHEEL_RGB[tc][2];
    /* Lift dark theme colors (Black/Grey) toward crisp PS5 ice-blue/white sheen */
    if (tr < 40 && tg < 40 && tb < 40) { tr = 90; tg = 155; tb = 255; }
    uint8_t wr = (uint8_t)((int)tr * 45 / 100 + 255 * 55 / 100);
    uint8_t wg = (uint8_t)((int)tg * 45 / 100 + 255 * 55 / 100);
    uint8_t wb = (uint8_t)((int)tb * 45 / 100 + 255 * 55 / 100);

    if (mode == 1 || mode == 3) {
        /* 3 translucent flowing PS5 ribbon waves rendered as feathered triangle strips */
        static const struct {
            float y_base;
            float amp1, freq1, spd1;
            float amp2, freq2, spd2;
            float half_h;
            float peak_a;
            float phase;
        } waves[3] = {
            { 258.0f, 32.0f, 0.0052f, 0.55f, 14.0f, 0.0110f, -0.35f, 64.0f, 26.0f, 0.0f },
            { 312.0f, 26.0f, 0.0064f, -0.44f, 18.0f, 0.0095f,  0.28f, 52.0f, 22.0f, 2.1f },
            { 208.0f, 22.0f, 0.0045f, 0.36f, 11.0f, 0.0125f,  0.48f, 44.0f, 18.0f, 4.3f }
        };
        const int segs = 40;
        const int nverts = (segs + 1) * 2;
        for (int w = 0; w < 3; w++) {
            float cy_arr[41];
            for (int i = 0; i <= segs; i++) {
                float x = (float)i * ((float)SCREEN_W / (float)segs);
                float y = waves[w].y_base
                        + sinf(x * waves[w].freq1 + sec * waves[w].spd1 + waves[w].phase) * waves[w].amp1
                        + cosf(x * waves[w].freq2 + sec * waves[w].spd2 + waves[w].phase * 1.4f) * waves[w].amp2;
                cy_arr[i] = y;
            }
            unsigned int col_mid  = gfx_rgba(wr, wg, wb, (uint8_t)waves[w].peak_a);
            unsigned int col_edge = gfx_rgba(wr, wg, wb, 0);

            /* Upper feathered half */
            vita2d_color_vertex *vtop = (vita2d_color_vertex *)vita2d_pool_memalign(
                (unsigned int)nverts * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
            if (vtop) {
                for (int i = 0; i <= segs; i++) {
                    float x = (float)i * ((float)SCREEN_W / (float)segs);
                    vtop[i * 2 + 0].x = x; vtop[i * 2 + 0].y = cy_arr[i] - waves[w].half_h; vtop[i * 2 + 0].z = 0.5f; vtop[i * 2 + 0].color = col_edge;
                    vtop[i * 2 + 1].x = x; vtop[i * 2 + 1].y = cy_arr[i];                   vtop[i * 2 + 1].z = 0.5f; vtop[i * 2 + 1].color = col_mid;
                }
                vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, vtop, (size_t)nverts);
            }
            /* Lower feathered half */
            vita2d_color_vertex *vbot = (vita2d_color_vertex *)vita2d_pool_memalign(
                (unsigned int)nverts * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
            if (vbot) {
                for (int i = 0; i <= segs; i++) {
                    float x = (float)i * ((float)SCREEN_W / (float)segs);
                    vbot[i * 2 + 0].x = x; vbot[i * 2 + 0].y = cy_arr[i];                   vbot[i * 2 + 0].z = 0.5f; vbot[i * 2 + 0].color = col_mid;
                    vbot[i * 2 + 1].x = x; vbot[i * 2 + 1].y = cy_arr[i] + waves[w].half_h; vbot[i * 2 + 1].z = 0.5f; vbot[i * 2 + 1].color = col_edge;
                }
                vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, vbot, (size_t)nverts);
            }
        }
    }

    if (mode == 2 || mode == 3) {
        /* 28 softly drifting luminous PS5 bokeh particles */
        const int pcount = 28;
        for (int i = 0; i < pcount; i++) {
            float fi = (float)i;
            float base_x = fmodf(fi * 173.3f + 41.0f, (float)SCREEN_W);
            float base_y = fmodf(fi * 97.7f + 23.0f, (float)SCREEN_H + 40.0f);
            float speed  = 7.0f + fmodf(fi * 3.7f, 13.0f);
            float sway   = 14.0f + fmodf(fi * 5.3f, 22.0f);
            float y = fmodf(base_y - sec * speed, (float)SCREEN_H + 40.0f);
            if (y < -20.0f) y += (float)SCREEN_H + 40.0f;
            float x = base_x + sinf(sec * (0.35f + fmodf(fi, 5.0f) * 0.08f) + fi * 1.7f) * sway;
            float r = 1.6f + fmodf(fi * 0.73f, 2.8f);
            float twinkle = 0.45f + 0.55f * sinf(sec * (1.1f + fmodf(fi, 4.0f) * 0.35f) + fi * 2.3f);
            float edge_fade = 1.0f;
            if (y < 50.0f) edge_fade = fmaxf(0.0f, (y + 10.0f) / 60.0f);
            else if (y > (float)SCREEN_H - 50.0f) edge_fade = fmaxf(0.0f, ((float)SCREEN_H + 10.0f - y) / 60.0f);
            float k = twinkle * edge_fade;
            if (k <= 0.04f) continue;

            uint8_t halo_a = (uint8_t)(28.0f * k);
            uint8_t core_a = (uint8_t)(135.0f * k);
            gfx_draw_circle(x, y, r * 2.4f, gfx_rgba(wr, wg, wb, halo_a));
            gfx_draw_circle(x, y, r, gfx_rgba(255, 255, 255, core_a));
        }
    }
}

static bool hit_rect(const UiHitRect *r, float px, float py) {
    return (r->x1 > r->x0 && px >= r->x0 && px <= r->x1 && py >= r->y0 && py <= r->y1);
}

static vita2d_texture *s_psmask = NULL;
#define PSM_S 3
#define PSM_W 512

static void ps_mask_build(void) {
    int tw = PSM_W * PSM_S, th = PSLOGO_ROW_COUNT * PSM_S;
    s_psmask = vita2d_create_empty_texture_format(tw, th, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
    if (!s_psmask) return;
    vita2d_texture_set_filters(s_psmask, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    uint8_t *dst = (uint8_t *)vita2d_texture_get_datap(s_psmask);
    uint32_t stride = vita2d_texture_get_stride(s_psmask);
    float *cov = (float *)malloc((size_t)tw * sizeof(float));
    if (!cov) { ui_free_mask(&s_psmask); return; }
    for (int r = 0; r < PSLOGO_ROW_COUNT; r++) {
        memset(cov, 0, (size_t)tw * sizeof(float));
        const PsLogoRow *row = &s_pslogo_rows[r];
        for (int k = 0; k + 1 < row->count; k += 2) ui_mask_add_span(cov, tw, row->x[k], row->x[k + 1], PSM_S);
        for (int sy = 0; sy < PSM_S; sy++) {
            uint8_t *o = dst + (size_t)(r * PSM_S + sy) * stride;
            for (int i = 0; i < tw; i++) {
                float c = cov[i] / (float)PSM_S;
                if (c > 1.0f) c = 1.0f;
                o[i * 4 + 0] = 0; o[i * 4 + 1] = 0; o[i * 4 + 2] = 0;
                o[i * 4 + 3] = (uint8_t)(255.0f * (1.0f - c) + 0.5f);
            }
        }
    }
    free(cov);
}

/* PlayStation logo zoom cutout: one mask texture drawn as a clipped quad, black rects around it. */
static void draw_ps5_logo_veil(float t) {
    if (t >= 1.0f) { ui_free_mask(&s_psmask); return; }
    if (t < 0.0f) t = 0.0f;
    if (!s_psmask) ps_mask_build();
    float e = t * t * (3.0f - 2.0f * t);
    float sc = 0.33f * powf(14.5f / 0.33f, e);
    float px = 233.0f + (212.3f - 233.0f) * e;
    float py = 180.0f;
    unsigned int black = gfx_rgba(0, 0, 0, 255);
    if (!s_psmask) { gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, black); return; }
    ui_draw_zoom_tex(s_psmask, 480.0f - px * sc, 272.0f - py * sc, sc / (float)PSM_S, black, true);
}

/* PS5-style frosted glass placeholder for unloaded cover tiles */
static void draw_ps5_glass_tile(float x, float y, float w, float h, int cr, float alpha) {
    if (w <= 2.0f || h <= 2.0f || alpha <= 0.01f) return;
    /* Translucent smoked-glass base + frosted white tint */
    ui_ps5_round_rect(x, y, x + w, y + h, cr, ui_fade_color(gfx_rgba(14, 18, 28, 62), alpha));
    ui_ps5_round_rect(x, y, x + w, y + h, cr, ui_fade_color(gfx_rgba(255, 255, 255, 34), alpha));

    /* Soft top glass reflection sheen */
    float inset = (cr > 4) ? (float)cr * 0.45f : 2.0f;
    if (w > inset * 2.0f + 4.0f && h > 16.0f) {
        gfx_draw_gradient_v(x + inset, y + 1.0f, w - inset * 2.0f, h * 0.40f,
                            ui_fade_color(gfx_rgba(255, 255, 255, 38), alpha),
                            gfx_rgba(255, 255, 255, 0));
    }

    /* Crisp 1px frosted glass rim */
    int inner_r = cr > 1 ? (cr - 1) : cr;
    ui_mf_outline(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, inner_r,
                  ui_fade_color(gfx_rgba(255, 255, 255, 92), alpha), 1, 0);
}

/* PS5-style luminous focus outline with breathing gap + soft outer halo */
static void draw_ps5_focus_outline(float ix, float iy, float dw, float dh, int cr, float alpha, bool active_pulse) {
    if (alpha <= 0.01f) return;
    if (active_pulse) ui_draw_cover_shine(ix, iy, dw, dh, cr, alpha);

    /* Subtle dark separation gutter around the cover so the ring pops on bright artwork */
    uint8_t gut_a = (uint8_t)(88.0f * alpha);
    ui_mf_outline(ix, iy, dw, dh, cr, gfx_rgba(0, 0, 0, gut_a), 2, 1);

    /* Crisp PS5 outer focus ring with clean 3px gap from tile edge */
    uint8_t ring_a = (uint8_t)(255.0f * alpha);
    ui_mf_cover_outline(ix, iy, dw, dh, cr, ui_ps5_hl(ring_a), 2, 3);
}

static void format_bytes_human(int64_t bytes, char *out, size_t max_len) {
    if (bytes <= 0) { snprintf(out, max_len, "-"); return; }
    if (bytes >= 1073741824LL) snprintf(out, max_len, "%.2f GB", (double)bytes / 1073741824.0);
    else if (bytes >= 1048576LL) snprintf(out, max_len, "%.1f MB", (double)bytes / 1048576.0);
    else if (bytes >= 1024LL) snprintf(out, max_len, "%.0f KB", (double)bytes / 1024.0);
    else snprintf(out, max_len, "%lld B", (long long)bytes);
}

static const char *get_cached_size(const GameEntry *g) {
    if (!g) return "-";
    if (s_size_game == g) return s_size_str;
    if (g_ui.settle < 20) return "...";
    s_size_game = g;
    if (!g->game_path[0]) {
        snprintf(s_size_str, sizeof(s_size_str), "-");
        return s_size_str;
    }
    int64_t sz = sys_file_size(g->game_path);
    if (sz <= 0 && g->is_directory) {
        char eboot[512];
        snprintf(eboot, sizeof(eboot), "%s/eboot.bin", g->game_path);
        sz = sys_file_size(eboot);
    }
    format_bytes_human(sz, s_size_str, sizeof(s_size_str));
    return s_size_str;
}

static void launch_or_details_recent(int rsel_1based, bool details) {
    if (rsel_1based < 1 || rsel_1based > g_app.recently_played.count) return;
    const GameEntry *rec = &g_app.recently_played.items[rsel_1based - 1];
    if (details) {
        if (ui_open_game_details(rec)) {
            audio_play_click();
        }
        return;
    }
    const GameEntry *master = rec;
    for (int t = 0; t < 48; t++) {
        for (int i = 0; i < g_app.by_apptype[t].count; i++) {
            const GameEntry *e = &g_app.by_apptype[t].items[i];
            if ((rec->game_path[0] && strcmp(e->game_path, rec->game_path) == 0) ||
                (!rec->game_path[0] && strcmp(e->name, rec->name) == 0)) {
                master = e;
                break;
            }
        }
    }
    audio_play_ps_click();
    launcher_launch_game(master);
}

static void open_store_cm(void) {
    UiGridTab tabs[64];
    int n = ui_carousel_get_tabs(tabs, 64);
    if (n <= 0) return;
    int sel = 0;
    for (int i = 0; i < n; i++) {
        if (tabs[i].showcat == g_app.current_category) { sel = i; break; }
    }
    g_ui.store_cm = true;
    g_ui.store_cm_sel = sel;
    g_ui.store_cm_top = 0;
    audio_play_click();
}

static void draw_store_cm(void) {
    s_cm_row_cnt = 0;
    memset(&s_cm_panel, 0, sizeof(s_cm_panel));
    if (!g_ui.store_cm) return;

    UiGridTab tabs[64];
    int n = ui_carousel_get_tabs(tabs, 64);
    if (n <= 0) { g_ui.store_cm = false; return; }

    int vis = n < 8 ? n : 8;
    if (g_ui.store_cm_sel < 0) g_ui.store_cm_sel = 0;
    if (g_ui.store_cm_sel >= n) g_ui.store_cm_sel = n - 1;
    if (g_ui.store_cm_sel < g_ui.store_cm_top) g_ui.store_cm_top = g_ui.store_cm_sel;
    if (g_ui.store_cm_sel > g_ui.store_cm_top + vis - 1) g_ui.store_cm_top = g_ui.store_cm_sel - vis + 1;
    if (g_ui.store_cm_top < 0) g_ui.store_cm_top = 0;

    float w = 0.0f;
    for (int i = 0; i < n; i++) {
        float tw = (float)gfx_text_width(tabs[i].label, 20);
        if (tw > w) w = tw;
    }
    w = fminf(fmaxf(w + 44.0f, 220.0f), 420.0f);
    float rh = 32.0f;
    float x1 = 40.0f, y1 = 54.0f;
    float x2 = x1 + w, y2 = y1 + (float)vis * rh + 16.0f;

    gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 120));
    ui_ps5_round_rect(x1, y1, x2, y2, 14, gfx_rgba(14, 15, 20, 238));
    s_cm_panel = (UiHitRect){(int)x1, (int)y1, (int)x2, (int)y2, 0};

    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int black = gfx_rgba(0, 0, 0, 255);

    for (int r = 0; r < vis; r++) {
        int i = g_ui.store_cm_top + r;
        float ry = y1 + 8.0f + (float)r * rh;
        if (i == g_ui.store_cm_sel) {
            ui_ps5_round_rect(x1 + 8, ry, x2 - 8, ry + rh - 2, 15, white);
            gfx_draw_text_clipped(x1 + 18, ry + 4, w - 36, 20, black, tabs[i].label);
        } else {
            gfx_draw_text_clipped(x1 + 18, ry + 4, w - 36, 20, white, tabs[i].label);
        }
        if (s_cm_row_cnt < 16) {
            s_cm_rows[s_cm_row_cnt++] = (UiHitRect){(int)x1, (int)ry, (int)x2, (int)(ry + rh), tabs[i].showcat};
        }
    }
}

static bool update_store_cm_input(void) {
    if (!g_ui.store_cm) return false;
    UiGridTab tabs[64];
    int n = ui_carousel_get_tabs(tabs, 64);
    if (n <= 0) { g_ui.store_cm = false; return true; }

    if (input_pressed(SCE_CTRL_UP)) {
        g_ui.store_cm_sel--;
        if (g_ui.store_cm_sel < 0) g_ui.store_cm_sel = n - 1;
        audio_play_click();
    } else if (input_pressed(SCE_CTRL_DOWN)) {
        g_ui.store_cm_sel++;
        if (g_ui.store_cm_sel >= n) g_ui.store_cm_sel = 0;
        audio_play_click();
    } else if (input_accept_pressed()) {
        int sc = tabs[g_ui.store_cm_sel].showcat;
        g_ui.store_cm = false;
        g_ui.top = 0;
        ui_select_category(sc);
        audio_play_click();
    } else if (input_cancel_pressed() || input_pressed(SCE_CTRL_TRIANGLE) || input_pressed(SCE_CTRL_SQUARE)) {
        g_ui.store_cm = false;
        audio_play_click();
    }

    const InputState *in = input_get();
    if (in->touch_just_released) {
        float px = (float)in->touch_x, py = (float)in->touch_y;
        for (int i = 0; i < s_cm_row_cnt; i++) {
            if (hit_rect(&s_cm_rows[i], px, py)) {
                g_ui.store_cm = false;
                ui_select_category(s_cm_rows[i].val);
                audio_play_click();
                return true;
            }
        }
        if (!hit_rect(&s_cm_panel, px, py)) {
            g_ui.store_cm = false;
            audio_play_click();
        }
    }
    return true;
}

static void draw_ps5_top_overlay(void) {
    float he = ui_ps5_ie(4.0f, 22.0f, true);
    float hdy = -floorf((1.0f - he) * 18.0f + 0.5f);
    unsigned int fw = ui_fade_color(gfx_rgba(255, 255, 255, 255), he);
    unsigned int fd = ui_fade_color(gfx_rgba(255, 255, 255, 150), he);
    unsigned int fp = ui_fade_color(gfx_rgba(255, 255, 255, 55), he);

    const char *title = cat_get_label(g_app.current_category);
    const char *lab   = lang_get(LK_Store);
    const char *flab  = "Files";

    int tw = gfx_text_width(title, 22);
    int sw = gfx_text_width(lab, 22);
    int fw2 = gfx_text_width(flab, 22);

    float x1 = 52.0f;
    float x2 = x1 + (float)tw + 52.0f;
    float x3 = x2 + (float)sw + 41.0f;
    float y  = 21.0f + hdy;

    s_cat_prev_hit = (UiHitRect){0, 0, 0, 0, 0};
    s_cat_next_hit = (UiHitRect){0, 0, 0, 0, 0};

    if (!g_ui.grid_mode) {
        if (g_ui.top == 1) ui_ps5_round_rect(x1 - 24.0f, y - 2, x1 + (float)tw + 24.0f, y + 31, 16, fp);
        if (g_ui.top == 2) ui_ps5_round_rect(x2 - 14, y - 2, x2 + (float)sw + 14, y + 31, 16, fp);

        /* Small left & right triangle arrows flanking the category label */
        {
            unsigned int acol = ui_fade_color(gfx_rgba(255, 255, 255, (g_ui.top == 1) ? 245 : 185), he);
            float cy = floorf(y + 13.5f + 0.5f);
            float ah = 4.5f;
            float aw = 5.5f;
            float lx = x1 - 10.0f;            /* right edge of left triangle */
            float rx = x1 + (float)tw + 10.0f;/* left edge of right triangle */
            vita2d_color_vertex *vs = (vita2d_color_vertex *)vita2d_pool_memalign(
                6 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
            if (vs) {
                /* Left-pointing triangle (◀) */
                vs[0] = (vita2d_color_vertex){ lx - aw, cy,      0.5f, acol };
                vs[1] = (vita2d_color_vertex){ lx,      cy - ah, 0.5f, acol };
                vs[2] = (vita2d_color_vertex){ lx,      cy + ah, 0.5f, acol };
                /* Right-pointing triangle (▶) */
                vs[3] = (vita2d_color_vertex){ rx + aw, cy,      0.5f, acol };
                vs[4] = (vita2d_color_vertex){ rx,      cy - ah, 0.5f, acol };
                vs[5] = (vita2d_color_vertex){ rx,      cy + ah, 0.5f, acol };
                vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, vs, 6);
            }
            s_cat_prev_hit = (UiHitRect){(int)(lx - aw - 10.0f), 8, (int)(x1 - 2.0f), 56, -1};
            s_cat_next_hit = (UiHitRect){(int)(x1 + (float)tw + 2.0f), 8, (int)(rx + aw + 10.0f), 56, 1};
        }

        gfx_draw_text(x1, y, 22, fw, title);
        if (g_ui.top == 3) ui_ps5_round_rect(x3 - 14, y - 2, x3 + (float)fw2 + 14, y + 31, 16, fp);
        gfx_draw_text(x2, y, 22, (g_ui.top == 2) ? fw : fd, lab);
        gfx_draw_text(x3, y, 22, (g_ui.top == 3) ? fw : fd, flab);

        g_ui.top_cat_hit   = (UiHitRect){(int)(x1 - 2.0f), 8, (int)(x1 + tw + 2.0f), 56, 1};
        g_ui.top_store_hit = (UiHitRect){(int)(x2 - 14), 8, (int)(x2 + sw + 14), 56, 2};
        g_ui.top_files_hit = (UiHitRect){(int)(x3 - 14), 8, (int)(x3 + fw2 + 14), 56, 3};
    }

    ui_draw_ps5_top_status(he, hdy);
    draw_store_cm();
}

static void draw_ps5_footer_actions(float cy, unsigned int col) {
    if (g_ui.lib || g_ui.grid_mode) return;
    float gap = 18.0f, icon = 20.0f;
    const char *lay_txt = lang_get(LK_View);
    const char *sq_txt  = lang_get(LK_Categories);
    int lay_tw = gfx_text_width(lay_txt, 20);
    int sq_tw  = gfx_text_width(sq_txt, 20);
    float lay_w = icon + 6.0f + (float)lay_tw;
    float lay_x = PS5_RIGHT - lay_w;

    if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, lay_x, cy + 3, icon, icon, col);
    gfx_draw_text(lay_x + icon + 6.0f, cy, 20, col, lay_txt);
    g_ui.layout_btn_hit = (UiHitRect){(int)(lay_x - 6), (int)(cy - 6), (int)(lay_x + lay_w + 6), (int)(cy + 26), 0};

    int sl_w = gfx_text_width("/", 20);
    float sg = 6.0f;
    float grp_w = icon + sg + (float)sl_w + sg + icon;
    float grp_x = lay_x - gap - grp_w;

    if (g_ui_assets.cat_l) gfx_draw_image_scaled(g_ui_assets.cat_l, grp_x, cy + 3, icon, icon, col);
    else gfx_draw_text(grp_x + 4, cy, 20, col, "L");
    gfx_draw_text(grp_x + icon + sg, cy, 20, col, "/");
    if (g_ui_assets.cat_r) gfx_draw_image_scaled(g_ui_assets.cat_r, grp_x + icon + sg + sl_w + sg, cy + 3, icon, icon, col);
    else gfx_draw_text(grp_x + icon + sg + sl_w + sg + 4, cy, 20, col, "R");

    g_ui.pill_hits[4] = (UiHitRect){(int)(grp_x - 6), (int)(cy - 6), (int)(grp_x + icon + sg + sl_w * 0.5f), (int)(cy + 26), 4};
    g_ui.pill_hits[3] = (UiHitRect){(int)(grp_x + icon + sg + sl_w * 0.5f), (int)(cy - 6), (int)(grp_x + grp_w + 6), (int)(cy + 26), 3};

    float sq_w = icon + 6.0f + (float)sq_tw;
    float sq_x = grp_x - gap - sq_w;
    if (g_ui_assets.btn_square) gfx_draw_image_scaled(g_ui_assets.btn_square, sq_x, cy + 3, icon, icon, col);
    gfx_draw_text(sq_x + icon + 6.0f, cy, 20, col, sq_txt);
    g_ui.pill_hits[5] = (UiHitRect){(int)(sq_x - 6), (int)(cy - 6), (int)(sq_x + sq_w + 6), (int)(cy + 26), 5};
}

static void draw_ps5_recent(void) {
    if (g_ui.grid_mode || g_ui.lib || g_ui.gt_dir != 0) {
        g_ui.recent_hit_count = 0;
        return;
    }
    int n = g_app.recently_played.count;
    if (n > 5) n = 5;
    if (g_ui.rsel > n) g_ui.rsel = n > 0 ? n : 1;
    if (g_ui.focus == 1 && n == 0) g_ui.focus = 0;
    if (n == 0) { g_ui.recent_hit_count = 0; return; }

    float yoff = s_yoff_smooth;
    float kl = ui_ps5_ie(48.0f, 24.0f, true);
    unsigned int FWL = ui_fade_color(gfx_rgba(255, 255, 255, 255), kl);
    unsigned int FSL = ui_fade_color(gfx_rgba(0, 0, 0, 170), kl);

    const char *label = lang_get(LK_Recently_Played);
    int lw = gfx_text_width(label, 20);
    float label_y = 490.0f + yoff + floorf((1.0f - kl) * 24.0f + 0.5f);
    gfx_draw_text(PS5_LEFT + 1, label_y + 1, 20, FSL, label);
    gfx_draw_text(PS5_LEFT, label_y, 20, FWL, label);

    /* Real filled downward-pointing triangle next to "Recently Played" */
    {
        float tri_cx = floorf(PS5_LEFT + (float)lw + 15.0f + 0.5f);
        float tri_y0 = floorf(label_y + 10.0f + 0.5f);
        float tri_hw = 5.5f;
        float tri_h  = 6.0f;
        vita2d_color_vertex *vs = (vita2d_color_vertex *)vita2d_pool_memalign(
            6 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
        if (vs) {
            /* Drop shadow triangle */
            vs[0] = (vita2d_color_vertex){ tri_cx - tri_hw + 1.0f, tri_y0 + 1.0f,         0.5f, FSL };
            vs[1] = (vita2d_color_vertex){ tri_cx + tri_hw + 1.0f, tri_y0 + 1.0f,         0.5f, FSL };
            vs[2] = (vita2d_color_vertex){ tri_cx + 1.0f,          tri_y0 + tri_h + 1.0f, 0.5f, FSL };
            /* Foreground white triangle */
            vs[3] = (vita2d_color_vertex){ tri_cx - tri_hw,        tri_y0,                0.5f, FWL };
            vs[4] = (vita2d_color_vertex){ tri_cx + tri_hw,        tri_y0,                0.5f, FWL };
            vs[5] = (vita2d_color_vertex){ tri_cx,                 tri_y0 + tri_h,        0.5f, FWL };
            vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, vs, 6);
        }
    }

    /* PS5 Official News-style large square cards using enlarged icon + game logo */
    int edge_def  = g_app.cfg.viewCoverEdge[VIEW_PSISH];
    float slot_w  = 200.0f;
    float slot_h  = 200.0f;
    float gap     = 18.0f;
    float left    = PS5_LEFT;
    float row_y   = 532.0f + yoff;

    static float s_ps5_rx = 0.0f;
    float target_rx = (g_ui.focus == 1 && g_ui.rsel > 4) ? -(float)(g_ui.rsel - 4) * (slot_w + gap) : 0.0f;
    float drx = target_rx - s_ps5_rx;
    s_ps5_rx = (fabsf(drx) < 0.5f) ? target_rx : (s_ps5_rx + drx * 0.28f);

    g_ui.recent_hit_count = 0;
    for (int i = 0; i < n; i++) {
        const GameEntry *rg = &g_app.recently_played.items[i];
        float x = floorf(left + s_ps5_rx + (float)i * (slot_w + gap) + 0.5f);
        bool selected = (g_ui.focus == 1 && g_ui.rsel == i + 1);
        if (x + slot_w > 0.0f && x < SCREEN_W && g_ui.recent_hit_count < 16) {
            g_ui.recent_hits[g_ui.recent_hit_count++] = (UiHitRect){(int)x, (int)row_y, (int)(x + slot_w), (int)(row_y + slot_h + 26.0f), i + 1};
        }
        if (row_y < SCREEN_H && x + slot_w > 0.0f && x < SCREEN_W) {
            const char *rcp = ui_get_deckish_enlarged_path(rg);
            if (!rcp || !rcp[0]) rcp = ui_game_cover_path(rg, 1);
            vita2d_texture *cov = (rcp && rcp[0]) ? async_tex_request(rcp) : NULL;

            float dw = slot_w, dh = slot_h, ix = x, iy = row_y;
            int cr = 0;
            if (edge_def != 0) {
                float m = fminf(dw, dh);
                float r_unhl = (edge_def == 2) ? fmaxf(6.0f, floorf(m * 0.08f + 0.5f)) : fmaxf(4.0f, floorf(m * 0.04f + 0.5f));
                float r_hl   = (edge_def == 2) ? fmaxf(8.0f, floorf(m * 0.12f + 0.5f)) : fmaxf(5.0f, floorf(m * 0.08f + 0.5f));
                cr = (int)floorf((selected ? r_hl : r_unhl) + 0.5f);
            }

            ui_ps5_round_rect(ix - 1.0f, iy - 1.0f, ix + dw + 1.0f, iy + dh + 1.0f, cr + 1, gfx_rgba(0, 0, 0, 85));
            if (cov) {
                ui_draw_cover_rounded(cov, ix, iy, dw, dh, 1, cr, !selected, gfx_rgba(255, 255, 255, 255));
            } else {
                ui_draw_skeleton_cover(ix, iy, dw, dh, cr, 1.0f);
            }
            {
                const char *lp = ui_get_cached_logo_path(rg);
                vita2d_texture *ltex = (lp && lp[0]) ? async_tex_request(lp) : NULL;
                if (ltex) {
                    int rw = (int)vita2d_texture_get_width(ltex);
                    int rh = (int)vita2d_texture_get_height(ltex);
                    if (rw > 0 && rh > 0) {
                        float pad = 14.0f;
                        float box_w = fmaxf(24.0f, dw - pad * 2.0f);
                        float box_h = fmaxf(24.0f, dh - pad * 2.0f);
                        float sc = fminf(box_w / (float)rw, box_h / (float)rh);
                        float lw = floorf((float)rw * sc + 0.5f);
                        float lh = floorf((float)rh * sc + 0.5f);
                        float lx = floorf(ix + (dw - lw) * 0.5f + 0.5f);
                        float ly = floorf(iy + (dh - lh) * 0.5f + 0.5f);
                        ui_ps5_round_rect(ix, iy, ix + dw, iy + dh, cr, gfx_rgba(0, 0, 0, 56));
                        gfx_draw_image_scaled(ltex, lx + 2.0f, ly + 2.0f, lw, lh, gfx_rgba(0, 0, 0, 145));
                        gfx_draw_image_scaled(ltex, lx, ly, lw, lh, gfx_rgba(255, 255, 255, 255));
                    }
                }
            }
            if (selected) {
                draw_ps5_focus_outline(ix, iy, dw, dh, cr, 1.0f, true);
                ui_draw_fav_pill(ix, iy, dw, dh, rg, 255, "br");
            }

            /* Game name underneath each big Recents card */
            float name_y = row_y + slot_h + 10.0f;
            if (name_y < SCREEN_H - 12.0f) {
                char tfit[96];
                gfx_fit_text(tfit, sizeof(tfit), rg->apptitle, 15, slot_w - 8.0f);
                float tcx = x + slot_w * 0.5f;
                unsigned int ncol = selected ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(206, 212, 224, 225);
                gfx_draw_text_center(tcx + 1.0f, name_y + 1.0f, 15, gfx_rgba(0, 0, 0, 175), tfit);
                gfx_draw_text_center(tcx, name_y, 15, ncol, tfit);
            }
        }
    }
}

void view_psish_draw(void) {
    ui_common_begin_frame();

    const GameList *def = &g_app.active_view_list;
    int total = def->count;

    /* Advance Grid <-> Main transition BEFORE drawing so the closing frame never drops HUD/pills (zero flicker!) */
    if (g_ui.grid_mode && total >= 1) {
        if (g_ui.gt_dir == -1) {
            g_ui.gt = fmaxf(0.0f, g_ui.gt - 0.052f);
            if (g_ui.gt <= 0.0f) {
                g_ui.gt = 0.0f;
                g_ui.gt_dir = 0;
                g_ui.grid_mode = false;
                if (g_app.current_category == 2 && !config_is_category_visible(2)) {
                    ui_select_category(0);
                    def = &g_app.active_view_list;
                    total = def->count;
                }
                if (g_ui.lib_ret) {
                    g_ui.lib = true;
                    g_ui.lib_ret = false;
                    g_ui.lib_t = 1.0f;
                    int lp = total + 1;
                    g_ui.scroll = (float)lp;
                    g_ui.target = (float)lp;
                    g_ui.prev_p = lp;
                    g_ui.scroll_cat = g_app.current_category;
                    g_ui.scroll_total = total;
                } else {
                    g_ui.lib = false;
                    g_ui.settle = 25;
                    int ret_p = g_app.selected_index + 1;
                    g_ui.scroll = (float)ret_p;
                    g_ui.target = (float)ret_p;
                    g_ui.prev_p = ret_p;
                    g_ui.scroll_cat = g_app.current_category;
                    g_ui.scroll_total = total;
                }
            }
        } else if (g_ui.gt < 1.0f) {
            g_ui.gt = fminf(1.0f, g_ui.gt + 0.052f);
            if (g_ui.gt >= 1.0f) {
                g_ui.gt = 1.0f;
                g_ui.gt_dir = 0;
            }
        }
    }

    const GameEntry *focused = NULL;
    if (g_ui.focus == 1 && g_ui.rsel >= 1 && g_ui.rsel <= g_app.recently_played.count) {
        focused = &g_app.recently_played.items[g_ui.rsel - 1];
    } else if ((g_ui.grid_mode || !g_ui.lib) && total > 0 && g_app.selected_index >= 0 && g_app.selected_index < total) {
        focused = &def->items[g_app.selected_index];
    }

    /* Track newly installed game highlight -> clears yellow '!' badge once highlighted and left */
    ui_ps5_track_new_game_view(
        (g_ui.top == 0 && g_ui.focus == 0 && !g_ui.lib && !g_ui.grid_lib_focus) ? focused : NULL,
        false);

    /* Update PS5 boot logo reveal timing (matches ps5_boot_preload_done in original Lua:
       preload visible covers -2..+8, first 3 backgrounds, and first 3 logos under the black boot veil) */
    if (g_ui.ps5_intro_active && !g_ui.ps5_intro_rev_set) {
        bool covers_ready = true;
        int intro_shape = g_app.cfg.viewCoverShape[VIEW_PSISH];
        if (total > 0) {
            int center = g_app.selected_index;
            if (center < 0 || center >= total) center = 0;
            for (int off = 8; off >= -2; off--) {
                int ci = ((center + off) % total + total) % total;
                const GameEntry *cg = &def->items[ci];
                const char *icp = ui_game_cover_path(cg, intro_shape);
                if (icp[0] && cg->has_cover) {
                    if (!async_tex_request(icp) && !async_tex_is_failed(icp)) {
                        if (off >= -1 && off <= 5) covers_ready = false;
                    }
                }
            }
            for (int bi = 2; bi >= 0; bi--) {
                int ci = ((center + bi) % total + total) % total;
                const GameEntry *cg = &def->items[ci];
                const char *bp = ui_get_effective_bg_path(cg);
                if (bp[0] && !async_tex_request(bp) && !async_tex_is_failed(bp) && bi == 0) {
                    covers_ready = false;
                }
                const char *lp = ui_get_cached_logo_path(cg);
                if (lp[0] && !async_tex_request(lp) && !async_tex_is_failed(lp) && bi == 0) {
                    covers_ready = false;
                }
            }
        }
        uint32_t waited = g_ui.frame - g_ui.ps5_intro_frame0;
        (void)covers_ready;
        if (waited >= 8) { /* start the animation right away; preload runs behind it */
            g_ui.ps5_intro_rev_set = true;
            g_ui.ps5_intro_rev_frame = g_ui.frame;
        }
    }

    ui_draw_background(focused, 0.0f);

    if (total < 1) {
        g_ui.grid_mode = false;
        g_ui.gt = 0.0f; g_ui.gt_dir = 0; g_ui.lib = false;
        draw_ps5_top_overlay();
        gfx_draw_text_center(SCREEN_W * 0.5f, 250, 22, ui_text_muted(), lang_get(LK_Search_No_Results));
        draw_ps5_footer_actions(490.0f, gfx_rgba(255, 255, 255, 255));
        draw_ps5_recent();
        return;
    }

    if (g_app.selected_index < 0) g_app.selected_index = 0;
    if (g_app.selected_index >= total) g_app.selected_index = total - 1;
    int p = g_app.selected_index + 1;

    if (g_ui.grid_mode && g_ui.gt >= 1.0f && g_ui.gt_dir == 0) {
        ui_grid_draw(def);
        draw_store_cm();
        return;
    }

    bool in_grid_trans = g_ui.grid_mode && (g_ui.gt_dir != 0 || (g_ui.gt > 0.0f && g_ui.gt < 1.0f));
    int seq_total = total + 1;
    if (!in_grid_trans && (g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total)) {
        g_ui.lib = false;
    }
    int nav_p = in_grid_trans ? (g_ui.lib_ret ? seq_total : p) : (g_ui.lib ? seq_total : p);

    /* Game Library peek progress */
    if (g_ui.lib && g_ui.settle >= 6 && !g_ui.grid_mode && g_ui.gt == 0.0f && g_ui.gt_dir == 0) {
        g_ui.lib_t = fminf(1.0f, g_ui.lib_t + 0.055f);
    } else if (!g_ui.lib || g_ui.grid_mode) {
        g_ui.lib_t = fmaxf(0.0f, g_ui.lib_t - 0.08f);
    }

    /* Original crisp glide / fling scroll (locked during Grid <-> Main transition so no ghost tile jumps over Game Library) */
    ui_fling_tick(seq_total);
    if (in_grid_trans || g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total || g_ui.scroll < 0.5f) {
        g_ui.scroll = (float)nav_p;
        g_ui.target = (float)nav_p;
        g_ui.prev_p = nav_p;
        g_ui.scroll_cat = g_app.current_category;
        g_ui.scroll_total = total;
        s_scroll_vel = 0.0f;
    } else {
        if (nav_p != g_ui.prev_p) {
            g_ui.target += (float)(nav_p - g_ui.prev_p);
            g_ui.prev_p = nav_p;
            g_ui.settle = 0;
        } else {
            g_ui.settle++;
        }
        float dist = g_ui.target - g_ui.scroll;
        if (g_ui.fling.active && g_ui.fling.direct) {
            g_ui.scroll = g_ui.fling.scroll;
        } else if (fabsf(dist) < 0.01f || fabsf(dist) > 12.0f) {
            g_ui.scroll = g_ui.target;
        } else {
            g_ui.scroll += dist * 0.25f;
        }
    }

    float target_yoff = (g_ui.focus == 1) ? -256.0f : 0.0f;
    s_yoff_smooth += (target_yoff - s_yoff_smooth) * 0.28f;
    if (fabsf(target_yoff - s_yoff_smooth) < 0.5f) s_yoff_smooth = target_yoff;
    float yoff = s_yoff_smooth;
    float carousel_fade = 1.0f - fminf(1.0f, fabsf(yoff) / 140.0f);

    float i_panel = floorf((1.0f - ui_ps5_ie(40.0f, 28.0f, false)) * 30.0f + 0.5f);
    float kl = ui_ps5_ie(48.0f, 24.0f, true);
    float i_label = floorf((1.0f - kl) * 24.0f + 0.5f);
    unsigned int FWL = ui_fade_color(gfx_rgba(255, 255, 255, 255), kl);

    /* Reverted to original PSish layout and sizing */
    float tile_y = PS5_TILE_Y + yoff;
    bool row_trans = (g_ui.gt_dir != 0) || (g_ui.gt > 0.0f && g_ui.gt < 1.0f);
    if (row_trans) {
        float ge = g_ui.gt * g_ui.gt * (3.0f - 2.0f * g_ui.gt);
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, (uint8_t)(195.0f * ge + 0.5f)));
    }

    float s = g_ui.scroll;
    bool ps5_finite = (seq_total <= 6);
    int base = ps5_finite ? 1 : (int)floorf(s);
    int limit = 7;
    int kmin = ps5_finite ? 0 : ((seq_total > 1) ? -2 : 0);
    int kmax = ps5_finite ? (seq_total - 1) : 8;
    int k_vis0 = ps5_finite ? 0 : ((base + kmin < 1) ? (1 - base) : kmin);
    float fin_x = PS5_LEFT;

    int shape_def = g_app.cfg.viewCoverShape[VIEW_PSISH];
    int edge_def  = g_app.cfg.viewCoverEdge[VIEW_PSISH];

    bool  has_focus_ring = false;
    float fr_t = 0.0f, fr_ix = 0.0f, fr_iy = 0.0f, fr_dw = 0.0f, fr_dh = 0.0f, fr_ie = 0.0f;
    int   fr_cr = 0;

    g_ui.tile_hit_count = 0;
    for (int k = kmin; k <= kmax; k++) {
        int idx = base + k;
        float d = (float)idx - s;
        if (ps5_finite ? (idx >= 1 && idx <= seq_total) : (d > (float)kmin - 0.6f && d < (float)limit && idx >= 1 && idx <= seq_total)) {
            int l = ((idx - 1) % seq_total) + 1;
            bool is_lib = (l == seq_total);
            const GameEntry *g = is_lib ? NULL : &def->items[l - 1];
            float t = fmaxf(0.0f, 1.0f - fabsf(d));
            int shape = is_lib ? 2 : shape_def;
            float small_w = floorf(PS5_SMALL * PS5_MAXW / PS5_MAXH + 0.5f);
            float slot_w = small_w + (PS5_MAXW - small_w) * t;
            float slot_h = PS5_SMALL + (PS5_MAXH - PS5_SMALL) * t;
            float slot_x;
            if (ps5_finite) {
                slot_x = fin_x;
                fin_x += slot_w + PS5_GAP;
            } else {
                float gg = fminf(fmaxf(d, 0.0f), 1.0f);
                slot_x = PS5_TILE_X + d * (small_w + PS5_GAP) + (PS5_MAXW - small_w) * gg;
            }

            float ix_t = 1.0f;
            if (g_ui.ps5_intro_active) {
                if (!g_ui.ps5_intro_rev_set) {
                    ix_t = 0.0f;
                } else {
                    float raw = (ui_intro_dt() - (float)(k - k_vis0) * 6.0f) / 54.0f;
                    ix_t = fmaxf(0.0f, fminf(1.0f, raw));
                }
            }
            float ie_t = ((ix_t >= 1.0f) ? 1.0f : fminf(1.0f, ix_t * 13.5f)) * carousel_fade;

            vita2d_texture *cov = NULL;
            float iw = 1.0f, ih = 1.0f;
            if (!is_lib) {
                const char *cp = ui_game_cover_path(g, shape);
                cov = cp[0] ? async_tex_request(cp) : NULL;
                if (cov) {
                    iw = (float)vita2d_texture_get_width(cov);
                    ih = (float)vita2d_texture_get_height(cov);
                }
            }

            float dw, dh, ix, iy;
            if (shape == 0 && iw > 0.0f && ih > 0.0f) {
                float sc = fminf(slot_w / iw, slot_h / ih);
                dw = floorf(iw * sc + 0.5f);
                dh = floorf(ih * sc + 0.5f);
                ix = floorf(slot_x + (slot_w - dw) * 0.5f + 0.5f);
                iy = floorf(tile_y + ((slot_h - dh) * 0.5f) * t + 0.5f);
            } else if (shape == 2) {
                dw = floorf(fminf(slot_w, slot_h) + 0.5f);
                dh = dw;
                ix = floorf(slot_x + (slot_w - dw) * 0.5f + 0.5f);
                iy = floorf(tile_y + 0.5f);
            } else {
                dw = floorf(slot_w + 0.5f);
                dh = floorf(slot_h + 0.5f);
                ix = floorf(slot_x + 0.5f);
                iy = floorf(tile_y + 0.5f);
            }

            if (ix_t < 1.0f) {
                ix += floorf(ui_ps5_tile_off(ix_t) * 125.0f + 0.5f);
            }
            if (t > 0.5f && g_ui.focus == 0) {
                float csc = ui_press_scale(true);
                if (csc < 1.0f) {
                    float dx = dw * (1.0f - csc) * 0.5f, dy = dh * (1.0f - csc) * 0.5f;
                    ix += dx; iy += dy; dw -= 2.0f * dx; dh -= 2.0f * dy;
                }
            }
            if (row_trans && !is_lib) {
                float r_ge = g_ui.gt * g_ui.gt * (3.0f - 2.0f * g_ui.gt);
                if (g_ui.lib_ret) {
                    float orig_x = ps5_finite ? PS5_LEFT : 176.0f;
                    float r_cur_x = orig_x + (40.0f - orig_x) * r_ge;
                    float r_cur_y = 84.0f + (38.0f - 84.0f) * r_ge;
                    float r_scale = 1.0f - (1.0f - 28.0f / 156.0f) * r_ge;
                    float rel_x = ix - orig_x;
                    float rel_y = iy - 84.0f;
                    dw = floorf(dw * r_scale + 0.5f);
                    dh = floorf(dh * r_scale + 0.5f);
                    ix = floorf(r_cur_x + rel_x * r_scale + 0.5f);
                    iy = floorf(r_cur_y + rel_y * r_scale + 0.5f);
                }
                ie_t *= fmaxf(0.0f, 1.0f - r_ge * 1.6f);
            }

            if (ix + dw > 0.0f && ix < SCREEN_W && ie_t > 0.01f) {
                int cr = 0;
                if (edge_def != 0) {
                    float m = fminf(dw, dh);
                    float r_unhl = (edge_def == 2) ? fmaxf(4.0f, floorf(m * 0.08f + 0.5f)) : fmaxf(3.0f, floorf(m * 0.04f + 0.5f));
                    float r_hl   = (edge_def == 2) ? fmaxf(6.0f, floorf(m * 0.12f + 0.5f)) : fmaxf(4.0f, floorf(m * 0.08f + 0.5f));
                    cr = (int)floorf(r_unhl + (r_hl - r_unhl) * t + 0.5f);
                }

                bool lib_hidden = is_lib && (g_ui.grid_mode || g_ui.gt != 0.0f || g_ui.gt_dir != 0);
                if (!lib_hidden) {
                    if (ie_t >= 1.0f) {
                        ui_ps5_round_rect(ix - 1, iy - 1, ix + dw + 1, iy + dh + 1, cr + 1, gfx_rgba(0, 0, 0, 75));
                    }
                    if (t > fr_t) {
                        has_focus_ring = true;
                        fr_t = t;
                        fr_ix = ix; fr_iy = iy; fr_dw = dw; fr_dh = dh;
                        fr_cr = cr; fr_ie = ie_t;
                    }
                }

                if (is_lib) {
                    if (!g_ui.grid_mode && g_ui.gt == 0.0f && g_ui.gt_dir == 0) {
                        ui_draw_ps5_lib_tile(ix, iy, dw, dh, cr, ie_t);
                    }
                } else if (cov) {
                    /* Always use smooth rounded corners (coarse = false) so tiles never snap mid-scroll */
                    ui_draw_cover_rounded(cov, ix, iy, dw, dh, shape_def, cr, !(t > 0.85f && !g_ui.fling.active),
                                          ui_fade_color(gfx_rgba(255, 255, 255, 255), ie_t));
                } else {
                    draw_ps5_glass_tile(ix, iy, dw, dh, cr, ie_t);
                }

                if (!is_lib && g) {
                    ui_draw_new_badge(ix, iy, dw, dh, g, ie_t);
                }

                if (!is_lib && ie_t >= 1.0f && g_ui.focus == 0) {
                    if (g_ui.fling.active && t > 0.5f) {
                        int pa = (int)(255.0f * (t - 0.5f) * 2.0f);
                        if (pa > 255) pa = 255;
                        ui_draw_fav_pill(ix, iy, dw, dh, g, (uint8_t)pa, "br");
                    } else if (t >= 0.5f) {
                        ui_draw_fav_pill(ix, iy, dw, dh, g, (t >= 0.99f) ? 255 : (uint8_t)(255.0f * t), "br");
                    }
                }
                if (g_ui.tile_hit_count < 32) {
                    g_ui.tile_hits[g_ui.tile_hit_count++] = (UiHitRect){(int)ix, (int)iy, (int)(ix + dw), (int)(iy + dh), l};
                }
            }
        }
    }

    /* Draw single PS5 focus outline after all covers so adjacent tiles never overlap or flash */
    if (has_focus_ring && fr_t > 0.35f) {
        bool row_active = (g_ui.focus == 0 && g_ui.top == 0);
        float base_a = row_active ? 1.0f : 0.48f;
        float ramp = fminf(1.0f, (fr_t - 0.35f) / 0.50f);
        ramp = ramp * ramp * (3.0f - 2.0f * ramp);
        float oa_f = base_a * ramp * fr_ie;
        draw_ps5_focus_outline(fr_ix, fr_iy, fr_dw, fr_dh, fr_cr, oa_f, row_active && fr_t > 0.85f);

        /* PS5-style [SYSTEM] Game Name badge right beside the bottom-right of the selected tile (matches Image 1) */
        if (!g_ui.lib && g_ui.focus == 0 && !g_ui.grid_mode && g_ui.gt_dir == 0 && p >= 1 && p <= total) {
            const GameEntry *bg = &def->items[p - 1];
            float ba = ramp * fr_ie;
            if (ba > 0.05f) {
                const char *sys_lbl = cat_get_label(apptype_to_showcat(bg->app_type));
                if (!sys_lbl || !sys_lbl[0]) sys_lbl = "PS Vita";
                char sys_up[48];
                int si = 0;
                for (; sys_lbl[si] && si < 47; si++) {
                    char ch = sys_lbl[si];
                    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
                    sys_up[si] = ch;
                }
                sys_up[si] = '\0';

                float bx = floorf(fr_ix + fr_dw + PS5_GAP + 2.0f);
                float bh = 24.0f;
                float small_bottom = tile_y + ((shape_def == 2) ? floorf(PS5_SMALL * PS5_MAXW / PS5_MAXH + 0.5f) : PS5_SMALL);
                float by = floorf(fr_iy + fr_dh - bh - ((shape_def == 2) ? 6.0f : 12.0f));
                if (by < small_bottom + 8.0f) by = floorf(small_bottom + 8.0f);

                int sw = gfx_text_width(sys_up, 13);
                float bw = (float)sw + 18.0f;
                float bcy = by + bh * 0.5f;

                /* White rounded system badge + crisp dark system text */
                ui_ps5_round_rect(bx, by, bx + bw, by + bh, 4, ui_fade_color(gfx_rgba(242, 246, 252, 240), ba));
                gfx_draw_text(bx + 9.0f, bcy - 0.6375f * 13.0f, 13, ui_fade_color(gfx_rgba(44, 52, 66, 255), ba), sys_up);

                /* Game title immediately to the right of the badge */
                float tx = bx + bw + 10.0f;
                float max_tw = PS5_RIGHT - tx;
                if (max_tw > 40.0f) {
                    char tfit[128];
                    gfx_fit_text(tfit, sizeof(tfit), bg->apptitle, 21, max_tw);
                    float tty = bcy - 0.6375f * 21.0f;
                    gfx_draw_text(tx + 1.0f, tty + 1.0f, 21, ui_fade_color(gfx_rgba(0, 0, 0, 165), ba), tfit);
                    gfx_draw_text(tx, tty, 21, ui_fade_color(gfx_rgba(255, 255, 255, 255), ba), tfit);
                }
            }
        }
    }

    if (!g_ui.grid_mode && g_ui.gt == 0.0f && g_ui.gt_dir == 0 && g_ui.lib_t > 0.01f) {
        ui_draw_ps5_lib_peek(def, g_ui.lib_t);
    }

    if ((g_ui.lib || g_ui.grid_mode) && g_ui.focus == 0) {
        if (g_ui.grid_mode) ui_grid_draw(def);
        else draw_ps5_top_overlay();
        return;
    }

    /* Info + Play/Details Pill under selected tile (L19082-19191) */
    const GameEntry *sel_game = (g_ui.focus == 1 && g_ui.rsel >= 1 && g_ui.rsel <= g_app.recently_played.count)
                                ? &g_app.recently_played.items[g_ui.rsel - 1]
                                : &def->items[p - 1];
    float iw_max = PS5_RIGHT - PS5_TILE_X - 24.0f;
    float ease_s = fminf(1.0f, fmaxf(0.0f, ((float)g_ui.settle - 3.0f) / 18.0f));
    float u = 1.0f - ease_s;
    float kp = ui_ps5_ie(40.0f, 28.0f, false) * (1.0f - u * u * u);

    /* Preload covers (±5), hero backgrounds (±2), and logos (±2) around the selected game */
    if (g_ui.focus == 0 && !g_ui.lib && total > 0) {
        ui_preload_nearby_art(def, g_app.selected_index, shape_def, false);
    }
    vita2d_texture *logo_tex = NULL;
    if (sel_game) {
        const char *lp = ui_get_cached_logo_path(sel_game);
        if (lp[0]) logo_tex = async_tex_request(lp);
    }

    if (kp > 0.01f && sel_game) {
        unsigned int FW = ui_fade_color(gfx_rgba(255, 255, 255, 255), kp);
        unsigned int FL = ui_fade_color(gfx_rgba(190, 190, 200, 255), kp);
        unsigned int FS = ui_fade_color(gfx_rgba(0, 0, 0, 170), kp);

        float CX = 254.0f; /* fixed: independent of cover size */
        float cmax = fminf(iw_max, 640.0f);
        float TY = 84.0f + yoff + 266.0f + i_panel; /* fixed: independent of cover size */
        float PYL_ref = 84.0f + yoff + 334.0f + i_panel;
        bool show_info = (g_app.cfg.showInfoInMain != 0);

        bool is_continue = (show_info && g_app.recently_played.count > 0 &&
                            strcmp(g_app.recently_played.items[0].game_path, sel_game->game_path) == 0);
        const char *tag = is_continue ? lang_get(LK_Continue_Playing) : NULL;
        int tag_w = tag ? gfx_text_width_font(FONT_ITALIC, tag, 14) : 0;

        bool drew_logo = false;
        if (logo_tex) {
            int raw_w = (int)vita2d_texture_get_width(logo_tex);
            int raw_h = (int)vita2d_texture_get_height(logo_tex);
            if (raw_w > 0 && raw_h > 0) {
                /* Bigger uniform visual-weight logos (68..96px height band, or up to 120px when info is hidden) */
                float logo_bot = show_info ? (TY + 34.0f) : (PYL_ref - 10.0f);
                float max_cap_h = show_info ? 96.0f : 120.0f;
                float aspect = (float)raw_w / (float)raw_h;
                float lh = sqrtf((show_info ? 31000.0f : 42000.0f) / fmaxf(aspect, 0.5f));
                if (lh > max_cap_h) lh = max_cap_h;
                if (lh < 66.0f) lh = 66.0f;
                float lw = lh * aspect;
                if (lw > 440.0f) {
                    lw = 440.0f;
                    lh = lw / aspect;
                }
                /* Keep logo cleanly below the selected cover tile */
                float max_lh = logo_bot - (tile_y + PS5_MAXH + 6.0f);
                if (max_lh > 56.0f && lh > max_lh) {
                    lh = max_lh;
                    lw = lh * aspect;
                }
                lw = floorf(lw + 0.5f);
                lh = floorf(lh + 0.5f);
                float gw = lw + (tag ? (12.0f + (float)tag_w) : 0.0f);
                float lx = fmaxf(44.0f, CX - floorf(gw * 0.5f));
                float ly = floorf(logo_bot - lh + 0.5f);
                /* PS5-style entry: logo rises and fades in on each new game */
                static char anim_key[512];
                static float anim_t = 1.0f;
                if (strcmp(anim_key, sel_game->game_path)) {
                    snprintf(anim_key, sizeof(anim_key), "%s", sel_game->game_path);
                    anim_t = 0.0f;
                }
                anim_t = fminf(1.0f, anim_t + 0.05f);
                float inv = 1.0f - anim_t, e = 1.0f - inv * inv * inv;
                ly += (1.0f - e) * 26.0f;
                gfx_draw_image_scaled(logo_tex, lx + 2.0f, ly + 2.0f, lw, lh,
                                      ui_fade_color(gfx_rgba(0, 0, 0, 130), kp * e));
                gfx_draw_image_scaled(logo_tex, lx, ly, lw, lh, ui_fade_color(gfx_rgba(255, 255, 255, 255), kp * e));
                if (tag) {
                    gfx_draw_text_font(FONT_ITALIC, lx + lw + 12.0f, TY + 10.0f, 14, FL, tag);
                }
                drew_logo = true;
            }
        }

        if (!drew_logo) {
            float title_max = tag ? fmaxf(40.0f, cmax - (float)tag_w - 14.0f) : cmax;
            char big[256];
            gfx_fit_text(big, sizeof(big), sel_game->apptitle, 25, title_max);
            int bw = gfx_text_width(big, 25);
            float gw = (float)bw + (tag ? (12.0f + (float)tag_w) : 0.0f);
            float tx0 = fmaxf(40.0f, CX - floorf(gw * 0.5f));
            float ty_title = show_info ? TY : (TY + 16.0f);
            gfx_draw_text(tx0 + 1, ty_title + 1, 25, FS, big);
            gfx_draw_text(tx0, ty_title, 25, FW, big);
            if (tag) {
                gfx_draw_text_font(FONT_ITALIC, tx0 + (float)bw + 12.0f, TY + 8.0f, 14, FL, tag);
            }
        }

        if (show_info) {
            char pt[48] = "";
            char sub_raw[384];
            const char *szv = get_cached_size(sel_game);
            if (plugin_get_playtime(sel_game->name, pt, sizeof(pt)) && pt[0]) {
                snprintf(sub_raw, sizeof(sub_raw), "%s  •  %s  •  %s  •  %d / %d",
                         sel_game->name, pt, szv, p, total);
            } else {
                snprintf(sub_raw, sizeof(sub_raw), "%s  •  %s  •  %d / %d",
                         sel_game->name, szv, p, total);
            }
            char sub[256];
            gfx_fit_text(sub, sizeof(sub), sub_raw, 20, cmax);
            int subw = gfx_text_width(sub, 20);
            float sx0 = fmaxf(40.0f, CX - floorf((float)subw * 0.5f));
            gfx_draw_text(sx0 + 1, TY + 39, 20, FS, sub);
            gfx_draw_text(sx0, TY + 38, 20, FL, sub);
        }
    }

    /* PS5-style Play Game capsule + separate '...' pill with matching flat matte color.
       Tight, balanced X/Y padding around the label & icons.
       Driven ONLY by intro fade `pf` (never `settle`/`kp`) so pills never refresh when switching games. */
    float pf = ui_ps5_ie(40.0f, 28.0f, false);
    if (pf > 0.01f && sel_game && !g_ui.grid_mode && g_ui.gt_dir == 0) {
        const unsigned int pill_font = 24;
        float CX = 254.0f; /* fixed: independent of cover size */
        float PYL = 84.0f + yoff + 334.0f + i_panel; /* fixed: independent of cover size */
        float ph = 48.0f;
        int pr = (int)(ph * 0.5f);
        float pill_gap = 12.0f;
        float icon_sz = 22.0f;
        float icon_gap = 9.0f;

        char play_txt[64];
        gfx_fit_text(play_txt, sizeof(play_txt), lang_get(LK_Play_Game), pill_font, 210.0f);
        int ptw = gfx_text_width(play_txt, pill_font);
        float play_content_w = (g_ui_assets.btn_x ? (icon_sz + icon_gap) : 0.0f) + (float)ptw;
        /* Balanced horizontal padding: 22px each side vs ~13-15px vertical padding */
        float play_w = floorf(play_content_w + 44.0f + 0.5f);

        float dot_r = 3.0f;
        float dot_step = 9.5f;
        float dots_w = 2.0f * dot_step + 2.0f * dot_r;
        float opt_icon_gap = 8.0f;
        float opt_content_w = (g_ui_assets.btn_triangle ? (icon_sz + opt_icon_gap) : 0.0f) + dots_w;
        float opt_w = fmaxf(ph, floorf(opt_content_w + 36.0f + 0.5f));

        float total_w = play_w + pill_gap + opt_w;
        float PXP = fmaxf(44.0f, CX - floorf(total_w * 0.5f));

        unsigned int pill_col = ui_fade_color(gfx_rgba(182, 188, 198, 132), pf);
        unsigned int FW_p = ui_fade_color(gfx_rgba(255, 255, 255, 255), pf);
        unsigned int FS_p = ui_fade_color(gfx_rgba(0, 0, 0, 95), pf);

        float pcy = PYL + ph * 0.5f;
        /* SawarabiGothic capHeight = 0.725 * size above baseline (y + size),
           so optical vertical center of text sits at y + (1.0 - 0.3625) * size = y + 0.6375 * size.
           Button PNGs (x.png/t.png) have visible bbox y=1..19 of 20 (ink center at 0.525 * icon_sz). */
        float icon_y = floorf(pcy - icon_sz * 0.525f + 0.5f);
        float pty = pcy - 0.6375f * (float)pill_font;

        /* Left pill: clean flat matte translucent light-grey "[X] Play Game" capsule */
        ui_ps5_round_rect(PXP, PYL, PXP + play_w, PYL + ph, pr, pill_col);

        float px_cur = PXP + (play_w - play_content_w) * 0.5f;
        if (g_ui_assets.btn_x) {
            gfx_draw_image_scaled(g_ui_assets.btn_x, floorf(px_cur + 0.5f), icon_y, icon_sz, icon_sz, FW_p);
            px_cur += icon_sz + icon_gap;
        }
        gfx_draw_text(px_cur + 1.0f, pty + 1.0f, pill_font, FS_p, play_txt);
        gfx_draw_text(px_cur, pty, pill_font, FW_p, play_txt);

        /* Right pill: exact same flat matte translucent color "[△] •••" pill */
        float ox_btn = PXP + play_w + pill_gap;
        ui_ps5_round_rect(ox_btn, PYL, ox_btn + opt_w, PYL + ph, pr, pill_col);

        float ox_cur = ox_btn + (opt_w - opt_content_w) * 0.5f;
        if (g_ui_assets.btn_triangle) {
            gfx_draw_image_scaled(g_ui_assets.btn_triangle, floorf(ox_cur + 0.5f), icon_y, icon_sz, icon_sz, FW_p);
            ox_cur += icon_sz + opt_icon_gap;
        }
        float first_dot_x = ox_cur + dot_r;
        for (int dot = 0; dot < 3; dot++) {
            gfx_draw_circle(first_dot_x + (float)dot * dot_step, pcy, dot_r, FW_p);
        }

        g_ui.pill_hits[1] = (UiHitRect){(int)PXP, (int)(PYL - 2), (int)(PXP + play_w), (int)(PYL + ph + 2), 1};
        g_ui.pill_hits[2] = (UiHitRect){(int)ox_btn, (int)(PYL - 2), (int)(ox_btn + opt_w), (int)(PYL + ph + 2), 2};
    }

    draw_ps5_footer_actions(490.0f + yoff + i_label, FWL);
    draw_ps5_recent();
    if (g_ui.grid_mode) ui_grid_draw(def);
    draw_ps5_top_overlay();

    /* PS logo boot zoom cutout reveal (exact original ModernFlow Lua ps5_intro_logo_draw) */
    if (g_ui.ps5_intro_active) {
        if (!g_ui.ps5_intro_rev_set) {
            gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 255));
        } else {
            uint32_t dt = g_ui.frame - g_ui.ps5_intro_rev_frame;
            if (g_ui.ps5_intro_is_cat) {
                if (dt < 40) {
                    uint8_t va = (uint8_t)(255.0f * (1.0f - (float)dt / 40.0f));
                    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, va));
                }
                if (dt > 70) g_ui.ps5_intro_active = false;
            } else {
                draw_ps5_logo_veil(ui_intro_dt() / 54.0f);
                if (ui_intro_dt() > 125.0f) g_ui.ps5_intro_active = false;
            }
        }
    }
}

/* Open the full Game Library grid from the Game Library tile (same as X / Down). */
static void psish_open_grid_from_lib(void) {
    g_ui.gt_peek = (g_ui.lib_t > 0.95f);
    ui_ps5_peek_handoff(-1);
    g_ui.grid_mode = true;
    g_ui.gt = 0.0f;
    g_ui.gt_dir = 1;
    g_ui.lib = false;
    g_ui.lib_ret = true;
    g_ui.lib_t = 0.0f;
    g_ui.settle = 0;
    g_ui.grid_lib_focus = false;
    g_app.selected_index = 0;
    g_ui.grid_scroll = 0;
    g_ui.grid_p = 1;
    ui_bg_request_crossfade();
    ui_grid_consume_nav_input();
    audio_play_click();
}

void view_psish_update(void) {
    if (g_ui.grid_mode) {
        ui_grid_update_input();
        return;
    }
    if (g_ui.store_cm) {
        update_store_cm_input();
        return;
    }

    const GameList *def = &g_app.active_view_list;
    int total = def->count;
    int seq_total = total + 1;
    int recent_n = g_app.recently_played.count;
    if (recent_n > 5) recent_n = 5;

    if (input_pressed(SCE_CTRL_START)) {
        audio_play_click();
        g_app.show_menu = 2;
        return;
    }
    if (input_pressed(SCE_CTRL_SELECT)) {
        ui_open_search();
        return;
    }
    if (input_pressed(SCE_CTRL_SQUARE)) {
        g_ui.top = 0;
        open_store_cm();
        return;
    }
    if (input_cancel_pressed() && ui_clear_search()) return;
    if (input_cancel_pressed()) {
        if (g_ui.top > 0) { g_ui.top = 0; audio_play_click(); return; }
        if (g_ui.focus == 1) { g_ui.focus = 0; audio_play_click(); return; }
        ui_grid_toggle_layout(false);
        return;
    }

    if (input_held(SCE_CTRL_DOWN)) {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_jump_alpha(-1); return; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_jump_alpha(1); return; }
    } else {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_step_category(-1); return; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_step_category(1); return; }
    }

    /* Top bar focus */
    if (g_ui.top > 0) {
        if (input_pressed(SCE_CTRL_LEFT)) {
            if (g_ui.top > 1) { g_ui.top--; audio_play_click(); }
        } else if (input_pressed(SCE_CTRL_RIGHT)) {
            if (g_ui.top < 5) { g_ui.top++; audio_play_click(); }
        } else if (input_pressed(SCE_CTRL_DOWN)) {
            g_ui.top = 0; audio_play_click();
        } else if (input_pressed(SCE_CTRL_UP)) {
            open_store_cm();
        } else if (input_accept_pressed()) {
            if (g_ui.top == 1) open_store_cm();
            else if (g_ui.top == 2) ui_launch_default_app("store");
            else if (g_ui.top == 3) ui_launch_default_app("files");
            else if (g_ui.top == 4) ui_open_search();
            else if (g_ui.top == 5) { g_app.show_menu = 2; audio_play_click(); }
        }
        return;
    }

    /* Touch handling (L24552-24870) */
    const InputState *in = input_get();
    if (in->touch_just_pressed) {
        g_ui.touch_down = true;
        g_ui.touch_sx = (float)in->touch_x;
        g_ui.touch_sy = (float)in->touch_y;
        g_ui.touch_lx = (float)in->touch_x;
        g_ui.touch_ly = (float)in->touch_y;
        g_ui.touch_vx = 0.0f;
        g_ui.touch_moved = false;
        g_ui.touch_mode = 0;
        g_ui.fling.active = false;
    } else if (in->touch_down && g_ui.touch_down) {
        float px = (float)in->touch_x, py = (float)in->touch_y;
        float sample_dx = px - g_ui.touch_lx;
        g_ui.touch_lx = px;
        g_ui.touch_ly = py;
        g_ui.touch_vx = g_ui.touch_vx * 0.45f + sample_dx * 0.55f;
        float dx = px - g_ui.touch_sx;
        float dy = py - g_ui.touch_sy;
        if (fabsf(dx) > 40.0f || fabsf(dy) > 40.0f) g_ui.touch_moved = true;

        if (g_ui.touch_mode == 0 && g_ui.touch_moved) {
            g_ui.touch_mode = (fabsf(dy) > fabsf(dx)) ? 2 : 1;
        }
        if (g_ui.touch_mode == 2) {
            if (dy < -80.0f && g_ui.focus == 0 && g_ui.lib) {
                /* Swipe up on the Game Library tile: open the grid, not the recents. */
                psish_open_grid_from_lib();
                g_ui.touch_mode = 99;
            } else if (dy < -80.0f && g_ui.focus == 0 && recent_n > 0) {
                g_ui.focus = 1; audio_play_click(); g_ui.touch_mode = 99;
            } else if (dy > 80.0f && g_ui.focus == 1) {
                g_ui.focus = 0; audio_play_click(); g_ui.touch_mode = 99;
            }
        } else if (g_ui.touch_mode == 1 && g_ui.focus == 0 && total > 0) {
            if (dx > 110.0f || px - g_ui.touch_sx > 110.0f) {
                /* Wait: step every 110px */
            }
            if (sample_dx > 38.0f || sample_dx < -38.0f) {
                /* Incremental step handled below cleanly */
            }
            float step_dx = px - g_ui.touch_sx;
            if (fabsf(step_dx) >= 110.0f) {
                int dir = (step_dx > 0.0f) ? -1 : 1;
                g_ui.touch_sx = px;
                int np = g_app.selected_index + dir;
                if (np < 0) np = total - 1;
                if (np >= total) np = 0;
                g_app.selected_index = np;
                audio_play_click();
            }
        }
    } else if (in->touch_just_released && g_ui.touch_down) {
        ui_fling_release(VIEW_PSISH, g_ui.focus);
        g_ui.touch_down = false;
        if (!g_ui.touch_moved) {
            float tx = g_ui.touch_sx, ty = g_ui.touch_sy;
            /* A cover in the Game Library peek: open the grid with it highlighted */
            int pk = (g_ui.lib && g_ui.lib_t > 0.01f) ? ui_ps5_peek_hit(tx, ty) : -1;
            if (pk >= 0 && pk < total) {
                float lt = g_ui.lib_t;
                psish_open_grid_from_lib();
                g_ui.lib_t = lt;
                ui_ps5_peek_handoff(pk);
                g_ui.lib_t = 0.0f;
                g_app.selected_index = pk;
                g_ui.grid_p = pk + 1;
                return;
            }
            /* Top bar icons & category arrows */
            if (hit_rect(&s_cat_prev_hit, tx, ty)) { ui_step_category(-1); return; }
            if (hit_rect(&s_cat_next_hit, tx, ty)) { ui_step_category(1); return; }
            if (hit_rect(&g_ui.top_cat_hit, tx, ty)) { open_store_cm(); return; }
            if (hit_rect(&g_ui.top_store_hit, tx, ty)) { ui_launch_default_app("store"); return; }
            if (hit_rect(&g_ui.top_files_hit, tx, ty)) { ui_launch_default_app("files"); return; }
            if (hit_rect(&g_ui.top_search_hit, tx, ty)) { ui_open_search(); return; }
            if (hit_rect(&g_ui.top_gear_hit, tx, ty)) { g_app.show_menu = 2; audio_play_click(); return; }

            if (hit_rect(&g_ui.layout_btn_hit, tx, ty)) { ui_grid_toggle_layout(true); return; }
            if (hit_rect(&g_ui.pill_hits[3], tx, ty)) { ui_step_category(1); return; }
            if (hit_rect(&g_ui.pill_hits[4], tx, ty)) { ui_step_category(-1); return; }
            if (hit_rect(&g_ui.pill_hits[5], tx, ty)) { open_store_cm(); return; }
            if (hit_rect(&g_ui.pill_hits[1], tx, ty)) {
                if (g_ui.focus == 1) launch_or_details_recent(g_ui.rsel, false);
                else if (total > 0) {
                    ui_ps5_track_new_game_view(&def->items[g_app.selected_index], true);
                    audio_play_ps_click();
                    launcher_launch_game(&def->items[g_app.selected_index]);
                }
                return;
            }
            if (hit_rect(&g_ui.pill_hits[2], tx, ty)) {
                if (g_ui.focus == 1) launch_or_details_recent(g_ui.rsel, true);
                else if (total > 0) {
                    ui_ps5_track_new_game_view(&def->items[g_app.selected_index], true);
                    audio_play_click();
                    g_app.show_menu = 1;
                }
                return;
            }
            for (int i = 0; i < g_ui.recent_hit_count; i++) {
                if (hit_rect(&g_ui.recent_hits[i], tx, ty)) {
                    int idx = g_ui.recent_hits[i].val;
                    if (g_ui.focus == 1 && g_ui.rsel == idx) launch_or_details_recent(idx, false);
                    else { g_ui.focus = 1; g_ui.rsel = idx; audio_play_click(); }
                    return;
                }
            }
            for (int i = 0; i < g_ui.tile_hit_count; i++) {
                if (hit_rect(&g_ui.tile_hits[i], tx, ty)) {
                    int l = g_ui.tile_hits[i].val;
                    g_ui.focus = 0;
                    if (l == seq_total) {
                        if (g_ui.lib) {
                            g_ui.gt_peek = (g_ui.lib_t > 0.95f);
                            ui_ps5_peek_handoff(-1);
                            g_ui.grid_mode = true;
                            g_ui.gt = 0.0f; g_ui.gt_dir = 1; g_ui.lib = false; g_ui.lib_ret = true; g_ui.lib_t = 0.0f;
                            g_app.selected_index = 0;
                            g_ui.grid_scroll = 0;
                            g_ui.grid_p = 1;
                            ui_bg_request_crossfade();
                            ui_grid_consume_nav_input();
                            audio_play_click();
                        } else {
                            g_ui.lib = true;
                            audio_play_click();
                        }
                    } else if (!g_ui.lib && l == g_app.selected_index + 1) {
                        ui_ps5_track_new_game_view(&def->items[g_app.selected_index], true);
                        audio_play_ps_click();
                        launcher_launch_game(&def->items[g_app.selected_index]);
                    } else {
                        g_ui.lib = false;
                        g_app.selected_index = l - 1;
                        audio_play_click();
                    }
                    return;
                }
            }
        }
    }

    /* Recent row navigation */
    if (g_ui.focus == 1) {
        if (input_pressed(SCE_CTRL_UP)) {
            g_ui.focus = 0; audio_play_click();
        } else if (input_repeated(SCE_CTRL_LEFT)) {
            if (g_ui.rsel > 1) {
                g_ui.rsel--;
                audio_play_click();
            }
        } else if (input_repeated(SCE_CTRL_RIGHT)) {
            if (g_ui.rsel < recent_n) {
                g_ui.rsel++;
                audio_play_click();
            }
        } else if (input_accept_pressed()) {
            launch_or_details_recent(g_ui.rsel, false);
        } else if (input_pressed(SCE_CTRL_TRIANGLE)) {
            launch_or_details_recent(g_ui.rsel, true);
        }
        return;
    }

    /* Carousel focus == 0 */
    if (input_pressed(SCE_CTRL_UP)) {
        g_ui.top = 1;
        audio_play_click();
        return;
    }

    if (g_ui.lib && (input_accept_pressed() || input_pressed(SCE_CTRL_DOWN))) {
        psish_open_grid_from_lib();
        return;
    }

    if (recent_n > 0 && input_pressed(SCE_CTRL_DOWN)) {
        g_ui.focus = 1;
        audio_play_click();
        return;
    }

    int rdir = 0;
    if (input_held(SCE_CTRL_LEFT)) rdir = -1;
    else if (input_held(SCE_CTRL_RIGHT)) rdir = 1;

    uint64_t now = sys_get_time_ms();
    bool step = false;
    if (rdir == 0) {
        s_row_hold_dir = 0;
    } else if (s_row_hold_dir != rdir) {
        s_row_hold_dir = rdir;
        s_row_hold_t0 = now;
        s_row_hold_next = now + 380;
        step = true;
    } else if (now >= s_row_hold_next) {
        uint64_t held = now - s_row_hold_t0;
        uint64_t iv = held < 1000 ? 140 : (held < 2000 ? 95 : (held < 3000 ? 62 : 40));
        s_row_hold_next = now + iv;
        step = true;
    }

    if (step && total > 0) {
        int cur = g_ui.lib ? seq_total : (g_app.selected_index + 1);
        int nxt = cur + rdir;
        if (nxt < 1) nxt = 1;
        if (nxt > seq_total) nxt = seq_total;
        if (nxt != cur) {
            g_ui.bg_dir = rdir;
            if (nxt == seq_total) {
                g_ui.lib = true;
                g_app.selected_index = total - 1;
            } else {
                g_ui.lib = false;
                g_app.selected_index = nxt - 1;
            }
            audio_play_click();
        }
        return;
    }

    if (input_pressed(SCE_CTRL_TRIANGLE) && !g_ui.lib && total > 0) {
        ui_ps5_track_new_game_view(&def->items[g_app.selected_index], true);
        audio_play_click();
        g_app.show_menu = 1;
        return;
    }
    if (input_accept_pressed() && !g_ui.lib && total > 0) {
        ui_ps5_track_new_game_view(&def->items[g_app.selected_index], true);
        audio_play_ps_click();
        launcher_launch_game(&def->items[g_app.selected_index]);
        return;
    }
}

/* Build the boot cutout mask before the animation starts, so its first frame does not hitch. */
void view_psish_boot_prebuild(void) {
    if (!s_psmask) ps_mask_build();
}
