#include <stdlib.h>
#include "ui/view_flixish.h"
#include "ui/ui_common.h"
#include "ui/ui_grid.h"
#include "ui/menus_skin.h"
#include "core/config.h"
#include "core/systems.h"
#include "core/cache.h"
#include "core/plugins.h"
#include "core/lang.h"
#include "scanner/launcher.h"
#include "scanner/gamedesc.h"
#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/async_tex.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Flixish geometry: Gravity Rush / Netflix hero mockup, preserving Deckish 3-tier nav */
#define DK_LEFT       36.0f
#define DK_COVER_LEFT 36.0f
#define DK_CY (186.0f + DK_SHIFT)
#define DK_CW (136.0f * ui_cover_size_mul())
#define DK_CH fminf(190.0f * ui_cover_size_mul(), 204.0f)
#define DK_SH fmaxf(DK_CH, fminf((190.0f + 16.0f * ui_focus_zoom_mul()) * ui_cover_size_mul(), 220.0f))
#define DK_SW (DK_CW + (DK_SH - DK_CH) * (136.0f / 190.0f))
#define DK_TOPH fmaxf(DK_SH, DK_CH)
#define DK_EXTRA fmaxf(0.0f, DK_TOPH - 196.0f)
#define DK_SHIFT 0.0f
#define DK_GAP        14.0f
#define DK_TITLE_Y (286.0f + DK_EXTRA)
#define DK_INFO_Y (316.0f + DK_EXTRA)
#define DK_PILL_Y (468.0f + DK_EXTRA)
#define DK_PILL_H     28.0f
#define DK_LABEL_Y (498.0f + DK_EXTRA)
#define DK_RECENT_Y (520.0f + DK_EXTRA)
#define DK_RCW        136.0f
#define DK_RCH        190.0f
#define DK_RGAP       14.0f
#define DK_RECENT_N   6
#define DK_HMAX       3
#define DK_PAGE_DROP  208.0f
#define DK_ROW_DROP   208.0f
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
/* Dwell state removed (no auto-expand) */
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

/* 3-second idle showcase mode */
static uint64_t s_fx_idle_t0 = 0;
static float    s_fx_idle_a = 0.0f;

float view_flixish_idle_mix(void) {
    return (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH) ? s_fx_idle_a : 0.0f;
}

/* Store slide-out Start menu & top category hits */
static UiHitRect s_store_items[8];
static UiHitRect s_store_panel = {0};
static UiHitRect s_top_tab_hits[20];
static int       s_top_tab_hit_cnt = 0;

static bool hit_rect(const UiHitRect *r, float px, float py) {
    return (r->x1 > r->x0 && px >= r->x0 && px <= r->x1 && py >= r->y0 && py <= r->y1);
}

static int fx_build_top_tabs(UiGridTab *out, int max_tabs) {
    if (!out || max_tabs <= 0) return 0;
    int n = 0;
    int start_sc = g_app.cfg.startCategory;
    if (start_sc < 0) start_sc = 0;

    /* 1. Startup category first */
    out[n].showcat = start_sc;
    if (start_sc == 0) snprintf(out[n].label, sizeof(out[n].label), "All");
    else if (start_sc >= 51 && (start_sc - 51) < g_app.collection_count)
        snprintf(out[n].label, sizeof(out[n].label), "%s", g_app.collections[start_sc - 51].display_name);
    else {
        const char *sl = cat_get_label(start_sc);
        snprintf(out[n].label, sizeof(out[n].label), "%s", (sl && sl[0]) ? sl : "All");
    }
    GameList *sraw = cache_get_raw_category_list(start_sc);
    out[n].count = sraw ? sraw->count : 0;
    n++;

    /* 2. Recents (49), Homebrews (2), Favorites (48) — respect Category Visibility in main view */
    const int fixed_ids[3] = { 49, 2, 48 };
    const char *fixed_lbls[3] = { "Recents", "Homebrews", "Favorites" };
    for (int i = 0; i < 3 && n < max_tabs; i++) {
        if (fixed_ids[i] == start_sc) continue;
        if (!config_is_category_visible(fixed_ids[i])) continue;
        out[n].showcat = fixed_ids[i];
        snprintf(out[n].label, sizeof(out[n].label), "%s", fixed_lbls[i]);
        GameList *raw = cache_get_raw_category_list(fixed_ids[i]);
        out[n].count = raw ? raw->count : 0;
        n++;
    }

    /* 3. Remaining visible categories */
    UiGridTab rest[16];
    int nr = ui_carousel_get_tabs(rest, 16);
    for (int i = 0; i < nr && n < max_tabs; i++) {
        int sc = rest[i].showcat;
        if (sc == start_sc || sc == 49 || sc == 2 || sc == 48) continue;
        out[n++] = rest[i];
    }
    return n;
}

static void fx_step_top_tab(int dir) {
    UiGridTab tabs[20];
    int nt = fx_build_top_tabs(tabs, 20);
    if (nt <= 0) return;
    int cur = 0;
    for (int i = 0; i < nt; i++) {
        if (tabs[i].showcat == g_app.current_category) { cur = i; break; }
    }
    int next = (cur + dir + nt) % nt;
    ui_select_category(tabs[next].showcat);
    audio_play_click();
}

static int fx_fit_count(void) {
    float step = DK_CW + DK_GAP;
    if (step < 16.0f) step = 16.0f;
    float right_lim = SCREEN_W - 16.0f;
    int fit = 1;
    while (fit < 12 && (DK_COVER_LEFT + (float)fit * step + DK_SW) <= right_lim) {
        fit++;
    }
    if (fit < 2) fit = 2;
    return fit;
}

static int fx_hmax(int total) {
    int fit = fx_fit_count();
    if (total <= fit) return (total > 0) ? (total - 1) : 0;
    int h = fit - 1;
    if (h < 1) h = 1;
    if (total - 2 >= 0 && h > total - 2) h = total - 2;
    return h;
}

void view_flixish_reset(void) {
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
    s_fx_idle_t0 = sys_get_time_ms();
    s_fx_idle_a = 0.0f;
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
    float BAR_Y = 510.0f;
    float target = g_ui.store_open ? 0.0f : -STORE_PANEL_W;
    g_ui.store_px += (target - g_ui.store_px) * 0.36f;
    if (fabsf(target - g_ui.store_px) < 1.0f) g_ui.store_px = target;

    bool panel_vis = (g_ui.store_px > -STORE_PANEL_W + 1.0f);
    unsigned int white = gfx_rgba(255, 255, 255, 255);

    static float s_store_hl_y = -1.0f;
    if (!g_ui.store_open && !panel_vis) s_store_hl_y = -1.0f;

    if (panel_vis) {
        float px = floorf(g_ui.store_px);
        float t_open = fmaxf(0.0f, fminf(1.0f, (g_ui.store_px + STORE_PANEL_W) / STORE_PANEL_W));
        gfx_fill_rect(0, 0, SCREEN_W, BAR_Y, ui_fade_color(gfx_rgba(6, 10, 16, 218), t_open));
        ui_draw_dk_top_status(-26.0f);

        gfx_fill_rect(px, 0, STORE_PANEL_W, BAR_Y, gfx_rgba(18, 20, 26, 252));
        gfx_fill_rect(px + STORE_PANEL_W - 1, 0, 1, BAR_Y, gfx_rgba(44, 49, 62, 230));
        gfx_fill_rect(px + STORE_PANEL_W, 0, 3, BAR_Y, ui_fade_color(gfx_rgba(0, 0, 0, 140), t_open));

        /* Header: user avatar + username (replaces START / SYSTEM MENU) */
        unsigned int acc = ui_steam_accent(255);
        const char *uname = g_app.cfg.username[0] ? g_app.cfg.username : "ModernFlow";
        if (g_ui_assets.user_avatar) {
            gfx_draw_image_scaled(g_ui_assets.user_avatar, px + 18.0f, 12.0f, 28.0f, 28.0f, white);
        } else if (g_ui_assets.user) {
            gfx_draw_image_scaled(g_ui_assets.user, px + 18.0f, 12.0f, 28.0f, 28.0f, white);
        }
        gfx_draw_text_clipped(px + 54.0f, 17.0f, STORE_PANEL_W - 72.0f, 17, white, uname);
        gfx_fill_rect(px, 52.0f, STORE_PANEL_W, 1.0f, gfx_rgba(40, 44, 56, 220));

        if (g_ui.store_item >= 0 && g_ui.store_item < 8) {
            float tgt = 58.0f + (float)g_ui.store_item * 54.0f;
            if (s_store_hl_y < 0.0f) s_store_hl_y = tgt;
            else {
                float d = tgt - s_store_hl_y;
                if (fabsf(d) < 0.8f) s_store_hl_y = tgt;
                else s_store_hl_y += d * 0.42f;
            }
            float hy = floorf(s_store_hl_y + 0.5f);
            float pin = input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS) ? 4.0f : 0.0f;
            gfx_fill_rect(px + pin, hy + pin * 0.12f, STORE_PANEL_W - 2.0f * pin, 50.0f - pin * 0.24f, gfx_rgba(32, 36, 46, 255));
            gfx_fill_rect(px + pin, hy + pin * 0.12f, 4.0f, 50.0f - pin * 0.24f, acc);
        }

        static const char *s_sub[8] = {
            "Return to main showcase", "Browse & install games", "ux0: / uma0: file browser",
            "On-screen keyboard search", "Customize Flixish & audio", "Official PS Vita Settings",
            "Open LiveArea / Suspend", "Close ModernFlow"
        };
        for (int i = 0; i < 8; i++) {
            float y1 = 58.0f + (float)i * 54.0f;
            bool sel = (g_ui.store_item == i);
            unsigned int col = sel ? white : gfx_rgba(205, 210, 222, 235);
            unsigned int icol = sel ? acc : ui_steam_accent(220);
            draw_store_menu_icon(i, px + 18.0f, y1 + 5.0f, icol);
            gfx_draw_text(px + 66.0f, y1 + 7.0f, 16, col, store_menu_lbl(i));
            gfx_draw_text_clipped(px + 66.0f, y1 + 27.0f, STORE_PANEL_W - 92.0f, 11, gfx_rgba(130, 138, 154, 225), s_sub[i]);
            gfx_fill_rect(px + 16.0f, y1 + 52.0f, STORE_PANEL_W - 32.0f, 1.0f, gfx_rgba(32, 36, 46, 180));
            s_store_items[i] = (UiHitRect){(int)px, (int)y1, (int)(px + STORE_PANEL_W), (int)(y1 + 50), i};
        }
        s_store_panel = (UiHitRect){(int)px, 0, (int)(px + STORE_PANEL_W), (int)BAR_Y, 0};
    }

    if (!g_ui.grid_mode || panel_vis) {
        gfx_fill_rect(0, BAR_Y, SCREEN_W, 544.0f - BAR_Y, gfx_rgba(10, 12, 16, 255));
        if (g_ui.store_open) {
            const char *okl = lang_get(LK_Select);
            const char *bkl = lang_get(LK_Back);
            int okw = gfx_text_width(okl, 14);
            int bkw = gfx_text_width(bkl, 14);
            float g1 = 8.0f, g2 = 26.0f, iw = 20.0f;
            float tot = (iw + g1 + okw) + g2 + (iw + g1 + bkw);
            float hx = floorf((SCREEN_W - tot) * 0.5f);
            float iy = BAR_Y + 11.0f, ty = BAR_Y + 13.0f;
            if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, hx, iy, 20, 20, white);
            gfx_draw_text(hx + iw + g1, ty, 14, white, okl);
            hx += iw + g1 + okw + g2;
            if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, hx, iy, 20, 20, white);
            gfx_draw_text(hx + iw + g1, ty, 14, white, bkl);
        } else if (!g_ui.grid_mode) {
            unsigned int pill_bg = gfx_rgba(28, 32, 41, 255);
            unsigned int lbl_col = gfx_rgba(182, 188, 200, 240);
            float py = BAR_Y + 5.0f, ph = 22.0f, ty = py + 3.0f;
            float p1w = 24.0f;
            float p2w = (float)gfx_text_width("L / R", 12) + 16.0f;
            float p3w = (float)gfx_text_width("SELECT", 12) + 16.0f;
            float p4w = (float)gfx_text_width("START", 12) + 16.0f;
            float l1w = (float)gfx_text_width("Grid", 13);
            float l2w = (float)gfx_text_width("Category", 13);
            float l3w = (float)gfx_text_width("Search", 13);
            float l4w = (float)gfx_text_width("Menu", 13);
            float g1 = 8.0f, g2 = 20.0f;
            float tot = (p1w + g1 + l1w) + g2 + (p2w + g1 + l2w) + g2 + (p3w + g1 + l3w) + g2 + (p4w + g1 + l4w);
            float hx = floorf((SCREEN_W - tot) * 0.5f);

            /* [O] Grid */
            ui_ps5_round_rect(hx, py, hx + p1w, py + ph, 12, pill_bg);
            if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, hx + 4.0f, py + 4.0f, 16.0f, 16.0f, white);
            gfx_draw_text(hx + p1w + g1, ty, 13, lbl_col, "Grid");
            g_ui.pill_hits[5] = (UiHitRect){(int)(hx - 4), (int)BAR_Y, (int)(hx + p1w + g1 + l1w + 4), 544, 5};
            hx += p1w + g1 + l1w + g2;

            /* [L / R] Category */
            ui_ps5_round_rect(hx, py, hx + p2w, py + ph, 6, pill_bg);
            gfx_draw_text_center(hx + p2w * 0.5f, py + 5.0f, 12, white, "L / R");
            g_ui.pill_hits[4] = (UiHitRect){(int)(hx - 2), (int)BAR_Y, (int)(hx + p2w * 0.5f), 544, 4};
            g_ui.pill_hits[3] = (UiHitRect){(int)(hx + p2w * 0.5f), (int)BAR_Y, (int)(hx + p2w + 2), 544, 3};
            gfx_draw_text(hx + p2w + g1, ty, 13, lbl_col, "Category");
            hx += p2w + g1 + l2w + g2;

            /* [SELECT] Search */
            ui_ps5_round_rect(hx, py, hx + p3w, py + ph, 6, pill_bg);
            gfx_draw_text_center(hx + p3w * 0.5f, py + 5.0f, 12, white, "SELECT");
            gfx_draw_text(hx + p3w + g1, ty, 13, lbl_col, "Search");
            hx += p3w + g1 + l3w + g2;

            /* [START] Menu */
            ui_ps5_round_rect(hx, py, hx + p4w, py + ph, 6, pill_bg);
            gfx_draw_text_center(hx + p4w * 0.5f, py + 5.0f, 12, white, "START");
            gfx_draw_text(hx + p4w + g1, ty, 13, lbl_col, "Menu");
            g_ui.top_store_hit = (UiHitRect){(int)(hx - 4), (int)BAR_Y, (int)(hx + p4w + g1 + l4w + 4), 544, 1};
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
#define DKM_W 240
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
        for (int s = 0; s < DKM_S; s++) {
            float Y = ((float)row + ((float)s + 0.5f) / (float)DKM_S) / (float)DKM_S;
            if (Y < 20.0f || Y > 270.0f) continue;
            float frac = (Y - 20.0f) / 250.0f;
            float dx0 = 30.0f + frac * 130.0f;
            float dx1 = 80.0f + frac * 130.0f;
            /* Bottom curve arc: y_bot = 270 - 12 * (1 - nx^2); only clip near bottom 258..270 */
            if (Y <= 258.0f) {
                ui_mask_add_span(cov, tw, 30.0f, 80.0f, DKM_S);
                ui_mask_add_span(cov, tw, 160.0f, 210.0f, DKM_S);
                ui_mask_add_span(cov, tw, dx0, dx1, DKM_S);
            } else {
                float t_arc = sqrtf(fmaxf(0.0f, 1.0f - (270.0f - Y) / 12.0f));
                float cut_x = 90.0f * t_arc; /* |X - 120| >= cut_x */
                float l_x1 = fminf(80.0f, 120.0f - cut_x);
                float r_x0 = fmaxf(160.0f, 120.0f + cut_x);
                if (l_x1 > 30.0f) ui_mask_add_span(cov, tw, 30.0f, l_x1, DKM_S);
                if (r_x0 < 210.0f) ui_mask_add_span(cov, tw, r_x0, 210.0f, DKM_S);
                float dl_x1 = fminf(dx1, 120.0f - cut_x);
                float dr_x0 = fmaxf(dx0, 120.0f + cut_x);
                if (dl_x1 > dx0) ui_mask_add_span(cov, tw, dx0, dl_x1, DKM_S);
                if (dr_x0 < dx1) ui_mask_add_span(cov, tw, dr_x0, dx1, DKM_S);
            }
        }
        uint8_t *o = dst + (size_t)row * stride;
        for (int i = 0; i < tw; i++) {
            float c = cov[i] / (float)DKM_S;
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
    float s0 = 0.45f, s1 = 28.0f;
    float sc = s0 * powf(s1 / s0, e);
    unsigned int black = gfx_rgba(0, 0, 0, 255);
    if (!s_dkmask) dk_mask_build();
    if (!s_dkmask) { gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, black); return; }
    float ox = 480.0f - 120.0f * sc;
    float oy = 272.0f - 145.0f * sc;
    ui_draw_zoom_tex(s_dkmask, ox, oy, sc / (float)DKM_S, black, true);
}

void view_flixish_draw(void) {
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

    /* Animate 3-second idle showcase mix */
    {
        uint64_t now_ms = sys_get_time_ms();
        if (s_fx_idle_t0 == 0) s_fx_idle_t0 = now_ms;
        bool can_idle = (!g_ui.store_open && !g_ui.grid_mode && !g_dk_search_focus && total > 0 && g_ui.steam_focus == 0);
        float idle_tgt = (can_idle && (now_ms - s_fx_idle_t0) >= 3000) ? 1.0f : 0.0f;
        if (idle_tgt > s_fx_idle_a) {
            s_fx_idle_a += (1.0f - s_fx_idle_a) * 0.045f;
            if (s_fx_idle_a > 0.995f) s_fx_idle_a = 1.0f;
        } else if (idle_tgt < s_fx_idle_a) {
            s_fx_idle_a += (0.0f - s_fx_idle_a) * 0.18f;
            if (s_fx_idle_a < 0.005f) s_fx_idle_a = 0.0f;
        }
    }
    float im = s_fx_idle_a;

    /* Background uses ui_draw_background(), enlarging from upper-right (280,44,680,296) to fullscreen (0,0,960,544) when idle */
    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(13, 15, 20, 255));
    {
        int cx0 = (int)floorf(280.0f * (1.0f - im) + 0.5f);
        int cy0 = (int)floorf(44.0f * (1.0f - im) + 0.5f);
        int cw0 = (int)floorf(680.0f + (960.0f - 680.0f) * im + 0.5f);
        int ch0 = (int)floorf(296.0f + (544.0f - 296.0f) * im + 0.5f);
        gfx_set_clip(cx0, cy0, cw0, ch0);
        ui_draw_background(focused, 0.0f);
        gfx_clear_clip();
    }
    float act_a = fmaxf(0.0f, 1.0f - im * 1.6f);
    if (act_a > 0.01f) {
        uint8_t a_solid = (uint8_t)(255.0f * act_a);
        uint8_t a_mid   = (uint8_t)(165.0f * act_a);
        uint8_t a_top   = (uint8_t)(220.0f * act_a);
        gfx_fill_rect(0.0f, 0.0f, 320.0f, 338.0f, gfx_rgba(13, 15, 20, a_solid));
        gfx_draw_gradient_h(320.0f, 0.0f, 120.0f, 338.0f, gfx_rgba(13, 15, 20, a_solid), gfx_rgba(13, 15, 20, a_mid));
        gfx_draw_gradient_h(440.0f, 0.0f, 180.0f, 338.0f, gfx_rgba(13, 15, 20, a_mid), gfx_rgba(13, 15, 20, 0));
        gfx_draw_gradient_v(320.0f, 44.0f, SCREEN_W - 320.0f, 44.0f, gfx_rgba(13, 15, 20, a_top), gfx_rgba(13, 15, 20, 0));
        gfx_draw_gradient_v(320.0f, 180.0f, SCREEN_W - 320.0f, 158.0f, gfx_rgba(13, 15, 20, 0), gfx_rgba(13, 15, 20, a_solid));
        gfx_fill_rect(0.0f, 338.0f, SCREEN_W, 544.0f - 338.0f, gfx_rgba(13, 15, 20, a_solid));
    }
    if (im > 0.01f) {
        /* Edge + bottom-left hero vignette when fullscreen idle (keeps logo, title & details readable) */
        gfx_draw_gradient_h(0.0f, 0.0f, 460.0f, SCREEN_H, gfx_rgba(10, 12, 16, (uint8_t)(205.0f * im)), gfx_rgba(10, 12, 16, 0));
        gfx_draw_gradient_h(800.0f, 0.0f, 160.0f, SCREEN_H, gfx_rgba(10, 12, 16, 0), gfx_rgba(10, 12, 16, (uint8_t)(115.0f * im)));
        gfx_draw_gradient_v(0.0f, 0.0f, SCREEN_W, 76.0f, gfx_rgba(10, 12, 16, (uint8_t)(135.0f * im)), gfx_rgba(10, 12, 16, 0));
        gfx_draw_gradient_v(0.0f, 210.0f, SCREEN_W, 334.0f, gfx_rgba(10, 12, 16, 0), gfx_rgba(10, 12, 16, (uint8_t)(245.0f * im)));
    }

    if (g_ui.grid_mode) {
        ui_grid_draw(def);
        draw_store_overlay_and_footer();
        return;
    }

    /* Top Bar: All, Recents, Homebrews, Favorites, ... + Search icon, Wi-Fi, Battery & Time */
    unsigned int fx_acc = ui_steam_accent(255);
    float top_fg = 1.0f - 0.45f * im;
    unsigned int fx_acc_top = ui_steam_accent((uint8_t)(255.0f * top_fg));
    gfx_fill_rect(0, 0, SCREEN_W, 46, gfx_rgba(13, 15, 20, (uint8_t)(225.0f - 165.0f * im)));
    {
        static float s_top_tab_scroll = 0.0f;
        UiGridTab top_tabs[20];
        int nt_top = fx_build_top_tabs(top_tabs, 20);
        float tab_x[20], tab_w[20];
        float cur_x = 0.0f, act_x = 0.0f, act_w = 0.0f;
        for (int ci = 0; ci < nt_top; ci++) {
            const char *lbl = top_tabs[ci].label;
            int tw = (lbl && lbl[0]) ? (gfx_text_width(lbl, 15) + 14) : 0;
            tab_x[ci] = cur_x;
            tab_w[ci] = (float)tw;
            if (top_tabs[ci].showcat == g_app.current_category) {
                act_x = cur_x;
                act_w = (float)(tw > 14 ? tw - 14 : tw);
            }
            if (tw > 0) cur_x += (float)tw + 6.0f;
        }
        float avail_w = 660.0f;
        float max_scr = fmaxf(0.0f, cur_x - avail_w);
        float tgt_scr = s_top_tab_scroll;
        if (act_x - tgt_scr < 0.0f) tgt_scr = act_x;
        else if (act_x + act_w - tgt_scr > avail_w) tgt_scr = act_x + act_w - avail_w;
        if (tgt_scr < 0.0f) tgt_scr = 0.0f;
        if (tgt_scr > max_scr) tgt_scr = max_scr;
        s_top_tab_scroll += (tgt_scr - s_top_tab_scroll) * 0.28f;
        if (fabsf(tgt_scr - s_top_tab_scroll) < 0.5f) s_top_tab_scroll = tgt_scr;
        float scr_px = floorf(s_top_tab_scroll + 0.5f);

        gfx_set_clip(36, 0, (int)avail_w + 4, 46);
        s_top_tab_hit_cnt = 0;
        for (int ci = 0; ci < nt_top; ci++) {
            const char *lbl = top_tabs[ci].label;
            if (!lbl || !lbl[0]) continue;
            float tx = 36.0f + tab_x[ci] - scr_px;
            if (tx + tab_w[ci] < 36.0f || tx > 36.0f + avail_w) continue;
            bool act = (top_tabs[ci].showcat == g_app.current_category);
            gfx_draw_text(tx, 14.0f, 15, act ? gfx_rgba(255, 255, 255, (uint8_t)(255.0f * top_fg)) : gfx_rgba(165, 172, 185, (uint8_t)(230.0f * top_fg)), lbl);
            if (act) gfx_fill_rect(tx, 36.0f, tab_w[ci] - 14.0f, 2.5f, fx_acc_top);
            if (s_top_tab_hit_cnt < 20) {
                float hx0 = fmaxf(36.0f, tx);
                float hx1 = fminf(36.0f + avail_w, tx + tab_w[ci]);
                if (hx1 > hx0) {
                    s_top_tab_hits[s_top_tab_hit_cnt++] = (UiHitRect){ (int)hx0, 0, (int)hx1, 46, top_tabs[ci].showcat };
                }
            }
        }
        gfx_clear_clip();

        /* Right-to-left uniform spacing: Time <- 12px <- Battery% <- 12px <- Wi-Fi <- 16px <- Search */
        unsigned int st_col = gfx_rgba(220, 225, 235, (uint8_t)(240.0f * top_fg));
        char tstr[24];
        ui_format_time(tstr, sizeof(tstr));
        float tw_time = (float)gfx_text_width(tstr, 15);
        float rx = 924.0f - tw_time;
        gfx_draw_text(rx, 14.0f, 15, gfx_rgba(245, 247, 252, (uint8_t)(255.0f * top_fg)), tstr);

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
        if (g_dk_search_focus) ui_ps5_round_rect(rx - 6.0f, 10.0f, rx + 24.0f, 38.0f, 6, fx_acc);
        if (g_ui_assets.xish_search) {
            gfx_draw_image_scaled(g_ui_assets.xish_search, rx, 15.0f, 18.0f, 18.0f,
                                  g_dk_search_focus ? gfx_rgba(255, 255, 255, 255) : st_col);
        }
        g_ui.top_search_hit = (UiHitRect){ (int)(rx - 8.0f), 8, (int)(rx + 26.0f), 40, 0 };
        g_ui.top_gear_hit   = (UiHitRect){ 0, 0, 0, 0, 0 };
    }

    /* Fixed lower-half poster rail (no vertical shift on Down) */
    s_hero = true;
    s_hz = 1.0f;
    s_yoff_smooth = 0.0f;

    if (total < 1) {
        draw_store_overlay_and_footer();
        draw_deck_veil();
        return;
    }

    /* Scroll + hoff smoothing (non-wrapping left-bound mode when <= 5 games fit on screen) */
    int fit = fx_fit_count();
    bool dk_finite = (total <= fit);
    int hmax = fx_hmax(total);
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

    /* 2-second dwell auto-expand disabled for Flixish (keep crisp portrait posters) */
    s_wide_state = 0;
    s_wide_W = 0.0f;
    s_wide_file = NULL;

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
    int shape = g_app.cfg.viewCoverShape[VIEW_FLIXISH];
    ui_preload_nearby_art(def, g_app.selected_index, shape, true);

    /* Compute row tile slots */
    typedef struct {
        float t, ix, iy, dw, dh;
        int l, idx;
        bool is_wide;
        vita2d_texture *tex;
    } DkTileItem;
    DkTileItem items[16];
    int icnt = 0;

    float carousel_drop = im * (DK_TOPH + 70.0f);
    float cy = 496.0f - DK_TOPH * 0.5f + carousel_drop;
    float hxs = 0.0f;
    int base = dk_finite ? 1 : (int)floorf(s);
    int kmin = dk_finite ? 0 : -1;
    int kmax = dk_finite ? (total - 1) : (fit + 2);
    int limit = dk_finite ? (total - 1) : ((total - 1 < fit + 1) ? (total - 1) : (fit + 1));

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

    /* Counter removed per Flixish clean showcase */

    for (int k = kmin; k <= kmax && icnt < 16; k++) {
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
        if (im < 0.5f && g_ui.tile_hit_count < 32) {
            g_ui.tile_hits[g_ui.tile_hit_count++] = (UiHitRect){(int)it->ix, (int)it->iy, (int)(it->ix + it->dw), (int)(it->iy + it->dh), it->idx};
        }
    }
    if (has_sel_ol) {
        if (row_active) ui_draw_cover_shine(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, 1.0f);
        ui_mf_cover_outline(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, ui_steam_hl(row_active ? 255 : 120), sel_bw, sel_bw);
    }

    /* Mockup-style Hero info: SYSTEM / CATEGORY + RECENTLY PLAYED badge, Title, Meta, 2-line Description, Red Launch + Details */
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int c_label = gfx_rgba(196, 203, 214, 245);
    const GameEntry *shown = focused ? focused : &def->items[p - 1];
    const SystemDef *sdef = sys_def_by_apptype(shown->app_type);
    const char *sysname = sdef ? cat_get_label(apptype_to_showcat(shown->app_type)) : "PS Vita";
    char pt[48] = "";
    bool has_pt = dk_cached_playtime(shown, pt, sizeof(pt));

    if (g_ui.steam_focus == 0) {
        bool is_sysapp = (shown->app_type == 42);
        bool show_info = (g_app.cfg.showInfoInMain != 0);
        char desc[320] = "";
        bool has_desc = (show_info && !is_sysapp && gamedesc_get(shown, desc, sizeof(desc)) == GDESC_READY && desc[0] != '\0');
        float normal_py0 = (496.0f - DK_TOPH) - 48.0f;
        float idle_py0   = 450.0f;
        float py0      = normal_py0 + (idle_py0 - normal_py0) * im;
        float desc_y   = py0 - (has_desc ? 46.0f : 6.0f);
        int title_sz     = (int)(28.0f - 8.0f * im + 0.5f);
        float desc_max_w = 500.0f + (284.0f - 500.0f) * im;
        float meta_y     = desc_y - ((!show_info || is_sysapp) ? 0.0f : 24.0f);
        float title_y    = meta_y - (36.0f - 6.0f * im);

        bool is_rec = false;
        for (int ri = 0; ri < g_app.recently_played.count; ri++) {
            if (strcmp(g_app.recently_played.items[ri].name, shown->name) == 0) { is_rec = true; break; }
        }

        /* Game logo on top of game title (adaptive zoom when fullscreen: small logos zoom more, big logos zoom less) */
        const char *lp = ui_get_cached_logo_path(shown);
        vita2d_texture *ltex = (lp && lp[0]) ? async_tex_request(lp) : NULL;
        if (ltex && vita2d_texture_get_width(ltex) > 0 && vita2d_texture_get_height(ltex) > 0) {
            float bw = (float)vita2d_texture_get_width(ltex);
            float bh = (float)vita2d_texture_get_height(ltex);
            float base_avail_h = fmaxf(32.0f, fminf(96.0f, title_y - 54.0f));
            float base_sc = fminf(340.0f / bw, base_avail_h / bh);
            float lw0 = bw * base_sc, lh0 = bh * base_sc;
            float fill_r = fmaxf(0.25f, fminf(0.85f, (lw0 * lh0) / (340.0f * 96.0f)));
            float t_small = 1.0f - (fill_r - 0.25f) / 0.60f;
            float target_mul = 1.15f + 0.55f * t_small;
            float lmul = 1.0f + (target_mul - 1.0f) * im;
            float avail_h = fmaxf(32.0f, fminf(96.0f * lmul, title_y - 54.0f));
            float sc = fminf((340.0f * lmul) / bw, avail_h / bh);
            float lw = bw * sc, lh = bh * sc;
            float ly = title_y - lh - 6.0f;
            if (ly < 50.0f) ly = 50.0f;
            float lx = 153.0f - lw * 0.5f;
            if (lx < 36.0f) lx = 36.0f;
            gfx_draw_image_scaled(ltex, lx, ly, lw, lh, white);
        }

        /* Game title + RECENTLY PLAYED badge beside title */
        {
            char tfit[128];
            float t_max_w = desc_max_w - (is_rec ? 130.0f : 0.0f);
            gfx_fit_text(tfit, sizeof(tfit), shown->apptitle, title_sz, t_max_w);
            gfx_draw_text(36.0f, title_y, title_sz, white, tfit);
            if (is_rec) {
                float tw_t = (float)gfx_text_width(tfit, title_sz);
                float rx = 36.0f + tw_t + 12.0f;
                float ry = title_y + ((float)title_sz - 18.0f) * 0.5f;
                ui_mf_outline(rx, ry, 118.0f, 18.0f, 3, gfx_rgba(90, 96, 110, 220), 1, 0);
                gfx_draw_text_center(rx + 59.0f, ry + 1.0f, 11, gfx_rgba(205, 210, 220, 235), "RECENTLY PLAYED");
            }
        }

        /* Metadata: System • GameID • Playtime (hidden for System apps or when Show Info is Off) */
        if (show_info && !is_sysapp) {
            float mx = 36.0f;
            char meta1[128];
            snprintf(meta1, sizeof(meta1), "%s  •  %s", sysname[0] ? sysname : "PS Vita", shown->name);
            gfx_set_clip(36, (int)meta_y - 2, (int)desc_max_w + 2, 22);
            gfx_draw_text(mx, meta_y, 14, c_label, meta1);
            if (has_pt) {
                mx += (float)gfx_text_width(meta1, 14) + 10.0f;
                gfx_draw_text(mx, meta_y, 14, gfx_rgba(160, 166, 178, 220), "•");
                mx += 14.0f;
                gfx_draw_text(mx, meta_y, 14, gfx_rgba(34, 197, 94, 255), pt);
            }
            gfx_clear_clip();
        }

        /* 2-line description anchored right above Launch/Details */
        if (has_desc) {
            gfx_set_clip(36, (int)desc_y, (int)desc_max_w + 4, 42);
            gfx_draw_text_wrapped(36.0f, desc_y, desc_max_w, 20.0f, 14, gfx_rgba(190, 196, 208, 235), desc, 2);
            gfx_clear_clip();
        }

        /* Compact 112x30 Launch & Details pills with centered X & Y labels */
        const char *l_lbl = lang_get(LK_Launch);
        const char *d_lbl = lang_get(LK_Details);
        float lw1 = (float)gfx_text_width(l_lbl, 14);
        float dw1 = (float)gfx_text_width(d_lbl, 14);
        float p1_cw = 14.0f + 7.0f + lw1;
        float p2_cw = 14.0f + 7.0f + dw1;
        float p1_sx = 36.0f + (112.0f - p1_cw) * 0.5f;
        float p2_sx = 158.0f + (112.0f - p2_cw) * 0.5f;

        ui_ps5_round_rect(36.0f, py0, 148.0f, py0 + 30.0f, 4, fx_acc);
        g_ui.pill_hits[1] = (UiHitRect){ 36, (int)py0, 148, (int)(py0 + 30.0f), 1 };
        if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, p1_sx, py0 + 8.0f, 14.0f, 14.0f, white);
        gfx_draw_text(p1_sx + 21.0f, py0 + 7.0f, 14, white, l_lbl);

        ui_ps5_round_rect(158.0f, py0, 270.0f, py0 + 30.0f, 4, gfx_rgba(24, 28, 37, 235));
        ui_mf_outline(158.0f, py0, 112.0f, 30.0f, 4, gfx_rgba(58, 64, 80, 220), 1, 0);
        g_ui.pill_hits[2] = (UiHitRect){ 158, (int)py0, 270, (int)(py0 + 30.0f), 2 };
        if (g_ui_assets.btn_triangle) gfx_draw_image_scaled(g_ui_assets.btn_triangle, p2_sx, py0 + 8.0f, 14.0f, 14.0f, white);
        gfx_draw_text(p2_sx + 21.0f, py0 + 7.0f, 14, white, d_lbl);
    }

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

    if (total <= fx_fit_count()) {
        g_ui.target = 1.0f;
        g_ui.steam_hoff = (float)(np - 1);
    } else {
        int hmax = fx_hmax(total);
        int nh = (int)g_ui.steam_hoff + dir;
        if (nh >= 0 && nh <= hmax) g_ui.steam_hoff = (float)nh;
        else g_ui.target += (float)dir;
    }

    g_ui.bg_dir = dir;
    g_app.selected_index = np - 1;
    g_ui.prev_p = np;
}

void view_flixish_update(void) {
    /* Reset 3-second idle timer on any user input */
    {
        const InputState *iin = input_get();
        if (iin->buttons != 0 || iin->pressed != 0 ||
            abs(iin->lx) > 36 || abs(iin->ly) > 36 ||
            abs(iin->rx) > 36 || abs(iin->ry) > 36 ||
            iin->touch_down || iin->touch_just_pressed || iin->touch_just_released) {
            s_fx_idle_t0 = sys_get_time_ms();
        }
    }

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
            if (fabsf(step_dx) >= 85.0f) {
                int dir = (step_dx > 0.0f) ? -1 : 1;
                g_ui.touch_sx = px;
                steam_nav(dir);
                audio_play_click();
            }
        }
    } else if (in->touch_just_released && g_ui.touch_down) {
        if (total > fx_fit_count()) ui_fling_release(VIEW_FLIXISH, g_ui.steam_focus);
        g_ui.touch_down = false;
        if (!g_ui.touch_moved) {
            float tx = g_ui.touch_sx, ty = g_ui.touch_sy;
            for (int ci = 0; ci < s_top_tab_hit_cnt; ci++) {
                if (hit_rect(&s_top_tab_hits[ci], tx, ty)) {
                    ui_select_category(s_top_tab_hits[ci].val);
                    audio_play_click();
                    gamelist_free(&scratch_fav); return;
                }
            }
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
                        if (total <= fx_fit_count()) {
                            g_ui.target = 1.0f;
                            g_ui.steam_hoff = (float)l;
                        } else {
                            int hmax = fx_hmax(total);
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
            if (input_pressed(SCE_CTRL_LTRIGGER)) { audio_play_deck_tab(); fx_step_top_tab(-1); gamelist_free(&scratch_fav); return; }
            if (input_pressed(SCE_CTRL_RTRIGGER)) { audio_play_deck_tab(); fx_step_top_tab(1); gamelist_free(&scratch_fav); return; }
        }

        if (input_pressed(SCE_CTRL_DOWN) && !s_stick_lock) {
            gamelist_free(&scratch_fav);
            return;
        }
        if (input_pressed(SCE_CTRL_UP) && !s_stick_lock) {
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
void view_flixish_boot_prebuild(void) {
    if (!s_dkmask) dk_mask_build();
}
