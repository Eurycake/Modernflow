#ifndef MODERNFLOW_UI_MENUS_SETTINGS_H
#define MODERNFLOW_UI_MENUS_SETTINGS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void menus_settings_reset(int menu_id);
void menus_settings_update(void);
void menus_settings_draw(void);

/* Shared skin-aware frame/row helpers if needed externally */
void menu_draw_frame(const char *title, const char *left_hint, const char *right_hint);
void menu_draw_list_row(int row_idx, const char *label, const char *value, bool selected);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_UI_MENUS_SETTINGS_H */
