#include "scanner/scanner.h"
#include "scanner/crc.h"
#include "core/systems.h"
#include "core/config.h"
#include "core/cache.h"
#include "platform/vita_sys.h"
#include "platform/vita_db.h"

#include <psp2/io/fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <zlib.h>

static void clean_vita_title(char *s) {
    char *w = s;
    for (const char *r = s; *r; ) {
        if ((unsigned char)r[0] == 0xE2 && (unsigned char)r[1] == 0x84 && (unsigned char)r[2] == 0xA2) {
            r += 3; continue; /* TM */
        }
        if ((unsigned char)r[0] == 0xC2 && (unsigned char)r[1] == 0xAE) {
            r += 2; continue; /* (R) */
        }
        *w++ = (*r == '\n' || *r == '\r') ? ' ' : *r;
        r++;
    }
    *w = '\0';
}

static void strip_ext(const char *fn, char *out, size_t max_len) {
    snprintf(out, max_len, "%s", fn);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
}

static void strip_region_tags(const char *src, char *out, size_t max_len) {
    size_t j = 0;
    int paren = 0, brack = 0;
    for (size_t i = 0; src[i] && j + 1 < max_len; i++) {
        char c = src[i];
        if (c == '(') { paren++; continue; }
        if (c == ')' && paren > 0) { paren--; continue; }
        if (c == '[') { brack++; continue; }
        if (c == ']' && brack > 0) { brack--; continue; }
        if (paren == 0 && brack == 0) out[j++] = c;
    }
    while (j > 0 && (out[j - 1] == ' ' || out[j - 1] == '\t')) j--;
    out[j] = '\0';
    if (!out[0]) snprintf(out, max_len, "%s", src);
}

static bool is_excluded_rom_ext(const char *fn) {
    static const char *excl[] = {
        ".sav", ".srm", ".eep", ".fla", ".rtc", ".dsv",
        ".st0", ".st1", ".st2", ".sta", ".state", ".sgm",
        ".sr0", ".ss0", ".ss1", ".ss2", ".sv0", ".sv1",
        ".qs0", ".qs1", ".qs2", ".bsv", ".mpk", ".sra",
        ".mcr", ".mem", ".mc", ".mcd", ".vmp", ".vmu",
        ".vms", ".dci", ".nv", ".nvm", ".nvram", ".hi",
        ".sna", ".szx", ".replay", ".cfg"
    };
    const char *ext = strrchr(fn, '.');
    if (!ext) return false;
    for (size_t i = 0; i < sizeof(excl) / sizeof(excl[0]); i++) {
        if (strcasecmp(ext, excl[i]) == 0) return true;
    }
    return false;
}

static bool str_contains_ci_local(const char *hay, const char *needle) {
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        if (strncasecmp(p, needle, nl) == 0) return true;
    }
    return false;
}

static void sanitize_art_name(const char *src, char *dst, size_t max_len) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < max_len; i++) {
        char c = src[i];
        if (c == '&' || c == '*' || c == '/' || c == ':' || c == '`' ||
            c == '<' || c == '>' || c == '?' || c == '\\' || c == '|' ||
            c == '"' || c == '\r' || c == '\n') {
            dst[j++] = '_';
        } else {
            dst[j++] = c;
        }
    }
    dst[j] = '\0';
    while (j > 0 && (dst[j - 1] == ' ' || dst[j - 1] == '\t')) dst[--j] = '\0';
}

void scanner_resolve_artwork_paths(GameEntry *g) {
    if (!g) return;
    if (g->app_type_default == 0 && g->app_type != 0 && config_get_override_apptype(g->name) < 0) {
        g->app_type_default = g->app_type;
    }
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd) return;

    snprintf(g->cover_path_local, sizeof(g->cover_path_local), "%s/%s/", MF_COVERS_DIR, sd->cover_folder);
    snprintf(g->snap_path_local,  sizeof(g->snap_path_local),  "%s/%s/", MF_BACKGROUNDS_DIR, sd->cover_folder);
    snprintf(g->cover_path_online,sizeof(g->cover_path_online),"%s", sd->online_cover_url ? sd->online_cover_url : "");
    snprintf(g->snap_path_online, sizeof(g->snap_path_online), "%s", sd->online_snap_url ? sd->online_snap_url : "");

    char san_title[256];
    sanitize_art_name(g->apptitle, san_title, sizeof(san_title));
    const char *cands[4] = {
        g->apptitle,
        san_title,
        g->name_title_search,
        g->name
    };
    static const char *exts[2] = { ".png", ".jpg" };

    g->has_cover = false;
    g->icon2_path[0] = '\0';
    for (int ci = 0; ci < 4 && !g->has_cover; ci++) {
        if (!cands[ci] || !cands[ci][0]) continue;
        for (int ei = 0; ei < 2 && !g->has_cover; ei++) {
            char probe[512];
            snprintf(probe, sizeof(probe), "%s%s%s", g->cover_path_local, cands[ci], exts[ei]);
            if (sys_does_file_exist(probe)) {
                snprintf(g->icon_path, sizeof(g->icon_path), "%s", probe);
                g->has_cover = true;
            }
        }
    }
    /* Also resolve optional square cover (<name>_sq.png/.jpg from SteamGridDB) for square views */
    for (int ci = 0; ci < 4 && !g->icon2_path[0]; ci++) {
        if (!cands[ci] || !cands[ci][0]) continue;
        for (int ei = 0; ei < 2 && !g->icon2_path[0]; ei++) {
            char probe[512];
            snprintf(probe, sizeof(probe), "%s%s_sq%s", g->cover_path_local, cands[ci], exts[ei]);
            if (sys_does_file_exist(probe)) {
                snprintf(g->icon2_path, sizeof(g->icon2_path), "%s", probe);
            }
        }
    }
    if (!g->has_cover && g->icon2_path[0]) {
        snprintf(g->icon_path, sizeof(g->icon_path), "%s", g->icon2_path);
        g->has_cover = true;
    }

    if (!g->has_cover && (g->app_type == 0 || g->app_type == 1 || g->app_type_default == 0 || g->app_type_default == 1)) {
        char meta[512], sicon[512], sicon_u[512];
        snprintf(meta, sizeof(meta), "ur0:/appmeta/%s/icon0.png", g->name);
        snprintf(sicon, sizeof(sicon), "%s/sce_sys/icon0.png", g->game_path);
        snprintf(sicon_u, sizeof(sicon_u), "%s/sce_sys/ICON0.PNG", g->game_path);
        if (sys_does_file_exist(meta)) {
            snprintf(g->icon_path, sizeof(g->icon_path), "%s", meta);
            g->has_cover = true;
        } else if (sys_does_file_exist(sicon)) {
            snprintf(g->icon_path, sizeof(g->icon_path), "%s", sicon);
            g->has_cover = true;
        } else if (sys_does_file_exist(sicon_u)) {
            snprintf(g->icon_path, sizeof(g->icon_path), "%s", sicon_u);
            g->has_cover = true;
        }
    } else if (!g->has_cover && g->app_type == 42) {
        char sicon[512];
        snprintf(sicon, sizeof(sicon), "vs0:/app/%s/sce_sys/icon0.png", g->name);
        if (sys_does_file_exist(sicon)) {
            snprintf(g->icon_path, sizeof(g->icon_path), "%s", sicon);
            g->has_cover = true;
        }
    } else if (!g->has_cover && g->app_type == 39) {
        char pic[512];
        snprintf(pic, sizeof(pic), "ur0:/appmeta/%s/pic0.png", g->name);
        if (sys_does_file_exist(pic)) {
            snprintf(g->icon_path, sizeof(g->icon_path), "%s", pic);
            g->has_cover = true;
        }
    }

    if (!g->has_cover) {
        const char *miss = sd->missing_cover;
        if (g->app_type == 14 && g_app.cfg.setLanguage == 1) miss = "missing_cover_md_usa.png";
        else if (g->app_type == 11 && g_app.cfg.setLanguage == 1) miss = "missing_cover_dreamcast_usa.png";
        else if (g->app_type == 11 && (g_app.cfg.setLanguage == 9 || g_app.cfg.setLanguage == 19)) miss = "missing_cover_dreamcast_jpn.png";

        char mp[256];
        snprintf(mp, sizeof(mp), "app0:/DATA/%s", miss);
        if (sys_does_file_exist(mp)) snprintf(g->icon_path, sizeof(g->icon_path), "%s", mp);
        else snprintf(g->icon_path, sizeof(g->icon_path), "app0:/DATA/noimg.png");
    }
}

static bool is_ignored_vita_id(const char *id) {
    return strstr(id, "RETROFLOW") || strstr(id, "RETROMD01") ||
           strstr(id, "MODFLWC01") || strstr(id, "RETROLNCR") ||
           strstr(id, "ADRLANCHR") ||
           (strncmp(id, "PSPEMU", 6) == 0 && isdigit((unsigned char)id[6]));
}

static void add_vita_entry(const char *base_dir, const char *dir_name, bool is_cart) {
    if (is_ignored_vita_id(dir_name)) return;
    char sfo_path[512];
    snprintf(sfo_path, sizeof(sfo_path), "%s/%s/sce_sys/param.sfo", base_dir, dir_name);
    if (!sys_does_file_exist(sfo_path)) {
        snprintf(sfo_path, sizeof(sfo_path), "%s/%s/sce_sys/PARAM.SFO", base_dir, dir_name);
    }
    SfoInfo sfo;
    if (!sys_extract_sfo(sfo_path, &sfo)) {
        char eb1[512], eb2[512];
        snprintf(eb1, sizeof(eb1), "%s/%s/eboot.bin", base_dir, dir_name);
        snprintf(eb2, sizeof(eb2), "%s/%s/EBOOT.BIN", base_dir, dir_name);
        if (!sys_does_file_exist(eb1) && !sys_does_file_exist(eb2)) return;
        memset(&sfo, 0, sizeof(sfo));
    }

    GameEntry g;
    memset(&g, 0, sizeof(g));
    snprintf(g.name, sizeof(g.name), "%s", dir_name);
    snprintf(g.game_path, sizeof(g.game_path), "%s/%s", base_dir, dir_name);
    g.is_directory = true;
    g.is_cartridge = is_cart;

    const char *raw_t = sfo.stitle[0] ? sfo.stitle : (sfo.title[0] ? sfo.title : dir_name);
    snprintf(g.apptitle, sizeof(g.apptitle), "%s", raw_t);
    clean_vita_title(g.apptitle);
    snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", dir_name);

    bool is_psvita_retail = (strncmp(dir_name, "PCS", 3) == 0 && strncmp(dir_name, "PCSI", 4) != 0);
    int def_type = is_psvita_retail ? 1 : 0;
    g.app_type_default = def_type;

    int ov = config_get_override_apptype(dir_name);
    g.app_type = (ov >= 0 && ov < 48) ? ov : def_type;

    scanner_resolve_artwork_paths(&g);
    gamelist_add(&g_app.by_apptype[g.app_type], &g);
}

static void scan_vita_apps(ScanProgressCb progress_cb, int step, int total_steps) {
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir("ux0:/app", &ents);
    for (int i = 0; i < n; i++) {
        if (ents[i].is_dir) {
            if (progress_cb && (i & 3) == 0) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Scanning PS Vita apps (%d/%d)...", i + 1, n);
                progress_cb(step * 1000 + i * 1000 / n, total_steps * 1000, msg);
            }
            add_vita_entry("ux0:/app", ents[i].name, false);
        }
    }
    sys_free_dir_list(ents);

    char cart_id[32];
    if (g_app.cfg.setScanCartridges && scanner_get_inserted_cartridge_id(cart_id, sizeof(cart_id))) {
        add_vita_entry("gro0:/app", cart_id, true);
    }
}

/* ---------- PSP ISO / CSO PARAM.SFO Reader ---------- */

typedef struct {
    FILE *fp;
    bool is_cso;
    uint32_t block_size;
    uint32_t total_blocks;
    uint8_t index_shift;
    uint32_t *offsets;
} IsoReader;

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}

static bool iso_open(IsoReader *r, const char *path) {
    memset(r, 0, sizeof(*r));
    r->fp = fopen(path, "rb");
    if (!r->fp) return false;

    uint8_t hdr[24];
    if (fread(hdr, 1, sizeof(hdr), r->fp) != sizeof(hdr)) {
        fclose(r->fp); r->fp = NULL;
        return false;
    }
    if (memcmp(hdr, "CISO", 4) == 0) {
        uint64_t total_bytes = rd_le64(hdr + 8);
        uint32_t blk_sz = rd_le32(hdr + 16);
        uint8_t idx_shift = hdr[21];
        if (blk_sz < 2048 || blk_sz > 65536 || (blk_sz % 2048) != 0) {
            fclose(r->fp); r->fp = NULL;
            return false;
        }
        uint64_t nblk64 = total_bytes / blk_sz;
        if (nblk64 == 0 || nblk64 > 2000000ULL) {
            fclose(r->fp); r->fp = NULL;
            return false;
        }
        r->is_cso = true;
        r->block_size = blk_sz;
        r->total_blocks = (uint32_t)nblk64;
        r->index_shift = idx_shift;
        size_t tbl_cnt = (size_t)r->total_blocks + 1;
        r->offsets = (uint32_t *)malloc(tbl_cnt * sizeof(uint32_t));
        if (!r->offsets) { fclose(r->fp); r->fp = NULL; return false; }
        if (fread(r->offsets, sizeof(uint32_t), tbl_cnt, r->fp) != tbl_cnt) {
            free(r->offsets); r->offsets = NULL;
            fclose(r->fp); r->fp = NULL;
            return false;
        }
        for (size_t i = 0; i < tbl_cnt; i++) {
            uint8_t *bp = (uint8_t *)&r->offsets[i];
            r->offsets[i] = rd_le32(bp);
        }
    }
    return true;
}

static void iso_close(IsoReader *r) {
    if (r->offsets) { free(r->offsets); r->offsets = NULL; }
    if (r->fp) { fclose(r->fp); r->fp = NULL; }
}

static bool iso_read_sector(IsoReader *r, uint32_t lba, uint8_t out_sec[2048]) {
    if (!r->fp) return false;
    uint64_t byte_off = (uint64_t)lba * 2048ULL;
    if (!r->is_cso) {
        if (fseek(r->fp, (long)byte_off, SEEK_SET) != 0) return false;
        return fread(out_sec, 1, 2048, r->fp) == 2048;
    }

    uint32_t blk = (uint32_t)(byte_off / r->block_size);
    uint32_t in_blk = (uint32_t)(byte_off % r->block_size);
    if (blk >= r->total_blocks) return false;

    uint32_t raw_idx = r->offsets[blk];
    uint32_t nxt_idx = r->offsets[blk + 1];
    bool uncomp = (raw_idx & 0x80000000U) != 0;
    uint64_t fpos = (uint64_t)(raw_idx & 0x7FFFFFFFU) << r->index_shift;
    uint64_t fnext = (uint64_t)(nxt_idx & 0x7FFFFFFFU) << r->index_shift;

    if (uncomp) {
        if (fseek(r->fp, (long)(fpos + in_blk), SEEK_SET) != 0) return false;
        return fread(out_sec, 1, 2048, r->fp) == 2048;
    }
    if (fnext <= fpos || fnext - fpos > (uint64_t)r->block_size * 2ULL + 512ULL) return false;
    size_t csize = (size_t)(fnext - fpos);
    uint8_t *cbuf = (uint8_t *)malloc(csize);
    uint8_t *ubuf = (uint8_t *)malloc(r->block_size);
    if (!cbuf || !ubuf) { free(cbuf); free(ubuf); return false; }

    bool ok = false;
    if (fseek(r->fp, (long)fpos, SEEK_SET) == 0 && fread(cbuf, 1, csize, r->fp) == csize) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        zs.next_in = cbuf;
        zs.avail_in = (uInt)csize;
        zs.next_out = ubuf;
        zs.avail_out = (uInt)r->block_size;
        if (inflateInit2(&zs, -MAX_WBITS) == Z_OK) {
            int ret = inflate(&zs, Z_FINISH);
            if ((ret == Z_STREAM_END || zs.total_out >= in_blk + 2048)) {
                memcpy(out_sec, ubuf + in_blk, 2048);
                ok = true;
            }
            inflateEnd(&zs);
        }
    }
    free(cbuf);
    free(ubuf);
    return ok;
}

static bool iso_find_entry(IsoReader *r, uint32_t dir_lba, uint32_t dir_size,
                           const char *name, uint32_t *out_lba, uint32_t *out_size, bool *out_dir) {
    uint32_t nsec = (dir_size + 2047U) / 2048U;
    if (nsec > 64U) nsec = 64U;
    size_t tlen = strlen(name);
    uint8_t sec[2048];
    for (uint32_t s = 0; s < nsec; s++) {
        if (!iso_read_sector(r, dir_lba + s, sec)) return false;
        uint32_t pos = 0;
        while (pos < 2048U) {
            uint8_t rlen = sec[pos];
            if (rlen == 0) break;
            if (pos + rlen > 2048U || rlen < 34) break;
            uint8_t nlen = sec[pos + 32];
            if (pos + 33U + nlen <= 2048U) {
                const char *ename = (const char *)(sec + pos + 33);
                size_t cmp_len = nlen;
                for (size_t k = 0; k < nlen; k++) {
                    if (ename[k] == ';') { cmp_len = k; break; }
                }
                if (cmp_len == tlen && strncasecmp(ename, name, cmp_len) == 0) {
                    *out_lba = rd_le32(sec + pos + 2);
                    *out_size = rd_le32(sec + pos + 10);
                    *out_dir = (sec[pos + 25] & 0x02) != 0;
                    return true;
                }
            }
            pos += rlen;
        }
    }
    return false;
}

static bool read_psp_iso_sfo(const char *path, SfoInfo *out) {
    if (!path || !out) return false;
    memset(out, 0, sizeof(*out));

    IsoReader r;
    if (!iso_open(&r, path)) return false;

    bool ok = false;
    uint8_t pvd[2048];
    if (iso_read_sector(&r, 16, pvd) && pvd[0] == 1 && memcmp(pvd + 1, "CD001", 5) == 0) {
        uint32_t root_lba = rd_le32(pvd + 156 + 2);
        uint32_t root_size = rd_le32(pvd + 156 + 10);
        uint32_t psp_lba = 0, psp_size = 0;
        bool psp_dir = false;
        if (iso_find_entry(&r, root_lba, root_size, "PSP_GAME", &psp_lba, &psp_size, &psp_dir) && psp_dir) {
            uint32_t sfo_lba = 0, sfo_size = 0;
            bool sfo_dir = false;
            if (iso_find_entry(&r, psp_lba, psp_size, "PARAM.SFO", &sfo_lba, &sfo_size, &sfo_dir) &&
                !sfo_dir && sfo_size > 16 && sfo_size <= 262144U) {
                uint32_t nsec = (sfo_size + 2047U) / 2048U;
                uint8_t *buf = (uint8_t *)malloc((size_t)nsec * 2048U);
                if (buf) {
                    bool r_ok = true;
                    for (uint32_t s = 0; s < nsec; s++) {
                        if (!iso_read_sector(&r, sfo_lba + s, buf + (size_t)s * 2048U)) {
                            r_ok = false; break;
                        }
                    }
                    if (r_ok) ok = sys_extract_sfo_mem(buf, sfo_size, out);
                    free(buf);
                }
            }
        }
    }
    iso_close(&r);
    return ok && out->valid;
}

static bool normalize_amiga_version(const char *stem, char *out, size_t max_len) {
    /* Match _v<digits><punct><digits> as in index.lua (_v[%d]+[%p][%d]) */
    for (size_t i = 0; stem[i]; i++) {
        if (stem[i] == '_' && (stem[i + 1] == 'v' || stem[i + 1] == 'V') && isdigit((unsigned char)stem[i + 2])) {
            size_t j = i + 2;
            while (isdigit((unsigned char)stem[j])) j++;
            if (stem[j] && ispunct((unsigned char)stem[j]) && isdigit((unsigned char)stem[j + 1])) {
                size_t k = j + 1;
                /* Include trailing single/multi digits in version token if followed by end or _ */
                while (isdigit((unsigned char)stem[k])) k++;
                snprintf(out, max_len, "%.*s_vX.X%s", (int)i, stem, stem + k);
                return true;
            }
        }
    }
    snprintf(out, max_len, "%s", stem);
    return false;
}

static void scan_psp_dir(const char *dir_path, bool is_iso_dir) {
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(dir_path, &ents);
    for (int i = 0; i < n; i++) {
        if (ents[i].name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ents[i].name);

        if (is_iso_dir && !ents[i].is_dir) {
            const char *ext = strrchr(ents[i].name, '.');
            if (!ext) continue;
            if (strcasecmp(ext, ".iso") != 0 && strcasecmp(ext, ".cso") != 0 &&
                strcasecmp(ext, ".zso") != 0 && strcasecmp(ext, ".dax") != 0) continue;

            GameEntry g;
            memset(&g, 0, sizeof(g));
            char stem[256];
            strip_ext(ents[i].name, stem, sizeof(stem));

            SfoInfo sfo;
            bool got_sfo = false;
            if (strcasecmp(ext, ".iso") == 0 || strcasecmp(ext, ".cso") == 0) {
                got_sfo = read_psp_iso_sfo(full, &sfo);
            }

            if (got_sfo) {
                snprintf(g.name, sizeof(g.name), "%s", sfo.title_id[0] ? sfo.title_id : stem);
                if (sfo.title[0]) {
                    char clean[256];
                    snprintf(clean, sizeof(clean), "%s", sfo.title);
                    clean_vita_title(clean);
                    strip_region_tags(clean, g.apptitle, sizeof(g.apptitle));
                } else {
                    strip_region_tags(stem, g.apptitle, sizeof(g.apptitle));
                }
            } else {
                snprintf(g.name, sizeof(g.name), "%s", stem);
                strip_region_tags(stem, g.apptitle, sizeof(g.apptitle));
            }
            snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", g.apptitle);
            snprintf(g.game_path, sizeof(g.game_path), "%s", full);
            g.app_type_default = 2;
            {
                int ov = config_get_override_apptype(g.name);
                g.app_type = (ov >= 0 && ov < 48) ? ov : 2;
            }
            scanner_resolve_artwork_paths(&g);
            gamelist_add(&g_app.by_apptype[g.app_type], &g);
        } else if (!is_iso_dir && ents[i].is_dir) {
            char pbp[544];
            snprintf(pbp, sizeof(pbp), "%s/EBOOT.PBP", full);
            if (!sys_does_file_exist(pbp)) {
                snprintf(pbp, sizeof(pbp), "%s/eboot.pbp", full);
                if (!sys_does_file_exist(pbp)) continue;
            }

            SfoInfo sfo;
            char pic1[512] = "";
            if (g_app.cfg.setPSPExtractBG) {
                snprintf(pic1, sizeof(pic1), "%s/Sony - PlayStation Portable/%s.png", MF_BACKGROUNDS_DIR, ents[i].name);
                if (sys_does_file_exist(pic1)) pic1[0] = '\0';
            }
            if (!sys_extract_pbp_sfo_and_icon(pbp, &sfo, NULL, pic1[0] ? pic1 : NULL)) {
                memset(&sfo, 0, sizeof(sfo));
            }
            bool is_ps1 = (strcmp(sfo.category, "ME") == 0);
            int target_t = is_ps1 ? 3 : 2;

            GameEntry g;
            memset(&g, 0, sizeof(g));
            snprintf(g.name, sizeof(g.name), "%s", sfo.title_id[0] ? sfo.title_id : ents[i].name);
            snprintf(g.apptitle, sizeof(g.apptitle), "%s", sfo.title[0] ? sfo.title : ents[i].name);
            clean_vita_title(g.apptitle);
            snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", g.apptitle);
            snprintf(g.game_path, sizeof(g.game_path), "%s", full);
            g.is_directory = true;
            g.app_type_default = target_t;
            {
                int ov = config_get_override_apptype(g.name);
                g.app_type = (ov >= 0 && ov < 48) ? ov : target_t;
            }
            scanner_resolve_artwork_paths(&g);
            gamelist_add(&g_app.by_apptype[g.app_type], &g);
        }
    }
    sys_free_dir_list(ents);
}

static bool ext_allowed_by_sysdef(const SystemDef *sd, const char *fn) {
    if (is_excluded_rom_ext(fn)) return false;
    if (str_contains_ci_local(fn, "bios")) return false;
    if (!sd->scan_exts[0]) return true;
    const char *ext = strrchr(fn, '.');
    if (!ext) return false;
    for (int i = 0; sd->scan_exts[i]; i++) {
        if (strcasecmp(ext, sd->scan_exts[i]) == 0) return true;
    }
    return false;
}

static void scan_rom_dir_recursive(const SystemDef *sd, const char *dir_path, int depth, DbHandle *sql_db) {
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(dir_path, &ents);
    for (int i = 0; i < n; i++) {
        if (ents[i].name[0] == '.' || strcmp(ents[i].name, "Thumbs.db") == 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ents[i].name);

        if (ents[i].is_dir) {
            if (depth < sd->scan_depth) {
                scan_rom_dir_recursive(sd, full, depth + 1, sql_db);
            }
            continue;
        }
        if (!ext_allowed_by_sysdef(sd, ents[i].name)) continue;

        GameEntry g;
        memset(&g, 0, sizeof(g));
        strip_ext(ents[i].name, g.name, sizeof(g.name));
        snprintf(g.game_path, sizeof(g.game_path), "%s", full);
        g.app_type_default = sd->app_type;
        {
            int ov = config_get_override_apptype(g.name);
            g.app_type = (ov >= 0 && ov < 48) ? ov : sd->app_type;
        }

        char full_title[256] = "";
        bool is_amiga_lha = false;
        char norm_name[256] = "";
        if (sd->app_type == 34 || (sd->rom_dir_key && strcmp(sd->rom_dir_key, "Amiga") == 0)) {
            const char *ext = strrchr(ents[i].name, '.');
            if (ext && strcasecmp(ext, ".lha") == 0) {
                is_amiga_lha = normalize_amiga_version(g.name, norm_name, sizeof(norm_name));
            }
        }
        if (sql_db) {
            if (strcmp(g.name, "neogeo") == 0) continue;
            bool found = db_query_single_string(sql_db, "SELECT title FROM games WHERE filename = ?", g.name, full_title, sizeof(full_title));
            if (!found && is_amiga_lha) {
                found = db_query_single_string(sql_db, "SELECT title FROM games WHERE filename = ?", norm_name, full_title, sizeof(full_title));
            }
            if (!found) {
                snprintf(full_title, sizeof(full_title), "%s", is_amiga_lha ? norm_name : g.name);
            }
            if (str_contains_ci_local(full_title, "bios")) continue;
        } else {
            if (g_app.cfg.setCRCScan && sd->crc_db_name) {
                uint32_t crc = 0;
                if (crc_lookup_rom(sd->app_type, full, full_title, sizeof(full_title), &crc)) {
                    snprintf(g.crc_hex, sizeof(g.crc_hex), "%08x", crc);
                }
            }
            if (!full_title[0]) snprintf(full_title, sizeof(full_title), "%s", is_amiga_lha ? norm_name : g.name);
        }

        if (sd->app_type == 41) {
            /* Strip .p8 suffix if present */
            char *p8 = strstr(full_title, ".p8");
            if (p8) *p8 = '\0';
        }
        snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", full_title);
        strip_region_tags(full_title, g.apptitle, sizeof(g.apptitle));

        scanner_resolve_artwork_paths(&g);
        gamelist_add(&g_app.by_apptype[g.app_type], &g);
    }
    sys_free_dir_list(ents);
}

static void scan_scummvm(void) {
    size_t sz = 0;
    char *ini = (char *)sys_read_file_all("ux0:/data/scummvm/scummvm.ini", &sz);
    if (!ini) return;

    DbHandle *db = db_open_readonly("app0:/addons/scummvm_2026_03.db");
    char cur_gameid[128] = "", cur_path[512] = "";
    char *p = ini;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        size_t len = strlen(p);
        while (len > 0 && p[len - 1] == '\r') p[--len] = '\0';

        if (p[0] == '[') {
            if (cur_gameid[0] && cur_path[0] && sys_does_dir_exist(cur_path)) {
                GameEntry g; memset(&g, 0, sizeof(g));
                snprintf(g.name, sizeof(g.name), "%s", cur_gameid);
                snprintf(g.game_path, sizeof(g.game_path), "%s", cur_path);
                g.app_type_default = 40; g.is_directory = true;
                {
                    int ov = config_get_override_apptype(g.name);
                    g.app_type = (ov >= 0 && ov < 48) ? ov : 40;
                }
                if (!db || !db_query_single_string(db, "SELECT title FROM games WHERE filename = ?", cur_gameid, g.apptitle, sizeof(g.apptitle))) {
                    snprintf(g.apptitle, sizeof(g.apptitle), "%s", cur_gameid);
                }
                snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", cur_gameid);
                scanner_resolve_artwork_paths(&g);
                gamelist_add(&g_app.by_apptype[g.app_type], &g);
            }
            cur_gameid[0] = '\0';
            cur_path[0] = '\0';
        } else if (strncmp(p, "gameid=", 7) == 0) {
            snprintf(cur_gameid, sizeof(cur_gameid), "%s", p + 7);
        } else if (strncmp(p, "path=", 5) == 0) {
            snprintf(cur_path, sizeof(cur_path), "%s", p + 5);
        }
        if (!eol) break;
        p = eol + 1;
    }
    if (cur_gameid[0] && cur_path[0] && sys_does_dir_exist(cur_path)) {
        GameEntry g; memset(&g, 0, sizeof(g));
        snprintf(g.name, sizeof(g.name), "%s", cur_gameid);
        snprintf(g.game_path, sizeof(g.game_path), "%s", cur_path);
        g.app_type_default = 40; g.is_directory = true;
        {
            int ov = config_get_override_apptype(g.name);
            g.app_type = (ov >= 0 && ov < 48) ? ov : 40;
        }
        if (!db || !db_query_single_string(db, "SELECT title FROM games WHERE filename = ?", cur_gameid, g.apptitle, sizeof(g.apptitle))) {
            snprintf(g.apptitle, sizeof(g.apptitle), "%s", cur_gameid);
        }
        snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", cur_gameid);
        scanner_resolve_artwork_paths(&g);
        gamelist_add(&g_app.by_apptype[g.app_type], &g);
    }
    if (db) db_close(db);
    free(ini);
}

static void scan_psm_and_sysapps(void) {
    DbHandle *appdb = db_open_readonly("ur0:shell/db/app.db");

    /* PSM */
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir("ux0:/psm", &ents);
    for (int i = 0; i < n; i++) {
        if (!ents[i].is_dir) continue;
        if (!strstr(ents[i].name, "NPNA") && !strstr(ents[i].name, "NPOA") && !strstr(ents[i].name, "NPPA")) continue;
        char title[256] = "";
        if (appdb && db_query_single_string(appdb, "SELECT title FROM tbl_appinfo_icon WHERE titleid = ?", ents[i].name, title, sizeof(title))) {
            GameEntry g; memset(&g, 0, sizeof(g));
            snprintf(g.name, sizeof(g.name), "%s", ents[i].name);
            snprintf(g.apptitle, sizeof(g.apptitle), "%s", title);
            snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", ents[i].name);
            snprintf(g.game_path, sizeof(g.game_path), "ux0:/psm/%s", ents[i].name);
            g.app_type_default = 39; g.is_directory = true;
            {
                int ov = config_get_override_apptype(g.name);
                g.app_type = (ov >= 0 && ov < 48) ? ov : 39;
            }
            scanner_resolve_artwork_paths(&g);
            gamelist_add(&g_app.by_apptype[g.app_type], &g);
        }
    }
    sys_free_dir_list(ents);

    /* System Apps */
    static const char *npxs[] = {
        "NPXS10000","NPXS10001","NPXS10002","NPXS10003","NPXS10004","NPXS10006",
        "NPXS10008","NPXS10009","NPXS10010","NPXS10012","NPXS10013","NPXS10014",
        "NPXS10015","NPXS10026","NPXS10072","NPXS10078","NPXS10091","NPXS10094","NPXS10098"
    };
    ents = NULL;
    n = sys_list_dir("vs0:/app", &ents);
    for (int i = 0; i < n; i++) {
        if (!ents[i].is_dir) continue;
        bool allowed = false;
        for (size_t k = 0; k < sizeof(npxs) / sizeof(npxs[0]); k++) {
            if (strncmp(ents[i].name, npxs[k], strlen(npxs[k])) == 0) { allowed = true; break; }
        }
        if (!allowed) continue;

        char title[256] = "";
        bool ok = appdb && db_query_single_string(appdb, "SELECT title FROM tbl_appinfo_icon WHERE titleid = ?", ents[i].name, title, sizeof(title));
        if (!ok && strcmp(ents[i].name, "NPXS10078") == 0 && sys_does_dir_exist("vs0:/app/NPXS10012")) {
            snprintf(title, sizeof(title), "Cross-Controller");
            ok = true;
        }
        if (ok) {
            GameEntry g; memset(&g, 0, sizeof(g));
            snprintf(g.name, sizeof(g.name), "%s", ents[i].name);
            snprintf(g.apptitle, sizeof(g.apptitle), "%s", title);
            snprintf(g.name_title_search, sizeof(g.name_title_search), "%s", ents[i].name);
            snprintf(g.game_path, sizeof(g.game_path), "vs0:/app/%s", ents[i].name);
            g.app_type_default = 42; g.is_directory = true;
            {
                int ov = config_get_override_apptype(g.name);
                g.app_type = (ov >= 0 && ov < 48) ? ov : 42;
            }
            scanner_resolve_artwork_paths(&g);
            gamelist_add(&g_app.by_apptype[g.app_type], &g);
        }
    }
    sys_free_dir_list(ents);
    if (appdb) db_close(appdb);
}

static int cmp_entry_title(const void *a, const void *b) {
    const GameEntry *ga = (const GameEntry *)a;
    const GameEntry *gb = (const GameEntry *)b;
    return strcasecmp(ga->apptitle, gb->apptitle);
}

void scanner_run_full_scan(ScanProgressCb progress_cb) {
    for (int i = 0; i < 48; i++) gamelist_clear(&g_app.by_apptype[i]);

    int total_steps = sys_def_count() + 2;
    int step = 0;

    if (progress_cb) progress_cb(step * 1000, total_steps * 1000, "Scanning PS Vita apps...");
    scan_vita_apps(progress_cb, step, total_steps);
    step++;

    static const char *parts[] = { "ux0", "ur0", "imc0", "xmc0", "uma0" };
    if (progress_cb) progress_cb(step * 1000, total_steps * 1000, "Scanning PSP & PS1...");
    if (g_app.cfg.Adrenaline_roms == 5) {
        for (int p = 0; p < 5; p++) {
            char iso[128], game[128];
            snprintf(iso, sizeof(iso), "%s:/pspemu/ISO", parts[p]);
            snprintf(game, sizeof(game), "%s:/pspemu/PSP/GAME", parts[p]);
            scan_psp_dir(iso, true);
            scan_psp_dir(game, false);
        }
    } else {
        int idx = g_app.cfg.Adrenaline_roms - 1;
        if (idx < 0 || idx >= 5) idx = 0;
        char iso[128], game[128];
        snprintf(iso, sizeof(iso), "%s:/pspemu/ISO", parts[idx]);
        snprintf(game, sizeof(game), "%s:/pspemu/PSP/GAME", parts[idx]);
        scan_psp_dir(iso, true);
        scan_psp_dir(game, false);
    }
    step++;

    for (int i = 0; i < sys_def_count(); i++) {
        const SystemDef *sd = sys_def_at(i);
        if (progress_cb) progress_cb(step * 1000, total_steps * 1000, sd->cover_folder ? sd->cover_folder : "Scanning...");
        if (sd->rom_dir_key) {
            const char *rdir = sys_get_rom_dir(sd->rom_dir_key);
            if (rdir && sys_does_dir_exist(rdir)) {
                DbHandle *sqldb = NULL;
                if (sd->sqlite_db_file) {
                    char dbp[512];
                    snprintf(dbp, sizeof(dbp), "%s/%s", MF_DATABASES_DIR, sd->sqlite_db_file);
                    if (!sys_does_file_exist(dbp)) {
                        snprintf(dbp, sizeof(dbp), "app0:/addons/%s", sd->sqlite_db_file);
                    }
                    sqldb = db_open_readonly(dbp);
                }
                scan_rom_dir_recursive(sd, rdir, 0, sqldb);
                if (sqldb) db_close(sqldb);
            }
        }
        step++;
    }

    scan_scummvm();
    scan_psm_and_sysapps();
    crc_db_clear_cache();

    for (int t = 0; t < 48; t++) {
        if (g_app.by_apptype[t].count > 1) {
            qsort(g_app.by_apptype[t].items, (size_t)g_app.by_apptype[t].count, sizeof(GameEntry), cmp_entry_title);
        }
    }

    cache_save_all();
    cache_load_all();
}

static bool cache_has_vita_id(const char *id) {
    if (!id || !id[0]) return false;
    for (int t = 0; t < 48; t++) {
        const GameList *gl = &g_app.by_apptype[t];
        for (int i = 0; i < gl->count; i++) {
            if (strcmp(gl->items[i].name, id) == 0 &&
                (strncmp(gl->items[i].game_path, "ux0:/app/", 9) == 0 ||
                 strncmp(gl->items[i].game_path, "gro0:/app/", 10) == 0)) {
                return true;
            }
        }
    }
    return false;
}

/* Lightweight boot-time sync (~10ms) that detects newly installed or uninstalled
   Vita apps/homebrews even when full startupScan is disabled. */
bool scanner_quick_detect_new_vita_apps(void) {
    bool changed = false;

    /* 1. Add any newly installed ux0:/app/<id> not yet present in cache */
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir("ux0:/app", &ents);
    for (int i = 0; i < n; i++) {
        if (!ents[i].is_dir) continue;
        if (is_ignored_vita_id(ents[i].name)) continue;
        if (!cache_has_vita_id(ents[i].name)) {
            int before = 0;
            for (int t = 0; t < 48; t++) before += g_app.by_apptype[t].count;
            add_vita_entry("ux0:/app", ents[i].name, false);
            int after = 0;
            for (int t = 0; t < 48; t++) after += g_app.by_apptype[t].count;
            if (after > before) changed = true;
        }
    }
    sys_free_dir_list(ents);

    /* 2. Remove uninstalled ux0:/app/<id> entries no longer on disk */
    for (int t = 0; t < 48; t++) {
        GameList *gl = &g_app.by_apptype[t];
        for (int i = gl->count - 1; i >= 0; i--) {
            if (strncmp(gl->items[i].game_path, "ux0:/app/", 9) == 0 &&
                !sys_does_dir_exist(gl->items[i].game_path)) {
                gamelist_remove_at(gl, i);
                changed = true;
            }
        }
    }

    if (changed) {
        for (int t = 0; t < 48; t++) {
            if (g_app.by_apptype[t].count > 1) {
                qsort(g_app.by_apptype[t].items, (size_t)g_app.by_apptype[t].count,
                      sizeof(GameEntry), cmp_entry_title);
            }
        }
        cache_save_all();
        cache_rebuild_all_and_favorites();
        cache_rebuild_active_list();
    }
    return changed;
}

bool scanner_get_inserted_cartridge_id(char *out_id, int max_len) {
    if (!out_id || max_len <= 0) return false;
    out_id[0] = '\0';
    if (!sys_does_dir_exist("gro0:/app")) return false;
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir("gro0:/app", &ents);
    bool found = false;
    for (int i = 0; i < n; i++) {
        if (ents[i].is_dir && strlen(ents[i].name) == 9) {
            char eb[128], sf[128];
            snprintf(eb, sizeof(eb), "gro0:/app/%s/eboot.bin", ents[i].name);
            snprintf(sf, sizeof(sf), "gro0:/app/%s/sce_sys/param.sfo", ents[i].name);
            if (sys_does_file_exist(eb) && sys_does_file_exist(sf)) {
                snprintf(out_id, (size_t)max_len, "%s", ents[i].name);
                found = true;
                break;
            }
        }
    }
    sys_free_dir_list(ents);
    return found;
}

static char s_last_cart_id[32] = "";

void scanner_poll_cartridge(void) {
    if (!g_app.cfg.setScanCartridges) return;
    char cur[32] = "";
    scanner_get_inserted_cartridge_id(cur, sizeof(cur));
    if (strcmp(cur, s_last_cart_id) != 0) {
        snprintf(s_last_cart_id, sizeof(s_last_cart_id), "%s", cur);
        /* Remove old cartridge entries from Vita table */
        for (int i = g_app.by_apptype[1].count - 1; i >= 0; i--) {
            if (g_app.by_apptype[1].items[i].is_cartridge) {
                gamelist_remove_at(&g_app.by_apptype[1], i);
            }
        }
        if (cur[0]) {
            add_vita_entry("gro0:/app", cur, true);
        }
        cache_rebuild_all_and_favorites();
        cache_rebuild_active_list();
    }
}
