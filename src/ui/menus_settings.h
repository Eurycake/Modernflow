#ifndef MODERNFLOW_UI_MENUS_SETTINGS_H
#define MODERNFLOW_UI_MENUS_SETTINGS_H
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
void menus_settings_reset(int menu_id);
void menus_settings_update(void);
void menus_settings_draw(void);
#ifdef __cplusplus
}
#endif
#endif
