#include "ui/art_index.h"
#include "platform/dxt_cache.h"
#include "core/types.h"
#include "platform/vita_sys.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/gxm.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_DXT_STATIC
#define STB_DXT_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "stb_dxt.h"
#pragma GCC diagnostic pop

#define MFD_MAGIC   0x3144464Du /* "MFD1" */
#define MFD_VERSION 5u
#define MFD_MAX_W   960u
#define MFD_LOGO_W  480u /* widest logo on screen is about 440 px */
static bool is_logo_path(const char *p) { return p && strstr(p, "/LOGOS/") != NULL; }
#define DXT_DIR     MF_CACHE_DIR "/dxt1"

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t w;
    uint32_t h;
    uint32_t data_bytes;
    uint64_t src_size;
} MfdHeader;

static uint64_t fnv1a_64(const char *s) {
    uint64_t h = 14695981039346656037ULL;
    if (!s) return h;
    while (*s) {
        h ^= (uint64_t)(unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

static void strip_lr_suffix(const char *src_path, char *clean, size_t cap, bool *out_lr) {
    bool lr = false;
    size_t len = src_path ? strlen(src_path) : 0;
    if (len > 3 && len < cap && memcmp(src_path + len - 3, "?lr", 3) == 0) {
        memcpy(clean, src_path, len - 3);
        clean[len - 3] = '\0';
        lr = true;
    } else {
        snprintf(clean, cap, "%s", src_path ? src_path : "");
    }
    if (out_lr) *out_lr = lr;
}

static uint64_t hash_key_strip_lr(const char *key_path) {
    char clean[512];
    strip_lr_suffix(key_path, clean, sizeof(clean), NULL);
    return fnv1a_64(clean);
}

static void make_cache_path(const char *key_path, char *out, size_t cap) {
    uint64_t h = hash_key_strip_lr(key_path);
    unsigned bucket = (unsigned)((h >> 56) & 0xFFu);
    snprintf(out, cap, "%s/%02x/%016llx.mfd", DXT_DIR, bucket, (unsigned long long)h);
}

static void make_cache_dir_for_key(const char *key_path, char *out, size_t cap) {
    uint64_t h = hash_key_strip_lr(key_path);
    unsigned bucket = (unsigned)((h >> 56) & 0xFFu);
    snprintf(out, cap, "%s/%02x", DXT_DIR, bucket);
}

static bool get_src_size(const char *clean_path, uint64_t *out_size) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(clean_path, &st) < 0) return false;
    if (st.st_size <= 0) return false;
    *out_size = (uint64_t)st.st_size;
    return true;
}

/* Source size plus modification time, so a replaced image is noticed even at the same size. */
static uint64_t src_signature(const SceIoStat *st) {
    const uint8_t *b = (const uint8_t *)&st->st_mtime;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof(st->st_mtime); i++) { h ^= b[i]; h *= 16777619u; }
    return (uint64_t)(uint32_t)st->st_size | ((uint64_t)(h | 1u) << 32);
}
static int cmp_time(const SceDateTime *a, const SceDateTime *b) {
    const int x[7] = { a->year, a->month, a->day, a->hour, a->minute, a->second, (int)a->microsecond };
    const int y[7] = { b->year, b->month, b->day, b->hour, b->minute, b->second, (int)b->microsecond };
    for (int i = 0; i < 7; i++) if (x[i] != y[i]) return (x[i] > y[i]) ? 1 : -1;
    return 0;
}
static bool cache_is_current(const char *src_path, const char *cpath, uint64_t stored) {
    char clean[512];
    strip_lr_suffix(src_path, clean, sizeof(clean), NULL);
    SceIoStat src, cache;
    memset(&src, 0, sizeof(src));
    memset(&cache, 0, sizeof(cache));
    if (sceIoGetstat(clean, &src) < 0) return false;
    if (stored >> 32) return stored == src_signature(&src);
    /* Files made before this check stored the size only. */
    if (stored != (uint64_t)src.st_size) return false;
    if (sceIoGetstat(cpath, &cache) < 0) return false;
    return cmp_time(&src.st_mtime, &cache.st_mtime) <= 0;
}
static uint32_t next_pow2(uint32_t v) {
    if (v <= 1) return 1;
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return v + 1;
}

/*
 * Exact SGX543/GXM Morton (Z-order) decoder matching vitaGL's dxt_compress().
 * NOTE: On SGX543, ROW (y) uses even bits (0,2,4,...) and COL (x) uses odd bits (1,3,5,...).
 */
static uint32_t morton_compact_1(uint32_t x) {
    x &= 0x55555555u;
    x = (x | (x >> 1)) & 0x33333333u;
    x = (x | (x >> 2)) & 0x0F0F0F0Fu;
    x = (x | (x >> 4)) & 0x00FF00FFu;
    x = (x | (x >> 8)) & 0x0000FFFFu;
    return x;
}



static bool s_skip_bg = false;

void dxt_cache_set_skip_bg(bool skip) {
    s_skip_bg = skip;
}

bool dxt_cache_get_skip_bg(void) {
    return s_skip_bg;
}

static bool ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i]) {
            char a = p[i], b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

bool dxt_cache_is_bg_path(const char *path) {
    if (!path || !path[0]) return false;
    return (ci_contains(path, "/backgrounds/") ||
            ci_contains(path, "/bg.") ||
            ci_contains(path, "/bg0.") ||
            ci_contains(path, "/pic0.") ||
            ci_contains(path, "_wide.") ||
            ci_contains(path, "_wide_") ||
            ci_contains(path, "_hero.") ||
            ci_contains(path, "_hero_"));
}

void dxt_cache_init(void) {
    sceIoMkdir(MF_CACHE_DIR, 0777);
    sceIoMkdir(DXT_DIR, 0777);
}

bool dxt_cache_eligible_path(const char *path) {
    if (!path || !path[0]) return false;
    bool is_bg = dxt_cache_is_bg_path(path);
    if (s_skip_bg && is_bg) return false;
    /* Cache COVERS/, BACKGROUNDS/, LOGOS/, and app sce_sys/appmeta art. */
    if (strstr(path, "/COVERS/") != NULL ||
        strncmp(path, MF_COVERS_DIR, strlen(MF_COVERS_DIR)) == 0 ||
        is_bg ||
        strstr(path, "/LOGOS/") != NULL ||
        strncmp(path, MF_LOGOS_DIR, strlen(MF_LOGOS_DIR)) == 0 ||
        strstr(path, "/sce_sys/") != NULL ||
        strstr(path, "/appmeta/") != NULL) {
        return true;
    }
    return false;
}



bool dxt_cache_has_entry(const char *src_path) {
    if (!dxt_cache_eligible_path(src_path)) return false;
    char clean[512];
    strip_lr_suffix(src_path, clean, sizeof(clean), NULL);
    uint64_t src_sz = 0;
    if (!get_src_size(clean, &src_sz)) return false;

    char cpath[256];
    make_cache_path(src_path, cpath, sizeof(cpath));
    SceUID fd = sceIoOpen(cpath, SCE_O_RDONLY, 0);
    if (fd < 0) return false;
    MfdHeader hd;
    int r = sceIoRead(fd, &hd, sizeof(hd));
    sceIoClose(fd);
    return (r == (int)sizeof(hd) &&
            hd.magic == MFD_MAGIC &&
            (hd.version == 4u || hd.version == MFD_VERSION) &&
            cache_is_current(src_path, cpath, hd.src_size) &&
            hd.w <= MFD_MAX_W &&
            hd.data_bytes > 0);
}



uint8_t *dxt_cache_load(const char *src_path, uint32_t *out_w, uint32_t *out_h, size_t *out_bytes) {
    if (!dxt_cache_eligible_path(src_path)) return NULL;

    char cpath[256];
    make_cache_path(src_path, cpath, sizeof(cpath));
    SceUID fd = sceIoOpen(cpath, SCE_O_RDONLY, 0);
    if (fd < 0) return NULL;

    MfdHeader hd;
    if (sceIoRead(fd, &hd, sizeof(hd)) != (int)sizeof(hd) ||
        hd.magic != MFD_MAGIC ||
        (hd.version != 4u && hd.version != MFD_VERSION) ||
        hd.w == 0 || hd.h == 0 ||
        hd.w > MFD_MAX_W || hd.h > 2048 ||
        hd.data_bytes == 0 ||
        hd.data_bytes > 2 * 1024 * 1024) {
        sceIoClose(fd);
        return NULL;
    }
    if (is_logo_path(src_path) && hd.w > MFD_LOGO_W) { /* baked before the size cap: make again */
        sceIoClose(fd);
        return NULL;
    }

    uint8_t *buf = (uint8_t *)malloc(hd.data_bytes);
    if (!buf) {
        sceIoClose(fd);
        return NULL;
    }
    int r = sceIoRead(fd, buf, hd.data_bytes);
    sceIoClose(fd);
    if (r != (int)hd.data_bytes) {
        free(buf);
        return NULL;
    }
    if (out_w) *out_w = hd.w;
    if (out_h) *out_h = hd.h;
    if (out_bytes) *out_bytes = hd.data_bytes;
    return buf;
}

static uint16_t to565(int r, int g, int b) {
    return (uint16_t)((((r * 31 + 127) / 255) << 11) | (((g * 63 + 127) / 255) << 5) | ((b * 31 + 127) / 255));
}

static void from565(uint16_t c, int *r, int *g, int *b) {
    *r = (c >> 11) * 255 / 31;
    *g = ((c >> 5) & 63) * 255 / 63;
    *b = (c & 31) * 255 / 31;
}

/* Exact CoverFlowVita DXT1 1-bit cutout block encoder (c0 <= c1: index 3 = transparent) */
static void dxt1_cutout_block(uint8_t *dst, const uint8_t *px) {
    int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 }, any = 0, pal[3][3];
    for (int i = 0; i < 16; i++) {
        if (px[i * 4 + 3] < 128) continue;
        any = 1;
        for (int k = 0; k < 3; k++) {
            int v = px[i * 4 + k];
            if (v < lo[k]) lo[k] = v;
            if (v > hi[k]) hi[k] = v;
        }
    }
    if (!any) {
        memset(dst, 0, 4);
        dst[4] = dst[5] = dst[6] = dst[7] = 0xFF;
        return;
    }
    uint16_t c0 = to565(lo[0], lo[1], lo[2]);
    uint16_t c1 = to565(hi[0], hi[1], hi[2]);
    if (c0 > c1) { uint16_t t = c0; c0 = c1; c1 = t; }
    from565(c0, &pal[0][0], &pal[0][1], &pal[0][2]);
    from565(c1, &pal[1][0], &pal[1][1], &pal[1][2]);
    for (int k = 0; k < 3; k++) pal[2][k] = (pal[0][k] + pal[1][k]) / 2;
    uint32_t idx = 0;
    for (int i = 0; i < 16; i++) {
        uint32_t best = 3;
        if (px[i * 4 + 3] >= 128) {
            int bd = 1 << 30;
            for (int j = 0; j < 3; j++) {
                int dr = px[i * 4 + 0] - pal[j][0];
                int dg = px[i * 4 + 1] - pal[j][1];
                int db = px[i * 4 + 2] - pal[j][2];
                int d = dr * dr + dg * dg + db * db;
                if (d < bd) { bd = d; best = (uint32_t)j; }
            }
        }
        idx |= (best << (2 * i));
    }
    dst[0] = (uint8_t)c0; dst[1] = (uint8_t)(c0 >> 8);
    dst[2] = (uint8_t)c1; dst[3] = (uint8_t)(c1 >> 8);
    dst[4] = (uint8_t)idx; dst[5] = (uint8_t)(idx >> 8);
    dst[6] = (uint8_t)(idx >> 16); dst[7] = (uint8_t)(idx >> 24);
}

bool dxt_cache_save_from_rgba(const char *src_path, const uint8_t *rgba, uint32_t w, uint32_t h) {
    if (!rgba || w < 4 || h < 4 || w > 2048 || h > 2048) return false;
    if (!dxt_cache_eligible_path(src_path)) return false;

    uint8_t *scaled = NULL;
    uint32_t max_w = is_logo_path(src_path) ? MFD_LOGO_W : MFD_MAX_W;
    if (w > max_w) {
        uint32_t nw = max_w;
        uint32_t nh = (uint32_t)(((uint64_t)h * (uint64_t)nw + (w / 2u)) / w);
        if (nh < 4u) nh = 4u;
        scaled = (uint8_t *)malloc((size_t)nw * nh * 4u);
        if (scaled) {
            for (uint32_t y = 0; y < nh; y++) {
                float sy = ((float)y + 0.5f) * (float)h / (float)nh - 0.5f;
                if (sy < 0.0f) sy = 0.0f;
                uint32_t y0 = (uint32_t)sy;
                uint32_t y1 = (y0 + 1u < h) ? (y0 + 1u) : (h - 1u);
                float fy = sy - (float)y0;
                uint8_t *dst = scaled + (size_t)y * nw * 4u;
                for (uint32_t x = 0; x < nw; x++) {
                    float sx = ((float)x + 0.5f) * (float)w / (float)nw - 0.5f;
                    if (sx < 0.0f) sx = 0.0f;
                    uint32_t x0 = (uint32_t)sx;
                    uint32_t x1 = (x0 + 1u < w) ? (x0 + 1u) : (w - 1u);
                    float fx = sx - (float)x0;
                    const uint8_t *p00 = rgba + ((size_t)y0 * w + x0) * 4u;
                    const uint8_t *p10 = rgba + ((size_t)y0 * w + x1) * 4u;
                    const uint8_t *p01 = rgba + ((size_t)y1 * w + x0) * 4u;
                    const uint8_t *p11 = rgba + ((size_t)y1 * w + x1) * 4u;
                    float w00 = (1.0f - fx) * (1.0f - fy);
                    float w10 = fx * (1.0f - fy);
                    float w01 = (1.0f - fx) * fy;
                    float w11 = fx * fy;
                    for (int c = 0; c < 4; c++) {
                        float v = p00[c] * w00 + p10[c] * w10 + p01[c] * w01 + p11[c] * w11;
                        int iv = (int)(v + 0.5f);
                        dst[x * 4u + c] = (uint8_t)((iv < 0) ? 0 : ((iv > 255) ? 255 : iv));
                    }
                }
            }
            rgba = scaled;
            w = nw;
            h = nh;
        }
    }

    char clean[512];
    strip_lr_suffix(src_path, clean, sizeof(clean), NULL);
    uint64_t src_sz = 0;
    if (!get_src_size(clean, &src_sz)) { free(scaled); return false; }

    /* vitaGL Morton swizzle + STB DXT1 on a full pow2 block grid. */
    uint32_t tw = (w + 3u) & ~3u;
    uint32_t th = (h + 3u) & ~3u;
    uint32_t bw = tw / 4u;
    uint32_t bh = th / 4u;
    uint32_t pw_blk = next_pow2(bw);
    uint32_t ph_blk = next_pow2(bh);
    uint32_t tileSize = (pw_blk < ph_blk) ? pw_blk : ph_blk;
    uint32_t total_blocks = pw_blk * ph_blk;
    size_t data_bytes = (size_t)total_blocks * 8u;
    if (data_bytes == 0 || data_bytes > 2 * 1024 * 1024) { free(scaled); return false; }

    uint8_t *out = (uint8_t *)calloc(1, data_bytes);
    if (!out) { free(scaled); return false; }

    const uint32_t mask_lo = ~((tileSize * tileSize) - 1u);
    const uint32_t xTwiddleMask = 0xAAAAAAAAu | mask_lo;
    const uint32_t yTwiddleMask = 0x55555555u | mask_lo;
    uint32_t yTwiddle = 0;
    uint8_t blk[64];

    for (uint32_t by = 0; by < bh; by++) {
        uint32_t xTwiddle = 0;
        for (uint32_t bx = 0; bx < bw; bx++) {
            int has_cutout = 0;
            for (uint32_t y = 0; y < 4; y++) {
                uint32_t sy = by * 4u + y;
                if (sy >= h) sy = h - 1u;
                const uint8_t *srow = rgba + (size_t)sy * w * 4u;
                for (uint32_t x = 0; x < 4; x++) {
                    uint32_t sx = bx * 4u + x;
                    if (sx >= w) sx = w - 1u;
                    const uint8_t *sp = srow + sx * 4u;
                    memcpy(blk + (y * 4u + x) * 4u, sp, 4u);
                    if (sp[3] < 128) has_cutout = 1;
                }
            }
            uint32_t off = xTwiddle + yTwiddle;
            if (off < total_blocks) {
                if (has_cutout) dxt1_cutout_block(out + (size_t)off * 8u, blk);
                else stb_compress_dxt_block(out + (size_t)off * 8u, blk, 0, STB_DXT_NORMAL);
            }
            xTwiddle = (xTwiddle - xTwiddleMask) & xTwiddleMask;
        }
        yTwiddle = (yTwiddle - yTwiddleMask) & yTwiddleMask;
    }
    free(scaled);

    char cdir[256], cpath[256], tmp[264];
    make_cache_dir_for_key(src_path, cdir, sizeof(cdir));
    sceIoMkdir(cdir, 0777);
    make_cache_path(src_path, cpath, sizeof(cpath));
    snprintf(tmp, sizeof(tmp), "%s.tmp", cpath);

    MfdHeader hd;
    memset(&hd, 0, sizeof(hd));
    hd.magic = MFD_MAGIC;
    hd.version = MFD_VERSION;
    hd.w = tw;
    hd.h = th;
    hd.data_bytes = (uint32_t)data_bytes;
    SceIoStat sst;
    memset(&sst, 0, sizeof(sst));
    hd.src_size = (sceIoGetstat(clean, &sst) >= 0) ? src_signature(&sst) : src_sz;

    SceUID fd = sceIoOpen(tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) {
        free(out);
        return false;
    }
    int w1 = sceIoWrite(fd, &hd, sizeof(hd));
    int w2 = sceIoWrite(fd, out, data_bytes);
    sceIoClose(fd);
    free(out);

    if (w1 != (int)sizeof(hd) || w2 != (int)data_bytes) {
        sceIoRemove(tmp);
        return false;
    }
    sceIoRemove(cpath);
    if (sceIoRename(tmp, cpath) < 0) {
        sceIoRemove(tmp);
        return false;
    }
    return true;
}

vita2d_texture *dxt_cache_create_texture(uint32_t w, uint32_t h, const uint8_t *swizzled_dxt1, size_t bytes) {
    if (!swizzled_dxt1 || w == 0 || h == 0 || bytes == 0) return NULL;

    vita2d_texture *tex = (vita2d_texture *)calloc(1, sizeof(vita2d_texture));
    if (!tex) return NULL;

    uint32_t bw = (w + 3u) / 4u;
    uint32_t bh = (h + 3u) / 4u;
    uint32_t pw_blk = next_pow2(bw);
    uint32_t ph_blk = next_pow2(bh);
    uint32_t pw = pw_blk * 4u;
    uint32_t ph = ph_blk * 4u;
    size_t safe_bytes = (size_t)pw_blk * (size_t)ph_blk * 8u;
    if (bytes > safe_bytes) safe_bytes = bytes;

    size_t alloc_sz = (safe_bytes + 4095u) & ~4095u;
    SceUID uid = sceKernelAllocMemBlock("mf_dxt1", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, (SceSize)alloc_sz, NULL);
    if (uid < 0) {
        free(tex);
        return NULL;
    }
    void *mem = NULL;
    if (sceKernelGetMemBlockBase(uid, &mem) < 0 || !mem) {
        sceKernelFreeMemBlock(uid);
        free(tex);
        return NULL;
    }
    if (sceGxmMapMemory(mem, (uint32_t)alloc_sz, SCE_GXM_MEMORY_ATTRIB_READ) < 0) {
        sceKernelFreeMemBlock(uid);
        free(tex);
        return NULL;
    }

    memset(mem, 0, alloc_sz);
    memcpy(mem, swizzled_dxt1, bytes);

    int rc;
    if (pw == w && ph == h) {
        rc = sceGxmTextureInitSwizzled(&tex->gxm_tex, mem, SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR, w, h, 0);
    } else {
        rc = sceGxmTextureInitSwizzledArbitrary(&tex->gxm_tex, mem, SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR, w, h, 0);
    }
    if (rc < 0) {
        sceGxmUnmapMemory(mem);
        sceKernelFreeMemBlock(uid);
        free(tex);
        return NULL;
    }

    tex->data_UID = uid;
    tex->palette_UID = 0;
    tex->gxm_rtgt = NULL;
    tex->depth_UID = 0;
    return tex;
}

void dxt_cache_invalidate(const char *src_path) {
    if (!src_path || !src_path[0]) return;
    char cpath[256];
    make_cache_path(src_path, cpath, sizeof(cpath));
    sceIoRemove(cpath);
    size_t plen = strlen(src_path);
    if (plen > 3 && memcmp(src_path + plen - 3, "?lr", 3) != 0 && plen + 4 < 520) {
        char lr[520];
        snprintf(lr, sizeof(lr), "%s?lr", src_path);
        make_cache_path(lr, cpath, sizeof(cpath));
        sceIoRemove(cpath);
    }
}

/* rescan: drop the baked copy if its source image changed */
void dxt_cache_drop_if_stale(const char *src_path) {
    if (!src_path || !src_path[0] || !dxt_cache_eligible_path(src_path)) return;
    char cpath[256];
    make_cache_path(src_path, cpath, sizeof(cpath));
    SceUID fd = sceIoOpen(cpath, SCE_O_RDONLY, 0);
    if (fd < 0) return;
    MfdHeader hd;
    int r = sceIoRead(fd, &hd, sizeof(hd));
    sceIoClose(fd);
    if (r != (int)sizeof(hd) || !cache_is_current(src_path, cpath, hd.src_size)) sceIoRemove(cpath);
}
void dxt_cache_clear_all(void) {
    SceUID dfd = sceIoDopen(DXT_DIR);
    if (dfd < 0) return;
    SceIoDirent ent;
    while (sceIoDread(dfd, &ent) > 0) {
        if (!ent.d_name[0] || ent.d_name[0] == '.') continue;
        char full[300];
        snprintf(full, sizeof(full), "%s/%s", DXT_DIR, ent.d_name);
        if (SCE_S_ISDIR(ent.d_stat.st_mode)) {
            SceUID sfd = sceIoDopen(full);
            if (sfd >= 0) {
                SceIoDirent sent;
                while (sceIoDread(sfd, &sent) > 0) {
                    if (!sent.d_name[0] || sent.d_name[0] == '.') continue;
                    char sfull[340];
                    snprintf(sfull, sizeof(sfull), "%s/%s", full, sent.d_name);
                    sceIoRemove(sfull);
                }
                sceIoDclose(sfd);
            }
            sceIoRmdir(full);
        } else {
            sceIoRemove(full);
        }
    }
    sceIoDclose(dfd);
}

int dxt_cache_count_entries(void) {
    SceUID dfd = sceIoDopen(DXT_DIR);
    if (dfd < 0) return 0;
    int count = 0;
    SceIoDirent ent;
    while (sceIoDread(dfd, &ent) > 0) {
        if (!ent.d_name[0] || ent.d_name[0] == '.') continue;
        if (SCE_S_ISDIR(ent.d_stat.st_mode)) {
            char full[300];
            snprintf(full, sizeof(full), "%s/%s", DXT_DIR, ent.d_name);
            SceUID sfd = sceIoDopen(full);
            if (sfd >= 0) {
                SceIoDirent sent;
                while (sceIoDread(sfd, &sent) > 0) {
                    if (!sent.d_name[0] || sent.d_name[0] == '.') continue;
                    const char *ext = strrchr(sent.d_name, '.');
                    if (ext && strcasecmp(ext, ".mfd") == 0) count++;
                }
                sceIoDclose(sfd);
            }
        } else {
            const char *ext = strrchr(ent.d_name, '.');
            if (ext && strcasecmp(ext, ".mfd") == 0) count++;
        }
    }
    sceIoDclose(dfd);
    return count;
}
