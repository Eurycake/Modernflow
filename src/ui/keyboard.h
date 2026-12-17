#ifndef MODERNFLOW_KEYBOARD_H
#define MODERNFLOW_KEYBOARD_H
#include <stdbool.h>
#include <stddef.h>
/* Blocking themed keyboard. view = VIEW_*; returns true on Done. */
bool keyboard_run(int view, const char *title, const char *initial, char *out, size_t max_len);
#endif
