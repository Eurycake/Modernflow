#include "ui/recovery.h"
#include "core/types.h"
#include "core/lang.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_sys.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static void get_timestamp(char *out, size_t max_len) {
    int y, m, d, hh, mm, ss;
    sys_get_datetime(&y, &m, &d, &hh, &mm, &ss);
    snprintf(out, max_len, "%04d_%02d_%02d_%02d%02d%02d", y, m, d, hh, mm, ss);
}

void recovery_run(void) {
    int lang_id = lang_default_from_vita_system(sys_get_language());
    lang_load(lang_id);

    size_t cfg_sz = 0;
    char *cfg = (char *)sys_read_file_all(MF_DATA_DIR "/config.dat", &cfg_sz);
    bool swap = cfg && strstr(cfg, "Swap_X_O_buttons=1") != NULL;
    free(cfg);
    vita2d_texture *btn_x = gfx_load_image(swap ? "app0:/DATA/o.png" : "app0:/DATA/x.png");
    vita2d_texture *btn_o = gfx_load_image(swap ? "app0:/DATA/x.png" : "app0:/DATA/o.png");

    int menu = 0; /* 0=main, 1=confirm_cache, 2=confirm_cfg, 3=confirm_full, 4=result */
    int sel = 0;
    char res_title[128] = "";
    char res_info[512] = "";

    unsigned int grey = gfx_rgba(58, 58, 58, 255);
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int muted = gfx_rgba(200, 200, 200, 200);

    bool running = true;
    while (running) {
        input_update(swap);

        gfx_begin_frame();
        gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 255));

        if (menu == 0) {
            gfx_draw_text(24, 18, 22, white, lang_get(LK_Recovery_Tools));
            gfx_fill_rect(0, 62, SCREEN_W, 3, white);
            gfx_draw_text_wrapped(24, 80, SCREEN_W - 48, 26, 20, muted,
                                  lang_get(LK_Recovery_Tools_Info), 3);

            const char *opts[4] = { lang_get(LK_Delete_Cache), lang_get(LK_Reset_Config), lang_get(LK_Full_Reset), lang_get(LK_Exit) };
            for (int i = 0; i < 4; i++) {
                float y = 160.0f + i * 48.0f;
                if (i == sel) gfx_fill_rect(0, y - 8, SCREEN_W, 42, grey);
                gfx_draw_text(24, y, 22, white, opts[i]);
            }

            if (btn_x) gfx_draw_image(btn_x, 700, 500);
            gfx_draw_text(730, 498, 20, white, lang_get(LK_Select));
            if (btn_o) gfx_draw_image(btn_o, 830, 500);
            gfx_draw_text(860, 498, 20, white, lang_get(LK_Close));

            if (input_repeated(SCE_CTRL_UP)) sel = (sel > 0) ? sel - 1 : 3;
            if (input_repeated(SCE_CTRL_DOWN)) sel = (sel + 1) % 4;
            if (input_cancel_pressed()) running = false;
            if (input_accept_pressed()) {
                if (sel == 0) menu = 1;
                else if (sel == 1) menu = 2;
                else if (sel == 2) menu = 3;
                else running = false;
            }
        } else if (menu == 1 || menu == 2 || menu == 3) {
            const char *hdr = (menu == 1) ? lang_get(LK_Delete_Cache) : (menu == 2 ? lang_get(LK_Reset_Config) : lang_get(LK_Full_Reset));
            const char *msg = (menu == 1)
                ? lang_get(LK_Info_Delete_Cache)
                : (menu == 2 ? lang_get(LK_Info_Config) : lang_get(LK_Info_Full_Reset));
            gfx_draw_text(24, 18, 22, white, hdr);
            gfx_fill_rect(0, 62, SCREEN_W, 3, white);
            gfx_draw_text_wrapped(24, 84, SCREEN_W - 48, 27, 20, white, msg, 10);

            if (btn_x) gfx_draw_image(btn_x, 700, 500);
            gfx_draw_text(730, 498, 20, white, lang_get(LK_Confirm));
            if (btn_o) gfx_draw_image(btn_o, 830, 500);
            gfx_draw_text(860, 498, 20, white, lang_get(LK_Cancel));

            if (input_cancel_pressed()) { menu = 0; }
            else if (input_accept_pressed()) {
                if (menu == 1) {
                    snprintf(res_title, sizeof(res_title), "%s", lang_get(LK_Delete_Cache));
                    bool ok1 = sys_delete_dir_recursive(MF_CACHE_DIR);
                    bool ok2 = sys_delete_dir_recursive(MF_DATABASES_DIR);
                    bool ok3 = sys_delete_dir_recursive(MF_TITLES_DIR);
                    sys_create_dir_recursive(MF_CACHE_DIR);
                    sys_create_dir_recursive(MF_DATABASES_DIR);
                    sys_create_dir_recursive(MF_TITLES_DIR);
                    snprintf(res_info, sizeof(res_info), "%s", (ok1 || ok2 || ok3) ? lang_get(LK_Success_Delete_Cache) : lang_get(LK_Failed_Delete_Cache));
                } else if (menu == 2) {
                    snprintf(res_title, sizeof(res_title), "%s", lang_get(LK_Reset_Config));
                    bool ok = !sys_does_file_exist(MF_DATA_DIR "/config.dat") || sys_delete_file(MF_DATA_DIR "/config.dat");
                    snprintf(res_info, sizeof(res_info), "%s", ok ? lang_get(LK_Success_Config) : lang_get(LK_Failed_Config));
                } else {
                    snprintf(res_title, sizeof(res_title), "%s", lang_get(LK_Full_Reset));
                    if (!sys_does_dir_exist(MF_DATA_DIR)) {
                        snprintf(res_info, sizeof(res_info), "%s", lang_get(LK_No_Data_Folder));
                    } else {
                        char ts[64], bak[256];
                        get_timestamp(ts, sizeof(ts));
                        snprintf(bak, sizeof(bak), "ux0:/data/ModernFlow_backup_%s", ts);
                        if (sys_rename(MF_DATA_DIR, bak)) {
                            snprintf(res_info, sizeof(res_info), "%s\n%s/", lang_get(LK_Success_Full_Reset), bak);
                        } else {
                            snprintf(res_info, sizeof(res_info), "%s", lang_get(LK_Failed_Full_Reset));
                        }
                    }
                }
                menu = 4;
            }
        } else {
            gfx_draw_text(24, 18, 22, white, res_title);
            gfx_fill_rect(0, 62, SCREEN_W, 3, white);
            gfx_draw_text_wrapped(24, 84, SCREEN_W - 48, 27, 20, white, res_info, 10);
            if (btn_o) gfx_draw_image(btn_o, 830, 500);
            gfx_draw_text(860, 498, 20, white, lang_get(LK_Close));
            if (input_accept_pressed() || input_cancel_pressed()) menu = 0;
        }

        gfx_end_frame();
    }

    gfx_free_image(btn_x);
    gfx_free_image(btn_o);
}
