#ifndef MODERNFLOW_UI_MENUS_SKIN_H
#define MODERNFLOW_UI_MENUS_SKIN_H

#include "platform/vita_gfx.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MSK_MAIN = 0,
    MSK_SIDE,
    MSK_DEEP,
    MSK_DETAILS,
    MSK_MINI
} MskinKind;

typedef struct {
    int menu_id;
    int sel;
    int count;
    char page_title[128];
    bool is_preview;
    float shift_x;
    float scroll;
    float content_y0;
    float content_y1;
    int row_hit_count;
    struct {
        int x0, y0, x1, y1;
        int row;
    } row_hits[64];
    int side_hit_count;
    struct {
        int x0, y0, x1, y1;
        int idx;
    } side_hits[12];
    int footer_count;
    struct {
        vita2d_texture *icon;
        char label[64];
    } footer[4];
    /* Cached active row geometry (screen coords) for dropdown anchoring */
    bool has_sel_rect;
    float sel_y0, sel_y1;
} MskinCtx;

extern MskinCtx g_mskin;

MskinKind mskin_kind_for_menu(int menu_id);
bool mskin_is_sidebar_style(void); /* DECKish, Xish, or NSWish */
int  mskin_side_row_for_menu(int menu_id); /* -1 if not a side page */
int  mskin_menu_for_side_row(int row_idx); /* -1 if not a side page */
int  mskin_entry_row(void); /* NSX_ENTRY(): 1 for NSWish, 0 otherwise */
const char *mskin_o_label(void); /* "Back" on inner pages, "Close" on close pages */

/* Page drawing lifecycle */
void mskin_begin_page(int menu_id, const char *title, int sel, int count, int menu2_sel, bool is_preview);
void mskin_end_preview(void);
void mskin_add_footer(vita2d_texture *icon, const char *label);
void mskin_draw_row(int row_idx, float abs_y, const char *label, const char *value,
                    bool selected, vita2d_texture *icon, bool dimmed);
void mskin_draw_row_checkbox(int row_idx, float abs_y, const char *label, bool checked, bool selected, bool dimmed);
void mskin_content_x(float *x0, float *x1);
void mskin_add_hit(int x0, int y0, int x1, int y1, int row);
void mskin_draw_row_text(float abs_x, float abs_y, int size, unsigned int col, const char *text);
void mskin_end_page(int visible_rows_ps5, int scroll_idx_ps5, int total_rows_ps5);

/* Vertically centered mini-menu overlay (Menus 20, 21, 22, 23, 25, 27) */
void mskin_begin_mini(int menu_id, const char *title, int num_items, int sel, float x_margin);
float mskin_mini_row_y(int row_idx);
void mskin_draw_mini_row(int row_idx, const char *label, const char *value, bool selected, vita2d_texture *icon, int compat_status);
void mskin_end_mini(void);

/* Sidebar & touch helpers */
int  mskin_check_side_hit(int tx, int ty);
int  mskin_check_row_hit(int tx, int ty);
void mskin_reset_scroll(void);

typedef struct {
    vita2d_texture *icon;
    const char *label;
} MskinFooterItem;

/* Footer helper using exact Lua right-aligned xr=928 */
void mskin_draw_footer_hints(const MskinFooterItem *items, int count, bool dk_style);

/* Inline dropdown overlay (nsx_dd) */
#define MSKIN_DD_MAX_OPTS 256

typedef struct {
    char label[96];
    uint8_t rgb[3];
    bool has_rgb;
    bool checked;
    bool none;
} MskinDdOpt;

typedef void (*MskinDdCommitFn)(int selected_idx_1based, void *user);
typedef void (*MskinDdToggleFn)(const MskinDdOpt *opts, int count, void *user);

void mskin_dd_open(int menu_id, int row_idx, const MskinDdOpt *opts, int count, int cur_1based,
                   bool multi, bool center, MskinDdCommitFn on_commit, MskinDdToggleFn on_toggle, void *user);
void mskin_dd_open_at(float anchor_x0, float anchor_y0, float anchor_x1, float anchor_y1, bool right_flyout,
                      const MskinDdOpt *opts, int count, int cur_1based, MskinDdCommitFn on_commit, void *user);
void mskin_dd_open_at_multi(float anchor_x0, float anchor_y0, float anchor_x1, float anchor_y1, bool right_flyout,
                            const MskinDdOpt *opts, int count, int cur_1based,
                            MskinDdToggleFn on_toggle, MskinDdCommitFn on_close, void *user);
void mskin_dd_set_header(const char *header);
void mskin_toast_show(const char *msg, uint32_t duration_ms);
void mskin_dd_close(void);
bool mskin_dd_is_open(void);
bool mskin_dd_update(void);
void mskin_dd_draw(void);
void mskin_draw_dropdown_caret(float x, float y, unsigned int col);
void mskin_mark_dropdown(void);

/* Non-blocking LiveArea background importer (mf_bgimp_*) */
void mskin_bgimp_start(void);
void mskin_bgimp_tick(void);
void mskin_bgimp_draw(void);
bool mskin_bgimp_active(void);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_UI_MENUS_SKIN_H */
