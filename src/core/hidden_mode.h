#ifndef MODERNFLOW_CORE_HIDDEN_MODE_H
#define MODERNFLOW_CORE_HIDDEN_MODE_H
#include <stdbool.h>
#include <stdint.h>
/* Hold START for 3 s to show or hide hidden games (optional setting). A short tap still acts as START. */
#define HIDDEN_HOLD_MS 3000u
#define HIDDEN_TAP_MS  600u
#define HIDDEN_GAP_MS  500u
#define HIDDEN_IDLE_MS 60000u
typedef struct {
    bool down;
    bool spent;
    uint64_t t0;
    uint64_t last;
} HoldTap;
typedef enum { HOLD_NONE = 0, HOLD_TAP, HOLD_FIRED } HoldEvent;
HoldEvent hold_tap_update(HoldTap *h, bool down, uint64_t now_ms);
bool hidden_idle_expired(uint64_t last_input_ms, uint64_t now_ms);
#endif
