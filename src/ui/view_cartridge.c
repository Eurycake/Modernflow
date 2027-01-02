#include "ui/view_nswish.h"
#include "ui/view_psish.h"
#include "ui/cart_3d.h"
#include "ui/ui_common.h"
#include "ui/ui_grid.h"
#include "ui/menus_skin.h"
#include "core/config.h"
#include "core/systems.h"
#include "core/cache.h"
#include "core/plugins.h"
#include "core/lang.h"
#include "scanner/launcher.h"
#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"
#include "platform/vita_input.h"
#include "platform/vita_net.h"
#include "platform/vita_audio.h"
#include "platform/async_tex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
typedef struct {
    const char *key;
    const char *file;
    float w, h;
    bool is_disc;
    float lx, ly, lw, lh;
    float dx, dy, dr;
    float bleed, tol, clip_r;
} CartArtDef;
static const CartArtDef s_cart_defs[11] = {
    { "vita",    "c_vita.png",    165, 220, false, 19, 53, 129, 133,   0, 0, 0, 0, 0, 0 },
    { "psp_umd", "c_psp_umd.png", 216, 220, true,   0,  0,   0,   0,   108.5f, 106.5f, 82.5f, 3.0f, 12.0f, 83.5f },
    { "ps1",     "c_ps1.png",     239, 241, true,   0,  0,   0,   0,   118.9f, 120.4f, 112.5f, 0.75f, 5.0f, 109.5f },
    { "nes",     "c_nes.png",     230, 238, false, 95,  4, 101, 160,   0, 0, 0, 0, 0, 0 },
    { "snes",    "c_snes.png",    269, 185, false, 55,  5, 159,  83,   0, 0, 0, 0, 0, 0 },
    { "n64",     "c_n64.png",     234, 189, false, 62, 23, 113, 149,   0, 0, 0, 0, 0, 0 },
    { "gb",      "c_gb.png",      213, 235, false, 32, 75, 148, 123,   0, 0, 0, 0, 0, 0 },
    { "gbc",     "c_gbc.png",     219, 237, false, 34, 63, 151, 138,   0, 0, 0, 0, 0, 0 },
    { "gba",     "c_gba.png",     248, 153, false, 43, 43, 162,  92,   0, 0, 0, 0, 0, 0 },
    { "ds",      "c_ds.png",      190, 200, false, 24, 49, 142, 123,   0, 0, 0, 0, 0, 0 },
    { "3ds",     "c_3ds.png",     217, 207, false, 22, 54, 159, 127,   0, 0, 0, 0, 0, 0 },
};
static vita2d_texture *s_cart_imgs[11];
static bool s_cart_tried[11];
static float s_cart_prev_scroll = 0.0f;
static float s_cart_tilt_vel = 0.0f;
static float s_cart_insp_x = 0.0f;
static float s_cart_insp_y = 0.0f;
static float s_cart_insp_vx = 0.0f;
static float s_cart_insp_vy = 0.0f;
static int s_cart_focus_sel = -999;
static int s_cart_focus_cat = -999;
static uint64_t s_cart_focus_t0 = 0;
static float s_cart_idle_rx = 0.0f;
static float s_cart_idle_ry = 0.0f;
static float s_cart_idle_rz = 0.0f;
static float s_cart_idle_dir = 1.0f;
static uint32_t s_wobble_rng = 0x13572468u;
static float s_wobble_px = 1.0f, s_wobble_py = 1.0f, s_wobble_dx = 0.0f, s_wobble_dy = 1.0f;
static float s_wobble_prev_tgt = -999.0f;
static char s_ct_pt_name[256] = "";
static bool s_ct_pt_ok = false;
static char s_ct_pt_str[48] = "";
static UiHitRect s_rec_lbl_hit = {0};
static int s_nsw_hold_dir = 0;
static uint64_t s_nsw_hold_t0 = 0;
static uint64_t s_nsw_hold_next = 0;
static bool s_cart_insert_active = false;
static bool s_cart_insert_sfx_played = false;
static float s_cart_insert_t = 0.0f;
static GameEntry s_cart_insert_game;
static void cart_trigger_launch(const GameEntry *g) {
    if (!g) return;
    audio_play_ps_click();
    s_cart_insert_game = *g;
    s_cart_insert_active = true;
    s_cart_insert_sfx_played = false;
    s_cart_insert_t = 0.0f;
}
void view_cartridge_reset(void) {
    int total = g_app.active_view_list.count;
    int p = (total > 0) ? (g_app.selected_index + 1) : 1;
    g_ui.scroll = (float)p;
    g_ui.target = (float)p;
    g_ui.prev_p = p;
    g_ui.scroll_cat = g_app.current_category;
    g_ui.scroll_total = total;
    g_ui.nsw_focus = 0;
    g_ui.nsw_hoff = 0.0f;
    g_ui.nsw_ha = 0.0f;
    g_ui.nsw_rsel = 1;
    g_ui.nsw_carousel_item = p;
    g_ui.nsw_carousel_cat = g_app.current_category;
    g_ui.nsw_carousel_total = total;
    g_ui.cart_scroll_vel = 0.0f;
    g_ui.cart_tilt = 0.0f;
    s_cart_prev_scroll = (float)p;
    s_cart_tilt_vel = 0.0f;
    s_cart_insp_x = 0.0f;
    s_cart_insp_y = 0.0f;
    s_cart_insp_vx = 0.0f;
    s_cart_insp_vy = 0.0f;
    s_cart_focus_sel = -999;
    s_cart_focus_cat = -999;
    s_cart_focus_t0 = sys_get_time_ms();
    s_cart_idle_rx = 0.0f;
    s_cart_idle_ry = 0.0f;
    s_cart_idle_rz = 0.0f;
    s_cart_idle_dir = 1.0f;
    s_cart_insert_active = false;
    s_cart_insert_t = 0.0f;
    s_ct_pt_name[0] = '\0';
    s_ct_pt_ok = false;
    s_ct_pt_str[0] = '\0';
    g_ui.nsw_veil_t = (g_app.cfg.ps5ViewStyle == VIEW_NSWISH) ? 1.0f : 0.0f;
    ui_fling_reset();
}
static bool hit_rect(const UiHitRect *r, float px, float py) {
    return (r->x1 > r->x0 && px >= r->x0 && px <= r->x1 && py >= r->y0 && py <= r->y1);
}
static int cart_art_index_for_type(int app_type) {
    switch (app_type) {
        case 2:  return 1;
        case 3:  return 2;
        case 5:  return 5;
        case 6:  return 4;
        case 7:  return 3;
        case 8:  return 8;
        case 9:  return 7;
        case 10: return 6;
        case 43: return 9;
        case 47: return 10;
        default: return 0;
    }
}
static vita2d_texture *get_cart_overlay_tex(int art_idx) {
    if (art_idx < 0 || art_idx >= 11) return NULL;
    if (!s_cart_tried[art_idx]) {
        s_cart_tried[art_idx] = true;
        char p[128];
        snprintf(p, sizeof(p), "app0:/DATA/cart/%s", s_cart_defs[art_idx].file);
        s_cart_imgs[art_idx] = gfx_load_image(p);
    }
    return s_cart_imgs[art_idx];
}
typedef struct { float vx, vy, size; } MosaicCell;
static void build_mosaic_visit(float x0, float y0, float size, float clipR2, float minCell,
                               MosaicCell *out, int *cnt, int max_cnt) {
    if (*cnt >= max_cnt) return;
    float x1 = x0 + size, y1 = y0 + size;
    float nx = (x0 > 0.0f) ? x0 : ((x1 < 0.0f) ? x1 : 0.0f);
    float ny = (y0 > 0.0f) ? y0 : ((y1 < 0.0f) ? y1 : 0.0f);
    if (nx * nx + ny * ny >= clipR2) return;
    float fx = fmaxf(fabsf(x0), fabsf(x1));
    float fy = fmaxf(fabsf(y0), fabsf(y1));
    float mx = x0 + size * 0.5f;
    float my = y0 + size * 0.5f;
    if (fx * fx + fy * fy <= clipR2 || (size <= minCell && mx * mx + my * my <= clipR2)) {
        out[(*cnt)++] = (MosaicCell){mx, my, size};
    } else if (size > minCell) {
        float h = size * 0.5f;
        build_mosaic_visit(x0,     y0,     h, clipR2, minCell, out, cnt, max_cnt);
        build_mosaic_visit(x0 + h, y0,     h, clipR2, minCell, out, cnt, max_cnt);
        build_mosaic_visit(x0,     y0 + h, h, clipR2, minCell, out, cnt, max_cnt);
        build_mosaic_visit(x0 + h, y0 + h, h, clipR2, minCell, out, cnt, max_cnt);
    }
}
static void cart_draw_disc_mosaic(const vita2d_texture *cover, float s, float clipR,
                                  float fx, float fy, float csx, float csy, float side,
                                  float scale, float angle) {
    float minCell = fmaxf(3.0f, floorf(4.0f * s + 0.5f));
    float root = minCell;
    while (root < clipR * 2.0f) root *= 2.0f;
    MosaicCell cells[512];
    int ncells = 0;
    build_mosaic_visit(-root * 0.5f, -root * 0.5f, root, clipR * clipR, minCell, cells, &ncells, 512);
    float ca = cosf(angle), sa = sinf(angle);
    float ext = fabsf(ca) + fabsf(sa);
    float tcx = csx + side * 0.5f, tcy = csy + side * 0.5f;
    float tx1 = csx + side, ty1 = csy + side;
    for (int i = 0; i < ncells; i++) {
        float vx = cells[i].vx, vy = cells[i].vy, size = cells[i].size;
        float scx = tcx + (vx * ca + vy * sa) * scale;
        float scy = tcy + (-vx * sa + vy * ca) * scale;
        float half = ceilf((size * ext + 1.0f) * scale) * 0.5f;
        float sx0 = floorf(scx - half + 0.5f);
        float sy0 = floorf(scy - half + 0.5f);
        float sx1 = sx0 + ceilf(half * 2.0f);
        float sy1 = sy0 + ceilf(half * 2.0f);
        if (sx0 < csx) sx0 = csx;
        if (sy0 < csy) sy0 = csy;
        if (sx1 > tx1) sx1 = tx1;
        if (sy1 > ty1) sy1 = ty1;
        float sw = sx1 - sx0, sh = sy1 - sy0;
        if (sw > 0.0f && sh > 0.0f) {
            float ddx = (sx0 + sw * 0.5f - scx) / scale;
            float ddy = (sy0 + sh * 0.5f - scy) / scale;
            float px = fx + vx + ddx * ca - ddy * sa;
            float py = fy + vy + ddx * sa + ddy * ca;
            vita2d_draw_texture_part_tint_scale_rotate(cover, px, py, sx0, sy0, sw, sh,
                                                       1.0f / scale, 1.0f / scale, angle, 0xFFFFFFFF);
        }
    }
}
static void cart_draw_disc_cover(const vita2d_texture *cover, const CartArtDef *art,
                                 float dx, float dy, float s, float angle, float pvx, float pvy) {
    int iw = (int)vita2d_texture_get_width(cover);
    int ih = (int)vita2d_texture_get_height(cover);
    if (iw <= 0 || ih <= 0) return;
    float radius = (art->dr + 2.0f) * s;
    if (radius < 1.0f) return;
    float side = (float)(iw < ih ? iw : ih);
    float csx = floorf(((float)iw - side) * 0.5f);
    float csy = floorf(((float)ih - side) * 0.5f);
    float scale = side / (2.0f * radius);
    float centerX = dx + art->dx * s;
    float centerY = dy + art->dy * s;
    float clipR = art->clip_r * s;
    if (fabsf(angle) > 0.001f) {
        float ca = cosf(angle), sa = sinf(angle);
        float ox = centerX - pvx, oy = centerY - pvy;
        cart_draw_disc_mosaic(cover, s, clipR, pvx + ox * ca - oy * sa, pvy + ox * sa + oy * ca,
                              csx, csy, side, scale, angle);
        return;
    }
    float left = centerX - radius, top = centerY - radius;
    float cx0 = art->dx * s, cy0 = art->dy * s;
    float clipR2 = clipR * clipR;
    int tl = (int)fmaxf(1.0f, floorf(art->tol * s));
    int y0 = (int)floorf(cy0 - clipR);
    int y1 = (int)ceilf(cy0 + clipR);
    int run_a = 0, run_b = 0, run_y = 0, run_a0 = 0, run_b0 = 0;
    bool has_run = false;
    for (int y = y0; y <= y1; y++) {
        bool valid = false;
        int a = 0, b = 0;
        if (y < y1) {
            float dyc = (float)y + 0.5f - cy0;
            float rem = clipR2 - dyc * dyc;
            if (rem > 0.0f) {
                float half = sqrtf(rem);
                a = (int)floorf(cx0 - half + 0.5f);
                b = (int)floorf(cx0 + half + 0.5f);
                if (b > a) valid = true;
            }
        }
        if (valid && has_run && abs(run_a0 - a) <= tl && abs(run_b0 - b) <= tl) {
            if (a < run_a) run_a = a;
            if (b > run_b) run_b = b;
        } else {
            if (has_run) {
                float fa = (float)run_a + dx, fb = (float)run_b + dx;
                float fya = (float)run_y + dy, fyb = (float)y + dy;
                float sx0 = fmaxf(0.0f, csx + floorf((fa - left) * scale + 0.5f));
                float sx1 = fminf((float)iw, csx + floorf((fb - left) * scale + 0.5f));
                float sy0 = fmaxf(0.0f, csy + floorf((fya - top) * scale + 0.5f));
                float sy1 = fminf((float)ih, csy + floorf((fyb - top) * scale + 0.5f));
                float sw = sx1 - sx0, sh = sy1 - sy0;
                if (sw > 0.0f && sh > 0.0f) {
                    vita2d_draw_texture_tint_part_scale(cover, fa, fya, sx0, sy0, sw, sh,
                                                        (fb - fa) / sw, (fyb - fya) / sh, 0xFFFFFFFF);
                }
            }
            if (valid) {
                run_a = run_a0 = a;
                run_b = run_b0 = b;
                run_y = y;
                has_run = true;
            } else {
                has_run = false;
            }
        }
    }
}
static void cart_draw_label_swivel(const vita2d_texture *cover, float x, float y, float w, float h,
                                   float angle, float pvx, float pvy) {
    int iw = (int)vita2d_texture_get_width(cover);
    int ih = (int)vita2d_texture_get_height(cover);
    if (iw <= 0 || ih <= 0 || w <= 0.0f || h <= 0.0f) return;
    float ratio = w / h;
    float sw = (float)iw, sh = (float)ih;
    if ((float)iw / (float)ih > ratio) sw = fmaxf(1.0f, floorf((float)ih * ratio + 0.5f));
    else sh = fmaxf(1.0f, floorf((float)iw / ratio + 0.5f));
    float sx = floorf(((float)iw - sw) * 0.5f);
    float sy = floorf(((float)ih - sh) * 0.5f);
    float scale = w / sw;
    float ca = cosf(angle), sa = sinf(angle);
    float ox = x + w * 0.5f - pvx, oy = y + h * 0.5f - pvy;
    vita2d_draw_texture_part_tint_scale_rotate(cover, pvx + ox * ca - oy * sa, pvy + ox * sa + oy * ca,
                                               sx, sy, sw, sh, scale, scale, angle, 0xFFFFFFFF);
}
static void cart_draw_tile(int art_idx, const vita2d_texture *cover, float x, float y, float w,
                           float t, float *obx, float *oby, float *obw, float *obh) {
    const CartArtDef *art = &s_cart_defs[art_idx];
    vita2d_texture *img = get_cart_overlay_tex(art_idx);
    float s = fminf(w / art->w, (w * 0.98f) / art->h);
    float dw = floorf(art->w * s + 0.5f);
    float dh = floorf(art->h * s + 0.5f);
    float cx = x + floorf((w - dw) * 0.5f);
    float cy = y + floorf((w - dh) * 0.5f);
    float swivel = (t > 0.90f && fabsf(g_ui.cart_tilt) > 0.01f) ? g_ui.cart_tilt : 0.0f;
    float pivx = cx + dw * 0.5f, pivy = cy + dh * 0.5f;
    if (art->is_disc) {
        float r = art->dr * s;
        float bx = floorf(cx + art->dx * s - r + 0.5f);
        float by = floorf(cy + art->dy * s - r + 0.5f);
        float bw = floorf(2.0f * r + 0.5f);
        if (cover) cart_draw_disc_cover(cover, art, cx, cy, s, swivel, pivx, pivy);
        else ui_ps5_round_rect(bx, by, bx + bw, by + bw, (int)(bw * 0.5f), gfx_rgba(225, 228, 235, 255));
        *obx = bx; *oby = by; *obw = bw; *obh = bw;
    } else {
        float bx = cx + floorf(art->lx * s + 0.5f);
        float by = cy + floorf(art->ly * s + 0.5f);
        float bw = floorf(art->lw * s + 0.5f);
        float bh = floorf(art->lh * s + 0.5f);
        if (cover) {
            if (fabsf(swivel) > 0.001f) cart_draw_label_swivel(cover, bx - 1, by - 1, bw + 2, bh + 2, swivel, pivx, pivy);
            else ui_draw_cover_with_shape(cover, bx - 1, by - 1, bw + 2, bh + 2, 1, 0xFFFFFFFF);
        } else {
            gfx_fill_rect(bx, by, bw, bh, gfx_rgba(225, 228, 235, 255));
        }
        *obx = bx; *oby = by; *obw = bw; *obh = bh;
    }
    if (img) {
        if (fabsf(swivel) > 0.001f) {
            vita2d_draw_texture_part_tint_scale_rotate(img, pivx, pivy, 0, 0, art->w, art->h,
                                                       dw / art->w, dh / art->h, swivel, 0xFFFFFFFF);
        } else {
            gfx_draw_image_scaled(img, cx, cy, dw, dh, 0xFFFFFFFF);
        }
    }
}
static int get_circle_items(int *out_cats, int max_cats, int *out_cur) {
    int n = 0;
    out_cats[n++] = -3;
    int cur = 0;
    for (int c = 0; c <= 49 && n < max_cats - 1; c++) {
        if (c == 49 || !config_is_category_visible(c)) continue;
        GameList *raw = cache_get_raw_category_list(c);
        if (c != 0 && (!raw || raw->count == 0)) continue;
        if (c == g_app.current_category) cur = n;
        out_cats[n++] = c;
    }
    if (g_app.collection_count > 0 && n < max_cats - 1) {
        if (g_app.current_category >= 51) cur = n;
        out_cats[n++] = 51;
    }
    out_cats[n++] = -1;
    *out_cur = cur;
    return n;
}
static NswCatIconId nsw_cat_icon_id(int cat) {
    if (cat == 0) return NSW_CAT_RING;
    if (cat == 2) return NSW_CAT_CUBE;
    if (cat == 48) return NSW_CAT_CROWN;
    if (cat == 49) return NSW_CAT_DIAMOND;
    if (cat >= 51) return NSW_CAT_CYLINDER;
    if (cat == -1) return NSW_CAT_SETTINGS;
    int idx = ((cat > 0 ? cat : 1) - 1) % 6;
    return (NswCatIconId)(NSW_CAT_DICE1 + idx);
}
static void draw_nsw_top_bar(void) {
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    const char *uname = g_app.cfg.username[0] ? g_app.cfg.username : "Player";
    if (g_ui_assets.user_avatar) {
        gfx_draw_image(g_ui_assets.user_avatar, 34, 30);
        gfx_draw_text_clipped(34 + 36 + 8, 42, 190, 14, white, uname);
    } else if (g_ui_assets.user) {
        gfx_draw_image(g_ui_assets.user, 40, 37);
        gfx_draw_text_clipped(40 + 22 + 6, 42, 190, 14, white, uname);
    }
    float nh_left = 916.0f, nh_gap = 0.0f;
    if (sys_get_model() != 2) {
        int life = sys_get_battery_percent();
        float nh_bx = 916.0f - 28.0f;
        if (sys_is_battery_charging() && g_ui_assets.bat_ch) {
            gfx_draw_image(g_ui_assets.bat_ch, nh_bx, 39);
        } else if (g_ui_assets.bat) {
            gfx_draw_image(g_ui_assets.bat, nh_bx, 39);
            gfx_fill_rect(nh_bx + 3, 43, (float)life / 5.2f, 8.0f, white);
        }
        char ptxt[12];
        snprintf(ptxt, sizeof(ptxt), "%d%%", life);
        int pw = gfx_text_width(ptxt, 14) + 1;
        float nh_px = nh_bx - 6.0f - (float)pw;
        gfx_draw_text(nh_px, 39, 14, white, ptxt);
        gfx_draw_text(nh_px + 1, 39, 14, white, ptxt);
        nh_left = nh_px;
        nh_gap = 14.0f;
    }
    if (net_is_wifi_enabled() && g_ui_assets.wifi) {
        float nh_wx = nh_left - nh_gap - 22.0f;
        gfx_draw_image(g_ui_assets.wifi, nh_wx, 36);
        nh_left = nh_wx;
        nh_gap = 14.0f;
    }
    int y, m, d, hh, mm, ss;
    sys_get_datetime(&y, &m, &d, &hh, &mm, &ss);
    char tstr[16];
    if (g_app.cfg.setTime == 0) {
        snprintf(tstr, sizeof(tstr), "%02d:%02d", hh, mm);
    } else {
        const char *ap = (hh >= 12) ? "PM" : "AM";
        int h12 = hh % 12;
        if (h12 == 0) h12 = 12;
        snprintf(tstr, sizeof(tstr), "%d:%02d %s", h12, mm, ap);
    }
    int tw = gfx_text_width(tstr, 14) + 1;
    float nh_tx = nh_left - nh_gap - (float)tw;
    gfx_draw_text(nh_tx, 39, 14, white, tstr);
    gfx_draw_text(nh_tx + 1, 39, 14, white, tstr);
}
static void draw_nsw_slash(float x, float y, float w, float h) {
    unsigned int col = gfx_rgba(255, 255, 255, 168);
    float span = w - 2.0f;
    int last = (int)h - 1;
    for (int i = 0; i <= last; i++) {
        float t = (float)i / (float)last;
        gfx_fill_rect(x + floorf(t * span + 0.5f), y + (float)(last - i), 2.0f, 1.0f, col);
    }
}
static void draw_nsw_veil(void) {
    if (g_app.cfg.ps5ViewStyle != VIEW_NSWISH || g_ui.nsw_veil_t <= 0.0f) return;
    g_ui.nsw_veil_t -= 0.021f;
    if (g_ui.nsw_veil_t <= 0.0f) { g_ui.nsw_veil_t = 0.0f; return; }
    float t = 1.0f - g_ui.nsw_veil_t;
    float e = t * t * (3.0f - 2.0f * t);
    float px = 90.0f + (142.5f - 90.0f) * e;
    float py = 90.0f + (48.0f - 90.0f) * e;
    float sc = 0.45f * powf(16.0f / 0.45f, e);
    unsigned int red = gfx_rgba(230, 0, 18, 255);
    float x0 = 480.0f - px * sc, y0 = 272.0f - py * sc;
    float side = 180.0f * sc;
    float x1 = x0 + side, y1 = y0 + side;
    if (y0 > 0) gfx_fill_rect(0, 0, SCREEN_W, fminf(SCREEN_H, floorf(y0) + 2), red);
    if (y1 < SCREEN_H) gfx_fill_rect(0, fmaxf(0.0f, ceilf(y1) - 2), SCREEN_W, SCREEN_H - fmaxf(0.0f, ceilf(y1) - 2), red);
    float ya = fmaxf(0.0f, floorf(y0)), yb = fminf(SCREEN_H, ceilf(y1));
    if (yb > ya) {
        if (x0 > 0) gfx_fill_rect(0, ya, fminf(SCREEN_W, floorf(x0) + 2), yb - ya, red);
        if (x1 < SCREEN_W) gfx_fill_rect(fmaxf(0.0f, ceilf(x1) - 2), ya, SCREEN_W - fmaxf(0.0f, ceilf(x1) - 2), yb - ya, red);
    }
    if (g_ui_assets.nsw_logo) {
        float k = side / (float)vita2d_texture_get_width(g_ui_assets.nsw_logo);
        vita2d_draw_texture_scale(g_ui_assets.nsw_logo, x0, y0, k, k);
    }
}
static void launch_or_details_rec(int rsel, bool details) {
    if (rsel < 1 || rsel > g_app.recently_played.count) return;
    const GameEntry *rec = &g_app.recently_played.items[rsel - 1];
    if (details) {
        if (ui_open_game_details(rec)) {
            audio_play_click();
        }
        return;
    }
    const GameEntry *master = rec;
    for (int t = 0; t < 48; t++) {
        for (int i = 0; i < g_app.by_apptype[t].count; i++) {
            const GameEntry *e = &g_app.by_apptype[t].items[i];
            if ((rec->game_path[0] && strcmp(e->game_path, rec->game_path) == 0) ||
                (!rec->game_path[0] && strcmp(e->name, rec->name) == 0)) {
                master = e;
                break;
            }
        }
    }
    audio_play_ps_click();
    launcher_launch_game(master);
}
static UiHitRect s_ct_tabs[8], s_ct_prev, s_ct_next;
static int s_ct_ntabs;
static void ct_pill(float x, float y, float w, float h, unsigned int fill, unsigned int line) {
    gfx_draw_rounded_rect(x, y, w, h, h * 0.5f, fill);
    gfx_draw_rounded_rect_outline(x, y, w, h, h * 0.5f, 1.0f, line);
}
static int s_ct_menu_sel = 0;
static float s_ct_menu_hl_y = 72.0f;
static const char *ct_menu_lbl(int idx) {
    switch (idx) {
        case 0: return lang_get(LK_Home);
        case 1: return lang_get(LK_Library);
        case 2: return lang_get(LK_Store);
        case 3: return lang_get(LK_Files);
        case 4: return lang_get(LK_Media);
        case 5: return lang_get(LK_Search);
        case 6: return lang_get(LK_Settings);
        case 7: return lang_get(LK_PS_Vita);
        case 8: return lang_get(LK_Exit);
        default: return "";
    }
}
static void ct_menu_activate(int idx) {
    audio_play_ps_click();
    if (idx != 2 && idx != 3 && idx != 4) g_ui.store_open = false;
    switch (idx) {
        case 0: g_app.current_category = 0; g_app.selected_index = 0; break;
        case 1: ui_grid_toggle_layout(false); break;
        case 2:
            ui_launch_default_app_at("store", 20.0f, 164.0f, 300.0f, 204.0f, true);
            if (!mskin_dd_is_open()) g_ui.store_open = false;
            break;
        case 3:
            ui_launch_default_app_at("files", 20.0f, 210.0f, 300.0f, 250.0f, true);
            if (!mskin_dd_is_open()) g_ui.store_open = false;
            break;
        case 4:
            ui_launch_default_app_at("media", 20.0f, 256.0f, 300.0f, 296.0f, true);
            if (!mskin_dd_is_open()) g_ui.store_open = false;
            break;
        case 5: ui_open_search(); break;
        case 6: g_app.show_menu = 2; break;
        case 7: launcher_launch_default_app("NPXS10015"); break;
        case 8: g_app.running = false; break;
        default: break;
    }
}
static void draw_cart_floor(void) {
    CartThemePalette p;
    ui_cart_palette(&p);
    gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, p.bg);
    float pat_op = (float)g_app.cfg.cartPatOpacity / 100.0f;
    if (pat_op > 0.001f) {
        int pat = g_app.cfg.cartPattern;
        if (pat == 0) {
            uint8_t a = (uint8_t)fminf(255.0f, 255.0f * pat_op);
            unsigned int gc = gfx_rgba(p.pat_r, p.pat_g, p.pat_b, a);
            for (float x = 10.0f; x < SCREEN_W; x += 20.0f) gfx_draw_line(x, 0, x, SCREEN_H, gc);
            for (float y = 12.0f; y < SCREEN_H; y += 20.0f) gfx_draw_line(0, y, SCREEN_W, y, gc);
        } else if (pat == 1) {
            uint8_t a = (uint8_t)fminf(255.0f, 255.0f * pat_op * 2.2f);
            unsigned int dc = gfx_rgba(p.pat_r, p.pat_g, p.pat_b, a);
            for (float y = 9.0f; y < SCREEN_H; y += 18.0f) {
                for (float x = 9.0f; x < SCREEN_W; x += 18.0f) {
                    gfx_fill_rect(x, y, 2.0f, 2.0f, dc);
                }
            }
        } else if (pat == 2) {
            uint8_t a = (uint8_t)fminf(255.0f, 255.0f * pat_op * 2.2f);
            unsigned int pc = gfx_rgba(p.pat_r, p.pat_g, p.pat_b, a);
            for (float y = 12.0f; y < SCREEN_H; y += 24.0f) {
                for (float x = 12.0f; x < SCREEN_W; x += 24.0f) {
                    gfx_fill_rect(x - 3.0f, y, 7.0f, 1.0f, pc);
                    gfx_fill_rect(x, y - 3.0f, 1.0f, 7.0f, pc);
                }
            }
        } else if (pat == 3) {
            uint8_t a = (uint8_t)fminf(255.0f, 255.0f * pat_op);
            unsigned int hc = gfx_rgba(p.pat_r, p.pat_g, p.pat_b, a);
            for (float d = -SCREEN_H; d < SCREEN_W; d += 12.0f) {
                gfx_draw_line(d, SCREEN_H, d + SCREEN_H, 0.0f, hc);
            }
        }
    }
    float vig = (float)g_app.cfg.cartVignette / 100.0f;
    if (vig > 0.005f) {
        const int GX = 16, GY = 10;
        static vita2d_color_vertex s_vig_cache[16 * 10 * 6];
        static int s_vig_cached_pct = -1;
        if (s_vig_cached_pct != g_app.cfg.cartVignette) {
            int n = 0;
            float max_a = fminf(245.0f, vig * 416.0f);
            for (int iy = 0; iy < GY; iy++) {
                float y0 = (float)iy * SCREEN_H / (float)GY, y1 = (float)(iy + 1) * SCREEN_H / (float)GY;
                for (int ix = 0; ix < GX; ix++) {
                    float x0 = (float)ix * SCREEN_W / (float)GX, x1 = (float)(ix + 1) * SCREEN_W / (float)GX;
                    float px[4] = {x0, x1, x1, x0}, py[4] = {y0, y0, y1, y1};
                    unsigned int pc[4];
                    for (int k = 0; k < 4; k++) {
                        float dx = (px[k] - 480.0f) / 480.0f;
                        float dy = (py[k] - 272.0f) / 272.0f;
                        float r = sqrtf(dx * dx + dy * dy);
                        float t = fmaxf(0.0f, fminf(1.0f, (r - 0.30f) / 1.02f));
                        uint8_t a = (uint8_t)fminf(245.0f, powf(t, 1.60f) * max_a);
                        pc[k] = gfx_rgba(6, 5, 12, a);
                    }
                    s_vig_cache[n++] = (vita2d_color_vertex){px[0], py[0], 0.5f, pc[0]};
                    s_vig_cache[n++] = (vita2d_color_vertex){px[1], py[1], 0.5f, pc[1]};
                    s_vig_cache[n++] = (vita2d_color_vertex){px[2], py[2], 0.5f, pc[2]};
                    s_vig_cache[n++] = (vita2d_color_vertex){px[0], py[0], 0.5f, pc[0]};
                    s_vig_cache[n++] = (vita2d_color_vertex){px[2], py[2], 0.5f, pc[2]};
                    s_vig_cache[n++] = (vita2d_color_vertex){px[3], py[3], 0.5f, pc[3]};
                }
            }
            s_vig_cached_pct = g_app.cfg.cartVignette;
        }
        vita2d_color_vertex *vv = (vita2d_color_vertex *)vita2d_pool_memalign(sizeof(s_vig_cache), 4);
        if (vv) {
            memcpy(vv, s_vig_cache, sizeof(s_vig_cache));
            vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, vv, (size_t)(GX * GY * 6));
        }
    }
}
static void draw_cart_top(void) {
    CartThemePalette p;
    ui_cart_palette(&p);
    s_ct_ntabs = 0;
    const char *cat = cat_get_label(g_app.current_category);
    char clbl[48]; gfx_fit_text(clbl, sizeof(clbl), cat, 16, 220.0f);
    float tw = (float)gfx_text_width(clbl, 16);
    float cx = 480.0f;
    float lx = floorf(cx - tw * 0.5f - 36.0f);
    float rx = floorf(cx + tw * 0.5f + 12.0f);
    ui_ps5_round_rect(lx - 4.0f, 12.0f, lx + 24.0f, 40.0f, 6, p.pill_bg);
    gfx_draw_text_center(lx + 10.0f, GFX_TEXT_MID(26, 13), 13, p.pill_text, "L");
    gfx_draw_text_center(cx, GFX_TEXT_MID(26, 16), 16, p.ink_primary, clbl);
    ui_ps5_round_rect(rx, 12.0f, rx + 28.0f, 40.0f, 6, p.pill_bg);
    gfx_draw_text_center(rx + 14.0f, GFX_TEXT_MID(26, 13), 13, p.pill_text, "R");
    s_ct_tabs[s_ct_ntabs++] = (UiHitRect){(int)(lx - 8), 10, (int)(rx + 32), 48, g_app.current_category};
    int y, m, d, hh, mm, ss;
    sys_get_datetime(&y, &m, &d, &hh, &mm, &ss);
    char tstr[16];
    if (g_app.cfg.setTime == 0) snprintf(tstr, sizeof(tstr), "%02d:%02d", hh, mm);
    else snprintf(tstr, sizeof(tstr), "%d:%02d %s", (hh % 12) ? hh % 12 : 12, mm, hh >= 12 ? "PM" : "AM");
    char bat[12] = "";
    if (sys_get_model() != 2) snprintf(bat, sizeof(bat), "%d%%", sys_get_battery_percent());
    bool wifi = net_is_wifi_enabled() && g_ui_assets.wifi;
    bool has_bat = (sys_get_model() != 2);
    float sw = 24.0f + (float)gfx_text_width(tstr, 14)
             + (has_bat ? (26.0f + (float)gfx_text_width(bat, 14) + 16.0f) : 0.0f)
             + (wifi ? 32.0f : 0.0f);
    float sx = 936.0f - sw;
    ct_pill(sx, 12, sw, 28, p.pill_bg, p.pill_bg);
    sx += 12.0f;
    unsigned int divc = ui_alpha_mul(p.pill_text, 0.30f);
    if (wifi) {
        gfx_draw_image_scaled(g_ui_assets.wifi, sx, 19, 16, 14, p.pill_text);
        sx += 22.0f;
        gfx_fill_rect(sx, 18, 1.0f, 16.0f, divc);
        sx += 10.0f;
    }
    if (has_bat) {
        int life = sys_get_battery_percent();
        gfx_draw_rect_outline(sx, 20.5f, 18.0f, 11.0f, 1.0f, p.pill_text);
        gfx_fill_rect(sx + 18.0f, 23.5f, 2.0f, 5.0f, p.pill_text);
        if (life > 0) {
            unsigned int bcol = sys_is_battery_charging() ? gfx_rgba(90, 225, 115, 255) : p.pill_text;
            gfx_fill_rect(sx + 2.0f, 22.5f, 14.0f * (float)life / 100.0f, 7.0f, bcol);
        }
        sx += 26.0f;
        gfx_draw_text(sx, GFX_TEXT_MID(26, 14), 14, p.pill_text, bat);
        sx += (float)gfx_text_width(bat, 14) + 8.0f;
        gfx_fill_rect(sx, 18, 1.0f, 16.0f, divc);
        sx += 8.0f;
    }
    gfx_draw_text(sx, GFX_TEXT_MID(26, 14), 14, p.pill_text, tstr);
}
static void draw_cart_arrow(float cx, const char *ch) { (void)cx; (void)ch; }
static void draw_cart_info(const GameEntry *g, const char *sys, const char *playtime, int p, int total) {
    (void)sys;
    CartThemePalette pal;
    ui_cart_palette(&pal);
    const char *lp = ui_get_cached_logo_path(g);
    vita2d_texture *logo = (lp && lp[0]) ? async_tex_request(lp) : NULL;
    if (logo) {
        int lw = (int)vita2d_texture_get_width(logo), lh = (int)vita2d_texture_get_height(logo);
        if (lw > 0 && lh > 0) {
            float sc = fminf(260.0f / (float)lw, 136.0f / (float)lh);
            float dw = floorf((float)lw * sc + 0.5f), dh = floorf((float)lh * sc + 0.5f);
            ui_draw_logo_cropped(g, logo, floorf(190.0f - dw * 0.5f), floorf(428.0f - dh * 0.5f), dw, dh, gfx_rgba(255, 255, 255, 255));
        }
    }
    float rx_end = 912.0f;
    bool show_info = config_show_info_get(g);
    float ct_y = show_info ? 382.0f : 404.0f;
    if (total > 0) {
        char cnt_str[32];
        snprintf(cnt_str, sizeof(cnt_str), "%d/%d", p, total);
        int cw = gfx_text_width(cnt_str, 13);
        gfx_draw_text(rx_end - (float)cw, ct_y - 18.0f, 13, pal.ink_muted, cnt_str);
    }
    char fit[128]; gfx_fit_text(fit, sizeof(fit), g->apptitle, 19, 310.0f);
    gfx_draw_text(rx_end - (float)gfx_text_width(fit, 19), ct_y, 19, pal.ink_primary, fit);
    if (show_info) {
        char sub[128];
        const char *pt = playtime[0] ? playtime : "00h 00min";
        snprintf(sub, sizeof(sub), "%s   \xE2\x80\xA2   %s", g->name, pt);
        char sfit[128]; gfx_fit_text(sfit, sizeof(sfit), sub, 14, 310.0f);
        gfx_draw_text(rx_end - (float)gfx_text_width(sfit, 14), 410.0f, 14, pal.ink_muted, sfit);
    }
    const char *play_lbl = "PLAY";
    float pw = 46.0f + (float)gfx_text_width(play_lbl, 14);
    float px = rx_end - pw;
    ct_pill(px + 1, 444, pw, 34, gfx_rgba(0, 0, 0, 42), gfx_rgba(0, 0, 0, 0));
    ct_pill(px, 442, pw, 34, pal.pill_bg, pal.pill_bg);
    if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, px + 12.0f, 450.0f, 18.0f, 18.0f, pal.pill_text);
    gfx_draw_text(px + 34.0f, GFX_TEXT_MID(459, 14), 14, pal.pill_text, play_lbl);
    g_ui.pill_hits[1] = (UiHitRect){(int)(px - 6), 436, (int)(px + pw + 6), 482, 1};
    ui_ps5_round_rect(22.0f, 511.0f, 70.0f, 531.0f, 10, pal.pill_bg);
    gfx_draw_text_center(46.0f, GFX_TEXT_MID(521, 11), 11, pal.pill_text, "START");
    gfx_draw_text(78, GFX_TEXT_MID(521, 14), 14, pal.ink_primary, lang_get(LK_Menu));
    g_ui.pill_hits[3] = (UiHitRect){18, 504, 130, 544, 3};
    ui_ps5_round_rect(142.0f, 511.0f, 198.0f, 531.0f, 10, pal.pill_bg);
    gfx_draw_text_center(170.0f, GFX_TEXT_MID(521, 11), 11, pal.pill_text, "SELECT");
    gfx_draw_text(206, GFX_TEXT_MID(521, 14), 14, pal.ink_primary, lang_get(LK_Search));
    g_ui.pill_hits[5] = (UiHitRect){138, 504, 270, 544, 5};
    if (g_ui_assets.btn_o) { gfx_draw_circle(776, 521, 8.5f, pal.pill_text); gfx_draw_image_scaled(g_ui_assets.btn_o, 766, 511, 20, 20, pal.pill_bg); }
    gfx_draw_text(792, GFX_TEXT_MID(521, 14), 14, pal.ink_primary, lang_get(LK_Library));
    g_ui.pill_hits[4] = (UiHitRect){760, 504, 854, 544, 4};
    if (g_ui_assets.btn_triangle) { gfx_draw_circle(878, 521, 8.5f, pal.pill_text); gfx_draw_image_scaled(g_ui_assets.btn_triangle, 868, 511, 20, 20, pal.pill_bg); }
    gfx_draw_text(894, GFX_TEXT_MID(521, 14), 14, pal.ink_primary, lang_get(LK_Details));
    g_ui.pill_hits[2] = (UiHitRect){862, 504, 948, 544, 2};
}
static void draw_cart_menu_icon(int idx, float x, float y, unsigned int col) {
    if (idx == 0) {
        float cx = x + 12.0f;
        for (int r = 0; r <= 7; r++) gfx_fill_rect(cx - r - 1, y + 4 + r, (float)(2 * r + 2), 1.0f, col);
        gfx_fill_rect(cx - 6, y + 12, 12, 3, col);
        gfx_fill_rect(cx - 6, y + 15, 4, 5, col);
        gfx_fill_rect(cx + 2, y + 15, 4, 5, col);
        return;
    }
    if (idx == 4) {
        ui_draw_media_icon(x + 12.0f, y + 12.0f, 20.0f, col);
        return;
    }
    vita2d_texture *img = NULL;
    switch (idx) {
        case 1: img = g_ui_assets.xish_lib; break;
        case 2: img = g_ui_assets.xish_grid; break;
        case 3: img = g_ui_assets.fb_folder_closed; break;
        case 5: img = g_ui_assets.xish_search; break;
        case 6: img = g_ui_assets.xish_gear; break;
        case 7: img = g_ui_assets.setting_icon[SET_IC_OTHER]; break;
        case 8: img = g_ui_assets.mf_ic_exit; break;
        default: break;
    }
    if (!img) return;
    int iw = (int)vita2d_texture_get_width(img), ih = (int)vita2d_texture_get_height(img);
    if (iw <= 0 || ih <= 0) return;
    float sc = fminf(20.0f / (float)iw, 20.0f / (float)ih);
    float dw = floorf((float)iw * sc + 0.5f), dh = floorf((float)ih * sc + 0.5f);
    gfx_draw_image_scaled(img, x + floorf((24.0f - dw) * 0.5f), y + floorf((24.0f - dh) * 0.5f), dw, dh, col);
}
static void draw_cart_slide_menu(void) {
    float target = g_ui.store_open ? 0.0f : -324.0f;
    g_ui.store_px += (target - g_ui.store_px) * 0.36f;
    if (fabsf(target - g_ui.store_px) < 1.0f) g_ui.store_px = target;
    if (g_ui.store_px <= -323.0f) return;
    CartThemePalette p;
    ui_cart_palette(&p);
    float open_t = fmaxf(0.0f, fminf(1.0f, (g_ui.store_px + 324.0f) / 324.0f));
    gfx_fill_rect(0, 0, SCREEN_W, SCREEN_H, ui_alpha_mul(p.backdrop, open_t));
    float px = g_ui.store_px;
    gfx_fill_rect(px, 0, 324.0f, SCREEN_H, p.surface_bg);
    gfx_fill_rect(px + 324.0f, 0, 1.0f, SCREEN_H, p.surface_border);
    gfx_draw_text(px + 24.0f, GFX_TEXT_MID(33, 18), 18, p.ink_primary, lang_get(LK_Menu));
    ui_ps5_round_rect(px + 198.0f, 23.0f, px + 246.0f, 43.0f, 10, p.pill_bg);
    gfx_draw_text_center(px + 222.0f, GFX_TEXT_MID(33, 11), 11, p.pill_text, "START");
    gfx_draw_text(px + 252.0f, GFX_TEXT_MID(33, 14), 14, p.ink_primary, lang_get(LK_Close));
    float tgt_hl = 72.0f + (float)s_ct_menu_sel * 46.0f;
    { float x = 0, w = 0, h = 0; ui_glide_rect(&x, &s_ct_menu_hl_y, &w, &h, 0, tgt_hl, 0, 0); }
    ct_pill(px + 20.0f, floorf(s_ct_menu_hl_y + 0.5f), 284.0f, 40.0f, p.pill_bg, p.pill_bg);
    for (int i = 0; i < 9; i++) {
        float ry = 72.0f + (float)i * 46.0f;
        bool sel = (s_ct_menu_sel == i);
        unsigned int fg = sel ? p.pill_text : p.ink_primary;
        draw_cart_menu_icon(i, px + 32.0f, ry + 8.0f, fg);
        gfx_draw_text(px + 64.0f, GFX_TEXT_MID(ry + 20.0f, 22), 22, fg, ct_menu_lbl(i));
        unsigned int tc = sel ? p.pill_text : p.ink_muted;
        for (int k = 0; k <= 5; k++) {
            gfx_fill_rect(px + 282.0f + (float)k, ry + 14.0f + (float)k, 1.0f, 11.0f - 2.0f * (float)k, tc);
        }
    }
}
void view_cartridge_draw(void) {
    ui_common_begin_frame();
    int vs = g_app.cfg.ps5ViewStyle;
    bool is_cart = (vs == VIEW_CARTRIDGE);
    const GameList *def = &g_app.active_view_list;
    int total = def->count;
    int p = (total > 0) ? (g_app.selected_index + 1) : 1;
    const GameEntry *focused = NULL;
    if (g_ui.nsw_focus == 1 && g_ui.nsw_rsel >= 1 && g_ui.nsw_rsel <= g_app.recently_played.count) {
        focused = &g_app.recently_played.items[g_ui.nsw_rsel - 1];
    } else if (total > 0 && g_app.selected_index >= 0 && g_app.selected_index < total) {
        focused = &def->items[g_app.selected_index];
    }
    if (!is_cart) ui_draw_background(focused, 0.0f);
    if (g_ui.grid_mode) {
        ui_grid_draw(def);
        return;
    }
    if (is_cart) draw_cart_floor();
    float c_mul = ui_cover_size_mul();
    float z_mul = ui_focus_zoom_mul();
    float SEL   = is_cart ? (316.0f * c_mul * (0.86f + 0.14f * z_mul)) : fmaxf(184.0f * c_mul, fminf((184.0f + 38.0f * z_mul) * c_mul, 290.0f));
    float SML   = is_cart ? (156.0f * c_mul) : 184.0f * c_mul;
    float SELX  = is_cart ? (480.0f - SEL * 0.5f) : 74.0f;
    float PITCH = is_cart ? (142.0f * c_mul) : (SML + 10.0f);
    float RIGHT = is_cart ? (SEL * 0.747f) : (SEL + 8.0f);
    float BOT   = is_cart ? 390.0f : 385.0f;
    int   HMAX  = is_cart ? 0 : 3;
    if (g_ui.nsw_carousel_cat != g_app.current_category || g_ui.nsw_carousel_total != total) {
        g_ui.nsw_carousel_cat = g_app.current_category;
        g_ui.nsw_carousel_total = total;
        g_ui.nsw_carousel_item = p;
    }
    bool virtual_selected = (!is_cart && total >= 1 && g_ui.nsw_carousel_item == total + 1 && p == total);
    int seq_total = (!is_cart && total >= 1) ? (total + 1) : total;
    int nav_p = virtual_selected ? (total + 1) : p;
    float yoff = (g_ui.nsw_focus == 1) ? -124.0f : 0.0f;
    float cyoff = (g_ui.nsw_focus == 1) ? (is_cart ? -89.0f : yoff) : (yoff + (is_cart ? 7.0f : -24.0f));
    if (is_cart && g_ui.ps5_intro_active && !g_ui.ps5_intro_rev_set) {
        if (total > 0) {
            int center = g_app.selected_index;
            if (center < 0 || center >= total) center = 0;
            for (int off = 8; off >= -2; off--) {
                int ci = ((center + off) % total + total) % total;
                const GameEntry *cg = &def->items[ci];
                CartLabelCrop ccrop;
                bool has_c = config_cart_crop_get(cg, &ccrop);
                const char *icp = ui_game_cart_label_tex(cg, has_c ? &ccrop : NULL);
                if (icp[0]) async_tex_request(icp);
            }
            for (int bi = 2; bi >= 0; bi--) {
                int ci = ((center + bi) % total + total) % total;
                const GameEntry *cg = &def->items[ci];
                const char *lp = ui_get_cached_logo_path(cg);
                if (lp[0]) async_tex_request(lp);
            }
        }
        uint32_t waited = g_ui.frame - g_ui.ps5_intro_frame0;
        if (waited >= 8) {
            g_ui.ps5_intro_rev_set = true;
            g_ui.ps5_intro_rev_frame = g_ui.frame;
        }
    }
    if (total < 1) {
        g_ui.tile_hit_count = 0;
        memset(g_ui.pill_hits, 0, sizeof(g_ui.pill_hits));
        memset(&s_ct_prev, 0, sizeof(s_ct_prev));
        memset(&s_ct_next, 0, sizeof(s_ct_next));
        if (is_cart) draw_cart_top();
        else draw_nsw_top_bar();
        gfx_draw_text_center(SCREEN_W * 0.5f, 240, 22, ui_text_muted(), lang_get(LK_Search_No_Results));
        if (is_cart && g_ui.ps5_intro_active) {
            if (!g_ui.ps5_intro_rev_set) {
                gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 255));
            } else {
                uint32_t dt = g_ui.frame - g_ui.ps5_intro_rev_frame;
                if (g_ui.ps5_intro_is_cat) {
                    if (dt < 40) {
                        uint8_t va = (uint8_t)(255.0f * (1.0f - (float)dt / 40.0f));
                        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, va));
                    }
                    if (dt > 70) g_ui.ps5_intro_active = false;
                } else {
                    view_psish_draw_boot_veil(ui_intro_dt() / 54.0f);
                    if (ui_intro_dt() > 125.0f) g_ui.ps5_intro_active = false;
                }
            }
        } else {
            draw_nsw_veil();
        }
        return;
    }
    bool nsw_finite = (!is_cart && seq_total <= 4);
    bool cart_finite = false;
    if (nsw_finite || cart_finite) SELX = 42.0f;
    int hmax = nsw_finite ? (seq_total - 1) : ((seq_total - 2 < HMAX) ? (seq_total - 2 < 0 ? 0 : seq_total - 2) : HMAX);
    if (!nsw_finite && !cart_finite) ui_fling_tick(seq_total);
    if (nsw_finite) {
        g_ui.scroll = 1.0f;
        g_ui.target = 1.0f;
        g_ui.nsw_hoff = (float)(nav_p - 1);
        if (g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total) {
            g_ui.nsw_ha = g_ui.nsw_hoff;
            g_ui.scroll_cat = g_app.current_category;
            g_ui.scroll_total = total;
        }
        g_ui.prev_p = nav_p;
    } else if (cart_finite) {
        if (g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total || g_ui.scroll < 0.5f) {
            g_ui.scroll = (float)nav_p;
            g_ui.target = (float)nav_p;
            g_ui.prev_p = nav_p;
            g_ui.scroll_cat = g_app.current_category;
            g_ui.scroll_total = total;
            g_ui.cart_scroll_vel = 0.0f;
            s_cart_prev_scroll = (float)nav_p;
            g_ui.nsw_hoff = 0.0f;
            g_ui.nsw_ha = 0.0f;
        } else {
            g_ui.target = (float)nav_p;
            g_ui.prev_p = nav_p;
            g_ui.nsw_hoff = 0.0f;
            g_ui.nsw_ha = 0.0f;
            float dist = g_ui.target - g_ui.scroll;
            g_ui.cart_scroll_vel = 0.0f;
            g_ui.scroll += dist * 0.25f;
            if (fabsf(dist) < 0.012f) {
                g_ui.scroll = g_ui.target;
                g_ui.cart_scroll_vel = 0.0f;
            }
        }
    } else if (g_ui.scroll_cat != g_app.current_category || g_ui.scroll_total != total || (!is_cart && g_ui.scroll < 0.5f)) {
        g_ui.scroll = (float)nav_p;
        g_ui.target = (float)nav_p;
        g_ui.prev_p = nav_p;
        g_ui.scroll_cat = g_app.current_category;
        g_ui.scroll_total = total;
        g_ui.cart_scroll_vel = 0.0f;
        s_cart_prev_scroll = (float)nav_p;
        g_ui.nsw_hoff = 0.0f;
        g_ui.nsw_ha = 0.0f;
    } else {
        if (nav_p != g_ui.prev_p) {
            int dd = nav_p - g_ui.prev_p;
            if (is_cart && total >= 5) {
                if (dd > seq_total / 2) dd -= seq_total;
                else if (dd < -seq_total / 2) dd += seq_total;
            }
            g_ui.target += (float)dd;
            g_ui.prev_p = nav_p;
            g_ui.settle = 0;
        } else {
            g_ui.settle++;
        }
        if ((int)g_ui.nsw_hoff > hmax) {
            g_ui.target += g_ui.nsw_hoff - (float)hmax;
            g_ui.nsw_hoff = (float)hmax;
        }
        if (!is_cart || total < 5) {
            if (g_ui.target < 1.0f) g_ui.target = 1.0f;
            else if (g_ui.target > (float)seq_total) g_ui.target = (float)seq_total;
        }
        float dist = g_ui.target - g_ui.scroll;
        if (g_ui.fling.active) {
            g_ui.scroll += dist * 0.22f;
        } else if (is_cart) {
            g_ui.cart_scroll_vel = 0.0f;
            g_ui.scroll += dist * 0.25f;
            if (fabsf(dist) < 0.012f) {
                g_ui.scroll = g_ui.target;
                g_ui.cart_scroll_vel = 0.0f;
            }
        } else if (fabsf(dist) < 0.002f || fabsf(dist) > 12.0f) {
            g_ui.scroll = g_ui.target;
        } else {
            g_ui.scroll += dist * 0.25f;
        }
    }
    float hd = g_ui.nsw_hoff - g_ui.nsw_ha;
    if (fabsf(hd) < 0.002f) g_ui.nsw_ha = g_ui.nsw_hoff;
    else g_ui.nsw_ha += hd * 0.25f;
    float s = g_ui.scroll;
    float hs = s + g_ui.nsw_ha;
    float hx = SELX + PITCH * g_ui.nsw_ha;
    float scroll_delta = s - s_cart_prev_scroll;
    s_cart_prev_scroll = s;
    if (fabsf(scroll_delta) > 0.001f) s_cart_idle_dir = (scroll_delta > 0.0f) ? 1.0f : -1.0f;
    bool moving = fabsf(scroll_delta) > 0.025f || fabsf(g_ui.target - s) > 0.04f;
    if (is_cart) {
        if (fabsf(g_ui.target - s_wobble_prev_tgt) > 0.1f) {
            s_wobble_prev_tgt = g_ui.target;
            s_wobble_rng = s_wobble_rng * 1664525u + 1013904223u;
            s_wobble_px = (((s_wobble_rng >> 16) & 255) / 127.5f) - 1.0f;
            s_wobble_rng = s_wobble_rng * 1664525u + 1013904223u;
            s_wobble_py = (((s_wobble_rng >> 16) & 255) / 127.5f) - 1.0f;
            s_wobble_rng = s_wobble_rng * 1664525u + 1013904223u;
            s_wobble_dx = (((s_wobble_rng >> 16) & 255) / 127.5f) - 1.0f;
            s_wobble_rng = s_wobble_rng * 1664525u + 1013904223u;
            s_wobble_dy = (((s_wobble_rng >> 16) & 255) / 127.5f) - 1.0f;
        }
        float target_lean = fmaxf(-0.22f, fminf(0.22f, -scroll_delta * 0.95f));
        float accel = (target_lean - g_ui.cart_tilt) * 0.22f - s_cart_tilt_vel * 0.26f;
        s_cart_tilt_vel += accel;
        g_ui.cart_tilt += s_cart_tilt_vel;
        g_ui.cart_tilt = fmaxf(-0.28f, fminf(0.28f, g_ui.cart_tilt));
        if (!moving && fabsf(g_ui.cart_tilt) < 0.0015f && fabsf(s_cart_tilt_vel) < 0.0015f) {
            g_ui.cart_tilt = 0.0f;
            s_cart_tilt_vel = 0.0f;
        }
    } else {
        g_ui.cart_tilt = 0.0f;
    }
    if (ui_boot_loading()) { g_ui.cart_tilt = 0.0f; s_cart_tilt_vel = 0.0f; }
    typedef struct { float t, d, x, w; int l, idx; } NswTile;
    NswTile list[16];
    int nlist = 0;
    if (nsw_finite || cart_finite) {
        float cur_x = 42.0f;
        float fin_gap = is_cart ? 14.0f : 10.0f;
        for (int idx = 1; idx <= seq_total && nlist < 16; idx++) {
            float dh = (float)idx - hs;
            float t = fmaxf(0.0f, 1.0f - fabsf(dh));
            if (g_ui.nsw_focus == 1 || g_ui.nsw_focus == 2) t = 0.0f;
            float w = SML + (SEL - SML) * t;
            float x = cur_x;
            cur_x += w + fin_gap;
            list[nlist++] = (NswTile){t, dh, is_cart ? floorf(x + 0.5f) : x, is_cart ? floorf(w + 0.5f) : w, idx, idx};
        }
    } else {
        int base = (int)floorf(s);
        int kmin = is_cart ? -5 : -2;
        int kmax = is_cart ? 5 : 8;
        for (int step = 0; step <= (kmax - kmin) && nlist < 16; step++) {
            int k;
            if (is_cart) {
                if (step == 0) k = 0;
                else k = (step & 1) ? ((step + 1) / 2) : -(step / 2);
                if (k < kmin || k > kmax) continue;
            } else {
                k = kmin + step;
            }
            int idx = base + k;
            if ((!is_cart || total < 5) && (idx < 1 || idx > seq_total)) continue;
            float dh = (float)idx - hs;
            int l = is_cart ? (((idx - 1) % seq_total + seq_total) % seq_total + 1) : idx;
            bool dup = false;
            for (int u = 0; u < nlist; u++) { if (list[u].l == l) { dup = true; break; } }
            if (dup) continue;
            float t = fmaxf(0.0f, 1.0f - fabsf(dh));
            float t2 = fmaxf(0.0f, fminf(1.0f, 2.0f - fabsf(dh)));
            if (g_ui.nsw_focus == 1 || g_ui.nsw_focus == 2) t = 0.0f;
            float w = is_cart ? (112.0f + (158.0f - 112.0f) * t2 + (340.0f - 158.0f) * t) : (SML + (SEL - SML) * t);
            float x;
            if (is_cart) {
                float ad = fabsf(dh);
                float off = (ad <= 1.0f) ? (228.0f * ad) : (228.0f + (ad - 1.0f) * 182.0f);
                x = 480.0f + ((dh < 0.0f) ? -off : off) - w * 0.5f;
            } else if (dh >= 1.0f) {
                x = hx + RIGHT + (dh - 1.0f) * PITCH;
            } else if (dh >= 0.0f) {
                x = hx + RIGHT * dh;
            } else {
                x = hx + PITCH * dh;
            }
            list[nlist++] = (NswTile){t, dh, is_cart ? floorf(x + 0.5f) : x, is_cart ? floorf(w + 0.5f) : w, l, idx};
        }
    }
    if (is_cart && nlist > 5) {
        for (int i = 0; i < nlist - 1; i++) {
            for (int j = i + 1; j < nlist; j++) {
                if (fabsf(list[j].d) < fabsf(list[i].d)) {
                    NswTile tmp = list[i]; list[i] = list[j]; list[j] = tmp;
                }
            }
        }
        nlist = 5;
    }
    for (int i = 0; i < nlist - 1; i++) {
        for (int j = i + 1; j < nlist; j++) {
            if (is_cart ? (fabsf(list[j].d) > fabsf(list[i].d)) : (list[j].t < list[i].t)) { NswTile tmp = list[i]; list[i] = list[j]; list[j] = tmp; }
        }
    }
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    bool has_sel_ol = false;
    float sel_ox = 0, sel_oy = 0, sel_ow = 0, sel_oh = 0;
    int sel_cr = 0, sel_gap = 0;
    uint8_t sel_ea = 255;
    g_ui.tile_hit_count = 0;
    for (int i = 0; i < nlist; i++) {
        NswTile *it = &list[i];
        float x = it->x, w = it->w;
        float y = is_cart ? (216.0f + 56.0f * it->t - floorf(w * 0.5f)) : ((BOT + cyoff - floorf(SEL * 0.5f)) - w * 0.5f);
        bool is_all_sw = (!is_cart && it->l == total + 1);
        if (is_all_sw) {
            if (x + w > 0 && x < SCREEN_W) {
                float dia = w * 0.70f;
                float ccx = x + w * 0.5f, ccy = y + w * 0.5f;
                float bx0 = ccx - dia * 0.5f, by0 = ccy - dia * 0.5f;
                int cir_r = (int)ceilf(dia * 0.5f);
                if (it->t > 0.05f) {
                    uint8_t ha = (uint8_t)(255.0f * fminf(1.0f, it->t * 1.5f));
                    ui_mf_outline(bx0, by0, dia, dia, cir_r, ui_nsw_hl(ha), 2, 2);
                }
                ui_ps5_round_rect(bx0, by0, bx0 + dia, by0 + dia, cir_r, gfx_rgba(184, 190, 192, 190));
                float sq = floorf(dia * 0.19f), th = fmaxf(2.0f, floorf(dia * 0.032f)), gp = fmaxf(3.0f, floorf(dia * 0.045f));
                float gx0 = ccx - sq - floorf(gp * 0.5f), gy0 = ccy - sq - floorf(gp * 0.5f);
                for (int rr = 0; rr < 2; rr++) {
                    for (int cc = 0; cc < 2; cc++) {
                        float sx = gx0 + cc * (sq + gp), sy = gy0 + rr * (sq + gp);
                        gfx_fill_rect(sx, sy, sq, th, white);
                        gfx_fill_rect(sx, sy + sq - th, sq, th, white);
                        gfx_fill_rect(sx, sy, th, sq, white);
                        gfx_fill_rect(sx + sq - th, sy, th, sq, white);
                    }
                }
                const char *atxt = lang_get(LK_All_Software);
                int atw = gfx_text_width(atxt, 14);
                gfx_draw_text(ccx - floorf((float)atw * 0.5f), by0 - 34.0f, 14, ui_nsw_hl(255), atxt);
                g_ui.tile_hits[g_ui.tile_hit_count++] = (UiHitRect){(int)x, (int)y, (int)(x + w), (int)(y + w), it->idx};
            }
        } else if (x + w > 0 && x < SCREEN_W) {
            const GameEntry *g = &def->items[it->l - 1];
            CartLabelCrop crop;
            bool has_crop = is_cart ? config_cart_crop_get(g, &crop) : false;
            int cshape = is_cart ? 2 : g_app.cfg.viewCoverShape[VIEW_NSWISH];
            const char *cp = is_cart ? ui_game_cart_label_tex(g, has_crop ? &crop : NULL) : ui_game_cover_path(g, cshape);
            vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
            if (is_cart) {
                float bx, by, bw, bh;
                float shell_rgba[4];
                bool is_foil = false;
                cart_3d_default_style(g->app_type, g, shell_rgba, &is_foil);
                CartMeshId mid = cart_3d_mesh_for_apptype(g->app_type);
                float w_amp = fabsf(g_ui.cart_tilt);
                float c_cx = x + w * 0.5f + w_amp * 14.0f * s_wobble_dx * it->t;
                float c_cy = y + w * 0.5f + w_amp * 16.0f * s_wobble_dy * it->t;
                float rx = (0.06f + s_cart_insp_x + s_cart_idle_rx + w_amp * 0.36f * s_wobble_px) * it->t + 0.08f * (1.0f - it->t);
                float ry = (s_cart_insp_y + s_cart_idle_ry - 0.20f + g_ui.cart_tilt * 0.40f + w_amp * 0.25f * s_wobble_py) * it->t - fmaxf(-1.0f, fminf(1.0f, it->d)) * 0.48f;
                float rz = s_cart_idle_rz * it->t + g_ui.cart_tilt * (0.35f + 0.65f * it->t);
                float csc = (it->t > 0.5f && g_ui.nsw_focus == 0) ? ui_press_scale(true) : 1.0f;
                float cart_alpha = 1.0f;
                if (s_cart_insert_active && it->t > 0.5f) {
                    float it_t = s_cart_insert_t;
                    if (it_t < 0.55f) {
                        float u = it_t / 0.55f;
                        float e = u * u * (3.0f - 2.0f * u);
                        ry += e * 6.2831853f;
                        c_cy -= sinf(u * 3.14159265f) * 28.0f;
                    } else {
                        float u = (it_t - 0.55f) / 0.45f;
                        float e = u * u * u;
                        ry += 6.2831853f;
                        rx += e * 0.22f;
                        c_cy += e * 420.0f;
                    }
                }
                cart_3d_draw_ex(mid, cov, c_cx, c_cy, w * 0.94f * csc, rx, ry, rz,
                                shell_rgba, is_foil, cart_alpha, has_crop ? &crop : NULL,
                                &bx, &by, &bw, &bh);
            } else {
                float inset = 7.0f * it->t;
                float box = w - inset * 2.0f;
                int shape = g_app.cfg.viewCoverShape[VIEW_NSWISH];
                float slotX = x + inset, slotY = y + inset, slotW = box, slotH = box;
                if (shape == 1) {
                    slotW = box * 0.72f;
                    slotX = x + inset + (box - slotW) * 0.5f;
                }
                float bx = slotX, by = slotY, bw = slotW, bh = slotH;
                g_ui_cover_subpixel = true;
                if (cov) ui_cover_shape_bounds(slotX, slotY, slotW, slotH,
                                               (int)vita2d_texture_get_width(cov),
                                               (int)vita2d_texture_get_height(cov),
                                               shape, &bx, &by, &bw, &bh);
                if (it->t > 0.5f && g_ui.nsw_focus == 0) {
                    float csc = ui_press_scale(true);
                    if (csc < 1.0f) {
                        float dsw = slotW * (1.0f - csc) * 0.5f, dsh = slotH * (1.0f - csc) * 0.5f;
                        slotX += dsw; slotY += dsh; slotW -= 2.0f * dsw; slotH -= 2.0f * dsh;
                        float dbw = bw * (1.0f - csc) * 0.5f, dbh = bh * (1.0f - csc) * 0.5f;
                        bx += dbw; by += dbh; bw -= 2.0f * dbw; bh -= 2.0f * dbh;
                    }
                }
                int cr = ui_cover_radius(bw, bh);
                if (it->t > 0.05f) {
                    if (it->l == g_app.selected_index + 1) {
                        has_sel_ol = true;
                        sel_ox = bx; sel_oy = by; sel_ow = bw; sel_oh = bh;
                        sel_cr = cr;
                        sel_ea = (uint8_t)(255.0f * fminf(1.0f, it->t * 1.5f));
                        sel_gap = (int)(inset - 2.0f); if (sel_gap > 3) sel_gap = 3; if (sel_gap < 0) sel_gap = 0;
                    }
                } else {
                    ui_ps5_round_rect(bx - 1, by - 1, bx + bw + 1, by + bh + 1, cr + 1, gfx_rgba(10, 8, 32, 255));
                }
                if (cov) ui_draw_cover_rounded_game(g, cov, slotX, slotY, slotW, slotH, shape, cr, (it->t <= 0.0f || g_ui.fling.active), -1, white);
                else ui_draw_skeleton_cover(bx, by, bw, bh, cr, 1.0f);
                g_ui_cover_subpixel = false;
                if (g_ui.nsw_focus == 0 && it->t >= 0.5f) {
                    ui_draw_fav_pill(bx, by, bw, bh, g, (it->t >= 0.99f) ? 255 : (uint8_t)(255.0f * it->t), "tl");
                }
                ui_draw_new_badge(bx, by, bw, bh, g, 1.0f);
            }
            if (g_ui.tile_hit_count < 32) {
                g_ui.tile_hits[g_ui.tile_hit_count++] = (UiHitRect){(int)x, (int)y, (int)(x + w), (int)(y + w), it->idx};
            }
        }
    }
    if (has_sel_ol) {
        if (g_ui.nsw_focus == 0) ui_draw_cover_shine(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, (float)sel_ea / 255.0f);
        ui_mf_cover_outline(sel_ox, sel_oy, sel_ow, sel_oh, sel_cr, ui_nsw_hl(sel_ea), 2, sel_gap);
    }
    const GameEntry *sel_game = &def->items[p - 1];
    const char *title = virtual_selected ? lang_get(LK_All_Software) : sel_game->apptitle;
    const SystemDef *sdef = sys_def_by_apptype(sel_game->app_type);
    const char *sysname = sdef ? cat_get_label(apptype_to_showcat(sel_game->app_type)) : "";
    bool has_pt = false;
    if (s_ct_pt_name[0] && strcmp(s_ct_pt_name, sel_game->name) == 0) {
        has_pt = s_ct_pt_ok;
    } else if (g_ui.settle >= 10) {
        snprintf(s_ct_pt_name, sizeof(s_ct_pt_name), "%s", sel_game->name);
        s_ct_pt_str[0] = '\0';
        s_ct_pt_ok = plugin_get_playtime(sel_game->name, s_ct_pt_str, sizeof(s_ct_pt_str)) && s_ct_pt_str[0];
        has_pt = s_ct_pt_ok;
    }
    const char *pt = has_pt ? s_ct_pt_str : "";
    bool rec_open = (!is_cart && g_ui.nsw_focus == 1 && g_app.recently_played.count > 0);
    if (is_cart) g_ui.recent_hit_count = 0;
    if (is_cart) {
        draw_cart_top();
        g_ui.pill_hits[1] = g_ui.pill_hits[2] = g_ui.pill_hits[3] = g_ui.pill_hits[4] = (UiHitRect){0, 0, 0, 0, 0};
        s_ct_prev = s_ct_next = (UiHitRect){0, 0, 0, 0, 0};
        if (!rec_open) {
            if (total > 1) {
                draw_cart_arrow(36, "<");
                draw_cart_arrow(924, ">");
                s_ct_prev = (UiHitRect){8, 205, 66, 275, 0};
                s_ct_next = (UiHitRect){894, 205, 952, 275, 0};
            }
            draw_cart_info(sel_game, (sysname && sysname[0]) ? sysname : cat_get_label(g_app.current_category),
                           has_pt ? pt : "", p, total);
        }
    } else if (!virtual_selected) {
        float slot_hx = SELX + PITCH * g_ui.nsw_hoff;
        bool on_left = (950.0f - (slot_hx + SEL + 15.0f)) < 320.0f;
        float sel_top = BOT + cyoff - SEL;
        float hy = sel_top - 34.0f;
        float low_b = (hy < 46.0f) ? 80.0f : 40.0f;
        float high_b = (hy < 46.0f) ? 700.0f : 920.0f;
        float title_room = on_left ? ((hx + SEL) - low_b - 28.0f) : (high_b - hx - 28.0f);
        char fit[128]; gfx_fit_text(fit, sizeof(fit), title, 25, fmaxf(120.0f, title_room));
        int tw = gfx_text_width(fit, 25);
        float tag_x = on_left ? (hx + SEL - 18.0f) : hx;
        float tx0   = on_left ? (tag_x - 10.0f - (float)tw) : (hx + 28.0f);
        ui_nsw_draw_card_icon(tag_x - 2.0f, hy + 2.0f);
        gfx_draw_text(tx0, hy, 25, white, fit);
    }
    float label_y = rec_open ? 293.0f : (497.0f + yoff);
    float cat_y   = rec_open ? 296.0f : (500.0f + yoff);
    float div_y   = rec_open ? 284.0f : (491.0f + yoff);
    if (!is_cart) {
        const char *rlbl = lang_get(LK_Recents);
        int rlw = gfx_text_width(rlbl, 20);
        s_rec_lbl_hit = (UiHitRect){36, (int)(label_y - 4), 70 + rlw + 12, (int)(label_y + 28), 0};
        for (int k = 0; k < 8; k++)
            gfx_fill_rect(48.0f + k, label_y + 10.0f + k, 16.0f - 2.0f * k, 1.0f, white);
        gfx_draw_text(72, label_y, 20, white, rlbl);
        gfx_fill_rect(40, div_y, 880, 2, gfx_rgba(255, 255, 255, 170));
        if (rec_open) {
            gfx_draw_text_center(SCREEN_W * 0.5f, div_y - 20.0f, 14, white, cat_get_label(g_app.current_category));
        } else {
            int cats[64], cur_c = 0;
            int cn = get_circle_items(cats, 64, &cur_c);
            if (g_ui.nsw_focus == 2) {
                if (g_ui.nsw_csel < 0) g_ui.nsw_csel = 0;
                if (g_ui.nsw_csel >= cn) g_ui.nsw_csel = cn - 1;
                cur_c = g_ui.nsw_csel;
            }
            int hcat = cats[cur_c];
            const char *clbl = (hcat == -1) ? lang_get(LK_Settings) : ((hcat == -3) ? lang_get(LK_Store) : cat_get_label(hcat));
            int vis = cn < 11 ? cn : 11;
            int first = cur_c - vis / 2;
            if (first > cn - vis) first = cn - vis;
            if (first < 0) first = 0;
            float row_w = (float)((vis - 1) * 72 + 60);
            float cx0 = floorf((SCREEN_W - row_w) * 0.5f);
            float cy0 = 390.0f + yoff;
            float lcenter = cx0 + (float)((cur_c - first) * 72 + 30);
            char clfit[128]; gfx_fit_text(clfit, sizeof(clfit), clbl, 14, 300.0f);
            int clw = gfx_text_width(clfit, 14);
            float lx = fmaxf(16.0f, fminf(lcenter - floorf((float)clw * 0.5f), 944.0f - (float)clw));
            gfx_draw_text(lx, 460.0f + yoff, 14, white, clfit);
            static float s_nsw_cir_x = -1.0f;
            float tgt_cx = cx0 + (float)((cur_c - first) * 72);
            if (s_nsw_cir_x < 0.0f) s_nsw_cir_x = tgt_cx;
            else {
                float dx = tgt_cx - s_nsw_cir_x;
                s_nsw_cir_x = (fabsf(dx) < 0.8f) ? tgt_cx : (s_nsw_cir_x + dx * 0.42f);
            }
            g_ui.cat_hit_count = 0;
            for (int i = first; i < first + vis; i++) {
                int c = cats[i];
                float x1 = cx0 + (float)((i - first) * 72);
                bool sel_c = (i == cur_c);
                g_ui.cat_hits[g_ui.cat_hit_count++] = (UiHitRect){(int)(x1 - 10), (int)(cy0 - 10), (int)(x1 + 70), (int)(cy0 + 70), c};
                if (c == -3) {
                    g_ui.top_store_hit = (UiHitRect){(int)x1, (int)cy0, (int)(x1 + 60), (int)(cy0 + 60), -3};
                }
                float csc = (sel_c && g_ui.nsw_focus == 1 && input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) ? 0.97f : 1.0f;
                float csz = 60.0f * csc, coff = (60.0f - csz) * 0.5f;
                float cxp = x1 + coff, cyp = cy0 + coff;
                ui_ps5_round_rect(cxp, cyp, cxp + csz, cyp + csz, (int)(30.0f * csc), gfx_rgba(184, 190, 192, 190));
                if (c != -3 && g_ui_assets.nsw_cat_shadow) {
                    gfx_draw_image_scaled(g_ui_assets.nsw_cat_shadow, cxp + 4.0f * csc, cyp + 4.0f * csc, 52.0f * csc, 52.0f * csc, white);
                }
                vita2d_texture *ic = NULL;
                if (c == -3) {
                    if (g_ui_assets.nsw_eshop) gfx_draw_image_scaled(g_ui_assets.nsw_eshop, cxp, cyp, csz, csz, white);
                } else {
                    if (c > 0) ic = ui_nsw_sys_icon(c);
                    if (!ic) ic = g_ui_assets.nsw_cat[nsw_cat_icon_id(c)][0];
                    if (ic) {
                        int iw = (int)vita2d_texture_get_width(ic), ih = (int)vita2d_texture_get_height(ic);
                        if (iw > 0 && ih > 0) {
                            float inner = ((c > 0 && ui_nsw_sys_icon(c)) ? 44.0f : 41.0f) * csc;
                            float sc = fminf(inner / (float)iw, inner / (float)ih);
                            float dw = floorf((float)iw * sc + 0.5f), dh = floorf((float)ih * sc + 0.5f);
                            unsigned int tcol = white;
                            if (c != -1 && i == 1) tcol = gfx_rgba(240, 100, 70, 255);
                            else if (c != -1 && i == 2) tcol = gfx_rgba(44, 150, 230, 255);
                            gfx_draw_image_scaled(ic, cxp + floorf((csz - dw) * 0.5f), cyp + floorf((csz - dh) * 0.5f), dw, dh, tcol);
                        }
                    }
                }
            }
            {
                float rsc = (g_ui.nsw_focus == 1 && input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) ? 0.97f : 1.0f;
                float rsz = 60.0f * rsc, roff = (60.0f - rsz) * 0.5f;
                ui_mf_outline(floorf(s_nsw_cir_x + 0.5f) + roff, cy0 + roff, rsz, rsz, (int)(30.0f * rsc), gfx_rgba(184, 190, 192, 255), 2, 2);
            }
        }
    }
    if (rec_open) {
        int rn = g_app.recently_played.count;
        if (rn > 5) rn = 5;
        float panel_y = 332.0f;
        gfx_fill_rect(0, panel_y, SCREEN_W, 544.0f - panel_y, ui_nsw_panel());
        float cell = 140.0f, gap = 14.0f;
        float left = 48.0f;
        g_ui.recent_hit_count = 0;
        for (int ri = 0; ri < rn; ri++) {
            const GameEntry *rg = &g_app.recently_played.items[ri];
            float rx = left + (float)ri * (cell + gap);
            float ry = panel_y + 46.0f;
            bool rsel = (g_ui.nsw_rsel == ri + 1);
            g_ui.recent_hits[g_ui.recent_hit_count++] = (UiHitRect){(int)rx, (int)ry, (int)(rx + cell), (int)(ry + cell), ri + 1};
            int rshape = is_cart ? 2 : g_app.cfg.viewCoverShape[VIEW_NSWISH];
            const char *rcp = ui_game_cover_path(rg, rshape);
            vita2d_texture *cov = rcp[0] ? async_tex_request(rcp) : NULL;
            if (is_cart) {
                float bx, by, bw, bh;
                cart_draw_tile(cart_art_index_for_type(rg->app_type), cov, rx, ry, cell, rsel ? 1.0f : 0.0f, &bx, &by, &bw, &bh);
                if (rsel) ui_draw_fav_pill(rx, ry, cell, cell, rg, 255, "tl");
            } else if (cov) {
                int shape = g_app.cfg.viewCoverShape[VIEW_NSWISH];
                float ix, iy, dw, dh;
                ui_cover_shape_bounds(rx, ry, cell, cell,
                                      (int)vita2d_texture_get_width(cov),
                                      (int)vita2d_texture_get_height(cov),
                                      shape, &ix, &iy, &dw, &dh);
                int cr = ui_cover_radius(dw, dh);
                if (rsel) {
                    float oix = ix, oiy = iy, odw = dw, odh = dh;
                    if (input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) {
                        float dx = odw * 0.015f, dy = odh * 0.015f;
                        oix += dx; oiy += dy; odw -= 2.0f * dx; odh -= 2.0f * dy;
                    }
                    ui_mf_cover_outline(oix, oiy, odw, odh, cr, ui_nsw_hl(255), 2, 3);
                }
                else ui_ps5_round_rect(ix - 1, iy - 1, ix + dw + 1, iy + dh + 1, cr + 1, gfx_rgba(10, 8, 32, 255));
                ui_draw_cover_rounded_game(rg, cov, rx, ry, cell, cell, shape, cr, true, -1, white);
                if (rsel) ui_draw_fav_pill(ix, iy, dw, dh, rg, 255, "tl");
                ui_draw_new_badge(ix, iy, dw, dh, rg, 1.0f);
            }
        }
        if (g_ui.nsw_rsel >= 1 && g_ui.nsw_rsel <= rn) {
            const GameEntry *rsf = &g_app.recently_played.items[g_ui.nsw_rsel - 1];
            float sel_rx = left + (float)(g_ui.nsw_rsel - 1) * (cell + gap);
            float ty = panel_y + 8.0f;
            bool rmirror = (920.0f - sel_rx) < 330.0f;
            float avail = rmirror ? (sel_rx + cell - 68.0f) : (920.0f - sel_rx - 28.0f);
            char rfit[128]; gfx_fit_text(rfit, sizeof(rfit), rsf->apptitle, 25, fmaxf(100.0f, avail));
            int rtw = gfx_text_width(rfit, 25);
            float rtag_x = rmirror ? (sel_rx + cell - 18.0f) : sel_rx;
            float rtx0 = rmirror ? (rtag_x - 10.0f - (float)rtw) : (sel_rx + 28.0f);
            ui_nsw_draw_card_icon(rtag_x - 2.0f, ty + 2.0f);
            gfx_draw_text(rtx0, ty, 25, white, rfit);
        }
    }
    if (!is_cart) {
    const char *start_txt = (!is_cart && (g_ui.nsw_focus == 2 || (g_ui.nsw_focus == 0 && virtual_selected)))
                            ? lang_get(LK_OK) : lang_get(LK_Start);
    const char *det_txt = lang_get(LK_Details);
    float w_det = 24.0f + 8.0f + (float)gfx_text_width(det_txt, 20);
    float w_lr  = is_cart ? (24.0f + 8.0f + (float)gfx_text_width(lang_get(LK_Category), 20)) : 54.0f;
    float w_st  = 24.0f + 8.0f + (float)gfx_text_width(start_txt, 20);
    bool show_det = !( !is_cart && virtual_selected && g_ui.nsw_focus == 0 );
    float tot_w = (show_det ? (w_det + 26.0f) : 0.0f) + w_lr + 26.0f + w_st;
    float ax = 925.0f - tot_w;
    if (show_det) {
        if (g_ui_assets.btn_triangle) gfx_draw_image_scaled(g_ui_assets.btn_triangle, ax, cat_y + 4, 20, 20, white);
        gfx_draw_text(ax + 32, cat_y, 20, white, det_txt);
        g_ui.pill_hits[2] = (UiHitRect){(int)(ax - 4), (int)(cat_y - 4), (int)(ax + w_det + 4), (int)(cat_y + 28), 2};
        ax += w_det + 26.0f;
    }
    if (!is_cart) {
        if (g_ui_assets.cat_l) gfx_draw_image_scaled(g_ui_assets.cat_l, ax, cat_y + 3, 20, 20, white);
        draw_nsw_slash(ax + 24, cat_y + 7, 6, 12);
        if (g_ui_assets.cat_r) gfx_draw_image_scaled(g_ui_assets.cat_r, ax + 34, cat_y + 3, 20, 20, white);
        float mid = ax + 27.0f;
        g_ui.pill_hits[3] = (UiHitRect){(int)(ax - 4), (int)(cat_y - 4), (int)mid, (int)(cat_y + 28), 3};
        g_ui.pill_hits[4] = (UiHitRect){(int)(mid + 1), (int)(cat_y - 4), (int)(ax + w_lr + 4), (int)(cat_y + 28), 4};
    } else {
        if (g_ui_assets.btn_square) gfx_draw_image_scaled(g_ui_assets.btn_square, ax, cat_y + 4, 20, 20, white);
        gfx_draw_text(ax + 32, cat_y, 20, white, lang_get(LK_Category));
        g_ui.pill_hits[3] = (UiHitRect){(int)(ax - 4), (int)(cat_y - 4), (int)(ax + w_lr + 4), (int)(cat_y + 28), 3};
    }
    ax += w_lr + 26.0f;
    if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, ax, cat_y + 4, 20, 20, white);
    gfx_draw_text(ax + 32, cat_y, 20, white, start_txt);
    g_ui.pill_hits[1] = (UiHitRect){(int)(ax - 4), (int)(cat_y - 4), (int)(ax + w_st + 4), (int)(cat_y + 28), 1};
    draw_nsw_top_bar();
    }
    if (is_cart) draw_cart_slide_menu();
    if (is_cart && g_ui.ps5_intro_active) {
        if (!g_ui.ps5_intro_rev_set) {
            gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 255));
        } else {
            uint32_t dt = g_ui.frame - g_ui.ps5_intro_rev_frame;
            if (g_ui.ps5_intro_is_cat) {
                if (dt < 40) {
                    uint8_t va = (uint8_t)(255.0f * (1.0f - (float)dt / 40.0f));
                    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, va));
                }
                if (dt > 70) g_ui.ps5_intro_active = false;
            } else {
                view_psish_draw_boot_veil(ui_intro_dt() / 54.0f);
                if (ui_intro_dt() > 125.0f) g_ui.ps5_intro_active = false;
            }
        }
    } else {
        draw_nsw_veil();
    }
}
static void nsw_step_item(int dir, bool is_cart, int total) {
    if (total < 1) return;
    int seq_total = (!is_cart && total >= 1) ? (total + 1) : total;
    bool virt = (!is_cart && g_ui.nsw_carousel_item == total + 1 && g_app.selected_index == total - 1);
    int cur = virt ? (total + 1) : (g_app.selected_index + 1);
    int next_item = cur + dir;
    if (is_cart && total >= 5) {
        if (next_item > seq_total) next_item = 1;
        else if (next_item < 1) next_item = seq_total;
    } else {
        if (next_item > seq_total) next_item = seq_total;
        else if (next_item < 1) next_item = 1;
        if (next_item == cur) return;
    }
    if (!is_cart && seq_total <= 4) {
        g_ui.target = 1.0f;
        g_ui.nsw_hoff = (float)(next_item - 1);
    } else {
        int HMAX = is_cart ? 0 : 3;
        int hmax = (seq_total - 2 < HMAX) ? (seq_total - 2 < 0 ? 0 : seq_total - 2) : HMAX;
        int nh = (int)g_ui.nsw_hoff + dir;
        if (nh >= 0 && nh <= hmax) g_ui.nsw_hoff = (float)nh;
        else g_ui.target += (float)dir;
    }
    if (!is_cart && next_item == total + 1) {
        g_app.selected_index = total - 1;
        g_ui.nsw_carousel_item = total + 1;
    } else {
        g_app.selected_index = next_item - 1;
        g_ui.nsw_carousel_item = next_item;
    }
    g_ui.prev_p = next_item;
}
static void activate_nsw_circle(int c) {
    if (c == -3) ui_launch_default_app("store");
    else if (c == -1) { audio_play_click(); g_app.show_menu = 2; }
    else {
        if (c == 51 && g_app.collection_count > 0) c = 51;
        ui_select_category(c);
        audio_play_click();
    }
}
void view_cartridge_update(void) {
    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    if (is_cart && s_cart_insert_active) {
        s_cart_insert_t += 0.025f;
        if (!s_cart_insert_sfx_played && s_cart_insert_t >= 0.45f) {
            s_cart_insert_sfx_played = true;
            audio_play_cart_insert();
        }
        if (s_cart_insert_t >= 1.0f) {
            s_cart_insert_active = false;
            s_cart_insert_t = 0.0f;
            launcher_launch_game(&s_cart_insert_game);
        }
        return;
    }
    if (is_cart && g_ui.nsw_focus == 1) g_ui.nsw_focus = 0;
    if (g_ui.grid_mode) {
        ui_grid_update_input();
        return;
    }
    if (input_pressed(SCE_CTRL_START)) {
        audio_play_click();
        if (is_cart) { g_ui.store_open = !g_ui.store_open; return; }
        g_app.show_menu = 2;
        return;
    }
    if (is_cart && g_ui.store_open) {
        if (input_cancel_pressed() || input_pressed(SCE_CTRL_LEFT)) { audio_play_click(); g_ui.store_open = false; return; }
        if (input_repeated(SCE_CTRL_UP))   { s_ct_menu_sel = (s_ct_menu_sel + 8) % 9; audio_play_click(); return; }
        if (input_repeated(SCE_CTRL_DOWN)) { s_ct_menu_sel = (s_ct_menu_sel + 1) % 9; audio_play_click(); return; }
        if (input_accept_pressed()) { ct_menu_activate(s_ct_menu_sel); return; }
        const InputState *in_m = input_get();
        if (in_m->touch_just_pressed) {
            if (in_m->touch_x < 324) {
                if (in_m->touch_y < 68) {
                    g_ui.store_open = false;
                } else if (in_m->touch_y >= 72) {
                    int row = (in_m->touch_y - 72) / 46;
                    if (row >= 0 && row < 9) { s_ct_menu_sel = row; ct_menu_activate(row); }
                }
            } else {
                g_ui.store_open = false;
            }
        }
        return;
    }
    if (input_pressed(SCE_CTRL_SELECT)) { ui_open_search(); return; }
    if (is_cart && input_pressed(SCE_CTRL_SQUARE)) {
        ui_step_category(input_held(SCE_CTRL_DOWN) ? -1 : 1);
        return;
    }
    if (input_cancel_pressed() && ui_clear_search()) return;
    if (is_cart && input_cancel_pressed()) { audio_play_click(); ui_grid_toggle_layout(false); return; }
    if (!is_cart && input_cancel_pressed()) { ui_grid_toggle_layout(false); return; }
    const GameList *def = &g_app.active_view_list;
    int total = def->count;
    int rec_n = g_app.recently_played.count;
    if (rec_n > 5) rec_n = 5;
    int seq_total = (!is_cart && total >= 1) ? (total + 1) : total;
    const InputState *in = input_get();
    if (is_cart) {
        uint64_t now = sys_get_time_ms();
        bool stick_active = (g_ui.nsw_focus == 0) && (abs((int)in->rx) > 24 || abs((int)in->ry) > 24);
        bool moving_now = (fabsf(g_ui.target - g_ui.scroll) > 0.02f) || g_ui.fling.active || (g_ui.nsw_focus != 0);
        if (s_cart_focus_sel != g_app.selected_index || s_cart_focus_cat != g_app.current_category || stick_active || moving_now || ui_boot_loading()) {
            s_cart_focus_sel = g_app.selected_index;
            s_cart_focus_cat = g_app.current_category;
            s_cart_focus_t0 = now;
        }
        uint64_t idle_ms = (now >= s_cart_focus_t0) ? (now - s_cart_focus_t0) : 0;
        if (idle_ms > 500ULL && !stick_active && g_ui.nsw_focus == 0) {
            float t_s = (float)(idle_ms - 500ULL) / 1000.0f;
            float blend = fminf(1.0f, t_s / 0.6f);
            s_cart_idle_ry = s_cart_idle_dir * t_s * 0.55f * blend;
            s_cart_idle_rx = sinf(t_s * 0.37f) * 0.42f * blend;
            s_cart_idle_rz = sinf(t_s * 0.23f) * 0.14f * blend;
        } else {
            s_cart_idle_rx *= 0.82f;
            s_cart_idle_ry *= 0.82f;
            s_cart_idle_rz *= 0.82f;
            if (fabsf(s_cart_idle_rx) < 0.002f) s_cart_idle_rx = 0.0f;
            if (fabsf(s_cart_idle_ry) < 0.002f) s_cart_idle_ry = 0.0f;
            if (fabsf(s_cart_idle_rz) < 0.002f) s_cart_idle_rz = 0.0f;
        }
    }
    if (is_cart && g_ui.nsw_focus == 0) {
        int rdx = (int)in->rx;
        int rdy = (int)in->ry;
        if (abs(rdx) > 24 || abs(rdy) > 24) {
            float sx = (abs(rdx) > 24) ? ((float)rdx / 128.0f) : 0.0f;
            float sy = (abs(rdy) > 24) ? ((float)rdy / 128.0f) : 0.0f;
            s_cart_insp_y += sx * 0.075f;
            s_cart_insp_x += sy * 0.055f;
            if (s_cart_insp_x >  0.85f) s_cart_insp_x =  0.85f;
            if (s_cart_insp_x < -0.85f) s_cart_insp_x = -0.85f;
            s_cart_insp_vx = 0.0f;
            s_cart_insp_vy = 0.0f;
        } else {
            float ax = -0.14f * s_cart_insp_x - 0.52f * s_cart_insp_vx;
            float ay = -0.14f * s_cart_insp_y - 0.52f * s_cart_insp_vy;
            s_cart_insp_vx += ax;
            s_cart_insp_vy += ay;
            s_cart_insp_x  += s_cart_insp_vx;
            s_cart_insp_y  += s_cart_insp_vy;
            if (fabsf(s_cart_insp_x) < 0.002f && fabsf(s_cart_insp_vx) < 0.002f) { s_cart_insp_x = 0.0f; s_cart_insp_vx = 0.0f; }
            if (fabsf(s_cart_insp_y) < 0.002f && fabsf(s_cart_insp_vy) < 0.002f) { s_cart_insp_y = 0.0f; s_cart_insp_vy = 0.0f; }
        }
    }
    if (in->touch_just_pressed) {
        g_ui.touch_down = true;
        g_ui.touch_sx = (float)in->touch_x; g_ui.touch_sy = (float)in->touch_y;
        g_ui.touch_lx = (float)in->touch_x; g_ui.touch_ly = (float)in->touch_y;
        g_ui.touch_vx = 0.0f; g_ui.touch_moved = false; g_ui.touch_mode = 0;
        g_ui.fling.active = false;
    } else if (in->touch_down && g_ui.touch_down) {
        float px = (float)in->touch_x, py = (float)in->touch_y;
        float sdx = px - g_ui.touch_lx;
        g_ui.touch_lx = px; g_ui.touch_ly = py;
        g_ui.touch_vx = g_ui.touch_vx * 0.45f + sdx * 0.55f;
        float dx = px - g_ui.touch_sx, dy = py - g_ui.touch_sy;
        if (fabsf(dx) > 40.0f || fabsf(dy) > 40.0f) g_ui.touch_moved = true;
        if (g_ui.touch_mode == 0 && g_ui.touch_moved) g_ui.touch_mode = (fabsf(dy) > fabsf(dx)) ? 2 : 1;
        if (g_ui.touch_mode == 2) {
            if (dy < -80.0f && g_ui.nsw_focus == 0 && rec_n > 0) {
                g_ui.nsw_focus = 1; audio_play_click(); g_ui.touch_mode = 99;
            } else if (dy > 80.0f && g_ui.nsw_focus == 1) {
                g_ui.nsw_focus = 0; audio_play_click(); g_ui.touch_mode = 99;
            }
        } else if (g_ui.touch_mode == 1 && g_ui.nsw_focus == 0 && total > 0) {
            float step_dx = px - g_ui.touch_sx;
            if (fabsf(step_dx) >= 110.0f) {
                int dir = (step_dx > 0.0f) ? -1 : 1;
                g_ui.touch_sx = px;
                nsw_step_item(dir, is_cart, total);
                audio_play_click();
            }
        }
    } else if (in->touch_just_released && g_ui.touch_down) {
        if (!((!is_cart && seq_total <= 4) || 0)) {
            ui_fling_release(is_cart ? VIEW_CARTRIDGE : VIEW_NSWISH, g_ui.nsw_focus);
        }
        g_ui.touch_down = false;
        if (!g_ui.touch_moved) {
            float tx = g_ui.touch_sx, ty = g_ui.touch_sy;
            if (!is_cart) {
                for (int i = 0; i < g_ui.cat_hit_count; i++) {
                    if (hit_rect(&g_ui.cat_hits[i], tx, ty)) {
                        activate_nsw_circle(g_ui.cat_hits[i].val);
                        return;
                    }
                }
                if (g_ui.nsw_focus == 0 && rec_n > 0 && hit_rect(&s_rec_lbl_hit, tx, ty)) {
                    g_ui.nsw_focus = 1; audio_play_click(); return;
                }
            }
            if (is_cart) {
                for (int i = 0; i < s_ct_ntabs; i++) {
                    if (hit_rect(&s_ct_tabs[i], tx, ty)) { activate_nsw_circle(s_ct_tabs[i].val); return; }
                }
                int dir = hit_rect(&s_ct_prev, tx, ty) ? -1 : (hit_rect(&s_ct_next, tx, ty) ? 1 : 0);
                if (dir && total > 0) { g_ui.nsw_focus = 0; nsw_step_item(dir, is_cart, total); audio_play_click(); return; }
            }
            if (hit_rect(&g_ui.pill_hits[1], tx, ty)) {
                if (g_ui.nsw_focus == 1) launch_or_details_rec(g_ui.nsw_rsel, false);
                else if (g_ui.nsw_focus == 2 && !is_cart) {
                    int cats[64], cur_c = 0;
                    int cn = get_circle_items(cats, 64, &cur_c);
                    if (g_ui.nsw_csel >= 0 && g_ui.nsw_csel < cn) activate_nsw_circle(cats[g_ui.nsw_csel]);
                } else if (!is_cart && g_ui.nsw_carousel_item == total + 1) {
                    ui_grid_toggle_layout(false);
                } else if (total > 0) {
                    if (is_cart) cart_trigger_launch(&def->items[g_app.selected_index]);
                    else { audio_play_ps_click(); launcher_launch_game(&def->items[g_app.selected_index]); }
                }
                return;
            }
            if (hit_rect(&g_ui.pill_hits[2], tx, ty)) {
                if (g_ui.nsw_focus == 1) launch_or_details_rec(g_ui.nsw_rsel, true);
                else if (total > 0) { audio_play_click(); g_app.show_menu = 1; }
                return;
            }
            if (is_cart && hit_rect(&g_ui.pill_hits[3], tx, ty)) { audio_play_click(); g_ui.store_open = true; return; }
            if (is_cart && hit_rect(&g_ui.pill_hits[4], tx, ty)) { audio_play_click(); ui_grid_toggle_layout(false); return; }
            if (is_cart && hit_rect(&g_ui.pill_hits[5], tx, ty)) { audio_play_click(); ui_open_search(); return; }
            if (!is_cart && hit_rect(&g_ui.pill_hits[3], tx, ty)) { ui_step_category(-1); return; }
            if (!is_cart && hit_rect(&g_ui.pill_hits[4], tx, ty)) { ui_step_category(1); return; }
            for (int i = 0; i < g_ui.recent_hit_count; i++) {
                if (hit_rect(&g_ui.recent_hits[i], tx, ty)) {
                    int ri = g_ui.recent_hits[i].val;
                    bool was = (g_ui.nsw_focus == 1 && g_ui.nsw_rsel == ri);
                    g_ui.nsw_focus = 1; g_ui.nsw_rsel = ri;
                    if (was) launch_or_details_rec(ri, false);
                    else audio_play_click();
                    return;
                }
            }
            for (int i = g_ui.tile_hit_count - 1; i >= 0; i--) {
                if (hit_rect(&g_ui.tile_hits[i], tx, ty)) {
                    int tidx = g_ui.tile_hits[i].val;
                    if (seq_total < 1) return;
                    int l = is_cart ? (((tidx - 1) % seq_total + seq_total) % seq_total + 1) : tidx;
                    if (l < 1 || l > seq_total) return;
                    bool is_all = (!is_cart && l == total + 1);
                    int cur_item = (!is_cart && g_ui.nsw_carousel_item == total + 1) ? (total + 1) : (g_app.selected_index + 1);
                    g_ui.nsw_focus = 0;
                    if (l == cur_item) {
                        if (is_all) ui_grid_toggle_layout(false);
                        else if (is_cart) cart_trigger_launch(&def->items[g_app.selected_index]);
                        else { audio_play_ps_click(); launcher_launch_game(&def->items[g_app.selected_index]); }
                    } else {
                        if (!is_cart && seq_total <= 4) {
                            g_ui.target = 1.0f;
                            g_ui.nsw_hoff = (float)(l - 1);
                        } else {
                            int HMAX = is_cart ? 0 : 3;
                            int hmax = (seq_total - 2 < HMAX) ? (seq_total - 2 < 0 ? 0 : seq_total - 2) : HMAX;
                            int slot = tidx - (int)g_ui.target;
                            int nh = slot < 0 ? 0 : (slot > hmax ? hmax : slot);
                            g_ui.target += (float)(slot - nh);
                            g_ui.nsw_hoff = (float)nh;
                            if (!is_cart) {
                                if (g_ui.target < 1.0f) g_ui.target = 1.0f;
                                else if (g_ui.target > (float)seq_total) g_ui.target = (float)seq_total;
                            }
                        }
                        g_ui.nsw_carousel_item = l;
                        g_app.selected_index = is_all ? (total - 1) : (l - 1);
                        g_ui.prev_p = l;
                        audio_play_click();
                    }
                    return;
                }
            }
        }
    }
    if (input_held(SCE_CTRL_DOWN)) {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_jump_alpha(-1); return; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_jump_alpha(1); return; }
    } else {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { ui_step_category(-1); return; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { ui_step_category(1); return; }
    }
    if (input_pressed(SCE_CTRL_SQUARE) || (is_cart && input_pressed(SCE_CTRL_SELECT))) { ui_open_search(); return; }
    if (!is_cart && g_ui.nsw_focus == 2) {
        int cats[64], cur_c = 0;
        int cn = get_circle_items(cats, 64, &cur_c);
        if (input_repeated(SCE_CTRL_LEFT)) {
            if (g_ui.nsw_csel > 0) g_ui.nsw_csel--;
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_RIGHT)) {
            if (g_ui.nsw_csel + 1 < cn) g_ui.nsw_csel++;
            audio_play_click();
        } else if (input_pressed(SCE_CTRL_UP)) {
            g_ui.nsw_focus = 0; audio_play_click();
        } else if (input_pressed(SCE_CTRL_DOWN) && rec_n > 0) {
            g_ui.nsw_focus = 1; audio_play_click();
        } else if (input_accept_pressed() && g_ui.nsw_csel >= 0 && g_ui.nsw_csel < cn) {
            activate_nsw_circle(cats[g_ui.nsw_csel]);
        }
        return;
    }
    if (g_ui.nsw_focus == 1) {
        if (input_pressed(SCE_CTRL_UP)) {
            if (!is_cart) {
                int cats[64], cur_c = 0;
                get_circle_items(cats, 64, &cur_c);
                g_ui.nsw_csel = cur_c;
                g_ui.nsw_focus = 2;
            } else {
                g_ui.nsw_focus = 0;
            }
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_LEFT) && rec_n > 0) {
            g_ui.nsw_rsel--; if (g_ui.nsw_rsel < 1) g_ui.nsw_rsel = rec_n;
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_RIGHT) && rec_n > 0) {
            g_ui.nsw_rsel++; if (g_ui.nsw_rsel > rec_n) g_ui.nsw_rsel = 1;
            audio_play_click();
        } else if (input_accept_pressed()) {
            launch_or_details_rec(g_ui.nsw_rsel, false);
        } else if (input_pressed(SCE_CTRL_TRIANGLE)) {
            launch_or_details_rec(g_ui.nsw_rsel, true);
        }
        return;
    }
    if (input_pressed(SCE_CTRL_DOWN) && !is_cart) {
        int cats[64], cur_c = 0;
        get_circle_items(cats, 64, &cur_c);
        g_ui.nsw_csel = cur_c;
        g_ui.nsw_focus = 2;
        audio_play_click();
        return;
    }
    int rdir = 0;
    if (input_held(SCE_CTRL_LEFT)) rdir = -1;
    else if (input_held(SCE_CTRL_RIGHT)) rdir = 1;
    uint64_t now = sys_get_time_ms();
    bool step = false;
    if (rdir == 0) {
        s_nsw_hold_dir = 0;
    } else if (s_nsw_hold_dir != rdir) {
        s_nsw_hold_dir = rdir;
        s_nsw_hold_t0 = now;
        s_nsw_hold_next = now + 380;
        step = true;
    } else if (now >= s_nsw_hold_next) {
        uint64_t held = now - s_nsw_hold_t0;
        uint64_t iv = held < 1000 ? 140 : (held < 2000 ? 95 : (held < 3000 ? 62 : 40));
        s_nsw_hold_next = now + iv;
        step = true;
    }
    if (step && total > 1) {
        int prev_sel = g_app.selected_index;
        nsw_step_item(rdir, is_cart, total);
        if (g_app.selected_index != prev_sel || (!is_cart && g_ui.nsw_carousel_item == total + 1)) audio_play_click();
        return;
    }
    bool virt_sel = (!is_cart && total >= 1 && g_ui.nsw_carousel_item == total + 1 && g_app.selected_index == total - 1);
    if (input_accept_pressed() && total > 0) {
        if (virt_sel) {
            ui_grid_toggle_layout(false);
        } else {
            if (is_cart) cart_trigger_launch(&def->items[g_app.selected_index]);
            else { audio_play_ps_click(); launcher_launch_game(&def->items[g_app.selected_index]); }
        }
        return;
    }
    if (input_pressed(SCE_CTRL_TRIANGLE) && total > 0 && !virt_sel) {
        audio_play_click();
        g_app.show_menu = 1;
    }
}
