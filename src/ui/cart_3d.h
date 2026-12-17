#ifndef MODERNFLOW_UI_CART_3D_H
#define MODERNFLOW_UI_CART_3D_H

#include "core/types.h"
#include "core/config.h"
#include <vita2d.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CART_MESH_VITA = 0,
    CART_MESH_PSP_UMD = 1,
    CART_MESH_PS1_DISC = 2,
    CART_MESH_GB = 3,
    CART_MESH_GBA = 4,
    CART_MESH_NDS = 5,
    CART_MESH_NES = 6,
    CART_MESH_SNES = 7,
    CART_MESH_N64 = 8,
    CART_MESH_GENESIS = 9,
    CART_MESH_NEOGEO = 10,
    CART_MESH_3DS = 11,
    CART_MESH_GG = 12,
    CART_MESH_SMS = 13,
    CART_MESH_S32X = 14,
    CART_MESH_HUCARD = 15,
    CART_MESH_WSWAN = 16,
    CART_MESH_NGPC = 17,
    CART_MESH_ATARI = 18,
    CART_MESH_COLECO = 19,
    CART_MESH_FLOPPY = 20,
    CART_MESH_SD = 21,
    CART_MESH_MICROSD = 22,
    CART_MESH_COUNT = 23
} CartMeshId;

/* Initialize all 11 3D cartridge/disc meshes (loads .obj if present, else generates beveled 3D shells). */
void cart_3d_init(void);

/* Free all 3D mesh buffers. */
void cart_3d_shutdown(void);

/* Map a ModernFlow app_type to one of the 11 hardware shell formats. */
CartMeshId cart_3d_mesh_for_apptype(int app_type);

/* Returns authentic Socket-style shell RGBA + holographic foil flag for a game/system. */
void cart_3d_default_style(int app_type, const GameEntry *g, float out_rgba[4], bool *out_foil);

#define CART_COLOR_COUNT 17
const char *cart_3d_color_name(int color_idx);
void cart_3d_color_rgb(int color_idx, uint8_t out_rgb[3]);

/* Draw a 3D cartridge/disc centered at (cx, cy) fitting within size_px, with Blinn-Phong + Fresnel lighting. */
void cart_3d_draw(CartMeshId mesh_id, const vita2d_texture *label_tex,
                  float cx, float cy, float size_px,
                  float rot_x, float rot_y, float rot_z,
                  const float shell_rgba[4], bool is_foil, float focus_t,
                  float *obx, float *oby, float *obw, float *obh);

/* Same as cart_3d_draw with optional per-game label crop/pan/zoom adjustment. */
void cart_3d_draw_ex(CartMeshId mesh_id, const vita2d_texture *label_tex,
                     float cx, float cy, float size_px,
                     float rot_x, float rot_y, float rot_z,
                     const float shell_rgba[4], bool is_foil, float focus_t,
                     const CartLabelCrop *crop,
                     float *obx, float *oby, float *obw, float *obh);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_UI_CART_3D_H */
