#include "ui/menus_skin.h"
#include "ui/ui_common.h"
#include "core/config.h"
#include "core/lang.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_sys.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define DK_SIDE_W    236.0f
#define DK_FOOT_Y    496.0f
#define XS_SW        252.0f
#define XS_TX0       276.0f
#define XS_TX1       912.0f
#define XS_PANE_SH   216.0f
#define XS_VAL_R     894.0f
#define NS_PANE_SH   286.0f
#define NS_VAL_R     882.0f
MskinCtx g_mskin;
static float s_dk_hl_y = -1.0f;
static int   s_dk_prev_menu = -1;
static uint64_t s_mini_open_ms = 0;
static float s_smooth_scroll = 0.0f;
static int   s_prev_menu = -1;
static float s_row_hl_y = -1.0f;
static float s_xs_hl_y = -1.0f;
static float s_ns_hl_y = -1.0f;
static float s_mini_hl_y = -1.0f;
static int   s_mini_prev_menu = -1;
static float s_mini_dy = 0.0f;
static float s_mini_alpha = 1.0f;
static float s_mini_box_h = 0.0f;
static float s_mini_top_m = 0.0f;
static float s_mini_sel_y0 = 0.0f;
static float s_mini_line_y = 0.0f;
static float s_mini_text_off = 0.0f;
static float s_mini_xm = 0.0f;
static bool  s_next_row_dd = false;
static struct {
    bool open;
    int menu_id;
    int row_idx;
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    int count;
    int sel;
    int cur;
    int top;
    int vis;
    bool follow;
    bool multi;
    bool center;
    bool anchored;
    bool right_flyout;
    float anc_x0, anc_y0, anc_x1, anc_y1;
    float rowH;
    float gx0, gx1, gtop, gbot, grows;
    int hold_up, hold_dn;
    bool t_down;
    bool t_moved;
    float t_sx, t_sy, t_ly, t_acc;
    MskinDdCommitFn on_commit;
    MskinDdToggleFn on_toggle;
    void *user;
    char header[96];
    uint64_t open_ms;
    float hl_y;
    bool widths_valid;
    float max_lw;
    float hdr_w;
} s_dd;
static struct {
    bool active;
    char msg[160];
    uint64_t open_ms;
    uint64_t until_ms;
} s_toast;
static struct {
    bool active;
    int idx;
    int total;
    int ready_count;
    bool cancel;
    int app_indices[2048];
} s_bgimp;
static void trim_trailing_colon(const char *src, char *dst, size_t max_len) {
    if (!src) { dst[0] = '\0'; return; }
    snprintf(dst, max_len, "%s", src);
    size_t len = strlen(dst);
    while (len > 0 && (dst[len - 1] == ':' || dst[len - 1] == ' ')) {
        dst[--len] = '\0';
    }
}
MskinKind mskin_kind_for_menu(int menu_id) {
    if (menu_id == 1) return MSK_DETAILS;
    if (menu_id == 2) return MSK_MAIN;
    if (menu_id == 4 || menu_id == 3 || menu_id == 5 || menu_id == 12 ||
        menu_id == 6 || menu_id == 19 || menu_id == 7)
        return MSK_SIDE;
    if (menu_id == 20 || menu_id == 21 || menu_id == 22 || menu_id == 23 || menu_id == 25 || menu_id == 27)
        return MSK_MINI;
    return MSK_DEEP;
}
bool mskin_is_sidebar_style(void) {
    int st = g_app.cfg.ps5ViewStyle;
    return ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) || st == VIEW_XISH || st == VIEW_NSWISH);
}
int mskin_side_row_for_menu(int menu_id) {
    switch (menu_id) {
        case 4:  return 0;
        case 3:  return 1;
        case 5:  return 2;
        case 12: return 3;
        case 6:  return 4;
        case 19: return 5;
        case 7:  return 7;
        default: return -1;
    }
}
int mskin_menu_for_side_row(int row_idx) {
    switch (row_idx) {
        case 0: return 4;
        case 1: return 3;
        case 2: return 5;
        case 3: return 12;
        case 4: return 6;
        case 5: return 19;
        case 7: return 7;
        default: return -1;
    }
}
int mskin_entry_row(void) {
    return 0;
}
const char *mskin_o_label(void) {
    int m = g_app.show_menu;
    if (!s_dd.open && (m == 0 || m == 1 || m == 2 || m == 25 || m == 27)) {
        return lang_get(LK_Close);
    }
    const char *b = lang_get(LK_Back);
    return (b && b[0]) ? b : lang_get(LK_Close);
}
void mskin_reset_scroll(void) {
    s_smooth_scroll = 0.0f;
}
#define MSKIN_SIDE_COUNT 8
static void get_side_labels(const char *out[MSKIN_SIDE_COUNT]) {
    out[0] = lang_get(LK_Page_Theme_Appearance);
    out[1] = lang_get(LK_Page_Library_Categories);
    out[2] = lang_get(LK_Artwork);
    out[3] = lang_get(LK_Audio);
    out[4] = lang_get(LK_Page_Scanning_Emulators);
    out[5] = lang_get(LK_Page_System_Preferences);
    out[6] = lang_get(LK_Page_PSVita_Settings);
    out[7] = lang_get(LK_Page_Help_About);
}
static vita2d_texture *get_side_icon(int idx) {
    switch (idx) {
        case 0: return g_ui_assets.setting_icon[SET_IC_THEME];
        case 1: return g_ui_assets.setting_icon[SET_IC_CATEGORIES];
        case 2: return g_ui_assets.setting_icon[SET_IC_ARTWORK];
        case 3: return g_ui_assets.setting_icon[SET_IC_SOUNDS];
        case 4: return g_ui_assets.setting_icon[SET_IC_SCANNING];
        case 5: return g_ui_assets.setting_icon[SET_IC_OTHER];
        case 6: return g_ui_assets.setting_icon[SET_IC_OTHER];
        case 7: return g_ui_assets.setting_icon[SET_IC_ABOUT];
        default: return NULL;
    }
}
static float ns_side_y(int i) {
    float y = 78.0f + (float)i * 40.0f;
    if (i >= 4) y += 14.0f;
    if (i >= 6) y += 14.0f;
    return y;
}
static float xs_side_y(int i) {
    float y = 88.0f + (float)i * 42.0f;
    if (i >= 4) y += 8.0f;
    if (i >= 6) y += 8.0f;
    return y;
}
static void draw_ns_box(float x0, float x1, float y0, float y1) {
    gfx_fill_rect(x0, y0, x1 - x0, y1 - y0, gfx_rgba(38, 184, 226, 255));
    gfx_fill_rect(x0 + 3.0f, y0 + 3.0f, (x1 - x0) - 6.0f, (y1 - y0) - 6.0f, gfx_rgba(22, 26, 30, 255));
}
static void draw_xs_box(float x0, float x1, float y0, float y1) {
    gfx_fill_rect(x0, y0, x1 - x0, y1 - y0, ui_xbox_hl(255));
    gfx_fill_rect(x0 + 2.0f, y0 + 2.0f, (x1 - x0) - 4.0f, (y1 - y0) - 4.0f, gfx_rgba(66, 66, 66, 255));
}
static void draw_ps5_sel_pill(float x0, float x1, float y0, float y1) {
    ui_ps5_round_rect(x0, y0, x1, y1, 10, gfx_rgba(255, 255, 255, 224));
    ui_ps5_round_rect(x0 + 2.0f, y0 + 2.0f, x1 - 2.0f, y1 - 2.0f, 8, gfx_rgba(30, 34, 48, 255));
}
static void draw_dk_sidebar(int sidx, bool main_focused) {
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        CartThemePalette p; ui_cart_palette(&p);
        const char *labels[MSKIN_SIDE_COUNT];
        get_side_labels(labels);
        if (sidx >= 0 && sidx < MSKIN_SIDE_COUNT) {
            float tgt = 84.0f + (float)sidx * 42.0f;
            if (s_dk_hl_y < 60.0f) s_dk_hl_y = tgt;
            else {
                float d = tgt - s_dk_hl_y;
                s_dk_hl_y = (fabsf(d) < 0.8f) ? tgt : (s_dk_hl_y + d * ui_glide_alpha(22.0f));
            }
            ui_ps5_round_rect(114.0f, floorf(s_dk_hl_y + 0.5f), 342.0f, floorf(s_dk_hl_y + 34.5f), 17,
                              main_focused ? p.pill_bg : ui_alpha_mul(p.pill_bg, 0.72f));
        }
        for (int i = 0; i < MSKIN_SIDE_COUNT; i++) {
            float ry = 84.0f + (float)i * 42.0f;
            bool on = (i == sidx);
            if (!on && i >= 6) {
                ui_ps5_round_rect(114.0f, ry, 342.0f, ry + 34.0f, 17, p.surface_alt);
            }
            char fitted[128];
            gfx_fit_text(fitted, sizeof(fitted), labels[i], 19, 206.0f);
            gfx_draw_text(130.0f, GFX_TEXT_MID(ry + 17.0f, 19), 19, on ? p.pill_text : p.ink_primary, fitted);
            if (g_mskin.side_hit_count < 12) {
                g_mskin.side_hits[g_mskin.side_hit_count].x0 = 114;
                g_mskin.side_hits[g_mskin.side_hit_count].x1 = 342;
                g_mskin.side_hits[g_mskin.side_hit_count].y0 = (int)ry;
                g_mskin.side_hits[g_mskin.side_hit_count].y1 = (int)(ry + 34.0f);
                g_mskin.side_hits[g_mskin.side_hit_count].idx = i;
                g_mskin.side_hit_count++;
            }
        }
        return;
    }
    bool is_fx = ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE));
    gfx_fill_rect(0, 0, DK_SIDE_W, DK_FOOT_Y, is_fx ? gfx_rgba(18, 20, 26, 252) : gfx_rgba(29, 32, 38, 255));
    gfx_fill_rect(DK_SIDE_W, 0, 1.0f, DK_FOOT_Y, is_fx ? gfx_rgba(44, 49, 62, 230) : gfx_rgba(255, 255, 255, 28));
    if (is_fx) {
        unsigned int white = gfx_rgba(255, 255, 255, 255);
        const char *uname = g_app.cfg.username[0] ? g_app.cfg.username : "ModernFlow";
        if (g_ui_assets.user_avatar) {
            gfx_draw_image_scaled(g_ui_assets.user_avatar, 18.0f, 12.0f, 28.0f, 28.0f, white);
        } else if (g_ui_assets.user) {
            gfx_draw_image_scaled(g_ui_assets.user, 18.0f, 12.0f, 28.0f, 28.0f, white);
        }
        gfx_draw_text_clipped(54.0f, 17.0f, DK_SIDE_W - 72.0f, 17, white, uname);
        gfx_fill_rect(0, 52.0f, DK_SIDE_W, 1.0f, gfx_rgba(40, 44, 56, 220));
    }
    if (sidx >= 0 && sidx < MSKIN_SIDE_COUNT) {
        float tgt = is_fx ? (58.0f + 50.0f * (float)sidx)
                          : (46.0f + 47.0f * (float)sidx + ((sidx >= 4) ? 10.0f : 0.0f) + ((sidx >= 6) ? 10.0f : 0.0f));
        if (s_dk_hl_y < 0.0f) s_dk_hl_y = tgt;
        else {
            float d = tgt - s_dk_hl_y;
            if (fabsf(d) < 0.8f) s_dk_hl_y = tgt;
            else s_dk_hl_y += d * ui_glide_alpha(22.0f);
        }
        int hy = (int)floorf(s_dk_hl_y + 0.5f);
        unsigned int hcol = is_fx ? (main_focused ? gfx_rgba(32, 36, 46, 255) : gfx_rgba(24, 27, 35, 255))
                                  : (main_focused ? gfx_rgba(98, 102, 110, 255) : gfx_rgba(66, 70, 78, 255));
        gfx_fill_rect(0, (float)hy, DK_SIDE_W, is_fx ? 48.0f : 46.0f, hcol);
        if (is_fx) gfx_fill_rect(0, (float)hy, 4.0f, 48.0f, ui_steam_accent(255));
    }
    const char *labels[MSKIN_SIDE_COUNT];
    get_side_labels(labels);
    for (int i = 0; i < MSKIN_SIDE_COUNT; i++) {
        float y = is_fx ? (58.0f + 50.0f * (float)i)
                        : (52.0f + 47.0f * (float)i + ((i >= 4) ? 10.0f : 0.0f) + ((i >= 6) ? 10.0f : 0.0f));
        vita2d_texture *ic = get_side_icon(i);
        if (ic) {
            if (is_fx) {
                unsigned int icol = (i == sidx) ? ui_steam_accent(255) : ui_steam_accent(220);
                gfx_draw_image_scaled(ic, 18.0f, y + 10.0f, 26.0f, 26.0f, icol);
            } else {
                gfx_draw_image(ic, 16.0f, y);
            }
        }
        char fitted[128];
        gfx_fit_text(fitted, sizeof(fitted), labels[i], 20, DK_SIDE_W - 68.0f);
        unsigned int tcol = is_fx ? ((i == sidx) ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(205, 210, 222, 235))
                                  : gfx_rgba(255, 255, 255, 255);
        gfx_draw_text(54.0f, is_fx ? (y + 11.0f) : (y + 2.0f), 20, tcol, fitted);
        if (is_fx) {
            gfx_fill_rect(16.0f, y + 48.0f, DK_SIDE_W - 32.0f, 1.0f, gfx_rgba(32, 36, 46, 180));
        } else if (i == 3 || i == 5) {
            gfx_fill_rect(18.0f, y + 45.0f, DK_SIDE_W - 36.0f, 1.0f, gfx_rgba(255, 255, 255, 28));
        }
        if (g_mskin.side_hit_count < 12) {
            g_mskin.side_hits[g_mskin.side_hit_count].x0 = 0;
            g_mskin.side_hits[g_mskin.side_hit_count].x1 = (int)DK_SIDE_W;
            g_mskin.side_hits[g_mskin.side_hit_count].y0 = (int)(is_fx ? y : (y - 6));
            g_mskin.side_hits[g_mskin.side_hit_count].y1 = (int)(is_fx ? (y + 48) : (y + 40));
            g_mskin.side_hits[g_mskin.side_hit_count].idx = i;
            g_mskin.side_hit_count++;
        }
    }
}
static void draw_xs_sidebar(int sidx, bool main_focused) {
    gfx_fill_rect(0, 0, XS_SW, 544.0f, gfx_rgba(20, 20, 20, 255));
    gfx_fill_rect(XS_SW - 1.0f, 0, 1.0f, 544.0f, gfx_rgba(62, 62, 62, 255));
    if (g_ui_assets.xish_gear) {
        gfx_draw_image_scaled(g_ui_assets.xish_gear, 22.0f, 24.0f, 24.0f, 24.0f, 0xFFFFFFFFU);
    }
    if (g_ui_assets.user) {
        gfx_draw_image_scaled(g_ui_assets.user, 58.0f, 24.0f, 24.0f, 24.0f, 0xFFFFFFFFU);
    }
    char uname[64];
    gfx_fit_text(uname, sizeof(uname), g_app.cfg.username[0] ? g_app.cfg.username : "Player", 20, 120.0f);
    gfx_draw_text(90.0f, 24.0f, 20, gfx_rgba(150, 150, 150, 255), uname);
    gfx_fill_rect(20.0f, 66.0f, XS_SW - 40.0f, 1.0f, gfx_rgba(62, 62, 62, 255));
    const char *labels[MSKIN_SIDE_COUNT];
    get_side_labels(labels);
    unsigned int acc = ui_xbox_hl(255);
    if (sidx >= 0 && sidx < MSKIN_SIDE_COUNT) {
        float tgt = xs_side_y(sidx);
        if (s_xs_hl_y < 0.0f) s_xs_hl_y = tgt;
        else {
            float d = tgt - s_xs_hl_y;
            if (fabsf(d) < 0.8f) s_xs_hl_y = tgt;
            else s_xs_hl_y += d * ui_glide_alpha(22.0f);
        }
        float hy = floorf(s_xs_hl_y + 0.5f);
        gfx_fill_rect(0, hy, XS_SW - 1.0f, 36.0f, main_focused ? gfx_rgba(54, 54, 54, 255) : gfx_rgba(40, 40, 40, 255));
        gfx_fill_rect(XS_SW - 4.0f, hy, 4.0f, 36.0f, acc);
    }
    for (int i = 0; i < MSKIN_SIDE_COUNT; i++) {
        float ry = xs_side_y(i);
        bool sel = (sidx == i);
        char fitted[128];
        gfx_fit_text(fitted, sizeof(fitted), labels[i], 20, XS_SW - 48.0f);
        gfx_draw_text(26.0f, ry + 6.0f, 20, sel ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(206, 206, 206, 255), fitted);
        if (i == 3 || i == 5) {
            gfx_fill_rect(20.0f, ry + 41.0f, XS_SW - 40.0f, 1.0f, gfx_rgba(58, 58, 58, 255));
        }
        if (g_mskin.side_hit_count < 12) {
            g_mskin.side_hits[g_mskin.side_hit_count].x0 = 0;
            g_mskin.side_hits[g_mskin.side_hit_count].x1 = (int)XS_SW;
            g_mskin.side_hits[g_mskin.side_hit_count].y0 = (int)ry;
            g_mskin.side_hits[g_mskin.side_hit_count].y1 = (int)(ry + 36);
            g_mskin.side_hits[g_mskin.side_hit_count].idx = i;
            g_mskin.side_hit_count++;
        }
    }
}
static void draw_ns_sidebar(int sidx, bool main_focused) {
    const char *labels[MSKIN_SIDE_COUNT];
    get_side_labels(labels);
    if (sidx >= 0 && sidx < MSKIN_SIDE_COUNT) {
        float tgt = ns_side_y(sidx);
        if (s_ns_hl_y < 0.0f) s_ns_hl_y = tgt;
        else {
            float d = tgt - s_ns_hl_y;
            if (fabsf(d) < 0.8f) s_ns_hl_y = tgt;
            else s_ns_hl_y += d * ui_glide_alpha(22.0f);
        }
        float hy = floorf(s_ns_hl_y + 0.5f);
        if (main_focused) {
            draw_ns_box(50.0f, 300.0f, hy, hy + 37.0f);
        } else {
            gfx_fill_rect(62.0f, hy + 3.0f, 3.0f, 30.0f, gfx_rgba(0, 222, 176, 255));
        }
    }
    for (int i = 0; i < MSKIN_SIDE_COUNT; i++) {
        float ry = ns_side_y(i);
        char fitted[128];
        gfx_fit_text(fitted, sizeof(fitted), labels[i], 20, 222.0f);
        if (!main_focused && i == sidx) {
            gfx_draw_text(74.0f, ry + 7.0f, 20, gfx_rgba(0, 222, 176, 255), fitted);
        } else {
            gfx_draw_text(74.0f, ry + 7.0f, 20, gfx_rgba(255, 255, 255, 255), fitted);
        }
        if (g_mskin.side_hit_count < 12) {
            g_mskin.side_hits[g_mskin.side_hit_count].x0 = 50;
            g_mskin.side_hits[g_mskin.side_hit_count].x1 = 300;
            g_mskin.side_hits[g_mskin.side_hit_count].y0 = (int)ry;
            g_mskin.side_hits[g_mskin.side_hit_count].y1 = (int)(ry + 37);
            g_mskin.side_hits[g_mskin.side_hit_count].idx = i;
            g_mskin.side_hit_count++;
        }
    }
    gfx_fill_rect(50.0f, 243.0f, 250.0f, 1.0f, gfx_rgba(84, 84, 84, 255));
    gfx_fill_rect(50.0f, 337.0f, 250.0f, 1.0f, gfx_rgba(84, 84, 84, 255));
}
void mskin_begin_page(int menu_id, const char *title, int sel, int count, int menu2_sel, bool is_preview) {
    int st = g_app.cfg.ps5ViewStyle;
    MskinKind kind = mskin_kind_for_menu(menu_id);
    if (!is_preview && menu_id != s_prev_menu) {
        s_smooth_scroll = 0.0f;
        s_row_hl_y = -1.0f;
        s_prev_menu = menu_id;
    }
    float cy0 = 80.0f, cy1 = 482.0f;
    if (st == VIEW_XISH) { cy0 = 76.0f; cy1 = 482.0f; }
    else if (st == VIEW_NSWISH) { cy0 = 72.0f; cy1 = 482.0f; }
    else if (st == VIEW_CARTRIDGE) {
        int sidx = (menu_id == 2) ? menu2_sel : mskin_side_row_for_menu(menu_id);
        cy0 = (sidx >= 0) ? 82.0f : 112.0f;
        cy1 = 468.0f;
    }
    else if ((st == VIEW_DECKISH || st == VIEW_FLIXISH)) { cy0 = 80.0f; cy1 = 486.0f; }
    else { cy0 = 80.0f; cy1 = 484.0f; }
    if (!is_preview) {
        g_mskin.menu_id = menu_id;
        g_mskin.sel = sel;
        g_mskin.count = count;
        snprintf(g_mskin.page_title, sizeof(g_mskin.page_title), "%s", title ? title : "");
        g_mskin.row_hit_count = 0;
        g_mskin.side_hit_count = 0;
        g_mskin.footer_count = 0;
        g_mskin.has_sel_rect = false;
    }
    g_mskin.is_preview = is_preview;
    g_mskin.shift_x = 0.0f;
    g_mskin.scroll = 0.0f;
    g_mskin.content_y0 = cy0;
    g_mskin.content_y1 = cy1;
    if (!is_preview && count > 0 && (kind == MSK_SIDE || kind == MSK_DEEP || (kind == MSK_MAIN && !mskin_is_sidebar_style()))) {
        bool cart_no_side = (st == VIEW_CARTRIDGE) && (menu_id != 2) && (mskin_side_row_for_menu(menu_id) < 0);
        float base_y = cart_no_side ? 112.0f : 82.0f;
        float y0 = base_y + (float)sel * 47.0f;
        float y1 = y0 + 47.0f;
        float bot_lim = cy1 - 8.0f;
        float max_scroll = fmaxf(0.0f, (base_y + (float)count * 47.0f) - bot_lim);
        float tgt = s_smooth_scroll;
        if (y1 - tgt > bot_lim) tgt = y1 - bot_lim;
        if (y0 - tgt < cy0 + 2.0f) tgt = y0 - (cy0 + 2.0f);
        if (tgt < 0.0f) tgt = 0.0f;
        if (tgt > max_scroll) tgt = max_scroll;
        float d = tgt - s_smooth_scroll;
        if (fabsf(d) < 0.5f) s_smooth_scroll = tgt;
        else s_smooth_scroll += d * ui_glide_alpha(18.0f);
        g_mskin.scroll = floorf(s_smooth_scroll + 0.5f);
    }
    if ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE))) {
        if (kind == MSK_SIDE) g_mskin.shift_x = DK_SIDE_W;
    } else if (st == VIEW_XISH) {
        if (kind == MSK_SIDE) g_mskin.shift_x = XS_PANE_SH;
    } else if (st == VIEW_NSWISH) {
        if (kind == MSK_SIDE) g_mskin.shift_x = NS_PANE_SH;
    }
    if (is_preview) {
        if ((st == VIEW_DECKISH || st == VIEW_FLIXISH) && title && title[0]) {
            gfx_draw_text(78.0f + g_mskin.shift_x, 43.0f, 22, gfx_rgba(255, 255, 255, 255), title);
            gfx_fill_rect(60.0f + g_mskin.shift_x, 78.0f, 876.0f - g_mskin.shift_x, 1.0f, gfx_rgba(255, 255, 255, 28));
        }
        return;
    }
    if (st == VIEW_PSISH) {
        for (int i = 0; i < 32; i++) {
            float t = (float)i / 31.0f;
            uint8_t r = (uint8_t)floorf(34.0f - 24.0f * t);
            uint8_t b = (uint8_t)floorf(44.0f - 30.0f * t);
            gfx_fill_rect(0.0f, (float)(i * 17), 960.0f, 17.0f, gfx_rgba(r, r, b, 246));
        }
        gfx_draw_text(78.0f, 43.0f, 22, gfx_rgba(255, 255, 255, 255), title ? title : "");
        gfx_fill_rect(60.0f, 78.0f, 840.0f, 1.0f, gfx_rgba(255, 255, 255, 30));
    } else if (st == VIEW_CARTRIDGE) {
        CartThemePalette p; ui_cart_palette(&p);
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, p.backdrop);
        ui_ps5_round_rect(92.0f, 54.0f, 868.0f, 490.0f, 22, p.surface_bg);
        int sidx = (menu_id == 2) ? menu2_sel : mskin_side_row_for_menu(menu_id);
        if (sidx >= 0) {
            gfx_fill_rect(356.0f, 78.0f, 1.0f, 390.0f, p.surface_border);
            draw_dk_sidebar(sidx, (menu_id == 2));
            if (menu_id == 2 && sidx == 6) {
                gfx_draw_text(376.0f, 94.0f, 16, p.ink_primary, "Open the official PS Vita System Settings app.");
            }
        } else if (title && title[0]) {
            gfx_draw_text(116.0f, 72.0f, 20, p.ink_primary, title);
            gfx_fill_rect(116.0f, 102.0f, 728.0f, 1.0f, p.surface_border);
        }
        g_mskin.shift_x = (sidx >= 0) ? 300.0f : 56.0f;
    } else if ((st == VIEW_DECKISH || st == VIEW_FLIXISH)) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f,
                      ((st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) ? gfx_rgba(18, 20, 26, 255) : gfx_rgba(14, 16, 20, 255));
        int sidx = (menu_id == 2) ? menu2_sel : mskin_side_row_for_menu(menu_id);
        unsigned int divc = ((st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) ? gfx_rgba(40, 44, 56, 220) : gfx_rgba(255, 255, 255, 28);
        if (sidx >= 0) {
            draw_dk_sidebar(sidx, (menu_id == 2));
            if (menu_id == 2 && mskin_menu_for_side_row(sidx) < 0) {
                const char *labels[MSKIN_SIDE_COUNT];
                get_side_labels(labels);
                gfx_draw_text(78.0f + DK_SIDE_W, 43.0f, 22, gfx_rgba(255, 255, 255, 255), labels[sidx]);
                gfx_fill_rect(DK_SIDE_W, 78.0f, 960.0f - DK_SIDE_W, 1.0f, divc);
                if (sidx == 6) {
                    gfx_draw_text(78.0f + DK_SIDE_W, 102.0f, 20, gfx_rgba(196, 204, 218, 255),
                                  "Open the official PS Vita System Settings app.");
                }
            } else if (kind == MSK_SIDE && title) {
                gfx_draw_text(78.0f + g_mskin.shift_x, 43.0f, 22, gfx_rgba(255, 255, 255, 255), title);
                gfx_fill_rect(g_mskin.shift_x, 78.0f, 960.0f - g_mskin.shift_x, 1.0f, divc);
            }
        } else {
            if (title) gfx_draw_text(78.0f, 43.0f, 22, gfx_rgba(255, 255, 255, 255), title);
            gfx_fill_rect(60.0f, 78.0f, 840.0f, 1.0f, divc);
        }
    } else if (st == VIEW_XISH) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(28, 28, 28, 255));
        int sidx = (menu_id == 2) ? menu2_sel : mskin_side_row_for_menu(menu_id);
        if (sidx >= 0) {
            draw_xs_sidebar(sidx, (menu_id == 2));
            if (menu_id == 2 && sidx == 6) {
                gfx_fill_rect(XS_TX0, 85.0f, XS_TX1 - XS_TX0, 41.0f, gfx_rgba(46, 46, 46, 255));
                gfx_draw_text(XS_TX0 + 18.0f, 92.0f, 20, gfx_rgba(210, 210, 210, 255),
                              "Open the official PS Vita System Settings app.");
            }
        }
    } else if (st == VIEW_NSWISH) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(45, 45, 45, 255));
        int sidx = (menu_id == 2) ? menu2_sel : mskin_side_row_for_menu(menu_id);
        if (sidx >= 0) {
            draw_ns_sidebar(sidx, (menu_id == 2));
            if (menu_id == 2 && sidx == 6) {
                gfx_draw_text(364.0f, 94.0f, 20, gfx_rgba(205, 210, 216, 255),
                              "Open the official PS Vita System Settings app.");
            }
        }
    } else {
        ui_draw_background(NULL, 0.58f);
        gfx_draw_rounded_rect(54.0f, 30.0f, 852.0f, 448.0f, 10.0f, ui_panel_color(235));
        ui_mf_outline(54.0f, 30.0f, 852.0f, 448.0f, 10, ui_theme_color(180), 2, 0);
        gfx_draw_text(78.0f, 43.0f, 22, gfx_rgba(255, 255, 255, 255), title ? title : "");
        gfx_fill_rect(60.0f, 78.0f, 840.0f, 1.0f, gfx_rgba(255, 255, 255, 60));
    }
    (void)s_dk_prev_menu;
}
void mskin_end_preview(void) {
    g_mskin.is_preview = false;
    g_mskin.shift_x = 0.0f;
    g_mskin.scroll = 0.0f;
}
void mskin_add_footer(vita2d_texture *icon, const char *label) {
    if (g_mskin.is_preview || g_mskin.footer_count >= 4) return;
    g_mskin.footer[g_mskin.footer_count].icon = icon;
    snprintf(g_mskin.footer[g_mskin.footer_count].label, 64, "%s", label ? label : "");
    g_mskin.footer_count++;
}
void mskin_draw_row(int row_idx, float abs_y, const char *label, const char *value,
                    bool selected, vita2d_texture *icon, bool dimmed) {
    int st = g_app.cfg.ps5ViewStyle;
    MskinKind kind = g_mskin.is_preview ? MSK_SIDE : mskin_kind_for_menu(g_mskin.menu_id);
    float yy = abs_y - g_mskin.scroll;
    bool cart_side = (st != VIEW_CARTRIDGE) || (g_mskin.menu_id == 2) || (mskin_side_row_for_menu(g_mskin.menu_id) >= 0);
    if (st == VIEW_CARTRIDGE && !cart_side) yy += 30.0f;
    float press_inset = (selected && !g_mskin.is_preview && input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) ? 10.0f : 0.0f;
    float sh = g_mskin.shift_x;
    float y_box0 = yy - 10.0f;
    float y_box1 = y_box0 + 47.0f;
    float hy0 = y_box0, hy1 = y_box1;
    if (selected && !g_mskin.is_preview) {
        float tgt_abs = abs_y + ((st == VIEW_CARTRIDGE && !cart_side) ? 30.0f : 0.0f) - 10.0f;
        if (s_row_hl_y < 0.0f) s_row_hl_y = tgt_abs;
        else {
            float hd = tgt_abs - s_row_hl_y;
            if (fabsf(hd) < 0.8f) s_row_hl_y = tgt_abs;
            else s_row_hl_y += hd * ui_glide_alpha(22.0f);
        }
        hy0 = floorf(s_row_hl_y - g_mskin.scroll + 0.5f);
        hy1 = hy0 + 47.0f;
    }
    float cy0 = (g_mskin.content_y0 > 0.0f) ? g_mskin.content_y0 : 78.0f;
    float cy1 = (g_mskin.content_y1 > cy0)  ? g_mskin.content_y1 : 484.0f;
    bool is_dd = s_next_row_dd;
    s_next_row_dd = false;
    if (selected && !g_mskin.is_preview) {
        g_mskin.has_sel_rect = true;
        g_mskin.sel_y0 = fmaxf(cy0, y_box0);
        g_mskin.sel_y1 = fminf(cy1, y_box1);
    }
    if (y_box1 <= cy0 || y_box0 >= cy1) return;
    if (!g_mskin.is_preview && g_mskin.row_hit_count < 64 && row_idx >= 0) {
        float hx0 = (st == VIEW_CARTRIDGE) ? (cart_side ? 372.0f : 116.0f)
                  : (st == VIEW_NSWISH && kind == MSK_SIDE) ? 350.0f
                  : (st == VIEW_XISH && kind == MSK_SIDE) ? XS_TX0
                  : ((st == VIEW_DECKISH || st == VIEW_FLIXISH) && kind == MSK_SIDE) ? (DK_SIDE_W + 8.0f) : 60.0f;
        float hx1 = (st == VIEW_CARTRIDGE) ? (cart_side ? 836.0f : 844.0f) : ((st == VIEW_XISH) ? XS_TX1 : (st == VIEW_NSWISH ? 896.0f : 900.0f));
        float hy0 = fmaxf(cy0, y_box0);
        float hy1 = fminf(cy1, y_box1);
        if (hy1 > hy0 + 4.0f) {
            g_mskin.row_hits[g_mskin.row_hit_count].x0 = (int)hx0;
            g_mskin.row_hits[g_mskin.row_hit_count].x1 = (int)hx1;
            g_mskin.row_hits[g_mskin.row_hit_count].y0 = (int)hy0;
            g_mskin.row_hits[g_mskin.row_hit_count].y1 = (int)hy1;
            g_mskin.row_hits[g_mskin.row_hit_count].row = row_idx;
            g_mskin.row_hit_count++;
        }
    }
    unsigned int txt_col = dimmed ? gfx_rgba(255, 255, 255, 110) : gfx_rgba(255, 255, 255, 255);
    char lbl_clean[256];
    if (st == VIEW_NSWISH || st == VIEW_XISH) {
        trim_trailing_colon(label, lbl_clean, sizeof(lbl_clean));
    } else {
        snprintf(lbl_clean, sizeof(lbl_clean), "%s", label ? label : "");
    }
    gfx_set_clip(0, (int)cy0, 960, (int)(cy1 - cy0));
    if (st == VIEW_CARTRIDGE) {
        CartThemePalette p; ui_cart_palette(&p);
        float bx0 = cart_side ? 372.0f : 116.0f;
        float bx1 = cart_side ? 836.0f : 844.0f;
        bool on = (selected && !g_mskin.is_preview);
        if (on) {
            float g_ry = hy0 + 4.0f;
            ui_ps5_round_rect(bx0, g_ry, bx1, g_ry + 38.0f, 19, p.pill_bg);
        }
        float ry = yy - 6.0f;
        unsigned int ink = on ? p.pill_text : (dimmed ? ui_alpha_mul(p.ink_muted, 0.65f) : p.ink_primary);
        float maxlw = (value && value[0]) ? (cart_side ? 240.0f : 440.0f)
                    : ((bx1 - (icon ? 50.0f : 18.0f)) - (bx0 + 18.0f));
        gfx_draw_text_clipped(bx0 + 18.0f, GFX_TEXT_MID(ry + 19.0f, 20), maxlw, 20, ink, lbl_clean);
        if (icon) {
            gfx_draw_image_scaled(icon, bx1 - 42.0f, ry + 8.0f, 22.0f, 22.0f, ink | 0xFF000000U);
        }
        if (value && value[0]) {
            float vx = 640.0f;
            ui_ps5_round_rect(vx, ry + 3.0f, bx1 - 6.0f, ry + 35.0f, 16, on ? ui_alpha_mul(p.pill_text, 0.16f) : p.surface_border);
            if (!on) ui_ps5_round_rect(vx + 1.0f, ry + 4.0f, bx1 - 7.0f, ry + 34.0f, 15, p.surface_alt);
            gfx_draw_text_clipped(vx + 16.0f, GFX_TEXT_MID(ry + 19.0f, 18), (bx1 - 46.0f) - vx, 18, ink, value);
            if (is_dd) mskin_draw_dropdown_caret(bx1 - 28.0f, ry + 17.0f, ink);
        }
    } else if (st == VIEW_PSISH) {
        if (selected && !g_mskin.is_preview) {
            draw_ps5_sel_pill(60.0f + press_inset, 900.0f - press_inset, hy0 + press_inset * 0.12f, hy1 - press_inset * 0.12f);
        } else {
            gfx_fill_rect(116.0f, y_box1 - 1.0f, 766.0f, 1.0f, gfx_rgba(255, 255, 255, 34));
        }
        float tx = 78.0f;
        if (icon) {
            gfx_draw_image(icon, 75.0f, yy);
            tx = 115.0f;
        }
        float maxlw = (value && value[0]) ? 370.0f : (880.0f - tx);
        gfx_draw_text_clipped(tx, yy, maxlw, 22, txt_col, lbl_clean);
        if (value && value[0]) {
            float vx = (float)lang_setting_x_offset(g_app.cfg.setLanguage);
            float vw_max = 900.0f - vx - (is_dd ? 34.0f : 20.0f);
            gfx_draw_text_clipped(vx, yy, vw_max, 22, txt_col, value);
            if (is_dd) {
                unsigned int ccol = dimmed ? gfx_rgba(255, 255, 255, 80)
                                  : (selected ? gfx_rgba(255, 255, 255, 235) : gfx_rgba(210, 218, 230, 175));
                mskin_draw_dropdown_caret(876.0f, yy + 9.0f, ccol);
            }
        }
    } else if ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE))) {
        float bx0 = (kind == MSK_SIDE) ? ((st == VIEW_FLIXISH || st == VIEW_CARTRIDGE) ? DK_SIDE_W : (DK_SIDE_W + 8.0f)) : 60.0f;
        float bx1 = (kind == MSK_SIDE) ? ((st == VIEW_FLIXISH || st == VIEW_CARTRIDGE) ? 960.0f : 936.0f) : 900.0f;
        if ((st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) {
            if (selected && !g_mskin.is_preview) {
                float rx = bx0 + press_inset, ry = hy0 + press_inset * 0.12f;
                float rw = (bx1 - bx0) - 2.0f * press_inset, rh = 47.0f - press_inset * 0.24f;
                gfx_fill_rect(rx, ry, rw, rh, gfx_rgba(32, 36, 46, 255));
                gfx_fill_rect(rx, ry, 4.0f, rh, ui_steam_accent(255));
            } else {
                gfx_fill_rect(bx0 + 16.0f, y_box1 - 1.0f, (bx1 - bx0) - 32.0f, 1.0f, gfx_rgba(32, 36, 46, 180));
            }
        } else {
            if (selected && !g_mskin.is_preview) {
                gfx_fill_rect(bx0 + press_inset, hy0 + press_inset * 0.12f, (bx1 - bx0) - 2.0f * press_inset, 47.0f - press_inset * 0.24f, gfx_rgba(78, 84, 94, 255));
            } else {
                gfx_fill_rect(60.0f + sh, y_box1 - 1.0f, 840.0f - sh, 1.0f, gfx_rgba(255, 255, 255, 28));
            }
        }
        float tx = 78.0f + sh;
        if (icon) {
            gfx_draw_image(icon, 75.0f + sh, yy);
            tx = 115.0f + sh;
        }
        float vx = (float)lang_setting_x_offset(g_app.cfg.setLanguage) + sh;
        float maxlw = (value && value[0]) ? (vx - tx - 14.0f) : (bx1 - 16.0f - tx);
        gfx_draw_text_clipped(tx, yy, maxlw, 22, txt_col, lbl_clean);
        if (value && value[0]) {
            gfx_draw_text_clipped(vx, yy, (bx1 - (is_dd ? (bx1 > 950.0f ? 40.0f : 28.0f) : 8.0f)) - vx, 22, txt_col, value);
            if (is_dd) {
                unsigned int ccol = dimmed ? gfx_rgba(255, 255, 255, 80)
                                  : (selected ? gfx_rgba(255, 255, 255, 240) : gfx_rgba(180, 190, 206, 185));
                mskin_draw_dropdown_caret(bx1 - (bx1 > 950.0f ? 34.0f : 22.0f), yy + 9.0f, ccol);
            }
        }
    } else if (st == VIEW_XISH) {
        float tx0 = (kind == MSK_SIDE) ? XS_TX0 : 48.0f;
        float tx1 = XS_TX1;
        if (selected && !g_mskin.is_preview) {
            draw_xs_box(tx0 + press_inset, tx1 - press_inset, hy0 + 3.0f + press_inset * 0.1f, hy1 - 3.0f - press_inset * 0.1f);
        } else {
            gfx_fill_rect(tx0, yy - 7.0f, tx1 - tx0, 41.0f, gfx_rgba(46, 46, 46, 150));
        }
        float tx = 78.0f + sh;
        if (icon) {
            gfx_draw_image(icon, 75.0f + sh, yy);
            tx = 115.0f + sh;
        }
        float maxlw = (value && value[0]) ? 400.0f : (tx1 - 18.0f - tx);
        gfx_draw_text_clipped(tx, yy, maxlw, 22, txt_col, lbl_clean);
        if (value && value[0]) {
            bool is_off = (strcmp(value, lang_get(LK_Off)) == 0 || strcmp(value, "Off") == 0);
            unsigned int vcol = is_off ? gfx_rgba(128, 128, 128, 255) : gfx_rgba(210, 210, 210, 255);
            char vfit[128];
            gfx_fit_text(vfit, sizeof(vfit), value, 22, is_dd ? 320.0f : 340.0f);
            float vw = (float)gfx_text_width(vfit, 22);
            float vr = is_dd ? (XS_VAL_R - 18.0f) : XS_VAL_R;
            gfx_draw_text(vr - vw, yy, 22, vcol, vfit);
            if (is_dd) {
                mskin_draw_dropdown_caret(XS_VAL_R - 10.0f, yy + 9.0f, selected ? gfx_rgba(255, 255, 255, 235) : vcol);
            }
        }
    } else if (st == VIEW_NSWISH) {
        float dl = (kind == MSK_SIDE) ? 350.0f : 60.0f;
        float dr = (kind == MSK_SIDE) ? 896.0f : 900.0f;
        if (selected && !g_mskin.is_preview) {
            draw_ns_box(dl + press_inset, dr - press_inset, hy0 + press_inset * 0.12f, hy1 - press_inset * 0.12f);
        } else {
            gfx_fill_rect(dl, yy + 36.0f, dr - dl, 1.0f, gfx_rgba(84, 84, 84, 255));
        }
        float tx = 78.0f + sh;
        if (icon) {
            gfx_draw_image(icon, 75.0f + sh, yy);
            tx = 115.0f + sh;
        }
        float maxlw = (value && value[0]) ? 400.0f : (dr - 18.0f - tx);
        gfx_draw_text_clipped(tx, yy, maxlw, 22, txt_col, lbl_clean);
        if (value && value[0]) {
            bool is_off = (strcmp(value, lang_get(LK_Off)) == 0 || strcmp(value, "Off") == 0);
            unsigned int vcol = is_off ? gfx_rgba(128, 128, 128, 255) : gfx_rgba(0, 222, 176, 255);
            char vfit[128];
            gfx_fit_text(vfit, sizeof(vfit), value, 22, is_dd ? 320.0f : 340.0f);
            float vw = (float)gfx_text_width(vfit, 22);
            float vr = is_dd ? (NS_VAL_R - 18.0f) : NS_VAL_R;
            gfx_draw_text(vr - vw, yy, 22, vcol, vfit);
            if (is_dd) {
                mskin_draw_dropdown_caret(NS_VAL_R - 10.0f, yy + 9.0f, vcol);
            }
        }
    } else {
        unsigned int hl = ui_theme_color(240);
        unsigned int hr = (hl & 0xFFU), hg = ((hl >> 8) & 0xFFU), hb = ((hl >> 16) & 0xFFU);
        bool bright_hl = ((hr * 299U + hg * 587U + hb * 114U) / 1000U) >= 165U;
        unsigned int row_txt = (selected && !g_mskin.is_preview && bright_hl)
                             ? gfx_rgba(16, 20, 28, 255) : txt_col;
        if (selected && !g_mskin.is_preview) {
            gfx_fill_rect(60.0f + press_inset, hy0 + press_inset * 0.12f, 832.0f - 2.0f * press_inset, 47.0f - press_inset * 0.24f, hl);
        } else {
            gfx_fill_rect(72.0f, y_box1 - 1.0f, 808.0f, 1.0f, gfx_rgba(255, 255, 255, 40));
        }
        float tx = 78.0f;
        if (icon) {
            gfx_draw_image(icon, 75.0f, yy);
            tx = 115.0f;
        }
        float maxlw = (value && value[0]) ? 370.0f : (876.0f - tx);
        gfx_draw_text_clipped(tx, yy, maxlw, 22, row_txt, lbl_clean);
        if (value && value[0]) {
            float vx = (float)lang_setting_x_offset(g_app.cfg.setLanguage);
            gfx_draw_text_clipped(vx, yy, (is_dd ? 860.0f : 884.0f) - vx, 22, row_txt, value);
            if (is_dd) {
                mskin_draw_dropdown_caret(870.0f, yy + 9.0f, row_txt);
            }
        }
    }
    gfx_clear_clip();
}
void mskin_draw_row_checkbox(int row_idx, float abs_y, const char *label, bool checked, bool selected, bool dimmed) {
    vita2d_texture *ic = checked ? g_ui_assets.square_check : g_ui_assets.square;
    mskin_draw_row(row_idx, abs_y, label, NULL, selected, ic, dimmed);
}


void mskin_draw_footer_hints(const MskinFooterItem *items, int count, bool dk_style) {
    float xr = 924.0f;
    int st = g_app.cfg.ps5ViewStyle;
    unsigned int col = dk_style ? gfx_rgba(240, 244, 250, 255) : gfx_rgba(245, 248, 255, 255);
    unsigned int bg_col = gfx_rgba(16, 18, 24, 255);
    float cy = (st == VIEW_CARTRIDGE) ? 517.0f : 520.0f;
    for (int i = 0; i < count; i++) {
        if (!items[i].label || !items[i].label[0]) continue;
        bool pressed = ui_hint_is_pressed(items[i].icon);
        float dy = pressed ? 1.0f : 0.0f;
        float tw = (float)gfx_text_width(items[i].label, 20);
        float tx = xr - tw;
        gfx_draw_text(tx, GFX_TEXT_MID(cy, 20) + dy, 20, col, items[i].label);
        float iw = 20.0f;
        if (items[i].icon) {
            iw = ui_btn_hint_icon_width(items[i].icon, 20.0f);
            float iy = cy - 10.0f + dy;
            ui_draw_btn_hint_icon(items[i].icon, tx - 7.0f - iw, iy, 20.0f, col, bg_col, 1.0f);
        }
        xr = tx - 7.0f - iw - 28.0f;
    }
}
void mskin_end_page(int visible_rows_ps5, int scroll_idx_ps5, int total_rows_ps5) {
    if (g_mskin.is_preview) return;
    int st = g_app.cfg.ps5ViewStyle;
    MskinKind kind = mskin_kind_for_menu(g_mskin.menu_id);
    if (st == VIEW_DECKISH || st == VIEW_FLIXISH) {
        gfx_fill_rect(0.0f, DK_FOOT_Y, 960.0f, 48.0f, gfx_rgba(0, 0, 0, 255));
        ui_draw_dk_top_status(-26.0f);
    } else if (st == VIEW_CARTRIDGE) {
    } else if (st == VIEW_XISH) {
        float px = (kind == MSK_DEEP) ? 0.0f : XS_SW;
        gfx_fill_rect(px, 0.0f, 960.0f - px, 72.0f, gfx_rgba(28, 28, 28, 255));
        gfx_fill_rect(px, 488.0f, 960.0f - px, 56.0f, gfx_rgba(28, 28, 28, 255));
        const char *title = NULL;
        float tx = XS_TX0;
        if (kind == MSK_DEEP) {
            if (g_ui_assets.xish_gear) {
                gfx_draw_image_scaled(g_ui_assets.xish_gear, 48.0f, 28.0f, 26.0f, 26.0f, 0xFFFFFFFFU);
            }
            tx = 86.0f;
            title = g_mskin.page_title[0] ? g_mskin.page_title : NULL;
        } else {
            const char *labels[MSKIN_SIDE_COUNT];
            get_side_labels(labels);
            int sidx = (g_mskin.menu_id == 2) ? g_mskin.sel : mskin_side_row_for_menu(g_mskin.menu_id);
            if (sidx >= 0 && sidx < MSKIN_SIDE_COUNT) title = labels[sidx];
        }
        if (title) {
            char fitted[128];
            gfx_fit_text(fitted, sizeof(fitted), title, 34, 880.0f - tx);
            gfx_draw_text(tx, 18.0f, 34, gfx_rgba(255, 255, 255, 255), fitted);
        }
    } else if (st == VIEW_NSWISH) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 64.0f, gfx_rgba(45, 45, 45, 255));
        gfx_fill_rect(0.0f, 488.0f, 960.0f, 56.0f, gfx_rgba(45, 45, 45, 255));
        if (g_ui_assets.xish_gear) gfx_draw_image(g_ui_assets.xish_gear, 46.0f, 12.0f);
        const char *ns_hdr = (kind == MSK_DEEP && g_mskin.page_title[0]) ? g_mskin.page_title : lang_get(LK_Page_System_Settings);
        gfx_draw_text(96.0f, 18.0f, 22, gfx_rgba(255, 255, 255, 255), ns_hdr);
        gfx_fill_rect(46.0f, 64.0f, 868.0f, 1.0f, gfx_rgba(120, 120, 120, 255));
        gfx_fill_rect(46.0f, 488.0f, 868.0f, 1.0f, gfx_rgba(120, 120, 120, 255));
        if (g_ui_assets.nsw_grid_controller) gfx_draw_image(g_ui_assets.nsw_grid_controller, 40.0f, 501.0f);
    }
    (void)visible_rows_ps5;
    (void)scroll_idx_ps5;
    int tot = (g_mskin.count > 0) ? g_mskin.count : total_rows_ps5;
    float cy0 = g_mskin.content_y0;
    float cy1 = g_mskin.content_y1;
    float vis_h = cy1 - cy0;
    float total_h = (float)tot * 47.0f;
    bool cart_no_side = (st == VIEW_CARTRIDGE) && (g_mskin.menu_id != 2) && (mskin_side_row_for_menu(g_mskin.menu_id) < 0);
    float base_y = cart_no_side ? 112.0f : 82.0f;
    float max_scroll = (base_y + total_h) - (cy1 - 8.0f);
    if (tot > 0 && max_scroll > 2.0f && vis_h > 40.0f) {
        float track_y = cy0 + 4.0f;
        float track_h = vis_h - 8.0f;
        float bar_h = track_h * (vis_h / total_h);
        if (bar_h < 32.0f) bar_h = 32.0f;
        if (bar_h > track_h) bar_h = track_h;
        float frac = g_mskin.scroll / max_scroll;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        float bar_y = track_y + floorf((track_h - bar_h) * frac + 0.5f);
        float sb_x = (st == VIEW_CARTRIDGE) ? 846.0f
                   : ((st == VIEW_DECKISH || st == VIEW_FLIXISH) ? 944.0f
                   : (st == VIEW_XISH) ? 922.0f
                   : (st == VIEW_NSWISH) ? 908.0f
                   : (st == VIEW_PSISH) ? 912.0f : 896.0f);
        CartThemePalette cp; if (st == VIEW_CARTRIDGE) ui_cart_palette(&cp);
        unsigned int track_col = (st == VIEW_CARTRIDGE) ? cp.surface_border : gfx_rgba(255, 255, 255, 26);
        unsigned int bar_col = (st == VIEW_CARTRIDGE) ? cp.ink_muted
                             : (st == VIEW_NSWISH) ? gfx_rgba(0, 222, 176, 175)
                             : (st == VIEW_XISH) ? ui_xbox_hl(185)
                             : gfx_rgba(255, 255, 255, 130);
        ui_ps5_round_rect(sb_x, track_y, sb_x + 4.0f, track_y + track_h, 2, track_col);
        ui_ps5_round_rect(sb_x, bar_y, sb_x + 4.0f, bar_y + bar_h, 2, bar_col);
    }
    MskinFooterItem fitems[4];
    for (int i = 0; i < g_mskin.footer_count; i++) {
        fitems[i].icon = g_mskin.footer[i].icon;
        fitems[i].label = g_mskin.footer[i].label;
    }
    mskin_draw_footer_hints(fitems, g_mskin.footer_count, ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE))));
}
void mskin_begin_mini(int menu_id, const char *title, int num_items, int sel, float x_margin) {
    int st = g_app.cfg.ps5ViewStyle;
    if (menu_id != s_mini_prev_menu) {
        s_mini_hl_y = -1.0f;
        s_mini_prev_menu = menu_id;
        s_mini_open_ms = sys_get_time_ms();
    }
    float m_sc = 1.0f;
    s_mini_alpha = ui_theme_open_anim(s_mini_open_ms, &m_sc, &s_mini_dy);
    s_mini_dy = 0.0f;
    (void)m_sc;
    g_mskin.menu_id = menu_id;
    g_mskin.sel = sel;
    g_mskin.count = num_items;
    g_mskin.is_preview = false;
    g_mskin.shift_x = 0.0f;
    g_mskin.scroll = 0.0f;
    g_mskin.row_hit_count = 0;
    g_mskin.side_hit_count = 0;
    g_mskin.footer_count = 0;
    float avail = 496.0f;
    s_mini_box_h = ceilf(UI_DIM_HDR_H + 12.0f + (float)num_items * 48.0f - 4.0f + 16.0f);
    s_mini_top_m = ceilf((avail - s_mini_box_h) * 0.5f + s_mini_dy);
    s_mini_line_y = ceilf(s_mini_top_m + UI_DIM_HDR_H);
    s_mini_sel_y0 = ceilf(s_mini_top_m + UI_DIM_HDR_H + 12.0f);
    s_mini_text_off = ceilf(s_mini_top_m - 32.0f);
    s_mini_xm = x_margin;
    CartThemePalette cp;
    if (st == VIEW_CARTRIDGE) ui_cart_palette(&cp);
    if (st == VIEW_CARTRIDGE) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, ui_alpha_mul(cp.backdrop, s_mini_alpha));
    } else if (st == VIEW_DECKISH) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 540.0f, ui_alpha_mul(gfx_rgba(0, 0, 0, 120), s_mini_alpha));
        gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(0, 0, 0, 255));
    } else if (st == VIEW_FLIXISH) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 540.0f, ui_alpha_mul(gfx_rgba(0, 0, 0, 148), s_mini_alpha));
        gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(10, 11, 15, 250));
    } else if (st == VIEW_NSWISH) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 540.0f, ui_alpha_mul(gfx_rgba(0, 0, 0, 165), s_mini_alpha));
        gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(30, 30, 30, 255));
    } else if (st == VIEW_XISH) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 540.0f, ui_alpha_mul(gfx_rgba(0, 0, 0, 165), s_mini_alpha));
        gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(20, 20, 20, 255));
    } else {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 540.0f, ui_alpha_mul(gfx_rgba(0, 0, 0, 165), s_mini_alpha));
        gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(12, 16, 26, 232));
    }
    float bx0 = 60.0f + x_margin;
    float bx1 = 900.0f - x_margin;
    float by0 = s_mini_top_m;
    float by1 = s_mini_top_m + s_mini_box_h;
    unsigned int title_col = gfx_rgba(255, 255, 255, 255);
    if (st == VIEW_CARTRIDGE) {
        ui_ps5_round_rect(bx0 - 2.0f, by0 + 5.0f, bx1 + 2.0f, by1 + 9.0f, 24, ui_alpha_mul(gfx_rgba(0, 0, 0, cp.is_dark ? 130 : 42), s_mini_alpha));
        ui_ps5_round_rect(bx0 - 1.0f, by0 - 1.0f, bx1 + 1.0f, by1 + 1.0f, 23, ui_alpha_mul(cp.surface_border, s_mini_alpha));
        ui_ps5_round_rect(bx0, by0, bx1, by1, 22, ui_alpha_mul(cp.surface_bg, s_mini_alpha));
        gfx_fill_rect(bx0 + UI_DIM_PAD_X, s_mini_line_y, (bx1 - bx0) - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(cp.surface_border, s_mini_alpha));
        title_col = cp.ink_primary;
    } else if (st == VIEW_PSISH) {
        ui_ps5_round_rect(bx0 - 1.0f, by0 - 1.0f, bx1 + 1.0f, by1 + 1.0f, 17, ui_alpha_mul(gfx_rgba(255, 255, 255, 68), s_mini_alpha));
        ui_ps5_round_rect(bx0, by0, bx1, by1, 16, ui_alpha_mul(gfx_rgba(18, 22, 34, 244), s_mini_alpha));
        gfx_fill_rect(bx0 + UI_DIM_PAD_X, s_mini_line_y, (bx1 - bx0) - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(gfx_rgba(255, 255, 255, 34), s_mini_alpha));
    } else if (st == VIEW_FLIXISH) {
        ui_ps5_round_rect(bx0 - 1.0f, by0 - 1.0f, bx1 + 1.0f, by1 + 1.0f, 13, ui_alpha_mul(gfx_rgba(42, 47, 61, 255), s_mini_alpha));
        ui_ps5_round_rect(bx0, by0, bx1, by1, 12, ui_alpha_mul(gfx_rgba(16, 18, 24, 252), s_mini_alpha));
        gfx_fill_rect(bx0 + UI_DIM_PAD_X, s_mini_line_y, (bx1 - bx0) - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(gfx_rgba(255, 255, 255, 24), s_mini_alpha));
    } else if (st == VIEW_DECKISH) {
        ui_ps5_round_rect(bx0 - 1.0f, by0 - 1.0f, bx1 + 1.0f, by1 + 1.0f, 9, ui_alpha_mul(gfx_rgba(56, 60, 67, 255), s_mini_alpha));
        ui_ps5_round_rect(bx0, by0, bx1, by1, 8, ui_alpha_mul(gfx_rgba(27, 30, 36, 252), s_mini_alpha));
        gfx_fill_rect(bx0 + UI_DIM_PAD_X, s_mini_line_y, (bx1 - bx0) - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(gfx_rgba(255, 255, 255, 28), s_mini_alpha));
    } else if (st == VIEW_XISH) {
        gfx_fill_rect(bx0 - 1.0f, by0 - 1.0f, (bx1 - bx0) + 2.0f, s_mini_box_h + 2.0f, ui_alpha_mul(gfx_rgba(72, 72, 72, 255), s_mini_alpha));
        gfx_fill_rect(bx0, by0, bx1 - bx0, s_mini_box_h, ui_alpha_mul(gfx_rgba(30, 30, 30, 252), s_mini_alpha));
        gfx_fill_rect(bx0, s_mini_line_y, bx1 - bx0, 1.0f, ui_alpha_mul(gfx_rgba(64, 64, 64, 255), s_mini_alpha));
    } else if (st == VIEW_NSWISH) {
        ui_ps5_round_rect(bx0 - 1.0f, by0 - 1.0f, bx1 + 1.0f, by1 + 1.0f, 5, ui_alpha_mul(gfx_rgba(92, 92, 92, 255), s_mini_alpha));
        ui_ps5_round_rect(bx0, by0, bx1, by1, 4, ui_alpha_mul(gfx_rgba(45, 45, 45, 252), s_mini_alpha));
        gfx_fill_rect(bx0 + UI_DIM_PAD_X, s_mini_line_y, (bx1 - bx0) - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(gfx_rgba(122, 122, 122, 255), s_mini_alpha));
    } else {
        ui_ps5_round_rect(bx0 - 1.0f, by0 - 1.0f, bx1 + 1.0f, by1 + 1.0f, 13, ui_alpha_mul(ui_theme_color(180), s_mini_alpha));
        ui_ps5_round_rect(bx0, by0, bx1, by1, 12, ui_alpha_mul(ui_panel_color(245), s_mini_alpha));
        gfx_fill_rect(bx0, s_mini_line_y, bx1 - bx0, 2.0f, ui_alpha_mul(gfx_rgba(255, 255, 255, 110), s_mini_alpha));
    }
    char hfit[128];
    gfx_fit_text(hfit, sizeof(hfit), title ? title : "", 21, (bx1 - bx0) - UI_DIM_PAD_X * 2.0f);
    gfx_draw_text(bx0 + UI_DIM_PAD_X, GFX_TEXT_MID(by0 + UI_DIM_HDR_H * 0.5f, 21), 21, ui_alpha_mul(title_col, s_mini_alpha), hfit);
}
void mskin_draw_mini_row(int row_idx, const char *label, const char *value, bool selected,
                         vita2d_texture *icon, int compat_status) {
    int st = g_app.cfg.ps5ViewStyle;
    CartThemePalette cp;
    if (st == VIEW_CARTRIDGE) ui_cart_palette(&cp);
    float bx0 = 60.0f + s_mini_xm;
    float bx1 = 900.0f - s_mini_xm;
    float ry0 = s_mini_sel_y0 + (float)row_idx * 48.0f;
    float ry1 = ry0 + UI_DIM_CTRL_H;
    float ty = GFX_TEXT_MID(ry0 + UI_DIM_CTRL_H * 0.5f, 20);
    if (selected) {
        if (s_mini_hl_y < 0.0f) s_mini_hl_y = ry0;
        else {
            float hd = ry0 - s_mini_hl_y;
            if (fabsf(hd) < 0.8f) s_mini_hl_y = ry0;
            else s_mini_hl_y += hd * ui_glide_alpha(22.0f);
        }
        float mhy0 = floorf(s_mini_hl_y + 0.5f);
        float mhy1 = mhy0 + UI_DIM_CTRL_H;
        float pin = input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS) ? 6.0f : 0.0f;
        float mbx0 = bx0 + UI_DIM_PAD_IN + pin, mbx1 = bx1 - UI_DIM_PAD_IN - pin;
        mhy0 += pin * 0.12f; mhy1 -= pin * 0.12f;
        if (st == VIEW_PSISH) {
            draw_ps5_sel_pill(mbx0, mbx1, mhy0, mhy1);
        } else if (st == VIEW_CARTRIDGE) {
            ui_ps5_round_rect(mbx0, mhy0, mbx1, mhy1, (int)(UI_DIM_CTRL_H * 0.5f), ui_alpha_mul(cp.pill_bg, s_mini_alpha));
        } else if (st == VIEW_FLIXISH) {
            gfx_fill_rect(mbx0, mhy0, mbx1 - mbx0, mhy1 - mhy0, ui_alpha_mul(gfx_rgba(32, 36, 46, 255), s_mini_alpha));
            gfx_fill_rect(mbx0, mhy0, 4.0f, mhy1 - mhy0, ui_alpha_mul(ui_steam_accent(255), s_mini_alpha));
        } else if (st == VIEW_DECKISH) {
            ui_ps5_round_rect(mbx0, mhy0, mbx1, mhy1, 4, ui_alpha_mul(gfx_rgba(78, 84, 94, 255), s_mini_alpha));
        } else if (st == VIEW_XISH) {
            draw_xs_box(mbx0, mbx1, mhy0, mhy1);
        } else if (st == VIEW_NSWISH) {
            draw_ns_box(mbx0, mbx1, mhy0, mhy1);
        } else {
            gfx_fill_rect(mbx0, mhy0, mbx1 - mbx0, mhy1 - mhy0, ui_alpha_mul(ui_theme_color(240), s_mini_alpha));
        }
    }
    if (g_mskin.row_hit_count < 64) {
        g_mskin.row_hits[g_mskin.row_hit_count].x0 = (int)(bx0 + UI_DIM_PAD_IN);
        g_mskin.row_hits[g_mskin.row_hit_count].x1 = (int)(bx1 - UI_DIM_PAD_IN);
        g_mskin.row_hits[g_mskin.row_hit_count].y0 = (int)ry0;
        g_mskin.row_hits[g_mskin.row_hit_count].y1 = (int)ry1;
        g_mskin.row_hits[g_mskin.row_hit_count].row = row_idx;
        g_mskin.row_hit_count++;
    }
    unsigned int fg = (st == VIEW_CARTRIDGE) ? (selected ? cp.pill_text : cp.ink_primary) : gfx_rgba(255, 255, 255, 255);
    unsigned int fg_dim = (st == VIEW_CARTRIDGE) ? (selected ? cp.pill_text : cp.ink_muted) : gfx_rgba(190, 200, 215, 180);
    fg = ui_alpha_mul(fg, s_mini_alpha);
    fg_dim = ui_alpha_mul(fg_dim, s_mini_alpha);
    float tx = bx0 + 32.0f;
    if (icon) {
        int ih = (int)vita2d_texture_get_height(icon);
        gfx_draw_image(icon, bx0 + 32.0f, ry0 + (UI_DIM_CTRL_H - (float)ih) * 0.5f);
        tx = bx0 + 132.0f;
    }
    bool is_dd = s_next_row_dd;
    s_next_row_dd = false;
    if (compat_status >= 0) {
        char ctxt[128];
        snprintf(ctxt, sizeof(ctxt), "%s  %s", label ? label : "", ui_compat_label(compat_status));
        gfx_draw_text(tx, ty, 20, fg, ctxt);
        float cw = (float)gfx_text_width(ctxt, 20);
        ui_compat_draw(tx + cw + 12.0f, ry0 + 9.0f, 26.0f, compat_status, fg);
        mskin_draw_dropdown_caret(bx1 - 36.0f, ry0 + 20.0f, selected ? fg : fg_dim);
    } else {
        float vx = (bx1 - bx0 > 500.0f) ? (float)lang_setting_x_offset(g_app.cfg.setLanguage) : (bx0 + 260.0f);
        float maxlw = (value && value[0]) ? (vx - tx - 16.0f) : ((bx1 - 32.0f) - tx - (is_dd ? 24.0f : 0.0f));
        gfx_draw_text_clipped(tx, ty, maxlw, 20, fg, label ? label : "");
        if (value && value[0]) {
            gfx_draw_text_clipped(vx, ty, (bx1 - 32.0f) - vx - (is_dd ? 20.0f : 0.0f), 20, fg, value);
        }
        if (is_dd) {
            mskin_draw_dropdown_caret(bx1 - 36.0f, ry0 + 20.0f, selected ? fg : fg_dim);
        }
    }
}
void mskin_end_mini(void) {
    MskinFooterItem fitems[4];
    for (int i = 0; i < g_mskin.footer_count; i++) {
        fitems[i].icon = g_mskin.footer[i].icon;
        fitems[i].label = g_mskin.footer[i].label;
    }
    mskin_draw_footer_hints(fitems, g_mskin.footer_count, g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
}
int mskin_check_side_hit(int tx, int ty) {
    for (int i = 0; i < g_mskin.side_hit_count; i++) {
        if (tx >= g_mskin.side_hits[i].x0 && tx <= g_mskin.side_hits[i].x1 &&
            ty >= g_mskin.side_hits[i].y0 && ty <= g_mskin.side_hits[i].y1) {
            return g_mskin.side_hits[i].idx;
        }
    }
    return -1;
}
void mskin_content_x(float *x0, float *x1) {
    int st = g_app.cfg.ps5ViewStyle;
    MskinKind kind = mskin_kind_for_menu(g_mskin.menu_id);
    bool side = (kind == MSK_SIDE);
    *x0 = (st == VIEW_NSWISH && side) ? 350.0f : (st == VIEW_XISH && side) ? XS_TX0
        : (st == VIEW_CARTRIDGE && !side) ? 116.0f
        : ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) && side) ? (DK_SIDE_W + 8.0f) : 60.0f;
    *x1 = (st == VIEW_XISH) ? XS_TX1 : (st == VIEW_NSWISH ? 896.0f : (st == VIEW_CARTRIDGE ? 844.0f : 900.0f));
}
void mskin_add_hit(int x0, int y0, int x1, int y1, int row) {
    if (g_mskin.is_preview || g_mskin.row_hit_count >= 64) return;
    g_mskin.row_hits[g_mskin.row_hit_count].x0 = x0;
    g_mskin.row_hits[g_mskin.row_hit_count].x1 = x1;
    g_mskin.row_hits[g_mskin.row_hit_count].y0 = y0;
    g_mskin.row_hits[g_mskin.row_hit_count].y1 = y1;
    g_mskin.row_hits[g_mskin.row_hit_count].row = row;
    g_mskin.row_hit_count++;
}
int mskin_check_row_hit(int tx, int ty) {
    for (int i = 0; i < g_mskin.row_hit_count; i++) {
        if (tx >= g_mskin.row_hits[i].x0 && tx <= g_mskin.row_hits[i].x1 &&
            ty >= g_mskin.row_hits[i].y0 && ty <= g_mskin.row_hits[i].y1) {
            return g_mskin.row_hits[i].row;
        }
    }
    return -1;
}
void mskin_dd_open(int menu_id, int row_idx, const MskinDdOpt *opts, int count, int cur_1based,
                   bool multi, bool center, MskinDdCommitFn on_commit, MskinDdToggleFn on_toggle, void *user) {
    if (!opts || count <= 0) return;
    if (count > MSKIN_DD_MAX_OPTS) count = MSKIN_DD_MAX_OPTS;
    memset(&s_dd, 0, sizeof(s_dd));
    s_dd.open = true;
    s_dd.menu_id = menu_id;
    s_dd.row_idx = row_idx;
    memcpy(s_dd.opts, opts, sizeof(MskinDdOpt) * (size_t)count);
    s_dd.count = count;
    s_dd.cur = multi ? -1 : ((cur_1based >= 1 && cur_1based <= count) ? cur_1based : 1);
    s_dd.sel = (cur_1based >= 1 && cur_1based <= count) ? cur_1based : 1;
    s_dd.multi = multi;
    s_dd.center = center;
    s_dd.follow = true;
    s_dd.rowH = 40.0f;
    s_dd.on_commit = on_commit;
    s_dd.on_toggle = on_toggle;
    s_dd.user = user;
    s_dd.open_ms = sys_get_time_ms();
    s_dd.hl_y = -1.0f;
}
void mskin_dd_open_at(float anchor_x0, float anchor_y0, float anchor_x1, float anchor_y1, bool right_flyout,
                      const MskinDdOpt *opts, int count, int cur_1based, MskinDdCommitFn on_commit, void *user) {
    if (!opts || count <= 0) return;
    if (count > MSKIN_DD_MAX_OPTS) count = MSKIN_DD_MAX_OPTS;
    memset(&s_dd, 0, sizeof(s_dd));
    s_dd.open = true;
    s_dd.menu_id = g_app.show_menu;
    s_dd.row_idx = 0;
    memcpy(s_dd.opts, opts, sizeof(MskinDdOpt) * (size_t)count);
    s_dd.count = count;
    s_dd.cur = (cur_1based >= 1 && cur_1based <= count) ? cur_1based : 1;
    s_dd.sel = s_dd.cur;
    s_dd.multi = false;
    s_dd.center = false;
    s_dd.anchored = true;
    s_dd.right_flyout = right_flyout;
    s_dd.anc_x0 = anchor_x0;
    s_dd.anc_y0 = anchor_y0;
    s_dd.anc_x1 = anchor_x1;
    s_dd.anc_y1 = anchor_y1;
    s_dd.follow = true;
    s_dd.rowH = 40.0f;
    s_dd.on_commit = on_commit;
    s_dd.on_toggle = NULL;
    s_dd.user = user;
    s_dd.open_ms = sys_get_time_ms();
    s_dd.hl_y = -1.0f;
}
void mskin_dd_open_at_multi(float anchor_x0, float anchor_y0, float anchor_x1, float anchor_y1, bool right_flyout,
                            const MskinDdOpt *opts, int count, int cur_1based,
                            MskinDdToggleFn on_toggle, MskinDdCommitFn on_close, void *user) {
    mskin_dd_open_at(anchor_x0, anchor_y0, anchor_x1, anchor_y1, right_flyout,
                     opts, count, cur_1based, on_close, user);
    if (s_dd.open) {
        s_dd.multi = true;
        s_dd.on_toggle = on_toggle;
    }
}
void mskin_dd_set_header(const char *header) {
    if (!s_dd.open) return;
    snprintf(s_dd.header, sizeof(s_dd.header), "%s", header ? header : "");
    s_dd.widths_valid = false;
}
void mskin_toast_show(const char *msg, uint32_t duration_ms) {
    if (!msg || !msg[0]) { s_toast.active = false; return; }
    snprintf(s_toast.msg, sizeof(s_toast.msg), "%s", msg);
    s_toast.open_ms = sys_get_time_ms();
    s_toast.until_ms = s_toast.open_ms + (uint64_t)(duration_ms > 0 ? duration_ms : 3000);
    s_toast.active = true;
}
static void dd_finish_multi_close(void) {
    MskinDdCommitFn fn = s_dd.on_commit;
    MskinDdToggleFn tfn = s_dd.on_toggle;
    void *usr = s_dd.user;
    int checked = 0;
    for (int i = 0; i < s_dd.count; i++) {
        if (s_dd.opts[i].checked) checked++;
    }
    s_dd.open = false;
    if (s_dd.multi) {
        if (s_dd.anchored && checked > 0 && tfn) {
            tfn(s_dd.opts, s_dd.count, usr);
            config_save();
        }
        if (fn) {
            fn(checked, usr);
        }
    }
}
void mskin_dd_close(void) {
    s_dd.open = false;
}
bool mskin_dd_is_open(void) {
    return s_dd.open;
}
bool mskin_dd_is_multi_menu(int menu_id) {
    return s_dd.open && s_dd.multi && s_dd.menu_id == menu_id;
}
void mskin_mark_dropdown(void) {
    s_next_row_dd = true;
}
void mskin_draw_dropdown_caret(float x, float y, unsigned int col) {
    vita2d_color_vertex *vs = (vita2d_color_vertex *)vita2d_pool_memalign(
        3 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
    if (!vs) return;
    vs[0] = (vita2d_color_vertex){ x,        y,        0.5f, col };
    vs[1] = (vita2d_color_vertex){ x + 9.0f, y,        0.5f, col };
    vs[2] = (vita2d_color_vertex){ x + 4.5f, y + 5.5f, 0.5f, col };
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, vs, 3);
}
static void dd_update_geom(void) {
    int st = g_app.cfg.ps5ViewStyle;
    int n = s_dd.count;
    float rowH = s_dd.rowH;
    bool anc = (st == VIEW_NSWISH || st == VIEW_XISH);
    float clipTop = s_dd.anchored ? 18.0f : (anc ? 67.0f : 40.0f);
    float clipBot = s_dd.anchored ? 526.0f : (anc ? 486.0f : 492.0f);
    if (!s_dd.widths_valid) {
        float mw = 0.0f;
        for (int i = 0; i < n; i++) {
            float lw = (float)gfx_text_width(s_dd.opts[i].label, 21) + (s_dd.opts[i].has_rgb ? 30.0f : 0.0f);
            if (lw > mw) mw = lw;
        }
        s_dd.max_lw = mw;
        s_dd.hdr_w = s_dd.header[0] ? ((float)gfx_text_width(s_dd.header, 17) + 28.0f) : 0.0f;
        s_dd.widths_valid = true;
    }
    float max_lw = s_dd.max_lw;
    int V = (n < 7) ? n : 7;
    float hdrH = s_dd.header[0] ? 30.0f : 0.0f;
    float h = (float)V * rowH + 14.0f + hdrH;
    float hdr_w = s_dd.hdr_w;
    float w = s_dd.anchored
            ? fminf(440.0f, fmaxf(230.0f, fmaxf(max_lw + 64.0f, hdr_w)))
            : fminf(460.0f, fmaxf(320.0f, fmaxf(max_lw + 84.0f, hdr_w)));
    float x0 = 0.0f;
    float top = 0.0f;
    if (s_dd.anchored) {
        if (s_dd.right_flyout) {
            x0 = s_dd.anc_x1 + 8.0f;
            if (x0 + w > 940.0f) x0 = s_dd.anc_x0 - w - 8.0f;
            top = s_dd.anc_y0 - 6.0f;
            if (top + h > clipBot) top = clipBot - h;
            if (top < clipTop) top = clipTop;
        } else {
            float acx = (s_dd.anc_x0 + s_dd.anc_x1) * 0.5f;
            x0 = floorf(acx - w * 0.5f + 0.5f);
            float below = clipBot - (s_dd.anc_y1 + 6.0f);
            float above = (s_dd.anc_y0 - 6.0f) - clipTop;
            if (below >= h || below >= above) top = s_dd.anc_y1 + 6.0f;
            else top = s_dd.anc_y0 - 6.0f - h;
            if (top < clipTop) top = clipTop;
            if (top + h > clipBot) top = clipBot - h;
        }
        if (x0 < 20.0f) x0 = 20.0f;
        if (x0 + w > 940.0f) x0 = 940.0f - w;
    } else {
        float rowTop = 0.0f;
        if (anc) {
            if (s_dd.menu_id == 2) rowTop = 74.0f;
            else rowTop = g_mskin.has_sel_rect ? g_mskin.sel_y0 : (82.0f + (float)s_dd.row_idx * 47.0f - g_mskin.scroll);
            x0 = ((st == VIEW_XISH) ? 906.0f : 896.0f) - w;
        } else {
            rowTop = g_mskin.has_sel_rect ? g_mskin.sel_y0 : (82.0f + (float)s_dd.row_idx * 47.0f);
            float sh = ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) && mskin_side_row_for_menu(s_dd.menu_id) >= 0) ? DK_SIDE_W : 0.0f;
            x0 = (float)lang_setting_x_offset(g_app.cfg.setLanguage) - 12.0f + sh;
            if (x0 + w > 936.0f) x0 = 936.0f - w;
        }
        float rowBot = rowTop + 47.0f;
        float below = clipBot - (rowBot + 2.0f);
        float above = (rowTop - 2.0f) - clipTop;
        if (below >= 3.0f * rowH + 14.0f || below >= above) top = rowBot + 2.0f;
        else top = rowTop - 2.0f - h;
        if (s_dd.center) {
            w = fminf(480.0f, fmaxf(360.0f, max_lw + 96.0f));
            x0 = floorf((960.0f - w) * 0.5f);
            top = fmaxf(clipTop, floorf((500.0f - h) * 0.5f));
        }
    }
    float bot = top + h;
    float x1b = x0 + w;
    float hdrH2 = s_dd.header[0] ? 30.0f : 0.0f;
    float rowsTop = top + 7.0f + hdrH2;
    float visTop = fmaxf(rowsTop, clipTop);
    float visBot = fminf(rowsTop + (float)V * rowH, clipBot);
    int vis = (int)floorf((visBot - visTop) / rowH);
    if (vis < 1) vis = 1;
    if (vis > V) vis = V;
    if (s_dd.follow) {
        if (s_dd.sel - 1 < s_dd.top) s_dd.top = s_dd.sel - 1;
        if (s_dd.sel - 1 > s_dd.top + vis - 1) s_dd.top = s_dd.sel - vis;
        s_dd.follow = false;
    }
    int max_top = (n > vis) ? (n - vis) : 0;
    if (s_dd.top > max_top) s_dd.top = max_top;
    if (s_dd.top < 0) s_dd.top = 0;
    s_dd.vis = vis;
    s_dd.gx0 = x0;
    s_dd.gx1 = x1b;
    s_dd.gtop = fmaxf(top, clipTop);
    s_dd.gbot = fminf(bot, clipBot);
    s_dd.grows = rowsTop;
}
bool mskin_dd_update(void) {
    if (!s_dd.open) return false;
    if (s_dd.menu_id != g_app.show_menu) { s_dd.open = false; return false; }
    dd_update_geom();
    const InputState *in = input_get();
    int n = s_dd.count;
    int move = 0;
    if (input_repeated(SCE_CTRL_UP)) move = -1;
    else if (input_repeated(SCE_CTRL_DOWN)) move = 1;
    if (move != 0) {
        bool fresh = input_pressed(SCE_CTRL_UP) || input_pressed(SCE_CTRL_DOWN);
        s_dd.sel += move;
        if (s_dd.sel < 1) s_dd.sel = fresh ? n : 1;
        else if (s_dd.sel > n) s_dd.sel = fresh ? 1 : n;
        s_dd.follow = true;
        audio_play_click();
    }
    if (in->touch_down) {
        if (!s_dd.t_down) {
            s_dd.t_down = true;
            s_dd.t_moved = false;
            s_dd.t_sx = s_dd.t_ly = (float)in->touch_y;
            s_dd.t_sx = (float)in->touch_x;
            s_dd.t_sy = (float)in->touch_y;
            s_dd.t_acc = 0.0f;
        } else {
            if (fabsf((float)in->touch_y - s_dd.t_sy) > 10.0f) s_dd.t_moved = true;
            if (s_dd.t_moved) {
                s_dd.t_acc += (float)in->touch_y - s_dd.t_ly;
                s_dd.t_ly = (float)in->touch_y;
                int maxTop = (n > s_dd.vis) ? (n - s_dd.vis) : 0;
                while (s_dd.t_acc >= s_dd.rowH) {
                    s_dd.t_acc -= s_dd.rowH;
                    if (s_dd.top > 0) s_dd.top--;
                }
                while (s_dd.t_acc <= -s_dd.rowH) {
                    s_dd.t_acc += s_dd.rowH;
                    if (s_dd.top < maxTop) s_dd.top++;
                }
            }
        }
    } else if (s_dd.t_down) {
        s_dd.t_down = false;
        if (!s_dd.t_moved) {
            if (s_dd.t_sx >= s_dd.gx0 && s_dd.t_sx <= s_dd.gx1 &&
                s_dd.t_sy >= s_dd.gtop && s_dd.t_sy <= s_dd.gbot) {
                int k = (int)floorf((s_dd.t_sy - s_dd.grows) / s_dd.rowH);
                int idx = s_dd.top + k + 1;
                if (k >= 0 && idx >= 1 && idx <= n) {
                    s_dd.sel = idx;
                    if (s_dd.multi) {
                        if (!s_dd.opts[s_dd.sel - 1].none) {
                            s_dd.opts[s_dd.sel - 1].checked = !s_dd.opts[s_dd.sel - 1].checked;
                            if (!s_dd.anchored && s_dd.on_toggle) s_dd.on_toggle(s_dd.opts, s_dd.count, s_dd.user);
                            audio_play_click();
                        }
                    } else {
                        MskinDdCommitFn fn = s_dd.on_commit;
                        void *usr = s_dd.user;
                        int sel_i = s_dd.sel;
                        s_dd.open = false;
                        audio_play_click();
                        if (fn) fn(sel_i, usr);
                        config_save();
                    }
                    return true;
                }
            } else {
                if (s_dd.multi && s_dd.menu_id == 5) {
                    s_dd.open = false;
                } else {
                    dd_finish_multi_close();
                }
                return true;
            }
        }
    }
    if (input_accept_pressed()) {
        if (s_dd.multi) {
            if (!s_dd.opts[s_dd.sel - 1].none) {
                s_dd.opts[s_dd.sel - 1].checked = !s_dd.opts[s_dd.sel - 1].checked;
                if (!s_dd.anchored && s_dd.on_toggle) s_dd.on_toggle(s_dd.opts, s_dd.count, s_dd.user);
                audio_play_click();
            }
        } else {
            MskinDdCommitFn fn = s_dd.on_commit;
            void *usr = s_dd.user;
            int sel_i = s_dd.sel;
            s_dd.open = false;
            audio_play_click();
            if (fn) fn(sel_i, usr);
            config_save();
        }
        return true;
    }
    if (s_dd.multi && input_pressed(SCE_CTRL_START)) {
        audio_play_click();
        dd_finish_multi_close();
        return true;
    }
    if (input_cancel_pressed()) {
        audio_play_click();
        if (s_dd.multi && s_dd.menu_id == 5) {
            s_dd.open = false;
        } else {
            dd_finish_multi_close();
        }
        return true;
    }
    return true;
}
static void dd_theme_colors(unsigned int *edge_out, unsigned int *box_out,
                            unsigned int *txt_out, unsigned int *acc_out) {
    int st = g_app.cfg.ps5ViewStyle;
    bool nsw = (st == VIEW_NSWISH);
    bool xsh = (st == VIEW_XISH);
    bool dk  = ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)));
    bool ps  = (st == VIEW_PSISH);
    if (nsw) { *edge_out = gfx_rgba(110, 110, 110, 255); *box_out = gfx_rgba(36, 36, 36, 252); }
    else if (ps) { *edge_out = gfx_rgba(255, 255, 255, 72); *box_out = gfx_rgba(18, 20, 28, 248); }
    else if ((st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) { *edge_out = gfx_rgba(44, 49, 62, 230); *box_out = gfx_rgba(18, 20, 26, 252); }
    else if (dk) { *edge_out = gfx_rgba(70, 80, 96, 255); *box_out = gfx_rgba(24, 30, 40, 252); }
    else if (xsh) { *edge_out = gfx_rgba(92, 96, 94, 255); *box_out = gfx_rgba(30, 30, 30, 252); }
    else { *edge_out = ui_theme_color(200); *box_out = ui_panel_color(248); }
    *txt_out = dk ? gfx_rgba(220, 226, 236, 255) : gfx_rgba(255, 255, 255, 255);
    if (st == VIEW_CARTRIDGE) {
        CartThemePalette p; ui_cart_palette(&p);
        *edge_out = p.surface_border; *box_out = p.surface_bg;
        *txt_out = *acc_out = p.ink_primary;
        return;
    }
    *acc_out = nsw ? gfx_rgba(0, 222, 176, 255)
             : (((st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)) ? ui_steam_accent(255)
             : (dk ? gfx_rgba(26, 159, 255, 255)
             : (xsh ? ui_xbox_hl(255)
             : (ps ? ui_ps5_hl(255) : ui_theme_color(255)))));
}
static void draw_themed_card(float x0, float top, float x1b, float bot,
                             float clipTop, float clipBot,
                             unsigned int edge, unsigned int box) {
    int st = g_app.cfg.ps5ViewStyle;
    bool nsw = (st == VIEW_NSWISH);
    bool xsh = (st == VIEW_XISH);
    bool dk  = ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)));
    bool ps  = (st == VIEW_PSISH);
    bool inside = (top >= clipTop && bot <= clipBot);
    if ((ps || dk || (!nsw && !xsh)) && inside) {
        int rad = ps ? 16 : (st == VIEW_CARTRIDGE ? 20 : (st == VIEW_FLIXISH ? 12 : 8));
        ui_ps5_round_rect(x0 - 2.0f, top + 5.0f, x1b + 2.0f, bot + 9.0f, rad + 2, gfx_rgba(0, 0, 0, 128));
        ui_ps5_round_rect(x0 - 1.0f, top - 1.0f, x1b + 1.0f, bot + 1.0f, rad + 1, edge);
        ui_ps5_round_rect(x0, top, x1b, bot, rad, box);
    } else {
        float cy0 = fmaxf(clipTop, top - 1.0f), cy1 = fminf(clipBot, bot + 1.0f);
        if (cy1 > cy0) {
            gfx_fill_rect(x0, cy0 + 5.0f, x1b - x0, cy1 - cy0, gfx_rgba(0, 0, 0, 115));
            gfx_fill_rect(x0 - 1.0f, cy0, (x1b - x0) + 2.0f, cy1 - cy0, edge);
        }
        cy0 = fmaxf(clipTop, top); cy1 = fminf(clipBot, bot);
        if (cy1 > cy0) gfx_fill_rect(x0, cy0, x1b - x0, cy1 - cy0, box);
    }
}
static void mskin_toast_draw(void) {
    if (!s_toast.active) return;
    uint64_t now = sys_get_time_ms();
    if (now >= s_toast.until_ms) {
        s_toast.active = false;
        return;
    }
    float t_in = ui_ease_out_cubic((float)(now - s_toast.open_ms) / 180.0f);
    float rem = (float)(s_toast.until_ms - now);
    float t_out = (rem < 144.0f) ? ui_ease_out_cubic(rem / 144.0f) : 1.0f;
    float anim = fminf(t_in, t_out);
    float sc = 0.95f + 0.05f * anim;
    unsigned int edge, box, txt_col, acc_col;
    dd_theme_colors(&edge, &box, &txt_col, &acc_col);
    float tw = (float)gfx_text_width(s_toast.msg, 18);
    float w = fminf(820.0f, fmaxf(260.0f, tw + 44.0f)) * sc;
    float h = 42.0f * sc;
    float x0 = floorf((SCREEN_W - w) * 0.5f);
    float top = 454.0f + (1.0f - anim) * 8.0f;
    draw_themed_card(x0, top, x0 + w, top + h, 0.0f, SCREEN_H, ui_alpha_mul(edge, anim), ui_alpha_mul(box, anim));
    gfx_draw_text_clipped(x0 + 22.0f * sc, top + 11.0f * sc, w - 44.0f * sc, 18, ui_alpha_mul(txt_col, anim), s_toast.msg);
}
void mskin_dd_draw(void) {
    mskin_toast_draw();
    if (!s_dd.open || s_dd.menu_id != g_app.show_menu) return;
    dd_update_geom();
    int st = g_app.cfg.ps5ViewStyle;
    bool nsw = (st == VIEW_NSWISH);
    bool xsh = (st == VIEW_XISH);
    bool dk  = ((st == VIEW_DECKISH || (st == VIEW_FLIXISH || st == VIEW_CARTRIDGE)));
    bool ps  = (st == VIEW_PSISH);
    bool anc = (nsw || xsh);
    float clipTop = s_dd.anchored ? 18.0f : (anc ? 67.0f : 40.0f);
    float clipBot = s_dd.anchored ? 526.0f : (anc ? 486.0f : 492.0f);
    int V = (s_dd.count < 7) ? s_dd.count : 7;
    float rowH = s_dd.rowH;
    float hdrH = s_dd.header[0] ? 30.0f : 0.0f;
    float x0 = s_dd.gx0, x1b = s_dd.gx1;
    float top = s_dd.grows - 8.0f - hdrH;
    float bot = top + (float)V * rowH + 16.0f + hdrH;
    float dd_elapsed = (float)(sys_get_time_ms() - s_dd.open_ms);
    float dd_anim = ui_ease_out_cubic(dd_elapsed / 180.0f);
    float dd_sc = 0.95f + 0.05f * dd_anim;
    float orig_x = s_dd.center ? (x0 + x1b) * 0.5f : (s_dd.anchored ? (s_dd.right_flyout ? x0 : x1b) : x1b);
    float orig_y = s_dd.center ? (top + bot) * 0.5f : top;
    x0 = orig_x + (x0 - orig_x) * dd_sc;
    x1b = orig_x + (x1b - orig_x) * dd_sc;
    top = orig_y + (top - orig_y) * dd_sc;
    bot = orig_y + (bot - orig_y) * dd_sc;
    if (s_dd.center) {
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, ui_alpha_mul(gfx_rgba(0, 0, 0, 128), dd_anim));
    }
    unsigned int edge, box, txt_col, acc_col;
    dd_theme_colors(&edge, &box, &txt_col, &acc_col);
    draw_themed_card(x0, top, x1b, bot, clipTop, clipBot, ui_alpha_mul(edge, dd_anim), ui_alpha_mul(box, dd_anim));
    if (s_dd.header[0] && top + 4.0f >= clipTop) {
        gfx_draw_text_clipped(x0 + 14.0f, top + 8.0f, (x1b - x0) - 28.0f, 17, acc_col, s_dd.header);
        gfx_fill_rect(x0 + 10.0f, top + 31.0f, (x1b - x0) - 20.0f, 1.0f, st == VIEW_CARTRIDGE ? gfx_rgba(216, 216, 224, 255) : gfx_rgba(255, 255, 255, 36));
    }
    for (int k = 0; k < V; k++) {
        int i = s_dd.top + k + 1;
        if (i > s_dd.count) break;
        float y = orig_y + ((s_dd.grows + (float)k * rowH) - orig_y) * dd_sc;
        float row_stagger = ui_ease_out_cubic((dd_elapsed - (float)k * 30.0f) / 150.0f);
        bool whole = (y >= clipTop && y + rowH <= clipBot);
        bool selected = (i == s_dd.sel);
        if (selected) {
            if (s_dd.hl_y < 0.0f) s_dd.hl_y = y;
            else {
                float hd = y - s_dd.hl_y;
                if (fabsf(hd) < 0.8f) s_dd.hl_y = y;
                else s_dd.hl_y += hd * ui_glide_alpha(22.0f);
            }
            float dhy = floorf(s_dd.hl_y + 0.5f);
            float dpin = input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS) ? 6.0f : 0.0f;
            float dx0 = x0 + dpin, dx1 = x1b - dpin;
            if (nsw) {
                float a0 = fmaxf(clipTop, dhy), a1 = fminf(clipBot, dhy + rowH);
                if (a1 > a0) gfx_fill_rect(dx0 + 4.0f, a0, (dx1 - dx0) - 8.0f, a1 - a0, gfx_rgba(38, 184, 226, 255));
                a0 = fmaxf(clipTop, dhy + 3.0f); a1 = fminf(clipBot, dhy + rowH - 3.0f);
                if (a1 > a0) gfx_fill_rect(dx0 + 7.0f, a0, (dx1 - dx0) - 14.0f, a1 - a0, gfx_rgba(22, 26, 30, 255));
            } else if (xsh) {
                float a0 = fmaxf(clipTop, dhy), a1 = fminf(clipBot, dhy + rowH);
                if (a1 > a0) draw_xs_box(dx0 + 4.0f, dx1 - 4.0f, a0, a1);
            } else if (ps) {
                if (whole) draw_ps5_sel_pill(dx0 + 6.0f, dx1 - 6.0f, dhy, dhy + rowH);
                else {
                    float a0 = fmaxf(clipTop, dhy), a1 = fminf(clipBot, dhy + rowH);
                    if (a1 > a0) gfx_fill_rect(dx0 + 6.0f, a0, (dx1 - dx0) - 12.0f, a1 - a0, gfx_rgba(30, 31, 40, 255));
                }
            } else if (st == VIEW_CARTRIDGE) {
                CartThemePalette p; ui_cart_palette(&p);
                float a0 = fmaxf(clipTop, dhy + 2.0f), a1 = fminf(clipBot, dhy + rowH - 2.0f);
                if (a1 > a0) ui_ps5_round_rect(dx0 + 6.0f, a0, dx1 - 6.0f, a1, (int)((a1 - a0) * 0.5f), p.pill_bg);
            } else if (st == VIEW_FLIXISH) {
                float a0 = fmaxf(clipTop, dhy), a1 = fminf(clipBot, dhy + rowH);
                if (a1 > a0) {
                    gfx_fill_rect(dx0 + 2.0f, a0, (dx1 - dx0) - 4.0f, a1 - a0, gfx_rgba(32, 36, 46, 255));
                    gfx_fill_rect(dx0 + 2.0f, a0, 4.0f, a1 - a0, ui_steam_accent(255));
                }
            } else if (dk) {
                if (whole) ui_ps5_round_rect(dx0 + 6.0f, dhy + 2.0f, dx1 - 6.0f, dhy + rowH - 2.0f, 7, gfx_rgba(66, 74, 88, 255));
                else {
                    float a0 = fmaxf(clipTop, dhy), a1 = fminf(clipBot, dhy + rowH);
                    if (a1 > a0) gfx_fill_rect(dx0 + 4.0f, a0, (dx1 - dx0) - 8.0f, a1 - a0, gfx_rgba(66, 74, 88, 255));
                }
            } else {
                float a0 = fmaxf(clipTop, dhy), a1 = fminf(clipBot, dhy + rowH);
                if (a1 > a0) ui_ps5_round_rect(dx0 + 5.0f, a0 + 1.0f, dx1 - 5.0f, a1 - 1.0f, 6, ui_theme_color(235));
            }
        }
        if (whole) {
            const MskinDdOpt *o = &s_dd.opts[i - 1];
            float tx = x0 + 22.0f;
            if (o->has_rgb) {
                float cy = y + rowH * 0.5f, cx = x0 + 30.0f;
                ui_ps5_round_rect(cx - 11.0f, cy - 11.0f, cx + 11.0f, cy + 11.0f, 11, gfx_rgba(255, 255, 255, 190));
                ui_ps5_round_rect(cx - 9.0f, cy - 9.0f, cx + 9.0f, cy + 9.0f, 9, gfx_rgba(o->rgb[0], o->rgb[1], o->rgb[2], 255));
                tx = x0 + 52.0f;
            }
            char fitted[128];
            gfx_fit_text(fitted, sizeof(fitted), o->label, 21, x1b - tx - (s_dd.multi ? 56.0f : 42.0f));
            unsigned int item_col = (i == s_dd.cur && nsw) ? gfx_rgba(0, 222, 176, 255) : txt_col;
            if (selected && !nsw && !xsh && !ps && !dk) {
                unsigned int hl = ui_theme_color(235);
                unsigned int hr = (hl & 0xFFU), hg = ((hl >> 8) & 0xFFU), hb = ((hl >> 16) & 0xFFU);
                if (((hr * 299U + hg * 587U + hb * 114U) / 1000U) >= 165U) {
                    item_col = gfx_rgba(16, 20, 28, 255);
                }
            }
            if (selected && st == VIEW_CARTRIDGE) { CartThemePalette p; ui_cart_palette(&p); item_col = p.pill_text; }
            float ty_txt = st == VIEW_CARTRIDGE ? GFX_TEXT_MID(y + rowH * 0.5f, 21) : y + 7.0f;
            if (o->font_override > 0) {
                gfx_draw_text_font((MfFontId)(o->font_override - 1), tx, ty_txt, 21, ui_alpha_mul(item_col, row_stagger), fitted);
            } else {
                gfx_draw_text(tx, ty_txt, 21, ui_alpha_mul(item_col, row_stagger), fitted);
            }
            if (s_dd.multi) {
                float bx = x1b - 40.0f;
                float by = y + (rowH - 22.0f) * 0.5f;
                gfx_fill_rect(bx, by, 22.0f, 22.0f, st == VIEW_CARTRIDGE ? gfx_rgba(160, 160, 168, 255) : gfx_rgba(255, 255, 255, 190));
                gfx_fill_rect(bx + 2.0f, by + 2.0f, 18.0f, 18.0f, box);
                if (o->checked) {
                    gfx_fill_rect(bx + 2.0f, by + 2.0f, 18.0f, 18.0f, acc_col);
                    for (int kk = 0; kk <= 3; kk++)
                        gfx_fill_rect(bx + 4.0f + (float)kk, by + 10.0f + (float)kk, 3.0f, 3.0f, st == VIEW_CARTRIDGE ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(0, 0, 0, 255));
                    for (int kk = 0; kk <= 8; kk++)
                        gfx_fill_rect(bx + 7.0f + (float)kk, by + 13.0f - (float)kk, 3.0f, 3.0f, st == VIEW_CARTRIDGE ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(0, 0, 0, 255));
                }
            } else if (i == s_dd.cur) {
                float dy = y + rowH * 0.5f;
                ui_ps5_round_rect(x1b - 30.0f, dy - 5.0f, x1b - 20.0f, dy + 5.0f, 5, st == VIEW_CARTRIDGE ? item_col : acc_col);
            }
        }
    }
    if (s_dd.count > s_dd.vis && s_dd.vis > 0) {
        float trackTop = s_dd.grows;
        float trackH = (float)s_dd.vis * rowH;
        float barH = fmaxf(14.0f, trackH * (float)s_dd.vis / (float)s_dd.count);
        int denom = (s_dd.count - s_dd.vis > 1) ? (s_dd.count - s_dd.vis) : 1;
        float barY = trackTop + (trackH - barH) * (float)s_dd.top / (float)denom;
        unsigned int bcol = nsw ? gfx_rgba(110, 110, 110, 255) : gfx_rgba(255, 255, 255, 190);
        gfx_fill_rect(x1b - 7.0f, fmaxf(clipTop, barY), 3.0f, fminf(clipBot, barY + barH) - fmaxf(clipTop, barY), bcol);
    }
}
bool mskin_bgimp_active(void) {
    return s_bgimp.active;
}
void mskin_bgimp_tick(void) {
    if (!s_bgimp.active) return;
    if (input_cancel_pressed()) s_bgimp.cancel = true;
    if (s_bgimp.cancel || s_bgimp.idx >= s_bgimp.total) {
        s_bgimp.active = false;
        char msg[160];
        snprintf(msg, sizeof(msg), "%sChecked %d games. LiveArea backgrounds ready for %d.",
                 s_bgimp.cancel ? "Stopped. " : "", s_bgimp.idx, s_bgimp.ready_count);
        input_msg_alert(msg);
        return;
    }
    uint64_t t0 = sys_get_time_ms();
    char p1[512], p2[512];
    do {
        int gi = s_bgimp.app_indices[s_bgimp.idx++];
        if (gi >= 0 && gi < g_app.all_games.count) {
            const GameEntry *g = &g_app.all_games.items[gi];
            snprintf(p1, sizeof(p1), "%s/sce_sys/livearea/contents/bg.png", g->game_path);
            snprintf(p2, sizeof(p2), "%s/sce_sys/livearea/contents/bg0.png", g->game_path);
            if (sys_does_file_exist(p1) || sys_does_file_exist(p2)) {
                s_bgimp.ready_count++;
            }
        }
    } while (s_bgimp.idx < s_bgimp.total && (sys_get_time_ms() - t0) < 20);
}
void mskin_bgimp_draw(void) {
    if (!s_bgimp.active) return;
    gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(0, 0, 0, 190));
    gfx_fill_rect(200.0f, 200.0f, 560.0f, 144.0f, gfx_rgba(30, 30, 36, 255));
    gfx_draw_text(230.0f, 218.0f, 22, gfx_rgba(255, 255, 255, 255), lang_get(LK_Preparing_livearea_bg));
    float frac = (s_bgimp.total > 0) ? ((float)s_bgimp.idx / (float)s_bgimp.total) : 0.0f;
    gfx_fill_rect(230.0f, 270.0f, 500.0f, 16.0f, gfx_rgba(70, 70, 78, 255));
    if (frac > 0.0f) gfx_fill_rect(230.0f, 270.0f, 500.0f * frac, 16.0f, gfx_rgba(255, 255, 255, 255));
    char status[128];
    snprintf(status, sizeof(status), "%d / %d   (%d%%)   %s: stop",
             s_bgimp.idx, s_bgimp.total, (int)(frac * 100.0f), lang_get(LK_Back));
    gfx_draw_text(230.0f, 298.0f, 20, gfx_rgba(200, 200, 200, 255), status);
}
