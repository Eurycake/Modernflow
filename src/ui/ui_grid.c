#include "ui/menus_game.h"
#include "ui/nsw_groups.h"
#include "ui/ui_grid.h"
#include "ui/ui_common.h"
#include "core/config.h"
#include "core/systems.h"
#include "core/cache.h"
#include "core/lang.h"
#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/async_tex.h"
#include "scanner/launcher.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define XG_SB_W   222
#define XG_GX0    240
#define XG_GX1    906
#define XG_GY0    124
#define XG_GAP    6
#define XG_TILE_W 106
#define XG_TILE_H 106

typedef struct {
    int kind; /* 0=search, 1=cat, 2=store, 3=files, 4=settings, 5=psvita */
    int cat;
    char label[128];
    int count;
    int y1, y2;
} XgSideItem;

static XgSideItem s_xg_side_items[16];
static int s_xg_side_count = 0;
static UiHitRect s_xg_side_hits[16];

static uint64_t s_hold_t0 = 0;
static uint64_t s_hold_next = 0;
static int s_hold_dir = 0;
static bool s_wait_dir_release = false;

void ui_grid_consume_nav_input(void) {
    s_wait_dir_release = true;
    s_hold_dir = 0;
}

/* Cached DECKish pill smooth x/w */
static float s_dk_pill_x = -1.0f;
static float s_dk_pill_w = 0.0f;
static float s_grid_hl_x = -1.0f;
static float s_grid_hl_y = -1.0f;
static int   s_grid_hl_st = -1;

static void grid_glide_outline(float tx, float ty, float tw, float th, float *ox, float *oy, float *ow, float *oh) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st != s_grid_hl_st || s_grid_hl_x < 0.0f) {
        s_grid_hl_x = tx;
        s_grid_hl_y = ty;
        s_grid_hl_st = st;
    } else {
        float dummy_w = tw, dummy_h = th;
        ui_glide_rect(&s_grid_hl_x, &s_grid_hl_y, &dummy_w, &dummy_h, tx, ty, tw, th);
    }
    float sc = ui_press_scale(true);
    *ow = tw * sc;
    *oh = th * sc;
    *ox = floorf(s_grid_hl_x + (tw - *ow) * 0.5f + 0.5f);
    *oy = floorf(s_grid_hl_y + (th - *oh) * 0.5f + 0.5f);
}
static bool s_from_peek, s_peek_tap; /* peek -> grid handoff */
static float s_ps5_sf = 0.0f;
static int   s_ps5_sf_cat = -999;

/* Cached storage info for Xbox grid ring */
static uint32_t s_st_frame = 0;
static bool     s_st_valid = false;
static int      s_st_pct = 0;
static char     s_st_free_txt[64] = "";

static int cmp_grid_tab(const void *a, const void *b) {
    const UiGridTab *ta = (const UiGridTab *)a;
    const UiGridTab *tb = (const UiGridTab *)b;
    return ta->showcat - tb->showcat;
}

static int get_tabs_impl(UiGridTab *out, int max_tabs, bool always_show_grid_cats, bool include_recent) {
    if (!out || max_tabs <= 0) return 0;
    int n = 0;
    UiGridTab hb_tab;
    bool has_hb = false;

    for (int sc = 0; sc <= 49 && n < max_tabs; sc++) {
        if (sc == 49 && !include_recent) continue;
        bool vis = ((sc == 2 || sc == 47) && always_show_grid_cats) ? true : config_is_category_visible(sc);
        if (!vis) continue;
        GameList *raw = cache_get_raw_category_list(sc);
        int cnt = raw ? raw->count : 0;
        if (sc != 0 && !((sc == 2 || sc == 47) && always_show_grid_cats) && cnt == 0) continue;
        UiGridTab t;
        t.showcat = sc;
        snprintf(t.label, sizeof(t.label), "%s", cat_get_label(sc));
        t.count = (sc == 0) ? g_app.all_games.count : cnt;
        if (sc == 2) {
            hb_tab = t;
            has_hb = true;
        } else {
            out[n++] = t;
        }
    }
    for (int c = 0; c < g_app.collection_count && n < max_tabs; c++) {
        if (!config_is_collection_visible(c)) continue;
        int sc = 51 + c;
        GameList *raw = cache_get_raw_category_list(sc);
        int cnt = raw ? raw->count : 0;
        if (cnt == 0) continue;
        UiGridTab t;
        t.showcat = sc;
        snprintf(t.label, sizeof(t.label), "%s", g_app.collections[c].display_name);
        t.count = cnt;
        out[n++] = t;
    }

    qsort(out, (size_t)n, sizeof(UiGridTab), cmp_grid_tab);

    /* Place Homebrews (2) right after All (0) matching index.lua L17612-17626 */
    if (!has_hb && (always_show_grid_cats || config_is_category_visible(2))) {
        GameList *hb = cache_get_raw_category_list(2);
        hb_tab.showcat = 2;
        snprintf(hb_tab.label, sizeof(hb_tab.label), "%s", cat_get_label(2));
        hb_tab.count = hb ? hb->count : 0;
        has_hb = (always_show_grid_cats || hb_tab.count > 0 || g_app.cfg.showHomebrews);
    }
    if (has_hb && n < max_tabs) {
        int at = 0;
        for (int i = 0; i < n; i++) {
            if (out[i].showcat == 0) { at = i + 1; break; }
        }
        memmove(&out[at + 1], &out[at], (size_t)(n - at) * sizeof(UiGridTab));
        out[at] = hb_tab;
        n++;
    }
    return n;
}

int ui_grid_get_tabs(UiGridTab *out, int max_tabs) {
    /* Homebrews (2) and System Apps (47) are always visible in ALL grid views; exclude Recently Played */
    return get_tabs_impl(out, max_tabs, true, false);
}

int ui_carousel_get_tabs(UiGridTab *out, int max_tabs) {
    /* Main carousels respect Categories visibility settings and omit redundant Recently Played */
    return get_tabs_impl(out, max_tabs, false, false);
}

UiGridLayout ui_grid_layout(int total) {
    UiGridLayout L;
    memset(&L, 0, sizeof(L));
    int vs = g_app.cfg.ps5ViewStyle;
    L.total = total;
    L.view = vs;

    int tw = 150, th = 150;
    int x0 = 84, x1 = 882, y0 = 97, y1 = 455, gap = 6, rv = 3;

    if (vs == VIEW_PSISH) {
        tw = 150; th = 150;
        x0 = 84; x1 = 882; y0 = 136; y1 = 544; gap = 12; rv = 3;
        L.sb_bot = 530;
    } else if ((vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) {
        tw = 136;
        th = (g_app.cfg.viewCoverShape[vs] == 2) ? 136 : 186;
        x0 = 36; x1 = 924; y0 = 62; y1 = 508; gap = 14; rv = 2;
        L.sb_bot = 498;
    } else if (vs == VIEW_DECKISH) {
        tw = 134;
        th = (g_app.cfg.viewCoverShape[vs] == 2) ? 134 : 172;
        x0 = 48; x1 = 912; y0 = 92; y1 = 502; gap = 12; rv = 2;
        L.sb_bot = 488;
    } else if (vs == VIEW_XISH) {
        tw = XG_TILE_W; th = XG_TILE_H;
        x0 = XG_GX0; x1 = XG_GX1; y0 = XG_GY0; y1 = 544; gap = XG_GAP; rv = 3;
        L.sb_bot = 524;
    } else {
        tw = 131; th = 131;
        x0 = 68; x1 = 892; y0 = 75; y1 = 478; gap = 7; rv = 3;
        L.sb_bot = 478;
    }
    (void)y1;

    int W = x1 - x0;
    int n = total < 1 ? 1 : total;
    int cols = (vs == VIEW_PSISH || vs == VIEW_CARTRIDGE) ? 5 : ((W + gap) / (tw + gap));
    if (cols < 1) cols = 1;
    int rows = (n + cols - 1) / cols;

    L.tw = tw; L.th = th;
    L.cols = cols; L.rows = rows; L.gap = gap;
    L.rows_vis = rv;
    L.scrolls = (rows > 2);
    L.gw = cols * tw + (cols - 1) * gap;
    L.gh = rv * th + (rv - 1) * gap;
    L.gx = x0;
    L.gy = y0;
    L.rounded = (vs != VIEW_PSISH && vs != VIEW_DECKISH && vs != VIEW_FLIXISH && vs != VIEW_CARTRIDGE && vs != VIEW_XISH && vs != VIEW_NSWISH && (cols * rv <= 30));
    L.sel_rows = (vs == VIEW_PSISH || vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) ? (rv < 2 ? rv : 2) : rv;
    return L;
}

static int fx_grid_build_top_tabs(UiGridTab *out, int max_tabs);

static int grid_get_tabs_for_style(int vs, UiGridTab *out, int max_tabs) {
    if (vs == VIEW_FLIXISH) return fx_grid_build_top_tabs(out, max_tabs);
    return ui_grid_get_tabs(out, max_tabs);
}

void ui_grid_goto_category(int showcat) {
    ui_select_category(showcat);
    UiGridTab tabs[64];
    int n = grid_get_tabs_for_style(g_app.cfg.ps5ViewStyle, tabs, 64);
    for (int i = 0; i < n; i++) {
        if (tabs[i].showcat == g_app.current_category) { g_ui.gtab_i = i; break; }
    }
}

static int fx_grid_build_top_tabs(UiGridTab *out, int max_tabs) {
    if (!out || max_tabs <= 0) return 0;
    int nt_top = 0;
    int start_sc = g_app.cfg.startCategory;
    if (start_sc < 0) start_sc = 0;
    out[nt_top].showcat = start_sc;
    if (start_sc == 0) snprintf(out[nt_top].label, sizeof(out[nt_top].label), "All");
    else if (start_sc >= 51 && (start_sc - 51) < g_app.collection_count)
        snprintf(out[nt_top].label, sizeof(out[nt_top].label), "%s", g_app.collections[start_sc - 51].display_name);
    else {
        const char *sl = cat_get_label(start_sc);
        snprintf(out[nt_top].label, sizeof(out[nt_top].label), "%s", (sl && sl[0]) ? sl : "All");
    }
    GameList *sraw = cache_get_raw_category_list(start_sc);
    out[nt_top].count = sraw ? sraw->count : 0;
    nt_top++;
    const int fixed_ids[2] = { 2, 48 };
    const char *fixed_lbls[2] = { "Homebrews", "Favorites" };
    for (int i = 0; i < 2 && nt_top < max_tabs; i++) {
        if (fixed_ids[i] == start_sc) continue;
        out[nt_top].showcat = fixed_ids[i];
        snprintf(out[nt_top].label, sizeof(out[nt_top].label), "%s", fixed_lbls[i]);
        GameList *raw = cache_get_raw_category_list(fixed_ids[i]);
        out[nt_top].count = raw ? raw->count : 0;
        nt_top++;
    }
    UiGridTab rest[32];
    int nr = ui_grid_get_tabs(rest, 32);
    for (int i = 0; i < nr && nt_top < max_tabs; i++) {
        int sc = rest[i].showcat;
        if (sc == start_sc || sc == 49 || sc == 2 || sc == 48) continue;
        out[nt_top++] = rest[i];
    }
    return nt_top;
}

bool ui_grid_change_category(int dir) {
    if (!g_ui.grid_mode) return false;
    UiGridTab tabs[64];
    int n = grid_get_tabs_for_style(g_app.cfg.ps5ViewStyle, tabs, 64);
    if (n <= 1) return false;
    int cur = 0;
    for (int i = 0; i < n; i++) {
        if (tabs[i].showcat == g_app.current_category) { cur = i; break; }
    }
    int nxt = (cur + dir) % n;
    if (nxt < 0) nxt += n;
    audio_play_deck_tab();
    ui_grid_goto_category(tabs[nxt].showcat);
    return true;
}

void ui_grid_toggle_layout(bool direct) {
    int vs = g_app.cfg.ps5ViewStyle;
    if (vs == VIEW_PSISH && !g_ui.grid_mode && g_app.active_view_list.count < 1) return;

    if (vs == VIEW_XISH && g_ui.grid_mode && !direct && !g_ui.xg_side_focus) {
        g_ui.xg_side_focus = true;
        audio_play_click();
        return;
    }

    if (vs == VIEW_PSISH) {
        if (g_ui.grid_mode) {
            g_ui.grid_lib_focus = false;
            if (g_ui.lib_ret) { /* closing into the peek: land on the same covers */
                g_app.selected_index = 0;
                g_ui.grid_scroll = 0;
            }
            s_from_peek = false;
            s_peek_tap = false;
            g_ui.gt_dir = -1;
            ui_bg_request_crossfade();
            audio_play_click();
            return;
        }
        bool was_lib = g_ui.lib;
        g_ui.gt_peek = (was_lib && g_ui.lib_t > 0.95f);
        if (was_lib) ui_ps5_peek_handoff(-1);
        else s_from_peek = s_peek_tap = false;
        g_ui.grid_mode = true;
        g_ui.focus = 0;
        g_ui.top = 0;
        g_ui.gt = 0.0f;
        g_ui.gt_dir = 1;
        g_ui.lib = false;
        g_ui.lib_ret = was_lib;
        g_ui.lib_t = 0.0f;
        g_ui.settle = 0;
        g_ui.grid_lib_focus = false;
        if (was_lib) {
            g_app.selected_index = 0;
            g_ui.grid_scroll = 0;
            g_ui.grid_p = 1;
        } else {
            int cnt = g_app.active_view_list.count;
            if (g_app.selected_index < 0) g_app.selected_index = 0;
            if (cnt > 0 && g_app.selected_index >= cnt) g_app.selected_index = cnt - 1;
            UiGridLayout GL = ui_grid_layout(cnt);
            int sel_row = (GL.cols > 0) ? (g_app.selected_index / GL.cols) : 0;
            int max_row = GL.rows - GL.sel_rows;
            if (max_row < 0) max_row = 0;
            g_ui.grid_scroll = (sel_row >= GL.sel_rows) ? (sel_row - GL.sel_rows + 1) : 0;
            if (g_ui.grid_scroll > max_row) g_ui.grid_scroll = max_row;
            g_ui.grid_p = g_app.selected_index + 1;
        }
        ui_bg_request_crossfade();
        ui_grid_consume_nav_input();
        audio_play_click();
        return;
    }

    g_ui.grid_mode = !g_ui.grid_mode;
    g_ui.top = 0;
    g_ui.gt = 1.0f;
    g_ui.gt_dir = 0;
    g_ui.gtab = (vs == VIEW_DECKISH && g_ui.grid_mode);
    if (g_ui.grid_mode) {
        g_ui.focus = 0;
        ui_grid_consume_nav_input();
    } else {
        if ((g_app.current_category == 2 || g_app.current_category == 47) &&
            !config_is_category_visible(g_app.current_category)) {
            ui_select_category(0);
        }
        /* Force Main View carousel to snap cleanly to g_app.selected_index with zero hoff drift */
        g_ui.scroll_cat = -999;
    }

    if (vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) {
        g_ui.steam_focus = 0;
        g_ui.steam_hoff = 0.0f;
        g_ui.steam_ha = 0.0f;
        g_ui.dk_tab_fade = 0.0f;
        if ((vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE) && g_ui.grid_mode) {
            int cnt = g_app.active_view_list.count;
            if (cnt > 0) {
                if (g_app.selected_index < 0) g_app.selected_index = 0;
                if (g_app.selected_index >= cnt) g_app.selected_index = cnt - 1;
                UiGridLayout GL = ui_grid_layout(cnt);
                int sel_row = (GL.cols > 0) ? (g_app.selected_index / GL.cols) : 0;
                int max_row = GL.rows - GL.sel_rows;
                if (max_row < 0) max_row = 0;
                int gr = (sel_row >= GL.sel_rows) ? (sel_row - GL.sel_rows + 1) : 0;
                if (gr > max_row) gr = max_row;
                g_ui.grid_scroll = gr;
                g_ui.dk_scroll_pos = (float)gr * 204.0f;
            } else {
                g_ui.grid_scroll = 0;
                g_ui.dk_scroll_pos = 0.0f;
            }
        } else {
            g_ui.dk_scroll_pos = 0.0f;
        }
        s_dk_pill_x = -1.0f;
    } else if (vs == VIEW_XISH) {
        g_ui.xbox_focus = 0;
        g_ui.xbox_hoff = 0.0f;
        g_ui.xbox_ha = 0.0f;
        g_ui.xg_strip_focus = false;
        g_ui.xg_side_focus = g_ui.grid_mode;
    } else if (vs == VIEW_NSWISH) {
        g_ui.nsw_focus = 0;
        g_ui.nsw_hoff = 0.0f;
        g_ui.nsw_ha = 0.0f;
    }
    g_ui.settle = 0;
    g_ui.grid_scroll = 0;
    audio_play_click();
}

/* Peek and grid are one set of covers: state handed from the peek to the grid. */
static float s_ho_y = 120.0f, s_ho_m, s_ho_a = 1.0f; /* start offset, start velocity, start alpha */
static UiHitRect s_peek_hits[16];
static int s_peek_n;

/* Call before lib_t is reset. sel >= 0: cover tapped in the peek. */
void ui_ps5_peek_handoff(int sel) {
    float t = g_ui.lib_t, te = t * t * (3.0f - 2.0f * t);
    s_from_peek = true;
    s_peek_tap = sel >= 0;
    s_ho_y = 120.0f + (1.0f - te) * 80.0f;
    s_ho_m = t < 1.0f ? -80.0f * 6.0f * t * (1.0f - t) * 0.055f / 0.052f : 0.0f;
    s_ho_a = te;
    s_ps5_sf_cat = -999; /* no leftover scroll easing */
}

int ui_ps5_peek_hit(float px, float py) {
    for (int i = 0; i < s_peek_n; i++) {
        const UiHitRect *r = &s_peek_hits[i];
        if (px >= r->x0 && px <= r->x1 && py >= r->y0 && py <= r->y1) return r->val;
    }
    return -1;
}

/* ---------- PS5 Library Tile & Peek (L18775-18846) ---------- */

void ui_draw_ps5_lib_tile(float x, float y, float w, float h, int cr, float alpha) {
    unsigned int col = ui_fade_color(gfx_rgba(255, 255, 255, 255), alpha);
    if (g_ui_assets.ps5_lib_icon) {
        gfx_draw_image_scaled(g_ui_assets.ps5_lib_icon, x, y, w, h, col);
        return;
    }
    unsigned int bg = ui_fade_color(gfx_rgba(0, 0, 0, 110), alpha);
    if (cr > 0) ui_ps5_round_rect(x, y, x + w, y + h, cr, bg);
    else gfx_fill_rect(x, y, w, h, bg);
    if (g_ui_assets.lib_glyph) {
        float gw = floorf(w * 0.46f);
        float lw = (float)vita2d_texture_get_width(g_ui_assets.lib_glyph);
        float lh = (float)vita2d_texture_get_height(g_ui_assets.lib_glyph);
        if (lw > 0.0f && lh > 0.0f) {
            float gh = floorf(gw * lh / lw);
            gfx_draw_image_scaled(g_ui_assets.lib_glyph, x + floorf((w - gw) * 0.5f), y + floorf((h - gh) * 0.5f), gw, gh, col);
        }
    }
}

static void draw_ps5_grid_glass_tile(float x, float y, float w, float h, float alpha) {
    if (w <= 2.0f || h <= 2.0f || alpha <= 0.01f) return;
    ui_ps5_round_rect(x, y, x + w, y + h, 6, ui_fade_color(gfx_rgba(14, 18, 28, 62), alpha));
    ui_ps5_round_rect(x, y, x + w, y + h, 6, ui_fade_color(gfx_rgba(255, 255, 255, 34), alpha));
    gfx_draw_gradient_v(x + 3.0f, y + 1.0f, w - 6.0f, h * 0.40f,
                        ui_fade_color(gfx_rgba(255, 255, 255, 36), alpha),
                        gfx_rgba(255, 255, 255, 0));
    ui_mf_outline(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 5,
                  ui_fade_color(gfx_rgba(255, 255, 255, 92), alpha), 1, 0);
}

void ui_draw_ps5_lib_peek(const GameList *def, float t) {
    if (!def || def->count <= 0) return;
    float te = t * t * (3.0f - 2.0f * t);
    UiGridLayout GL = ui_grid_layout(def->count);
    float slide_y = floorf((1.0f - te) * 80.0f + 0.5f);
    float gy = 256.0f + slide_y;
    unsigned int tint = ui_fade_color(gfx_rgba(255, 255, 255, 255), te);
    s_peek_n = 0;

    for (int rr = 0; rr < 2; rr++) {
        for (int cc = 0; cc < GL.cols; cc++) {
            int idx = rr * GL.cols + cc;
            if (idx >= def->count) break;
            const GameEntry *g = &def->items[idx];
            float x = (float)(GL.gx + cc * (GL.tw + GL.gap));
            float y = gy + (float)(rr * (GL.th + GL.gap));
            if (te > 0.01f && y < SCREEN_H) {
                const char *cp = ui_game_cover_path(g, (GL.tw == GL.th) ? 2 : 1);
                vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
                if (cov) {
                    ui_draw_cover_rounded(cov, x, y, (float)GL.tw, (float)GL.th, 1, 6, false, tint);
                } else {
                    draw_ps5_grid_glass_tile(x, y, (float)GL.tw, (float)GL.th, te);
                }
                ui_draw_new_badge(x, y, (float)GL.tw, (float)GL.th, g, te);
                if (s_peek_n < 16)
                    s_peek_hits[s_peek_n++] = (UiHitRect){(int)x, (int)y, (int)(x + GL.tw), (int)(y + GL.th), idx};
            }
        }
    }
}

/* ---------- Sliced L/R Pill (L19965-20023) ---------- */

void ui_draw_dk_sliced_lr(float x, float y, float w, float h) {
    unsigned int col = gfx_rgba(240, 240, 240, 255);
    unsigned int ink = gfx_rgba(16, 16, 20, 255);
    int r = (int)(h * 0.5f);
    if (r < 1) r = 1;
    int ih = (int)h;
    int iw = (int)w;

    for (int row = 0; row < ih; row++) {
        int ins = 0;
        if (row < r) {
            float dyc = (float)r - (float)row - 0.5f;
            float half = sqrtf(fmaxf(0.0f, (float)(r * r) - dyc * dyc));
            ins = (int)floorf((float)r - half + 0.5f);
        } else if (row >= ih - r) {
            int brow = ih - 1 - row;
            float dyc = (float)r - (float)brow - 0.5f;
            float half = sqrtf(fmaxf(0.0f, (float)(r * r) - dyc * dyc));
            ins = (int)floorf((float)r - half + 0.5f);
        }
        float x1 = x + (float)ins;
        float x2 = x + (float)(iw - ins);
        float t = (float)row / (float)(ih > 1 ? ih - 1 : 1);
        float sx = floorf(w * 0.5f + (0.5f - t) * 5.0f);
        float a = x + sx - 1.0f;
        float b = x + sx + 1.0f;
        if (b <= x1 || a >= x2) {
            gfx_fill_rect(x1, y + (float)row, x2 - x1, 1.0f, col);
        } else {
            if (a > x1) gfx_fill_rect(x1, y + (float)row, a - x1, 1.0f, col);
            if (b < x2) gfx_fill_rect(b, y + (float)row, x2 - b, 1.0f, col);
        }
    }

    float ty = y + floorf(h * 0.5f - 8.4f + 0.5f) - 2.0f;
    float cx_l = floorf(w * 0.25f + 0.5f);
    float cx_r = floorf(w * 0.75f + 0.5f);
    int twl = gfx_text_width("L", 15) + 1;
    int twr = gfx_text_width("R", 15) + 1;
    gfx_draw_text(x + cx_l - (float)(twl / 2), ty, 15, ink, "L");
    gfx_draw_text(x + cx_l - (float)(twl / 2) + 1, ty, 15, ink, "L");
    gfx_draw_text(x + cx_r - (float)(twr / 2), ty, 15, ink, "R");
    gfx_draw_text(x + cx_r - (float)(twr / 2) + 1, ty, 15, ink, "R");
}

/* ---------- PSish Grid Mode (L17664-18175) ---------- */

static void draw_ps5_category_tabs(void) {
    UiGridTab tabs[64];
    int n = ui_grid_get_tabs(tabs, 64);
    if (n == 0) return;

    float bar_y = 80.0f;
    float HA = g_ui.hdr_a;
    unsigned int c_tabdim = gfx_rgba(190, 195, 210, 110);
    unsigned int c_allc   = gfx_rgba(190, 195, 210, 170);
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    float gap = 12.0f;
    float x0 = 84.0f, max_x = 882.0f;

    int sel = 0;
    for (int i = 0; i < n; i++) {
        if (tabs[i].showcat == g_app.current_category) { sel = i; break; }
    }
    int fsel = sel;
    if (g_ui.gtab) {
        if (g_ui.gtab_i < 0) g_ui.gtab_i = 0;
        if (g_ui.gtab_i >= n) g_ui.gtab_i = n - 1;
        fsel = g_ui.gtab_i;
    }

    int widths[64];
    for (int i = 0; i < n; i++) {
        bool is_hl = (tabs[i].showcat == g_app.current_category) || (g_ui.gtab && i == fsel);
        int lw = gfx_text_width(tabs[i].label, 20);
        if (is_hl) {
            char cbuf[16];
            snprintf(cbuf, sizeof(cbuf), " %d", tabs[i].count);
            widths[i] = lw + gfx_text_width(cbuf, 20) + 16;
        } else {
            widths[i] = lw + 16;
        }
    }

    if (g_ui.tab_scroll < 0) g_ui.tab_scroll = 0;
    if (g_ui.tab_scroll >= n) g_ui.tab_scroll = n - 1;
    if (fsel < g_ui.tab_scroll) g_ui.tab_scroll = fsel;
    while (g_ui.tab_scroll < n) {
        float xx = x0;
        int last = g_ui.tab_scroll - 1;
        for (int i = g_ui.tab_scroll; i < n; i++) {
            if (xx + widths[i] > max_x) break;
            xx += widths[i] + gap;
            last = i;
        }
        if (last >= fsel || g_ui.tab_scroll >= fsel) break;
        g_ui.tab_scroll++;
    }

    const char *gl_text = lang_get(LK_Game_Library);
    int gl_w = gfx_text_width(gl_text, 20);
    int hl_w = (76 + gl_w + 14) - 32;
    if (hl_w < 188) hl_w = 188;
    if (g_ui.gt >= 1.0f && g_ui.gt_dir == 0) {
        if (g_ui.grid_lib_focus) {
            ui_mf_outline(32, 30, (float)hl_w, 44, 8, ui_fade_color(white, HA), 2, 2);
        }
        ui_draw_ps5_lib_tile(40, 38, 28, 28, 6, HA);
        gfx_draw_text(76, 36, 20, ui_fade_color(white, HA), gl_text);
    }

    g_ui.tab_hit_count = 0;
    float xx = x0;
    for (int i = g_ui.tab_scroll; i < n; i++) {
        int w = widths[i];
        if (xx + w > max_x) break;
        bool active = (tabs[i].showcat == g_app.current_category);
        bool focused = (g_ui.gtab && i == fsel);
        int tw_label = gfx_text_width(tabs[i].label, 20);
        char cbuf[16];
        snprintf(cbuf, sizeof(cbuf), "%d", tabs[i].count);

        if (focused) {
            ui_mf_outline(xx, bar_y - 1, (float)w, 28, 4, ui_fade_color(white, HA), 2, 3);
            gfx_draw_text(xx + 8, bar_y, 20, ui_fade_color(white, HA), tabs[i].label);
            gfx_draw_text(xx + 8 + tw_label + 6, bar_y, 20, ui_fade_color(c_allc, HA), cbuf);
        } else if (active) {
            gfx_draw_text(xx + 8, bar_y, 20, ui_fade_color(white, HA), tabs[i].label);
            gfx_draw_text(xx + 8 + tw_label + 6, bar_y, 20, ui_fade_color(c_allc, HA), cbuf);
        } else {
            gfx_draw_text(xx + 8, bar_y, 20, ui_fade_color(c_tabdim, HA), tabs[i].label);
        }
        if (g_ui.tab_hit_count < 64) {
            g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){(int)xx, (int)bar_y, (int)(xx + w), (int)(bar_y + 26), tabs[i].showcat};
        }
        xx += w + gap;
    }
}

static void draw_ps5_grid(const GameList *def) {
    int total = def ? def->count : 0;
    if (total > 0) {
        if (g_app.selected_index < 0) g_app.selected_index = 0;
        if (g_app.selected_index >= total) g_app.selected_index = total - 1;
    }
    int p = g_app.selected_index + 1;

    float gt = g_ui.gt;
    float gdy = 0.0f;
    if (total >= 1) {
        float ge = gt * gt * (3.0f - 2.0f * gt);
        float gspan = (!g_ui.gt_peek && g_ui.gt_dir != -1) ? 400.0f : 120.0f;
        gdy = floorf((1.0f - ge) * gspan + 0.5f);
        if (s_from_peek && g_ui.gt_dir != -1) {
            float u = gt, u2 = u * u, u3 = u2 * u; /* Hermite: keeps the peek's velocity */
            gdy = floorf((2.0f * u3 - 3.0f * u2 + 1.0f) * s_ho_y + (u3 - 2.0f * u2 + u) * s_ho_m + 0.5f);
        }
        g_ui.hdr_a = fmaxf(0.0f, fminf(1.0f, (ge - 0.5f) / 0.5f));
    } else {
        g_ui.hdr_a = 1.0f;
    }

    bool is_trans = (gt < 1.0f && gt > 0.0f) || (g_ui.gt_dir != 0);
    float ge_dim = gt * gt * (3.0f - 2.0f * gt);
    uint8_t cur_dim_a = (uint8_t)(175.0f + 20.0f * ge_dim + 0.5f);
    if (!is_trans) {
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, cur_dim_a));
    }

    draw_ps5_category_tabs();
    if (is_trans) {
        float ge = gt * gt * (3.0f - 2.0f * gt);
        if (g_ui.lib_ret) {
            float cur_x = floorf(176.0f + (40.0f - 176.0f) * ge + 0.5f);
            float cur_y = floorf(84.0f + (38.0f - 84.0f) * ge + 0.5f);
            float cur_w = floorf(156.0f + (28.0f - 156.0f) * ge + 0.5f);
            float cur_h = cur_w;
            int cur_cr = (int)floorf(12.0f + (6.0f - 12.0f) * ge + 0.5f);
            ui_draw_ps5_lib_tile(cur_x, cur_y, cur_w, cur_h, cur_cr, 1.0f);
        } else if (ge > 0.05f) {
            ui_draw_ps5_lib_tile(40.0f, 38.0f, 28.0f, 28.0f, 6, ge);
        }
        if (ge > 0.25f) {
            gfx_draw_text(76, 36, 20, ui_fade_color(gfx_rgba(255, 255, 255, 255), (ge - 0.25f) / 0.75f), lang_get(LK_Game_Library));
        }
    }

    if (total < 1) return;

    UiGridLayout GL = ui_grid_layout(total);
    int sel_row = (p - 1) / GL.cols;
    int max_row = GL.rows - GL.sel_rows;
    if (max_row < 0) max_row = 0;

    if (sel_row < g_ui.grid_scroll) g_ui.grid_scroll = sel_row;
    else if (sel_row >= g_ui.grid_scroll + GL.sel_rows) g_ui.grid_scroll = sel_row - GL.sel_rows + 1;
    if (g_ui.grid_scroll < 0) g_ui.grid_scroll = 0;
    if (g_ui.grid_scroll > max_row) g_ui.grid_scroll = max_row;

    if (s_ps5_sf_cat != g_app.current_category) {
        s_ps5_sf_cat = g_app.current_category;
        s_ps5_sf = (float)g_ui.grid_scroll;
    } else {
        float sd = (float)g_ui.grid_scroll - s_ps5_sf;
        if (fabsf(sd) < 0.02f || fabsf(sd) > 8.0f) s_ps5_sf = (float)g_ui.grid_scroll;
        else s_ps5_sf += sd * 0.30f;
    }

    int d_first = (int)floorf(s_ps5_sf) * GL.cols + 1;
    if (d_first < 1) d_first = 1;
    int d_last = ((int)ceilf(s_ps5_sf) + GL.rows_vis + 1) * GL.cols;
    if (d_last > total) d_last = total;

    float sel_x = 0.0f, sel_y = 0.0f;
    bool has_sel = false;
    float grid_fade = (is_trans && !g_ui.lib_ret) ? ge_dim : 1.0f;
    if (s_from_peek && g_ui.gt_dir == 1) grid_fade = s_ho_a + (1.0f - s_ho_a) * ge_dim;

    for (int i = d_first; i <= d_last; i++) {
        const GameEntry *g = &def->items[i - 1];
        int idx = i - 1;
        int col = idx % GL.cols;
        float row = (float)(idx / GL.cols) - s_ps5_sf;
        float x = (float)(GL.gx + col * (GL.tw + GL.gap));
        float y = floorf((float)GL.gy + row * (float)(GL.th + GL.gap) + 0.5f) + gdy;
        float a = fmaxf(0.0f, fminf(1.0f, (y - 88.0f) / 44.0f)) * grid_fade;

        if (y < SCREEN_H && a > 0.0f) {
            if (i == p) {
                sel_x = x; sel_y = y; has_sel = true;
            } else {
                const char *cp = ui_game_cover_path(g, (GL.tw == GL.th) ? 2 : 1);
                vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
                if (cov) {
                    ui_draw_cover_rounded(cov, x, y, (float)GL.tw, (float)GL.th, 1, 6, false,
                                          ui_fade_color(gfx_rgba(255, 255, 255, 255), a));
                } else if (a > 0.05f) {
                    draw_ps5_grid_glass_tile(x, y, (float)GL.tw, (float)GL.th, a);
                }
                ui_draw_new_badge(x, y, (float)GL.tw, (float)GL.th, g, a);
            }
            if (g_ui.grid_hit_count < 64) {
                g_ui.grid_hits[g_ui.grid_hit_count++] = (UiHitRect){(int)x, (int)y, (int)(x + GL.tw), (int)(y + GL.th), i - 1};
            }
        }
    }

    if (has_sel) {
        const GameEntry *g = &def->items[p - 1];
        float csc = ui_press_scale(!g_ui.grid_lib_focus);
        if (s_from_peek && is_trans && !s_peek_tap) csc = 1.0f + (csc - 1.0f) * ge_dim;
        float cw = (float)GL.tw * csc, ch = (float)GL.th * csc;
        float cx = sel_x + ((float)GL.tw - cw) * 0.5f, cy = sel_y + ((float)GL.th - ch) * 0.5f;
        const char *cp = ui_game_cover_path(g, (GL.tw == GL.th) ? 2 : 1);
                vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
        if (cov) {
            ui_draw_cover_rounded(cov, cx, cy, cw, ch, 1, 6, false,
                                  ui_fade_color(gfx_rgba(255, 255, 255, 255), grid_fade));
        } else if (grid_fade > 0.05f) {
            draw_ps5_grid_glass_tile(cx, cy, cw, ch, grid_fade);
        }
        ui_draw_new_badge(cx, cy, cw, ch, g, grid_fade);
        if (grid_fade > 0.1f) {
            ui_draw_fav_pill(cx, cy, cw, ch, g, (uint8_t)(255.0f * grid_fade + 0.5f), "br");
        }
        if (!g_ui.grid_lib_focus) {
            float ga = g_ui.hdr_a;
            float gx, gy, gw, gh;
            grid_glide_outline(sel_x, sel_y, (float)GL.tw, (float)GL.th, &gx, &gy, &gw, &gh);
            if (is_trans && s_peek_tap) { /* tapped cover: highlighted for the whole transition */
                ga = 1.0f;
                gx = cx; gy = cy; gw = cw; gh = ch;
            }
            int cr_ps = ui_cover_radius((float)GL.tw, (float)GL.th);
            ui_mf_outline(gx, gy, gw, gh, cr_ps, gfx_rgba(0, 0, 0, (uint8_t)(88.0f * ga)), 2, 1);
            ui_mf_cover_outline(gx, gy, gw, gh, cr_ps, ui_ps5_hl((uint8_t)(255.0f * ga)), 2, 3);
        }
    }

    if (GL.scrolls) {
        float tx = 920.0f;
        float ty0 = (float)GL.gy;
        float ty1 = fminf((float)(GL.gy + GL.gh), 530.0f);
        ui_ps5_round_rect(tx, ty0, tx + 3.0f, ty1, 1, gfx_rgba(255, 255, 255, 16));
        float th2 = fmaxf(18.0f, floorf((ty1 - ty0) * (float)GL.rows_vis / (float)GL.rows));
        float tp = ty0;
        if (max_row > 0) tp = ty0 + floorf((ty1 - ty0 - th2) * (float)g_ui.grid_scroll / (float)max_row);
        ui_ps5_round_rect(tx, tp, tx + 3.0f, tp + th2, 1, gfx_rgba(255, 255, 255, 80));
        g_ui.sb_x0 = (int)(tx - 16); g_ui.sb_x1 = (int)(tx + 20);
        g_ui.sb_y0 = (int)ty0; g_ui.sb_y1 = (int)ty1;
        g_ui.sb_max_row = max_row; g_ui.sb_rows_vis = GL.rows_vis;
    }
}

/* ---------- DECKish & NSWish Grid Mode (L18176-18774) ---------- */

static void draw_dk_grid_tabs(int total) {
    unsigned int c_black   = gfx_rgba(0, 0, 0, 255);
    unsigned int c_hdr     = ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) ? gfx_rgba(12, 13, 18, 255) : gfx_rgba(25, 22, 35, 255);
    unsigned int c_sh1     = gfx_rgba(0, 0, 0, 110);
    unsigned int c_sh2     = gfx_rgba(0, 0, 0, 48);
    unsigned int c_sh3     = gfx_rgba(0, 0, 0, 16);
    unsigned int c_pill    = gfx_rgba(255, 255, 255, 36);
    unsigned int c_pill_tf = gfx_rgba(18, 20, 28, 255);
    unsigned int c_cnt_f   = gfx_rgba(86, 92, 108, 255);
    unsigned int c_tab     = gfx_rgba(198, 204, 218, 225);
    unsigned int c_count   = gfx_rgba(136, 144, 162, 210);
    unsigned int c_badge   = gfx_rgba(244, 246, 250, 255);
    unsigned int c_btxt    = gfx_rgba(16, 18, 24, 255);
    unsigned int white     = gfx_rgba(255, 255, 255, 255);

    if ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) {
        gfx_fill_rect(0, 0, SCREEN_W, 48, gfx_rgba(13, 15, 20, 255));
        static float s_grid_top_scroll = 0.0f;
        UiGridTab top_tabs[64];
        int nt_top = fx_grid_build_top_tabs(top_tabs, 64);
        float tab_x[64], tab_w[64];
        float cur_x = 0.0f, act_x = 0.0f, act_w = 0.0f;
        for (int ci = 0; ci < nt_top; ci++) {
            const char *lbl = top_tabs[ci].label;
            int tw2 = (lbl && lbl[0]) ? (gfx_text_width(lbl, 15) + 14) : 0;
            tab_x[ci] = cur_x;
            tab_w[ci] = (float)tw2;
            if (top_tabs[ci].showcat == g_app.current_category) {
                act_x = cur_x;
                act_w = (float)(tw2 > 14 ? tw2 - 14 : tw2);
            }
            if (tw2 > 0) cur_x += (float)tw2 + 6.0f;
        }
        float avail_w = 660.0f;
        float max_scr = fmaxf(0.0f, cur_x - avail_w);
        float tgt_scr = s_grid_top_scroll;
        if (act_x - tgt_scr < 0.0f) tgt_scr = act_x;
        else if (act_x + act_w - tgt_scr > avail_w) tgt_scr = act_x + act_w - avail_w;
        if (tgt_scr < 0.0f) tgt_scr = 0.0f;
        if (tgt_scr > max_scr) tgt_scr = max_scr;
        s_grid_top_scroll += (tgt_scr - s_grid_top_scroll) * 0.28f;
        if (fabsf(tgt_scr - s_grid_top_scroll) < 0.5f) s_grid_top_scroll = tgt_scr;
        float scr_px = floorf(s_grid_top_scroll + 0.5f);

        gfx_set_clip(36, 0, (int)avail_w + 4, 48);
        for (int ci = 0; ci < nt_top; ci++) {
            const char *lbl = top_tabs[ci].label;
            if (!lbl || !lbl[0]) continue;
            float fx = 36.0f + tab_x[ci] - scr_px;
            if (fx + tab_w[ci] < 36.0f || fx > 36.0f + avail_w) continue;
            bool act = (top_tabs[ci].showcat == g_app.current_category);
            gfx_draw_text(fx, 14.0f, 15, act ? white : gfx_rgba(165, 172, 185, 230), lbl);
            if (act) gfx_fill_rect(fx, 36.0f, tab_w[ci] - 14.0f, 2.5f, ui_steam_accent(255));
        }
        gfx_clear_clip();
        unsigned int st_col = gfx_rgba(220, 225, 235, 240);
        char tstr[24];
        ui_format_time(tstr, sizeof(tstr));
        float tw_time = (float)gfx_text_width(tstr, 15);
        float rx = 924.0f - tw_time;
        gfx_draw_text(rx, 14.0f, 15, white, tstr);

        int bat = sys_get_battery_percent();
        bool chg = sys_is_battery_charging();
        char bstr[16];
        snprintf(bstr, sizeof(bstr), "%d%%", bat >= 0 ? bat : 0);
        float bw_txt = (float)gfx_text_width(bstr, 13);
        rx -= (12.0f + bw_txt);
        gfx_draw_text(rx, 15.0f, 13, st_col, bstr);
        rx -= (4.0f + 22.0f);
        vita2d_texture *btex = (chg && g_ui_assets.bat_ch) ? g_ui_assets.bat_ch : g_ui_assets.bat_deck;
        if (btex) gfx_draw_image_scaled(btex, rx, 16.0f, 22.0f, 15.0f, st_col);

        rx -= (12.0f + 18.0f);
        if (g_ui_assets.wifi_deck) gfx_draw_image_scaled(g_ui_assets.wifi_deck, rx, 15.0f, 18.0f, 18.0f, st_col);

        rx -= (16.0f + 18.0f);
        if (g_ui_assets.xish_search) gfx_draw_image_scaled(g_ui_assets.xish_search, rx, 15.0f, 18.0f, 18.0f, st_col);
        return;
    }
    gfx_fill_rect(0, 0, SCREEN_W, 38, c_black);
    gfx_fill_rect(0, 38, SCREEN_W, 48, c_hdr);
    gfx_draw_gradient_h(0, 38, SCREEN_W, 48, gfx_rgba(32, 24, 48, 80), gfx_rgba(22, 18, 34, 80));
    gfx_fill_rect(0, 86, SCREEN_W, 2, c_sh1);
    gfx_fill_rect(0, 88, SCREEN_W, 2, c_sh2);
    gfx_fill_rect(0, 90, SCREEN_W, 1, c_sh3);
    ui_draw_dk_top_status(-26.0f);

    UiGridTab tabs[64];
    int n = ui_grid_get_tabs(tabs, 64);
    if (n == 0) return;

    float bar_y = 48.0f, ph = 28.0f;
    int bw = 38, bh = 28;
    float x0 = 24.0f + (float)bw + 16.0f;
    float max_x = 936.0f - (float)bw - 16.0f;
    float gapt = 10.0f;

    int sel = 0;
    for (int i = 0; i < n; i++) {
        if (tabs[i].showcat == g_app.current_category) { sel = i; break; }
    }

    char up_texts[64][128];
    char cnt_texts[64][16];
    bool has_cnt[64];
    int widths[64];

    for (int i = 0; i < n; i++) {
        for (int j = 0; tabs[i].label[j] && j < 127; j++) {
            up_texts[i][j] = (char)toupper((unsigned char)tabs[i].label[j]);
            up_texts[i][j + 1] = '\0';
        }
        int cnt = (tabs[i].showcat == g_app.current_category) ? total : tabs[i].count;
        int w = gfx_text_width(up_texts[i], 15) + 30;
        if (tabs[i].showcat == g_app.current_category || cnt > 0) {
            snprintf(cnt_texts[i], sizeof(cnt_texts[i]), "%d", cnt);
            has_cnt[i] = true;
            w += 7 + gfx_text_width(cnt_texts[i], 14);
        } else {
            has_cnt[i] = false;
            cnt_texts[i][0] = '\0';
        }
        widths[i] = w;
    }

    if (g_ui.tab_scroll < 0) g_ui.tab_scroll = 0;
    if (g_ui.tab_scroll >= n) g_ui.tab_scroll = n - 1;
    if (sel < g_ui.tab_scroll) g_ui.tab_scroll = sel;

    int last_i = g_ui.tab_scroll;
    while (true) {
        float xx = x0;
        int last = g_ui.tab_scroll - 1;
        for (int i = g_ui.tab_scroll; i < n; i++) {
            if (xx + widths[i] > max_x) break;
            xx += widths[i] + gapt;
            last = i;
        }
        last_i = last;
        if (last >= sel || g_ui.tab_scroll >= sel) break;
        g_ui.tab_scroll++;
    }
    if (last_i < g_ui.tab_scroll) last_i = g_ui.tab_scroll;

    float vis_w = 0.0f;
    for (int i = g_ui.tab_scroll; i <= last_i; i++) {
        vis_w += widths[i] + (i > g_ui.tab_scroll ? gapt : 0.0f);
    }
    float start_x = x0 + fmaxf(0.0f, floorf((max_x - x0 - vis_w) * 0.5f));

    /* Crisp white rounded L1 / R1 badges matching Image 2 */
    ui_ps5_round_rect(24, bar_y, 24 + bw, bar_y + bh, 6, c_badge);
    gfx_draw_text_center(24 + (float)bw * 0.5f, bar_y + 5.0f, 15, c_btxt, "L1");
    ui_ps5_round_rect(936 - bw, bar_y, 936, bar_y + bh, 6, c_badge);
    gfx_draw_text_center(936 - (float)bw * 0.5f, bar_y + 5.0f, 15, c_btxt, "R1");

    g_ui.tab_hit_count = 0;
    if (n > 1) {
        int prev_c = tabs[(sel - 1 + n) % n].showcat;
        int next_c = tabs[(sel + 1) % n].showcat;
        g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){16, (int)(bar_y - 4), 24 + bw + 8, (int)(bar_y + ph + 4), prev_c};
        g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){936 - bw - 8, (int)(bar_y - 4), 944, (int)(bar_y + ph + 4), next_c};
    }

    float target_x = -1.0f, target_w = 0.0f;
    float xx = start_x;
    for (int i = g_ui.tab_scroll; i <= last_i; i++) {
        if (tabs[i].showcat == g_app.current_category) {
            target_x = xx; target_w = (float)widths[i];
            break;
        }
        xx += widths[i] + gapt;
    }
    if (target_x >= 0.0f) {
        if (s_dk_pill_x < 0.0f || fabsf(target_x - s_dk_pill_x) > 420.0f) {
            s_dk_pill_x = target_x;
            s_dk_pill_w = target_w;
        } else {
            s_dk_pill_x += (target_x - s_dk_pill_x) * 0.35f;
            s_dk_pill_w += (target_w - s_dk_pill_w) * 0.35f;
        }
        float px1 = floorf(s_dk_pill_x + 0.5f);
        float pw1 = floorf(s_dk_pill_w + 0.5f);
        ui_ps5_round_rect(px1, bar_y, px1 + pw1, bar_y + ph, 14, g_ui.gtab ? white : c_pill);
    }

    xx = start_x;
    for (int i = g_ui.tab_scroll; i <= last_i; i++) {
        bool active = (tabs[i].showcat == g_app.current_category);
        unsigned int tcol = active ? (g_ui.gtab ? c_pill_tf : white) : c_tab;
        unsigned int ccol = active ? (g_ui.gtab ? c_cnt_f : c_tab) : c_count;
        gfx_draw_text(xx + 15.0f, bar_y + 5.0f, 15, tcol, up_texts[i]);
        if (has_cnt[i]) {
            int tw0 = gfx_text_width(up_texts[i], 15);
            gfx_draw_text(xx + 15.0f + tw0 + 7.0f, bar_y + 6.0f, 14, ccol, cnt_texts[i]);
        }
        if (g_ui.tab_hit_count < 64) {
            g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){(int)xx, (int)(bar_y - 4), (int)(xx + widths[i]), (int)(bar_y + ph + 4), tabs[i].showcat};
        }
        xx += widths[i] + gapt;
    }
}

static void draw_dk_grid_footer(const GameList *def, int total) {
    float fy = ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) ? 510.0f : 502.0f;
    unsigned int c_black = gfx_rgba(0, 0, 0, 255);
    unsigned int c_sh2   = gfx_rgba(0, 0, 0, 42);
    unsigned int c_tab   = gfx_rgba(178, 184, 196, 255);
    unsigned int c_info  = gfx_rgba(140, 148, 162, 255);
    unsigned int white   = gfx_rgba(255, 255, 255, 255);

    gfx_fill_rect(0, fy - 2, SCREEN_W, 2, c_sh2);
    gfx_fill_rect(0, fy, SCREEN_W, 544 - fy, ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) ? gfx_rgba(10, 12, 16, 255) : c_black);

    if ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) {
        (void)def; (void)total; (void)c_tab; (void)c_info;
        unsigned int pill_bg = gfx_rgba(28, 32, 41, 255);
        unsigned int lbl_col = gfx_rgba(182, 188, 200, 240);
        float py = fy + 5.0f, ph = 22.0f, ty = py + 3.0f;
        float p1w = 24.0f;
        float p2w = (float)gfx_text_width("L / R", 12) + 16.0f;
        float p3w = (float)gfx_text_width("SELECT", 12) + 16.0f;
        float p4w = (float)gfx_text_width("START", 12) + 16.0f;
        float p5w = 24.0f;
        float l1w = (float)gfx_text_width("Showcase", 13);
        float l2w = (float)gfx_text_width("Category", 13);
        float l3w = (float)gfx_text_width("Search", 13);
        float l4w = (float)gfx_text_width("Menu", 13);
        float l5w = (float)gfx_text_width("Details", 13);
        float g1 = 8.0f, g2 = 18.0f;
        float tot = (p1w + g1 + l1w) + g2 + (p2w + g1 + l2w) + g2 + (p3w + g1 + l3w) + g2 + (p4w + g1 + l4w) + g2 + (p5w + g1 + l5w);
        float hx = floorf((SCREEN_W - tot) * 0.5f);

        ui_ps5_round_rect(hx, py, hx + p1w, py + ph, 12, pill_bg);
        if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, hx + 4.0f, py + 4.0f, 16.0f, 16.0f, white);
        gfx_draw_text(hx + p1w + g1, ty, 13, lbl_col, "Showcase");
        g_ui.pill_hits[5] = (UiHitRect){(int)(hx - 4), (int)fy, (int)(hx + p1w + g1 + l1w + 4), 544, 5};
        hx += p1w + g1 + l1w + g2;

        ui_ps5_round_rect(hx, py, hx + p2w, py + ph, 6, pill_bg);
        gfx_draw_text_center(hx + p2w * 0.5f, py + 5.0f, 12, white, "L / R");
        g_ui.pill_hits[4] = (UiHitRect){(int)(hx - 2), (int)fy, (int)(hx + p2w * 0.5f), 544, 4};
        g_ui.pill_hits[3] = (UiHitRect){(int)(hx + p2w * 0.5f), (int)fy, (int)(hx + p2w + 2), 544, 3};
        gfx_draw_text(hx + p2w + g1, ty, 13, lbl_col, "Category");
        hx += p2w + g1 + l2w + g2;

        ui_ps5_round_rect(hx, py, hx + p3w, py + ph, 6, pill_bg);
        gfx_draw_text_center(hx + p3w * 0.5f, py + 5.0f, 12, white, "SELECT");
        gfx_draw_text(hx + p3w + g1, ty, 13, lbl_col, "Search");
        hx += p3w + g1 + l3w + g2;

        ui_ps5_round_rect(hx, py, hx + p4w, py + ph, 6, pill_bg);
        gfx_draw_text_center(hx + p4w * 0.5f, py + 5.0f, 12, white, "START");
        gfx_draw_text(hx + p4w + g1, ty, 13, lbl_col, "Menu");
        g_ui.top_store_hit = (UiHitRect){(int)(hx - 4), (int)fy, (int)(hx + p4w + g1 + l4w + 4), 544, 1};
        hx += p4w + g1 + l4w + g2;

        ui_ps5_round_rect(hx, py, hx + p5w, py + ph, 12, pill_bg);
        if (g_ui_assets.btn_triangle) gfx_draw_image_scaled(g_ui_assets.btn_triangle, hx + 4.0f, py + 4.0f, 16.0f, 16.0f, white);
        gfx_draw_text(hx + p5w + g1, ty, 13, lbl_col, "Details");
        g_ui.pill_hits[2] = (UiHitRect){(int)(hx - 4), (int)fy, (int)(hx + p5w + g1 + l5w + 4), 544, 2};
        return;
    }

    char start_up[64], menu_up[64];
    const char *st_src = "Start";
    const char *mn_src = lang_get(LK_Menu);
    for (int i = 0; st_src[i] && i < 63; i++) { start_up[i] = (char)toupper((unsigned char)st_src[i]); start_up[i + 1] = '\0'; }
    for (int i = 0; mn_src[i] && i < 63; i++) { menu_up[i]  = (char)toupper((unsigned char)mn_src[i]); menu_up[i + 1]  = '\0'; }

    int stw = gfx_text_width(start_up, 14);
    int mw = gfx_text_width(menu_up, 14);
    float bh = 28.0f;
    float bx1 = 14.0f, by1 = fy + floorf((544.0f - fy - bh) * 0.5f);
    float bx2 = bx1 + 32.0f + (float)stw;
    ui_ps5_round_rect(bx1, by1, bx2, by1 + bh, 14, white);
    gfx_draw_text(bx1 + 16, by1 + 6, 14, c_black, start_up);
    gfx_draw_text(bx2 + 12, by1 + 6, 14, c_tab, menu_up);
    g_ui.top_store_hit = (UiHitRect){(int)(bx1 - 4), (int)fy, (int)(bx2 + 12 + mw + 8), 544, 1};

    float left_end = bx2 + 12.0f + (float)mw + 24.0f;
    float iy = fy + 10.0f, ty = fy + 12.0f;
    float g1 = 8.0f, g2 = 22.0f, ow = 40.0f, iw = 20.0f;

    const char *cat_lbl  = lang_get(LK_Category);
    const char *back_lbl = lang_get(LK_Back);
    int cw = gfx_text_width(cat_lbl, 14);
    int bw2 = gfx_text_width(back_lbl, 14);
    float right_start = 946.0f;

    if (g_ui.gtab || total < 1) {
        const char *sel_lbl = lang_get(LK_Select);
        int sw = gfx_text_width(sel_lbl, 14);
        float tot_w = (ow + g1 + cw) + g2 + (iw + g1 + sw) + g2 + (iw + g1 + bw2);
        float hx = 946.0f - tot_w;
        right_start = hx;
        ui_draw_dk_sliced_lr(hx, iy, ow, 20);
        g_ui.pill_hits[4] = (UiHitRect){(int)(hx - 4), (int)fy, (int)(hx + ow * 0.5f), 544, 4};
        g_ui.pill_hits[3] = (UiHitRect){(int)(hx + ow * 0.5f), (int)fy, (int)(hx + ow + 4), 544, 3};
        gfx_draw_text(hx + ow + g1, ty, 14, white, cat_lbl);
        hx += ow + g1 + cw + g2;
        if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, hx, iy, 20, 20, white);
        gfx_draw_text(hx + iw + g1, ty, 14, white, sel_lbl);
        g_ui.pill_hits[1] = (UiHitRect){(int)(hx - 6), (int)fy, (int)(hx + iw + g1 + sw + 6), 544, 1};
        hx += iw + g1 + sw + g2;
        if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, hx, iy, 20, 20, white);
        gfx_draw_text(hx + iw + g1, ty, 14, white, back_lbl);
        g_ui.layout_btn_hit = (UiHitRect){(int)(hx - 6), (int)fy, (int)(hx + iw + g1 + bw2 + 6), 544, 0};
    } else {
        const char *play_lbl = lang_get(LK_Launch);
        const char *det_lbl  = lang_get(LK_Details);
        int pw = gfx_text_width(play_lbl, 14);
        int dw = gfx_text_width(det_lbl, 14);
        float tot_w = (iw + g1 + pw) + g2 + (iw + g1 + dw) + g2 + (ow + g1 + cw) + g2 + (iw + g1 + bw2);
        float hx = 946.0f - tot_w;
        right_start = hx;
        if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, hx, iy, 20, 20, white);
        gfx_draw_text(hx + iw + g1, ty, 14, white, play_lbl);
        g_ui.pill_hits[1] = (UiHitRect){(int)(hx - 6), (int)fy, (int)(hx + iw + g1 + pw + 6), 544, 1};
        hx += iw + g1 + pw + g2;
        if (g_ui_assets.btn_triangle) gfx_draw_image_scaled(g_ui_assets.btn_triangle, hx, iy, 20, 20, white);
        gfx_draw_text(hx + iw + g1, ty, 14, white, det_lbl);
        g_ui.pill_hits[2] = (UiHitRect){(int)(hx - 6), (int)fy, (int)(hx + iw + g1 + dw + 6), 544, 2};
        hx += iw + g1 + dw + g2;
        ui_draw_dk_sliced_lr(hx, iy, ow, 20);
        g_ui.pill_hits[4] = (UiHitRect){(int)(hx - 4), (int)fy, (int)(hx + ow * 0.5f), 544, 4};
        g_ui.pill_hits[3] = (UiHitRect){(int)(hx + ow * 0.5f), (int)fy, (int)(hx + ow + 4), 544, 3};
        gfx_draw_text(hx + ow + g1, ty, 14, white, cat_lbl);
        hx += ow + g1 + cw + g2;
        if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, hx, iy, 20, 20, white);
        gfx_draw_text(hx + iw + g1, ty, 14, white, back_lbl);
        g_ui.layout_btn_hit = (UiHitRect){(int)(hx - 6), (int)fy, (int)(hx + iw + g1 + bw2 + 6), 544, 0};
    }

    if (!g_ui.gtab && total >= 1 && def && g_app.selected_index < total) {
        int p = g_app.selected_index + 1;
        char item_val[32];
        snprintf(item_val, sizeof(item_val), "%d / %d", p, total);
        float right_edge = right_start - 18.0f;
        float avail = right_edge - left_end;
        if (avail >= 60.0f) {
            int ivw = gfx_text_width(item_val, 14);
            const char *title = def->items[p - 1].apptitle;
            if (avail - ivw - 12 >= 36.0f) {
                gfx_draw_text_clipped(left_end, ty, avail - ivw - 12, 14, white, title);
                gfx_draw_text(right_edge - ivw, ty, 14, c_info, item_val);
            } else {
                gfx_draw_text_clipped(left_end, ty, avail, 14, white, title);
            }
        }
    }
}

static void draw_nsw_slash(float x, float y, float w, float h, unsigned int col) {
    if (w < 3.0f) w = 3.0f;
    if (h < 5.0f) h = 5.0f;
    float span = w - 2.0f;
    int last = (int)h - 1;
    for (int i = 0; i <= last; i++) {
        float t = (float)i / (float)last;
        float yy = y + (float)(last - i);
        float xx = x + floorf(t * span + 0.5f);
        gfx_fill_rect(xx, yy, 2.0f, 1.0f, col);
    }
}

static void draw_nsw_grid_header(void) {
    nsw_grid_header_draw(false);
    g_ui.tab_hit_count = 0;
}

static void draw_nsw_grid_footer(void) {
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    gfx_fill_rect(22, 485, 916, 59, gfx_rgba(45, 45, 45, 255));
    gfx_fill_rect(22, 484, 916, 1, gfx_rgba(225, 225, 225, 205));
    if (g_ui_assets.nsw_grid_controller) gfx_draw_image(g_ui_assets.nsw_grid_controller, 40, 501);
    if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, 101, 503, 20, 20, white);
    g_ui.layout_btn_hit = (UiHitRect){34, 493, 127, 532, 0};

    const char *det_lbl = lang_get(LK_Details);
    const char *st_lbl  = "Start";
    int w_det = 20 + 7 + gfx_text_width(det_lbl, 20);
    int w_st  = 20 + 7 + gfx_text_width(st_lbl, 20);
    float total_w = (float)(w_det + 24 + w_st);
    float x = 938.0f - total_w;

    nsw_search_hint(x - 24.0f);
    if (g_ui_assets.btn_triangle) gfx_draw_image_scaled(g_ui_assets.btn_triangle, x, 502, 20, 20, white);
    gfx_draw_text(x + 27, 500, 20, white, det_lbl);
    g_ui.pill_hits[2] = (UiHitRect){(int)(x - 5), 493, (int)(x + w_det + 5), 532, 2};
    x += (float)w_det + 24.0f;

    if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, x, 502, 20, 20, white);
    gfx_draw_text(x + 27, 500, 20, white, st_lbl);
    g_ui.pill_hits[1] = (UiHitRect){(int)(x - 5), 493, (int)(x + w_st + 5), 532, 1};
}

static void draw_dk_grid(const GameList *def, bool is_nsw) {
    int total = def ? def->count : 0;
    if (total > 0) {
        if (g_app.selected_index < 0) g_app.selected_index = 0;
        if (g_app.selected_index >= total) g_app.selected_index = total - 1;
    } else if (!is_nsw) {
        g_ui.gtab = true;
    }

    if (is_nsw) {
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(45, 45, 45, 255));
        draw_nsw_grid_header();
    } else {
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) ? gfx_rgba(13, 15, 20, 255) : gfx_rgba(14, 17, 24, 255));
    }

    g_ui.grid_hit_count = 0;
    float tab_a = 1.0f, tab_yoff = 0.0f;
    if (!is_nsw) {
        g_ui.dk_tab_fade = fminf(1.0f, g_ui.dk_tab_fade + 0.14f);
        float te = g_ui.dk_tab_fade * (2.0f - g_ui.dk_tab_fade);
        tab_a = te;
        tab_yoff = floorf((1.0f - te) * 14.0f + 0.5f);
    }

    if (total >= 1) {
        UiGridLayout GL = ui_grid_layout(total);
        int p = g_app.selected_index + 1;
        int cap_h = is_nsw ? 0 : 20;
        int row_h = GL.th + GL.gap + cap_h;
        int sel_rows = is_nsw ? GL.rows_vis : (GL.rows_vis < 2 ? GL.rows_vis : 2);
        int sel_row = (p - 1) / GL.cols;
        int max_row = GL.rows - sel_rows;
        if (max_row < 0) max_row = 0;

        if (sel_row < g_ui.grid_scroll) g_ui.grid_scroll = sel_row;
        else if (sel_row >= g_ui.grid_scroll + sel_rows) g_ui.grid_scroll = sel_row - sel_rows + 1;
        if (g_ui.grid_scroll < 0) g_ui.grid_scroll = 0;
        if (g_ui.grid_scroll > max_row) g_ui.grid_scroll = max_row;

        float spos = (float)g_ui.grid_scroll;
        if (!is_nsw) {
            float sd = (float)g_ui.grid_scroll - g_ui.dk_scroll_pos;
            if (fabsf(sd) < 0.005f || fabsf(sd) > 8.0f) g_ui.dk_scroll_pos = (float)g_ui.grid_scroll;
            else g_ui.dk_scroll_pos += sd * 0.24f;
            spos = g_ui.dk_scroll_pos;
        }

        int r_first = (int)floorf(spos) - (is_nsw ? 0 : 1);
        if (r_first < 0) r_first = 0;
        int r_last = is_nsw ? (g_ui.grid_scroll + GL.rows_vis - 1) : ((int)ceilf(spos) + 2);
        if (r_last >= GL.rows) r_last = GL.rows - 1;

        int first = r_first * GL.cols + 1;
        int last = (r_last + 1) * GL.cols;
        if (last > total) last = total;

        int cr0 = GL.rounded ? ui_cover_radius((float)GL.tw, (float)GL.th) : 0;
        bool grid_focused = is_nsw ? !nsw_header_focused() : !g_ui.gtab;
        float sel_x = 0.0f, sel_y = 0.0f, sel_k = 1.0f;
        bool has_sel = false;

        for (int i = first; i <= last; i++) {
            const GameEntry *g = &def->items[i - 1];
            int idx = i - 1;
            int col = idx % GL.cols;
            float row = (float)(idx / GL.cols) - spos;
            float x = (float)(GL.gx + col * (GL.tw + GL.gap));
            float y = floorf((float)GL.gy + row * (float)row_h + tab_yoff + 0.5f);
            float top_a = (!is_nsw && y < (float)GL.gy) ? fmaxf(0.0f, (y - (float)(GL.gy - 76)) / 76.0f) : 1.0f;
            float k = tab_a * top_a;
            if (k > 0.03f && y < 502.0f && y + (float)GL.th + (float)cap_h > 40.0f) {
                if (grid_focused && i == p) {
                    sel_x = x; sel_y = y; sel_k = k; has_sel = true;
                } else {
                    const char *cp = ui_game_cover_path(g, (GL.tw == GL.th) ? 2 : 1);
                    vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
                    if (cov) {
                        ui_draw_cover_rounded(cov, x, y, (float)GL.tw, (float)GL.th, 1, cr0, true,
                                              ui_fade_color(gfx_rgba(255, 255, 255, 255), k));
                    } else {
                        ui_draw_skeleton_cover(x, y, (float)GL.tw, (float)GL.th, cr0, k);
                    }
                    if (!is_nsw && y + (float)GL.th + 18.0f < 502.0f) {
                        float cy_cap = y + (float)GL.th + 4.0f;
                        float cx_cap = x;
                        vita2d_texture *sic = ui_compat_sys_icon(g->app_type);
                        if (sic) {
                            gfx_draw_image_scaled(sic, cx_cap, cy_cap + 1.0f, 14.0f, 14.0f,
                                                  ui_fade_color(gfx_rgba(155, 164, 182, 230), k));
                            cx_cap += 18.0f;
                        }
                        gfx_draw_text_clipped(cx_cap, cy_cap, (x + (float)GL.tw) - cx_cap, 13,
                                              ui_fade_color(gfx_rgba(170, 178, 194, 240), k), g->apptitle);
                    }
                }
                if (y >= 80.0f && y < 496.0f && g_ui.grid_hit_count < 64) {
                    g_ui.grid_hits[g_ui.grid_hit_count++] = (UiHitRect){
                        (int)x, (int)fmaxf(86.0f, y), (int)(x + GL.tw), (int)fminf(502.0f, y + GL.th + cap_h), i - 1
                    };
                }
            }
        }

        if (grid_focused && has_sel) {
            const GameEntry *g = &def->items[p - 1];
            float csc = ui_press_scale(true);
            float cw = (float)GL.tw * csc, ch = (float)GL.th * csc;
            float cx = sel_x + ((float)GL.tw - cw) * 0.5f, cy = sel_y + ((float)GL.th - ch) * 0.5f;
            const char *cp = ui_game_cover_path(g, (GL.tw == GL.th) ? 2 : 1);
            vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
            if (cov) {
                ui_draw_cover_rounded(cov, cx, cy, cw, ch, 1, cr0, false,
                                      ui_fade_color(gfx_rgba(255, 255, 255, 255), sel_k));
            } else {
                ui_draw_skeleton_cover(cx, cy, cw, ch, cr0, sel_k);
            }
            float gx, gy, gw, gh;
            grid_glide_outline(sel_x, sel_y, (float)GL.tw, (float)GL.th, &gx, &gy, &gw, &gh);
            if (!is_nsw) {
                ui_mf_cover_outline(gx, gy, gw, gh, cr0, ui_steam_hl((uint8_t)(255.0f * sel_k)), 2, 2);
                if (sel_y + (float)GL.th + 18.0f < 502.0f) {
                    float cy_cap = sel_y + (float)GL.th + 4.0f;
                    float cx_cap = sel_x;
                    vita2d_texture *sic = ui_compat_sys_icon(g->app_type);
                    if (sic) {
                        gfx_draw_image_scaled(sic, cx_cap, cy_cap + 1.0f, 14.0f, 14.0f,
                                              ui_fade_color(gfx_rgba(235, 242, 255, 255), sel_k));
                        cx_cap += 18.0f;
                    }
                    gfx_draw_text_clipped(cx_cap, cy_cap, (sel_x + (float)GL.tw) - cx_cap, 13,
                                          ui_fade_color(gfx_rgba(255, 255, 255, 255), sel_k), g->apptitle);
                }
            } else {
                ui_mf_cover_outline(gx, gy, gw, gh, cr0,
                              ui_fade_color(gfx_rgba(255, 255, 255, 255), sel_k), 2, 3);
            }
            ui_draw_compat_pill(sel_x, sel_y, (float)GL.tw, (float)GL.th, g, (uint8_t)(255.0f * sel_k + 0.5f));

            if (is_nsw && g->apptitle[0]) {
                char shown[128];
                gfx_fit_text(shown, sizeof(shown), g->apptitle, 22, 430.0f);
                int text_w = gfx_text_width(shown, 22);
                float label_h = 32.0f, pad_x = 15.0f;
                float label_w = fminf(460.0f, fmaxf(90.0f, (float)text_w + pad_x * 2.0f + 26.0f));
                float cx = sel_x + floorf((float)GL.tw * 0.5f);
                float lx = fmaxf(12.0f, fminf(948.0f - label_w, cx - floorf(label_w * 0.5f)));
                float ly = sel_y + (float)GL.th + 7.0f;
                bool point_up = true;
                if (ly + label_h + 8.0f > 475.0f) { ly = sel_y - label_h - 8.0f; point_up = false; }
                if (ly < 62.0f) { ly = 62.0f; point_up = true; }

                unsigned int bg = gfx_rgba(255, 255, 255, 235);
                ui_ps5_round_rect(lx + 1, ly + 2, lx + label_w + 1, ly + label_h + 2, 4, gfx_rgba(0, 0, 0, 28));
                if (point_up) {
                    for (int row = 0; row <= 6; row++) {
                        int ww = 1 + row * 2;
                        gfx_fill_rect(cx - floorf((float)ww * 0.5f), ly - 7.0f + (float)row, (float)ww, 1.0f, bg);
                    }
                } else {
                    for (int row = 0; row <= 6; row++) {
                        int ww = 13 - row * 2;
                        gfx_fill_rect(cx - floorf((float)ww * 0.5f), ly + label_h + (float)row, (float)ww, 1.0f, bg);
                    }
                }
                ui_ps5_round_rect(lx, ly, lx + label_w, ly + label_h, 4, bg);
                float tx = floorf((lx + label_w * 0.5f) - ((float)(text_w + 26) * 0.5f) + 0.5f);
                ui_nsw_draw_card_icon(tx, ly + 3.0f);
                tx += 26.0f;
                gfx_draw_text(tx, ly + 4, 22, ui_nsw_theme(255), shown);
            }
        }

        if (GL.scrolls) {
            float tx = is_nsw ? 948.0f : 926.0f;
            float ty0 = (float)GL.gy;
            float ty1 = is_nsw ? fminf((float)(GL.gy + GL.gh), 478.0f) : 488.0f;
            float sbw = is_nsw ? 4.0f : 5.0f;
            ui_ps5_round_rect(tx, ty0, tx + sbw, ty1, 2, gfx_rgba(52, 58, 72, 255));
            float th2 = fmaxf(18.0f, floorf((ty1 - ty0) * (float)GL.rows_vis / (float)GL.rows));
            float tp = ty0;
            if (max_row > 0) {
                float cs = fminf((float)max_row, fmaxf(0.0f, spos));
                tp = ty0 + floorf((ty1 - ty0 - th2) * cs / (float)max_row + 0.5f);
            }
            ui_ps5_round_rect(tx, tp, tx + sbw, tp + th2, 2, gfx_rgba(150, 160, 182, 255));
            g_ui.sb_x0 = (int)(tx - 16); g_ui.sb_x1 = (int)(tx + 20);
            g_ui.sb_y0 = (int)ty0; g_ui.sb_y1 = (int)ty1;
            g_ui.sb_max_row = max_row; g_ui.sb_rows_vis = GL.rows_vis;
        }
    }

    if (!is_nsw) draw_dk_grid_tabs(total);
    if (is_nsw) draw_nsw_grid_footer();
    else draw_dk_grid_footer(def, total);
}

/* ---------- Xish Grid Mode (L20931-21489) ---------- */

static void draw_xg_ring(float cx, float cy, int pct) {
    unsigned int acc = ui_xbox_hl(255);
    unsigned int track = gfx_rgba(58, 62, 60, 255);
    int n = (int)floorf((float)pct / 100.0f * 120.0f + 0.5f);
    for (int i = 0; i < 120; i++) {
        float a = ((float)i / 120.0f) * 2.0f * (float)M_PI - (float)M_PI * 0.5f;
        float px = cx + floorf(cosf(a) * 16.0f + 0.5f);
        float py = cy + floorf(sinf(a) * 16.0f + 0.5f);
        gfx_fill_rect(px - 1, py - 1, 3, 3, (i < n) ? acc : track);
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", pct);
    int tw = gfx_text_width(buf, 14);
    gfx_draw_text(cx - (float)(tw / 2), cy - 8, 14, gfx_rgba(255, 255, 255, 255), buf);
}

static void draw_xg_sidebar(void) {
    unsigned int c_side  = gfx_rgba(14, 16, 15, 248);
    unsigned int c_line  = gfx_rgba(255, 255, 255, 28);
    unsigned int c_hover = gfx_rgba(255, 255, 255, 30);
    unsigned int c_sub   = gfx_rgba(150, 156, 153, 255);
    unsigned int c_tab   = gfx_rgba(188, 193, 190, 255);
    unsigned int c_box   = gfx_rgba(46, 49, 48, 255);
    unsigned int white   = gfx_rgba(255, 255, 255, 255);
    unsigned int acc     = ui_xbox_hl(255);

    gfx_fill_rect(0, 0, XG_SB_W, SCREEN_H, c_side);
    gfx_fill_rect(XG_SB_W - 1, 0, 1, SCREEN_H, c_line);

    /* Profile */
    float ax = 22.0f, ay = 24.0f, asz = 36.0f;
    if (g_ui_assets.xish_avatar) {
        gfx_draw_image_scaled(g_ui_assets.xish_avatar, ax, ay, asz, asz, white);
    } else if (g_ui_assets.user_circle) {
        gfx_draw_image(g_ui_assets.user_circle, ax + 3, ay + 3);
    }
    gfx_draw_text_clipped(ax + asz + 10, ay + 6, (float)XG_SB_W - (ax + asz + 10) - 14, 20, white,
                          g_app.cfg.username[0] ? g_app.cfg.username : "Player");

    s_xg_side_count = 0;
    int sy0 = 82;
    s_xg_side_items[s_xg_side_count++] = (XgSideItem){0, 0, "", -1, sy0, sy0 + 30};

    int y = 128;
    GameList *g_all = cache_get_raw_category_list(0);
    s_xg_side_items[s_xg_side_count] = (XgSideItem){1, 0, "Games", g_all ? g_all->count : 0, y, y + 30};
    s_xg_side_count++; y += 32;

    /* Homebrews is always a visible category in Xish Grid sidebar */
    {
        GameList *g_hb = cache_get_raw_category_list(2);
        s_xg_side_items[s_xg_side_count] = (XgSideItem){1, 2, "", g_hb ? g_hb->count : 0, y, y + 30};
        snprintf(s_xg_side_items[s_xg_side_count].label, 128, "%s", lang_get(LK_Homebrews));
        s_xg_side_count++; y += 32;
    }

    GameList *g_fav = cache_get_raw_category_list(48);
    s_xg_side_items[s_xg_side_count] = (XgSideItem){1, 48, "", g_fav ? g_fav->count : 0, y, y + 30};
    snprintf(s_xg_side_items[s_xg_side_count].label, 128, "%s", lang_get(LK_Favorites));
    s_xg_side_count++; y += 32;

    y += 8;
    int sep_y = y - 5;

    s_xg_side_items[s_xg_side_count] = (XgSideItem){2, 0, "", -1, y, y + 30};
    snprintf(s_xg_side_items[s_xg_side_count].label, 128, "%s", lang_get(LK_Store));
    s_xg_side_count++; y += 32;

    s_xg_side_items[s_xg_side_count] = (XgSideItem){3, 0, "", -1, y, y + 30};
    snprintf(s_xg_side_items[s_xg_side_count].label, 128, "%s", lang_get(LK_Files));
    s_xg_side_count++; y += 32;

    s_xg_side_items[s_xg_side_count] = (XgSideItem){4, 0, "", -1, y, y + 30};
    snprintf(s_xg_side_items[s_xg_side_count].label, 128, "%s", lang_get(LK_Settings));
    s_xg_side_count++; y += 32;

    s_xg_side_items[s_xg_side_count] = (XgSideItem){5, 0, "", -1, y, y + 30};
    snprintf(s_xg_side_items[s_xg_side_count].label, 128, "%s", lang_get(LK_Page_PSVita_Settings));
    s_xg_side_count++;

    /* Search pill */
    ui_ps5_round_rect(16, (float)sy0, (float)(XG_SB_W - 16), (float)(sy0 + 30), 15, c_box);
    const char *stxt = lang_get(LK_Search);
    int sw = gfx_text_width(stxt, 20);
    gfx_draw_text(floorf((float)XG_SB_W * 0.5f - (float)sw * 0.5f) + 8, (float)sy0 + 3, 20, white, stxt);
    if (g_ui_assets.xish_search) gfx_draw_image_scaled(g_ui_assets.xish_search, 24, (float)sy0 + 5, 20, 20, white);

    gfx_fill_rect(16, (float)sep_y, XG_SB_W - 32, 1, c_line);

    if (g_ui.xg_side_sel < 0) g_ui.xg_side_sel = 0;
    if (g_ui.xg_side_sel >= s_xg_side_count) g_ui.xg_side_sel = s_xg_side_count - 1;

    static float s_xg_act_y = -1.0f;
    static float s_xg_foc_y = -1.0f;
    for (int i = 0; i < s_xg_side_count; i++) {
        const XgSideItem *it = &s_xg_side_items[i];
        if (it->kind == 1 && it->cat == g_app.current_category) {
            float ty = (float)it->y1;
            if (s_xg_act_y < 0.0f) s_xg_act_y = ty;
            else { float d = ty - s_xg_act_y; s_xg_act_y = (fabsf(d) < 0.8f) ? ty : (s_xg_act_y + d * 0.42f); }
            float hy = floorf(s_xg_act_y + 0.5f);
            gfx_fill_rect(0, hy, XG_SB_W - 1, (float)(it->y2 - it->y1), c_hover);
            gfx_fill_rect(XG_SB_W - 4, hy, 4, (float)(it->y2 - it->y1), acc);
            break;
        }
    }
    if (g_ui.xg_side_focus && g_ui.xg_side_sel >= 0 && g_ui.xg_side_sel < s_xg_side_count) {
        const XgSideItem *it = &s_xg_side_items[g_ui.xg_side_sel];
        float ty = (float)(it->y1 - 1);
        if (s_xg_foc_y < 0.0f) s_xg_foc_y = ty;
        else { float d = ty - s_xg_foc_y; s_xg_foc_y = (fabsf(d) < 0.8f) ? ty : (s_xg_foc_y + d * 0.42f); }
        float hy = floorf(s_xg_foc_y + 0.5f);
        float pin = input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS) ? 5.0f : 0.0f;
        ui_mf_outline(8.0f + pin, hy + pin * 0.1f, (float)(XG_SB_W - 18) - 2.0f * pin, (float)(it->y2 - it->y1 + 2) - pin * 0.2f, 0, acc, 2, 0);
    }

    for (int i = 0; i < s_xg_side_count; i++) {
        const XgSideItem *it = &s_xg_side_items[i];
        if (it->kind != 0) {
            bool cur = (it->kind == 1 && it->cat == g_app.current_category);
            char fitlbl[128];
            gfx_fit_text(fitlbl, sizeof(fitlbl), it->label, 20, (it->kind == 5) ? 176.0f : 130.0f);
            int lw = gfx_text_width(fitlbl, 20);
            char cs[16] = "";
            int cw = 0, gap = 0;
            if (it->count >= 0) {
                snprintf(cs, sizeof(cs), "%d", it->count);
                cw = gfx_text_width(cs, 20);
                gap = 10;
            }
            float tx0 = floorf(((float)XG_SB_W - (float)(lw + gap + cw)) * 0.5f);
            gfx_draw_text(tx0, (float)it->y1 + 3, 20, cur ? white : c_tab, fitlbl);
            if (it->count >= 0) {
                gfx_draw_text(tx0 + lw + gap, (float)it->y1 + 3, 20, c_sub, cs);
            }
        }
        s_xg_side_hits[i] = (UiHitRect){0, it->y1, XG_SB_W, it->y2, i};
    }

    /* Storage gauge */
    if (!s_st_valid || g_ui.frame - s_st_frame >= 900) {
        s_st_frame = g_ui.frame;
        uint64_t fr = 0, tot = 0;
        if (sys_get_partition_info("ux0:", &fr, &tot) && tot >= 1048576ULL) {
            s_st_valid = true;
            s_st_pct = (int)((double)(tot - fr) * 100.0 / (double)tot + 0.5);
            double gb = (double)fr / 1073741824.0;
            if (gb >= 10.0) snprintf(s_st_free_txt, sizeof(s_st_free_txt), "%d%s", (int)(gb + 0.5), lang_get(LK_GB_free));
            else snprintf(s_st_free_txt, sizeof(s_st_free_txt), "%.1f%s", gb, lang_get(LK_GB_free));
        }
    }
    if (s_st_valid) {
        gfx_fill_rect(16, 430, XG_SB_W - 32, 1, c_line);
        gfx_draw_text(26, 440, 20, white, "Storage");
        gfx_draw_text(26, 464, 20, c_sub, s_st_free_txt);
        draw_xg_ring((float)(XG_SB_W - 48), 462.0f, s_st_pct);
    }

    float hint_cy = 512.0f;
    const char *backtxt = lang_get(LK_Back);
    if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, 16, hint_cy - 10, 20, 20, white);
    gfx_draw_text(42, hint_cy - 11, 20, white, backtxt);
    int back_w = 26 + gfx_text_width(backtxt, 20);
    g_ui.layout_btn_hit = (UiHitRect){12, (int)(hint_cy - 14), 16 + back_w + 4, (int)(hint_cy + 14), 0};

    const char *xlbl = g_ui.xg_side_focus ? "OK" : lang_get(LK_Launch);
    int act_w = 26 + gfx_text_width(xlbl, 20);
    float act_x = 960.0f - 16.0f - (float)act_w;
    if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, act_x, hint_cy - 10, 20, 20, white);
    gfx_draw_text(act_x + 26, hint_cy - 11, 20, white, xlbl);
}

static void draw_xg_top(int total) {
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int c_tab = gfx_rgba(188, 193, 190, 255);
    unsigned int c_sub = gfx_rgba(150, 156, 153, 255);
    unsigned int acc   = ui_xbox_hl(255);

    gfx_draw_text(XG_GX0, 22, 22, white, lang_get(LK_Full_library));

    UiGridTab tabs[64];
    int n = ui_grid_get_tabs(tabs, 64);

    float bar_y = 62.0f;
    g_ui.tab_hit_count = 0;
    if (n > 0) {
        float x0 = (float)XG_GX0 + 28.0f, max_x = (float)XG_GX1 - 28.0f;
        float pad = 14.0f, gapt = 4.0f;
        int sel = 0;
        for (int i = 0; i < n; i++) {
            if (tabs[i].showcat == g_app.current_category) { sel = i; break; }
        }
        int widths[64];
        for (int i = 0; i < n; i++) widths[i] = gfx_text_width(tabs[i].label, 20) + (int)(pad * 2.0f);

        if (g_ui.tab_scroll < 0) g_ui.tab_scroll = 0;
        if (g_ui.tab_scroll >= n) g_ui.tab_scroll = n - 1;
        if (sel < g_ui.tab_scroll) g_ui.tab_scroll = sel;
        while (g_ui.tab_scroll < n) {
            float xx = x0;
            int last = g_ui.tab_scroll - 1;
            for (int i = g_ui.tab_scroll; i < n; i++) {
                if (xx + widths[i] > max_x) break;
                xx += widths[i] + gapt;
                last = i;
            }
            if (last >= sel || g_ui.tab_scroll >= sel) break;
            g_ui.tab_scroll++;
        }

        if (g_ui_assets.cat_l) gfx_draw_image_scaled(g_ui_assets.cat_l, XG_GX0, bar_y + 3, 20, 20, white);
        else gfx_draw_text(XG_GX0 + 4, bar_y + 2, 20, c_tab, "L");
        if (g_ui_assets.cat_r) gfx_draw_image_scaled(g_ui_assets.cat_r, XG_GX1 - 20, bar_y + 3, 20, 20, white);
        else gfx_draw_text(XG_GX1 - 16, bar_y + 2, 20, c_tab, "R");

        if (n > 1) {
            int prev_c = tabs[(sel - 1 + n) % n].showcat;
                int next_c = tabs[(sel + 1) % n].showcat;
            g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){XG_GX0 - 6, (int)(bar_y - 4), XG_GX0 + 26, (int)(bar_y + 36), prev_c};
            g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){XG_GX1 - 26, (int)(bar_y - 4), XG_GX1 + 6, (int)(bar_y + 36), next_c};
        }

        float xx = x0;
        for (int i = g_ui.tab_scroll; i < n; i++) {
            int w = widths[i];
            if (xx + w > max_x) break;
            bool active = (tabs[i].showcat == g_app.current_category);
            gfx_draw_text(xx + pad, bar_y + 2, 20, active ? white : c_tab, tabs[i].label);
            if (active) gfx_fill_rect(xx + pad, bar_y + 30, (float)w - pad * 2.0f, 3.0f, acc);
            if (g_ui.tab_hit_count < 64) {
                g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){(int)xx, (int)(bar_y - 4), (int)(xx + w), (int)(bar_y + 36), tabs[i].showcat};
            }
            xx += w + gapt;
        }
    }

    char cnt[64];
    snprintf(cnt, sizeof(cnt), lang_get(LK_GAMES_upper), total);
    int cw = gfx_text_width(cnt, 20);
    gfx_draw_text((float)(XG_GX1 - cw), 98, 20, c_sub, cnt);
}

static void draw_xbox_grid(const GameList *def) {
    gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(10, 12, 11, 236));

    int total = def ? def->count : 0;
    if (total > 0) {
        if (g_app.selected_index < 0) g_app.selected_index = 0;
        if (g_app.selected_index >= total) g_app.selected_index = total - 1;
    }

    g_ui.grid_hit_count = 0;
    if (total >= 1) {
        UiGridLayout GL = ui_grid_layout(total);
        int p = g_app.selected_index + 1;
        int row_h = GL.th + GL.gap;
        int sel_row = (p - 1) / GL.cols;
        int max_row = GL.rows - GL.sel_rows;
        if (max_row < 0) max_row = 0;

        if (sel_row < g_ui.grid_scroll) g_ui.grid_scroll = sel_row;
        else if (sel_row >= g_ui.grid_scroll + GL.sel_rows) g_ui.grid_scroll = sel_row - GL.sel_rows + 1;
        if (g_ui.grid_scroll < 0) g_ui.grid_scroll = 0;
        if (g_ui.grid_scroll > max_row) g_ui.grid_scroll = max_row;

        int first = g_ui.grid_scroll * GL.cols + 1;
        int last = (g_ui.grid_scroll + GL.rows_vis) * GL.cols;
        if (last > total) last = total;

        float sel_x = 0.0f, sel_y = 0.0f;
        bool has_sel = false;

        for (int i = first; i <= last; i++) {
            const GameEntry *g = &def->items[i - 1];
            int idx = i - 1;
            int col = idx % GL.cols;
            int row = idx / GL.cols - g_ui.grid_scroll;
            float x = (float)(GL.gx + col * (GL.tw + GL.gap));
            float y = (float)(GL.gy + row * row_h);
            if (i == p) { sel_x = x; sel_y = y; has_sel = true; }
            else {
                const char *cp = ui_game_cover_path(g, (GL.tw == GL.th) ? 2 : 1);
                vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
                if (cov) ui_draw_cover_with_shape(cov, x, y, (float)GL.tw, (float)GL.th, 1, gfx_rgba(255, 255, 255, 255));
                else ui_draw_skeleton_cover(x, y, (float)GL.tw, (float)GL.th, 0, 1.0f);
            }
            if (g_ui.grid_hit_count < 64) {
                g_ui.grid_hits[g_ui.grid_hit_count++] = (UiHitRect){(int)x, (int)y, (int)(x + GL.tw), (int)(y + GL.th), i - 1};
            }
        }

        if (has_sel) {
            const GameEntry *g = &def->items[p - 1];
            unsigned int oc = ui_xbox_hl(g_ui.xg_side_focus ? 110 : 255);
            float csc = ui_press_scale(!g_ui.xg_side_focus);
            float cw = (float)GL.tw * csc, ch = (float)GL.th * csc;
            float cx = sel_x + ((float)GL.tw - cw) * 0.5f, cy = sel_y + ((float)GL.th - ch) * 0.5f;
            const char *cp = ui_game_cover_path(g, (GL.tw == GL.th) ? 2 : 1);
                vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
            if (cov) ui_draw_cover_with_shape(cov, cx, cy, cw, ch, 1, gfx_rgba(255, 255, 255, 255));
            else ui_draw_skeleton_cover(cx, cy, cw, ch, 0, 1.0f);
            gfx_fill_rect(cx, cy + ch - 24.0f, cw, 24.0f, gfx_rgba(0, 0, 0, 175));
            gfx_draw_text_clipped(cx + 6, cy + ch - 22.0f, cw - 12.0f, 16,
                                  gfx_rgba(255, 255, 255, 255), g->apptitle);
            ui_draw_fav_pill(cx, cy, cw, ch, g, 255, "tr");
            float gx, gy, gw, gh;
            grid_glide_outline(sel_x, sel_y, (float)GL.tw, (float)GL.th, &gx, &gy, &gw, &gh);
            int cr_xb = ui_cover_radius((float)GL.tw, (float)GL.th);
            ui_mf_cover_outline(gx, gy, gw, gh, cr_xb, oc, 2, 3);
        }

        if (GL.scrolls) {
            float tx = 916.0f, ty0 = (float)GL.gy, ty1 = fminf((float)(GL.gy + GL.gh), (float)GL.sb_bot);
            gfx_fill_rect(tx, ty0, 5.0f, ty1 - ty0, gfx_rgba(58, 62, 60, 255));
            float th2 = fmaxf(18.0f, floorf((ty1 - ty0) * (float)GL.rows_vis / (float)GL.rows));
            float tp = ty0;
            if (max_row > 0) tp = ty0 + floorf((ty1 - ty0 - th2) * (float)g_ui.grid_scroll / (float)max_row);
            gfx_fill_rect(tx, tp, 5.0f, th2, ui_xbox_hl(220));
            g_ui.sb_x0 = (int)(tx - 16); g_ui.sb_x1 = (int)(tx + 20);
            g_ui.sb_y0 = (int)ty0; g_ui.sb_y1 = (int)ty1;
            g_ui.sb_max_row = max_row; g_ui.sb_rows_vis = GL.rows_vis;
        }
    }

    draw_xg_sidebar();
    draw_xg_top(total);
}

static void draw_cart_grid(const GameList *def) {
    CartThemePalette p; ui_cart_palette(&p);
    gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, p.backdrop);
    ui_ps5_round_rect(92.0f, 54.0f, 868.0f, 490.0f, 22, p.surface_bg);

    /* title only: the O hint lives on the Close button at the right */
    gfx_draw_text(114.0f, 75.0f, 14, p.ink_muted, "LIBRARY");
    if (g_ui_assets.btn_o) { gfx_draw_circle(786.0f, 84.0f, 8.5f, p.pill_text); gfx_draw_image_scaled(g_ui_assets.btn_o, 776.0f, 74.0f, 20.0f, 20.0f, p.pill_bg); }
    gfx_draw_text(802.0f, 75.0f, 14, p.ink_primary, lang_get(LK_Close));
    gfx_fill_rect(114.0f, 98.0f, 732.0f, 1.0f, p.surface_border);

    UiGridTab tabs[64];
    int nt = grid_get_tabs_for_style(VIEW_CARTRIDGE, tabs, 64);
    int sel_t = 0;
    for (int i = 0; i < nt; i++) {
        if (tabs[i].showcat == g_app.current_category) { sel_t = i; break; }
    }
    float tab_w[64];
    for (int i = 0; i < nt; i++) tab_w[i] = (float)gfx_text_width(tabs[i].label, 14) + 26.0f;
    if (g_ui.tab_scroll < 0) g_ui.tab_scroll = 0;
    if (g_ui.tab_scroll >= nt) g_ui.tab_scroll = nt > 0 ? nt - 1 : 0;
    if (sel_t < g_ui.tab_scroll) g_ui.tab_scroll = sel_t;
    while (g_ui.tab_scroll < nt) {
        float xx = 114.0f;
        int last = g_ui.tab_scroll - 1;
        for (int i = g_ui.tab_scroll; i < nt; i++) {
            if (xx + tab_w[i] > 840.0f) break;
            xx += tab_w[i] + 8.0f;
            last = i;
        }
        if (last >= sel_t || g_ui.tab_scroll >= sel_t) break;
        g_ui.tab_scroll++;
    }
    g_ui.tab_hit_count = 0;
    float tx = 114.0f;
    for (int i = g_ui.tab_scroll; i < nt && tx < 840.0f; i++) {
        bool on = (tabs[i].showcat == g_app.current_category);
        float tw_p = tab_w[i];
        if (tx + tw_p > 840.0f) break;
        ui_ps5_round_rect(tx, 108.0f, tx + tw_p, 136.0f, 14, on ? p.pill_bg : p.surface_border);
        if (!on) ui_ps5_round_rect(tx + 1.0f, 109.0f, tx + tw_p - 1.0f, 135.0f, 13, p.surface_alt);
        gfx_draw_text_center(tx + tw_p * 0.5f, 114.0f, 14, on ? p.pill_text : p.ink_primary, tabs[i].label);
        if (g_ui.tab_hit_count < 64) {
            g_ui.tab_hits[g_ui.tab_hit_count++] = (UiHitRect){(int)tx, 106, (int)(tx + tw_p), 138, tabs[i].showcat};
        }
        tx += tw_p + 8.0f;
    }

    int total = def ? def->count : 0;
    int cur_p = (total > 0) ? (g_app.selected_index + 1) : 1;
    int cols = 5;
    float cw = 132.0f, ch = 118.0f, gap = 10.0f;
    float gx0 = 114.0f, gy0 = 152.0f;
    int row_p = (cur_p - 1) / cols;
    float tgt_sc = (float)row_p * (ch + gap) - 60.0f;
    int nrows = (total + cols - 1) / cols;
    float max_sc = fmaxf(0.0f, (float)nrows * (ch + gap) - 310.0f);
    if (tgt_sc < 0.0f) tgt_sc = 0.0f;
    if (tgt_sc > max_sc) tgt_sc = max_sc;
    g_ui.grid_scroll += (tgt_sc - g_ui.grid_scroll) * 0.35f;

    gfx_set_clip(108, 148, 728, 326);
    g_ui.grid_hit_count = 0;
    for (int i = 0; i < total; i++) {
        int c = i % cols, r = i / cols;
        float cx = gx0 + (float)c * (cw + gap);
        float cy = gy0 + (float)r * (ch + gap) - g_ui.grid_scroll;
        if (cy + ch < 146.0f || cy > 478.0f) continue;

        bool sel = (i == g_app.selected_index);
        if (sel) {
            float ox, oy, ow, oh;
            grid_glide_outline(cx, cy, cw, ch, &ox, &oy, &ow, &oh);
            ui_ps5_round_rect(ox - 2.0f, oy - 2.0f, ox + ow + 2.0f, oy + oh + 2.0f, 12, p.pill_bg);
        } else {
            ui_ps5_round_rect(cx, cy, cx + cw, cy + ch, 10, p.surface_border);
        }
        ui_ps5_round_rect(cx + 1.0f, cy + 1.0f, cx + cw - 1.0f, cy + ch - 1.0f, 9, p.surface_alt);

        const GameEntry *g = &def->items[i];
        const char *cp = ui_game_cover_path(g, 2);
        if (!cp[0]) cp = ui_game_cover_path(g, 0);
        vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
        if (cov) {
            ui_draw_cover_rounded(cov, cx + 14.0f, cy + 8.0f, cw - 28.0f, 72.0f, 2, 8, false, gfx_rgba(255, 255, 255, 255));
        } else {
            ui_ps5_round_rect(cx + 14.0f, cy + 8.0f, cx + cw - 14.0f, cy + 80.0f, 8, p.surface_border);
        }

        char tfit[64];
        gfx_fit_text(tfit, sizeof(tfit), g->apptitle, 12, cw - 14.0f);
        gfx_draw_text_center(cx + cw * 0.5f, cy + 84.0f, 12, p.ink_primary, tfit);
        const char *sys = cat_get_label(apptype_to_showcat(g->app_type));
        char sfit[32]; gfx_fit_text(sfit, sizeof(sfit), sys, 11, cw - 14.0f);
        gfx_draw_text_center(cx + cw * 0.5f, cy + 100.0f, 11, p.ink_muted, sfit);

        if (g_ui.grid_hit_count < 32) {
            g_ui.grid_hits[g_ui.grid_hit_count++] = (UiHitRect){(int)cx, (int)cy, (int)(cx + cw), (int)(cy + ch), i + 1};
        }
    }
    gfx_set_clip(0, 0, SCREEN_W, SCREEN_H);

    /* Scrollbar */
    if (max_sc > 1.0f) {
        ui_ps5_round_rect(838.0f, 154.0f, 845.0f, 468.0f, 3, p.surface_border);
        float th = fmaxf(32.0f, 314.0f * (314.0f / (314.0f + max_sc)));
        float ty = 154.0f + (314.0f - th) * (g_ui.grid_scroll / max_sc);
        ui_ps5_round_rect(838.0f, ty, 845.0f, ty + th, 3, p.ink_muted);
    }
}

void ui_grid_draw(const GameList *def) {
    int vs = g_app.cfg.ps5ViewStyle;
    if (vs == VIEW_CARTRIDGE) {
        draw_cart_grid(def);
        return;
    }
    if (vs == VIEW_PSISH) {
        draw_ps5_grid(def);
    } else if (vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) {
        draw_dk_grid(def, false);
    } else if (vs == VIEW_NSWISH) {
        draw_dk_grid(def, true);
        nsw_list_draw();
        nsw_groups_draw();
    } else if (vs == VIEW_XISH) {
        draw_xbox_grid(def);
    }
}

/* ---------- Input & Touch for All 4 Grid Modes ---------- */

static void activate_xg_side_item(const XgSideItem *it) {
    if (!it) return;
    if (it->kind == 0) {
        ui_open_search();
    } else if (it->kind == 1) {
        if (it->cat != g_app.current_category) ui_grid_goto_category(it->cat);
        g_ui.xg_side_focus = false;
    } else if (it->kind == 2) {
        ui_launch_default_app_at("store", 24.0f, 160.0f, 224.0f, 206.0f, true);
    } else if (it->kind == 3) {
        ui_launch_default_app_at("files", 24.0f, 206.0f, 224.0f, 252.0f, true);
    } else if (it->kind == 4) {
        g_app.show_menu = 2;
    } else if (it->kind == 5) {
        launcher_launch_default_app("NPXS10015");
    }
    audio_play_click();
}

static bool handle_grid_top_input(void) {
    if (input_pressed(SCE_CTRL_LEFT)) {
        if (g_ui.top > 1) { g_ui.top--; audio_play_click(); }
    } else if (input_pressed(SCE_CTRL_RIGHT)) {
        if (g_ui.top < 5) { g_ui.top++; audio_play_click(); }
    } else if (input_pressed(SCE_CTRL_DOWN)) {
        g_ui.top = 0;
        g_ui.gtab = true;
        audio_play_click();
    } else if (input_accept_pressed()) {
        if (g_ui.top == 4) { ui_open_search(); }
        else if (g_ui.top == 5) { g_app.show_menu = 2; audio_play_click(); }
    }
    return true;
}

static bool handle_grid_tabs_input(void) {
    if (input_pressed(SCE_CTRL_LTRIGGER)) { audio_play_click(); ui_grid_change_category(-1); return true; }
    if (input_pressed(SCE_CTRL_RTRIGGER)) { audio_play_click(); ui_grid_change_category(1); return true; }

    int vs = g_app.cfg.ps5ViewStyle;
    if (vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) {
        if (input_pressed(SCE_CTRL_LEFT)) { audio_play_click(); ui_grid_change_category(-1); }
        else if (input_pressed(SCE_CTRL_RIGHT)) { audio_play_click(); ui_grid_change_category(1); }
        else if (input_pressed(SCE_CTRL_DOWN) || input_accept_pressed()) {
            if (g_app.active_view_list.count > 0) {
                g_ui.gtab = false;
                audio_play_click();
            }
        }
        return true;
    }

    if (g_ui.top > 0) return handle_grid_top_input();

    if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_grid_change_category(-1); return true; }
    if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_grid_change_category(1); return true; }

    UiGridTab tabs[64];
    int n = grid_get_tabs_for_style(vs, tabs, 64);
    if (n <= 0) { g_ui.gtab = false; return true; }
    /* The tab count can change while the strip has focus. Keep the index inside
       the array, so Select never reads past the end of tabs[]. */
    if (g_ui.gtab_i < 0) g_ui.gtab_i = 0;
    if (g_ui.gtab_i >= n) g_ui.gtab_i = n - 1;

    if (input_pressed(SCE_CTRL_LEFT)) {
        if (g_ui.gtab_i > 0) { g_ui.gtab_i--; audio_play_click(); }
        else if (vs == VIEW_PSISH) { g_ui.gtab = false; g_ui.grid_lib_focus = true; audio_play_click(); }
    } else if (input_pressed(SCE_CTRL_RIGHT)) {
        if (g_ui.gtab_i + 1 < n) { g_ui.gtab_i++; audio_play_click(); }
    } else if (input_pressed(SCE_CTRL_DOWN)) {
        g_ui.gtab = false; audio_play_click();
    } else if (input_pressed(SCE_CTRL_UP)) {
        g_ui.gtab = false; g_ui.top = 1; audio_play_click();
    } else if (input_accept_pressed()) {
        audio_play_click();
        ui_grid_goto_category(tabs[g_ui.gtab_i].showcat);
    }
    return true;
}

int ui_grid_touch_hit(float px, float py) {
    for (int i = 0; i < g_ui.grid_hit_count; i++) {
        UiHitRect *h = &g_ui.grid_hits[i];
        if (px >= h->x0 && px <= h->x1 && py >= h->y0 && py <= h->y1) return h->val;
    }
    return -1;
}

void ui_grid_touch_select(int idx, bool click) {
    if (idx < 0 || idx >= g_app.active_view_list.count || idx == g_app.selected_index) return;
    g_ui.xg_side_focus = false;
    g_app.selected_index = idx;
    g_ui.grid_p = idx + 1;
    g_ui.settle = 0;
    if (click) audio_play_click();
}

void ui_grid_sb_drag(float py) {
    int total = g_app.active_view_list.count;
    if (total < 1) return;
    UiGridLayout GL = ui_grid_layout(total);
    if (!GL.scrolls) return;

    float ty0 = (float)g_ui.sb_y0;
    float ty1 = (float)g_ui.sb_y1;
    float th2 = fmaxf(18.0f, floorf((ty1 - ty0) * (float)GL.rows_vis / (float)GL.rows));
    float frac = (py - ty0 - th2 * 0.5f) / fmaxf(1.0f, ty1 - ty0 - th2);
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    int row = (int)floorf(frac * (float)g_ui.sb_max_row + 0.5f);
    int col = g_app.selected_index % GL.cols;
    int np = row * GL.cols + col;
    if (np >= total) np = total - 1;
    if (np < 0) np = 0;
    g_ui.grid_scroll = row;
    ui_grid_touch_select(np, true);
}

static bool hit_rect(const UiHitRect *r, float px, float py) {
    return (px >= r->x0 && px <= r->x1 && py >= r->y0 && py <= r->y1);
}

bool ui_grid_update_input(void) {
    if (!g_ui.grid_mode) return false;
    if (g_ui.gt_dir != 0) {
        ui_grid_consume_nav_input();
        return true;
    }
    int vs = g_app.cfg.ps5ViewStyle;
    int total = g_app.active_view_list.count;

    if (vs == VIEW_NSWISH) {
        if (nsw_groups_active()) { nsw_groups_update(); return true; }
        int cols = ui_grid_layout(total).cols;
        if (nsw_header_update(false, total == 0 || g_app.selected_index < cols)) return true;
        if ((!nsw_page_active() && (input_pressed(SCE_CTRL_LTRIGGER) || input_pressed(SCE_CTRL_RTRIGGER))) ||
            nsw_grid_header_tap() == 2) {
            nsw_groups_open();
            return true;
        }
        if (input_pressed(SCE_CTRL_SQUARE)) {
            audio_play_click();
            g_app.show_menu = 25; /* existing filter popup */
            menus_game_reset(25);
            return true;
        }
    }

    if (input_pressed(SCE_CTRL_SELECT)) {
        if (ui_open_search()) nsw_page_leave();
        return true;
    }
    if (input_pressed(SCE_CTRL_START)) {
        audio_play_click();
        if (vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) {
            g_ui.store_open = !g_ui.store_open;
            if (g_ui.store_open) g_ui.store_item = 1;
        } else {
            g_app.show_menu = 2;
        }
        return true;
    }
    if (input_cancel_pressed() && ui_clear_search()) return true;
    if (input_cancel_pressed()) {
        if (vs == VIEW_PSISH) {
            g_ui.grid_lib_focus = false;
            g_ui.gt_dir = -1;
            ui_bg_request_crossfade();
            audio_play_click();
            return true;
        }
        ui_grid_toggle_layout(false);
        return true;
    }

    if (vs == VIEW_PSISH && g_ui.grid_lib_focus) {
        if (input_pressed(SCE_CTRL_DOWN)) {
            g_ui.grid_lib_focus = false;
            g_app.selected_index = 0;
            g_ui.grid_scroll = 0;
            g_ui.grid_p = 1;
            ui_grid_consume_nav_input();
            audio_play_click();
        } else if (input_pressed(SCE_CTRL_LEFT) || input_pressed(SCE_CTRL_UP) || input_accept_pressed()) {
            g_ui.grid_lib_focus = false;
            g_ui.lib_ret = true;
            g_ui.gt_dir = -1;
            ui_grid_consume_nav_input();
            ui_bg_request_crossfade();
            audio_play_click();
        } else if (input_pressed(SCE_CTRL_RIGHT)) {
            g_ui.grid_lib_focus = false;
            g_ui.gtab = true;
            audio_play_click();
        }
        return true;
    }

    if (vs == VIEW_XISH && g_ui.xg_side_focus) {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { audio_play_click(); ui_grid_change_category(-1); return true; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { audio_play_click(); ui_grid_change_category(1); return true; }
        if (input_pressed(SCE_CTRL_UP)) {
            g_ui.xg_side_sel--;
            if (g_ui.xg_side_sel < 0) g_ui.xg_side_sel = s_xg_side_count - 1;
            audio_play_click();
        } else if (input_pressed(SCE_CTRL_DOWN)) {
            g_ui.xg_side_sel++;
            if (g_ui.xg_side_sel >= s_xg_side_count) g_ui.xg_side_sel = 0;
            audio_play_click();
        } else if (input_pressed(SCE_CTRL_RIGHT)) {
            g_ui.xg_side_focus = false;
            audio_play_click();
        } else if (input_accept_pressed()) {
            activate_xg_side_item(&s_xg_side_items[g_ui.xg_side_sel]);
        }
        /* Touch on Xbox sidebar while focused */
        const InputState *in = input_get();
        if (in->touch_just_released) {
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            for (int i = 0; i < s_xg_side_count; i++) {
                if (hit_rect(&s_xg_side_hits[i], tx, ty)) {
                    g_ui.xg_side_sel = i;
                    activate_xg_side_item(&s_xg_side_items[i]);
                    return true;
                }
            }
        }
        return true;
    }

    if ((vs == VIEW_PSISH || vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) && (g_ui.gtab || (vs == VIEW_PSISH && g_ui.top > 0))) {
        return handle_grid_tabs_input();
    }

    if (input_pressed(SCE_CTRL_LTRIGGER)) { audio_play_click(); ui_grid_change_category(-1); return true; }
    if (input_pressed(SCE_CTRL_RTRIGGER)) { audio_play_click(); ui_grid_change_category(1); return true; }
    if (input_pressed(SCE_CTRL_SQUARE)) {
        audio_play_click();
        if (vs == VIEW_PSISH) g_app.show_menu = 3;
        else ui_open_search();
        return true;
    }

    /* Touch handling across all 4 grid modes */
    const InputState *in = input_get();
    if (in->touch_just_pressed) {
        float px = (float)in->touch_x, py = (float)in->touch_y;
        g_ui.touch_down = true;
        g_ui.touch_sx = px; g_ui.touch_sy = py;
        g_ui.touch_lx = px; g_ui.touch_ly = py;
        g_ui.touch_moved = false;
        if (total > 0 && px >= g_ui.sb_x0 && px <= g_ui.sb_x1 && py >= g_ui.sb_y0 && py <= g_ui.sb_y1) {
            g_ui.touch_mode = 3;
            ui_grid_sb_drag(py);
            return true;
        }
        g_ui.touch_mode = 0;
    } else if (in->touch_down && g_ui.touch_mode == 3) {
        ui_grid_sb_drag((float)in->touch_y);
        return true;
    } else if (in->touch_just_released) {
        float px = (float)in->touch_x, py = (float)in->touch_y;
        g_ui.touch_down = false;
        if (g_ui.touch_mode == 3) { g_ui.touch_mode = 0; return true; }

        if (vs == VIEW_XISH) {
            for (int i = 0; i < s_xg_side_count; i++) {
                if (hit_rect(&s_xg_side_hits[i], px, py)) {
                    g_ui.xg_side_sel = i;
                    activate_xg_side_item(&s_xg_side_items[i]);
                    return true;
                }
            }
        }
        for (int i = 0; i < g_ui.tab_hit_count; i++) {
            if (hit_rect(&g_ui.tab_hits[i], px, py)) {
                ui_grid_goto_category(g_ui.tab_hits[i].val);
                audio_play_click();
                return true;
            }
        }
        if (hit_rect(&g_ui.layout_btn_hit, px, py)) {
            ui_grid_toggle_layout(true);
            return true;
        }
        if (hit_rect(&g_ui.top_search_hit, px, py)) { ui_open_search(); return true; }
        if (hit_rect(&g_ui.top_gear_hit, px, py))   { g_app.show_menu = 2; audio_play_click(); return true; }
        if (hit_rect(&g_ui.pill_hits[1], px, py) && total > 0) {
            audio_play_ps_click();
            launcher_launch_game(&g_app.active_view_list.items[g_app.selected_index]);
            return true;
        }
        if (hit_rect(&g_ui.pill_hits[2], px, py) && total > 0) {
            audio_play_click();
            g_app.show_menu = 1;
            return true;
        }
        if (hit_rect(&g_ui.pill_hits[4], px, py)) { ui_grid_change_category(-1); audio_play_click(); return true; }
        if (hit_rect(&g_ui.pill_hits[3], px, py)) { ui_grid_change_category(1); audio_play_click(); return true; }

        int hit = ui_grid_touch_hit(px, py);
        if (hit >= 0) {
            if (hit == g_app.selected_index) {
                audio_play_ps_click();
                launcher_launch_game(&g_app.active_view_list.items[hit]);
            } else {
                ui_grid_touch_select(hit, true);
            }
            return true;
        }
    }

    if (total < 1) {
        if ((vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) && input_pressed(SCE_CTRL_UP)) {
            g_ui.gtab = true;
            audio_play_click();
        }
        return true;
    }

    UiGridLayout GL = ui_grid_layout(total);
    int p = g_app.selected_index + 1;
    int dir = 0;
    if (input_held(SCE_CTRL_LEFT)) dir = 1;
    else if (input_held(SCE_CTRL_RIGHT)) dir = 2;
    else if (input_held(SCE_CTRL_UP)) dir = 3;
    else if (input_held(SCE_CTRL_DOWN)) dir = 4;

    if (s_wait_dir_release) {
        if (dir == 0) {
            s_wait_dir_release = false;
        } else {
            s_hold_dir = dir;
            dir = 0;
        }
    }

    uint64_t now = sys_get_time_ms();
    bool step = false, fresh = false;
    if (dir == 0) {
        s_hold_dir = 0;
    } else if (s_hold_dir != dir) {
        s_hold_dir = dir;
        s_hold_t0 = now;
        s_hold_next = now + 380;
        step = true;
        fresh = true;
    } else if (now >= s_hold_next) {
        uint64_t held = now - s_hold_t0;
        uint64_t iv = held < 1000 ? 140 : (held < 2000 ? 95 : (held < 3000 ? 62 : 40));
        s_hold_next = now + iv;
        step = true;
    }

    bool moved = false;
    if (step) {
        if (dir == 1 && vs == VIEW_XISH && ((p - 1) % GL.cols) == 0 && fresh) {
            g_ui.xg_side_focus = true;
            audio_play_click();
            return true;
        } else if (dir == 1) {
            int np = p - 1;
            if (np < 1) np = (vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) ? 1 : total;
            if (np != p) { p = np; moved = true; }
        } else if (dir == 2) {
            int np = p + 1;
            if (np > total) np = (vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) ? total : 1;
            if (np != p) { p = np; moved = true; }
        } else if (dir == 3) {
            if (vs == VIEW_PSISH && p <= GL.cols) {
                if (fresh) { g_ui.grid_lib_focus = true; audio_play_click(); }
                return true;
            }
            if ((vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) && p <= GL.cols) {
                if (fresh) { g_ui.gtab = true; audio_play_click(); }
                return true;
            }
            int np = p - GL.cols;
            if (np < 1) {
                int col = (p - 1) % GL.cols;
                np = col + 1 + (GL.rows - 1) * GL.cols;
                if (np > total) np -= GL.cols;
            }
            if (np != p) { p = np; moved = true; }
        } else if (dir == 4) {
            int np = p + GL.cols;
            if (np > total) {
                if ((p - 1) / GL.cols < GL.rows - 1) np = total;
                else if (vs == VIEW_DECKISH || (vs == VIEW_FLIXISH || vs == VIEW_CARTRIDGE)) np = p;
                else np = ((p - 1) % GL.cols) + 1;
            }
            if (np != p) { p = np; moved = true; }
        }
    }

    if (moved) {
        g_app.selected_index = p - 1;
        g_ui.grid_p = p;
        g_ui.settle = 0;
        audio_play_click();
        return true;
    }

    if (input_accept_pressed()) {
        if (vs == VIEW_PSISH) ui_ps5_track_new_game_view(&g_app.active_view_list.items[g_app.selected_index], true);
        audio_play_ps_click();
        launcher_launch_game(&g_app.active_view_list.items[g_app.selected_index]);
        return true;
    }
    if (input_pressed(SCE_CTRL_TRIANGLE)) {
        if (vs == VIEW_PSISH) ui_ps5_track_new_game_view(&g_app.active_view_list.items[g_app.selected_index], true);
        audio_play_click();
        g_app.show_menu = 1;
        return true;
    }
    return true;
}
