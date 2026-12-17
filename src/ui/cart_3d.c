#include "ui/cart_3d.h"
#include "ui/cart_25d_contours.h"
#include "core/config.h"
#include "platform/vita_gfx.h"
#include "platform/vita_sys.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    float x, y, z;
} Vec3;

typedef struct {
    Vec3 p[3];
    Vec3 n[3];
    float u[3], v[3];
    uint8_t is_label; /* 0 = Plastic_Shell, 1 = Label_UV */
} CartTri;

typedef struct {
    CartTri *tris;
    int tri_count;
    int tri_cap;
    float norm_scale; /* Scale factor to normalize mesh into ~[-0.5, 0.5] visual box */
    bool is_disc;
    vita2d_texture *front_tex;
    vita2d_texture *back_tex;
    vita2d_texture *plastic_tex[2]; /* [0]=front [1]=back: grey shading, tinted with the chosen color */
    vita2d_texture *metal_tex[2];   /* metal parts only, always drawn untinted */
    vita2d_texture *bottom_tex[3];  /* bottom edge: [0]=art [1]=plastic [2]=metal */
    vita2d_texture *edge_tex;       /* contact slots on the pin edge (SD, microSD, WonderSwan) */
} CartMesh;

typedef struct {
    int idx;
    float z_avg;
    float sx[3], sy[3], sz[3];
    float u[3], v[3];
    unsigned int col[3];
    unsigned int fx_col[3]; /* Specular/fresnel/foil overlay for label */
    bool is_label;
    bool front_facing;
} SortTri;

static CartMesh s_meshes[CART_MESH_COUNT];
static bool s_inited = false;

static const char *const k_mesh_names[CART_MESH_COUNT] = {
    "vita_card",
    "psp_umd",
    "ps1_disc",
    "gb_cart",
    "gba_cart",
    "nds_cart",
    "nes_cart",
    "snes_cart",
    "n64_cart",
    "genesis_cart",
    "neogeo_cart",
    "3ds_cart",
    "gg_cart",
    "sms_cart",
    "s32x_cart",
    "pce_hucard",
    "wswan_cart",
    "ngpc_cart",
    "atari_cart",
    "coleco_cart",
    "floppy_disk",
    "sd_card",
    "micro_sd"
};

static inline Vec3 v3_sub(Vec3 a, Vec3 b) { return (Vec3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vec3 v3_add(Vec3 a, Vec3 b) { return (Vec3){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vec3 v3_cross(Vec3 a, Vec3 b) {
    return (Vec3){
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}
static inline float v3_dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec3 v3_norm(Vec3 v) {
    float l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    if (l < 1e-6f) return (Vec3){0.0f, 0.0f, 1.0f};
    float inv = 1.0f / l;
    return (Vec3){v.x * inv, v.y * inv, v.z * inv};
}
static inline float clamp01(float x) { return (x < 0.0f) ? 0.0f : ((x > 1.0f) ? 1.0f : x); }

static void mesh_push_tri(CartMesh *m, Vec3 p0, Vec3 p1, Vec3 p2,
                          Vec3 n0, Vec3 n1, Vec3 n2,
                          float u0, float v0, float u1, float v1, float u2, float v2,
                          uint8_t is_label) {
    if (m->tri_count >= m->tri_cap) {
        int ncap = (m->tri_cap == 0) ? 128 : (m->tri_cap * 2);
        CartTri *nb = (CartTri *)realloc(m->tris, (size_t)ncap * sizeof(CartTri));
        if (!nb) return;
        m->tris = nb;
        m->tri_cap = ncap;
    }
    CartTri *t = &m->tris[m->tri_count++];
    t->p[0] = p0; t->p[1] = p1; t->p[2] = p2;
    t->n[0] = v3_norm(n0); t->n[1] = v3_norm(n1); t->n[2] = v3_norm(n2);
    t->u[0] = u0; t->v[0] = v0;
    t->u[1] = u1; t->v[1] = v1;
    t->u[2] = u2; t->v[2] = v2;
    t->is_label = is_label;
}

static void mesh_push_flat_quad(CartMesh *m, Vec3 a, Vec3 b, Vec3 c, Vec3 d,
                                float ua, float va, float ub, float vb,
                                float uc, float vc, float ud, float vd,
                                uint8_t is_label) {
    Vec3 n = v3_norm(v3_cross(v3_sub(b, a), v3_sub(c, a)));
    mesh_push_tri(m, a, b, c, n, n, n, ua, va, ub, vb, uc, vc, is_label);
    mesh_push_tri(m, a, c, d, n, n, n, ua, va, uc, vc, ud, vd, is_label);
}

/* Adds a closed, beveled 3D box (12 edge chamfers + 8 corner facets + 6 faces) */
static void mesh_add_beveled_box(CartMesh *m, float cx, float cy, float cz,
                                 float sx, float sy, float sz, float bev) {
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    float bx = fminf(bev, hx * 0.35f);
    float by = fminf(bev, hy * 0.35f);
    float bz = fminf(bev, hz * 0.38f);
    float ix = hx - bx, iy = hy - by, iz = hz - bz;

    /* 6 main faces */
    /* +Z front */
    mesh_push_flat_quad(m,
        (Vec3){cx - ix, cy - iy, cz + hz}, (Vec3){cx + ix, cy - iy, cz + hz},
        (Vec3){cx + ix, cy + iy, cz + hz}, (Vec3){cx - ix, cy + iy, cz + hz},
        0,0, 1,0, 1,1, 0,1, 0);
    /* -Z back */
    mesh_push_flat_quad(m,
        (Vec3){cx + ix, cy - iy, cz - hz}, (Vec3){cx - ix, cy - iy, cz - hz},
        (Vec3){cx - ix, cy + iy, cz - hz}, (Vec3){cx + ix, cy + iy, cz - hz},
        0,0, 1,0, 1,1, 0,1, 0);
    /* -X left */
    mesh_push_flat_quad(m,
        (Vec3){cx - hx, cy - iy, cz - iz}, (Vec3){cx - hx, cy - iy, cz + iz},
        (Vec3){cx - hx, cy + iy, cz + iz}, (Vec3){cx - hx, cy + iy, cz - iz},
        0,0, 1,0, 1,1, 0,1, 0);
    /* +X right */
    mesh_push_flat_quad(m,
        (Vec3){cx + hx, cy - iy, cz + iz}, (Vec3){cx + hx, cy - iy, cz - iz},
        (Vec3){cx + hx, cy + iy, cz - iz}, (Vec3){cx + hx, cy + iy, cz + iz},
        0,0, 1,0, 1,1, 0,1, 0);
    /* +Y top */
    mesh_push_flat_quad(m,
        (Vec3){cx - ix, cy + hy, cz + iz}, (Vec3){cx + ix, cy + hy, cz + iz},
        (Vec3){cx + ix, cy + hy, cz - iz}, (Vec3){cx - ix, cy + hy, cz - iz},
        0,0, 1,0, 1,1, 0,1, 0);
    /* -Y bottom */
    mesh_push_flat_quad(m,
        (Vec3){cx - ix, cy - hy, cz - iz}, (Vec3){cx + ix, cy - hy, cz - iz},
        (Vec3){cx + ix, cy - hy, cz + iz}, (Vec3){cx - ix, cy - hy, cz + iz},
        0,0, 1,0, 1,1, 0,1, 0);

    /* 12 edge bevels */
    /* Front 4 */
    mesh_push_flat_quad(m, (Vec3){cx-ix,cy+iy,cz+hz}, (Vec3){cx+ix,cy+iy,cz+hz}, (Vec3){cx+ix,cy+hy,cz+iz}, (Vec3){cx-ix,cy+hy,cz+iz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx-ix,cy-hy,cz+iz}, (Vec3){cx+ix,cy-hy,cz+iz}, (Vec3){cx+ix,cy-iy,cz+hz}, (Vec3){cx-ix,cy-iy,cz+hz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx-hx,cy-iy,cz+iz}, (Vec3){cx-ix,cy-iy,cz+hz}, (Vec3){cx-ix,cy+iy,cz+hz}, (Vec3){cx-hx,cy+iy,cz+iz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx+ix,cy-iy,cz+hz}, (Vec3){cx+hx,cy-iy,cz+iz}, (Vec3){cx+hx,cy+iy,cz+iz}, (Vec3){cx+ix,cy+iy,cz+hz}, 0,0,1,0,1,1,0,1, 0);
    /* Back 4 */
    mesh_push_flat_quad(m, (Vec3){cx+ix,cy+iy,cz-hz}, (Vec3){cx-ix,cy+iy,cz-hz}, (Vec3){cx-ix,cy+hy,cz-iz}, (Vec3){cx+ix,cy+hy,cz-iz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx+ix,cy-hy,cz-iz}, (Vec3){cx-ix,cy-hy,cz-iz}, (Vec3){cx-ix,cy-iy,cz-hz}, (Vec3){cx+ix,cy-iy,cz-hz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx-ix,cy-iy,cz-hz}, (Vec3){cx-hx,cy-iy,cz-iz}, (Vec3){cx-hx,cy+iy,cz-iz}, (Vec3){cx-ix,cy+iy,cz-hz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx+hx,cy-iy,cz-iz}, (Vec3){cx+ix,cy-iy,cz-hz}, (Vec3){cx+ix,cy+iy,cz-hz}, (Vec3){cx+hx,cy+iy,cz-iz}, 0,0,1,0,1,1,0,1, 0);
    /* Side 4 */
    mesh_push_flat_quad(m, (Vec3){cx-hx,cy+iy,cz+iz}, (Vec3){cx-ix,cy+hy,cz+iz}, (Vec3){cx-ix,cy+hy,cz-iz}, (Vec3){cx-hx,cy+iy,cz-iz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx+ix,cy+hy,cz+iz}, (Vec3){cx+hx,cy+iy,cz+iz}, (Vec3){cx+hx,cy+iy,cz-iz}, (Vec3){cx+ix,cy+hy,cz-iz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx-ix,cy-hy,cz+iz}, (Vec3){cx-hx,cy-iy,cz+iz}, (Vec3){cx-hx,cy-iy,cz-iz}, (Vec3){cx-ix,cy-hy,cz-iz}, 0,0,1,0,1,1,0,1, 0);
    mesh_push_flat_quad(m, (Vec3){cx+hx,cy-iy,cz+iz}, (Vec3){cx+ix,cy-hy,cz+iz}, (Vec3){cx+ix,cy-hy,cz-iz}, (Vec3){cx+hx,cy-iy,cz-iz}, 0,0,1,0,1,1,0,1, 0);

    /* 8 corner triangles */
    for (int sx_s = -1; sx_s <= 1; sx_s += 2) {
        for (int sy_s = -1; sy_s <= 1; sy_s += 2) {
            for (int sz_s = -1; sz_s <= 1; sz_s += 2) {
                Vec3 vx = {cx + sx_s * hx, cy + sy_s * iy, cz + sz_s * iz};
                Vec3 vy = {cx + sx_s * ix, cy + sy_s * hy, cz + sz_s * iz};
                Vec3 vz = {cx + sx_s * ix, cy + sy_s * iy, cz + sz_s * hz};
                Vec3 n = v3_norm((Vec3){(float)sx_s, (float)sy_s, (float)sz_s});
                if (sx_s * sy_s * sz_s > 0) {
                    mesh_push_tri(m, vx, vy, vz, n, n, n, 0,0,0,0,0,0, 0);
                } else {
                    mesh_push_tri(m, vx, vz, vy, n, n, n, 0,0,0,0,0,0, 0);
                }
            }
        }
    }
}

/* Adds a 4x4 subdivided UV-mapped label quad for perspective-accurate sticker rendering */
static void mesh_add_label_quad(CartMesh *m, float lx, float ly, float lz, float lw, float lh) {
    const int N = 4;
    float x0 = lx - lw * 0.5f, y0 = ly - lh * 0.5f;
    Vec3 n = {0.0f, 0.0f, 1.0f};
    for (int j = 0; j < N; j++) {
        float v0 = (float)j / (float)N;
        float v1 = (float)(j + 1) / (float)N;
        float py0 = y0 + (1.0f - v0) * lh;
        float py1 = y0 + (1.0f - v1) * lh;
        for (int i = 0; i < N; i++) {
            float u0 = (float)i / (float)N;
            float u1 = (float)(i + 1) / (float)N;
            float px0 = x0 + u0 * lw;
            float px1 = x0 + u1 * lw;
            Vec3 a = {px0, py1, lz}, b = {px1, py1, lz}, c = {px1, py0, lz}, d = {px0, py0, lz};
            mesh_push_tri(m, a, b, c, n, n, n, u0, v1, u1, v1, u1, v0, 1);
            mesh_push_tri(m, a, c, d, n, n, n, u0, v1, u1, v0, u0, v0, 1);
        }
    }
}

/* Adds a 3D circular optical disc / UMD shell + radial UV-mapped disc label */
static void mesh_build_disc(CartMesh *m, float outer_r, float inner_r, float thick, bool umd_shell) {
    const int SEGS = 28;
    float hz = thick * 0.5f;
    float lbl_z = hz + 0.002f;

    if (umd_shell) {
        /* Outer UMD rounded housing */
        mesh_add_beveled_box(m, 0.0f, 0.0f, 0.0f, outer_r * 2.02f, outer_r * 1.98f, thick, 0.012f);
        lbl_z = hz + 0.002f;
    } else {
        /* Outer & inner cylindrical rims */
        for (int i = 0; i < SEGS; i++) {
            float a0 = (float)i * (2.0f * (float)M_PI / (float)SEGS);
            float a1 = (float)(i + 1) * (2.0f * (float)M_PI / (float)SEGS);
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);

            /* Outer edge */
            Vec3 o00 = {outer_r * c0, outer_r * s0, -hz};
            Vec3 o10 = {outer_r * c1, outer_r * s1, -hz};
            Vec3 o11 = {outer_r * c1, outer_r * s1,  hz};
            Vec3 o01 = {outer_r * c0, outer_r * s0,  hz};
            Vec3 n0 = {c0, s0, 0.0f}, n1 = {c1, s1, 0.0f};
            mesh_push_tri(m, o00, o10, o11, n0, n1, n1, 0,0,0,0,0,0, 0);
            mesh_push_tri(m, o00, o11, o01, n0, n1, n0, 0,0,0,0,0,0, 0);

            /* Back ring */
            Vec3 bi0 = {inner_r * c0, inner_r * s0, -hz};
            Vec3 bi1 = {inner_r * c1, inner_r * s1, -hz};
            Vec3 bn = {0, 0, -1};
            mesh_push_tri(m, bi0, o10, o00, bn, bn, bn, 0,0,0,0,0,0, 0);
            mesh_push_tri(m, bi0, bi1, o10, bn, bn, bn, 0,0,0,0,0,0, 0);

            /* Front plastic collar around spindle */
            float col_r = inner_r * 1.45f;
            Vec3 fi0 = {inner_r * c0, inner_r * s0, hz};
            Vec3 fi1 = {inner_r * c1, inner_r * s1, hz};
            Vec3 fc0 = {col_r * c0, col_r * s0, hz};
            Vec3 fc1 = {col_r * c1, col_r * s1, hz};
            Vec3 fn = {0, 0, 1};
            mesh_push_tri(m, fi0, fc0, fc1, fn, fn, fn, 0,0,0,0,0,0, 0);
            mesh_push_tri(m, fi0, fc1, fi1, fn, fn, fn, 0,0,0,0,0,0, 0);
        }
    }

    /* Front Label_UV radial ring (2 rings x SEGS for clean perspective UV) */
    float r_start = umd_shell ? (inner_r * 1.1f) : (inner_r * 1.45f);
    float r_end   = umd_shell ? (outer_r * 0.84f) : (outer_r * 0.96f);
    float r_mid   = (r_start + r_end) * 0.5f;
    float rs[3]   = { r_start, r_mid, r_end };
    Vec3 fn = {0.0f, 0.0f, 1.0f};
    for (int ring = 0; ring < 2; ring++) {
        float ra = rs[ring], rb = rs[ring + 1];
        for (int i = 0; i < SEGS; i++) {
            float a0 = (float)i * (2.0f * (float)M_PI / (float)SEGS);
            float a1 = (float)(i + 1) * (2.0f * (float)M_PI / (float)SEGS);
            float c0 = cosf(a0), s0 = sinf(a0);
            float c1 = cosf(a1), s1 = sinf(a1);
            Vec3 p00 = {ra * c0, ra * s0, lbl_z}, p01 = {ra * c1, ra * s1, lbl_z};
            Vec3 p10 = {rb * c0, rb * s0, lbl_z}, p11 = {rb * c1, rb * s1, lbl_z};
            float u00 = 0.5f + 0.5f * (ra / r_end) * c0, v00 = 0.5f - 0.5f * (ra / r_end) * s0;
            float u01 = 0.5f + 0.5f * (ra / r_end) * c1, v01 = 0.5f - 0.5f * (ra / r_end) * s1;
            float u10 = 0.5f + 0.5f * (rb / r_end) * c0, v10 = 0.5f - 0.5f * (rb / r_end) * s0;
            float u11 = 0.5f + 0.5f * (rb / r_end) * c1, v11 = 0.5f - 0.5f * (rb / r_end) * s1;
            mesh_push_tri(m, p00, p10, p11, fn, fn, fn, u00, v00, u10, v10, u11, v11, 1);
            mesh_push_tri(m, p00, p11, p01, fn, fn, fn, u00, v00, u11, v11, u01, v01, 1);
        }
    }
    m->is_disc = true;
}

static void mesh_compute_norm_scale(CartMesh *m) {
    if (!m || m->tri_count == 0) { m->norm_scale = 1.0f; return; }
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (int i = 0; i < m->tri_count; i++) {
        for (int k = 0; k < 3; k++) {
            Vec3 p = m->tris[i].p[k];
            if (p.x < minx) minx = p.x;
            if (p.x > maxx) maxx = p.x;
            if (p.y < miny) miny = p.y;
            if (p.y > maxy) maxy = p.y;
        }
    }
    float span = fmaxf(maxx - minx, maxy - miny);
    m->norm_scale = (span > 1e-4f) ? (1.0f / span) : 1.0f;
}

/* Lightweight .obj loader supporting v, vt, vn, f, and usemtl Plastic_Shell / Label_UV */
static bool load_obj_mesh(const char *path, CartMesh *m) {
    size_t sz = 0;
    char *buf = (char *)sys_read_file_all(path, &sz);
    if (!buf || sz == 0) { free(buf); return false; }

    Vec3 *pos = NULL; int n_pos = 0, cap_pos = 0;
    Vec3 *nrm = NULL; int n_nrm = 0, cap_nrm = 0;
    float *uv = NULL; int n_uv  = 0, cap_uv  = 0;
    uint8_t cur_label = 0;

    char *p = buf;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        while (*p == ' ' || *p == '\t' || *p == '\r') p++;

        if (strncmp(p, "v ", 2) == 0) {
            float x = 0, y = 0, z = 0;
            if (sscanf(p + 2, "%f %f %f", &x, &y, &z) == 3) {
                if (n_pos >= cap_pos) { cap_pos = cap_pos ? cap_pos * 2 : 256; pos = (Vec3 *)realloc(pos, (size_t)cap_pos * sizeof(Vec3)); }
                pos[n_pos++] = (Vec3){x, y, z};
            }
        } else if (strncmp(p, "vn ", 3) == 0) {
            float x = 0, y = 0, z = 1;
            if (sscanf(p + 3, "%f %f %f", &x, &y, &z) == 3) {
                if (n_nrm >= cap_nrm) { cap_nrm = cap_nrm ? cap_nrm * 2 : 256; nrm = (Vec3 *)realloc(nrm, (size_t)cap_nrm * sizeof(Vec3)); }
                nrm[n_nrm++] = v3_norm((Vec3){x, y, z});
            }
        } else if (strncmp(p, "vt ", 3) == 0) {
            float u = 0, v = 0;
            if (sscanf(p + 3, "%f %f", &u, &v) >= 2) {
                if (n_uv >= cap_uv) { cap_uv = cap_uv ? cap_uv * 2 : 256; uv = (float *)realloc(uv, (size_t)cap_uv * 2 * sizeof(float)); }
                uv[n_uv * 2 + 0] = u;
                uv[n_uv * 2 + 1] = 1.0f - v;
            }
        } else if (strncmp(p, "usemtl ", 7) == 0) {
            cur_label = (strstr(p + 7, "Label") != NULL) ? 1 : 0;
        } else if (strncmp(p, "f ", 2) == 0) {
            int vi[8] = {0}, ti[8] = {0}, ni[8] = {0}, vc = 0;
            char *tok = p + 2;
            while (*tok && vc < 8) {
                while (*tok == ' ' || *tok == '\t') tok++;
                if (!*tok || *tok == '\r') break;
                int v_i = 0, t_i = 0, n_i = 0;
                v_i = atoi(tok);
                char *sl1 = strchr(tok, '/');
                char *sp  = strpbrk(tok, " \t\r");
                if (sl1 && (!sp || sl1 < sp)) {
                    if (sl1[1] != '/') t_i = atoi(sl1 + 1);
                    char *sl2 = strchr(sl1 + 1, '/');
                    if (sl2 && (!sp || sl2 < sp)) n_i = atoi(sl2 + 1);
                }
                vi[vc] = v_i; ti[vc] = t_i; ni[vc] = n_i; vc++;
                if (!sp) break;
                tok = sp;
            }
            for (int k = 1; k + 1 < vc; k++) {
                int ids[3] = {0, k, k + 1};
                Vec3 tp[3], tn[3];
                float tu[3] = {0}, tv[3] = {0};
                bool valid = true;
                for (int c = 0; c < 3; c++) {
                    int idx = vi[ids[c]];
                    if (idx < 0) idx = n_pos + idx + 1;
                    if (idx < 1 || idx > n_pos) { valid = false; break; }
                    tp[c] = pos[idx - 1];
                    int tidx = ti[ids[c]];
                    if (tidx < 0) tidx = n_uv + tidx + 1;
                    if (tidx >= 1 && tidx <= n_uv) { tu[c] = uv[(tidx - 1) * 2]; tv[c] = uv[(tidx - 1) * 2 + 1]; }
                    int nidx = ni[ids[c]];
                    if (nidx < 0) nidx = n_nrm + nidx + 1;
                    tn[c] = (nidx >= 1 && nidx <= n_nrm) ? nrm[nidx - 1] : (Vec3){0,0,1};
                }
                if (valid) {
                    if (ni[0] == 0) {
                        Vec3 fn = v3_norm(v3_cross(v3_sub(tp[1], tp[0]), v3_sub(tp[2], tp[0])));
                        tn[0] = tn[1] = tn[2] = fn;
                    }
                    mesh_push_tri(m, tp[0], tp[1], tp[2], tn[0], tn[1], tn[2], tu[0], tv[0], tu[1], tv[1], tu[2], tv[2], cur_label);
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }

    free(pos); free(nrm); free(uv); free(buf);
    if (m->tri_count > 0) {
        mesh_compute_norm_scale(m);
        return true;
    }
    return false;
}

static void build_procedural_mesh(CartMeshId id, CartMesh *m) {
    switch (id) {
    case CART_MESH_VITA:
        /* 22 x 31 x 2.4 mm (normalized 1 unit = 100mm) + top lip + label */
        mesh_add_beveled_box(m, 0.0f, 0.0f, 0.0f, 0.22f, 0.31f, 0.028f, 0.010f);
        mesh_add_beveled_box(m, 0.0f, 0.145f, 0.005f, 0.20f, 0.020f, 0.024f, 0.005f);
        mesh_add_label_quad(m, 0.0f, -0.015f, 0.015f, 0.180f, 0.230f);
        break;
    case CART_MESH_PSP_UMD:
        mesh_build_disc(m, 0.32f, 0.065f, 0.044f, true);
        break;
    case CART_MESH_PS1_DISC:
        mesh_build_disc(m, 0.60f, 0.085f, 0.018f, false);
        break;
    case CART_MESH_GB:
        /* 57 x 65 x 8.0 mm + top grip ribs + recessed label */
        mesh_add_beveled_box(m, 0.0f, 0.0f, 0.0f, 0.57f, 0.65f, 0.080f, 0.022f);
        for (int r = 0; r < 3; r++) {
            mesh_add_beveled_box(m, 0.0f, 0.23f + (float)r * 0.028f, 0.020f, 0.46f, 0.014f, 0.054f, 0.004f);
        }
        mesh_add_label_quad(m, 0.0f, -0.065f, 0.042f, 0.43f, 0.39f);
        break;
    case CART_MESH_GBA:
        /* 60 x 34.5 x 8.0 mm + flared top grip */
        mesh_add_beveled_box(m, 0.0f, -0.015f, 0.0f, 0.60f, 0.32f, 0.080f, 0.020f);
        mesh_add_beveled_box(m, 0.0f, 0.145f, 0.004f, 0.63f, 0.055f, 0.094f, 0.015f);
        mesh_add_label_quad(m, 0.0f, -0.015f, 0.042f, 0.44f, 0.22f);
        break;
    case CART_MESH_NDS:
        /* 33 x 35 x 3.8 mm */
        mesh_add_beveled_box(m, 0.0f, 0.0f, 0.0f, 0.33f, 0.35f, 0.042f, 0.014f);
        mesh_add_beveled_box(m, 0.0f, 0.155f, 0.004f, 0.31f, 0.032f, 0.046f, 0.006f);
        mesh_add_label_quad(m, 0.0f, -0.025f, 0.022f, 0.25f, 0.23f);
        break;
    case CART_MESH_NES:
        /* 120 x 133 x 17 mm + classic stepped grip */
        mesh_add_beveled_box(m, 0.0f, 0.0f, 0.0f, 1.20f, 1.33f, 0.170f, 0.035f);
        mesh_add_beveled_box(m, -0.35f, 0.56f, 0.025f, 0.42f, 0.14f, 0.175f, 0.015f);
        mesh_add_label_quad(m, 0.12f, -0.05f, 0.088f, 0.68f, 1.02f);
        break;
    case CART_MESH_SNES:
        /* 135 x 85 x 20 mm */
        mesh_add_beveled_box(m, 0.0f, 0.0f, 0.0f, 1.35f, 0.85f, 0.200f, 0.040f);
        mesh_add_beveled_box(m, 0.0f, 0.36f, 0.025f, 1.26f, 0.10f, 0.195f, 0.020f);
        mesh_add_label_quad(m, 0.0f, -0.04f, 0.103f, 0.92f, 0.54f);
        break;
    case CART_MESH_N64:
        /* 115 x 74 x 18 mm + top arch crown */
        mesh_add_beveled_box(m, 0.0f, -0.04f, 0.0f, 1.15f, 0.66f, 0.180f, 0.040f);
        mesh_add_beveled_box(m, 0.0f, 0.31f, 0.0f, 0.96f, 0.12f, 0.165f, 0.035f);
        mesh_add_label_quad(m, 0.0f, -0.02f, 0.093f, 0.66f, 0.44f);
        break;
    case CART_MESH_GENESIS:
        /* 109 x 70 x 17 mm + rounded top cap */
        mesh_add_beveled_box(m, 0.0f, -0.03f, 0.0f, 1.09f, 0.64f, 0.170f, 0.042f);
        mesh_add_beveled_box(m, 0.0f, 0.30f, 0.0f, 0.92f, 0.10f, 0.155f, 0.035f);
        mesh_add_label_quad(m, 0.0f, -0.02f, 0.088f, 0.72f, 0.44f);
        break;
    case CART_MESH_NEOGEO:
    default:
        /* 135 x 188 x 32 mm */
        mesh_add_beveled_box(m, 0.0f, 0.0f, 0.0f, 1.35f, 1.88f, 0.320f, 0.055f);
        mesh_add_label_quad(m, 0.0f, 0.0f, 0.163f, 1.05f, 1.48f);
        break;
    }
    mesh_compute_norm_scale(m);
}

/* All cartridge art ships as one file (cart_25d.pak) so the VPK installs fast.
 * Entry: u8 name length, name, u32 size, PNG data. */
static uint8_t *s_pak;
static size_t s_pak_size;

static vita2d_texture *cart_img(const char *name) {
    size_t len = strlen(name), o = 0;
    while (s_pak && o < s_pak_size) {
        size_t n = s_pak[o++];
        const uint8_t *nm = s_pak + o;
        uint32_t sz;
        memcpy(&sz, nm + n, 4);
        o += n + 4;
        if (n == len && !memcmp(nm, name, n)) return gfx_load_image_mem(s_pak + o, sz);
        o += sz;
    }
    return NULL;
}

void cart_3d_init(void) {
    if (s_inited) return;
    s_inited = true;
    memset(s_meshes, 0, sizeof(s_meshes));

    s_pak = (uint8_t *)sys_read_file_all("app0:/cart_25d.pak", &s_pak_size);
    for (int i = 0; i < CART_MESH_COUNT; i++) {
        char p1[256], p2[256], p3[256];
        snprintf(p1, sizeof(p1), "ux0:/data/ModernFlow/meshes/%s.obj", k_mesh_names[i]);
        snprintf(p2, sizeof(p2), "app0:/meshes/%s.obj", k_mesh_names[i]);
        snprintf(p3, sizeof(p3), "app0:/assets/meshes/%s.obj", k_mesh_names[i]);
        bool loaded = load_obj_mesh(p1, &s_meshes[i]);
        if (!loaded) loaded = load_obj_mesh(p2, &s_meshes[i]);
        if (!loaded) loaded = load_obj_mesh(p3, &s_meshes[i]);
        if (!loaded) {
            build_procedural_mesh((CartMeshId)i, &s_meshes[i]);
        } else {
            s_meshes[i].is_disc = (i == CART_MESH_PS1_DISC || i == CART_MESH_PSP_UMD);
        }

        /* Optional 2.5D photorealistic front/back PNGs (with fake extruded 3D sides) */
        snprintf(p1, sizeof(p1), "ux0:/data/ModernFlow/cart_25d/%s_front.png", k_mesh_names[i]);
        snprintf(p2, sizeof(p2), "app0:/cart_25d/%s_front.png", k_mesh_names[i]);
        s_meshes[i].front_tex = gfx_load_image(p1);
        if (!s_meshes[i].front_tex) s_meshes[i].front_tex = cart_img(p2 + 15);

        snprintf(p1, sizeof(p1), "ux0:/data/ModernFlow/cart_25d/%s_back.png", k_mesh_names[i]);
        snprintf(p2, sizeof(p2), "app0:/cart_25d/%s_back.png", k_mesh_names[i]);
        s_meshes[i].back_tex = gfx_load_image(p1);
        if (!s_meshes[i].back_tex) s_meshes[i].back_tex = cart_img(p2 + 15);

        for (int sd = 0; sd < 2; sd++) {
            const char *side = sd ? "back" : "front";
            snprintf(p2, sizeof(p2), "app0:/cart_25d/%s_%s_plastic.png", k_mesh_names[i], side);
            s_meshes[i].plastic_tex[sd] = cart_img(p2 + 15);
            snprintf(p2, sizeof(p2), "app0:/cart_25d/%s_%s_metal.png", k_mesh_names[i], side);
            s_meshes[i].metal_tex[sd] = cart_img(p2 + 15);
        }
        snprintf(p2, sizeof(p2), "%s_edge.png", k_mesh_names[i]);
        s_meshes[i].edge_tex = cart_img(p2);
        static const char *const k_bottom[3] = { "", "_plastic", "_metal" };
        for (int k = 0; k < 3; k++) {
            snprintf(p2, sizeof(p2), "app0:/cart_25d/%s_bottom%s.png", k_mesh_names[i], k_bottom[k]);
            s_meshes[i].bottom_tex[k] = cart_img(p2 + 15);
        }
    }
    free(s_pak);
    s_pak = NULL;
}

void cart_3d_shutdown(void) {
    for (int i = 0; i < CART_MESH_COUNT; i++) {
        free(s_meshes[i].tris);
        s_meshes[i].tris = NULL;
        s_meshes[i].tri_count = 0;
        s_meshes[i].tri_cap = 0;
        for (int sd = 0; sd < 2; sd++) {
            if (s_meshes[i].plastic_tex[sd]) { vita2d_free_texture(s_meshes[i].plastic_tex[sd]); s_meshes[i].plastic_tex[sd] = NULL; }
            if (s_meshes[i].metal_tex[sd])   { vita2d_free_texture(s_meshes[i].metal_tex[sd]);   s_meshes[i].metal_tex[sd] = NULL; }
        }
        for (int k = 0; k < 3; k++) {
            if (s_meshes[i].bottom_tex[k]) { vita2d_free_texture(s_meshes[i].bottom_tex[k]); s_meshes[i].bottom_tex[k] = NULL; }
        }
        if (s_meshes[i].edge_tex) { vita2d_free_texture(s_meshes[i].edge_tex); s_meshes[i].edge_tex = NULL; }
        if (s_meshes[i].front_tex) { vita2d_free_texture(s_meshes[i].front_tex); s_meshes[i].front_tex = NULL; }
        if (s_meshes[i].back_tex)  { vita2d_free_texture(s_meshes[i].back_tex);  s_meshes[i].back_tex  = NULL; }
    }
    s_inited = false;
}

CartMeshId cart_3d_mesh_for_apptype(int app_type) {
    switch (app_type) {
        case 2:  return CART_MESH_PSP_UMD;
        case 3:
        case 11:
        case 12:
        case 18:
        case 20: return CART_MESH_PS1_DISC;
        case 5:  return CART_MESH_N64;
        case 6:  return CART_MESH_SNES;
        case 7:  return CART_MESH_NES;
        case 8:  return CART_MESH_GBA;
        case 9:
        case 10: return CART_MESH_GB;
        case 13: return CART_MESH_S32X;
        case 14: return CART_MESH_GENESIS;
        case 15: return CART_MESH_SMS;
        case 16: return CART_MESH_GG;
        case 17:
        case 19: return CART_MESH_HUCARD;
        case 21:
        case 22:
        case 25:
        case 26:
        case 27:
        case 40:
        case 44:
        case 45: return CART_MESH_FLOPPY;
        case 23:
        case 24: return CART_MESH_WSWAN;
        case 28:
        case 29:
        case 30:
        case 31:
        case 33: return CART_MESH_ATARI;
        case 32: return CART_MESH_COLECO;
        case 34:
        case 35:
        case 36: return CART_MESH_SD;
        case 37: return CART_MESH_NEOGEO;
        case 38: return CART_MESH_NGPC;
        case 41:
        case 46: return CART_MESH_MICROSD;
        case 43: return CART_MESH_NDS;
        case 47: return CART_MESH_3DS;
        case 0:
        case 1:
        case 39:
        case 42:
        default: return CART_MESH_VITA;
    }
}

void cart_3d_default_style(int app_type, const GameEntry *g, float out_rgba[4], bool *out_foil) {
    float r = 0.14f, gr = 0.17f, b = 0.24f, a = 1.0f;
    switch (app_type) {
        case 0:  r = 0.22f; gr = 0.24f; b = 0.30f; a = 1.00f; break; /* Homebrew */
        case 1:  r = 0.10f; gr = 0.15f; b = 0.26f; a = 1.00f; break; /* PS Vita */
        case 2:  r = 0.84f; gr = 0.86f; b = 0.90f; a = 0.88f; break; /* PSP UMD */
        case 3:  r = 0.72f; gr = 0.74f; b = 0.80f; a = 1.00f; break; /* PS1 Disc */
        case 5:  r = 0.18f; gr = 0.48f; b = 0.78f; a = 0.80f; break; /* N64 Funtastic Ice */
        case 6:  r = 0.62f; gr = 0.62f; b = 0.66f; a = 1.00f; break; /* SNES */
        case 7:  r = 0.56f; gr = 0.57f; b = 0.60f; a = 1.00f; break; /* NES */
        case 8:  r = 0.16f; gr = 0.56f; b = 0.38f; a = 0.80f; break; /* GBA Translucent Emerald */
        case 9:  r = 0.42f; gr = 0.24f; b = 0.72f; a = 0.76f; break; /* GBC Atomic Purple */
        case 10: r = 0.68f; gr = 0.69f; b = 0.67f; a = 1.00f; break; /* GB Classic Grey */
        case 14: r = 0.13f; gr = 0.13f; b = 0.16f; a = 1.00f; break; /* Genesis */
        case 43: r = 0.20f; gr = 0.21f; b = 0.25f; a = 1.00f; break; /* NDS */
        case 47: r = 0.85f; gr = 0.86f; b = 0.88f; a = 1.00f; break; /* 3DS */
        default: r = 0.16f; gr = 0.18f; b = 0.24f; a = 1.00f; break;
    }
    out_rgba[0] = r; out_rgba[1] = gr; out_rgba[2] = b; out_rgba[3] = a;
    int cidx = g ? config_cart_color_get(g) : 0;
    if (cidx >= 1 && cidx < CART_COLOR_COUNT) {
        uint8_t rgb[3];
        cart_3d_color_rgb(cidx, rgb);
        out_rgba[0] = (float)rgb[0] / 255.0f;
        out_rgba[1] = (float)rgb[1] / 255.0f;
        out_rgba[2] = (float)rgb[2] / 255.0f;
        /* Sentinel >= 1.5f signals custom per-game cartridge color override */
        out_rgba[3] = 2.0f + ((cidx >= 5 && cidx <= 9) ? 0.85f : 1.0f);
    }
    if (out_foil) *out_foil = (g && g->is_favourite != 0);
}

typedef struct {
    const char *name;
    uint8_t rgb[3];
} CartColorPreset;

static const CartColorPreset k_cart_colors[CART_COLOR_COUNT] = {
    { "Default",                   { 0x00, 0x00, 0x00 } },
    { "Matte Black",               { 0x18, 0x18, 0x1A } },
    { "Charcoal / Dark Gray",      { 0x2D, 0x2E, 0x32 } },
    { "Classic Light Gray",        { 0xB5, 0xB7, 0xB4 } },
    { "Off-White / Cream",         { 0xE8, 0xE4, 0xD8 } },
    { "Translucent Ruby Red",      { 0xA6, 0x1C, 0x24 } },
    { "Translucent Sapphire Blue", { 0x1B, 0x4B, 0x8A } },
    { "Translucent Emerald Green", { 0x1E, 0x7B, 0x46 } },
    { "Translucent Atomic Purple", { 0x5E, 0x3A, 0x8C } },
    { "Translucent Ice / Clear",   { 0xC8, 0xDC, 0xE6 } },
    { "Opaque Orange-Red",         { 0xD9, 0x4E, 0x28 } },
    { "Opaque Lime Green",         { 0x6A, 0xB0, 0x23 } },
    { "Bright Yellow",             { 0xE5, 0xB8, 0x18 } },
    { "Metallic Gold",             { 0xC5, 0xA0, 0x3F } },
    { "Teal / Turquoise",          { 0x1F, 0x8A, 0x8C } },
    { "Amiga Floppy Blue",         { 0x2B, 0x5B, 0x9E } },
    { "SD Card Blue",              { 0x1A, 0x56, 0x94 } }
};

const char *cart_3d_color_name(int color_idx) {
    if (color_idx < 0 || color_idx >= CART_COLOR_COUNT) return k_cart_colors[0].name;
    return k_cart_colors[color_idx].name;
}

void cart_3d_color_rgb(int color_idx, uint8_t out_rgb[3]) {
    if (!out_rgb) return;
    if (color_idx < 0 || color_idx >= CART_COLOR_COUNT) color_idx = 0;
    out_rgb[0] = k_cart_colors[color_idx].rgb[0];
    out_rgb[1] = k_cart_colors[color_idx].rgb[1];
    out_rgb[2] = k_cart_colors[color_idx].rgb[2];
}

static int cmp_sort_tri(const void *pa, const void *pb) {
    const SortTri *a = (const SortTri *)pa;
    const SortTri *b = (const SortTri *)pb;
    /* Draw Plastic_Shell before Label_UV so recessed/coplanar sticker decals never Z-fight */
    if (a->is_label != b->is_label) return a->is_label ? 1 : -1;
    /* Larger z_avg is farther from camera -> draw first */
    if (a->z_avg > b->z_avg) return -1;
    if (a->z_avg < b->z_avg) return 1;
    return 0;
}

static Vec3 rot_xyz(Vec3 p, float rx, float ry, float rz) {
    float cz = cosf(rz), sz = sinf(rz);
    float x1 = p.x * cz - p.y * sz;
    float y1 = p.x * sz + p.y * cz;
    float z1 = p.z;

    float cy = cosf(ry), sy = sinf(ry);
    float x2 = x1 * cy + z1 * sy;
    float y2 = y1;
    float z2 = -x1 * sy + z1 * cy;

    float cx = cosf(rx), sx = sinf(rx);
    float x3 = x2;
    float y3 = y2 * cx - z2 * sx;
    float z3 = y2 * sx + z2 * cx;
    return (Vec3){x3, y3, z3};
}

typedef struct {
    float hz;
    float side_rgb[3];
    uint8_t shape;    /* 0=rect, 1=curved top arch, 2=D-arch (UMD), 3=circle (disc) */
    bool is_disc_lbl;
    float lx0, ly0, lx1, ly1; /* Normalized [-1..1] of hw/hh for rect label, or r_in/r_out for disc */
} Cart25dSpec;

static const Cart25dSpec k_25d_specs[CART_MESH_COUNT] = {
    /* VITA */     { 0.022f, {0.16f, 0.17f, 0.19f}, 1, false, -0.859f, -0.734f, 0.859f,  0.828f },
    /* PSP_UMD */  { 0.026f, {0.90f, 0.91f, 0.92f}, 2, true,   0.440f,  0.908f, 0.000f,  0.014f },
    /* PS1_DISC */ { 0.006f, {0.74f, 0.76f, 0.80f}, 3, true,   0.31f,   0.97f,  0.00f,   0.00f },
    /* GB */       { 0.044f, {0.56f, 0.57f, 0.58f}, 0, false, -0.773f, -0.797f, 0.773f,  0.422f },
    /* GBA */      { 0.046f, {0.22f, 0.24f, 0.26f}, 0, false, -0.750f, -0.764f, 0.727f,  0.528f },
    /* NDS */      { 0.032f, {0.20f, 0.22f, 0.24f}, 0, false, -0.820f, -0.742f, 0.804f,  0.875f },
    /* NES */      { 0.044f, {0.52f, 0.53f, 0.55f}, 0, false, -0.198f, -0.375f, 0.724f,  0.992f },
    /* SNES */     { 0.050f, {0.56f, 0.57f, 0.59f}, 0, false, -0.617f,  0.126f, 0.617f,  0.940f },
    /* N64 */      { 0.052f, {0.55f, 0.56f, 0.58f}, 1, false, -0.492f, -0.822f, 0.500f,  0.834f },
    /* GENESIS */  { 0.052f, {0.14f, 0.15f, 0.17f}, 1, false, -0.703f, -0.741f, 0.703f,  0.926f },
    /* NEOGEO */   { 0.058f, {0.13f, 0.14f, 0.16f}, 0, false, -0.492f,  0.095f, 0.508f,  0.958f },
    /* 3DS */      { 0.032f, {0.86f, 0.87f, 0.88f}, 0, false, -0.820f, -0.741f, 0.711f,  0.890f },
    /* GG */       { 0.044f, {0.20f, 0.22f, 0.24f}, 0, false, -0.852f, -0.535f, 0.844f,  0.623f },
    /* SMS */      { 0.046f, {0.14f, 0.15f, 0.17f}, 0, false, -0.930f, -0.938f, 0.930f,  0.284f },
    /* S32X */     { 0.050f, {0.14f, 0.15f, 0.17f}, 0, false, -0.719f, -0.383f, 0.711f,  0.815f },
    /* HUCARD */   { 0.016f, {0.86f, 0.87f, 0.86f}, 0, false, -0.877f, -0.797f, 0.865f,  0.164f },
    /* WSWAN */    { 0.036f, {0.76f, 0.79f, 0.78f}, 0, false, -0.860f, -0.380f, 0.860f,  0.660f },
    /* NGPC */     { 0.042f, {0.20f, 0.22f, 0.24f}, 0, false, -0.828f, -0.459f, 0.828f,  0.546f },
    /* ATARI */    { 0.052f, {0.14f, 0.15f, 0.17f}, 0, false, -0.789f, -0.527f, 0.781f,  0.859f },
    /* COLECO */   { 0.048f, {0.17f, 0.18f, 0.20f}, 0, false, -0.938f, -0.906f, 0.930f,  0.150f },
    /* FLOPPY */   { 0.024f, {0.86f, 0.87f, 0.88f}, 0, false, -0.812f, -0.180f, 0.796f,  0.984f },
    /* SD */       { 0.018f, {0.15f, 0.16f, 0.18f}, 0, false, -0.877f, -0.867f, 0.867f,  0.789f },
    /* MICROSD */  { 0.012f, {0.15f, 0.16f, 0.18f}, 0, false, -0.873f, -0.664f, 0.672f,  0.867f }
};

/* Real-life width and thickness in mm (approximate), same order as CartMeshId */
static const struct { float width, thick; } k_cart_mm[CART_MESH_COUNT] = {
    { 22.0f, 2.0f },   { 64.0f, 4.2f },   { 120.0f, 1.2f },  { 57.0f, 7.8f },   /* Vita, UMD, PS1, GB */
    { 57.0f, 7.6f },   { 33.0f, 3.8f },   { 120.0f, 17.0f }, { 135.85f, 19.7f }, /* GBA, DS, NES, SNES */
    { 116.0f, 18.5f }, { 109.0f, 17.0f }, { 190.5f, 31.75f }, { 33.0f, 3.8f },   /* N64, Genesis, Neo Geo, 3DS */
    { 66.0f, 10.0f },  { 108.0f, 16.0f }, { 72.0f, 16.0f }, { 53.0f, 2.0f },   /* GG, SMS, 32X, HuCard */
    { 66.0f, 6.0f },   { 53.0f, 9.0f },   { 82.0f, 20.0f }, { 81.0f, 19.0f },  /* WSwan, NGPC, Atari, Coleco */
    { 90.0f, 3.3f },   { 24.0f, 2.1f },   { 11.0f, 1.0f }                       /* Floppy, SD, microSD */
};

/* Median colour of each face art's side edges (r,g,b) and of its grey plastic layer, same order as CartMeshId */
static const float k_wall_rgb[CART_MESH_COUNT][4] = {
    { 0.216f, 0.216f, 0.216f, 0.910f },  /* vita_card */
    { 0.910f, 0.910f, 0.906f, 0.902f },  /* psp_umd */
    { 0.941f, 0.941f, 0.941f, 0.898f },  /* ps1_disc */
    { 0.553f, 0.545f, 0.549f, 0.902f },  /* gb_cart */
    { 0.255f, 0.275f, 0.278f, 0.906f },  /* gba_cart */
    { 0.247f, 0.267f, 0.275f, 0.906f },  /* nds_cart */
    { 0.494f, 0.498f, 0.506f, 0.902f },  /* nes_cart */
    { 0.600f, 0.612f, 0.631f, 0.902f },  /* snes_cart */
    { 0.557f, 0.569f, 0.584f, 0.875f },  /* n64_cart */
    { 0.165f, 0.173f, 0.180f, 0.902f },  /* genesis_cart */
    { 0.165f, 0.169f, 0.176f, 0.902f },  /* neogeo_cart */
    { 0.831f, 0.839f, 0.827f, 0.820f },  /* 3ds_cart */
    { 0.220f, 0.235f, 0.247f, 0.906f },  /* gg_cart */
    { 0.161f, 0.173f, 0.176f, 0.902f },  /* sms_cart */
    { 0.165f, 0.169f, 0.176f, 0.906f },  /* s32x_cart */
    { 0.827f, 0.831f, 0.820f, 0.878f },  /* pce_hucard */
    { 0.667f, 0.706f, 0.682f, 0.914f },  /* wswan_cart */
    { 0.212f, 0.227f, 0.243f, 0.906f },  /* ngpc_cart */
    { 0.169f, 0.176f, 0.169f, 0.906f },  /* atari_cart */
    { 0.161f, 0.169f, 0.176f, 0.902f },  /* coleco_cart */
    { 0.867f, 0.878f, 0.886f, 0.898f },  /* floppy_disk */
    { 0.200f, 0.200f, 0.200f, 0.875f },  /* sd_card */
    { 0.165f, 0.169f, 0.176f, 0.902f },  /* micro_sd */
};

#include "cart_wall_lines.h"

/* vita-elf-create needs free space at the end of the code segment; this pushes it past the 64K boundary it was stuck on */
__attribute__((used)) const unsigned char g_sce_data_pad[8192] = { 1 };

static void apply_label_uv(float u, float v, float tex_aspect, float cutout_aspect,
                           const CartLabelCrop *crop, float *ou, float *ov) {
    float cu = u - 0.5f;
    float cv = v - 0.5f;
    if (crop) {
        if (crop->fit_fill && tex_aspect > 0.01f && cutout_aspect > 0.01f) {
            float r = tex_aspect / cutout_aspect;
            if (r > 1.0f) cu /= r;
            else if (r < 1.0f) cv *= r;
        }
        float z = (crop->zoom > 0.05f) ? crop->zoom : 1.0f;
        cu /= z;
        cv /= z;
        cu += crop->off_x;
        cv += crop->off_y;
    }
    *ou = 0.5f + cu;
    *ov = 0.5f + cv;
}

static void cart_25d_draw(CartMeshId mesh_id, const CartMesh *m, const vita2d_texture *label_tex,
                          float cx, float cy, float size_px,
                          float rot_x, float rot_y, float rot_z,
                          const float shell_rgba[4], bool is_foil, float focus_t,
                          const CartLabelCrop *crop,
                          float *obx, float *oby, float *obw, float *obh) {
    const Cart25dSpec *sp = &k_25d_specs[mesh_id];
    float alpha = clamp01(focus_t);
    uint8_t a255 = (uint8_t)(alpha * 255.0f + 0.5f);
    unsigned int white_a = gfx_rgba(255, 255, 255, a255);
    bool custom_col = (shell_rgba && shell_rgba[3] >= 1.5f);
    float s_rgb[3] = {
        custom_col ? shell_rgba[0] : sp->side_rgb[0],
        custom_col ? shell_rgba[1] : sp->side_rgb[1],
        custom_col ? shell_rgba[2] : sp->side_rgb[2]
    };
    int fw = (int)vita2d_texture_get_width(m->front_tex);
    int fh = (int)vita2d_texture_get_height(m->front_tex);
    float aspect = (fw > 0 && fh > 0) ? ((float)fw / (float)fh) : 0.715f;
    float hw = (aspect >= 1.0f) ? 0.5f : (0.5f * aspect);
    float hh = (aspect >= 1.0f) ? (0.5f / aspect) : 0.5f;
    float hz = sp->hz;
    /* Depth = real thickness / real width, so every cartridge is in true proportion */
    hz = hw * k_cart_mm[mesh_id].thick / k_cart_mm[mesh_id].width;

    float cam_dist = 2.65f;
    float proj_scale = size_px * 0.88f * cam_dist;
    Vec3 L = v3_norm((Vec3){0.40f, 0.80f, 0.60f});
    Vec3 cam_pos = {0.0f, 0.0f, cam_dist};

    float minx = cx, maxx = cx, miny = cy, maxy = cy;
    bool has_bounds = false;

    #define PROJ_PT(px3, py3, pz3, sx_out, sy_out) do { \
        Vec3 wp_ = rot_xyz((Vec3){(px3), (py3), (pz3)}, rot_x, rot_y, rot_z); \
        float zc_ = cam_dist - wp_.z; if (zc_ < 0.2f) zc_ = 0.2f; \
        (sx_out) = cx + wp_.x * proj_scale / zc_; \
        (sy_out) = cy - wp_.y * proj_scale / zc_; \
        if (!has_bounds) { minx = maxx = (sx_out); miny = maxy = (sy_out); has_bounds = true; } \
        else { \
            if ((sx_out) < minx) { minx = (sx_out); } \
            if ((sx_out) > maxx) { maxx = (sx_out); } \
            if ((sy_out) < miny) { miny = (sy_out); } \
            if ((sy_out) > maxy) { maxy = (sy_out); } \
        } \
    } while (0)

    /* 1. Fake extruded side walls tracing the exact PNG silhouette contour */
    const Cart25dContour *ct = &k_25d_contours[mesh_id];
    vita2d_color_vertex *side_v = (vita2d_color_vertex *)vita2d_pool_memalign(384 * sizeof(vita2d_color_vertex), 4);
    int sv_n = 0;
    vita2d_texture_vertex *bot_v = (vita2d_texture_vertex *)vita2d_pool_memalign(1152 * sizeof(vita2d_texture_vertex), 4);
    int bot_n = 0;
    float bx_min = 0.0f, bx_max = 0.0f;
    for (int i = 0; i < ct->count; i++) {
        if (ct->pts[i].x * hw < bx_min) bx_min = ct->pts[i].x * hw;
        if (ct->pts[i].x * hw > bx_max) bx_max = ct->pts[i].x * hw;
    }
    if (side_v && ct->count > 2) {
        int n_c = ct->count;
        Vec3 seg_n[64], vtx_n[64];
        for (int i = 0; i < n_c; i++) {
            int j = (i + 1) % n_c;
            float x0 = ct->pts[i].x * hw, y0 = ct->pts[i].y * hh;
            float x1 = ct->pts[j].x * hw, y1 = ct->pts[j].y * hh;
            seg_n[i] = v3_norm((Vec3){y1 - y0, -(x1 - x0), 0.0f});
        }
        for (int i = 0; i < n_c; i++) {
            int prev = (i - 1 + n_c) % n_c;
            /* Smooth across curves (dot > 0.15), keep sharp corners crisp */
            if (v3_dot(seg_n[prev], seg_n[i]) > 0.15f) {
                vtx_n[i] = v3_norm(v3_add(seg_n[prev], seg_n[i]));
            } else {
                vtx_n[i] = seg_n[i];
            }
        }

        Vec3 L2 = v3_norm((Vec3){-0.55f, 0.30f, 0.78f});
        /* Cartridges with bottom art also use it on slightly angled bottom walls (not discs) */
        bool ridged = m->bottom_tex[0] && mesh_id != CART_MESH_PSP_UMD && mesh_id != CART_MESH_PS1_DISC;
        vita2d_texture_vertex *wrap_v = (vita2d_texture_vertex *)vita2d_pool_memalign(384 * sizeof(vita2d_texture_vertex), 4);
        unsigned int wrap_col[64];
        int wrap_n = 0;
        for (int i = 0; i < n_c; i++) {
            int j = (i + 1) % n_c;
            float x0 = ct->pts[i].x * hw, y0 = ct->pts[i].y * hh;
            float x1 = ct->pts[j].x * hw, y1 = ct->pts[j].y * hh;

            Vec3 wn_face = v3_norm(rot_xyz(seg_n[i], rot_x, rot_y, rot_z));
            Vec3 wp = rot_xyz((Vec3){(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0.0f}, rot_x, rot_y, rot_z);
            Vec3 V  = v3_norm(v3_sub(cam_pos, wp));
            if (v3_dot(wn_face, V) <= 0.0f) continue;

            float sx[4], sy[4];
            PROJ_PT(x0, y0, -hz, sx[0], sy[0]);
            PROJ_PT(x1, y1, -hz, sx[1], sy[1]);
            PROJ_PT(x1, y1,  hz, sx[2], sy[2]);
            PROJ_PT(x0, y0,  hz, sx[3], sy[3]);

            /* Down-facing walls along the bottom get the bottom-view art (image top = front face) */
            if (bot_v && m->bottom_tex[0] && seg_n[i].y < (ridged ? -0.2f : -0.7f) && (ct->pts[i].y + ct->pts[j].y) < -1.2f) {
                /* vita2d maps textures without perspective: draw in small cells so the slots stay on the pins when tilted.
                 * u spans the full art width, the same as the front and back faces. */
                int nx = 1 + (int)(fabsf(x1 - x0) / (2.0f * hw) * 16.0f);
                for (int a = 0; a < nx; a++) {
                    float t0 = (float)a / (float)nx, t1 = (float)(a + 1) / (float)nx;
                    float xa = x0 + (x1 - x0) * t0, ya = y0 + (y1 - y0) * t0;
                    float xb = x0 + (x1 - x0) * t1, yb = y0 + (y1 - y0) * t1;
                    float ua = clamp01((xa + hw) / (2.0f * hw)), ub = clamp01((xb + hw) / (2.0f * hw));
                    for (int b = 0; b < 2 && bot_n + 6 <= 1152; b++) {
                        float za = -hz + hz * (float)b, zb = za + hz;
                        float va = 1.0f - 0.5f * (float)b, vb = va - 0.5f;
                        float qx[4], qy[4];
                        PROJ_PT(xa, ya, za, qx[0], qy[0]);
                        PROJ_PT(xb, yb, za, qx[1], qy[1]);
                        PROJ_PT(xb, yb, zb, qx[2], qy[2]);
                        PROJ_PT(xa, ya, zb, qx[3], qy[3]);
                        bot_v[bot_n++] = (vita2d_texture_vertex){qx[0], qy[0], 0.5f, ua, va};
                        bot_v[bot_n++] = (vita2d_texture_vertex){qx[1], qy[1], 0.5f, ub, va};
                        bot_v[bot_n++] = (vita2d_texture_vertex){qx[2], qy[2], 0.5f, ub, vb};
                        bot_v[bot_n++] = (vita2d_texture_vertex){qx[0], qy[0], 0.5f, ua, va};
                        bot_v[bot_n++] = (vita2d_texture_vertex){qx[2], qy[2], 0.5f, ub, vb};
                        bot_v[bot_n++] = (vita2d_texture_vertex){qx[3], qy[3], 0.5f, ua, vb};
                    }
                }
                continue;
            }

            Vec3 wn0 = v3_norm(rot_xyz(vtx_n[i], rot_x, rot_y, rot_z));
            Vec3 wn1 = v3_norm(rot_xyz(vtx_n[j], rot_x, rot_y, rot_z));
            unsigned int cols[2];
            for (int k = 0; k < 2; k++) {
                Vec3 wn = (k == 0) ? wn0 : wn1;
                float nd1 = fmaxf(v3_dot(wn, L), 0.0f);
                float nd2 = fmaxf(v3_dot(wn, L2), 0.0f);
                /* Walls take the same colour as the face edge, shaded by 3D lighting */
                float w_rgb[3];
                for (int c = 0; c < 3; c++)
                    w_rgb[c] = (mesh_id == CART_MESH_PSP_UMD || mesh_id == CART_MESH_PS1_DISC) ? s_rgb[c]
                             : custom_col ? s_rgb[c] * k_wall_rgb[mesh_id][3] : k_wall_rgb[mesh_id][c];
                float diff = 0.62f + 0.30f * nd1 + 0.15f * nd2;
                Vec3 H  = v3_norm(v3_add(L, V));
                float side_lum = 0.299f * s_rgb[0] + 0.587f * s_rgb[1] + 0.114f * s_rgb[2];
                float spec = powf(fmaxf(v3_dot(wn, H), 0.0f), 36.0f) * (0.08f + 0.14f * side_lum);
                float fres = powf(1.0f - fmaxf(v3_dot(wn, V), 0.0f), 3.0f) * (0.03f + 0.11f * side_lum);
                uint8_t cr = (uint8_t)(clamp01(w_rgb[0] * diff + spec * 0.60f + fres * 0.50f) * 255.0f);
                uint8_t cg = (uint8_t)(clamp01(w_rgb[1] * diff + spec * 0.60f + fres * 0.50f) * 255.0f);
                uint8_t cb = (uint8_t)(clamp01(w_rgb[2] * diff + spec * 0.60f + fres * 0.50f) * 255.0f);
                cols[k] = gfx_rgba(cr, cg, cb, a255);
            }
            /* Continuous front-to-back edge detail across side/top walls (no middle split) */
            if (ridged && wrap_v && wrap_n + 6 <= 384 && (fabsf(seg_n[i].x) > 0.35f || seg_n[i].y > 0.35f)) {
                float inx = -seg_n[i].x * 0.009f, iny = seg_n[i].y * 0.009f;
                float wu0 = clamp01((ct->pts[i].x + 1.0f) * 0.5f + inx), wu1 = clamp01((ct->pts[j].x + 1.0f) * 0.5f + inx);
                float wv0 = clamp01((1.0f - ct->pts[i].y) * 0.5f + iny), wv1 = clamp01((1.0f - ct->pts[j].y) * 0.5f + iny);
                Vec3 wn_mid = v3_norm(v3_add(wn0, wn1));
                float nd1_m = fmaxf(v3_dot(wn_mid, L), 0.0f);
                float nd2_m = fmaxf(v3_dot(wn_mid, L2), 0.0f);
                float wlum = clamp01(0.62f + 0.30f * nd1_m + 0.15f * nd2_m);
                wrap_col[wrap_n / 6] = (unsigned int)(wlum * 255.0f);
                wrap_v[wrap_n++] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, wu0, wv0};
                wrap_v[wrap_n++] = (vita2d_texture_vertex){sx[1], sy[1], 0.5f, wu1, wv1};
                wrap_v[wrap_n++] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, wu1, wv1};
                wrap_v[wrap_n++] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, wu0, wv0};
                wrap_v[wrap_n++] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, wu1, wv1};
                wrap_v[wrap_n++] = (vita2d_texture_vertex){sx[3], sy[3], 0.5f, wu0, wv0};
            }
            if (sv_n + 6 <= 384) {
                side_v[sv_n++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, cols[0]};
                side_v[sv_n++] = (vita2d_color_vertex){sx[1], sy[1], 0.5f, cols[1]};
                side_v[sv_n++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, cols[1]};
                side_v[sv_n++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, cols[0]};
                side_v[sv_n++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, cols[1]};
                side_v[sv_n++] = (vita2d_color_vertex){sx[3], sy[3], 0.5f, cols[0]};
            }
        }
        if (sv_n > 0) vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, side_v, (size_t)sv_n);
        if (wrap_n > 0) {
            for (int k = 0; k < wrap_n; k += 6) {
                float lum_s = (float)wrap_col[k / 6] / 255.0f;
                if (custom_col && m->plastic_tex[0]) {
                    unsigned int tint = gfx_rgba((uint8_t)(clamp01(s_rgb[0] * lum_s) * 255.0f),
                                                 (uint8_t)(clamp01(s_rgb[1] * lum_s) * 255.0f),
                                                 (uint8_t)(clamp01(s_rgb[2] * lum_s) * 255.0f), (uint8_t)(145.0f * alpha));
                    vita2d_draw_array_textured(m->plastic_tex[0], SCE_GXM_PRIMITIVE_TRIANGLES, wrap_v + k, 6, tint);
                } else {
                    uint8_t g8 = (uint8_t)wrap_col[k / 6];
                    vita2d_draw_array_textured(m->front_tex, SCE_GXM_PRIMITIVE_TRIANGLES, wrap_v + k, 6, gfx_rgba(g8, g8, g8, (uint8_t)(145.0f * alpha)));
                }
            }
        }
        if (bot_n > 0) {
            if (custom_col && m->bottom_tex[1] && m->bottom_tex[2]) {
                unsigned int tint = gfx_rgba((uint8_t)(clamp01(s_rgb[0]) * 255.0f), (uint8_t)(clamp01(s_rgb[1]) * 255.0f),
                                             (uint8_t)(clamp01(s_rgb[2]) * 255.0f), a255);
                vita2d_draw_array_textured(m->bottom_tex[1], SCE_GXM_PRIMITIVE_TRIANGLES, bot_v, (size_t)bot_n, tint);
                vita2d_draw_array_textured(m->bottom_tex[2], SCE_GXM_PRIMITIVE_TRIANGLES, bot_v, (size_t)bot_n, white_a);
            } else {
                vita2d_draw_array_textured(m->bottom_tex[0], SCE_GXM_PRIMITIVE_TRIANGLES, bot_v, (size_t)bot_n, white_a);
            }
        }
        /* Lines and bevels of the front art carry across the walls to the matching line on the back */
        for (int w = 0; w < (int)(sizeof(k_wall_lines) / sizeof(k_wall_lines[0])); w++) {
            if (k_wall_lines[w].mesh != (unsigned char)mesh_id) continue;
            int side = k_wall_lines[w].side;
            float d = k_wall_lines[w].delta, db = k_wall_lines[w].delta_back, th = k_wall_lines[w].thick;
            /* each end keeps the strength of the face it meets */
            uint8_t sh = d < 0.0f ? 0 : 255;
            unsigned int lc = gfx_rgba(sh, sh, sh, (uint8_t)(clamp01(fabsf(d) * 1.2f) * alpha * 255.0f));
            unsigned int lcb = gfx_rgba(sh, sh, sh, (uint8_t)(clamp01(fabsf(db) * 1.2f) * alpha * 255.0f));
            /* art position -> contour units (-1..1) */
            float pf = (side == 2) ? k_wall_lines[w].front * 2.0f - 1.0f : 1.0f - k_wall_lines[w].front * 2.0f;
            float pb = (side == 2) ? k_wall_lines[w].back  * 2.0f - 1.0f : 1.0f - k_wall_lines[w].back  * 2.0f;
            for (int i = 0; i < n_c; i++) {
                int j = (i + 1) % n_c;
                Vec3 sn = seg_n[i];
                if ((side == 0 && sn.x < 0.7f) || (side == 1 && sn.x > -0.7f) || (side == 2 && sn.y < 0.7f)) continue;
                float a0 = (side == 2) ? ct->pts[i].x : ct->pts[i].y, a1 = (side == 2) ? ct->pts[j].x : ct->pts[j].y;
                if (fabsf(a1 - a0) < 0.001f || pf < fminf(a0, a1) || pf >= fmaxf(a0, a1)) continue;
                Vec3 wn = rot_xyz(sn, rot_x, rot_y, rot_z);
                Vec3 wp = rot_xyz((Vec3){(ct->pts[i].x + ct->pts[j].x) * 0.5f * hw, (ct->pts[i].y + ct->pts[j].y) * 0.5f * hh, 0.0f}, rot_x, rot_y, rot_z);
                if (v3_dot(wn, v3_norm(v3_sub(cam_pos, wp))) <= 0.0f) continue;
                float qx[4], qy[4];
                for (int c = 0; c < 4; c++) {
                    float pos = ((c == 0 || c == 1) ? pf : pb) + ((c == 1 || c == 2) ? th : -th);
                    float t = clamp01((pos - a0) / (a1 - a0));
                    float x = (ct->pts[i].x + (ct->pts[j].x - ct->pts[i].x) * t) * hw;
                    float y = (ct->pts[i].y + (ct->pts[j].y - ct->pts[i].y) * t) * hh;
                    PROJ_PT(x, y, (c < 2) ? hz : -hz, qx[c], qy[c]);
                }
                vita2d_color_vertex *lv = (vita2d_color_vertex *)vita2d_pool_memalign(6 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
                if (!lv) break;
                static const int order[6] = { 0, 1, 2, 0, 2, 3 };
                for (int c = 0; c < 6; c++) lv[c] = (vita2d_color_vertex){qx[order[c]], qy[order[c]], 0.5f, order[c] < 2 ? lc : lcb};
                vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, lv, 6);
                break;
            }
        }
        /* Contact slots on the pin edge, drawn over the wall so they follow any shell color */
        if (m->edge_tex) {
            float dir = (mesh_id == CART_MESH_WSWAN) ? -1.0f : 1.0f; /* -1 bottom edge, 1 top edge */
            for (int i = 0; i < n_c; i++) {
                int j = (i + 1) % n_c;
                if (seg_n[i].y * dir < 0.6f || (ct->pts[i].y + ct->pts[j].y) * dir < 1.2f) continue;
                float x0 = ct->pts[i].x * hw, y0 = ct->pts[i].y * hh;
                float x1 = ct->pts[j].x * hw, y1 = ct->pts[j].y * hh;
                Vec3 wn = v3_norm(rot_xyz(seg_n[i], rot_x, rot_y, rot_z));
                Vec3 wp = rot_xyz((Vec3){(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0.0f}, rot_x, rot_y, rot_z);
                if (v3_dot(wn, v3_norm(v3_sub(cam_pos, wp))) <= 0.0f) continue;
                int nx = 1 + (int)(fabsf(x1 - x0) / (2.0f * hw) * 16.0f);
                vita2d_texture_vertex *ev = (vita2d_texture_vertex *)vita2d_pool_memalign((size_t)nx * 6 * sizeof(vita2d_texture_vertex), 4);
                if (!ev) break;
                for (int a = 0; a < nx; a++) {
                    float t0 = (float)a / (float)nx, t1 = (float)(a + 1) / (float)nx;
                    float xa = x0 + (x1 - x0) * t0, ya = y0 + (y1 - y0) * t0;
                    float xb = x0 + (x1 - x0) * t1, yb = y0 + (y1 - y0) * t1;
                    float ua = clamp01((xa + hw) / (2.0f * hw)), ub = clamp01((xb + hw) / (2.0f * hw));
                    float qx[4], qy[4];
                    PROJ_PT(xa, ya, -hz, qx[0], qy[0]);
                    PROJ_PT(xb, yb, -hz, qx[1], qy[1]);
                    PROJ_PT(xb, yb,  hz, qx[2], qy[2]);
                    PROJ_PT(xa, ya,  hz, qx[3], qy[3]);
                    vita2d_texture_vertex *q = ev + a * 6;
                    q[0] = (vita2d_texture_vertex){qx[0], qy[0], 0.5f, ua, 1.0f};
                    q[1] = (vita2d_texture_vertex){qx[1], qy[1], 0.5f, ub, 1.0f};
                    q[2] = (vita2d_texture_vertex){qx[2], qy[2], 0.5f, ub, 0.0f};
                    q[3] = q[0];
                    q[4] = q[2];
                    q[5] = (vita2d_texture_vertex){qx[3], qy[3], 0.5f, ua, 0.0f};
                }
                vita2d_draw_array_textured(m->edge_tex, SCE_GXM_PRIMITIVE_TRIANGLES, ev, (size_t)nx * 6, white_a);
            }
        }
    }

    /* 2. Front / Back face (4x4 perspective-subdivided quad) */
    Vec3 fn_w = v3_norm(rot_xyz((Vec3){0.0f, 0.0f, 1.0f}, rot_x, rot_y, rot_z));
    bool show_front = (fn_w.z >= 0.0f);
    const vita2d_texture *face_tex = show_front ? m->front_tex : (m->back_tex ? m->back_tex : m->front_tex);
    float face_z = show_front ? hz : -hz;

    const int N = 8;
    /* 2a. Rectangular cart label drawn BEHIND front_tex so the cartridge's own outline/bezel crops it */
    vita2d_color_vertex *rect_hv = NULL;
    int rect_hvn = 0;
    if (show_front && !sp->is_disc_lbl) {
        float lz = face_z - 0.001f;
        float lx0 = sp->lx0 * hw, lx1 = sp->lx1 * hw;
        float ly0 = sp->ly0 * hh, ly1 = sp->ly1 * hh;
        if (label_tex) {
            Vec3 V = v3_norm(v3_sub(cam_pos, (Vec3){0, 0, hz}));
            Vec3 H = v3_norm(v3_add(L, V));
            float spec = powf(fmaxf(v3_dot(fn_w, H), 0.0f), 42.0f) * 0.45f;
            float fres = powf(1.0f - fmaxf(v3_dot(fn_w, V), 0.0f), 3.0f) * 0.20f;
            float angle = v3_dot(fn_w, V) * 6.2831f;
            float r_f = is_foil ? (0.5f + 0.5f * cosf(angle + 0.00f)) * fres * 1.4f : 0.0f;
            float g_f = is_foil ? (0.5f + 0.5f * cosf(angle + 2.09f)) * fres * 1.4f : 0.0f;
            float b_f = is_foil ? (0.5f + 0.5f * cosf(angle + 4.18f)) * fres * 1.4f : 0.0f;
            unsigned int fx_col = gfx_rgba(
                (uint8_t)(clamp01(spec + r_f) * 255.0f),
                (uint8_t)(clamp01(spec + g_f) * 255.0f),
                (uint8_t)(clamp01(spec + b_f) * 255.0f),
                (uint8_t)(clamp01(spec * 1.5f + (is_foil ? fres * 1.5f : 0.0f)) * alpha * 185.0f));
            vita2d_texture_vertex *lv = (vita2d_texture_vertex *)vita2d_pool_memalign(384 * sizeof(vita2d_texture_vertex), 4);
            rect_hv = (vita2d_color_vertex *)vita2d_pool_memalign(384 * sizeof(vita2d_color_vertex), 4);
            int lvn = 0;
            if (lv && rect_hv) {
                float tw = (float)vita2d_texture_get_width(label_tex), th = (float)vita2d_texture_get_height(label_tex);
                float tex_aspect = (th > 0.0f && tw > 0.0f) ? (tw / th) : 1.0f;
                float cut_w = fabsf(lx1 - lx0), cut_h = fabsf(ly1 - ly0);
                float cutout_aspect = (cut_h > 0.001f) ? (cut_w / cut_h) : 1.0f;
                for (int j = 0; j < N; j++) {
                    float v0 = (float)j / (float)N, v1 = (float)(j + 1) / (float)N;
                    float py0 = ly1 - v0 * (ly1 - ly0), py1 = ly1 - v1 * (ly1 - ly0);
                    for (int i = 0; i < N; i++) {
                        float u0 = (float)i / (float)N, u1 = (float)(i + 1) / (float)N;
                        float px0 = lx0 + u0 * (lx1 - lx0), px1 = lx0 + u1 * (lx1 - lx0);
                        float sx[4], sy[4];
                        PROJ_PT(px0, py0, lz, sx[0], sy[0]);
                        PROJ_PT(px1, py0, lz, sx[1], sy[1]);
                        PROJ_PT(px1, py1, lz, sx[2], sy[2]);
                        PROJ_PT(px0, py1, lz, sx[3], sy[3]);
                        if (lvn + 6 <= 384) {
                            float tu0, tv0, tu1, tv1;
                            apply_label_uv(u0, v0, tex_aspect, cutout_aspect, crop, &tu0, &tv0);
                            apply_label_uv(u1, v1, tex_aspect, cutout_aspect, crop, &tu1, &tv1);
                            lv[lvn] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0, tv0}; rect_hv[lvn++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[1], sy[1], 0.5f, tu1, tv0}; rect_hv[lvn++] = (vita2d_color_vertex){sx[1], sy[1], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1, tv1}; rect_hv[lvn++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0, tv0}; rect_hv[lvn++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1, tv1}; rect_hv[lvn++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[3], sy[3], 0.5f, tu0, tv1}; rect_hv[lvn++] = (vita2d_color_vertex){sx[3], sy[3], 0.5f, fx_col};
                        }
                    }
                }
                if (lvn > 0) {
                    vita2d_draw_array_textured(label_tex, SCE_GXM_PRIMITIVE_TRIANGLES, lv, (size_t)lvn, white_a);
                    rect_hvn = lvn;
                }
            }
        } else {
            /* Blank matte sticker backing when no cover is loaded */
            vita2d_color_vertex *bv = (vita2d_color_vertex *)vita2d_pool_memalign(6 * sizeof(vita2d_color_vertex), 4);
            if (bv) {
                float sx[4], sy[4];
                PROJ_PT(lx0, ly1, lz, sx[0], sy[0]);
                PROJ_PT(lx1, ly1, lz, sx[1], sy[1]);
                PROJ_PT(lx1, ly0, lz, sx[2], sy[2]);
                PROJ_PT(lx0, ly0, lz, sx[3], sy[3]);
                unsigned int bcol = gfx_rgba(48, 50, 56, a255);
                bv[0] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, bcol};
                bv[1] = (vita2d_color_vertex){sx[1], sy[1], 0.5f, bcol};
                bv[2] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, bcol};
                bv[3] = bv[0]; bv[4] = bv[2];
                bv[5] = (vita2d_color_vertex){sx[3], sy[3], 0.5f, bcol};
                vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, bv, 6);
            }
        }
    }

    vita2d_texture_vertex *fv = (vita2d_texture_vertex *)vita2d_pool_memalign(384 * sizeof(vita2d_texture_vertex), 4);
    int fvn = 0;
    if (fv && face_tex) {
        for (int j = 0; j < N; j++) {
            float v0 = (float)j / (float)N, v1 = (float)(j + 1) / (float)N;
            float py0 = hh - v0 * (2.0f * hh), py1 = hh - v1 * (2.0f * hh);
            for (int i = 0; i < N; i++) {
                float u0 = (float)i / (float)N, u1 = (float)(i + 1) / (float)N;
                float px0 = -hw + u0 * (2.0f * hw), px1 = -hw + u1 * (2.0f * hw);
                float tu0 = show_front ? u0 : (1.0f - u0);
                float tu1 = show_front ? u1 : (1.0f - u1);
                float sx[4], sy[4];
                PROJ_PT(px0, py0, face_z, sx[0], sy[0]);
                PROJ_PT(px1, py0, face_z, sx[1], sy[1]);
                PROJ_PT(px1, py1, face_z, sx[2], sy[2]);
                PROJ_PT(px0, py1, face_z, sx[3], sy[3]);
                if (fvn + 6 <= 384) {
                    fv[fvn++] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0, v0};
                    fv[fvn++] = (vita2d_texture_vertex){sx[1], sy[1], 0.5f, tu1, v0};
                    fv[fvn++] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1, v1};
                    fv[fvn++] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0, v0};
                    fv[fvn++] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1, v1};
                    fv[fvn++] = (vita2d_texture_vertex){sx[3], sy[3], 0.5f, tu0, v1};
                }
            }
        }
        if (fvn > 0) {
            int sd = show_front ? 0 : 1;
            if (custom_col && m->plastic_tex[sd] && m->metal_tex[sd]) {
                /* Recolor: the original art is not drawn at all, so it cannot bleed through seams or edges */
                unsigned int face_tint = gfx_rgba((uint8_t)(clamp01(s_rgb[0]) * 255.0f),
                                                  (uint8_t)(clamp01(s_rgb[1]) * 255.0f),
                                                  (uint8_t)(clamp01(s_rgb[2]) * 255.0f), a255);
                vita2d_draw_array_textured(m->plastic_tex[sd], SCE_GXM_PRIMITIVE_TRIANGLES, fv, (size_t)fvn, face_tint);
                vita2d_draw_array_textured(m->metal_tex[sd], SCE_GXM_PRIMITIVE_TRIANGLES, fv, (size_t)fvn, white_a);
            } else {
                vita2d_draw_array_textured(face_tex, SCE_GXM_PRIMITIVE_TRIANGLES, fv, (size_t)fvn, white_a);
            }

            /* 2b. Contoured bevel rim glint along the outer silhouette (no radial fan spokes) */
            if (ct->count > 2) {
                float sz_fx = face_z + (show_front ? 0.001f : -0.001f);
                Vec3 fn_face = show_front ? fn_w : (Vec3){-fn_w.x, -fn_w.y, -fn_w.z};
                Vec3 V_f = v3_norm(v3_sub(cam_pos, (Vec3){0.0f, 0.0f, sz_fx}));
                float ndv = fmaxf(v3_dot(fn_face, V_f), 0.0f);
                float fres_f = powf(1.0f - ndv, 2.5f);
                float face_lum = 0.299f * s_rgb[0] + 0.587f * s_rgb[1] + 0.114f * s_rgb[2];

                int max_rv = ct->count * 6;
                vita2d_color_vertex *rv = (vita2d_color_vertex *)vita2d_pool_memalign((size_t)max_rv * sizeof(vita2d_color_vertex), 4);
                if (rv) {
                    int rvn = 0;
                    float rim_scale = 0.22f + 0.78f * face_lum;
                    for (int i = 0; i < ct->count; i++) {
                        int j = (i + 1) % ct->count;
                        float x0 = ct->pts[i].x * hw, y0 = ct->pts[i].y * hh;
                        float x1 = ct->pts[j].x * hw, y1 = ct->pts[j].y * hh;
                        float ix0 = x0 * 0.945f, iy0 = y0 * 0.945f;
                        float ix1 = x1 * 0.945f, iy1 = y1 * 0.945f;

                        Vec3 r0 = v3_norm(rot_xyz((Vec3){ct->pts[i].x, ct->pts[i].y, 0.25f}, rot_x, rot_y, rot_z));
                        Vec3 r1 = v3_norm(rot_xyz((Vec3){ct->pts[j].x, ct->pts[j].y, 0.25f}, rot_x, rot_y, rot_z));
                        float l0 = powf(fmaxf(v3_dot(r0, L), 0.0f), 3.0f);
                        float l1 = powf(fmaxf(v3_dot(r1, L), 0.0f), 3.0f);
                        float top0 = fmaxf(0.0f, ct->pts[i].y); top0 *= top0;
                        float top1 = fmaxf(0.0f, ct->pts[j].y); top1 *= top1;
                        float a0 = clamp01((0.32f * l0 + 0.18f * fres_f) * rim_scale + 0.12f * top0 * (0.45f + 0.55f * face_lum));
                        float a1 = clamp01((0.32f * l1 + 0.18f * fres_f) * rim_scale + 0.12f * top1 * (0.45f + 0.55f * face_lum));

                        unsigned int ro0 = gfx_rgba(250, 252, 255, (uint8_t)(a0 * alpha * 255.0f));
                        unsigned int ro1 = gfx_rgba(250, 252, 255, (uint8_t)(a1 * alpha * 255.0f));
                        unsigned int ri0 = gfx_rgba(250, 252, 255, 0);

                        float six0, siy0, six1, siy1, sox0, soy0, sox1, soy1;
                        PROJ_PT(ix0, iy0, sz_fx, six0, siy0);
                        PROJ_PT(ix1, iy1, sz_fx, six1, siy1);
                        PROJ_PT(x0,  y0,  sz_fx, sox0, soy0);
                        PROJ_PT(x1,  y1,  sz_fx, sox1, soy1);

                        rv[rvn++] = (vita2d_color_vertex){six0, siy0, 0.5f, ri0};
                        rv[rvn++] = (vita2d_color_vertex){sox0, soy0, 0.5f, ro0};
                        rv[rvn++] = (vita2d_color_vertex){sox1, soy1, 0.5f, ro1};

                        rv[rvn++] = (vita2d_color_vertex){six0, siy0, 0.5f, ri0};
                        rv[rvn++] = (vita2d_color_vertex){sox1, soy1, 0.5f, ro1};
                        rv[rvn++] = (vita2d_color_vertex){six1, siy1, 0.5f, ri0};
                    }
                    if (rvn > 0) vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, rv, (size_t)rvn);
                }
            }
        }
    }

    /* 3. Disc Label on Front Face (drawn on top) & Specular/Foil Sheen */
    if (show_front && rect_hv && rect_hvn > 0) {
        vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, rect_hv, (size_t)rect_hvn);
    }
    if (show_front && label_tex && sp->is_disc_lbl) {
        float lz = hz + 0.002f;
        Vec3 V = v3_norm(v3_sub(cam_pos, (Vec3){0, 0, hz}));
        Vec3 H = v3_norm(v3_add(L, V));
        float spec = powf(fmaxf(v3_dot(fn_w, H), 0.0f), 42.0f) * 0.45f;
        float fres = powf(1.0f - fmaxf(v3_dot(fn_w, V), 0.0f), 3.0f) * 0.20f;
        float angle = v3_dot(fn_w, V) * 6.2831f;
        float r_f = is_foil ? (0.5f + 0.5f * cosf(angle + 0.00f)) * fres * 1.4f : 0.0f;
        float g_f = is_foil ? (0.5f + 0.5f * cosf(angle + 2.09f)) * fres * 1.4f : 0.0f;
        float b_f = is_foil ? (0.5f + 0.5f * cosf(angle + 4.18f)) * fres * 1.4f : 0.0f;
        unsigned int fx_col = gfx_rgba(
            (uint8_t)(clamp01(spec + r_f) * 255.0f),
            (uint8_t)(clamp01(spec + g_f) * 255.0f),
            (uint8_t)(clamp01(spec + b_f) * 255.0f),
            (uint8_t)(clamp01(spec * 1.5f + (is_foil ? fres * 1.5f : 0.0f)) * alpha * 185.0f));

        vita2d_texture_vertex *lv = (vita2d_texture_vertex *)vita2d_pool_memalign(384 * sizeof(vita2d_texture_vertex), 4);
        vita2d_color_vertex   *hv = (vita2d_color_vertex *)vita2d_pool_memalign(384 * sizeof(vita2d_color_vertex), 4);
        int lvn = 0;

        if (lv && hv) {
            float tw = (float)vita2d_texture_get_width(label_tex), th = (float)vita2d_texture_get_height(label_tex);
            float tex_aspect = (th > 0.0f && tw > 0.0f) ? (tw / th) : 1.0f;
            if (sp->is_disc_lbl) {
                const int SEGS = 48;
                float ri = sp->lx0 * hw, ro = sp->ly0 * hw;
                float dc_x = sp->lx1 * hw, dc_y = sp->ly1 * hh;
                /* UMD: center-crop the cover to a square by default so it fills the circle without stretching */
                CartLabelCrop disc_crop = { 1.0f, 0.0f, 0.0f, 0 };
                if (crop) disc_crop = *crop;
                if (mesh_id == CART_MESH_PSP_UMD && !crop) disc_crop.fit_fill = 1;
                else if (mesh_id == CART_MESH_PSP_UMD && crop && !crop->fit_fill &&
                         fabsf(crop->zoom - 1.0f) < 0.001f && fabsf(crop->off_x) < 0.001f && fabsf(crop->off_y) < 0.001f) {
                    disc_crop.fit_fill = 1;
                }
                for (int i = 0; i < SEGS && lvn + 6 <= 384; i++) {
                    float a0 = (float)i * (2.0f * (float)M_PI / (float)SEGS);
                    float a1 = (float)(i + 1) * (2.0f * (float)M_PI / (float)SEGS);
                    float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
                    float sx[4], sy[4];
                    PROJ_PT(dc_x + ri * c0, dc_y + ri * s0, lz, sx[0], sy[0]);
                    PROJ_PT(dc_x + ro * c0, dc_y + ro * s0, lz, sx[1], sy[1]);
                    PROJ_PT(dc_x + ro * c1, dc_y + ro * s1, lz, sx[2], sy[2]);
                    PROJ_PT(dc_x + ri * c1, dc_y + ri * s1, lz, sx[3], sy[3]);
                    float u00, v00, u10, v10, u11, v11, u01, v01;
                    apply_label_uv(0.5f + 0.5f * (ri / ro) * c0, 0.5f - 0.5f * (ri / ro) * s0, tex_aspect, 1.0f, &disc_crop, &u00, &v00);
                    apply_label_uv(0.5f + 0.5f * c0,             0.5f - 0.5f * s0,             tex_aspect, 1.0f, &disc_crop, &u10, &v10);
                    apply_label_uv(0.5f + 0.5f * c1,             0.5f - 0.5f * s1,             tex_aspect, 1.0f, &disc_crop, &u11, &v11);
                    apply_label_uv(0.5f + 0.5f * (ri / ro) * c1, 0.5f - 0.5f * (ri / ro) * s1, tex_aspect, 1.0f, &disc_crop, &u01, &v01);
                    lv[lvn] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, u00, v00}; hv[lvn++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, fx_col};
                    lv[lvn] = (vita2d_texture_vertex){sx[1], sy[1], 0.5f, u10, v10}; hv[lvn++] = (vita2d_color_vertex){sx[1], sy[1], 0.5f, fx_col};
                    lv[lvn] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, u11, v11}; hv[lvn++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, fx_col};
                    lv[lvn] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, u00, v00}; hv[lvn++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, fx_col};
                    lv[lvn] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, u11, v11}; hv[lvn++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, fx_col};
                    lv[lvn] = (vita2d_texture_vertex){sx[3], sy[3], 0.5f, u01, v01}; hv[lvn++] = (vita2d_color_vertex){sx[3], sy[3], 0.5f, fx_col};
                }
            } else {
                float lx0 = sp->lx0 * hw, lx1 = sp->lx1 * hw;
                float ly0 = sp->ly0 * hh, ly1 = sp->ly1 * hh;
                float cut_w = fabsf(lx1 - lx0), cut_h = fabsf(ly1 - ly0);
                float cutout_aspect = (cut_h > 0.001f) ? (cut_w / cut_h) : 1.0f;
                for (int j = 0; j < N; j++) {
                    float v0 = (float)j / (float)N, v1 = (float)(j + 1) / (float)N;
                    float py0 = ly1 - v0 * (ly1 - ly0), py1 = ly1 - v1 * (ly1 - ly0);
                    for (int i = 0; i < N; i++) {
                        float u0 = (float)i / (float)N, u1 = (float)(i + 1) / (float)N;
                        float px0 = lx0 + u0 * (lx1 - lx0), px1 = lx0 + u1 * (lx1 - lx0);
                        float sx[4], sy[4];
                        PROJ_PT(px0, py0, lz, sx[0], sy[0]);
                        PROJ_PT(px1, py0, lz, sx[1], sy[1]);
                        PROJ_PT(px1, py1, lz, sx[2], sy[2]);
                        PROJ_PT(px0, py1, lz, sx[3], sy[3]);
                        if (lvn + 6 <= 384) {
                            float tu0, tv0, tu1, tv1;
                            apply_label_uv(u0, v0, tex_aspect, cutout_aspect, crop, &tu0, &tv0);
                            apply_label_uv(u1, v1, tex_aspect, cutout_aspect, crop, &tu1, &tv1);
                            lv[lvn] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0, tv0}; hv[lvn++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[1], sy[1], 0.5f, tu1, tv0}; hv[lvn++] = (vita2d_color_vertex){sx[1], sy[1], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1, tv1}; hv[lvn++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0, tv0}; hv[lvn++] = (vita2d_color_vertex){sx[0], sy[0], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1, tv1}; hv[lvn++] = (vita2d_color_vertex){sx[2], sy[2], 0.5f, fx_col};
                            lv[lvn] = (vita2d_texture_vertex){sx[3], sy[3], 0.5f, tu0, tv1}; hv[lvn++] = (vita2d_color_vertex){sx[3], sy[3], 0.5f, fx_col};
                        }
                    }
                }
            }
            if (lvn > 0) {
                vita2d_draw_array_textured(label_tex, SCE_GXM_PRIMITIVE_TRIANGLES, lv, (size_t)lvn, white_a);
                vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, hv, (size_t)lvn);
            }
        }
    }
    /* Moving shine: alpha-masked diagonal glossy sweep moving opposite to tilt. */
    {
        const vita2d_texture *gl = m->plastic_tex[show_front ? 0 : 1] ? m->plastic_tex[show_front ? 0 : 1] : face_tex;
        if (gl) {
            float centre = 0.65f - fn_w.x * 1.65f + fn_w.y * 0.85f; /* opposite direction of tilt */
            float lum = 0.299f * s_rgb[0] + 0.587f * s_rgb[1] + 0.114f * s_rgb[2];
            float peak = 0.22f - 0.10f * clamp01(lum); /* subtle sheen; light shells do not wash out */
            float gz = face_z + (show_front ? 0.004f : -0.004f);
            float sigma = 0.14f;
            float span = 0.36f;
            enum { SHINE_STRIPS = 48, SHINE_VSEGS = 4 };
            float a_start = centre - span;
            float da = (2.0f * span) / (float)SHINE_STRIPS;

            /* Standard alpha blend: respects tex.a == 0 outside corners/notches and tint.a gradient */
            for (int k = 0; k < SHINE_STRIPS; k++) {
                float a0 = a_start + (float)k * da;
                float a1 = a0 + da;
                if (a1 <= 0.0f || a0 >= 1.4f) continue;
                float d = ((a0 + a1) * 0.5f - centre) / sigma;
                float al = peak * expf(-d * d);
                if (al < 0.006f) continue;

                vita2d_texture_vertex *gv = (vita2d_texture_vertex *)vita2d_pool_memalign((SHINE_VSEGS * 6) * sizeof(vita2d_texture_vertex), 4);
                if (!gv) break;
                int gn = 0;
                for (int j = 0; j < SHINE_VSEGS; j++) {
                    float v0 = (float)j / (float)SHINE_VSEGS;
                    float v1 = (float)(j + 1) / (float)SHINE_VSEGS;
                    float u0t = fmaxf(0.0f, a0 - 0.4f * v0), u1t = fminf(1.0f, a1 - 0.4f * v0);
                    float u0b = fmaxf(0.0f, a0 - 0.4f * v1), u1b = fminf(1.0f, a1 - 0.4f * v1);
                    if (u1t <= u0t && u1b <= u0b) continue;
                    if (u1t <= u0t) u0t = u1t = clamp01(a0 - 0.4f * v0);
                    if (u1b <= u0b) u0b = u1b = clamp01(a0 - 0.4f * v1);

                    float sx[4], sy[4];
                    PROJ_PT(-hw + u0t * 2.0f * hw, hh - v0 * 2.0f * hh, gz, sx[0], sy[0]);
                    PROJ_PT(-hw + u1t * 2.0f * hw, hh - v0 * 2.0f * hh, gz, sx[1], sy[1]);
                    PROJ_PT(-hw + u1b * 2.0f * hw, hh - v1 * 2.0f * hh, gz, sx[2], sy[2]);
                    PROJ_PT(-hw + u0b * 2.0f * hw, hh - v1 * 2.0f * hh, gz, sx[3], sy[3]);

                    float tu0t = show_front ? u0t : 1.0f - u0t;
                    float tu1t = show_front ? u1t : 1.0f - u1t;
                    float tu1b = show_front ? u1b : 1.0f - u1b;
                    float tu0b = show_front ? u0b : 1.0f - u0b;

                    gv[gn++] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0t, v0};
                    gv[gn++] = (vita2d_texture_vertex){sx[1], sy[1], 0.5f, tu1t, v0};
                    gv[gn++] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1b, v1};
                    gv[gn++] = (vita2d_texture_vertex){sx[0], sy[0], 0.5f, tu0t, v0};
                    gv[gn++] = (vita2d_texture_vertex){sx[2], sy[2], 0.5f, tu1b, v1};
                    gv[gn++] = (vita2d_texture_vertex){sx[3], sy[3], 0.5f, tu0b, v1};
                }
                if (gn > 0) {
                    vita2d_draw_array_textured(gl, SCE_GXM_PRIMITIVE_TRIANGLES, gv, (size_t)gn,
                                               gfx_rgba(255, 255, 255, (uint8_t)(al * alpha * 255.0f)));
                }
            }
        }
    }

    #undef PROJ_PT

    (void)focus_t;
    if (obx && oby && obw && obh) {
        if (has_bounds) {
            *obx = minx; *oby = miny;
            *obw = maxx - minx; *obh = maxy - miny;
        } else {
            *obx = cx - size_px * 0.4f; *oby = cy - size_px * 0.4f;
            *obw = size_px * 0.8f; *obh = size_px * 0.8f;
        }
    }
}

void cart_3d_draw(CartMeshId mesh_id, const vita2d_texture *label_tex,
                  float cx, float cy, float size_px,
                  float rot_x, float rot_y, float rot_z,
                  const float shell_rgba[4], bool is_foil, float focus_t,
                  float *obx, float *oby, float *obw, float *obh) {
    cart_3d_draw_ex(mesh_id, label_tex, cx, cy, size_px, rot_x, rot_y, rot_z,
                    shell_rgba, is_foil, focus_t, NULL, obx, oby, obw, obh);
}

void cart_3d_draw_ex(CartMeshId mesh_id, const vita2d_texture *label_tex,
                     float cx, float cy, float size_px,
                     float rot_x, float rot_y, float rot_z,
                     const float shell_rgba[4], bool is_foil, float focus_t,
                     const CartLabelCrop *crop,
                     float *obx, float *oby, float *obw, float *obh) {
    if (!s_inited) cart_3d_init();
    if (mesh_id < 0 || mesh_id >= CART_MESH_COUNT) mesh_id = CART_MESH_VITA;
    const CartMesh *m = &s_meshes[mesh_id];
    if (!m->front_tex && (!m->tris || m->tri_count == 0)) return;

    if (m->front_tex) {
        cart_25d_draw(mesh_id, m, label_tex, cx, cy, size_px, rot_x, rot_y, rot_z, shell_rgba, is_foil, focus_t, crop, obx, oby, obw, obh);
        return;
    }

    static SortTri s_sort_buf[1024];
    int max_t = (m->tri_count > 1024) ? 1024 : m->tri_count;
    int sn = 0;

    float cam_dist = 2.65f;
    float proj_scale = size_px * 0.88f * cam_dist;
    Vec3 L = v3_norm((Vec3){0.40f, 0.80f, 0.60f});
    Vec3 cam_pos = {0.0f, 0.0f, cam_dist};
    bool translucent = (shell_rgba[3] < 0.99f);
    uint8_t shell_a = (uint8_t)(clamp01(shell_rgba[3]) * 255.0f + 0.5f);

    float minx = cx, maxx = cx, miny = cy, maxy = cy;
    bool has_bounds = false;

    for (int i = 0; i < max_t; i++) {
        const CartTri *ct = &m->tris[i];
        bool is_lbl = (ct->is_label != 0);
        if (is_lbl && !label_tex) {
            /* Keep label quad as a matte blank sticker if no cover is loaded yet */
        }

        SortTri st;
        st.idx = i;
        st.is_label = is_lbl;
        float zsum = 0.0f;

        for (int k = 0; k < 3; k++) {
            Vec3 sp = { ct->p[k].x * m->norm_scale, ct->p[k].y * m->norm_scale, ct->p[k].z * m->norm_scale };
            Vec3 wp = rot_xyz(sp, rot_x, rot_y, rot_z);
            Vec3 wn = v3_norm(rot_xyz(ct->n[k], rot_x, rot_y, rot_z));

            float z_cam = cam_dist - wp.z; /* positive distance in front of camera */
            if (z_cam < 0.2f) z_cam = 0.2f;
            float inv_z = 1.0f / z_cam;

            st.sx[k] = cx + wp.x * proj_scale * inv_z;
            st.sy[k] = cy - wp.y * proj_scale * inv_z;
            st.sz[k] = 0.5f;
            st.u[k]  = ct->u[k];
            st.v[k]  = ct->v[k];
            zsum += z_cam;

            /* Blinn-Phong + Fresnel rim lighting (Socket shader model) */
            Vec3 V = v3_norm(v3_sub(cam_pos, wp));
            float ndotl = fmaxf(v3_dot(wn, L), 0.0f);
            float diff = ndotl * 0.65f + 0.35f;
            Vec3 H = v3_norm(v3_add(L, V));
            float spec_pow = is_lbl ? 48.0f : 24.0f;
            float spec_int = is_lbl ? 0.35f : 0.25f;
            float spec = powf(fmaxf(v3_dot(wn, H), 0.0f), spec_pow) * spec_int;
            float fresnel = powf(1.0f - fmaxf(v3_dot(wn, V), 0.0f), 3.0f) * 0.20f;

            if (is_lbl) {
                float r_f = 0.0f, g_f = 0.0f, b_f = 0.0f;
                if (is_foil) {
                    float angle = v3_dot(wn, V) * 6.2831f;
                    r_f = (0.5f + 0.5f * cosf(angle + 0.00f)) * fresnel * 1.4f;
                    g_f = (0.5f + 0.5f * cosf(angle + 2.09f)) * fresnel * 1.4f;
                    b_f = (0.5f + 0.5f * cosf(angle + 4.18f)) * fresnel * 1.4f;
                }
                uint8_t cr = (uint8_t)(clamp01(spec + r_f) * 255.0f);
                uint8_t cg = (uint8_t)(clamp01(spec + g_f) * 255.0f);
                uint8_t cb = (uint8_t)(clamp01(spec + b_f) * 255.0f);
                uint8_t ca = (uint8_t)(clamp01(spec * 1.6f + (is_foil ? fresnel * 1.6f : 0.0f)) * 210.0f);
                st.fx_col[k] = gfx_rgba(cr, cg, cb, ca);
                uint8_t lr = (uint8_t)(clamp01(0.86f * diff + spec) * 255.0f);
                st.col[k] = gfx_rgba(lr, lr, lr, 255);
            } else {
                float pr = clamp01(shell_rgba[0] * diff + spec + fresnel);
                float pg = clamp01(shell_rgba[1] * diff + spec + fresnel);
                float pb = clamp01(shell_rgba[2] * diff + spec + fresnel);
                st.col[k] = gfx_rgba((uint8_t)(pr * 255.0f), (uint8_t)(pg * 255.0f), (uint8_t)(pb * 255.0f), shell_a);
                st.fx_col[k] = 0;
            }
        }

        /* Screen-space winding check (sy is Y-down, so CCW in 3D projects to negative cross2d) */
        float cross2d = (st.sx[1] - st.sx[0]) * (st.sy[2] - st.sy[0]) -
                        (st.sy[1] - st.sy[0]) * (st.sx[2] - st.sx[0]);
        st.front_facing = (cross2d < 0.0f);

        if (!translucent && !st.front_facing) continue;
        if (is_lbl && !st.front_facing) continue;

        for (int k = 0; k < 3; k++) {
            if (!has_bounds) {
                minx = maxx = st.sx[k];
                miny = maxy = st.sy[k];
                has_bounds = true;
            } else {
                if (st.sx[k] < minx) minx = st.sx[k];
                if (st.sx[k] > maxx) maxx = st.sx[k];
                if (st.sy[k] < miny) miny = st.sy[k];
                if (st.sy[k] > maxy) maxy = st.sy[k];
            }
        }

        st.z_avg = zsum * (1.0f / 3.0f);
        s_sort_buf[sn++] = st;
    }

    if (sn > 1) qsort(s_sort_buf, (size_t)sn, sizeof(SortTri), cmp_sort_tri);

    /* Batch draw calls cleanly using vita2d GPU pool memory (safe for deferred sceGxm) */
    vita2d_color_vertex   *s_cv = (vita2d_color_vertex *)vita2d_pool_memalign(3072 * sizeof(vita2d_color_vertex), 4);
    vita2d_texture_vertex *s_tv = (vita2d_texture_vertex *)vita2d_pool_memalign(3072 * sizeof(vita2d_texture_vertex), 4);
    vita2d_color_vertex   *s_fv = (vita2d_color_vertex *)vita2d_pool_memalign(3072 * sizeof(vita2d_color_vertex), 4);

    if (translucent) {
        /* Pass 1: Back-facing translucent shell triangles */
        vita2d_color_vertex *b_cv = (vita2d_color_vertex *)vita2d_pool_memalign(3072 * sizeof(vita2d_color_vertex), 4);
        int bcn = 0;
        if (b_cv) {
            for (int i = 0; i < sn && bcn + 3 <= 3072; i++) {
                if (s_sort_buf[i].is_label || s_sort_buf[i].front_facing) continue;
                for (int k = 0; k < 3; k++) b_cv[bcn++] = (vita2d_color_vertex){ s_sort_buf[i].sx[k], s_sort_buf[i].sy[k], 0.5f, s_sort_buf[i].col[k] };
            }
            if (bcn > 0) vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, b_cv, (size_t)bcn);
        }
    }

    /* Pass 2 (or main Z-sorted pass for opaque): Shell + Label */
    int cn = 0, tn = 0, fn = 0;
    for (int i = 0; i < sn; i++) {
        const SortTri *st = &s_sort_buf[i];
        if (translucent && !st->is_label && !st->front_facing) continue;
        if (st->is_label) {
            if (label_tex && s_tv && tn + 3 <= 3072) {
                float tw = (float)vita2d_texture_get_width(label_tex), th = (float)vita2d_texture_get_height(label_tex);
                float tex_aspect = (th > 0.0f && tw > 0.0f) ? (tw / th) : 1.0f;
                for (int k = 0; k < 3; k++) {
                    float tu, tv;
                    apply_label_uv(st->u[k], st->v[k], tex_aspect, 1.0f, crop, &tu, &tv);
                    s_tv[tn++] = (vita2d_texture_vertex){ st->sx[k], st->sy[k], 0.5f, tu, tv };
                }
                if (s_fv && fn + 3 <= 3072) {
                    for (int k = 0; k < 3; k++) s_fv[fn++] = (vita2d_color_vertex){ st->sx[k], st->sy[k], 0.5f, st->fx_col[k] };
                }
            } else if (!label_tex && s_cv && cn + 3 <= 3072) {
                for (int k = 0; k < 3; k++) s_cv[cn++] = (vita2d_color_vertex){ st->sx[k], st->sy[k], 0.5f, st->col[k] };
            }
        } else if (s_cv && cn + 3 <= 3072) {
            for (int k = 0; k < 3; k++) s_cv[cn++] = (vita2d_color_vertex){ st->sx[k], st->sy[k], 0.5f, st->col[k] };
        }
    }

    if (s_cv && cn > 0) vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, s_cv, (size_t)cn);
    if (label_tex && s_tv && tn > 0) {
        vita2d_draw_array_textured(label_tex, SCE_GXM_PRIMITIVE_TRIANGLES, s_tv, (size_t)tn, 0xFFFFFFFF);
        if (s_fv && fn > 0) vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, s_fv, (size_t)fn);
    }

    if (obx && oby && obw && obh) {
        if (has_bounds) {
            *obx = minx; *oby = miny;
            *obw = maxx - minx; *obh = maxy - miny;
        } else {
            *obx = cx - size_px * 0.4f; *oby = cy - size_px * 0.4f;
            *obw = size_px * 0.8f; *obh = size_px * 0.8f;
        }
    }
}
