#include <stdlib.h>
#include "ui/view_deckish.h"
#include "ui/ui_common.h"
#include "ui/ui_grid.h"
#include "ui/menus_skin.h"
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

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Exact original Deckish 3-tier homescreen geometry (Hero UP <-> Main <-> Full Recents DOWN) */
#define DK_LEFT       40.0f
#define DK_COVER_LEFT 42.0f
#define DK_CY (170.0f + DK_SHIFT)
#define DK_CW (160.0f * ui_cover_size_mul())
#define DK_CH (210.0f * ui_cover_size_mul())
#define DK_SH fmaxf(DK_CH, fminf((210.0f + 82.0f * ui_focus_zoom_mul()) * ui_cover_size_mul(), 380.0f))
#define DK_SW (DK_CW + (DK_SH - DK_CH) * (60.0f / 82.0f))
#define DK_TOPH fmaxf(DK_SH, DK_CH)
#define DK_EXTRA fmaxf(0.0f, DK_TOPH - 300.0f)
#define DK_SHIFT fmaxf(0.0f, (DK_TOPH - 292.0f) * 0.5f - 8.0f)
#define DK_GAP        12.0f
#define DK_TITLE_Y (286.0f + DK_EXTRA)
#define DK_INFO_Y (316.0f + DK_EXTRA)
#define DK_PILL_Y (380.0f + DK_EXTRA)
#define DK_PILL_H     34.0f
#define DK_LABEL_Y (406.0f + DK_EXTRA)
#define DK_RECENT_Y (432.0f + DK_EXTRA)
#define DK_RCW        152.0f
#define DK_RCH        214.0f
#define DK_RGAP       18.0f
#define DK_RECENT_N   5
#define DK_HMAX       3
#define DK_PAGE_DROP  250.0f
#define DK_ROW_DROP   213.0f
#define STORE_PANEL_W 300.0f

static float s_hz = 1.0f;
static bool  s_hero = true;
static int   s_sec = 0; /* 0 = cards, 1 = tabs */
static bool  s_stick_lock = false;

/* Smooth vertical scroll offset for Hero <-> Main <-> Full Recents transitions */
static float s_yoff_smooth = 0.0f;

/* Smooth secondary scroller & highlight */
static float s_cs = 0.0f;
static float s_ca = 0.0f;
static int   s_cs_tab = 1;
static int   s_cs_tot = -1;

/* Fast wide-hero tile expansion (matches Image 3 wide selected tile with top-right logo) */
static uint64_t s_dwell_t0 = 0;
static bool     s_dwell_fired = false;
static int      s_dwell_p = -1;
static int      s_dwell_cat = -999;
static int      s_wide_state = 0; /* 0=none, 1=on, 2=closing */
static const GameEntry *s_wide_file = NULL;
static int      s_wide_l = 0;
static float    s_wide_W = 0.0f;

/* Cached file size & playtime (settled only, avoids synchronous ux0: reads mid-scroll) */
static const GameEntry *s_dk_size_file = NULL;
static char s_dk_size_str[32] = "-";
static const GameEntry *s_dk_pt_file = NULL;
static bool s_dk_pt_ok = false;
static char s_dk_pt_str[48] = "";

static bool dk_cached_playtime(const GameEntry *g, char *out, size_t max_len) {
    if (!g || !out || max_len == 0) return false;
    out[0] = '\0';
    if (s_dk_pt_file == g) {
        if (!s_dk_pt_ok) return false;
        snprintf(out, max_len, "%s", s_dk_pt_str);
        return true;
    }
    if (g_ui.settle < 10) return false;
    s_dk_pt_file = g;
    s_dk_pt_ok = plugin_get_playtime(g->name, s_dk_pt_str, sizeof(s_dk_pt_str)) && s_dk_pt_str[0];
    if (!s_dk_pt_ok) return false;
    snprintf(out, max_len, "%s", s_dk_pt_str);
    return true;
}

/* Hold repeat */
static int      s_dk_hold_dir = 0;
static uint64_t s_dk_hold_t0 = 0;
static uint64_t s_dk_hold_next = 0;

/* Store slide-out Start menu */
static UiHitRect s_store_items[8];
static UiHitRect s_store_panel = {0};

static bool hit_rect(const UiHitRect *r, float px, float py) {
    return (r->x1 > r->x0 && px >= r->x0 && px <= r->x1 && py >= r->y0 && py <= r->y1);
}

void view_deckish_reset(void) {
    int total = g_app.active_view_list.count;
    int p = (total > 0) ? (g_app.selected_index + 1) : 1;
    g_ui.scroll = (float)p;
    g_ui.target = (float)p;
    g_ui.prev_p = p;
    g_ui.scroll_cat = g_app.current_category;
    g_ui.scroll_total = total;
    g_ui.steam_focus = 0;
    g_ui.steam_hoff = 0.0f;
    g_ui.steam_ha = 0.0f;
    g_ui.steam_tab = config_has_whats_new() ? 0 : 1;
    g_ui.steam_rsel = 1;
    g_ui.steam_roff = 0;
    s_hero = true;
    s_hz = 1.0f;
    s_sec = 0;
    s_yoff_smooth = DK_PAGE_DROP;
    s_wide_state = 0;
    s_wide_W = 0.0f;
    s_wide_file = NULL;
    s_dwell_t0 = sys_get_time_ms();
    s_dwell_fired = false;
    g_ui.dk_veil_t = 1.0f;
    ui_fling_reset();
}

static float steam_hdrop(void) {
    return floorf(DK_PAGE_DROP * s_hz + 0.5f);
}

static float steam_yoff_target(void) {
    return ((g_ui.steam_focus == 1) ? -186.0f : 0.0f) + steam_hdrop();
}

static float steam_yoff(void) {
    return s_yoff_smooth;
}

static float steam_rowshift(void) {
    return floorf((DK_ROW_DROP - DK_PAGE_DROP) * s_hz + 0.5f);
}

/* Active DECKish lower-panel tabs:
   0 = "What's New" (temporary, shown only while games installed in last 24h exist),
   1 = Recent Games, 2 = Favorites, 3 = Homebrews, 4 = System Apps */
static int steam_get_tabs(int out_ids[5]) {
    int n = 0;
    if (config_has_whats_new()) out_ids[n++] = 0;
    out_ids[n++] = 1;
    out_ids[n++] = 2;
    out_ids[n++] = 3;
    out_ids[n++] = 4;
    return n;
}

static void steam_ensure_valid_tab(void) {
    if (g_ui.steam_tab == 0 && !config_has_whats_new()) {
        g_ui.steam_tab = 1;
        g_ui.steam_rsel = 1;
        g_ui.steam_roff = 0;
        s_cs_tab = -1;
    } else if (g_ui.steam_tab < 0 || g_ui.steam_tab > 4) {
        g_ui.steam_tab = 1;
    }
}

static const GameList *get_secondary_list(int tab, GameList *scratch_list) {
    if (tab == 0) {
        config_get_whats_new_games(scratch_list);
        return scratch_list;
    } else if (tab == 2) {
        gamelist_clear(scratch_list);
        for (int i = 0; i < g_app.all_games.count; i++) {
            if (g_app.all_games.items[i].is_favourite) {
                if (!g_app.all_games.items[i].is_hidden || g_app.cfg.showHidden) {
                    gamelist_add(scratch_list, &g_app.all_games.items[i]);
                }
            }
        }
        return scratch_list;
    } else if (tab == 3) {
        return cache_get_raw_category_list(2);
    } else if (tab == 4) {
        return cache_get_raw_category_list(47);
    }
    return &g_app.recently_played;
}

static const char *steam_tab_label(int tab) {
    if (tab == 0) return lang_get(LK_Whats_New);
    if (tab == 2) return lang_get(LK_Favorites);
    if (tab == 3) return lang_get(LK_Homebrews);
    if (tab == 4) return lang_get(LK_System_Apps);
    return lang_get(LK_Recent_Games);
}

static void steam_set_tab(int t) {
    if (t == 0 && !config_has_whats_new()) t = 1;
    if (t < 0 || t > 4) t = 1;
    if (t != g_ui.steam_tab) {
        g_ui.steam_tab = t;
        g_ui.steam_rsel = 1;
        g_ui.steam_roff = 0;
        s_cs_tab = -1;
    }
}

static void steam_step_tab(int dir) {
    int ids[5];
    int nt = steam_get_tabs(ids);
    int cur_i = 0;
    for (int i = 0; i < nt; i++) {
        if (ids[i] == g_ui.steam_tab) { cur_i = i; break; }
    }
    int nxt = (cur_i + dir + nt) % nt;
    steam_set_tab(ids[nxt]);
}

static void steam_outline_pill(float x1, float y1, float x2, float y2, float t, unsigned int col) {
    float h = y2 - y1;
    int ih = (int)h;
    float r = h * 0.5f;
    float ri = r - t;
    for (int row = 0; row < ih; row++) {
        float dy = fabsf((float)row + 0.5f - r);
        float o = floorf(r - sqrtf(fmaxf(0.0f, r * r - dy * dy)) + 0.5f);
        float ry = y1 + (float)row;
        if (dy >= ri) {
            gfx_fill_rect(x1 + o, ry, (x2 - o) - (x1 + o), 1.0f, col);
        } else {
            float i = floorf(r - sqrtf(ri * ri - dy * dy) + 0.5f);
            if (i > o) {
                gfx_fill_rect(x1 + o, ry, i - o, 1.0f, col);
                gfx_fill_rect(x2 - i, ry, i - o, 1.0f, col);
            }
        }
    }
}

static const char *dk_cached_size(const GameEntry *g) {
    if (!g) return "-";
    if (s_dk_size_file == g) return s_dk_size_str;
    if (g_ui.settle < 25) return "...";
    s_dk_size_file = g;
    if (!g->game_path[0]) { snprintf(s_dk_size_str, sizeof(s_dk_size_str), "-"); return s_dk_size_str; }
    int64_t bytes = sys_file_size(g->game_path);
    if (bytes <= 0 && g->is_directory) {
        char eboot[512];
        snprintf(eboot, sizeof(eboot), "%s/eboot.bin", g->game_path);
        bytes = sys_file_size(eboot);
    }
    if (bytes <= 0) snprintf(s_dk_size_str, sizeof(s_dk_size_str), "-");
    else if (bytes >= 1073741824LL) snprintf(s_dk_size_str, sizeof(s_dk_size_str), "%.2f GB", (double)bytes / 1073741824.0);
    else if (bytes >= 1048576LL) snprintf(s_dk_size_str, sizeof(s_dk_size_str), "%.1f MB", (double)bytes / 1048576.0);
    else snprintf(s_dk_size_str, sizeof(s_dk_size_str), "%.0f KB", (double)bytes / 1024.0);
    return s_dk_size_str;
}

static void launch_or_details_sec(const GameEntry *g, bool details) {
    if (!g) return;
    if (details) {
        if (ui_open_game_details(g)) {
            audio_play_deck_modal(true);
        }
        return;
    }
    const GameEntry *master = g;
    for (int t = 0; t < 48; t++) {
        for (int i = 0; i < g_app.by_apptype[t].count; i++) {
            const GameEntry *e = &g_app.by_apptype[t].items[i];
            if ((g->game_path[0] && strcmp(e->game_path, g->game_path) == 0) ||
                (!g->game_path[0] && strcmp(e->name, g->name) == 0)) {
                master = e;
                break;
            }
        }
    }
    audio_play_deck_launch();
    launcher_launch_game(master);
}

static void draw_store_menu_icon(int idx, float x, float y, unsigned int col) {
    if (idx == 0) {
        float cx = x + 20.0f;
        for (int r = 0; r <= 9; r++) gfx_fill_rect(cx - r - 1, y + 10 + r, (float)(2 * r + 2), 1.0f, col);
        gfx_fill_rect(cx + 4, y + 11, 3, 5, col);
        gfx_fill_rect(cx - 8, y + 20, 16, 4, col);
        gfx_fill_rect(cx - 8, y + 24, 6, 6, col);
        gfx_fill_rect(cx + 2, y + 24, 6, 6, col);
        return;
    }
    vita2d_texture *img = NULL;
    switch (idx) {
        case 1: img = g_ui_assets.xish_lib; break;
        case 2: img = g_ui_assets.xish_grid; break;
        case 3: img = g_ui_assets.fb_folder_closed; break;
        case 4: img = g_ui_assets.xish_search; break;
        case 5: img = g_ui_assets.xish_gear; break;
        case 6: img = g_ui_assets.setting_icon[SET_IC_OTHER]; break;
        case 7: img = g_ui_assets.mf_ic_exit; break;
        default: break;
    }
    if (!img) return;
    int w = (int)vita2d_texture_get_width(img);
    int h = (int)vita2d_texture_get_height(img);
    gfx_draw_image_tint(img, x + floorf((40.0f - w) * 0.5f), y + floorf((40.0f - h) * 0.5f), col);
}

static const char *store_menu_lbl(int idx) {
    switch (idx) {
        case 0: return lang_get(LK_Home);
        case 1: return "Library";
        case 2: return lang_get(LK_Store);
        case 3: return "Files";
        case 4: return lang_get(LK_Search);
        case 5: return lang_get(LK_Settings);
        case 6: return "PSVita Settings";
        case 7: return lang_get(LK_Exit);
        default: return "";
    }
}

static void activate_store_item(int idx) {
    audio_play_ps_click();
    if (idx != 2 && idx != 3) g_ui.store_open = false;
    switch (idx) {
        case 0:
            if (g_ui.grid_mode) ui_grid_toggle_layout(true);
            g_ui.steam_focus = 0;
            s_hero = true;
            break;
        case 1:
            if (!g_ui.grid_mode) ui_grid_toggle_layout(true);
            g_ui.gtab = true;
            break;
        case 2:
            ui_launch_default_app_at("store",
                (float)s_store_items[2].x0, (float)s_store_items[2].y0,
                (float)s_store_items[2].x1, (float)s_store_items[2].y1, true);
            if (!mskin_dd_is_open()) g_ui.store_open = false;
            break;
        case 3:
            ui_launch_default_app_at("files",
                (float)s_store_items[3].x0, (float)s_store_items[3].y0,
                (float)s_store_items[3].x1, (float)s_store_items[3].y1, true);
            if (!mskin_dd_is_open()) g_ui.store_open = false;
            break;
        case 4: ui_open_search(); break;
        case 5: g_app.show_menu = 2; break;
        case 6: launcher_launch_default_app("NPXS10015"); break;
        case 7: g_app.running = false; break;
        default: break;
    }
}

static void draw_store_overlay_and_footer(void) {
    float BAR_Y = 502.0f;
    float target = g_ui.store_open ? 0.0f : -STORE_PANEL_W;
    g_ui.store_px += (target - g_ui.store_px) * 0.36f;
    if (fabsf(target - g_ui.store_px) < 1.0f) g_ui.store_px = target;

    bool panel_vis = (g_ui.store_px > -STORE_PANEL_W + 1.0f);
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int black = gfx_rgba(0, 0, 0, 255);
    unsigned int grey  = gfx_rgba(176, 184, 196, 255);

    static float s_store_hl_y = -1.0f;
    if (!g_ui.store_open && !panel_vis) s_store_hl_y = -1.0f;

    if (panel_vis) {
        float px = floorf(g_ui.store_px);
        float t_open = fmaxf(0.0f, fminf(1.0f, (g_ui.store_px + STORE_PANEL_W) / STORE_PANEL_W));
        gfx_fill_rect(0, 0, SCREEN_W, BAR_Y, ui_fade_color(gfx_rgba(6, 10, 16, 218), t_open));
        ui_draw_dk_top_status(g_ui.grid_mode ? -26.0f : -10.0f);

        gfx_fill_rect(px, 0, STORE_PANEL_W, BAR_Y, gfx_rgba(23, 27, 34, 252));
        gfx_fill_rect(px + STORE_PANEL_W, 0, 3, BAR_Y, ui_fade_color(gfx_rgba(0, 0, 0, 110), t_open));

        if (g_ui.store_item >= 0 && g_ui.store_item < 8) {
            float tgt = 46.0f + (float)g_ui.store_item * 50.0f;
            if (s_store_hl_y < 0.0f) s_store_hl_y = tgt;
            else {
                float d = tgt - s_store_hl_y;
                if (fabsf(d) < 0.8f) s_store_hl_y = tgt;
                else s_store_hl_y += d * 0.42f;
            }
            float hy = floorf(s_store_hl_y + 0.5f);
            float pin = input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS) ? 6.0f : 0.0f;
            gfx_fill_rect(px + pin, hy + pin * 0.12f, STORE_PANEL_W - 2.0f * pin, 46.0f - pin * 0.24f, gfx_rgba(61, 68, 82, 255));
            gfx_fill_rect(px + pin, hy + pin * 0.12f, 5.0f, 46.0f - pin * 0.24f, ui_steam_accent(255));
        }

        for (int i = 0; i < 8; i++) {
            float y1 = 46.0f + (float)i * 50.0f;
            bool sel = (g_ui.store_item == i);
            unsigned int col = sel ? white : grey;
            draw_store_menu_icon(i, px + 24.0f, y1 + 3.0f, col);
            gfx_draw_text(px + 76.0f, y1 + 9.0f, 22, col, store_menu_lbl(i));
            s_store_items[i] = (UiHitRect){(int)px, (int)y1, (int)(px + STORE_PANEL_W), (int)(y1 + 46), i};
        }
        s_store_panel = (UiHitRect){(int)px, 0, (int)(px + STORE_PANEL_W), (int)BAR_Y, 0};
    }

    if (!g_ui.grid_mode || panel_vis) {
        gfx_fill_rect(0, BAR_Y, SCREEN_W, 544.0f - BAR_Y, black);
        char start_up[64], menu_up[64];
        snprintf(start_up, sizeof(start_up), "START");
        const char *m = lang_get(LK_Menu);
        menu_up[0] = '\0';
        for (int i = 0; m[i] && i < 63; i++) {
            menu_up[i] = (char)toupper((unsigned char)m[i]);
            menu_up[i + 1] = '\0';
        }
        int tw = gfx_text_width(start_up, 14);
        int mw = gfx_text_width(menu_up, 14);
        float bh = 28.0f;
        float bx1 = 14.0f, by1 = BAR_Y + floorf((544.0f - BAR_Y - bh) * 0.5f);
        float bx2 = bx1 + 32.0f + (float)tw;
        ui_ps5_round_rect(bx1, by1, bx2, by1 + bh, 14, white);
        gfx_draw_text(bx1 + 16, by1 + 6, 14, black, start_up);
        gfx_draw_text(bx2 + 12, by1 + 6, 14, grey, menu_up);
        g_ui.top_store_hit = (UiHitRect){(int)(bx1 - 4), (int)BAR_Y, (int)(bx2 + 12 + mw + 8), 544, 1};

        if (g_ui.store_open) {
            const char *okl = lang_get(LK_Select);
            const char *bkl = lang_get(LK_Back);
            int okw = gfx_text_width(okl, 14);
            int bkw = gfx_text_width(bkl, 14);
            float g1 = 8.0f, g2 = 26.0f, iw = 20.0f;
            float tot = (iw + g1 + okw) + g2 + (iw + g1 + bkw);
            float hx = 946.0f - tot;
            float iy = BAR_Y + 10.0f, ty = BAR_Y + 12.0f;
            if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, hx, iy, 20, 20, white);
            gfx_draw_text(hx + iw + g1, ty, 14, white, okl);
            hx += iw + g1 + okw + g2;
            if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, hx, iy, 20, 20, white);
            gfx_draw_text(hx + iw + g1, ty, 14, white, bkl);
        } else if (!g_ui.grid_mode) {
            const char *det = lang_get(LK_Details);
            const char *cat = lang_get(LK_Category);
            const char *vw  = lang_get(LK_View);
            int dw = gfx_text_width(det, 14);
            int cw = gfx_text_width(cat, 14);
            int vwid = gfx_text_width(vw, 14);
            float ow = 40.0f, g1 = 8.0f, g2 = 26.0f, iw = 20.0f;
            float tot = (iw + g1 + dw) + g2 + (ow + g1 + cw) + g2 + (iw + g1 + vwid);
            float hx = 946.0f - tot;
            float iy = BAR_Y + 10.0f, ty = BAR_Y + 12.0f;
            if (g_ui_assets.btn_triangle) gfx_draw_image_scaled(g_ui_assets.btn_triangle, hx, iy, 20, 20, white);
            gfx_draw_text(hx + iw + g1, ty, 14, white, det);
            g_ui.pill_hits[2] = (UiHitRect){(int)(hx - 6), (int)BAR_Y, (int)(hx + iw + g1 + dw + 6), 544, 2};
            hx += iw + g1 + dw + g2;
            ui_draw_dk_sliced_lr(hx, iy, ow, 20);
            g_ui.pill_hits[4] = (UiHitRect){(int)(hx - 4), (int)BAR_Y, (int)(hx + ow * 0.5f), 544, 4};
            g_ui.pill_hits[3] = (UiHitRect){(int)(hx + ow * 0.5f), (int)BAR_Y, (int)(hx + ow + 4), 544, 3};
            gfx_draw_text(hx + ow + g1, ty, 14, white, cat);
            hx += ow + g1 + cw + g2;
            if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, hx, iy, 20, 20, white);
            gfx_draw_text(hx + iw + g1, ty, 14, white, vw);
            g_ui.pill_hits[5] = (UiHitRect){(int)(hx - 6), (int)BAR_Y, (int)(hx + iw + g1 + vwid + 6), 544, 5};
        }
    }
}

static void draw_steam_recent(void) {
    float yoff = steam_yoff();
    if (DK_RECENT_Y + yoff >= 544.0f) {
        g_ui.recent_hit_count = 0;
        return;
    }

    GameList scratch_fav;
    gamelist_init(&scratch_fav);
    const GameList *full = get_secondary_list(g_ui.steam_tab, &scratch_fav);
    int total = full ? full->count : 0;
    bool scroller = (g_ui.steam_tab != 1 && total > DK_RECENT_N);
    int n = scroller ? DK_RECENT_N : (total > DK_RECENT_N ? DK_RECENT_N : total);

    if (g_ui.steam_rsel > n) g_ui.steam_rsel = n > 0 ? n : 1;
    if (g_ui.steam_focus == 1 && s_sec == 0 && n == 0) s_sec = 1;

    g_ui.recent_hit_count = 0;
    if (n == 0) {
        const char *empty_lbl = lang_get(LK_No_recent_games);
        if (g_ui.steam_tab == 0) empty_lbl = lang_get(LK_No_new_games);
        else if (g_ui.steam_tab == 2) empty_lbl = lang_get(LK_No_favorites);
        else if (g_ui.steam_tab == 3) empty_lbl = lang_get(LK_No_homebrews);
        else if (g_ui.steam_tab == 4) empty_lbl = lang_get(LK_No_system_apps);
        gfx_draw_text_center(SCREEN_W * 0.5f, (DK_RECENT_Y + yoff) + 42.0f, 20, gfx_rgba(190, 190, 200, 255), empty_lbl);
        gamelist_free(&scratch_fav);
        return;
    }

    float target = scroller ? (float)(g_ui.steam_roff % total) : 0.0f;
    if (s_cs_tab != g_ui.steam_tab || s_cs_tot != total) {
        s_cs = target;
        s_ca = (float)(g_ui.steam_rsel - 1);
        s_cs_tab = g_ui.steam_tab;
        s_cs_tot = total;
    }

    float d = 0.0f;
    if (scroller) {
        d = fmodf(target - s_cs + (float)total * 0.5f, (float)total);
        if (d < 0.0f) d += (float)total;
        d -= (float)total * 0.5f;
        if (fabsf(d) < 0.01f) { s_cs = target; d = 0.0f; }
        else { s_cs = fmodf(s_cs + d * 0.25f + (float)total, (float)total); d *= 0.75f; }
    } else {
        s_cs = 0.0f;
    }

    float hd = (float)(g_ui.steam_rsel - 1) - s_ca;
    if (fabsf(hd) < 0.01f) s_ca = (float)(g_ui.steam_rsel - 1);
    else s_ca += hd * 0.25f;

    float pitch = DK_RCW + DK_RGAP;
    /* Balanced 64px left/right margin for a full 5-card row (5*152 + 4*18 = 832; (960-832)/2 = 64),
       so 1-4 cards left-align cleanly at 64px and 5+ / scrolling rows keep equal 64px margins */
    float x0 = floorf((SCREEN_W - ((float)DK_RECENT_N * DK_RCW + (float)(DK_RECENT_N - 1) * DK_RGAP)) * 0.5f);
    int jmin = scroller ? -3 : 0;
    int jmax = scroller ? (n + 2) : (n - 1);
    bool focused = (g_ui.steam_focus == 1 && s_sec == 0);
    float slot_y = DK_RECENT_Y + yoff;
    /* Recents row always shows full-size portrait covers + game name below */
    int recent_shape = 1;

    for (int j = jmin; j <= jmax; j++) {
        int idx = scroller ? (((g_ui.steam_roff + j) % total + total) % total) : j;
        if (idx < 0 || idx >= total) continue;
        const GameEntry *rg = &full->items[idx];
        float pos = (float)j + d;
        float cx = x0 + floorf(pos * pitch + 0.5f);
        if (cx + DK_RCW > 0.0f && cx < SCREEN_W && slot_y < 520.0f) {
            if (j >= 0 && j < n && g_ui.recent_hit_count < 16) {
                g_ui.recent_hits[g_ui.recent_hit_count++] = (UiHitRect){(int)cx, (int)slot_y, (int)(cx + DK_RCW), (int)(slot_y + DK_RCH + 24.0f), j + 1};
            }
            const char *rcp = ui_game_cover_path(rg, recent_shape);
            vita2d_texture *cov = rcp[0] ? async_tex_request(rcp) : NULL;
            float t = focused ? fmaxf(0.0f, 1.0f - fabsf(pos - s_ca)) : 0.0f;
            if (cov) {
                float ix, iy, dw, dh;
                ui_cover_shape_bounds(cx, slot_y, DK_RCW, DK_RCH,
                                      (int)vita2d_texture_get_width(cov),
                                      (int)vita2d_texture_get_height(cov),
                                      recent_shape, &ix, &iy, &dw, &dh);
                int cr = ui_cover_radius(dw, dh);
                if (t > 0.05f) {
                    int qa = (int)floorf(t * 8.0f + 0.5f) * 32;
                    if (qa > 255) qa = 255;
                    float oix = ix, oiy = iy, odw = dw, odh = dh;
                if (input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) {
                    float dx = odw * 0.015f, dy = odh * 0.015f;
                    oix += dx; oiy += dy; odw -= 2.0f * dx; odh -= 2.0f * dy;
                }
                ui_mf_cover_outline(oix, oiy, odw, odh, cr, ui_steam_hl((uint8_t)qa), 3, 3);
                } else {
                    ui_ps5_round_rect(ix - 1, iy - 1, ix + dw + 1, iy + dh + 1, cr + 1, gfx_rgba(0, 0, 0, 90));
                }
                ui_draw_cover_rounded(cov, cx, slot_y, DK_RCW, DK_RCH, recent_shape, cr, true, gfx_rgba(255, 255, 255, 255));
                ui_draw_new_badge(ix, iy, dw, dh, rg, 1.0f);
                if (t >= 0.5f) {
                    ui_draw_compat_pill(ix, iy, dw, dh, rg, (t >= 0.99f) ? 255 : (uint8_t)(255.0f * t));
                }
            } else {
                ui_draw_skeleton_cover(cx, slot_y, DK_RCW, DK_RCH, ui_cover_radius(DK_RCW, DK_RCH), 1.0f);
            }
            /* Draw game name below full-size portrait cover */
            float name_y = slot_y + DK_RCH + 7.0f;
            if (name_y + 16.0f < 502.0f) {
                unsigned int name_col = (t > 0.5f) ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(202, 210, 224, 235);
                gfx_draw_text_clipped(cx + 2.0f, name_y, DK_RCW - 4.0f, 15, name_col, rg->apptitle);
            }
        }
    }
    gamelist_free(&scratch_fav);
}

static vita2d_texture *s_dkmask = NULL;
#define DKM_S 3
#define DKM_X0 (-24.0f)
#define DKM_W 296
#define DKM_H 290

static void dk_mask_build(void) {
    int tw = DKM_W * DKM_S, th = DKM_H * DKM_S;
    s_dkmask = vita2d_create_empty_texture_format(tw, th, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
    if (!s_dkmask) return;
    vita2d_texture_set_filters(s_dkmask, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    uint8_t *dst = (uint8_t *)vita2d_texture_get_datap(s_dkmask);
    uint32_t stride = vita2d_texture_get_stride(s_dkmask);
    float *cov = (float *)malloc((size_t)tw * sizeof(float));
    if (!cov) { ui_free_mask(&s_dkmask); return; }
    for (int row = 0; row < th; row++) {
        memset(cov, 0, (size_t)tw * sizeof(float));
        for (int s = 0; s < 3; s++) {
            float Y = ((float)row + ((float)s + 0.5f) / 3.0f) / (float)DKM_S;
            float dy = Y - 145.0f, ady = fabsf(dy);
            if (ady < 73.0f) {
                float h = sqrtf(73.0f * 73.0f - dy * dy);
                ui_mask_add_span(cov, tw, (128.0f - h - DKM_X0), (128.0f + h - DKM_X0), DKM_S);
            }
            if (ady < 145.0f) {
                float ho = sqrtf(145.0f * 145.0f - dy * dy);
                float hi = (ady < 92.0f) ? sqrtf(92.0f * 92.0f - dy * dy) : 0.0f;
                ui_mask_add_span(cov, tw, (124.0f + hi - DKM_X0), (124.0f + ho - DKM_X0), DKM_S);
            }
        }
        uint8_t *o = dst + (size_t)row * stride;
        for (int i = 0; i < tw; i++) {
            float c = cov[i] / 3.0f;
            if (c > 1.0f) c = 1.0f;
            o[i * 4 + 0] = 0; o[i * 4 + 1] = 0; o[i * 4 + 2] = 0;
            o[i * 4 + 3] = (uint8_t)(255.0f * (1.0f - c) + 0.5f);
        }
    }
    free(cov);
}

static void draw_deck_veil(void) {
    if (g_ui.dk_veil_t <= 0.0f) return;
    g_ui.dk_veil_t -= 0.0175f;
    if (g_ui.dk_veil_t <= 0.0f) { g_ui.dk_veil_t = 0.0f; ui_free_mask(&s_dkmask); return; }
    float t = 1.0f - g_ui.dk_veil_t;
    float e = t * t * (3.0f - 2.0f * t);
    float s0 = 0.30f, s1 = 15.0f;
    float sc = s0 * powf(s1 / s0, e);
    unsigned int black = gfx_rgba(0, 0, 0, 255);
    if (!s_dkmask) dk_mask_build();
    if (!s_dkmask) { gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, black); return; }
    ui_draw_zoom_tex(s_dkmask, 480.0f + (DKM_X0 - 160.5f) * sc, 272.0f - 145.0f * sc, sc / (float)DKM_S, black, true);
}

void view_deckish_draw(void) {
    ui_common_begin_frame();
    steam_ensure_valid_tab();

    const GameList *def = &g_app.active_view_list;
    int total = def->count;
    int p = (total > 0) ? (g_app.selected_index + 1) : 1;

    /* Focused background game (copy stack entry so Favorites scratch list never dangles) */
    GameEntry focused_copy;
    const GameEntry *focused = NULL;
    if (g_ui.steam_focus == 1) {
        GameList scratch; gamelist_init(&scratch);
        const GameList *sec = get_secondary_list(g_ui.steam_tab, &scratch);
        if (sec && sec->count > 0 && g_ui.steam_rsel >= 1) {
            bool scroller = (g_ui.steam_tab != 1 && sec->count > DK_RECENT_N);
            int idx = scroller ? (((g_ui.steam_roff + g_ui.steam_rsel - 1) % sec->count + sec->count) % sec->count)
                               : (g_ui.steam_rsel - 1);
            if (idx >= 0 && idx < sec->count) {
                focused_copy = sec->items[idx];
                focused = &focused_copy;
            }
        }
        gamelist_free(&scratch);
    } else if (total > 0 && g_app.selected_index >= 0 && g_app.selected_index < total) {
        focused = &def->items[g_app.selected_index];
    }

    ui_draw_background(focused, 0.0f);

    if (g_ui.grid_mode) {
        ui_grid_draw(def);
        draw_store_overlay_and_footer();
        return;
    }

    /* Original 3-tier vertical hero/main/recents animation tick */
    float hz_tgt = (s_hero && g_ui.steam_focus == 0) ? 1.0f : 0.0f;
    float dhz = hz_tgt - s_hz;
    if (fabsf(dhz) < 0.003f) s_hz = hz_tgt;
    else s_hz += dhz * 0.20f;

    float ytgt = steam_yoff_target();
    float dy_s = ytgt - s_yoff_smooth;
    if (fabsf(dy_s) < 0.5f) s_yoff_smooth = ytgt;
    else s_yoff_smooth += dy_s * 0.25f;

    float yoff = steam_yoff();
    /* Blanket dim removed: ui_draw_background() already applies the vignette shading. */
    float panel_y = (DK_INFO_Y + 48.0f) + yoff;
    gfx_draw_gradient_v(0.0f, panel_y - 46.0f, SCREEN_W, 46.0f,
                        gfx_rgba(18, 24, 34, 0), gfx_rgba(18, 24, 34, 185));
    gfx_fill_rect(0, panel_y, SCREEN_W, 544.0f - panel_y,
                  (g_app.cfg.deckPanelColor > 0) ? ui_ps5_panel_col(g_app.cfg.deckPanelColor)
                                                 : gfx_rgba(22, 28, 38, 240));

    if (total < 1) {
        draw_steam_recent();
        ui_draw_dk_top_status(-10.0f);
        draw_store_overlay_and_footer();
        draw_deck_veil();
        return;
    }

    /* Scroll + hoff smoothing (non-wrapping left-bound mode when <= 5 games fit on screen) */
    bool dk_finite = (total <= 5);
    int hmax = dk_finite ? (total - 1) : ((total - 2 < DK_HMAX) ? (total - 2 < 0 ? 0 : total - 2) : DK_HMAX);
    if (!dk_finite) ui_fling_tick(total);

    if (dk_finite) {
        g_ui.scroll = 1.0f;
        g_ui.target = 1.0f;
        g_ui.steam_hoff = (float)(p - 1);
        if (g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total) {
            g_ui.steam_ha = g_ui.steam_hoff;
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
        g_ui.steam_hoff = 0.0f;
        g_ui.steam_ha = 0.0f;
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
        if ((int)g_ui.steam_hoff > hmax) {
            g_ui.target += g_ui.steam_hoff - (float)hmax;
            g_ui.steam_hoff = (float)hmax;
        }
        float dist = g_ui.target - g_ui.scroll;
        if (g_ui.fling.active) g_ui.scroll += dist * 0.22f;
        else if (fabsf(dist) < 0.01f || fabsf(dist) > 12.0f) g_ui.scroll = g_ui.target;
        else g_ui.scroll += dist * 0.25f;
    }

    float hd = g_ui.steam_hoff - g_ui.steam_ha;
    if (fabsf(hd) < 0.01f) g_ui.steam_ha = g_ui.steam_hoff;
    else g_ui.steam_ha += hd * 0.25f;

    float s = g_ui.scroll;
    float hs = s + g_ui.steam_ha;

    /* 2-second dwell delay before selected cover expands into landscape hero cover with scaled logo */
    uint64_t now = sys_get_time_ms();
    bool moving = fabsf(g_ui.target - g_ui.scroll) > 0.02f || fabsf(g_ui.steam_hoff - g_ui.steam_ha) > 0.02f;
    if (s_dwell_cat != g_app.current_category || s_dwell_p != p || g_ui.steam_focus != 0 || moving) {
        s_dwell_cat = g_app.current_category;
        s_dwell_p = p;
        s_dwell_t0 = now;
        s_dwell_fired = false;
    } else if (!s_dwell_fired && now - s_dwell_t0 >= 2000) {
        s_dwell_fired = true;
        s_wide_file = &def->items[p - 1];
        s_wide_l = p;
        if (s_wide_state == 0) s_wide_W = 0.0f;
        s_wide_state = 1;
    }

    if (s_wide_state == 1) {
        int dd = (p - s_wide_l) % total;
        if (dd < 0) dd += total;
        int dist = dd < (total - dd) ? dd : (total - dd);
        if (dist >= 2) s_wide_state = 2;
        else {
            float wtgt = (dist == 0) ? 1.0f : 0.0f;
            if (s_wide_W < wtgt) s_wide_W = fminf(wtgt, s_wide_W + fmaxf((wtgt - s_wide_W) * 0.24f, 0.025f));
            else if (s_wide_W > wtgt) s_wide_W = fmaxf(wtgt, s_wide_W - fmaxf((s_wide_W - wtgt) * 0.24f, 0.025f));
        }
    } else if (s_wide_state == 2) {
        s_wide_W = fmaxf(0.0f, s_wide_W - fmaxf(s_wide_W * 0.24f, 0.025f));
        if (s_wide_W <= 0.01f) { s_wide_W = 0.0f; s_wide_state = 0; s_wide_file = NULL; }
    }

    int wide_idx = -999;
    float wide_ew = 0.0f;
    if (s_wide_state > 0 && s_wide_file) {
        if (dk_finite) {
            for (int k = 0; k < total; k++) {
                if (&def->items[k] == s_wide_file) {
                    wide_idx = 1 + k;
                    break;
                }
            }
        } else {
            for (int k = -1; k <= 8; k++) {
                int widx = (int)floorf(s) + k;
                float wd = (float)widx - s;
                int lim = (total - 1 < 7) ? (total - 1) : 7;
                int wl = ((widx - 1) % total + total) % total;
                if (wd > -1.0f && wd <= (float)lim && &def->items[wl] == s_wide_file) {
                    wide_idx = widx;
                    break;
                }
            }
        }
        if (wide_idx == -999) { s_wide_W = 0.0f; s_wide_state = 0; s_wide_file = NULL; }
        else wide_ew = 240.0f * s_wide_W; /* 160 + 240 = 400x210 (~1.9:1 Steam Deck wide hero banner) */
    }

    /* Original ModernFlow rolling preload: covers (9 ahead/5 behind), backgrounds (3 ahead/1 behind), logos */
    int shape = g_app.cfg.viewCoverShape[VIEW_DECKISH];
    ui_preload_nearby_art(def, g_app.selected_index, shape, true);

    /* Compute row tile slots */
    typedef struct {
        float t, ix, iy, dw, dh;
        int l, idx;
        bool is_wide;
        vita2d_texture *tex;
    } DkTileItem;
    DkTileItem items[12];
    int icnt = 0;

    /* Topmost view: lift big covers so they never reach the bottom margin (bottom edge <= 529) */
    float cy = DK_CY + yoff + steam_rowshift() + (fminf(0.0f, (292.0f - DK_TOPH) * 0.5f) - DK_SHIFT) * s_hz;
    float hxs = dk_finite ? 0.0f : floorf(-(DK_COVER_LEFT - (DK_GAP + (DK_SW - DK_CW) * 0.5f)) * s_hz + 0.5f);
    int base = dk_finite ? 1 : (int)floorf(s);
    int kmin = dk_finite ? 0 : -1;
    int kmax = dk_finite ? (total - 1) : 8;
    int limit = dk_finite ? (total - 1) : ((total - 1 < 7) ? (total - 1) : 7);

    /* Clamp wide-tile expansion strictly inside [DK_COVER_LEFT, SCREEN_W - 24] so it NEVER overflows left or right */
    float wide_lsh = 0.0f;
    float wide_rsh = 0.0f;
    if (wide_idx != -999 && wide_ew > 0.001f) {
        float wd = (float)wide_idx - s;
        float wdh = (float)wide_idx - hs;
        float wlead = (!dk_finite && wd < 0.0f) ? 30.0f : 0.0f;
        float wcdh = dk_finite ? 0.0f : fmaxf(-1.0f, fminf(1.0f, wdh));
        float wide_base_x = DK_COVER_LEFT + hxs + wd * (DK_CW + DK_GAP + wlead) + (DK_SW - DK_CW) * 0.5f * wcdh;
        float wide_full_w = DK_CW + wide_ew;
        float max_right = SCREEN_W - DK_COVER_LEFT;
        /* Slide the enlarged tile smoothly to the leftmost position (DK_COVER_LEFT + hxs) */
        float target_left = DK_COVER_LEFT + hxs;
        float want_l = wide_base_x + (target_left - wide_base_x) * s_wide_W;
        if (want_l + wide_full_w > max_right) want_l = max_right - wide_full_w;
        if (want_l < DK_COVER_LEFT) want_l = DK_COVER_LEFT;
        wide_lsh = wide_base_x - want_l;
        wide_rsh = wide_ew - wide_lsh;
    }

    /* Category label in top-left corner (visible in both Hero topmost view and Main view) */
    if (g_ui.steam_focus == 0) {
        const char *cat_hdr = cat_get_label(g_app.current_category);
        if (!cat_hdr || !cat_hdr[0]) cat_hdr = lang_get(LK_Recent_Games);
        gfx_draw_text(DK_COVER_LEFT + 1.0f, 25.0f, 20, gfx_rgba(0, 0, 0, 180), cat_hdr);
        gfx_draw_text(DK_COVER_LEFT, 24.0f, 20, gfx_rgba(242, 246, 252, 255), cat_hdr);
    }

    for (int k = kmin; k <= kmax && icnt < 12; k++) {
        int idx = base + k;
        float d = (float)idx - s;
        float dh_f = (float)idx - hs;
        if (dk_finite ? (idx >= 1 && idx <= total) : (d > -1.0f && d <= (float)limit)) {
            int l = dk_finite ? idx : (((idx - 1) % total + total) % total + 1);
            const GameEntry *g = &def->items[l - 1];
            float t = fmaxf(0.0f, 1.0f - fabsf(dh_f));
            bool is_wide = (wide_idx != -999 && idx == wide_idx && s_wide_W > 0.02f);
            float zoom_w = (!is_wide && g_ui.steam_focus == 0) ? (10.0f * t) : 0.0f;
            float zoom_h = (!is_wide && g_ui.steam_focus == 0) ? (14.0f * t) : 0.0f;
            float slot_w = DK_CW + zoom_w;
            float slot_h = DK_CH + zoom_h;
            float lead = (!dk_finite && d < 0.0f) ? 30.0f : 0.0f;
            float clamped_dh = dk_finite ? 0.0f : fmaxf(-1.0f, fminf(1.0f, dh_f));
            float slot_x = DK_COVER_LEFT + hxs + d * (DK_CW + DK_GAP + lead) + (DK_SW - DK_CW) * 0.5f * clamped_dh - zoom_w * 0.5f;
            if (wide_idx != -999 && idx > wide_idx) slot_x += wide_rsh;
            if (wide_idx != -999 && idx < wide_idx) slot_x -= wide_lsh;
            if (is_wide) {
                slot_w = DK_CW + wide_ew;
                slot_x -= wide_lsh;
                if (slot_x < DK_COVER_LEFT) slot_x = DK_COVER_LEFT;
                if (slot_x + slot_w > SCREEN_W - DK_COVER_LEFT) slot_x = (SCREEN_W - DK_COVER_LEFT) - slot_w;
            }

            const char *cp = ui_game_cover_path(g, shape);
            vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;

            float dw = floorf(slot_w + 0.5f), dh = floorf(slot_h + 0.5f);
            float ix = floorf(slot_x + 0.5f), iy = floorf(cy - dh * 0.5f + 0.5f);
            if (!is_wide && cov) {
                ui_cover_shape_bounds(slot_x, cy - slot_h * 0.5f, slot_w, slot_h,
                                      (int)vita2d_texture_get_width(cov),
                                      (int)vita2d_texture_get_height(cov),
                                      shape, &ix, &iy, &dw, &dh);
            }
            if (ix + dw > 0.0f && ix < SCREEN_W) {
                items[icnt++] = (DkTileItem){t, ix, iy, dw, dh, l, idx, is_wide, cov};
            }
        }
    }

    /* Sort back-to-front by t */
    for (int i = 0; i < icnt - 1; i++) {
        for (int j = i + 1; j < icnt; j++) {
            if (items[j].t < items[i].t) {
                DkTileItem tmp = items[i]; items[i] = items[j]; items[j] = tmp;
            }
        }
    }

    bool row_active = (g_ui.steam_focus == 0);
    bool has_sel_ol = false;
    float sel_ox = 0, sel_oy = 0, sel_ow = 0, sel_oh = 0;
    int sel_cr = 0, sel_bw = 0;
    g_ui.tile_hit_count = 0;
    for (int i = 0; i < icnt; i++) {
        DkTileItem *it = &items[i];
        const GameEntry *g = &def->items[it->l - 1];
        int bw = (int)floorf(3.0f * it->t + 0.5f);
        int cr = ui_cover_radius(it->dw, it->dh);
        float tile_alpha = it->is_wide ? 1.0f : (1.0f - 0.78f * s_wide_W * s_hz);
        uint8_t ta255 = (uint8_t)floorf(tile_alpha * 255.0f + 0.5f);
        if (bw > 0) {
            if (row_active) {
                float csc = ui_press_scale(true);
                if (csc < 1.0f) {
                    float dx = it->dw * (1.0f - csc) * 0.5f, dy = it->dh * (1.0f - csc) * 0.5f;
                    it->ix += dx; it->iy += dy; it->dw -= 2.0f * dx; it->dh -= 2.0f * dy;
                }
            }
            if (it->l == g_app.selected_index + 1) {
                has_sel_ol = true;
                sel_ox = it->ix; sel_oy = it->iy; sel_ow = it->dw; sel_oh = it->dh;
                sel_cr = cr; sel_bw = bw;
            }
        } else if (tile_alpha >= 0.30f) {
            ui_ps5_round_rect(it->ix - 1, it->iy - 1, it->ix + it->dw + 1, it->iy + it->dh + 1, cr + 1,
                              gfx_rgba(0, 0, 0, (uint8_t)(90.0f * tile_alpha)));
        }

        vita2d_texture *draw_tex = it->tex;
        bool using_wide_bg = false;
        if (it->is_wide) {
            const char *wcp_use = ui_get_deckish_enlarged_path(g);
            if (wcp_use && wcp_use[0]) {
                bool settled = (s_wide_W > 0.70f && fabsf(g_ui.target - g_ui.scroll) < 0.05f && !g_ui.fling.active);
                vita2d_texture *wc_t = settled ? async_tex_request(wcp_use) : async_tex_get_cached(wcp_use);
                if (wc_t) {
                    using_wide_bg = true;
                    if (s_wide_W > 0.5f) {
                        draw_tex = wc_t;
                    }
                }
            }
        }
        if (draw_tex) {
            bool coarse_tile = !(it->t > 0.98f && fabsf(g_ui.target - g_ui.scroll) < 0.02f && !g_ui.fling.active);
            ui_draw_cover_rounded(draw_tex, it->ix, it->iy, it->dw, it->dh, it->is_wide ? 1 : shape, cr, coarse_tile,
                                  gfx_rgba(255, 255, 255, ta255));
        } else {
            ui_draw_skeleton_cover(it->ix, it->iy, it->dw, it->dh, cr, tile_alpha);
        }

        /* Overlay transparent game logo centered & scaled to fill the expanded Deckish landscape tile */
        if (it->is_wide && s_wide_W > 0.55f) {
            (void)using_wide_bg;
            const char *lp = ui_get_cached_logo_path(g);
            bool settled_logo = (s_wide_W > 0.70f && fabsf(g_ui.target - g_ui.scroll) < 0.05f && !g_ui.fling.active);
            vita2d_texture *ltex = (lp[0]) ? (settled_logo ? async_tex_request(lp) : async_tex_get_cached(lp)) : NULL;
            if (ltex) {
                int rw = (int)vita2d_texture_get_width(ltex);
                int rh = (int)vita2d_texture_get_height(ltex);
                if (rw > 0 && rh > 0) {
                    float la = fminf(1.0f, (s_wide_W - 0.55f) / 0.35f);
                    la = la * la * (3.0f - 2.0f * la);
                    float pad_x = 14.0f, pad_y = 10.0f;
                    float box_w = fmaxf(24.0f, it->dw - pad_x * 2.0f);
                    float box_h = fmaxf(24.0f, it->dh - pad_y * 2.0f);
                    float sc = fminf(box_w / (float)rw, box_h / (float)rh);
                    float lw = floorf((float)rw * sc + 0.5f);
                    float lh = floorf((float)rh * sc + 0.5f);
                    float lx = floorf(it->ix + (it->dw - lw) * 0.5f + 0.5f);
                    float ly = floorf(it->iy + (it->dh - lh) * 0.5f + 0.5f);

                    ui_ps5_round_rect(it->ix, it->iy, it->ix + it->dw, it->iy + it->dh, cr,
                                      gfx_rgba(0, 0, 0, (uint8_t)(72.0f * la)));
                    gfx_draw_image_scaled(ltex, lx + 2.0f, ly + 2.0f, lw, lh,
                                          gfx_rgba(0, 0, 0, (uint8_t)(145.0f * la)));
                    gfx_draw_image_scaled(ltex, lx, ly, lw, lh,
                                          gfx_rgba(255, 255, 255, (uint8_t)(255.0f * la)));
                }
            }
        }
        if (row_active && it->t >= 0.5f) {
            ui_draw_compat_pill(it->ix, it->iy, it->dw, it->dh, g, (it->t >= 0.99f) ? 255 : (uint8_t)(255.0f * it->t));
        }
        ui_draw_new_badge(it->ix, it->iy, it->dw, it->dh, g, tile_alpha);
        if (g_ui.tile_hit_count < 32) {
            g_ui.tile_hits[g_ui.tile_hit_count++] = (UiHitRect){(int)it->ix, (int)it->iy, (int)(it->ix + it->dw), (int)(it->iy + it->dh), it->idx};
        }
    }
    if (has_sel_ol) {
        if (row_active) ui_draw_cover_shine(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, 1.0f);
        ui_mf_cover_outline(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, ui_steam_hl(row_active ? 255 : 120), sel_bw, sel_bw);
    }

    /* Info + PLAY pill below hero transition */
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int c_label = gfx_rgba(190, 190, 200, 255);
    const GameEntry *shown = focused ? focused : &def->items[p - 1];
    char info_str[384] = "";
    const SystemDef *sdef = sys_def_by_apptype(shown->app_type);
    const char *sysname = sdef ? cat_get_label(apptype_to_showcat(shown->app_type)) : "";
    char pt[48] = "";
    bool has_pt = dk_cached_playtime(shown, pt, sizeof(pt));

    if (g_ui.steam_focus == 1) {
        snprintf(info_str, sizeof(info_str), "%s  |  %s%s%s  |  %s",
                 sysname[0] ? sysname : "-",
                 shown->name,
                 has_pt ? "  |  Playtime " : "",
                 has_pt ? pt : "",
                 steam_tab_label(g_ui.steam_tab));
    } else {
        snprintf(info_str, sizeof(info_str), "%s  |  %s%s%s  |  %s  |  %d / %d",
                 sysname[0] ? sysname : "-",
                 shown->name,
                 has_pt ? "  |  Playtime " : "",
                 has_pt ? pt : "",
                 dk_cached_size(shown), p, total);
    }

    const char *play_label = "PLAY";
    float play_pad = 16.0f, play_iw = 30.0f;
    float play_w = play_pad + play_iw + (float)gfx_text_width(play_label, 25) + play_pad + 2.0f;
    float drop = 10.0f;
    float block_y = DK_TITLE_Y + yoff + drop + 2.0f;
    float play_x = DK_COVER_LEFT;
    float title_x = play_x + play_w + 16.0f;
    float text_w = 920.0f - title_x;

    bool show_info = (g_app.cfg.showInfoInMain != 0);
    gfx_draw_text_clipped(title_x, (show_info ? DK_TITLE_Y : (DK_TITLE_Y + 14.0f)) + yoff + drop, text_w, 25, white, shown->apptitle);
    if (show_info) {
        float info_x = title_x, info_w = text_w;
        /* Crisp green play arrow + system icon (Image 3 accent detail) */
        for (int r = 0; r < 5; r++) {
            gfx_fill_rect(info_x + (float)r, (DK_INFO_Y + yoff + drop + 7.0f) + (float)r,
                          1.5f, (float)(9 - 2 * r), gfx_rgba(74, 222, 128, 255));
        }
        info_x += 14.0f;
        info_w -= 14.0f;
        vita2d_texture *sys_ic = ui_compat_sys_icon(shown->app_type);
        if (sys_ic) {
            gfx_draw_image_scaled(sys_ic, info_x, DK_INFO_Y + yoff + drop + 1.0f, 22, 22, c_label);
            info_x += 28.0f;
            info_w -= 28.0f;
        }
        gfx_draw_text_clipped(info_x, DK_INFO_Y + yoff + drop, info_w, 20, c_label, info_str);
    }

    /* Hero title above selected cover when in Scroll-Up Hero View (s_hz > 0.02) */
    if (s_hz > 0.02f) {
        float hk = s_hz * s_hz;
        float hx0 = DK_COVER_LEFT + hxs;
        float rtop = DK_CY + DK_ROW_DROP - floorf(DK_CH * 0.5f) + (fminf(0.0f, (292.0f - DK_TOPH) * 0.5f) - DK_SHIFT) * s_hz;
        float hty = rtop - 76.0f - (DK_PAGE_DROP - steam_hdrop());
        gfx_draw_text_clipped(hx0, hty, 760.0f, 25, ui_fade_color(white, hk), def->items[p - 1].apptitle);
        if (has_pt && g_ui.steam_focus == 0) {
            char pt_up[64];
            snprintf(pt_up, sizeof(pt_up), "PLAYTIME %s", pt);
            for (int i = 0; pt_up[i]; i++) pt_up[i] = (char)toupper((unsigned char)pt_up[i]);
            gfx_draw_text(hx0, hty + 28.0f, 20, ui_fade_color(c_label, hk), pt_up);
        }
    }

    /* PLAY pill */
    ui_ps5_round_rect(play_x, block_y, play_x + play_w, block_y + 50.0f, 25, ui_steam_accent(235));
    g_ui.pill_hits[1] = (UiHitRect){(int)play_x, (int)block_y, (int)(play_x + play_w), (int)(block_y + 50), 1};
    if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, play_x + play_pad, block_y + 15.0f, 20, 20, white);
    gfx_draw_text(play_x + play_pad + play_iw, block_y + 9.0f, 25, white, play_label);

    /* Secondary tab pills (temporary 24h "What's New" + Recent Games + Favorites + Homebrews + System Apps) */
    int tab_ids[5];
    int nt = steam_get_tabs(tab_ids);

    static int s_cached_fav_cnt = 0;
    static int s_cached_fav_total = -1;
    static int s_cached_fav_hid = -1;
    if (s_cached_fav_total != g_app.all_games.count || s_cached_fav_hid != g_app.cfg.showHidden ||
        g_ui.settle <= 1 || g_ui.steam_focus == 1) {
        int fc = 0;
        for (int i = 0; i < g_app.all_games.count; i++) {
            if (g_app.all_games.items[i].is_favourite &&
                (!g_app.all_games.items[i].is_hidden || g_app.cfg.showHidden)) {
                fc++;
            }
        }
        s_cached_fav_cnt = fc;
        s_cached_fav_total = g_app.all_games.count;
        s_cached_fav_hid = g_app.cfg.showHidden;
    }
    int fav_cnt = s_cached_fav_cnt;
    int wn_cnt = 0;
    if (nt == 5) {
        GameList wn_tmp; gamelist_init(&wn_tmp);
        wn_cnt = config_get_whats_new_games(&wn_tmp);
        gamelist_free(&wn_tmp);
    }

    char fav_num[16], wn_num[16];
    snprintf(fav_num, sizeof(fav_num), "%d", fav_cnt);
    snprintf(wn_num, sizeof(wn_num), "%d", wn_cnt);
    int fav_bw = (fav_cnt > 0) ? (gfx_text_width(fav_num, 14) + 16) : 0;
    int wn_bw  = (wn_cnt > 0)  ? (gfx_text_width(wn_num, 14) + 16)  : 0;

    int pad_x = 16, gap = 14;
    int tab_tw[5], sum = 0;
    for (int ti = 0; ti < nt; ti++) {
        int tid = tab_ids[ti];
        int extra = 0;
        if (tid == 2 && fav_bw > 0) extra = fav_bw + 8;
        else if (tid == 0 && wn_bw > 0) extra = wn_bw + 8;
        tab_tw[ti] = gfx_text_width(steam_tab_label(tid), 20) + extra;
        sum += tab_tw[ti];
    }
    if (sum + pad_x * 2 * nt + gap * (nt - 1) > 920) { pad_x = 10; gap = 8; }
    if (sum + pad_x * 2 * nt + gap * (nt - 1) > 928) { pad_x = 8;  gap = 6; }
    int total_w = sum + pad_x * 2 * nt + gap * (nt - 1);
    float bx = floorf((SCREEN_W - (float)total_w) * 0.5f);
    float py = DK_PILL_Y + yoff;
    static float s_dk_tab_x = -1.0f, s_dk_tab_w = 0.0f;
    float bx_scan = bx;
    for (int ti = 0; ti < nt; ti++) {
        int tid = tab_ids[ti];
        float pw = (float)(tab_tw[ti] + pad_x * 2);
        if (g_ui.steam_tab == tid) {
            if (s_dk_tab_x < 0.0f) { s_dk_tab_x = bx_scan; s_dk_tab_w = pw; }
            else {
                float dx = bx_scan - s_dk_tab_x, dw = pw - s_dk_tab_w;
                s_dk_tab_x = (fabsf(dx) < 0.8f) ? bx_scan : (s_dk_tab_x + dx * 0.42f);
                s_dk_tab_w = (fabsf(dw) < 0.8f) ? pw : (s_dk_tab_w + dw * 0.42f);
            }
            break;
        }
        bx_scan += pw + (float)gap;
    }
    for (int ti = 0; ti < 5; ti++) g_ui.pill_hits[6 + ti] = (UiHitRect){0, 0, 0, 0, -1};
    for (int ti = 0; ti < nt; ti++) {
        int tid = tab_ids[ti];
        float tx2 = bx + (float)(tab_tw[ti] + pad_x * 2);
        ui_ps5_round_rect(bx, py, tx2, py + DK_PILL_H, 17, gfx_rgba(255, 255, 255, 38));
        g_ui.pill_hits[6 + ti] = (UiHitRect){(int)bx, (int)py, (int)tx2, (int)(py + DK_PILL_H), tid};
        bx = tx2 + (float)gap;
    }
    if (s_dk_tab_x >= 0.0f && s_dk_tab_w > 0.0f) {
        float px0 = floorf(s_dk_tab_x + 0.5f), pw = floorf(s_dk_tab_w + 0.5f), py0 = py;
        float ph = DK_PILL_H;
        if (g_ui.steam_focus == 1 && s_sec == 1 && input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) {
            float dx = pw * 0.015f, dy = ph * 0.015f;
            px0 += dx; py0 += dy; pw -= 2.0f * dx; ph -= 2.0f * dy;
        }
        ui_ps5_round_rect(px0, py0, px0 + pw, py0 + ph, 17, ui_steam_accent(235));
        if (g_ui.steam_focus == 1 && s_sec == 1) {
            ui_mf_outline(px0, py0, pw, ph, 17, white, 2, 1);
        }
    }
    bx = floorf((SCREEN_W - (float)total_w) * 0.5f);
    for (int ti = 0; ti < nt; ti++) {
        int tid = tab_ids[ti];
        float tx2 = bx + (float)(tab_tw[ti] + pad_x * 2);
        gfx_draw_text(bx + (float)pad_x, py + 5.0f, 20, white, steam_tab_label(tid));
        if (tid == 0 && wn_bw > 0) {
            float bgx = bx + (float)pad_x + (float)gfx_text_width(steam_tab_label(0), 20) + 8.0f;
            ui_ps5_round_rect(bgx, py + 7.0f, bgx + (float)wn_bw, py + DK_PILL_H - 7.0f, 10, gfx_rgba(255, 214, 0, 255));
            gfx_draw_text_center(bgx + (float)wn_bw * 0.5f, py + 8.0f, 14, gfx_rgba(20, 24, 32, 255), wn_num);
        } else if (tid == 2 && fav_bw > 0) {
            float bgx = bx + (float)pad_x + (float)gfx_text_width(steam_tab_label(2), 20) + 8.0f;
            ui_ps5_round_rect(bgx, py + 7.0f, bgx + (float)fav_bw, py + DK_PILL_H - 7.0f, 10, gfx_rgba(46, 178, 96, 255));
            gfx_draw_text_center(bgx + (float)fav_bw * 0.5f, py + 8.0f, 14, white, fav_num);
        }
        bx = tx2 + (float)gap;
    }

    draw_steam_recent();
    ui_draw_dk_top_status(-10.0f);
    draw_store_overlay_and_footer();
    draw_deck_veil();
}

static void steam_nav(int dir) {
    int total = g_app.active_view_list.count;
    if (total < 1) return;
    int p = g_app.selected_index + 1;
    int np = p + dir;
    if (np > total) np = 1;
    else if (np < 1) np = total;

    if (total <= 5) {
        g_ui.target = 1.0f;
        g_ui.steam_hoff = (float)(np - 1);
    } else {
        int hmax = (total - 2 < DK_HMAX) ? (total - 2 < 0 ? 0 : total - 2) : DK_HMAX;
        int nh = (int)g_ui.steam_hoff + dir;
        if (nh >= 0 && nh <= hmax) g_ui.steam_hoff = (float)nh;
        else g_ui.target += (float)dir;
    }

    g_ui.bg_dir = dir;
    g_app.selected_index = np - 1;
    g_ui.prev_p = np;
}

void view_deckish_update(void) {
    /* Start menu overlay */
    if (g_ui.store_open) {
        if (input_pressed(SCE_CTRL_START) || input_cancel_pressed() ||
            input_pressed(SCE_CTRL_TRIANGLE) || input_pressed(SCE_CTRL_SQUARE)) {
            g_ui.store_open = false;
            audio_play_deck_modal(false);
            return;
        }
        if (input_repeated(SCE_CTRL_UP)) {
            g_ui.store_item--;
            if (g_ui.store_item < 0) g_ui.store_item = 7;
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_DOWN)) {
            g_ui.store_item++;
            if (g_ui.store_item >= 8) g_ui.store_item = 0;
            audio_play_click();
        } else if (input_accept_pressed()) {
            activate_store_item(g_ui.store_item);
            return;
        }
        const InputState *in = input_get();
        if (in->touch_just_released) {
            float px = (float)in->touch_x, py = (float)in->touch_y;
            for (int i = 0; i < 8; i++) {
                if (hit_rect(&s_store_items[i], px, py)) { activate_store_item(i); return; }
            }
            if (!hit_rect(&s_store_panel, px, py)) { g_ui.store_open = false; audio_play_deck_modal(false); }
        }
        return;
    }

    if (g_ui.grid_mode) {
        g_dk_search_focus = false;
        ui_grid_update_input();
        return;
    }

    if (g_dk_search_focus) {
        if (input_get()->touch_just_pressed || input_pressed(SCE_CTRL_START) || input_pressed(SCE_CTRL_SELECT)) {
            g_dk_search_focus = false;
        } else {
            if (input_accept_pressed()) { g_dk_search_focus = false; ui_open_search(); }
            else if (input_pressed(SCE_CTRL_DOWN) || input_cancel_pressed()) { g_dk_search_focus = false; audio_play_click(); }
            return;
        }
    }

    if (input_pressed(SCE_CTRL_START)) {
        g_ui.store_open = true;
        g_ui.store_item = 0;
        audio_play_deck_modal(true);
        return;
    }
    if (input_pressed(SCE_CTRL_SELECT)) {
        ui_open_search();
        return;
    }
    if (input_cancel_pressed() && ui_clear_search()) return;
    if (input_cancel_pressed()) {
        audio_play_deck_tab();
        ui_grid_toggle_layout(false);
        return;
    }

    const GameList *def = &g_app.active_view_list;
    int total = def->count;
    steam_ensure_valid_tab();

    GameList scratch_fav; gamelist_init(&scratch_fav);
    const GameList *sec_list = get_secondary_list(g_ui.steam_tab, &scratch_fav);
    int sec_total = sec_list ? sec_list->count : 0;
    bool scroller = (g_ui.steam_tab != 1 && sec_total > DK_RECENT_N);
    int n = scroller ? DK_RECENT_N : (sec_total > DK_RECENT_N ? DK_RECENT_N : sec_total);
    /* Keep the secondary-row cursor inside the list before any button uses it. */
    if (g_ui.steam_rsel > n) g_ui.steam_rsel = n;
    if (g_ui.steam_rsel < 1) g_ui.steam_rsel = 1;

    /* Touch input (preserves exact 3-tier vertical swipe: Hero <-> Main <-> Full Recents) */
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
        g_ui.touch_lx = px; g_ui.touch_ly = py;
        g_ui.touch_vx = g_ui.touch_vx * 0.45f + sample_dx * 0.55f;
        float dx = px - g_ui.touch_sx, dy = py - g_ui.touch_sy;
        if (fabsf(dx) > 40.0f || fabsf(dy) > 40.0f) g_ui.touch_moved = true;
        if (g_ui.touch_mode == 0 && g_ui.touch_moved) g_ui.touch_mode = (fabsf(dy) > fabsf(dx)) ? 2 : 1;

        if (g_ui.touch_mode == 2) {
            if (dy < -80.0f && g_ui.steam_focus == 0) {
                if (s_hero) s_hero = false;
                else { g_ui.steam_focus = 1; s_sec = (n > 0) ? 0 : 1; }
                audio_play_click(); g_ui.touch_mode = 99;
            } else if (dy > 80.0f && g_ui.steam_focus == 1) {
                g_ui.steam_focus = 0; audio_play_click(); g_ui.touch_mode = 99;
            } else if (dy > 80.0f && g_ui.steam_focus == 0 && !s_hero) {
                s_hero = true; audio_play_click(); g_ui.touch_mode = 99;
            }
        } else if (g_ui.touch_mode == 1 && g_ui.steam_focus == 0 && total > 0) {
            float step_dx = px - g_ui.touch_sx;
            if (fabsf(step_dx) >= 110.0f) {
                int dir = (step_dx > 0.0f) ? -1 : 1;
                g_ui.touch_sx = px;
                steam_nav(dir);
                audio_play_click();
            }
        }
    } else if (in->touch_just_released && g_ui.touch_down) {
        if (total > 5) ui_fling_release(VIEW_DECKISH, g_ui.steam_focus);
        g_ui.touch_down = false;
        if (!g_ui.touch_moved) {
            float tx = g_ui.touch_sx, ty = g_ui.touch_sy;
            if (hit_rect(&g_ui.top_store_hit, tx, ty)) { g_ui.store_open = true; g_ui.store_item = 0; audio_play_deck_modal(true); gamelist_free(&scratch_fav); return; }
            if (hit_rect(&g_ui.top_search_hit, tx, ty)) { ui_open_search(); gamelist_free(&scratch_fav); return; }
            if (hit_rect(&g_ui.pill_hits[2], tx, ty)) {
                if (g_ui.steam_focus == 1 && sec_list && g_ui.steam_rsel >= 1 && g_ui.steam_rsel <= sec_total) {
                    int idx = scroller ? (((g_ui.steam_roff + g_ui.steam_rsel - 1) % sec_total + sec_total) % sec_total) : (g_ui.steam_rsel - 1);
                    launch_or_details_sec(&sec_list->items[idx], true);
                } else if (total > 0) { audio_play_deck_modal(true); g_app.show_menu = 1; }
                gamelist_free(&scratch_fav); return;
            }
            if (hit_rect(&g_ui.pill_hits[3], tx, ty)) { audio_play_deck_tab(); ui_step_category(1); gamelist_free(&scratch_fav); return; }
            if (hit_rect(&g_ui.pill_hits[4], tx, ty)) { audio_play_deck_tab(); ui_step_category(-1); gamelist_free(&scratch_fav); return; }
            if (hit_rect(&g_ui.pill_hits[5], tx, ty)) { audio_play_deck_tab(); ui_grid_toggle_layout(false); gamelist_free(&scratch_fav); return; }
            for (int ti = 0; ti < 5; ti++) {
                if (g_ui.pill_hits[6 + ti].val >= 0 && hit_rect(&g_ui.pill_hits[6 + ti], tx, ty)) {
                    steam_set_tab(g_ui.pill_hits[6 + ti].val);
                    g_ui.steam_focus = 1; s_sec = 1; audio_play_deck_tab();
                    gamelist_free(&scratch_fav); return;
                }
            }
            if (hit_rect(&g_ui.pill_hits[1], tx, ty)) {
                if (g_ui.steam_focus == 1 && sec_list && g_ui.steam_rsel >= 1 && g_ui.steam_rsel <= sec_total) {
                    int idx = scroller ? (((g_ui.steam_roff + g_ui.steam_rsel - 1) % sec_total + sec_total) % sec_total) : (g_ui.steam_rsel - 1);
                    launch_or_details_sec(&sec_list->items[idx], false);
                } else if (total > 0) {
                    audio_play_deck_launch();
                    launcher_launch_game(&def->items[g_app.selected_index]);
                }
                gamelist_free(&scratch_fav); return;
            }
            for (int i = 0; i < g_ui.recent_hit_count; i++) {
                if (hit_rect(&g_ui.recent_hits[i], tx, ty)) {
                    int r_i = g_ui.recent_hits[i].val;
                    bool was = (g_ui.steam_focus == 1 && s_sec == 0 && g_ui.steam_rsel == r_i);
                    g_ui.steam_focus = 1; s_sec = 0; g_ui.steam_rsel = r_i;
                    if (was && sec_list) {
                        int idx = scroller ? (((g_ui.steam_roff + r_i - 1) % sec_total + sec_total) % sec_total) : (r_i - 1);
                        launch_or_details_sec(&sec_list->items[idx], false);
                    } else audio_play_click();
                    gamelist_free(&scratch_fav); return;
                }
            }
            for (int i = 0; i < g_ui.tile_hit_count; i++) {
                if (hit_rect(&g_ui.tile_hits[i], tx, ty)) {
                    int tidx = g_ui.tile_hits[i].val;
                    if (total <= 0) { gamelist_free(&scratch_fav); return; } /* stale tile hit */
                    int l = ((tidx - 1) % total + total) % total;
                    if (l < 0 || l >= total) { gamelist_free(&scratch_fav); return; }
                    g_ui.steam_focus = 0; s_sec = 0;
                    if (l == g_app.selected_index) {
                        audio_play_deck_launch();
                        launcher_launch_game(&def->items[l]);
                    } else {
                        if (total <= 5) {
                            g_ui.target = 1.0f;
                            g_ui.steam_hoff = (float)l;
                        } else {
                            int hmax = (total - 2 < DK_HMAX) ? (total - 2 < 0 ? 0 : total - 2) : DK_HMAX;
                            int slot = tidx - (int)g_ui.target;
                            int nh = slot < 0 ? 0 : (slot > hmax ? hmax : slot);
                            g_ui.target += (float)(slot - nh);
                            g_ui.steam_hoff = (float)nh;
                        }
                        g_app.selected_index = l;
                        g_ui.prev_p = l + 1;
                        audio_play_click();
                    }
                    gamelist_free(&scratch_fav); return;
                }
            }
        }
    }

    if (g_ui.steam_focus == 0) {
        s_sec = 0;
        if (input_held(SCE_CTRL_DOWN)) {
            if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_jump_alpha(-1); gamelist_free(&scratch_fav); return; }
            if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_jump_alpha(1); gamelist_free(&scratch_fav); return; }
        } else {
            if (input_pressed(SCE_CTRL_LTRIGGER)) { audio_play_deck_tab(); ui_step_category(-1); gamelist_free(&scratch_fav); return; }
            if (input_pressed(SCE_CTRL_RTRIGGER)) { audio_play_deck_tab(); ui_step_category(1); gamelist_free(&scratch_fav); return; }
        }

        if (input_pressed(SCE_CTRL_DOWN) && !s_stick_lock) {
            if (s_hero) s_hero = false;
            else { g_ui.steam_focus = 1; s_sec = 1; }
            audio_play_click();
            gamelist_free(&scratch_fav);
            return;
        }
        if (input_pressed(SCE_CTRL_UP) && !s_hero) {
            s_hero = true;
            audio_play_click();
            gamelist_free(&scratch_fav);
            return;
        }
        if (input_pressed(SCE_CTRL_UP) && s_hero && !s_stick_lock) {
            g_dk_search_focus = true;
            audio_play_click();
            gamelist_free(&scratch_fav);
            return;
        }

        int rdir = 0;
        if (input_held(SCE_CTRL_LEFT)) rdir = -1;
        else if (input_held(SCE_CTRL_RIGHT)) rdir = 1;

        uint64_t now = sys_get_time_ms();
        bool step = false;
        if (rdir == 0) {
            s_dk_hold_dir = 0;
        } else if (s_dk_hold_dir != rdir) {
            s_dk_hold_dir = rdir;
            s_dk_hold_t0 = now;
            s_dk_hold_next = now + 380;
            step = true;
        } else if (now >= s_dk_hold_next) {
            uint64_t held = now - s_dk_hold_t0;
            uint64_t iv = held < 1000 ? 140 : (held < 2000 ? 95 : (held < 3000 ? 62 : 40));
            s_dk_hold_next = now + iv;
            step = true;
        }
        if (step && total > 0) {
            steam_nav(rdir);
            audio_play_click();
            gamelist_free(&scratch_fav);
            return;
        }

        if (input_accept_pressed() && total > 0) {
            audio_play_deck_launch();
            launcher_launch_game(&def->items[g_app.selected_index]);
        } else if (input_pressed(SCE_CTRL_TRIANGLE) && total > 0) {
            audio_play_deck_modal(true);
            g_app.show_menu = 1;
        }
        gamelist_free(&scratch_fav);
        return;
    }

    /* steam_focus == 1: tabs or full recents row */
    if (input_pressed(SCE_CTRL_LTRIGGER)) { steam_step_tab(-1); audio_play_deck_tab(); gamelist_free(&scratch_fav); return; }
    if (input_pressed(SCE_CTRL_RTRIGGER)) { steam_step_tab(1); audio_play_deck_tab(); gamelist_free(&scratch_fav); return; }

    if (s_sec == 1) {
        if (input_pressed(SCE_CTRL_UP)) { g_ui.steam_focus = 0; s_sec = 0; audio_play_click(); }
        else if (input_repeated(SCE_CTRL_LEFT)) { steam_step_tab(-1); audio_play_deck_tab(); }
        else if (input_repeated(SCE_CTRL_RIGHT)) { steam_step_tab(1); audio_play_deck_tab(); }
        else if ((input_pressed(SCE_CTRL_DOWN) || input_accept_pressed()) && n > 0) { s_sec = 0; audio_play_click(); }
        else if (input_pressed(SCE_CTRL_TRIANGLE) && sec_list && n > 0) {
            int idx = scroller ? (((g_ui.steam_roff + g_ui.steam_rsel - 1) % sec_total + sec_total) % sec_total) : (g_ui.steam_rsel - 1);
            launch_or_details_sec(&sec_list->items[idx], true);
        }
        gamelist_free(&scratch_fav);
        return;
    }

    if (input_pressed(SCE_CTRL_UP)) {
        s_sec = 1; audio_play_click();
    } else if (input_repeated(SCE_CTRL_LEFT) || input_repeated(SCE_CTRL_RIGHT)) {
        int dir = input_repeated(SCE_CTRL_LEFT) ? -1 : 1;
        if (scroller && sec_total > DK_RECENT_N) {
            int hmax_s = DK_HMAX < (DK_RECENT_N - 1) ? DK_HMAX : (DK_RECENT_N - 1);
            int ns = (g_ui.steam_rsel - 1) + dir;
            if (ns < 0 || ns > hmax_s) {
                g_ui.steam_roff = ((g_ui.steam_roff + dir) % sec_total + sec_total) % sec_total;
                if (g_ui.steam_rsel - 1 > hmax_s) g_ui.steam_rsel = hmax_s + 1;
            } else {
                g_ui.steam_rsel = ns + 1;
            }
        } else if (n > 0) {
            g_ui.steam_rsel += dir;
            if (g_ui.steam_rsel < 1) g_ui.steam_rsel = n;
            else if (g_ui.steam_rsel > n) g_ui.steam_rsel = 1;
        }
        audio_play_click();
    } else if (input_accept_pressed() && sec_list && n > 0) {
        int idx = scroller ? (((g_ui.steam_roff + g_ui.steam_rsel - 1) % sec_total + sec_total) % sec_total) : (g_ui.steam_rsel - 1);
        launch_or_details_sec(&sec_list->items[idx], false);
    } else if (input_pressed(SCE_CTRL_TRIANGLE) && sec_list && n > 0) {
        int idx = scroller ? (((g_ui.steam_roff + g_ui.steam_rsel - 1) % sec_total + sec_total) % sec_total) : (g_ui.steam_rsel - 1);
        launch_or_details_sec(&sec_list->items[idx], true);
    }

    gamelist_free(&scratch_fav);
}

/* Build the boot cutout mask before the animation starts, so its first frame does not hitch. */
void view_deckish_boot_prebuild(void) {
    if (!s_dkmask) dk_mask_build();
}
