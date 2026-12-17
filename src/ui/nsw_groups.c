#include "ui/nsw_groups.h"
#include "ui/ui_common.h"
#include "ui/ui_grid.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/async_tex.h"
#include "core/cache.h"
#include "core/systems.h"
#include "core/config.h"
#include "core/lang.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#define COLS 4
#define CW 220.0f
#define CH 176.0f
#define GX 22.0f
#define GAP 12.0f
#define GY 80.0f
#define VT 66
#define VB 484
#define PIN_MAX 48
#define PIN_FILE MF_DATA_DIR "/nsw_pins.txt"

static bool s_open;
static int s_sel, s_scroll, s_touch = -1;
static float s_spos;
static int s_cat[160], s_count;
static char s_pins[PIN_MAX][132];
static int s_npins;
static int s_pop; /* 0 none, 1 details popup */
static int s_pop_sel;
static float s_hl_x = -1.0f, s_hl_y;
static int s_hf = -1; /* header focus: -1 none, 0 name, 1 Software, 2 Groups */
static bool s_page, s_list; /* group page / category list */
static int s_page_cat, s_prev_cat, s_lsel, s_ltop, s_lcount;
static int s_lcat[160];
static int s_tab_sw_x0, s_tab_sw_x1, s_tab_gr_x0, s_tab_gr_x1;

void nsw_groups_open(void);

/* ---------- shared header ---------- */
#define TAB_W 170.0f
#define SW_CX 455.0f
#define GR_CX 680.0f
#define LIST_ROWS 8

void nsw_grid_header_draw(bool groups) {
    unsigned int white = gfx_rgba(255, 255, 255, 255), teal = gfx_rgba(0, 210, 220, 255);
    const char *title = cat_get_label(s_page ? s_page_cat : g_app.current_category);
    if (!title || !title[0]) title = lang_get(LK_All_Software);
    const float cy = 38.0f; /* shared centre line for icon, badges and text */
    vita2d_texture *ic = g_ui_assets.nsw_grid_icon, *lt = g_ui_assets.nsw_grid_l_badge, *rt = g_ui_assets.nsw_grid_r_badge;
    if (ic) gfx_draw_image(ic, 50, cy - (float)vita2d_texture_get_height(ic) * 0.5f);
    gfx_draw_text_clipped(98, cy - 13, s_page ? 820 : 170, 22, white, title);
    gfx_fill_rect(22, 65, 916, 1, gfx_rgba(225, 225, 225, 205));
    if (s_page) return;

    float ws = (float)gfx_text_width("Software", 22), wg = (float)gfx_text_width("Groups", 22);
    if (lt) gfx_draw_image(lt, 300, cy - (float)vita2d_texture_get_height(lt) * 0.5f);
    if (rt) gfx_draw_image(rt, 800, cy - (float)vita2d_texture_get_height(rt) * 0.5f);
    gfx_draw_text(SW_CX - ws * 0.5f, cy - 13, 22, groups ? white : teal, "Software");
    gfx_draw_text(GR_CX - wg * 0.5f, cy - 13, 22, groups ? teal : white, "Groups");
    gfx_fill_rect((groups ? GR_CX : SW_CX) - TAB_W * 0.5f, 60, TAB_W, 4, teal);
    if (s_hf == 0) gfx_draw_rect_outline(42, 18, 232, 40, 2.0f, white);
    else if (s_hf > 0) gfx_draw_rect_outline((s_hf == 2 ? GR_CX : SW_CX) - TAB_W * 0.5f, 16, TAB_W, 40, 2.0f, white);
    s_tab_sw_x0 = (int)(SW_CX - TAB_W * 0.5f); s_tab_sw_x1 = (int)(SW_CX + TAB_W * 0.5f);
    s_tab_gr_x0 = (int)(GR_CX - TAB_W * 0.5f); s_tab_gr_x1 = (int)(GR_CX + TAB_W * 0.5f);
}

int nsw_grid_header_tap(void) {
    if (s_page) return 0;
    if (input_touch_tapped_rect(s_tab_sw_x0, 14, s_tab_sw_x1 - s_tab_sw_x0, 48)) return 1;
    if (input_touch_tapped_rect(s_tab_gr_x0, 14, s_tab_gr_x1 - s_tab_gr_x0, 48)) return 2;
    return 0;
}

/* ---------- category list ---------- */
static void list_open(void) {
    UiGridTab tabs[64];
    int n = ui_carousel_get_tabs(tabs, 64);
    static const int extra[2] = {2, 47}; /* Homebrews, System apps: always listed */
    s_lcount = 0;
    for (int i = 0; i < n && s_lcount < 160; i++) {
        const GameList *g = tabs[i].showcat == 0 ? &g_app.all_games : cache_get_raw_category_list(tabs[i].showcat);
        if (g && g->count > 0) s_lcat[s_lcount++] = tabs[i].showcat;
    }
    for (int e = 0; e < 2; e++) {
        bool have = false;
        for (int i = 0; i < s_lcount; i++) if (s_lcat[i] == extra[e]) have = true;
        const GameList *g = cache_get_raw_category_list(extra[e]);
        if (!have && g && g->count > 0 && s_lcount < 160) s_lcat[s_lcount++] = extra[e];
    }
    if (!s_lcount) return;
    s_lsel = 0;
    for (int i = 0; i < s_lcount; i++) if (s_lcat[i] == g_app.current_category) s_lsel = i;
    s_ltop = 0;
    s_list = true;
    audio_play_click();
}

static void list_pick(int i) {
    s_list = false;
    s_hf = -1;
    audio_play_click();
    ui_select_category(s_lcat[i]);
}

void nsw_list_draw(void) {
    if (!s_list) return;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    if (s_lsel < s_ltop) s_ltop = s_lsel;
    if (s_lsel >= s_ltop + LIST_ROWS) s_ltop = s_lsel - LIST_ROWS + 1;
    int rows = s_lcount < LIST_ROWS ? s_lcount : LIST_ROWS;
    gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 140));
    gfx_fill_rect(40, 66, 360, (float)rows * 48.0f + 16.0f, gfx_rgba(60, 60, 60, 255));
    for (int r = 0; r < rows; r++) {
        int i = s_ltop + r;
        float y = 74.0f + (float)r * 48.0f;
        gfx_draw_text_clipped(64, y + 10, 320, 20, white, cat_get_label(s_lcat[i]));
        if (i == s_lsel) gfx_draw_rect_outline(50, y, 340, 44, 2.0f, white);
    }
}

/* ---------- group page + header navigation ---------- */
static void page_back(void) {
    int cat = s_page_cat;
    s_page = false;
    ui_select_category(s_prev_cat);
    nsw_groups_open();
    for (int i = 0; i < s_count; i++) if (s_cat[i] == cat) s_sel = i;
    s_scroll = s_sel / COLS > 0 ? s_sel / COLS - 1 : 0;
    s_spos = (float)s_scroll;
}

bool nsw_page_active(void) { return s_page; }
bool nsw_header_focused(void) { return s_hf >= 0 || s_list; }
void nsw_page_leave(void) { s_page = false; }

/* true = input consumed. top_row: selection is on the first grid row. */
bool nsw_header_update(bool groups, bool top_row) {
    const InputState *in = input_get();
    if (s_page) {
        if (g_app.current_category != s_page_cat) s_page = false;
        else if (input_cancel_pressed()) { page_back(); return true; }
        else return false;
    }
    if (s_list) {
        if (input_cancel_pressed()) { s_list = false; audio_play_click(); }
        else if (input_repeated(SCE_CTRL_UP) && s_lsel > 0) { s_lsel--; audio_play_click(); }
        else if (input_repeated(SCE_CTRL_DOWN) && s_lsel < s_lcount - 1) { s_lsel++; audio_play_click(); }
        else if (input_accept_pressed()) list_pick(s_lsel);
        else for (int r = 0; r < LIST_ROWS && s_ltop + r < s_lcount; r++)
            if (input_touch_tapped_rect(50, 74 + r * 48, 340, 44)) { list_pick(s_ltop + r); break; }
        return true;
    }
    if (!groups && input_touch_tapped_rect(42, 14, 232, 48)) { s_hf = -1; list_open(); return true; }
    if (s_hf < 0) {
        if (top_row && input_pressed(SCE_CTRL_UP)) { s_hf = groups ? 2 : 1; audio_play_click(); return true; }
        return false;
    }
    if (in->touch_just_pressed || input_pressed(SCE_CTRL_LTRIGGER) || input_pressed(SCE_CTRL_RTRIGGER) ||
        input_pressed(SCE_CTRL_SELECT) || input_pressed(SCE_CTRL_SQUARE) || input_pressed(SCE_CTRL_START)) {
        s_hf = -1;
        return false;
    }
    if (input_cancel_pressed() || input_pressed(SCE_CTRL_DOWN)) { s_hf = -1; audio_play_click(); }
    else if (input_repeated(SCE_CTRL_LEFT) && s_hf > (groups ? 1 : 0)) { s_hf--; audio_play_click(); }
    else if (input_repeated(SCE_CTRL_RIGHT) && s_hf < 2) { s_hf++; audio_play_click(); }
    else if (input_accept_pressed()) {
        if (s_hf == 0) list_open();
        else if (s_hf == 2 && !groups) nsw_groups_open();
        else if (s_hf == 1 && groups) { s_open = false; audio_play_click(); }
    }
    return true;
}

/* Footer hint: SELECT button + search icon, right edge at x1. */
void nsw_search_hint(float x1) {
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    if (g_ui_assets.btn_select) gfx_draw_image_scaled(g_ui_assets.btn_select, x1 - 71.0f, 502, 44, 20, white);
    if (g_ui_assets.xish_search) gfx_draw_image_scaled(g_ui_assets.xish_search, x1 - 20.0f, 502, 20, 20, white);
}

/* ---------- pins ---------- */
static void pins_load(void) {
    s_npins = 0;
    FILE *f = fopen(PIN_FILE, "r");
    if (!f) return;
    char l[132];
    while (s_npins < PIN_MAX && fgets(l, sizeof(l), f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (l[0]) snprintf(s_pins[s_npins++], sizeof(s_pins[0]), "%s", l);
    }
    fclose(f);
}
static void pins_save(void) {
    FILE *f = fopen(PIN_FILE, "w");
    if (!f) return;
    for (int i = 0; i < s_npins; i++) fprintf(f, "%s\n", s_pins[i]);
    fclose(f);
}
static void key_of(int cat, char *out, size_t n) {
    if (cat >= 51 && cat - 51 < g_app.collection_count) snprintf(out, n, "col:%s", g_app.collections[cat - 51].filename);
    else snprintf(out, n, "cat:%d", cat);
}
static int pin_index(int cat) {
    char k[132];
    key_of(cat, k, sizeof(k));
    for (int i = 0; i < s_npins; i++) if (!strcmp(s_pins[i], k)) return i;
    return -1;
}
static void pin_toggle(int cat) {
    int i = pin_index(cat);
    if (i >= 0) {
        memmove(s_pins[i], s_pins[i + 1], (size_t)(s_npins - i - 1) * sizeof(s_pins[0]));
        s_npins--;
    } else {
        if (s_npins >= PIN_MAX) s_npins = PIN_MAX - 1;
        memmove(s_pins[1], s_pins[0], (size_t)s_npins * sizeof(s_pins[0]));
        key_of(cat, s_pins[0], sizeof(s_pins[0]));
        s_npins++;
    }
    pins_save();
}

static void build_list(void) {
    UiGridTab tabs[64];
    int n = ui_carousel_get_tabs(tabs, 64), all[160], na = 0;
    for (int i = 0; i < n; i++)
        if (tabs[i].showcat < 51) all[na++] = tabs[i].showcat;
    for (int c = 0; c < g_app.collection_count && na < 160; c++) all[na++] = 51 + c;
    int ne = 0; /* hide empty categories/collections */
    for (int i = 0; i < na; i++) {
        const GameList *g = all[i] == 0 ? &g_app.all_games : cache_get_raw_category_list(all[i]);
        if (g && g->count > 0) all[ne++] = all[i];
    }
    na = ne;
    s_count = 0;
    for (int p = 0; p < s_npins; p++)
        for (int i = 0; i < na; i++) {
            char k[132];
            key_of(all[i], k, sizeof(k));
            if (!strcmp(k, s_pins[p])) { s_cat[s_count++] = all[i]; all[i] = -1; }
        }
    for (int i = 0; i < na; i++) if (all[i] >= 0) s_cat[s_count++] = all[i];
    if (s_sel >= s_count) s_sel = s_count > 0 ? s_count - 1 : 0;
}

void nsw_groups_open(void) {
    s_open = true;
    s_pop = 0;
    pins_load();
    s_sel = 0;
    build_list();
    for (int i = 0; i < s_count; i++) if (s_cat[i] == g_app.current_category) s_sel = i;
    s_scroll = s_sel / COLS;
    if (s_scroll > 0) s_scroll--;
    s_spos = (float)s_scroll;
    s_touch = -1;
    s_hl_x = -1.0f;
    audio_play_click();
}
bool nsw_groups_active(void) { return s_open; }

static void card_pos(int i, float *x, float *y) {
    *x = GX + (float)(i % COLS) * (CW + GAP);
    *y = GY + ((float)(i / COLS) - s_spos) * (CH + GAP);
}

/* ---------- actions ---------- */
static void rename_group(void) {
    int col = s_cat[s_sel] - 51;
    char name[64];
    snprintf(name, sizeof(name), "%s", g_app.collections[col].display_name);
    if (!input_ime_run("Rename", name, name, 40) || !name[0]) return;
    cache_rename_collection(col, name);
}

static void delete_group(void) {
    int col = s_cat[s_sel] - 51;
    if (!input_msg_confirm(lang_get(LK_Delete_collection_q))) return;
    int cur = g_app.current_category;
    char k[132];
    key_of(s_cat[s_sel], k, sizeof(k));
    int pi = pin_index(s_cat[s_sel]);
    cache_delete_collection(col);
    if (pi >= 0) {
        memmove(s_pins[pi], s_pins[pi + 1], (size_t)(s_npins - pi - 1) * sizeof(s_pins[0]));
        s_npins--;
        pins_save();
    }
    if (cur == 51 + col) ui_select_category(0);
    else if (cur > 51 + col) ui_select_category(cur - 1);
    build_list();
}

static void open_group(void) {
    if (s_sel >= s_count) return;
    s_open = false;
    s_hf = -1;
    audio_play_click();
    s_prev_cat = g_app.current_category;
    s_page_cat = s_cat[s_sel];
    s_page = true;
    ui_select_category(s_page_cat);
}

/* popup rows: 0 Rename, 1 Pin/Unpin, 2 Delete. Collections show all, categories only Pin. */
static int pop_rows(int *ids) {
    int n = 0;
    bool col = s_sel < s_count && s_cat[s_sel] >= 51;
    if (col) ids[n++] = 0;
    ids[n++] = 1;
    if (col) ids[n++] = 2;
    return n;
}

static void pop_run(int id) {
    s_pop = 0;
    if (id == 0) rename_group();
    else if (id == 1) { pin_toggle(s_cat[s_sel]); int c = s_cat[s_sel]; build_list(); for (int i = 0; i < s_count; i++) if (s_cat[i] == c) s_sel = i; }
    else if (id == 2) delete_group();
}

void nsw_groups_update(void) {
    const InputState *in = input_get();
    int n = s_count;
    if (s_pop) {
        int ids[3], rn = pop_rows(ids);
        if (input_cancel_pressed()) { s_pop = 0; audio_play_click(); return; }
        if (input_repeated(SCE_CTRL_UP) && s_pop_sel > 0) { s_pop_sel--; audio_play_click(); }
        if (input_repeated(SCE_CTRL_DOWN) && s_pop_sel < rn - 1) { s_pop_sel++; audio_play_click(); }
        if (input_accept_pressed()) { audio_play_click(); pop_run(ids[s_pop_sel]); return; }
        for (int i = 0; i < rn; i++)
            if (input_touch_tapped_rect(330, 224 + i * 48, 300, 44)) { audio_play_click(); pop_run(ids[i]); return; }
        return;
    }
    if (nsw_header_update(true, s_sel < COLS)) return;
    if (input_cancel_pressed() || input_pressed(SCE_CTRL_LTRIGGER) || input_pressed(SCE_CTRL_RTRIGGER) ||
        nsw_grid_header_tap() == 1) { s_open = false; audio_play_click(); return; }
    if (input_pressed(SCE_CTRL_SELECT)) {
        if (ui_open_search()) s_open = false;
        return;
    }
    if (input_pressed(SCE_CTRL_TRIANGLE) && n > 0) { s_pop = 1; s_pop_sel = 0; audio_play_click(); return; }
    int old = s_sel;
    if (input_repeated(SCE_CTRL_LEFT) && s_sel > 0) s_sel--;
    if (input_repeated(SCE_CTRL_RIGHT) && s_sel < n - 1) s_sel++;
    if (input_repeated(SCE_CTRL_UP) && s_sel >= COLS) s_sel -= COLS;
    if (input_repeated(SCE_CTRL_DOWN) && n > 0 && s_sel / COLS < (n - 1) / COLS) {
        s_sel += COLS;
        if (s_sel >= n) s_sel = n - 1;
    }
    if (s_sel != old) audio_play_click();
    if (input_accept_pressed()) { open_group(); return; }

    if (in->touch_just_pressed) {
        s_touch = -1;
        for (int i = 0; i < n; i++) {
            float x, y;
            card_pos(i, &x, &y);
            if (y + CH > VT && y < VB && input_touch_in_rect(x, y, CW, CH)) s_touch = i;
        }
    }
    if (in->touch_just_released && !in->touch_dragged && s_touch >= 0) {
        s_sel = s_touch;
        open_group();
    }
    if (in->touch_just_released && in->touch_dragged && n > 0) {
        int dy = in->touch_y - in->touch_start_y;
        if (dy < -60 && s_sel / COLS < (n - 1) / COLS) { s_sel += COLS; if (s_sel >= n) s_sel = n - 1; }
        else if (dy > 60 && s_sel >= COLS) s_sel -= COLS;
    }
}

/* ---------- drawing ---------- */
static void thumb(const GameList *gl, int i, float x, float y, float w, float h) {
    vita2d_texture *t = NULL;
    if (gl && i < gl->count) {
        const char *p = ui_game_cover_path(&gl->items[i], 2);
        if (p[0]) t = async_tex_request(p);
    }
    if (t) ui_draw_cover_rounded(t, x, y, w, h, 1, 0, true, gfx_rgba(255, 255, 255, 255));
}

static void draw_hint(vita2d_texture *ico, const char *lab, float x, unsigned int white) {
    if (ico) gfx_draw_image_scaled(ico, x, 502, 20, 20, white);
    gfx_draw_text(x + 27, 500, 20, white, lab);
}

void nsw_groups_draw(void) {
    if (!s_open) return;
    unsigned int white = gfx_rgba(255, 255, 255, 255), rule = gfx_rgba(225, 225, 225, 205);
    unsigned int card = gfx_rgba(60, 60, 60, 255);

    int sr = s_sel / COLS;
    if (sr < s_scroll) s_scroll = sr;
    if (sr > s_scroll + 1) s_scroll = sr - 1;
    s_spos += ((float)s_scroll - s_spos) * 0.3f;
    if (fabsf((float)s_scroll - s_spos) < 0.01f) s_spos = (float)s_scroll;

    gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(45, 45, 45, 255));
    nsw_grid_header_draw(true);

    float sel_x = 0, sel_y = 0;
    gfx_set_clip(0, VT, SCREEN_W, VB - VT);
    for (int i = 0; i < s_count; i++) {
        float x, y;
        card_pos(i, &x, &y);
        if (y + CH < VT || y > VB) continue;
        int cat = s_cat[i];
        const GameList *gl = cat == 0 ? &g_app.all_games : cache_get_raw_category_list(cat);
        gfx_fill_rect(x, y, CW, CH, card);
        thumb(gl, 0, x + 10, y + 10, 128, 128);
        thumb(gl, 1, x + 146, y + 10, 64, 60);
        thumb(gl, 2, x + 146, y + 78, 64, 60);
        const char *name = cat >= 51 ? g_app.collections[cat - 51].display_name : cat_get_label(cat);
        gfx_draw_text_clipped(x + 10, y + 146, CW - 20, 20, white, name);
    }
    if (s_count > 0 && s_hf < 0) {
        card_pos(s_sel, &sel_x, &sel_y);
        if (s_hl_x < 0.0f) { s_hl_x = sel_x; s_hl_y = sel_y; }
        else { float dw = CW, dh = CH; ui_glide_rect(&s_hl_x, &s_hl_y, &dw, &dh, sel_x, sel_y, CW, CH); }
        float sc = ui_press_scale(true), ow = CW * sc, oh = CH * sc;
        ui_mf_cover_outline(floorf(s_hl_x + (CW - ow) * 0.5f + 0.5f), floorf(s_hl_y + (CH - oh) * 0.5f + 0.5f),
                            ow, oh, 0, s_pop ? gfx_rgba(255, 255, 255, 90) : white, 2, 3);
    }
    gfx_clear_clip();

    gfx_fill_rect(22, 484, 916, 1, rule);
    if (g_ui_assets.nsw_grid_controller) gfx_draw_image(g_ui_assets.nsw_grid_controller, 40, 501);
    if (g_ui_assets.btn_o) gfx_draw_image_scaled(g_ui_assets.btn_o, 101, 503, 20, 20, white);
    {
        int w_det = 20 + 7 + gfx_text_width(lang_get(LK_Details), 20);
        int w_st = 20 + 7 + gfx_text_width("Start", 20);
        float x = 938.0f - (float)(w_det + 24 + w_st);
        nsw_search_hint(x - 24.0f);
        draw_hint(g_ui_assets.btn_triangle, lang_get(LK_Details), x, white);
        draw_hint(g_ui_assets.btn_x, "OK", x + (float)w_det + 24.0f, white);
    }

    int rows = (s_count + COLS - 1) / COLS;
    if (rows > 2) {
        float th = (float)(VB - VT - 8) * 2.0f / (float)rows, ty = VT + 4 + ((float)(VB - VT - 8) - th) * s_spos / (float)(rows - 2);
        gfx_fill_rect(948, ty, 4, th, gfx_rgba(120, 120, 120, 255));
    }

    if (s_pop && s_sel < s_count) {
        int ids[3], rn = pop_rows(ids);
        static const char *lab[3] = {"Rename", "Pin to top", "Delete"};
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 140));
        float ph = 64.0f + (float)rn * 48.0f;
        gfx_fill_rect(320, 160, 320, ph, card);
        int cat = s_cat[s_sel];
        const char *name = cat >= 51 ? g_app.collections[cat - 51].display_name : cat_get_label(cat);
        gfx_draw_text_clipped(340, 172, 280, 22, white, name);
        gfx_fill_rect(336, 204, 288, 1, rule);
        for (int i = 0; i < rn; i++) {
            float ry = 224.0f + (float)i * 48.0f;
            const char *t = ids[i] == 1 && pin_index(cat) >= 0 ? "Unpin" : lab[ids[i]];
            gfx_draw_text(354, ry + 10, 20, white, t);
            if (i == s_pop_sel) gfx_draw_rect_outline(330, ry, 300, 44, 2.0f, white);
        }
    }
}
