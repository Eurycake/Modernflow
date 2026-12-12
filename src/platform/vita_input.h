#ifndef MODERNFLOW_VITA_INPUT_H
#define MODERNFLOW_VITA_INPUT_H

#include <psp2/ctrl.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t buttons;
    uint32_t prev_buttons;
    uint32_t pressed;
    uint32_t released;
    uint32_t repeated;

    int lx, ly; /* -128..127 centered */
    int rx, ry;

    /* Primary touch point */
    bool touch_down;
    bool touch_just_pressed;
    bool touch_just_released;
    int touch_x, touch_y;
    int touch_start_x, touch_start_y;
    int touch_prev_x, touch_prev_y;
    int touch_dx, touch_dy;
    uint64_t touch_down_ms;
    bool touch_dragged;

    /* Logical Accept / Cancel (respecting X/O swap) */
    uint32_t accept_btn;
    uint32_t cancel_btn;
} InputState;

void input_init(void);
void input_update(bool swap_xo);
const InputState *input_get(void);
void input_set_blocked(bool b); /* true = ignore all buttons and touch */

bool input_pressed(uint32_t mask);
bool input_held(uint32_t mask);
bool input_repeated(uint32_t mask);
bool input_accept_pressed(void);
bool input_cancel_pressed(void);

bool input_touch_in_rect(int x, int y, int w, int h);
bool input_touch_tapped_rect(int x, int y, int w, int h);

/* Blocking/non-blocking IME keyboard dialog */
bool input_ime_run(const char *title, const char *initial_text, char *out_utf8, size_t max_len);

/* System message dialog (OK or YES/NO) */
bool input_msg_confirm(const char *msg);
void input_msg_alert(const char *msg);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_VITA_INPUT_H */
