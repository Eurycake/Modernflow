#include "ui/view_xish.h"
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
#include "platform/vita_net.h"
#include "platform/vita_audio.h"
#include "platform/async_tex.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define XB_LEFT       52.0f
#define XB_HMAX       5
#define XB_LS fmaxf(XB_SM, fminf((108.0f + 42.0f * ui_focus_zoom_mul()) * ui_cover_size_mul(), 240.0f))
#define XB_SM (108.0f * ui_cover_size_mul())
#define XB_TGAP       24.0f
#define XB_BOTY       368.0f
#define XB_RY         384.0f
#define XB_RWW        200.0f
#define XB_RWH        112.0f
#define XB_RWGAP      (56.0f / 3.0f)
#define XB_RECENT_N   4
#define XB_INFO_CY    520.0f
#define XB_INFO_Y2    511.0f
#define XB_CAT_CY     110.0f
#define XB_CAT_LX     356.0f
#define XB_CAT_W      248.0f
#define XB_CAT_X0     480.0f
#define XB_CAT_PITCH  60.0f
static UiHitRect s_strip_hits[6];
static float s_hint_left = 660.0f;
static char s_xb_size_path[512] = "";
static char s_xb_size_str[32] = "-";
static char s_xb_pt_name[256] = "";
static bool s_xb_pt_ok = false;
static char s_xb_pt_str[48] = "";
static int      s_xb_hold_dir = 0;
static uint64_t s_xb_hold_t0 = 0;
static uint64_t s_xb_hold_next = 0;
void view_xish_reset(void) {
    int total = g_app.active_view_list.count;
    int p = (total > 0) ? (g_app.selected_index + 1) : 1;
    g_ui.scroll = (float)p;
    g_ui.target = (float)p;
    g_ui.prev_p = p;
    g_ui.scroll_cat = g_app.current_category;
    g_ui.scroll_total = total;
    g_ui.xbox_focus = 0;
    g_ui.xbox_hoff = 0.0f;
    g_ui.xbox_ha = 0.0f;
    g_ui.xbox_rsel = 1;
    g_ui.xg_strip_focus = false;
    g_ui.xg_strip_sel = 1;
    g_ui.xish_veil_t = (g_app.cfg.ps5ViewStyle == VIEW_XISH) ? 1.0f : 0.0f;
    s_xb_size_path[0] = '\0';
    s_xb_pt_name[0] = '\0';
    ui_fling_reset();
}
static bool hit_rect(const UiHitRect *r, float px, float py) {
    return (r->x1 > r->x0 && px >= r->x0 && px <= r->x1 && py >= r->y0 && py <= r->y1);
}
static const char *xb_cached_size(const GameEntry *g) {
    if (!g) return "-";
    if (s_xb_size_path[0] && strcmp(s_xb_size_path, g->game_path) == 0) return s_xb_size_str;
    if (g_ui.settle < 25) return "...";
    snprintf(s_xb_size_path, sizeof(s_xb_size_path), "%s", g->game_path);
    if (!g->game_path[0]) { snprintf(s_xb_size_str, sizeof(s_xb_size_str), "-"); return s_xb_size_str; }
    int64_t bytes = sys_file_size(g->game_path);
    if (bytes <= 0 && g->is_directory) {
        char eboot[512];
        snprintf(eboot, sizeof(eboot), "%s/eboot.bin", g->game_path);
        bytes = sys_file_size(eboot);
    }
    if (bytes <= 0) snprintf(s_xb_size_str, sizeof(s_xb_size_str), "-");
    else if (bytes >= 1073741824LL) snprintf(s_xb_size_str, sizeof(s_xb_size_str), "%.2f GB", (double)bytes / 1073741824.0);
    else if (bytes >= 1048576LL) snprintf(s_xb_size_str, sizeof(s_xb_size_str), "%.1f MB", (double)bytes / 1048576.0);
    else snprintf(s_xb_size_str, sizeof(s_xb_size_str), "%.0f KB", (double)bytes / 1024.0);
    return s_xb_size_str;
}
static void launch_or_details_rec(int rsel, bool details) {
    if (rsel < 1 || rsel > g_app.recently_played.count) return;
    const GameEntry *rec = &g_app.recently_played.items[rsel - 1];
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
static void xbox_bottom_round_rect(float x1, float y1, float x2, float y2, int r, unsigned int color) {
    float w = x2 - x1;
    float h = y2 - y1;
    if (w <= 0.0f || h <= 0.0f) return;
    if (r > (int)(w * 0.5f)) r = (int)(w * 0.5f);
    if (r > (int)h) r = (int)h;
    if (r < 1) {
        gfx_fill_rect(x1, y1, w, h, color);
        return;
    }
    gfx_fill_rect(x1, y1, w, h - (float)r, color);
    for (int i = 0; i < r; i++) {
        float dy = (float)r - (float)i - 0.5f;
        float half = sqrtf(fmaxf(0.0f, (float)(r * r) - dy * dy));
        float ins = floorf((float)r - half + 0.5f);
        float yy = y2 - (float)i - 1.0f;
        gfx_fill_rect(x1 + ins, yy, w - 2.0f * ins, 1.0f, color);
    }
}
static void xg_smooth_disc(float cx, float cy, int R, uint8_t alpha) {
    for (int dy = -R; dy < R; dy++) {
        float yy = (float)dy + 0.5f;
        float w = sqrtf((float)(R * R) - yy * yy);
        int iw = (int)floorf(w);
        float fr = w - (float)iw;
        gfx_fill_rect(cx - (float)iw, cy + (float)dy, (float)(iw * 2), 1.0f, gfx_rgba(0, 0, 0, alpha));
        if (fr > 0.06f) {
            unsigned int ec = gfx_rgba(0, 0, 0, (uint8_t)(alpha * fr + 0.5f));
            gfx_fill_rect(cx - (float)iw - 1.0f, cy + (float)dy, 1.0f, 1.0f, ec);
            gfx_fill_rect(cx + (float)iw, cy + (float)dy, 1.0f, 1.0f, ec);
        }
    }
}
static void xg_smooth_ring(float cx, float cy, int R, unsigned int col) {
    float r_in = (float)(R - 2);
    if (r_in < 2.0f) r_in = 2.0f;
    ui_mf_outline(cx - r_in, cy - r_in, r_in * 2.0f, r_in * 2.0f, (int)r_in, col, 2, 0);
}
static void draw_xg_row_header_and_clock(void) {
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int c_tab = gfx_rgba(188, 193, 190, 255);
    unsigned int acc   = ui_xbox_hl(255);
    float cy = 55.0f;
    vita2d_texture *av = g_ui_assets.xish_avatar ? g_ui_assets.xish_avatar : g_ui_assets.user_circle;
    if (av) gfx_draw_image_scaled(av, 52.0f, cy - 14.0f, 28.0f, 28.0f, white);
    gfx_draw_text_clipped(90.0f, cy - 15.0f, 220.0f, 15, white,
                          g_app.cfg.username[0] ? g_app.cfg.username : "Player");
    float ccx = 95.0f, ccy = cy + 9.0f;
    unsigned int coin_o = gfx_rgba(226, 176, 38, 255);
    unsigned int coin_i = gfx_rgba(255, 217, 96, 255);
    for (int dy = -5; dy <= 5; dy++) {
        int w = (int)floorf(sqrtf(fmaxf(0.0f, 25.0f - (float)(dy * dy))) + 0.5f);
        gfx_fill_rect(ccx - w, ccy + dy, (float)(w * 2 + 1), 1.0f, coin_o);
    }
    for (int dy = -2; dy <= 2; dy++) {
        int w = (int)floorf(sqrtf(fmaxf(0.0f, 6.0f - (float)(dy * dy))) + 0.5f);
        gfx_fill_rect(ccx - w, ccy + dy, (float)(w * 2 + 1), 1.0f, coin_i);
    }
    char gcnt[16];
    snprintf(gcnt, sizeof(gcnt), "%d", g_app.all_games.count);
    gfx_draw_text(105.0f, cy + 1.0f, 14, white, gcnt);
    const char *labels[6] = {
        lang_get(LK_Library),
        lang_get(LK_Store),
        lang_get(LK_Files),
        lang_get(LK_Media),
        lang_get(LK_Search),
        lang_get(LK_Settings)
    };
    vita2d_texture *icons[6] = {
        g_ui_assets.xish_lib,
        g_ui_assets.xish_grid,
        g_ui_assets.fb_folder_closed,
        NULL,
        g_ui_assets.xish_search,
        g_ui_assets.xish_gear
    };
    int on_i = g_ui.xg_strip_focus ? g_ui.xg_strip_sel : 0;
    static float s_xg_strip_cx = -1000.0f;
    if (on_i >= 1 && on_i <= 6) {
        float tgt_cx = 480.0f + ((float)on_i - 3.5f) * 56.0f;
        if (s_xg_strip_cx < 0.0f) s_xg_strip_cx = tgt_cx;
        else {
            float d = tgt_cx - s_xg_strip_cx;
            s_xg_strip_cx = (fabsf(d) < 0.5f) ? tgt_cx : (s_xg_strip_cx + d * 0.42f);
        }
        xg_smooth_disc(s_xg_strip_cx, cy, 24, 110);
        xg_smooth_ring(s_xg_strip_cx, cy, 26, acc);
    } else {
        s_xg_strip_cx = -1000.0f;
    }
    for (int i = 1; i <= 6; i++) {
        float cx = 480.0f + ((float)i - 3.5f) * 56.0f;
        bool on = (i == on_i);
        float sz = on ? 30.0f : 26.0f;
        if (i == 4) {
            ui_draw_media_icon(cx, cy, on ? 28.0f : 24.0f, on ? white : c_tab);
        } else if (icons[i - 1]) {
            gfx_draw_image_scaled(icons[i - 1], cx - floorf(sz * 0.5f), cy - floorf(sz * 0.5f), sz, sz, on ? white : c_tab);
        }
        if (on) {
            int lw = gfx_text_width(labels[i - 1], 14);
            gfx_draw_text(cx - (float)(lw / 2), cy + 29.0f, 14, white, labels[i - 1]);
        }
        s_strip_hits[i - 1] = (UiHitRect){(int)(cx - 28), (int)(cy - 28), (int)(cx + 28), (int)(cy + 50), i};
    }
    int y, m, d, hh, mm, ss;
    sys_get_datetime(&y, &m, &d, &hh, &mm, &ss);
    char tstr[16];
    const char *ampm = NULL;
    if (g_app.cfg.setTime == 0) {
        snprintf(tstr, sizeof(tstr), "%02d:%02d", hh, mm);
    } else {
        ampm = (hh < 12) ? "am" : "pm";
        int h12 = hh % 12;
        if (h12 == 0) h12 = 12;
        snprintf(tstr, sizeof(tstr), "%02d:%02d", h12, mm);
    }
    int tw = gfx_text_width(tstr, 17);
    int amw = ampm ? (5 + gfx_text_width(ampm, 17)) : 0;
    float tx = 908.0f - (float)tw - (float)amw;
    gfx_draw_text(tx, 44.0f, 17, white, tstr);
    if (ampm) gfx_draw_text(tx + (float)tw + 5.0f, 44.0f, 17, white, ampm);
    float left = tx;
    if (sys_get_model() != 2 && g_ui_assets.bat_deck) {
        float bx = tx - 14.0f - 40.0f;
        float by = 46.0f;
        int life = sys_get_battery_percent();
        gfx_draw_image(g_ui_assets.bat_deck, bx, by);
        unsigned int fc = sys_is_battery_charging() ? gfx_rgba(80, 220, 100, 170) : gfx_rgba(255, 255, 255, 90);
        if (life > 0) gfx_fill_rect(bx + 4, by + 4, 28.0f * (float)life / 100.0f, 10.0f, fc);
        char bt[8]; snprintf(bt, sizeof(bt), "%d", life);
        int bw = gfx_text_width(bt, 13);
        float btx = floorf(bx + 18.0f - (float)bw * 0.5f + 0.5f);
        float bty = floorf(by + 9.0f - 0.66f * 13.0f + 0.5f);
        unsigned int blk = gfx_rgba(0, 0, 0, 255);
        gfx_draw_text(btx - 1, bty, 13, blk, bt); gfx_draw_text(btx + 1, bty, 13, blk, bt);
        gfx_draw_text(btx, bty - 1, 13, blk, bt); gfx_draw_text(btx, bty + 1, 13, blk, bt);
        gfx_draw_text(btx, bty, 13, white, bt);
        left = bx;
    }
    if (net_is_wifi_enabled() && g_ui_assets.wifi_deck) {
        gfx_draw_image(g_ui_assets.wifi_deck, left - 14.0f - 20.0f, 45.0f);
    }
}
static void draw_xbox_jump_pill(float x, float y) {
    const char *label = lang_get(LK_JUMP_BACK_IN);
    float w = (float)gfx_text_width(label, 14) + 16.0f;
    ui_ps5_round_rect(x, y, x + w, y + 22.0f, 11, gfx_rgba(0, 0, 0, 175));
    gfx_draw_text(x + 8.0f, y + 2.0f, 14, gfx_rgba(255, 255, 255, 255), label);
}
static void draw_xbox_wide_gradient(float x, float y, float w) {
    if (g_ui_assets.sh_wg_l) gfx_draw_image(g_ui_assets.sh_wg_l, x, y);
    if (g_ui_assets.sh_wg_r) gfx_draw_image(g_ui_assets.sh_wg_r, x + w - 66.0f, y);
}
static void draw_xbox_recent(void) {
    int n = g_app.recently_played.count;
    if (n > XB_RECENT_N) n = XB_RECENT_N;
    if (g_ui.xbox_rsel > n) g_ui.xbox_rsel = n > 0 ? n : 1;
    if (g_ui.xbox_focus == 1 && n == 0) g_ui.xbox_focus = 0;
    g_ui.recent_hit_count = 0;
    if (n == 0) {
        gfx_draw_text(XB_LEFT, XB_RY + 34.0f, 14, gfx_rgba(190, 190, 200, 255), lang_get(LK_No_recent_games));
        draw_xbox_jump_pill(XB_LEFT, XB_RY);
        return;
    }
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    for (int i = 0; i < n; i++) {
        const GameEntry *rg = &g_app.recently_played.items[i];
        float cx = floorf(XB_LEFT + (float)i * (XB_RWW + XB_RWGAP) + 0.5f);
        if (cx + XB_RWW > 0.0f && cx < SCREEN_W) {
            bool sel = (g_ui.xbox_focus == 1 && g_ui.xbox_rsel == i + 1);
            int cr = ui_cover_radius(XB_RWW, XB_RWH);
            if (sel) {
                float ox = cx, oy = XB_RY, ow = XB_RWW, oh = XB_RWH;
                if (input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) {
                    float dx = ow * 0.015f, dy = oh * 0.015f;
                    ox += dx; oy += dy; ow -= 2.0f * dx; oh -= 2.0f * dy;
                }
                ui_mf_cover_outline(ox, oy, ow, oh, cr, ui_xbox_hl(255), 3, 3);
            } else {
                ui_ps5_round_rect(cx - 1, XB_RY - 1, cx + XB_RWW + 1, XB_RY + XB_RWH + 1, cr + 1, gfx_rgba(0, 0, 0, 90));
            }
            const char *rcp = ui_game_cover_path(rg, 2);
            vita2d_texture *cov = rcp[0] ? async_tex_request(rcp) : NULL;
            if (cov) ui_draw_cover_rounded_game(rg, cov, cx, XB_RY, XB_RWW, XB_RWH, 1, cr, true, ART_CROP_SQUARE, white);
            else ui_draw_skeleton_cover(cx, XB_RY, XB_RWW, XB_RWH, cr, 1.0f);
            if (sel) ui_draw_fav_pill(cx, XB_RY, XB_RWW, XB_RWH, rg, 255, "tr");
            ui_draw_new_badge(cx, XB_RY, XB_RWW, XB_RWH, rg, 1.0f);
            draw_xbox_wide_gradient(cx, XB_RY + XB_RWH - 40.0f, XB_RWW);
            gfx_draw_text_clipped(cx + 10.0f, XB_RY + XB_RWH - 25.0f, XB_RWW - 20.0f, 15, white, rg->apptitle);
            if (i == 0) draw_xbox_jump_pill(cx + 8.0f, XB_RY + 8.0f);
            g_ui.recent_hits[g_ui.recent_hit_count++] = (UiHitRect){(int)cx, (int)XB_RY, (int)(cx + XB_RWW), (int)(XB_RY + XB_RWH), i + 1};
        }
    }
}
#define XB_CATL_Y    512.0f
#define XB_CATL_KW   14.0f
static void xish_cat_label(char *out, int cap, int *out_w) {
    const char *label = cat_get_label(g_app.current_category);
    gfx_fit_text(out, cap, label, 16, 220.0f);
    if (out_w) *out_w = gfx_text_width(out, 16);
}
static float xish_cat_block_right(void) {
    char lbl[64];
    int lw = 0;
    xish_cat_label(lbl, sizeof(lbl), &lw);
    return XB_LEFT + XB_CATL_KW + 10.0f + (float)lw + 10.0f + XB_CATL_KW + 12.0f;
}
static void draw_xbox_cats(void) {
    static UiGridTab s_tabs[64];
    static int s_ntabs = 0;
    static uint32_t s_tabs_rev = 0xFFFFFFFFu;
    static uint32_t s_tabs_col_sig = 0xFFFFFFFFu;
    uint32_t col_sig = (uint32_t)g_app.collection_count;
    for (int i = 0; i < g_app.collection_count; i++) {
        col_sig = col_sig * 31u + (uint32_t)(g_app.collections[i].games.count > 0 ? 1u : 0u);
    }
    if (s_tabs_rev != g_tab_vis_rev || s_tabs_col_sig != col_sig) {
        s_ntabs = ui_carousel_get_tabs(s_tabs, 64);
        s_tabs_rev = g_tab_vis_rev;
        s_tabs_col_sig = col_sig;
    }
    UiGridTab *tabs = s_tabs;
    int n = s_ntabs;
    g_ui.cat_hit_count = 0;
    int cur = 0;
    for (int i = 0; i < n; i++) {
        if (tabs[i].showcat == g_app.current_category) { cur = i; break; }
    }
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    char lbl[64];
    int lw = 0;
    xish_cat_label(lbl, sizeof(lbl), &lw);
    float y  = XB_CATL_Y;
    float lx = XB_LEFT + XB_CATL_KW + 10.0f;
    float rx = lx + (float)lw + 10.0f;
    if (g_ui_assets.cat_l) gfx_draw_image_scaled(g_ui_assets.cat_l, XB_LEFT, y + 1.0f, XB_CATL_KW, 14.0f, white);
    if (g_ui_assets.cat_r) gfx_draw_image_scaled(g_ui_assets.cat_r, rx, y + 1.0f, XB_CATL_KW, 14.0f, white);
    if (n > 1) {
        int prev_c = tabs[(cur - 1 + n) % n].showcat;
        int next_c = tabs[(cur + 1) % n].showcat;
        g_ui.cat_hits[g_ui.cat_hit_count++] = (UiHitRect){(int)(XB_LEFT - 6), (int)(y - 6), (int)(XB_LEFT + XB_CATL_KW + 6), (int)(y + 22), prev_c};
        g_ui.cat_hits[g_ui.cat_hit_count++] = (UiHitRect){(int)(rx - 6), (int)(y - 6), (int)(rx + XB_CATL_KW + 6), (int)(y + 22), next_c};
    }
    gfx_draw_text(lx, y, 16, white, lbl);
    gfx_fill_rect(lx, y + 21.0f, fmaxf((float)lw, 12.0f), 2.0f, ui_xbox_accent(255));
    if (g_ui.cat_hit_count < 64) {
        g_ui.cat_hits[g_ui.cat_hit_count++] = (UiHitRect){(int)(lx - 4), (int)(y - 6), (int)(lx + (float)lw + 4), (int)(y + 24), g_app.current_category};
    }
}
static void draw_xbox_hints(bool row_active) {
    struct { vita2d_texture *ic; const char *lbl; int slot; } acts[3] = {
        { g_ui_assets.btn_x,        lang_get(LK_Launch),  1 },
        { g_ui_assets.btn_triangle, lang_get(LK_Details), 2 },
        { g_ui_assets.btn_o,        lang_get(LK_View),    4 }
    };
    int w[3], tot = 0;
    for (int i = 0; i < 3; i++) {
        w[i] = 20 + 6 + gfx_text_width(acts[i].lbl, 14);
        tot += w[i];
    }
    tot += 18 * 2;
    float bx = 908.0f - (float)tot;
    s_hint_left = bx;
    float cy = XB_INFO_CY;
    unsigned int col = row_active ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(190, 190, 200, 255);
    for (int i = 0; i < 3; i++) {
        bool hp = ui_hint_is_pressed(acts[i].ic);
        float hsc = hp ? 0.97f : 1.0f;
        float hdy = hp ? 1.0f : 0.0f;
        if (acts[i].ic) {
            float isz = 20.0f * hsc;
            float ioff = (20.0f - isz) * 0.5f;
            gfx_draw_image_scaled(acts[i].ic, bx + ioff, cy - 10.0f + ioff + hdy, isz, isz, gfx_rgba(255, 255, 255, 255));
        }
        gfx_draw_text(bx + 26.0f, cy - 9.0f + hdy, 14, col, acts[i].lbl);
        g_ui.pill_hits[acts[i].slot] = (UiHitRect){(int)(bx - 4), (int)(cy - 16), (int)(bx + w[i] + 4), (int)(cy + 16), acts[i].slot};
        bx += (float)w[i] + 18.0f;
    }
}
static vita2d_texture *s_xmask = NULL;
#define XM_N 512
static void xish_mask_build(void) {
    s_xmask = vita2d_create_empty_texture_format(XM_N, XM_N, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
    if (!s_xmask) return;
    vita2d_texture_set_filters(s_xmask, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    uint8_t *dst = (uint8_t *)vita2d_texture_get_datap(s_xmask);
    uint32_t stride = vita2d_texture_get_stride(s_xmask);
    for (int y = 0; y < XM_N; y++) {
        uint8_t *o = dst + (size_t)y * stride;
        float dy = (float)y + 0.5f - XM_N * 0.5f;
        for (int x = 0; x < XM_N; x++) {
            float dx = (float)x + 0.5f - XM_N * 0.5f;
            float d = sqrtf(dx * dx + dy * dy);
            float c = (XM_N * 0.5f) - d + 0.5f;
            if (c < 0.0f) c = 0.0f; else if (c > 1.0f) c = 1.0f;
            o[x * 4 + 0] = 16; o[x * 4 + 1] = 124; o[x * 4 + 2] = 16;
            o[x * 4 + 3] = (uint8_t)(255.0f * (1.0f - c) + 0.5f);
        }
    }
}
static void draw_xish_veil(void) {
    if (g_app.cfg.ps5ViewStyle != VIEW_XISH || g_ui.xish_veil_t <= 0.0f) return;
    g_ui.xish_veil_t -= 0.021f;
    if (g_ui.xish_veil_t <= 0.0f) { g_ui.xish_veil_t = 0.0f; ui_free_mask(&s_xmask); return; }
    float t = 1.0f - g_ui.xish_veil_t;
    float e = t * t * (3.0f - 2.0f * t);
    const float r0 = 24.0f, r1 = 1300.0f;
    float r = r0 * powf(r1 / r0, e);
    float side = r * 2.0f;
    float cx = SCREEN_W * 0.5f + e * (0.5f - 125.0f / 256.0f) * side;
    float cy = SCREEN_H * 0.5f + e * (0.5f - 74.0f / 256.0f) * side;
    unsigned int green = gfx_rgba(16, 124, 16, 255);
    if (!s_xmask) xish_mask_build();
    if (!s_xmask) { gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, green); return; }
    ui_draw_zoom_tex(s_xmask, cx - r, cy - r, side / (float)XM_N, green, true);
    if (g_ui_assets.xish_logo) {
        int tw = (int)vita2d_texture_get_width(g_ui_assets.xish_logo);
        if (tw > 0) ui_draw_zoom_tex(g_ui_assets.xish_logo, cx - r, cy - r, side / (float)tw, 0, false);
    }
}
void view_xish_draw(void) {
    ui_common_begin_frame();
    const GameList *def = &g_app.active_view_list;
    int total = def->count;
    int p = (total > 0) ? (g_app.selected_index + 1) : 1;
    if (!g_app.cfg.xishShowRecent) g_ui.xbox_focus = 0;
    const GameEntry *focused = NULL;
    if (g_ui.xbox_focus == 1 && g_ui.xbox_rsel >= 1 && g_ui.xbox_rsel <= g_app.recently_played.count) {
        focused = &g_app.recently_played.items[g_ui.xbox_rsel - 1];
    } else if (total > 0 && g_app.selected_index >= 0 && g_app.selected_index < total) {
        focused = &def->items[g_app.selected_index];
    }
    ui_draw_background(focused, 0.0f);
    if (g_ui.grid_mode) {
        ui_grid_draw(def);
        return;
    }
    gfx_draw_gradient_v(0.0f, 0.0f, SCREEN_W, 100.0f,
                        gfx_rgba(0, 0, 0, 200), gfx_rgba(0, 0, 0, 0));
    gfx_draw_gradient_v(0.0f, SCREEN_H - 104.0f, SCREEN_W, 104.0f,
                        gfx_rgba(0, 0, 0, 0), gfx_rgba(0, 0, 0, 225));
    if (total < 1) {
        draw_xg_row_header_and_clock();
        if (g_app.cfg.xishShowRecent) draw_xbox_recent();
        else g_ui.recent_hit_count = 0;
        draw_xbox_cats();
        if (g_app.cfg.xishShowFooterHints) draw_xbox_hints(false);
        else {
            memset(&g_ui.pill_hits[1], 0, sizeof(g_ui.pill_hits[1]));
            memset(&g_ui.pill_hits[2], 0, sizeof(g_ui.pill_hits[2]));
            memset(&g_ui.pill_hits[4], 0, sizeof(g_ui.pill_hits[4]));
            s_hint_left = 908.0f;
        }
        return;
    }
    bool xb_finite = (total <= 5);
    int hmax = xb_finite ? (total - 1) : ((total - 2 < XB_HMAX) ? (total - 2 < 0 ? 0 : total - 2) : XB_HMAX);
    if (!xb_finite) ui_fling_tick(total);
    if (xb_finite) {
        g_ui.scroll = 1.0f;
        g_ui.target = 1.0f;
        g_ui.xbox_hoff = (float)(p - 1);
        if (g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total) {
            g_ui.xbox_ha = g_ui.xbox_hoff;
            g_ui.scroll_cat = g_app.current_category;
            g_ui.scroll_total = total;
            g_ui.settle = 0;
        } else if (p != g_ui.prev_p) {
            g_ui.settle = 0;
        } else {
            g_ui.settle++;
        }
        g_ui.prev_p = p;
    } else if (g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total || g_ui.scroll < 0.5f) {
        g_ui.scroll = (float)p;
        g_ui.target = (float)p;
        g_ui.prev_p = p;
        g_ui.scroll_cat = g_app.current_category;
        g_ui.scroll_total = total;
        g_ui.xbox_hoff = 0.0f;
        g_ui.xbox_ha = 0.0f;
    } else {
        if (p != g_ui.prev_p) {
            int dd = p - g_ui.prev_p;
            if (dd > total / 2) dd -= total;
            else if (dd < -total / 2) dd += total;
            g_ui.target += (float)dd;
            g_ui.prev_p = p;
            g_ui.settle = 0;
        } else {
            g_ui.settle++;
        }
        if ((int)g_ui.xbox_hoff > hmax) {
            g_ui.target += g_ui.xbox_hoff - (float)hmax;
            g_ui.xbox_hoff = (float)hmax;
        }
        float dist = g_ui.target - g_ui.scroll;
        if (g_ui.fling.active) g_ui.scroll += dist * 0.22f;
        else if (fabsf(dist) < 0.01f || fabsf(dist) > 12.0f) g_ui.scroll = g_ui.target;
        else g_ui.scroll += dist * 0.25f;
    }
    float hd = g_ui.xbox_hoff - g_ui.xbox_ha;
    if (fabsf(hd) < 0.01f) g_ui.xbox_ha = g_ui.xbox_hoff;
    else g_ui.xbox_ha += hd * 0.25f;
    float s = g_ui.scroll;
    float hs = s + g_ui.xbox_ha;
    typedef struct {
        int idx, l;
        float d, t, w, h, x, y;
        vita2d_texture *icon;
    } XbTile;
    XbTile tiles[14];
    int ntiles = 0;
    int shape = g_app.cfg.viewCoverShape[VIEW_XISH];
    int base = xb_finite ? 1 : (int)floorf(s);
    int kmax = xb_finite ? (total - 1) : 11;
    int limit = xb_finite ? (total - 1) : ((total == 1) ? 0 : ((total - 1 < 10) ? (total - 1) : 10));
    for (int k = 0; k <= kmax && ntiles < 14; k++) {
        int idx = base + k;
        float d = (float)idx - s;
        if (xb_finite ? (idx >= 1 && idx <= total) : (d > -1.0f && d <= (float)limit)) {
            int l = xb_finite ? idx : (((idx - 1) % total + total) % total + 1);
            const GameEntry *g = &def->items[l - 1];
            float t = fmaxf(0.0f, 1.0f - fabsf((float)idx - hs));
            float h = XB_SM + (XB_LS - XB_SM) * t;
            const char *cp = ui_game_cover_path(g, shape);
            vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
            float ratio = 1.0f;
            if (shape == 1) ratio = 0.875f;
            else if (shape == 0 && cov) {
                int iw = (int)vita2d_texture_get_width(cov);
                int ih = (int)vita2d_texture_get_height(cov);
                if (iw > 0 && ih > 0) ratio = fmaxf(0.65f, fminf(1.4f, (float)iw / (float)ih));
            }
            tiles[ntiles++] = (XbTile){idx, l, d, t, floorf(h * ratio + 0.5f), floorf(h + 0.5f), 0.0f, 0.0f, cov};
        }
    }
    XbTile vis[14];
    int nvis = 0;
    for (int j = 0; j < ntiles; j++) {
        XbTile *it = &tiles[j];
        float ga = XB_TGAP + 4.0f * fmaxf(it->t, (j + 1 < ntiles) ? tiles[j + 1].t : 0.0f);
        if (j == 0) {
            it->x = XB_LEFT + it->d * (it->w + ga + 30.0f);
        } else if (j == 1) {
            float ga0 = XB_TGAP + 4.0f * fmaxf(tiles[0].t, it->t);
            it->x = XB_LEFT + it->d * (tiles[0].w + ga0);
            if (tiles[0].d >= 0.0f) it->x = tiles[0].x + tiles[0].w + ga0;
        } else {
            float gap_p = XB_TGAP + 4.0f * fmaxf(tiles[j - 1].t, it->t);
            it->x = tiles[j - 1].x + tiles[j - 1].w + gap_p;
        }
        it->x = floorf(it->x + 0.5f);
        float boty = g_app.cfg.xishShowRecent ? XB_BOTY : 478.0f;
        it->y = boty - it->h;
        if (it->x < SCREEN_W && it->x + it->w > 0.0f) vis[nvis++] = *it;
    }
    for (int i = 0; i < nvis - 1; i++) {
        for (int j = i + 1; j < nvis; j++) {
            if (vis[j].t < vis[i].t) { XbTile tmp = vis[i]; vis[i] = vis[j]; vis[j] = tmp; }
        }
    }
    bool row_active = (g_ui.xbox_focus == 0 && !g_ui.xg_strip_focus);
    bool has_sel_ol = false;
    float sel_ox = 0, sel_oy = 0, sel_ow = 0, sel_oh = 0;
    int sel_cr = 0, sel_bw = 0;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    g_ui.tile_hit_count = 0;
    for (int i = 0; i < nvis; i++) {
        XbTile *it = &vis[i];
        const GameEntry *g = &def->items[it->l - 1];
        float ix = it->x, iy = it->y, dw = it->w, dh = it->h;
        if (it->icon) {
            ui_cover_shape_bounds(it->x, it->y, it->w, it->h,
                                  (int)vita2d_texture_get_width(it->icon),
                                  (int)vita2d_texture_get_height(it->icon),
                                  shape, &ix, &iy, &dw, &dh);
        }
        int bw = (int)floorf(3.0f * it->t + 0.5f);
        if (bw > 0 && row_active) {
            float csc = ui_press_scale(true);
            if (csc < 1.0f) {
                float dx = dw * (1.0f - csc) * 0.5f, dy = dh * (1.0f - csc) * 0.5f;
                ix += dx; iy += dy; dw -= 2.0f * dx; dh -= 2.0f * dy;
            }
        }
        int cr = ui_cover_radius(dw, dh);
        if (bw > 0) {
            if (it->l == g_app.selected_index + 1) {
                has_sel_ol = true;
                sel_ox = ix; sel_oy = iy; sel_ow = dw; sel_oh = dh;
                sel_cr = cr; sel_bw = bw;
            }
        } else {
            ui_ps5_round_rect(ix - 1, iy - 1, ix + dw + 1, iy + dh + 1, cr + 1, gfx_rgba(0, 0, 0, 90));
        }
        if (it->icon) {
            ui_draw_cover_rounded_game(g, it->icon, it->x, it->y, it->w, it->h, shape, cr, !(it->t > 0.85f && !g_ui.fling.active), -1, white);
        } else {
            ui_draw_skeleton_cover(ix, iy, dw, dh, cr, 1.0f);
        }
        if (row_active && it->t >= 0.5f) {
            ui_draw_fav_pill(ix, iy, dw, dh, g, (it->t >= 0.99f) ? 255 : (uint8_t)(255.0f * it->t), "tr");
        }
        ui_draw_new_badge(ix, iy, dw, dh, g, 1.0f);
        if (it->t > 0.9f) {
            float bh = 46.0f, by = iy + dh - bh;
            xbox_bottom_round_rect(ix, by, ix + dw, iy + dh, cr, gfx_rgba(0, 0, 0, 190));
            char l1[128], l2[128];
            int nlines = gfx_wrap2(g->apptitle, 18, dw - 16.0f, l1, sizeof(l1), l2, sizeof(l2));
            if (nlines <= 1) {
                gfx_draw_text(ix + 8.0f, by + 13.0f, 18, white, l1);
            } else {
                gfx_draw_text(ix + 8.0f, by + 3.0f, 18, white, l1);
                gfx_draw_text(ix + 8.0f, by + 23.0f, 18, white, l2);
            }
        }
        if (g_ui.tile_hit_count < 32) {
            g_ui.tile_hits[g_ui.tile_hit_count++] = (UiHitRect){(int)ix, (int)iy, (int)(ix + dw), (int)(iy + dh), it->idx};
        }
    }
    if (has_sel_ol) {
        if (row_active) ui_draw_cover_shine(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, 1.0f);
        ui_mf_cover_outline(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, ui_xbox_hl(row_active ? 255 : 120), sel_bw, sel_bw);
    }
    if (g_app.cfg.xishShowFooterHints) {
        draw_xbox_hints(row_active);
    } else {
        memset(&g_ui.pill_hits[1], 0, sizeof(g_ui.pill_hits[1]));
        memset(&g_ui.pill_hits[2], 0, sizeof(g_ui.pill_hits[2]));
        memset(&g_ui.pill_hits[4], 0, sizeof(g_ui.pill_hits[4]));
        s_hint_left = 908.0f;
    }
    const GameEntry *shown = focused ? focused : &def->items[p - 1];
    bool has_pt = false;
    if (s_xb_pt_name[0] && strcmp(s_xb_pt_name, shown->name) == 0) {
        has_pt = s_xb_pt_ok;
    } else if (g_ui.settle >= 10) {
        snprintf(s_xb_pt_name, sizeof(s_xb_pt_name), "%s", shown->name);
        s_xb_pt_ok = plugin_get_playtime(shown->name, s_xb_pt_str, sizeof(s_xb_pt_str)) && s_xb_pt_str[0];
        has_pt = s_xb_pt_ok;
    }
    char info[384];
    if (g_ui.xbox_focus == 1) {
        snprintf(info, sizeof(info), "%s | %s%s%s | %s",
                 shown->apptitle, shown->name,
                 has_pt ? " | Playtime " : "", has_pt ? s_xb_pt_str : "",
                 lang_get(LK_Recently_Played));
    } else {
        char cnt_part[32] = "";
        if (g_app.cfg.xishShowGameCount) {
            snprintf(cnt_part, sizeof(cnt_part), " | %d / %d", p, total);
        }
        snprintf(info, sizeof(info), "%s | %s%s%s | %s%s",
                 shown->apptitle, shown->name,
                 has_pt ? " | Playtime " : "", has_pt ? s_xb_pt_str : "",
                 xb_cached_size(shown), cnt_part);
    }
    if (config_show_info_get(shown)) {
        float info_x = xish_cat_block_right();
        float info_w = fmaxf(160.0f, s_hint_left - info_x - 18.0f);
        gfx_draw_text_clipped(info_x, XB_INFO_Y2, info_w, 14, gfx_rgba(190, 190, 200, 255), info);
    }
    if (g_app.cfg.xishShowRecent) {
        draw_xbox_recent();
    } else {
        g_ui.recent_hit_count = 0;
    }
    draw_xbox_cats();
    draw_xg_row_header_and_clock();
    draw_xish_veil();
}
static void xbox_nav(int dir) {
    int total = g_app.active_view_list.count;
    if (total < 1) return;
    int p = g_app.selected_index + 1;
    int np = p + dir;
    if (np > total) np = 1;
    else if (np < 1) np = total;
    if (total <= 5) {
        g_ui.target = 1.0f;
        g_ui.xbox_hoff = (float)(np - 1);
    } else {
        int hmax = (total - 2 < XB_HMAX) ? (total - 2 < 0 ? 0 : total - 2) : XB_HMAX;
        int nh = (int)g_ui.xbox_hoff + dir;
        if (nh >= 0 && nh <= hmax) g_ui.xbox_hoff = (float)nh;
        else g_ui.target += (float)dir;
    }
    g_app.selected_index = np - 1;
    g_ui.prev_p = np;
    g_ui.settle = 0;
}
static void activate_strip(int i) {
    if (i == 1) {
        g_ui.xg_strip_focus = false;
        ui_grid_toggle_layout(true);
    } else if (i == 2) {
        ui_launch_default_app_at("store",
            (float)s_strip_hits[1].x0, (float)s_strip_hits[1].y0,
            (float)s_strip_hits[1].x1, (float)s_strip_hits[1].y1, false);
    } else if (i == 3) {
        ui_launch_default_app_at("files",
            (float)s_strip_hits[2].x0, (float)s_strip_hits[2].y0,
            (float)s_strip_hits[2].x1, (float)s_strip_hits[2].y1, false);
    } else if (i == 4) {
        ui_launch_default_app_at("media",
            (float)s_strip_hits[3].x0, (float)s_strip_hits[3].y0,
            (float)s_strip_hits[3].x1, (float)s_strip_hits[3].y1, false);
    } else if (i == 5) {
        ui_open_search();
    } else if (i == 6) {
        g_app.show_menu = 2;
        audio_play_deck_modal(true);
    }
}
void view_xish_update(void) {
    if (g_ui.grid_mode) {
        ui_grid_update_input();
        return;
    }
    if (input_pressed(SCE_CTRL_START))  { audio_play_deck_modal(true); g_app.show_menu = 2; return; }
    if (input_pressed(SCE_CTRL_SELECT)) { ui_open_search(); return; }
    if (input_pressed(SCE_CTRL_SQUARE)) { ui_step_category(input_held(SCE_CTRL_DOWN) ? -1 : 1); return; }
    if (input_cancel_pressed() && ui_clear_search()) return;
    if (input_cancel_pressed()) { ui_grid_toggle_layout(false); return; }
    const GameList *def = &g_app.active_view_list;
    int total = def->count;
    int rec_n = g_app.cfg.xishShowRecent ? g_app.recently_played.count : 0;
    if (rec_n > XB_RECENT_N) rec_n = XB_RECENT_N;
    if (!g_app.cfg.xishShowRecent) g_ui.xbox_focus = 0;
    if (g_ui.xg_strip_focus) {
        if (input_pressed(SCE_CTRL_LEFT)) {
            g_ui.xg_strip_sel--;
            if (g_ui.xg_strip_sel < 1) g_ui.xg_strip_sel = 6;
            audio_play_click();
        } else if (input_pressed(SCE_CTRL_RIGHT)) {
            g_ui.xg_strip_sel++;
            if (g_ui.xg_strip_sel > 6) g_ui.xg_strip_sel = 1;
            audio_play_click();
        } else if (input_pressed(SCE_CTRL_DOWN)) {
            g_ui.xg_strip_focus = false;
            audio_play_click();
        } else if (input_accept_pressed()) {
            activate_strip(g_ui.xg_strip_sel);
        }
        return;
    }
    const InputState *in = input_get();
    if (in->touch_just_pressed) {
        g_ui.touch_down = true;
        g_ui.touch_sx = (float)in->touch_x; g_ui.touch_sy = (float)in->touch_y;
        g_ui.touch_lx = (float)in->touch_x; g_ui.touch_ly = (float)in->touch_y;
        g_ui.touch_vx = 0.0f; g_ui.touch_moved = false; g_ui.touch_mode = 0;
        g_ui.fling.active = false;
    } else if (in->touch_down && g_ui.touch_down) {
        float px = (float)in->touch_x, py = (float)in->touch_y;
        float sdx = px - g_ui.touch_lx;
        g_ui.touch_lx = px; g_ui.touch_ly = py;
        g_ui.touch_vx = g_ui.touch_vx * 0.45f + sdx * 0.55f;
        float dx = px - g_ui.touch_sx, dy = py - g_ui.touch_sy;
        if (fabsf(dx) > 40.0f || fabsf(dy) > 40.0f) g_ui.touch_moved = true;
        if (g_ui.touch_mode == 0 && g_ui.touch_moved) g_ui.touch_mode = (fabsf(dy) > fabsf(dx)) ? 2 : 1;
        if (g_ui.touch_mode == 1 && g_ui.xbox_focus == 0 && total > 0) {
            float step_dx = px - g_ui.touch_sx;
            if (fabsf(step_dx) >= 110.0f) {
                int dir = (step_dx > 0.0f) ? -1 : 1;
                g_ui.touch_sx = px;
                xbox_nav(dir);
                audio_play_click();
            }
        }
    } else if (in->touch_just_released && g_ui.touch_down) {
        if (total > 5) ui_fling_release(VIEW_XISH, g_ui.xbox_focus);
        g_ui.touch_down = false;
        if (!g_ui.touch_moved) {
            float tx = g_ui.touch_sx, ty = g_ui.touch_sy;
            for (int i = 0; i < 6; i++) {
                if (hit_rect(&s_strip_hits[i], tx, ty)) {
                    g_ui.xg_strip_sel = i + 1;
                    activate_strip(i + 1);
                    return;
                }
            }
            for (int i = 0; i < g_ui.cat_hit_count; i++) {
                if (hit_rect(&g_ui.cat_hits[i], tx, ty)) {
                    ui_select_category(g_ui.cat_hits[i].val);
                    audio_play_click();
                    return;
                }
            }
            if (hit_rect(&g_ui.pill_hits[1], tx, ty)) {
                if (g_ui.xbox_focus == 1) launch_or_details_rec(g_ui.xbox_rsel, false);
                else if (total > 0) { audio_play_ps_click(); launcher_launch_game(&def->items[g_app.selected_index]); }
                return;
            }
            if (hit_rect(&g_ui.pill_hits[2], tx, ty)) {
                if (g_ui.xbox_focus == 1) launch_or_details_rec(g_ui.xbox_rsel, true);
                else if (total > 0) { audio_play_deck_modal(true); g_app.show_menu = 1; }
                return;
            }
            if (hit_rect(&g_ui.pill_hits[4], tx, ty)) { ui_grid_toggle_layout(false); return; }
            for (int i = 0; i < g_ui.recent_hit_count; i++) {
                if (hit_rect(&g_ui.recent_hits[i], tx, ty)) {
                    int ri = g_ui.recent_hits[i].val;
                    bool was = (g_ui.xbox_focus == 1 && g_ui.xbox_rsel == ri);
                    g_ui.xbox_focus = 1; g_ui.xbox_rsel = ri;
                    if (was) launch_or_details_rec(ri, false);
                    else audio_play_click();
                    return;
                }
            }
            for (int i = 0; i < g_ui.tile_hit_count; i++) {
                if (hit_rect(&g_ui.tile_hits[i], tx, ty)) {
                    int tidx = g_ui.tile_hits[i].val;
                    if (total <= 0) return;
                    int l = ((tidx - 1) % total + total) % total;
                    if (l < 0 || l >= total) return;
                    g_ui.xbox_focus = 0;
                    if (l == g_app.selected_index) {
                        audio_play_ps_click();
                        launcher_launch_game(&def->items[l]);
                    } else {
                        if (total <= 5) {
                            g_ui.target = 1.0f;
                            g_ui.xbox_hoff = (float)l;
                        } else {
                            int hmax = (total - 2 < XB_HMAX) ? (total - 2 < 0 ? 0 : total - 2) : XB_HMAX;
                            int slot = tidx - (int)g_ui.target;
                            int nh = slot < 0 ? 0 : (slot > hmax ? hmax : slot);
                            g_ui.target += (float)(slot - nh);
                            g_ui.xbox_hoff = (float)nh;
                        }
                        g_app.selected_index = l;
                        g_ui.prev_p = l + 1;
                        g_ui.settle = 0;
                        audio_play_click();
                    }
                    return;
                }
            }
        }
    }
    if (input_held(SCE_CTRL_DOWN)) {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_jump_alpha(-1); return; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_jump_alpha(1); return; }
    } else {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_step_category(-1); return; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_step_category(1); return; }
    }
    if (g_ui.xbox_focus == 1) {
        if (input_pressed(SCE_CTRL_UP)) {
            g_ui.xbox_focus = 0; audio_play_click();
        } else if (input_repeated(SCE_CTRL_LEFT) && rec_n > 0) {
            g_ui.xbox_rsel--; if (g_ui.xbox_rsel < 1) g_ui.xbox_rsel = rec_n;
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_RIGHT) && rec_n > 0) {
            g_ui.xbox_rsel++; if (g_ui.xbox_rsel > rec_n) g_ui.xbox_rsel = 1;
            audio_play_click();
        } else if (input_accept_pressed()) {
            launch_or_details_rec(g_ui.xbox_rsel, false);
        } else if (input_pressed(SCE_CTRL_TRIANGLE)) {
            launch_or_details_rec(g_ui.xbox_rsel, true);
        }
        return;
    }
    if (input_pressed(SCE_CTRL_UP)) {
        g_ui.xg_strip_focus = true; g_ui.xg_strip_sel = 1;
        audio_play_click();
        return;
    }
    if (input_pressed(SCE_CTRL_DOWN) && rec_n > 0) {
        g_ui.xbox_focus = 1; audio_play_click();
        return;
    }
    int rdir = 0;
    if (input_held(SCE_CTRL_LEFT)) rdir = -1;
    else if (input_held(SCE_CTRL_RIGHT)) rdir = 1;
    uint64_t now = sys_get_time_ms();
    bool step = false;
    if (rdir == 0) {
        s_xb_hold_dir = 0;
    } else if (s_xb_hold_dir != rdir) {
        s_xb_hold_dir = rdir;
        s_xb_hold_t0 = now;
        s_xb_hold_next = now + 380;
        step = true;
    } else if (now >= s_xb_hold_next) {
        uint64_t held = now - s_xb_hold_t0;
        uint64_t iv = held < 1000 ? 140 : (held < 2000 ? 95 : (held < 3000 ? 62 : 40));
        s_xb_hold_next = now + iv;
        step = true;
    }
    if (step && total > 0) {
        xbox_nav(rdir);
        audio_play_click();
        return;
    }
    if (input_accept_pressed() && total > 0) {
        audio_play_ps_click();
        launcher_launch_game(&def->items[g_app.selected_index]);
    } else if (input_pressed(SCE_CTRL_TRIANGLE) && total > 0) {
        audio_play_deck_modal(true);
        g_app.show_menu = 1;
    }
}
void view_xish_boot_prebuild(void) {
    if (!s_xmask) xish_mask_build();
}
