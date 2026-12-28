#include "platform/vita_input.h"
#include "platform/vita_sys.h"
#include "platform/vita_gfx.h"
#include <psp2/touch.h>
#include <psp2/ime_dialog.h>
#include <psp2/message_dialog.h>
#include <psp2/common_dialog.h>
#include <psp2/display.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <psp2/common_dialog.h>
#include "core/lang.h"
#include "core/hidden_mode.h"
#include "ui/keyboard.h"
#include "ui/ui_common.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static InputState s_in;
static uint64_t s_rep_next[32];
void input_init(void) {
    memset(&s_in, 0, sizeof(s_in));
    memset(s_rep_next, 0, sizeof(s_rep_next));
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
}
static bool s_blocked = false;
void input_set_blocked(bool b) { s_blocked = b; }
static HoldTap s_start_hold;
static bool s_start_fired = false;
static uint64_t s_last_activity = 0;
bool input_start_hold_fired(void) { return s_start_fired; }
uint64_t input_last_activity_ms(void) { return s_last_activity; }
void input_update(bool swap_xo) {
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    sceCtrlPeekBufferPositive(0, &pad, 1);
    s_in.prev_buttons = s_in.buttons;
    s_in.buttons = pad.buttons;
    s_in.lx = (int)pad.lx - 128;
    s_in.ly = (int)pad.ly - 128;
    s_in.rx = (int)pad.rx - 128;
    s_in.ry = (int)pad.ry - 128;
    {
        static uint32_t dir = 0;
        int ax = s_in.lx < 0 ? -s_in.lx : s_in.lx, ay = s_in.ly < 0 ? -s_in.ly : s_in.ly;
        uint32_t h = s_in.lx < 0 ? SCE_CTRL_LEFT : SCE_CTRL_RIGHT;
        uint32_t v = s_in.ly < 0 ? SCE_CTRL_UP : SCE_CTRL_DOWN;
        int lim = (dir == h || dir == v) ? 44 : 64;
        bool horiz = (dir == h) ? (ay <= ax + 16) : (dir == v) ? (ax > ay + 16) : (ax > ay);
        dir = horiz ? (ax > lim ? h : 0) : (ay > lim ? v : 0);
        s_in.buttons |= dir;
    }
    uint64_t now = sys_get_time_ms();
    if (s_in.buttons || abs(s_in.rx) > 40 || abs(s_in.ry) > 40) s_last_activity = now;
    s_start_fired = false;
    if (g_app.cfg.hiddenShortcut) {
        /* a short press reaches the menus as START on release */
        HoldEvent hold = hold_tap_update(&s_start_hold, (pad.buttons & SCE_CTRL_START) != 0, now);
        s_start_fired = (hold == HOLD_FIRED) && !s_blocked;
        s_in.buttons &= ~(uint32_t)SCE_CTRL_START;
        if (hold == HOLD_TAP) s_in.buttons |= SCE_CTRL_START;
    }
    s_in.pressed  = s_in.buttons & ~s_in.prev_buttons;
    s_in.released = ~s_in.buttons & s_in.prev_buttons;
    s_in.repeated = s_in.pressed;
    for (int bit = 0; bit < 32; bit++) {
        uint32_t m = 1U << bit;
        if (s_in.pressed & m) {
            s_rep_next[bit] = now + 320;
        } else if ((s_in.buttons & m) && now >= s_rep_next[bit]) {
            s_in.repeated |= m;
            s_rep_next[bit] = now + 115;
        }
    }
    lang_set_swap_xo(swap_xo);
    if (swap_xo) {
        s_in.accept_btn = SCE_CTRL_CIRCLE;
        s_in.cancel_btn = SCE_CTRL_CROSS;
    } else {
        s_in.accept_btn = SCE_CTRL_CROSS;
        s_in.cancel_btn = SCE_CTRL_CIRCLE;
    }
    SceTouchData td;
    memset(&td, 0, sizeof(td));
    sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1);
    bool prev_down = s_in.touch_down;
    s_in.touch_just_pressed = false;
    s_in.touch_just_released = false;
    s_in.touch_dx = 0;
    s_in.touch_dy = 0;
    if (td.reportNum > 0) {
        s_last_activity = now;
        int tx = (int)((float)td.report[0].x * (float)SCREEN_W / 1920.0f);
        int ty = (int)((float)td.report[0].y * (float)SCREEN_H / 1088.0f);
        if (!prev_down) {
            s_in.touch_down = true;
            s_in.touch_just_pressed = true;
            s_in.touch_x = s_in.touch_start_x = s_in.touch_prev_x = tx;
            s_in.touch_y = s_in.touch_start_y = s_in.touch_prev_y = ty;
            s_in.touch_down_ms = now;
            s_in.touch_dragged = false;
        } else {
            s_in.touch_prev_x = s_in.touch_x;
            s_in.touch_prev_y = s_in.touch_y;
            s_in.touch_x = tx;
            s_in.touch_y = ty;
            s_in.touch_dx = tx - s_in.touch_prev_x;
            s_in.touch_dy = ty - s_in.touch_prev_y;
            if (abs(tx - s_in.touch_start_x) > 10 || abs(ty - s_in.touch_start_y) > 10) {
                s_in.touch_dragged = true;
            }
        }
    } else if (prev_down) {
        s_in.touch_down = false;
        s_in.touch_just_released = true;
    }
    if (s_blocked) {
        s_in.buttons = 0; s_in.pressed = 0; s_in.released = 0; s_in.repeated = 0;
        s_in.lx = s_in.ly = s_in.rx = s_in.ry = 0;
        s_in.touch_down = false; s_in.touch_just_pressed = false; s_in.touch_just_released = false;
        s_in.touch_dx = s_in.touch_dy = 0;
    }
}
const InputState *input_get(void) { return &s_in; }
bool input_pressed(uint32_t mask) { return (s_in.pressed & mask) != 0; }
bool input_held(uint32_t mask) { return (s_in.buttons & mask) != 0; }
bool input_repeated(uint32_t mask) { return (s_in.repeated & mask) != 0; }
bool input_accept_pressed(void) { return (s_in.pressed & s_in.accept_btn) != 0; }
bool input_cancel_pressed(void) { return (s_in.pressed & s_in.cancel_btn) != 0; }
bool input_touch_in_rect(int x, int y, int w, int h) {
    return s_in.touch_x >= x && s_in.touch_x < x + w && s_in.touch_y >= y && s_in.touch_y < y + h;
}
bool input_touch_tapped_rect(int x, int y, int w, int h) {
    return s_in.touch_just_released && !s_in.touch_dragged && input_touch_in_rect(x, y, w, h);
}
static size_t utf8_to_utf16(const char *src, uint16_t *dst, size_t max_u16) {
    size_t out = 0;
    const unsigned char *p = (const unsigned char *)src;
    while (*p && out + 1 < max_u16) {
        uint32_t cp = 0;
        if (*p < 0x80) { cp = *p++; }
        else if ((*p & 0xE0) == 0xC0 && p[1]) { cp = ((*p & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
        else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) { cp = ((*p & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3; }
        else { cp = '?'; p++; }
        if (cp <= 0xFFFF) dst[out++] = (uint16_t)cp;
    }
    dst[out] = 0;
    return out;
}
static void utf16_to_utf8(const uint16_t *src, char *dst, size_t max_bytes) {
    size_t out = 0;
    for (size_t i = 0; src[i] != 0; i++) {
        uint32_t cp = src[i];
        if (cp < 0x80) {
            if (out + 1 >= max_bytes) break;
            dst[out++] = (char)cp;
        } else if (cp < 0x800) {
            if (out + 2 >= max_bytes) break;
            dst[out++] = (char)(0xC0 | (cp >> 6));
            dst[out++] = (char)(0x80 | (cp & 0x3F));
        } else {
            if (out + 3 >= max_bytes) break;
            dst[out++] = (char)(0xE0 | (cp >> 12));
            dst[out++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[out++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    dst[out] = '\0';
}
static void wait_input_released_before_dialog(void) {
    for (int i = 0; i < 30; i++) {
        SceCtrlData pad;
        memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if ((pad.buttons & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_TRIANGLE | SCE_CTRL_SQUARE)) == 0) {
            break;
        }
        sceKernelDelayThread(16000);
    }
    sceKernelDelayThread(30000);
}
static void drain_input_after_dialog(void) {
    sceKernelDelayThread(80000);
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    sceCtrlPeekBufferPositive(0, &pad, 1);
    s_in.buttons = pad.buttons;
    s_in.prev_buttons = pad.buttons;
    s_in.pressed = 0;
    s_in.released = 0;
    s_in.repeated = 0;
    s_in.touch_down = false;
    s_in.touch_just_pressed = false;
    s_in.touch_just_released = false;
    s_in.touch_dragged = false;
}
static void apply_dialog_buttons(void) {
    int lang = SCE_SYSTEM_PARAM_LANG_ENGLISH_US;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
    SceCommonDialogConfigParam p;
    sceCommonDialogConfigParamInit(&p);
    p.language = (SceSystemParamLang)lang;
    p.enterButtonAssign = (s_in.accept_btn == SCE_CTRL_CIRCLE)
        ? SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE : SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;
    sceCommonDialogSetConfigParam(&p);
}
bool input_ime_run(const char *title, const char *initial_text, char *out_utf8, size_t max_len) {
    if (!out_utf8 || max_len == 0) return false;
    {
        bool ok = keyboard_run(g_app.cfg.ps5ViewStyle, title, initial_text, out_utf8, max_len);
        drain_input_after_dialog();
        return ok;
    }
    uint16_t u16_title[128];
    uint16_t u16_init[512];
    uint16_t u16_res[512];
    memset(u16_res, 0, sizeof(u16_res));
    apply_dialog_buttons();
    utf8_to_utf16(title ? title : "", u16_title, 128);
    utf8_to_utf16(initial_text ? initial_text : "", u16_init, 512);
    SceImeDialogParam param;
    sceImeDialogParamInit(&param);
    param.supportedLanguages = 0;
    param.languagesForced = SCE_FALSE;
    param.type = SCE_IME_TYPE_DEFAULT;
    param.option = 0;
    param.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
    param.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
    param.enterLabel = SCE_IME_ENTER_LABEL_DEFAULT;
    param.title = u16_title;
    param.maxTextLength = (SceUInt32)(max_len > 255 ? 255 : max_len - 1);
    param.initialText = u16_init;
    param.inputTextBuffer = u16_res;
    if (sceImeDialogInit(&param) < 0) return false;
    bool accepted = false;
    while (1) {
        gfx_begin_frame();
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(12, 16, 24, 255));
        gfx_end_frame_dialog();
        SceCommonDialogStatus st = sceImeDialogGetStatus();
        if (st == SCE_COMMON_DIALOG_STATUS_FINISHED || st == SCE_COMMON_DIALOG_STATUS_NONE) {
            SceImeDialogResult res;
            memset(&res, 0, sizeof(res));
            sceImeDialogGetResult(&res);
            if (res.result == SCE_COMMON_DIALOG_RESULT_OK || res.button == SCE_IME_DIALOG_BUTTON_ENTER) {
                utf16_to_utf8(u16_res, out_utf8, max_len);
                accepted = true;
            }
            sceImeDialogTerm();
            break;
        }
    }
    drain_input_after_dialog();
    return accepted;
}
static bool run_msg_dialog(const char *msg, int btn_type) {
    apply_dialog_buttons();
    wait_input_released_before_dialog();
    SceMsgDialogParam param;
    sceMsgDialogParamInit(&param);
    param.mode = SCE_MSG_DIALOG_MODE_USER_MSG;
    SceMsgDialogUserMessageParam user_param;
    memset(&user_param, 0, sizeof(user_param));
    user_param.msg = (const SceChar8 *)(msg ? msg : "");
    user_param.buttonType = btn_type;
    param.userMsgParam = &user_param;
    if (sceMsgDialogInit(&param) < 0) return false;
    bool yes = false;
    while (1) {
        gfx_begin_frame();
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(12, 16, 24, 255));
        gfx_end_frame_dialog();
        SceCommonDialogStatus st = sceMsgDialogGetStatus();
        if (st == SCE_COMMON_DIALOG_STATUS_FINISHED || st == SCE_COMMON_DIALOG_STATUS_NONE) {
            SceMsgDialogResult res;
            memset(&res, 0, sizeof(res));
            sceMsgDialogGetResult(&res);
            yes = (res.buttonId == SCE_MSG_DIALOG_BUTTON_ID_YES || res.buttonId == SCE_MSG_DIALOG_BUTTON_ID_OK);
            sceMsgDialogTerm();
            break;
        }
    }
    drain_input_after_dialog();
    return yes;
}
bool input_msg_confirm(const char *msg) {
    return run_msg_dialog(msg, SCE_MSG_DIALOG_BUTTON_TYPE_YESNO);
}
void input_msg_alert(const char *msg) {
    run_msg_dialog(msg, SCE_MSG_DIALOG_BUTTON_TYPE_OK);
}
