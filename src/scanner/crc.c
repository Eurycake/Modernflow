#include "scanner/crc.h"
#include "core/systems.h"
#include "platform/vita_sys.h"
#include "platform/vita_zip.h"

#include <psp2/io/fcntl.h>
#include <zlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
    uint32_t crc;
    uint32_t offset;
} __attribute__((packed)) MfcRecord;

typedef struct {
    uint8_t *raw;
    uint32_t count;
    const MfcRecord *recs;
    const char *pool;
    size_t pool_size;
} LoadedMfc;

static LoadedMfc s_mfc_cache[48];

void crc_db_clear_cache(void) {
    for (int i = 0; i < 48; i++) {
        free(s_mfc_cache[i].raw);
        memset(&s_mfc_cache[i], 0, sizeof(LoadedMfc));
    }
}

static LoadedMfc *get_mfc_for_apptype(int app_type) {
    if (app_type < 0 || app_type >= 48) return NULL;
    if (s_mfc_cache[app_type].raw) return &s_mfc_cache[app_type];

    const SystemDef *sd = sys_def_by_apptype(app_type);
    if (!sd || !sd->crc_db_name) return NULL;

    char path[256];
    snprintf(path, sizeof(path), "app0:/data/crc/%s.mfc", sd->crc_db_name);
    size_t sz = 0;
    uint8_t *buf = (uint8_t *)sys_read_file_all(path, &sz);
    if (!buf || sz < 8 || memcmp(buf, "MFC1", 4) != 0) {
        free(buf);
        return NULL;
    }

    uint32_t count = 0;
    memcpy(&count, buf + 4, 4);
    size_t hdr_sz = 8 + (size_t)count * sizeof(MfcRecord);
    if (sz <= hdr_sz) {
        free(buf);
        return NULL;
    }

    s_mfc_cache[app_type].raw = buf;
    s_mfc_cache[app_type].count = count;
    s_mfc_cache[app_type].recs = (const MfcRecord *)(buf + 8);
    s_mfc_cache[app_type].pool = (const char *)(buf + hdr_sz);
    s_mfc_cache[app_type].pool_size = sz - hdr_sz;
    return &s_mfc_cache[app_type];
}

static int cmp_mfc(const void *key, const void *elem) {
    uint32_t target = *(const uint32_t *)key;
    const MfcRecord *r = (const MfcRecord *)elem;
    if (target < r->crc) return -1;
    if (target > r->crc) return 1;
    return 0;
}

static bool compute_file_crc(int app_type, const char *path, uint32_t *out_crc) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return false;

    if (app_type == 5) {
        /* N64: 4 bytes at offset 0x10 */
        uint8_t b[4];
        sceIoLseek(fd, 0x10, SCE_SEEK_SET);
        int rd = sceIoRead(fd, b, 4);
        sceIoClose(fd);
        if (rd != 4) return false;
        *out_crc = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | (uint32_t)b[3];
        return true;
    }

    if (app_type == 7) {
        /* NES: skip 16-byte iNES header */
        uint8_t hdr[16];
        int rd = sceIoRead(fd, hdr, 16);
        if (rd != 16) { sceIoClose(fd); return false; }
        if (!(hdr[0] == 'N' && hdr[1] == 'E' && hdr[2] == 'S' && hdr[3] == 0x1A)) {
            sceIoLseek(fd, 0, SCE_SEEK_SET);
        }
    }

    uint32_t crc = crc32(0L, Z_NULL, 0);
    uint8_t buf[32768];
    int rd;
    while ((rd = sceIoRead(fd, buf, sizeof(buf))) > 0) {
        crc = crc32(crc, buf, (uInt)rd);
    }
    sceIoClose(fd);
    *out_crc = crc;
    return rd >= 0;
}

bool crc_lookup_rom(int app_type, const char *rom_path, char *out_title, int max_title, uint32_t *out_crc) {
    if (out_title && max_title > 0) out_title[0] = '\0';
    if (out_crc) *out_crc = 0;

    LoadedMfc *db = get_mfc_for_apptype(app_type);
    if (!db || db->count == 0) return false;

    uint32_t crc = 0;
    bool got = false;
    const char *ext = strrchr(rom_path, '.');
    if (ext && strcasecmp(ext, ".zip") == 0) {
        if (app_type == 5 || app_type == 7) {
            char inner[256] = "";
            if (zip_get_first_rom_crc32(rom_path, &crc, inner, sizeof(inner)) && inner[0]) {
                const char *tmp = "ux0:/data/ModernFlow/_crc_tmp.bin";
                if (zip_extract_file(rom_path, inner, tmp)) {
                    got = compute_file_crc(app_type, tmp, &crc);
                    sys_delete_file(tmp);
                }
            }
        } else {
            got = zip_get_first_rom_crc32(rom_path, &crc, NULL, 0);
        }
    } else {
        got = compute_file_crc(app_type, rom_path, &crc);
    }

    if (!got) return false;
    if (out_crc) *out_crc = crc;

    const MfcRecord *hit = (const MfcRecord *)bsearch(&crc, db->recs, db->count, sizeof(MfcRecord), cmp_mfc);
    if (!hit || hit->offset >= db->pool_size) return false;

    if (out_title && max_title > 0) {
        snprintf(out_title, (size_t)max_title, "%s", db->pool + hit->offset);
    }
    return true;
}
