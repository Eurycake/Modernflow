#include "platform/vita_zip.h"
#include "platform/vita_sys.h"

#include <psp2/io/fcntl.h>
#include <zlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    char name[512];
    uint16_t method;
    uint32_t crc32;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint32_t local_hdr_offset;
} ZipCdEntry;

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool find_eocd(SceUID fd, SceOff file_size, uint32_t *cd_offset, uint32_t *cd_size, uint16_t *num_entries) {
    size_t tail_sz = (file_size > 65557) ? 65557 : (size_t)file_size;
    if (tail_sz < 22) return false;
    uint8_t *tail = (uint8_t *)malloc(tail_sz);
    if (!tail) return false;

    sceIoLseek(fd, file_size - (SceOff)tail_sz, SCE_SEEK_SET);
    int rd = sceIoRead(fd, tail, (SceSize)tail_sz);
    bool found = false;
    if (rd >= 22) {
        for (int i = rd - 22; i >= 0; i--) {
            if (tail[i] == 0x50 && tail[i+1] == 0x4B && tail[i+2] == 0x05 && tail[i+3] == 0x06) {
                uint16_t cmt_len = rd16(tail + i + 20);
                if (i + 22 + cmt_len <= rd) {
                    *num_entries = rd16(tail + i + 10);
                    *cd_size = rd32(tail + i + 12);
                    *cd_offset = rd32(tail + i + 16);
                    found = true;
                    break;
                }
            }
        }
    }
    free(tail);
    return found;
}

static bool extract_entry_fd(SceUID fd, const ZipCdEntry *e, const char *dest_path) {
    uint8_t lfh[30];
    sceIoLseek(fd, (SceOff)e->local_hdr_offset, SCE_SEEK_SET);
    if (sceIoRead(fd, lfh, 30) != 30) return false;
    if (lfh[0] != 0x50 || lfh[1] != 0x4B || lfh[2] != 0x03 || lfh[3] != 0x04) return false;

    uint16_t fn_len = rd16(lfh + 26);
    uint16_t ex_len = rd16(lfh + 28);
    SceOff data_off = (SceOff)e->local_hdr_offset + 30 + fn_len + ex_len;
    sceIoLseek(fd, data_off, SCE_SEEK_SET);

    SceUID out = sceIoOpen(dest_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (out < 0) return false;

    bool ok = true;
    if (e->method == 0) {
        /* Stored */
        uint8_t buf[32768];
        uint32_t rem = e->uncomp_size;
        while (rem > 0) {
            uint32_t chunk = rem > sizeof(buf) ? sizeof(buf) : rem;
            int rd = sceIoRead(fd, buf, chunk);
            if (rd <= 0) { ok = false; break; }
            if (sceIoWrite(out, buf, rd) != rd) { ok = false; break; }
            g_zip_done += (uint32_t)rd;
            rem -= (uint32_t)rd;
        }
    } else if (e->method == 8) {
        /* Deflate */
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
            sceIoClose(out);
            return false;
        }
        uint8_t inbuf[16384];
        uint8_t outbuf[32768];
        uint32_t rem = e->comp_size;
        while (rem > 0) {
            uint32_t chunk = rem > sizeof(inbuf) ? sizeof(inbuf) : rem;
            int rd = sceIoRead(fd, inbuf, chunk);
            if (rd <= 0) { ok = false; break; }
            rem -= (uint32_t)rd;
            zs.next_in = inbuf;
            zs.avail_in = (uInt)rd;
            do {
                zs.next_out = outbuf;
                zs.avail_out = sizeof(outbuf);
                int ret = inflate(&zs, Z_NO_FLUSH);
                if (ret == Z_STREAM_ERROR || ret == Z_DATA_ERROR || ret == Z_MEM_ERROR) {
                    ok = false;
                    break;
                }
                uInt have = sizeof(outbuf) - zs.avail_out;
                g_zip_done += have;
                if (have > 0 && sceIoWrite(out, outbuf, (int)have) != (int)have) {
                    ok = false;
                    break;
                }
            } while (zs.avail_out == 0 && ok);
            if (!ok) break;
        }
        inflateEnd(&zs);
    } else {
        ok = false;
    }

    sceIoClose(out);
    if (!ok) sceIoRemove(dest_path);
    return ok;
}

volatile uint32_t g_zip_done = 0, g_zip_total = 0;

static bool iterate_cd(const char *zip_path,
                       bool (*cb)(SceUID fd, const ZipCdEntry *e, void *ctx),
                       void *ctx) {
    SceUID fd = sceIoOpen(zip_path, SCE_O_RDONLY, 0);
    if (fd < 0) return false;
    SceOff fsz = sceIoLseek(fd, 0, SCE_SEEK_END);
    uint32_t cd_off = 0, cd_sz = 0;
    uint16_t count = 0;
    if (!find_eocd(fd, fsz, &cd_off, &cd_sz, &count) || cd_sz > 32 * 1024 * 1024) {
        sceIoClose(fd);
        return false;
    }
    uint8_t *cd = (uint8_t *)malloc(cd_sz);
    if (!cd) {
        sceIoClose(fd);
        return false;
    }
    sceIoLseek(fd, (SceOff)cd_off, SCE_SEEK_SET);
    int rd = sceIoRead(fd, cd, cd_sz);
    bool ok = (rd == (int)cd_sz);

    uint32_t pos = 0;
    for (uint16_t i = 0; ok && i < count && pos + 46 <= cd_sz; i++) {
        const uint8_t *p = cd + pos;
        if (p[0] != 0x50 || p[1] != 0x4B || p[2] != 0x01 || p[3] != 0x02) break;
        ZipCdEntry e;
        memset(&e, 0, sizeof(e));
        e.method = rd16(p + 10);
        e.crc32 = rd32(p + 16);
        e.comp_size = rd32(p + 20);
        e.uncomp_size = rd32(p + 24);
        uint16_t fn_len = rd16(p + 28);
        uint16_t ex_len = rd16(p + 30);
        uint16_t cm_len = rd16(p + 32);
        e.local_hdr_offset = rd32(p + 42);
        if (pos + 46 + fn_len > cd_sz) break;
        size_t cp = fn_len < sizeof(e.name) - 1 ? fn_len : sizeof(e.name) - 1;
        memcpy(e.name, p + 46, cp);
        e.name[cp] = '\0';
        pos += 46 + fn_len + ex_len + cm_len;
        if (!cb(fd, &e, ctx)) break;
    }

    free(cd);
    sceIoClose(fd);
    return ok;
}

typedef struct {
    const char *target;
    const char *dest;
    bool extracted;
} ExtractOneCtx;

static bool cb_extract_one(SceUID fd, const ZipCdEntry *e, void *ctx) {
    ExtractOneCtx *c = (ExtractOneCtx *)ctx;
    if (strcmp(e->name, c->target) == 0) {
        c->extracted = extract_entry_fd(fd, e, c->dest);
        return false;
    }
    return true;
}

bool zip_extract_file(const char *zip_path, const char *entry_name, const char *dest_path) {
    ExtractOneCtx ctx = { entry_name, dest_path, false };
    iterate_cd(zip_path, cb_extract_one, &ctx);
    return ctx.extracted;
}

typedef struct {
    const char *dest_dir;
    bool ok;
} ExtractAllCtx;

static bool cb_sum(SceUID fd, const ZipCdEntry *e, void *ctx) {
    (void)fd; (void)ctx;
    g_zip_total += e->uncomp_size;
    return true;
}

static bool cb_extract_all(SceUID fd, const ZipCdEntry *e, void *ctx) {
    ExtractAllCtx *c = (ExtractAllCtx *)ctx;
    if (!e->name[0] || strstr(e->name, "..")) return true;
    size_t nlen = strlen(e->name);
    char full[768];
    snprintf(full, sizeof(full), "%s/%s", c->dest_dir, e->name);
    if (e->name[nlen - 1] == '/') {
        sys_create_dir_recursive(full);
        return true;
    }
    char parent[768];
    snprintf(parent, sizeof(parent), "%s", full);
    char *slash = strrchr(parent, '/');
    if (slash) {
        *slash = '\0';
        sys_create_dir_recursive(parent);
    }
    if (!extract_entry_fd(fd, e, full)) {
        c->ok = false;
        return false;
    }
    return true;
}

bool zip_extract_all(const char *zip_path, const char *dest_dir) {
    sys_create_dir_recursive(dest_dir);
    ExtractAllCtx ctx = { dest_dir, true };
    g_zip_done = g_zip_total = 0;
    iterate_cd(zip_path, cb_sum, NULL);
    g_zip_done = 0;
    if (!iterate_cd(zip_path, cb_extract_all, &ctx)) return false;
    return ctx.ok;
}

typedef struct {
    uint32_t crc;
    char name[512];
    size_t max_name;
    bool found;
} FirstCrcCtx;

static bool cb_first_crc(SceUID fd, const ZipCdEntry *e, void *ctx) {
    (void)fd;
    FirstCrcCtx *c = (FirstCrcCtx *)ctx;
    size_t nlen = strlen(e->name);
    if (nlen == 0 || e->name[nlen - 1] == '/') return true;
    c->crc = e->crc32;
    if (c->max_name > 0) {
        snprintf(c->name, c->max_name, "%s", e->name);
    }
    c->found = true;
    return false;
}

bool zip_get_first_rom_crc32(const char *zip_path, uint32_t *out_crc, char *out_name, size_t max_name) {
    FirstCrcCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.max_name = sizeof(ctx.name);
    iterate_cd(zip_path, cb_first_crc, &ctx);
    if (!ctx.found) return false;
    if (out_crc) *out_crc = ctx.crc;
    if (out_name && max_name > 0) snprintf(out_name, max_name, "%s", ctx.name);
    return true;
}
