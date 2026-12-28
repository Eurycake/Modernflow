#include "core/hidden_mode.h"
HoldEvent hold_tap_update(HoldTap *h, bool down, uint64_t now_ms) {
    HoldEvent ev = HOLD_NONE;
    /* Nobody polled the pad for a while (system dialog, sleep): the hold time is unknown, so drop it. */
    bool gap = h->down && now_ms - h->last > HIDDEN_GAP_MS;
    if (gap) h->spent = true;
    if (down && !h->down) {
        h->t0 = now_ms;
        h->spent = false;
    } else if (down && !h->spent && now_ms - h->t0 >= HIDDEN_HOLD_MS) {
        h->spent = true;
        ev = HOLD_FIRED;
    } else if (!down && h->down && !h->spent && now_ms - h->t0 < HIDDEN_TAP_MS) {
        ev = HOLD_TAP;
    }
    h->down = down;
    h->last = now_ms;
    return ev;
}
bool hidden_idle_expired(uint64_t last_input_ms, uint64_t now_ms) {
    return now_ms > last_input_ms && now_ms - last_input_ms >= HIDDEN_IDLE_MS;
}
