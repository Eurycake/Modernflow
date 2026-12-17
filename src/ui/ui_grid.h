#ifndef MODERNFLOW_UI_GRID_H
#define MODERNFLOW_UI_GRID_H

#include "core/types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int total;
    int view;
    int tw, th;
    int cols, rows, gap, rows_vis, sel_rows;
    bool scrolls;
    int gw, gh, gx, gy;
    bool rounded;
    int sb_bot;
} UiGridLayout;

typedef struct {
    int showcat;
    char label[128];
    int count;
} UiGridTab;

int ui_grid_get_tabs(UiGridTab *out, int max_tabs);
int ui_carousel_get_tabs(UiGridTab *out, int max_tabs);
UiGridLayout ui_grid_layout(int total);

void ui_grid_consume_nav_input(void);
void ui_grid_toggle_layout(bool direct);
bool ui_grid_change_category(int dir);
void ui_grid_goto_category(int showcat);

void ui_draw_ps5_lib_tile(float x, float y, float w, float h, int cr, float alpha);
void ui_draw_ps5_lib_peek(const GameList *def, float t);
void ui_ps5_peek_handoff(int sel);
int ui_ps5_peek_hit(float px, float py);
void ui_draw_dk_sliced_lr(float x, float y, float w, float h);

void ui_grid_draw(const GameList *def);
bool ui_grid_update_input(void);

/* Touch helpers for grid modes */
int  ui_grid_touch_hit(float px, float py);
void ui_grid_sb_drag(float py);
void ui_grid_touch_select(int idx, bool click);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_UI_GRID_H */
