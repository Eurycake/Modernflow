#ifndef MODERNFLOW_NSW_GROUPS_H
#define MODERNFLOW_NSW_GROUPS_H
#include <stdbool.h>
/* NSWish grid "Groups" tab (Switch style), backed by categories and collections. */
void nsw_groups_open(void);
bool nsw_groups_active(void);
void nsw_groups_update(void);
void nsw_groups_draw(void);
/* Shared Software/Groups tab header. groups = true when the Groups tab is active. */
void nsw_grid_header_draw(bool groups);
/* 0 = none, 1 = Software tab tapped, 2 = Groups tab tapped */
int nsw_grid_header_tap(void);
void nsw_search_hint(float x1);
bool nsw_header_update(bool groups, bool top_row);
bool nsw_header_focused(void);
bool nsw_page_active(void);
void nsw_page_leave(void);
void nsw_list_draw(void);
#endif
