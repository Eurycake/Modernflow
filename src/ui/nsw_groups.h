#ifndef MODERNFLOW_NSW_GROUPS_H
#define MODERNFLOW_NSW_GROUPS_H
#include <stdbool.h>
void nsw_groups_open(void);
bool nsw_groups_active(void);
void nsw_groups_update(void);
void nsw_groups_draw(void);
void nsw_grid_header_draw(bool groups);
int nsw_grid_header_tap(void);
void nsw_search_hint(float x1);
bool nsw_header_update(bool groups, bool top_row);
bool nsw_header_focused(void);
bool nsw_page_active(void);
void nsw_page_leave(void);
void nsw_list_draw(void);
#endif
