#include "ui/cam_apikey.h"
#include "ui/ui_common.h"
#include "core/lang.h"
#include "scanner/steamgrid.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_net.h"
#include "platform/vita_sys.h"

#include <psp2/camera.h>
#include <vita2d.h>
#include <turbojpeg.h>
#include <ctype.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAM_W 640
#define CAM_H 480

/* Guide box in camera coordinates (640x480) */
#define ROI_X 60
#define ROI_Y 204
#define ROI_W 520
#define ROI_H 72

static void apply_cam_tuning(int ev_val, int antiflicker_mode) {
    sceCameraSetAntiFlicker(SCE_CAMERA_DEVICE_BACK, antiflicker_mode);
    sceCameraSetEV(SCE_CAMERA_DEVICE_BACK, ev_val);
    sceCameraSetSharpness(SCE_CAMERA_DEVICE_BACK, SCE_CAMERA_SHARPNESS_400);
    sceCameraSetContrast(SCE_CAMERA_DEVICE_BACK, 190);
    sceCameraSetBacklight(SCE_CAMERA_DEVICE_BACK, SCE_CAMERA_BACKLIGHT_OFF);
    sceCameraSetISO(SCE_CAMERA_DEVICE_BACK, SCE_CAMERA_ISO_100);
    sceCameraSetSaturation(SCE_CAMERA_DEVICE_BACK, SCE_CAMERA_SATURATION_0);
    sceCameraSetNoiseReduction(SCE_CAMERA_DEVICE_BACK, 1);
}

static void shutdown_camera_clean(vita2d_texture *cam_tex, uint8_t *cam_buf) {
    if (sceCameraIsActive(SCE_CAMERA_DEVICE_BACK) > 0) {
        sceCameraStop(SCE_CAMERA_DEVICE_BACK);
    }
    sceCameraClose(SCE_CAMERA_DEVICE_BACK);

    /* Flush triple-buffered SGX543 GPU frames before freeing cam_tex */
    for (int i = 0; i < 2; i++) {
        gfx_begin_frame();
        gfx_end_frame();
    }
    vita2d_wait_rendering_done();
    if (cam_tex) vita2d_free_texture(cam_tex);
    free(cam_buf);
}

static char map_ocr_hex_char(char c) {
    if (c >= '0' && c <= '9') return c;
    if (c >= 'a' && c <= 'f') return c;
    if (c >= 'A' && c <= 'F') return (char)(c - 'A' + 'a');
    if (c == 'O' || c == 'o' || c == 'Q') return '0';
    if (c == 'l' || c == 'I' || c == 'i' || c == '|') return '1';
    if (c == 'S' || c == 's') return '5';
    if (c == 'Z' || c == 'z') return '2';
    if (c == 'G') return '6';
    if (c == 'g') return '9';
    return 0;
}

static void extract_json_str_field(const char *json, const char *field_name, char *out, size_t max_len) {
    if (!out || max_len == 0) return;
    out[0] = '\0';
    if (!json || !field_name) return;
    const char *p = strstr(json, field_name);
    if (!p) return;
    p += strlen(field_name);
    while (*p && *p != '"') p++;
    if (*p != '"') return;
    p++;
    size_t j = 0;
    while (*p && *p != '"' && j + 1 < max_len) {
        if (*p == '\\' && p[1]) {
            if (p[1] == 'r' || p[1] == 'n' || p[1] == 't') {
                out[j++] = ' ';
                p += 2;
                continue;
            }
            p++;
        }
        out[j++] = *p++;
    }
    out[j] = '\0';
}

/* Extracts the first 32-character hex key from OCR.space JSON ("ParsedText":"...") */
static bool extract_hex32_from_ocr_json(const char *json, char *out32, char *out_parsed, size_t parsed_sz) {
    if (!json || !out32) return false;
    out32[0] = '\0';

    char parsed[512];
    extract_json_str_field(json, "\"ParsedText\"", parsed, sizeof(parsed));
    if (out_parsed && parsed_sz > 0) snprintf(out_parsed, parsed_sz, "%s", parsed);
    if (!parsed[0]) return false;

    char clean[512];
    int cl = 0;
    for (int i = 0; parsed[i] && cl < (int)sizeof(clean) - 1; i++) {
        char c = parsed[i];
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t' || c == ':') continue;
        clean[cl++] = c;
    }
    clean[cl] = '\0';

    /* Pass 1: strict 32-char [0-9a-fA-F] run */
    for (int i = 0; i + 32 <= cl; i++) {
        bool ok = true;
        for (int k = 0; k < 32; k++) {
            char c = clean[i + k];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
                ok = false;
                break;
            }
        }
        if (ok) {
            for (int k = 0; k < 32; k++) out32[k] = (char)tolower((unsigned char)clean[i + k]);
            out32[32] = '\0';
            return true;
        }
    }

    /* Pass 2: tolerate common OCR homoglyphs (O->0, l/I->1, S->5, etc.) */
    for (int i = 0; i + 32 <= cl; i++) {
        bool ok = true;
        char tmp[33];
        for (int k = 0; k < 32; k++) {
            char m = map_ocr_hex_char(clean[i + k]);
            if (!m) { ok = false; break; }
            tmp[k] = m;
        }
        if (ok) {
            tmp[32] = '\0';
            snprintf(out32, 33, "%s", tmp);
            return true;
        }
    }
    return false;
}

static bool run_ocr_space_on_roi(const uint8_t *abgr_frame, char *out_key32, char *out_diag, size_t diag_sz) {
    if (out_key32) out_key32[0] = '\0';
    if (out_diag && diag_sz > 0) out_diag[0] = '\0';

    uint8_t *crop = (uint8_t *)malloc(ROI_W * ROI_H * 4);
    if (!crop) return false;
    for (int y = 0; y < ROI_H; y++) {
        memcpy(crop + y * ROI_W * 4, abgr_frame + ((ROI_Y + y) * CAM_W + ROI_X) * 4, ROI_W * 4);
    }

    tjhandle tj = tjInitCompress();
    if (!tj) { free(crop); return false; }

    unsigned char *jpg_buf = NULL;
    unsigned long jpg_sz = 0;
    int rc = tjCompress2(tj, crop, ROI_W, ROI_W * 4, ROI_H, TJPF_RGBA,
                         &jpg_buf, &jpg_sz, TJSAMP_444, 92, TJFLAG_FASTDCT);
    tjDestroy(tj);
    free(crop);

    if (rc != 0 || !jpg_buf || jpg_sz == 0) {
        if (jpg_buf) tjFree(jpg_buf);
        if (out_diag && diag_sz > 0) snprintf(out_diag, diag_sz, "JPEG encode failed");
        return false;
    }

    net_clear_last_error();
    size_t resp_len = 0;
    char *resp = net_http_post_ocr_jpeg(
        "https://api.ocr.space/parse/image", "helloworld",
        jpg_buf, (size_t)jpg_sz, &resp_len);
    tjFree(jpg_buf);

    if (!resp) {
        const char *ne = net_get_last_error();
        if (out_diag && diag_sz > 0) {
            snprintf(out_diag, diag_sz, "OCR net error: %s", (ne && ne[0]) ? ne : "no response");
        }
        return false;
    }

    char parsed[256] = "";
    bool got = extract_hex32_from_ocr_json(resp, out_key32, parsed, sizeof(parsed));
    if (!got && out_diag && diag_sz > 0) {
        if (parsed[0]) {
            snprintf(out_diag, diag_sz, "OCR saw: \"%.80s\"", parsed);
        } else {
            char err_msg[128] = "";
            extract_json_str_field(resp, "\"ErrorMessage\"", err_msg, sizeof(err_msg));
            if (err_msg[0]) snprintf(out_diag, diag_sz, "OCR API: %.90s", err_msg);
            else snprintf(out_diag, diag_sz, "OCR blank — get closer & press X");
        }
    }
    free(resp);
    return got;
}

bool cam_scan_sgdb_api_key(char *out_key, size_t max_len) {
    if (!out_key || max_len < 33) return false;
    out_key[0] = '\0';

    if (!net_is_wifi_enabled()) {
        input_msg_alert(lang_get(LK_WiFi_not_connected));
        return false;
    }

    uint8_t *cam_buf = (uint8_t *)memalign(64, CAM_W * CAM_H * 4);
    if (!cam_buf) return false;
    memset(cam_buf, 0, CAM_W * CAM_H * 4);

    vita2d_texture *cam_tex = vita2d_create_empty_texture_format(
        CAM_W, CAM_H, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8);
    if (!cam_tex) {
        free(cam_buf);
        return false;
    }

    SceCameraInfo info;
    memset(&info, 0, sizeof(info));
    info.size       = sizeof(SceCameraInfo);
    info.priority   = SCE_CAMERA_PRIORITY_SHARE;
    info.format     = SCE_CAMERA_FORMAT_ABGR;
    info.resolution = SCE_CAMERA_RESOLUTION_640_480;
    info.framerate  = SCE_CAMERA_FRAMERATE_30_FPS;
    info.width      = CAM_W;
    info.height     = CAM_H;
    info.sizeIBase  = CAM_W * CAM_H * 4;
    info.pIBase     = cam_buf;

    int rc = sceCameraOpen(SCE_CAMERA_DEVICE_BACK, &info);
    if (rc < 0) {
        info.priority = SCE_CAMERA_PRIORITY_EXCLUSIVE;
        rc = sceCameraOpen(SCE_CAMERA_DEVICE_BACK, &info);
    }
    if (rc < 0) {
        vita2d_wait_rendering_done();
        vita2d_free_texture(cam_tex);
        free(cam_buf);
        input_msg_alert(lang_get(LK_Camera_open_failed));
        return false;
    }

    static const int ev_steps[6] = {
        SCE_CAMERA_EV_NEGATIVE_20, SCE_CAMERA_EV_NEGATIVE_15, SCE_CAMERA_EV_NEGATIVE_10,
        SCE_CAMERA_EV_NEGATIVE_5,  SCE_CAMERA_EV_POSITIVE_0,  SCE_CAMERA_EV_POSITIVE_5
    };
    int ev_idx = 2; /* -1.0 default */
    int af_idx = 0; /* 0=60Hz, 1=50Hz, 2=Auto */
    static const int af_modes[3] = {
        SCE_CAMERA_ANTIFLICKER_60HZ, SCE_CAMERA_ANTIFLICKER_50HZ, SCE_CAMERA_ANTIFLICKER_AUTO
    };
    static const char *af_names[3] = { "60Hz", "50Hz", "Auto" };

    rc = sceCameraStart(SCE_CAMERA_DEVICE_BACK);
    if (rc < 0) {
        sceCameraClose(SCE_CAMERA_DEVICE_BACK);
        vita2d_wait_rendering_done();
        vita2d_free_texture(cam_tex);
        free(cam_buf);
        input_msg_alert(lang_get(LK_Camera_start_failed));
        return false;
    }
    apply_cam_tuning(ev_steps[ev_idx], af_modes[af_idx]);

    char status_msg[192];
    snprintf(status_msg, sizeof(status_msg), "%s", lang_get(LK_Camera_line_up));
    bool saved = false;

    /* Do not test g_app.running here: the first-setup screen runs before that
       flag is set, so the viewfinder never opened. */
    while (1) {
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) {
            audio_play_click();
            break;
        }
        if (input_pressed(SCE_CTRL_SQUARE)) {
            af_idx = (af_idx + 1) % 3;
            apply_cam_tuning(ev_steps[ev_idx], af_modes[af_idx]);
            audio_play_click();
        }
        if (input_pressed(SCE_CTRL_UP) && ev_idx + 1 < 6) {
            ev_idx++;
            apply_cam_tuning(ev_steps[ev_idx], af_modes[af_idx]);
            audio_play_click();
        }
        if (input_pressed(SCE_CTRL_DOWN) && ev_idx > 0) {
            ev_idx--;
            apply_cam_tuning(ev_steps[ev_idx], af_modes[af_idx]);
            audio_play_click();
        }

        SceCameraRead rd;
        memset(&rd, 0, sizeof(rd));
        rd.size      = sizeof(SceCameraRead);
        rd.mode      = 1;
        rd.sizeIBase = CAM_W * CAM_H * 4;
        rd.pIBase    = cam_buf;
        if (sceCameraRead(SCE_CAMERA_DEVICE_BACK, &rd) >= 0) {
            void *dst = vita2d_texture_get_datap(cam_tex);
            unsigned int stride = vita2d_texture_get_stride(cam_tex);
            if (dst) {
                if (stride == CAM_W * 4) {
                    memcpy(dst, cam_buf, CAM_W * CAM_H * 4);
                } else {
                    for (int y = 0; y < CAM_H; y++) {
                        memcpy((uint8_t *)dst + y * stride, cam_buf + y * CAM_W * 4, CAM_W * 4);
                    }
                }
            }
        }

        /* Draw live viewfinder */
        gfx_begin_frame();
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 255));
        gfx_draw_image_scaled(cam_tex, 0.0f, -88.0f, 960.0f, 720.0f, 0xFFFFFFFFU);

        float gx = ROI_X * 1.5f;
        float gy = ROI_Y * 1.5f - 88.0f;
        float gw = ROI_W * 1.5f;
        float gh = ROI_H * 1.5f;
        unsigned int scrim = gfx_rgba(0, 0, 0, 145);
        gfx_fill_rect(0, 0, SCREEN_W, gy, scrim);
        gfx_fill_rect(0, gy + gh, SCREEN_W, SCREEN_H - (gy + gh), scrim);
        gfx_fill_rect(0, gy, gx, gh, scrim);
        gfx_fill_rect(gx + gw, gy, SCREEN_W - (gx + gw), gh, scrim);

        gfx_draw_rect_outline(gx, gy, gw, gh, 2.5f, gfx_rgba(74, 178, 255, 240));

        gfx_draw_text_center(SCREEN_W * 0.5f, 34.0f, 22, gfx_rgba(255, 255, 255, 255),
                             lang_get(LK_Scan_SGDB_key_title));
        gfx_draw_text_clipped(40.0f, 68.0f, 880.0f, 16, gfx_rgba(210, 224, 244, 255), status_msg);

        char tune[128];
        snprintf(tune, sizeof(tune), "EV: %.1f   |   Anti-Flicker: %s",
                 (float)ev_steps[ev_idx] / 10.0f, af_names[af_idx]);
        gfx_draw_text_center(SCREEN_W * 0.5f, 370.0f, 16, gfx_rgba(200, 212, 230, 255), tune);

        gfx_draw_text_center(SCREEN_W * 0.5f, 498.0f, 15, gfx_rgba(220, 226, 236, 255),
                             lang_get(LK_Camera_help_line));
        gfx_end_frame();

        if (input_accept_pressed()) {
            audio_play_ps_click();

            gfx_begin_frame();
            gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 255));
            gfx_draw_image_scaled(cam_tex, 0.0f, -88.0f, 960.0f, 720.0f, 0xFFFFFFFFU);
            gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 165));
            gfx_draw_text_center(SCREEN_W * 0.5f, 250.0f, 22, gfx_rgba(255, 255, 255, 255),
                                 lang_get(LK_Reading_key_ocr));
            gfx_end_frame();

            char ocr_key[64] = "";
            char ocr_diag[192] = "";
            if (run_ocr_space_on_roi(cam_buf, ocr_key, ocr_diag, sizeof(ocr_diag))) {
                if (sgdb_test_api_key(ocr_key)) {
                    sgdb_set_api_key(ocr_key);
                    snprintf(out_key, max_len, "%s", ocr_key);
                    saved = true;
                    break;
                }
                shutdown_camera_clean(cam_tex, cam_buf);
                char edit_buf[128];
                snprintf(edit_buf, sizeof(edit_buf), "%s", ocr_key);
                if (input_ime_run("Verify / Edit Scanned API Key", edit_buf, edit_buf, sizeof(edit_buf)) && edit_buf[0]) {
                    sgdb_set_api_key(edit_buf);
                    snprintf(out_key, max_len, "%s", edit_buf);
                    return true;
                }
                return false;
            } else if (ocr_diag[0]) {
                snprintf(status_msg, sizeof(status_msg), "%s", ocr_diag);
            }
        }
    }

    shutdown_camera_clean(cam_tex, cam_buf);
    if (saved) {
        input_msg_alert(lang_get(LK_API_key_saved));
    }
    return saved;
}
