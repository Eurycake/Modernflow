#include "ui/art_index.h"
#include "ui/ui_common.h"
#include <psp2/kernel/threadmgr.h>
#include "scanner/scanner.h"
#include "scanner/crc.h"
#include "core/systems.h"
#include "core/retroflow_import.h"
#include "core/config.h"
#include "core/debug_log.h"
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
            r += 3; continue;
        }
        if ((unsigned char)r[0] == 0xC2 && (unsigned char)r[1] == 0xAE) {
            r += 2; continue;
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
static bool is_doc_md_file(const char *fn) {
    const char *ext = strrchr(fn, '.');
    if (!ext || strcasecmp(ext, ".md") != 0) return false;
    static const char *docs[] = {
        "readme.md", "changelog.md", "changes.md", "license.md", "licence.md",
        "history.md", "notes.md", "credits.md", "faq.md", "contributing.md",
        "install.md", "todo.md", "guide.md", "manual.md", "info.md", "docs.md"
    };
    for (size_t i = 0; i < sizeof(docs) / sizeof(docs[0]); i++) {
        if (strcasecmp(fn, docs[i]) == 0) return true;
    }
    return false;
}
static bool is_excluded_rom_ext(const char *fn) {
    if (is_doc_md_file(fn)) return true;
    static const char *excl[] = {
        ".sav", ".srm", ".eep", ".fla", ".rtc", ".dsv",
        ".st0", ".st1", ".st2", ".sta", ".state", ".sgm",
        ".sr0", ".ss0", ".ss1", ".ss2", ".sv0", ".sv1",
        ".qs0", ".qs1", ".qs2", ".bsv", ".mpk", ".sra",
        ".mcr", ".mem", ".mc", ".mcd", ".vmp", ".vmu",
        ".vms", ".dci", ".nv", ".nvm", ".nvram", ".hi",
        ".sna", ".szx", ".replay", ".cfg",
        ".txt", ".nfo", ".diz", ".xml", ".json", ".ini",
        ".log", ".url", ".lnk", ".pdf", ".doc", ".docx",
        ".rtf", ".htm", ".html", ".db", ".lua", ".sh", ".bat",
        ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".tga", ".webp",
        ".ico", ".dds", ".mp3", ".ogg", ".wav", ".flac", ".mp4",
        ".mkv", ".avi", ".ttf", ".otf", ".fnt", ".bak", ".old",
        ".tmp", ".md5", ".sha1", ".sfv", ".torrent", ".dat"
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
static bool is_psp_title_id(const char *s) {
    if (!s) return false;
    size_t len = strlen(s);
    if (len == 9) {
        for (int i = 0; i < 4; i++) if (!isalpha((unsigned char)s[i])) return false;
        for (int i = 4; i < 9; i++) if (!isdigit((unsigned char)s[i])) return false;
        return true;
    }
    if (len == 10 && s[4] == '-') {
        for (int i = 0; i < 4; i++) if (!isalpha((unsigned char)s[i])) return false;
        for (int i = 5; i < 10; i++) if (!isdigit((unsigned char)s[i])) return false;
        return true;
    }
    return false;
}
static bool psp_id_variant(const char *in, char *out, size_t max_len) {
    if (out && max_len > 0) out[0] = '\0';
    if (!in || !out || max_len < 12) return false;
    if (!is_psp_title_id(in)) return false;
    size_t len = strlen(in);
    if (len == 9) {
        snprintf(out, max_len, "%.4s-%s", in, in + 4);
        return true;
    }
    if (len == 10 && in[4] == '-') {
        snprintf(out, max_len, "%.4s%s", in, in + 5);
        return true;
    }
    return false;
}
static bool psp_id_claimed_elsewhere(int app_type, const char *tid, const char *self_path) {
    if (app_type < 0 || app_type >= 48 || !tid || !tid[0]) return false;
    const GameList *list = &g_app.by_apptype[app_type];
    for (int i = 0; i < list->count; i++) {
        if (strcasecmp(list->items[i].name, tid) == 0 &&
            (!self_path || !self_path[0] || strcmp(list->items[i].game_path, self_path) != 0)) {
            return true;
        }
    }
    return false;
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
    char san_title[256], alt_id[32];
    const char *art_t = cache_art_title(g);
    sanitize_art_name(art_t, san_title, sizeof(san_title));
    alt_id[0] = '\0';
    if (g->app_type == 2 || g->app_type == 3) {
        psp_id_variant(g->name, alt_id, sizeof(alt_id));
    }
    const char *cands[5] = {
        art_t,
        san_title,
        g->name_title_search,
        g->name,
        alt_id
    };
    static const char *exts[2] = { ".png", ".jpg" };
    g->has_cover = false;
    g->icon2_path[0] = '\0';
    const char *ucands[5];
    int n_ucands = 0;
    for (int ci = 0; ci < 5; ci++) {
        if (!cands[ci] || !cands[ci][0]) continue;
        bool dup = false;
        for (int cj = 0; cj < n_ucands; cj++) {
            if (strcasecmp(ucands[cj], cands[ci]) == 0) { dup = true; break; }
        }
        if (!dup) ucands[n_ucands++] = cands[ci];
    }
    for (int ci = 0; ci < n_ucands && !g->has_cover; ci++) {
        for (int ei = 0; ei < 2 && !g->has_cover; ei++) {
            char probe[512];
            snprintf(probe, sizeof(probe), "%s%s%s", g->cover_path_local, ucands[ci], exts[ei]);
            if (sys_does_file_exist(probe)) {
                snprintf(g->icon_path, sizeof(g->icon_path), "%s", probe);
                g->has_cover = true;
            }
        }
    }
    if (!g->has_cover) {
        static const char *fb_sufs[3] = { "_libretro", "_hexflow", "_lb" };
        for (int si = 0; si < 3 && !g->has_cover; si++) {
            for (int ci = 0; ci < n_ucands && !g->has_cover; ci++) {
                for (int ei = 0; ei < 2 && !g->has_cover; ei++) {
                    char probe[512];
                    snprintf(probe, sizeof(probe), "%s%s%s%s", g->cover_path_local, ucands[ci], fb_sufs[si], exts[ei]);
                    if (sys_does_file_exist(probe)) {
                        snprintf(g->icon_path, sizeof(g->icon_path), "%s", probe);
                        g->has_cover = true;
                    }
                }
            }
        }
    }
    for (int ci = 0; ci < n_ucands && !g->icon2_path[0]; ci++) {
        for (int ei = 0; ei < 2 && !g->icon2_path[0]; ei++) {
            char probe[512];
            snprintf(probe, sizeof(probe), "%s%s_sq%s", g->cover_path_local, ucands[ci], exts[ei]);
            if (sys_does_file_exist(probe)) {
                snprintf(g->icon2_path, sizeof(g->icon2_path), "%s", probe);
            }
        }
    }
    if (!g->has_cover && g->icon2_path[0]) {
        snprintf(g->icon_path, sizeof(g->icon_path), "%s", g->icon2_path);
        g->has_cover = true;
    }
    if (!g->has_cover && g_app.cfg.useRetroFlowArt && rf_find_cover(g, g->icon_path, sizeof(g->icon_path))) {
        g->has_cover = true;
    }
    if (!g->has_cover && ra_find_local_thumb(g, false, g->icon_path, sizeof(g->icon_path))) {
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
        bool found_fb = false;
        for (int ci = 0; ci < 4 && !found_fb; ci++) {
            if (!cands[ci] || !cands[ci][0]) continue;
            for (int ei = 0; ei < 2 && !found_fb; ei++) {
                char probe[512];
                snprintf(probe, sizeof(probe), "%s%s_wide%s", g->cover_path_local, cands[ci], exts[ei]);
                if (sys_does_file_exist(probe)) {
                    snprintf(g->icon_path, sizeof(g->icon_path), "%s", probe);
                    found_fb = true;
                }
            }
        }
        for (int ci = 0; ci < 4 && !found_fb; ci++) {
            if (!cands[ci] || !cands[ci][0]) continue;
            for (int ei = 0; ei < 2 && !found_fb; ei++) {
                char probe[512];
                snprintf(probe, sizeof(probe), "%s%s%s", g->snap_path_local, cands[ci], exts[ei]);
                if (sys_does_file_exist(probe)) {
                    snprintf(g->icon_path, sizeof(g->icon_path), "%s", probe);
                    found_fb = true;
                }
            }
        }
        if (!found_fb && ra_find_local_thumb(g, true, g->icon_path, sizeof(g->icon_path))) {
            found_fb = true;
        }
        if (!found_fb) {
            snprintf(g->icon_path, sizeof(g->icon_path), "app0:/DATA/noimg.png");
        }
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
        if (nblk64 == 0 || nblk64 > 524288ULL) {
            debug_log_flush("cso_rejected: %s (nblk=%llu blk=%u)", path, (unsigned long long)nblk64, blk_sz);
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
    for (size_t i = 0; stem[i]; i++) {
        if (stem[i] == '_' && (stem[i + 1] == 'v' || stem[i + 1] == 'V') && isdigit((unsigned char)stem[i + 2])) {
            size_t j = i + 2;
            while (isdigit((unsigned char)stem[j])) j++;
            if (stem[j] && ispunct((unsigned char)stem[j]) && isdigit((unsigned char)stem[j + 1])) {
                size_t k = j + 1;
                while (isdigit((unsigned char)stem[k])) k++;
                snprintf(out, max_len, "%.*s_vX.X%s", (int)i, stem, stem + k);
                return true;
            }
        }
    }
    snprintf(out, max_len, "%s", stem);
    return false;
}
static bool path_already_scanned(const char *path);
static void scan_pset_add(const char *path);
static void scan_psp_dir(const char *dir_path, bool is_iso_dir, ScanProgressCb progress_cb, int step, int total_steps) {
    if (!sys_does_dir_exist(dir_path)) return;
    debug_log_flush("scan_psp_dir: %s (iso=%d)", dir_path, is_iso_dir ? 1 : 0);
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(dir_path, &ents);
    debug_log_flush("scan_psp_dir_count: %s (%d)", dir_path, n);
    for (int i = 0; i < n; i++) {
        if (progress_cb && (i & 3) == 0) {
            char msg[128];
            snprintf(msg, sizeof(msg), "PSP/PS1 (%d/%d): %s", i + 1, n, ents[i].name);
            progress_cb(step * 1000 + (n > 0 ? i * 1000 / n : 0), total_steps * 1000, msg);
        }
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
            if (path_already_scanned(full)) continue;
            uint64_t t_item0 = sys_get_time_ms();
            char stem[256];
            strip_ext(ents[i].name, stem, sizeof(stem));
            SfoInfo sfo;
            bool got_sfo = false;
            if (strcasecmp(ext, ".iso") == 0 || strcasecmp(ext, ".cso") == 0) {
                got_sfo = read_psp_iso_sfo(full, &sfo);
            }
            if (got_sfo) {
                if (sfo.title_id[0] && !psp_id_claimed_elsewhere(2, sfo.title_id, full)) {
                    snprintf(g.name, sizeof(g.name), "%s", sfo.title_id);
                    if (strcasecmp(stem, sfo.title_id) != 0) cache_migrate_game_key(2, stem, sfo.title_id);
                } else {
                    snprintf(g.name, sizeof(g.name), "%s", stem);
                }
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
            scan_pset_add(full);
            {
                uint64_t dt = sys_get_time_ms() - t_item0;
                if (dt >= 500) debug_log_flush("scan_psp_slow: %s (%lums)", full, (unsigned long)dt);
            }
        } else if (!is_iso_dir && ents[i].is_dir) {
            if (path_already_scanned(full)) continue;
            uint64_t t_item0 = sys_get_time_ms();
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
            if (sfo.title_id[0] && !psp_id_claimed_elsewhere(target_t, sfo.title_id, full)) {
                snprintf(g.name, sizeof(g.name), "%s", sfo.title_id);
                if (strcasecmp(ents[i].name, sfo.title_id) != 0) cache_migrate_game_key(target_t, ents[i].name, sfo.title_id);
            } else {
                snprintf(g.name, sizeof(g.name), "%s", ents[i].name);
            }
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
            scan_pset_add(full);
            {
                uint64_t dt = sys_get_time_ms() - t_item0;
                if (dt >= 500) debug_log_flush("scan_psp_slow: %s (%lums)", full, (unsigned long)dt);
            }
        }
    }
    sys_free_dir_list(ents);
}
static bool ext_allowed_by_sysdef(const SystemDef *sd, const char *fn) {
    if (str_contains_ci_local(fn, "bios")) return false;
    if (sd->scan_exts[0]) {
        if (is_doc_md_file(fn)) return false;
        const char *ext = strrchr(fn, '.');
        if (!ext) return false;
        for (int i = 0; sd->scan_exts[i]; i++) {
            if (strcasecmp(ext, sd->scan_exts[i]) == 0) return true;
        }
        return false;
    }
    if (is_excluded_rom_ext(fn)) return false;
    return true;
}
static void path_basename_trim(const char *path, char *out, size_t max_len) {
    if (!out || max_len == 0) return;
    out[0] = '\0';
    if (!path || !path[0]) return;
    size_t len = strlen(path);
    while (len > 0 && path[len - 1] == '/') len--;
    if (len == 0) return;
    size_t start = len;
    while (start > 0 && path[start - 1] != '/') start--;
    size_t blen = len - start;
    if (blen >= max_len) blen = max_len - 1;
    memcpy(out, path + start, blen);
    out[blen] = '\0';
}
static bool auto_skip_dir_name(const char *name);
static void scan_rom_dir_recursive(const SystemDef *sd, const char *dir_path, int depth, DbHandle *sql_db,
                                   ScanProgressCb progress_cb, int step, int total_steps) {
    debug_log_flush("scan_rom_dir: %s (d=%d)", dir_path, depth);
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(dir_path, &ents);
    debug_log_flush("scan_rom_dir_count: %s (%d)", dir_path, n);
    int max_depth = sd->scan_depth > 4 ? sd->scan_depth : 4;
    for (int i = 0; i < n; i++) {
        if (progress_cb && (i & 7) == 0) {
            char msg[128];
            const char *lbl = sd->cover_folder ? sd->cover_folder : "ROM";
            if (depth == 0) {
                snprintf(msg, sizeof(msg), "%s (%d/%d): %s", lbl, i + 1, n, ents[i].name);
            } else {
                snprintf(msg, sizeof(msg), "%s: %s", lbl, ents[i].name);
            }
            progress_cb(step * 1000 + (depth == 0 && n > 0 ? i * 1000 / n : 0), total_steps * 1000, msg);
        }
        if (ents[i].name[0] == '.' || strcmp(ents[i].name, "Thumbs.db") == 0) continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ents[i].name);
        if (ents[i].is_dir) {
            if (depth < max_depth && !auto_skip_dir_name(ents[i].name)) {
                scan_rom_dir_recursive(sd, full, depth + 1, sql_db, progress_cb, step, total_steps);
            }
            continue;
        }
        if (!ext_allowed_by_sysdef(sd, ents[i].name)) continue;
        if (path_already_scanned(full)) continue;
        bool is_eboot_pbp = (strcasecmp(ents[i].name, "EBOOT.PBP") == 0);
        SfoInfo pbp_sfo;
        char parent_name[256] = "";
        if (is_eboot_pbp) {
            if (path_already_scanned(dir_path)) continue;
            memset(&pbp_sfo, 0, sizeof(pbp_sfo));
            sys_extract_pbp_sfo_and_icon(full, &pbp_sfo, NULL, NULL);
            if (sd->app_type == 3 && pbp_sfo.category[0] && strcmp(pbp_sfo.category, "ME") != 0) continue;
            path_basename_trim(dir_path, parent_name, sizeof(parent_name));
        }
        uint64_t t_item0 = sys_get_time_ms();
        GameEntry *g = (GameEntry *)calloc(1, sizeof(GameEntry));
        if (!g) continue;
        char full_title[256] = "";
        bool is_amiga_lha = false;
        char norm_name[256] = "";
        if (is_eboot_pbp) {
            const char *fb = parent_name[0] ? parent_name : "EBOOT";
            if (pbp_sfo.title_id[0] && !psp_id_claimed_elsewhere(sd->app_type, pbp_sfo.title_id, full)) {
                snprintf(g->name, sizeof(g->name), "%s", pbp_sfo.title_id);
            } else {
                snprintf(g->name, sizeof(g->name), "%s", fb);
            }
            if (pbp_sfo.title[0]) {
                snprintf(full_title, sizeof(full_title), "%s", pbp_sfo.title);
                clean_vita_title(full_title);
            }
            if (!full_title[0]) snprintf(full_title, sizeof(full_title), "%s", fb);
        } else {
            strip_ext(ents[i].name, g->name, sizeof(g->name));
            if (sd->app_type == 34 || (sd->rom_dir_key && strcmp(sd->rom_dir_key, "Amiga") == 0)) {
                const char *ext = strrchr(ents[i].name, '.');
                if (ext && strcasecmp(ext, ".lha") == 0) {
                    is_amiga_lha = normalize_amiga_version(g->name, norm_name, sizeof(norm_name));
                }
            }
            if (sql_db) {
                if (strcmp(g->name, "neogeo") == 0) { free(g); continue; }
                bool found = db_query_single_string(sql_db, "SELECT title FROM games WHERE filename = ?", g->name, full_title, sizeof(full_title));
                if (!found && is_amiga_lha) {
                    found = db_query_single_string(sql_db, "SELECT title FROM games WHERE filename = ?", norm_name, full_title, sizeof(full_title));
                }
                if (!found) {
                    snprintf(full_title, sizeof(full_title), "%s", is_amiga_lha ? norm_name : g->name);
                }
                if (str_contains_ci_local(full_title, "bios")) { free(g); continue; }
            } else {
                if (g_app.cfg.setCRCScan && sd->crc_db_name) {
                    uint32_t crc = 0;
                    if (crc_lookup_rom(sd->app_type, full, full_title, sizeof(full_title), &crc)) {
                        snprintf(g->crc_hex, sizeof(g->crc_hex), "%08x", crc);
                    }
                }
                if (!full_title[0]) snprintf(full_title, sizeof(full_title), "%s", is_amiga_lha ? norm_name : g->name);
            }
        }
        snprintf(g->game_path, sizeof(g->game_path), "%s", full);
        g->app_type_default = sd->app_type;
        {
            int ov = config_get_override_apptype(g->name);
            g->app_type = (ov >= 0 && ov < 48) ? ov : sd->app_type;
        }
        if (sd->app_type == 41) {
            char *p8 = strstr(full_title, ".p8");
            if (p8) *p8 = '\0';
        }
        snprintf(g->name_title_search, sizeof(g->name_title_search), "%s", full_title);
        strip_region_tags(full_title, g->apptitle, sizeof(g->apptitle));
        scanner_resolve_artwork_paths(g);
        gamelist_add(&g_app.by_apptype[g->app_type], g);
        free(g);
        scan_pset_add(full);
        if (is_eboot_pbp) scan_pset_add(dir_path);
        {
            uint64_t dt = sys_get_time_ms() - t_item0;
            if (dt >= 500) debug_log_flush("scan_rom_slow: %s (%lums)", full, (unsigned long)dt);
        }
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
static char **s_scan_pset = NULL;
static int s_scan_pset_cap = 0;
static int s_scan_pset_cnt = 0;
static uint32_t fnv1a_ci(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (uint32_t)tolower((unsigned char)*s++); h *= 16777619u; }
    return h;
}
static void scan_pset_free(void) {
    if (s_scan_pset) {
        for (int i = 0; i < s_scan_pset_cap; i++) free(s_scan_pset[i]);
        free(s_scan_pset);
    }
    s_scan_pset = NULL;
    s_scan_pset_cap = 0;
    s_scan_pset_cnt = 0;
}
static void scan_pset_grow(int min_cap) {
    int ncap = s_scan_pset_cap > 0 ? s_scan_pset_cap * 2 : 1024;
    while (ncap < min_cap) ncap <<= 1;
    char **ns = (char **)calloc((size_t)ncap, sizeof(char *));
    if (!ns) return;
    uint32_t mask = (uint32_t)(ncap - 1);
    for (int i = 0; i < s_scan_pset_cap; i++) {
        if (!s_scan_pset[i]) continue;
        uint32_t j = fnv1a_ci(s_scan_pset[i]) & mask;
        while (ns[j]) j = (j + 1u) & mask;
        ns[j] = s_scan_pset[i];
    }
    free(s_scan_pset);
    s_scan_pset = ns;
    s_scan_pset_cap = ncap;
}
static void scan_pset_add(const char *path) {
    if (!path || !path[0]) return;
    if (s_scan_pset_cap == 0 || (s_scan_pset_cnt + 1) * 2 >= s_scan_pset_cap) {
        scan_pset_grow(s_scan_pset_cnt * 2 + 64);
    }
    if (!s_scan_pset) return;
    uint32_t mask = (uint32_t)(s_scan_pset_cap - 1);
    uint32_t j = fnv1a_ci(path) & mask;
    while (s_scan_pset[j]) {
        if (strcasecmp(s_scan_pset[j], path) == 0) return;
        j = (j + 1u) & mask;
    }
    size_t len = strlen(path);
    char *cp = (char *)malloc(len + 1);
    if (!cp) return;
    memcpy(cp, path, len + 1);
    s_scan_pset[j] = cp;
    s_scan_pset_cnt++;
}
static void scan_pset_build_from_lists(void) {
    scan_pset_free();
    int total = 0;
    for (int t = 0; t < 48; t++) total += g_app.by_apptype[t].count;
    scan_pset_grow(total * 2 + 128);
    for (int t = 0; t < 48; t++) {
        const GameList *gl = &g_app.by_apptype[t];
        for (int i = 0; i < gl->count; i++) scan_pset_add(gl->items[i].game_path);
    }
}
static bool path_already_scanned(const char *path) {
    if (!path || !path[0]) return true;
    if (s_scan_pset && s_scan_pset_cap > 0) {
        uint32_t mask = (uint32_t)(s_scan_pset_cap - 1);
        uint32_t j = fnv1a_ci(path) & mask;
        for (int step = 0; step < s_scan_pset_cap; step++) {
            const char *s = s_scan_pset[j];
            if (!s) return false;
            if (strcasecmp(s, path) == 0) return true;
            j = (j + 1u) & mask;
        }
        return false;
    }
    for (int t = 0; t < 48; t++) {
        const GameList *gl = &g_app.by_apptype[t];
        for (int i = 0; i < gl->count; i++) {
            if (strcasecmp(gl->items[i].game_path, path) == 0) return true;
        }
    }
    return false;
}
static bool auto_skip_dir_name(const char *name) {
    static const char *skip[] = {
        "covers", "backgrounds", "bios", "save", "saves", "states",
        "cheats", "thumbnails", "system", "cache", "config", "ModernFlow",
        "gamelist", "screenshots", "logs", "temp",
        "previews", "titles", "flyers", "icons", "samples",
        "skins", "marquees", "bezels", "overlays", "videos", "media", NULL
    };
    for (int i = 0; skip[i]; i++) if (strcasecmp(name, skip[i]) == 0) return true;
    return false;
}
static bool is_valid_megadrive_rom(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 32768L) { fclose(fp); return false; }
    uint8_t buf[0x120];
    fseek(fp, 0, SEEK_SET);
    size_t got = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    if (got < 0x110) return false;
    if (memcmp(buf + 0x100, "SEGA", 4) == 0 || memcmp(buf + 0x101, "SEGA", 4) == 0) return true;
    if (buf[8] == 0xAA && buf[9] == 0xBB) return true;
    return false;
}
static bool is_valid_coleco_rom(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 4096L || sz > 1048576L) { fclose(fp); return false; }
    uint8_t hdr[2] = {0, 0};
    fseek(fp, 0, SEEK_SET);
    size_t got = fread(hdr, 1, 2, fp);
    fclose(fp);
    if (got != 2) return false;
    return (hdr[0] == 0xAA && hdr[1] == 0x55) || (hdr[0] == 0x55 && hdr[1] == 0xAA);
}
static bool is_valid_vectrex_rom(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 2048L || sz > 262144L) { fclose(fp); return false; }
    uint8_t hdr[8] = {0};
    fseek(fp, 0, SEEK_SET);
    size_t got = fread(hdr, 1, 6, fp);
    fclose(fp);
    if (got != 6) return false;
    return memcmp(hdr, "g GCE ", 6) == 0;
}
static bool is_non_rom_zip_entry(const char *name) {
    const char *ext = strrchr(name, '.');
    if (!ext) return false;
    static const char *bad[] = {
        ".json", ".xml", ".png", ".jpg", ".jpeg", ".svg", ".bmp", ".gif",
        ".ttf", ".otf", ".css", ".html", ".htm", ".lua", ".ini", ".cfg",
        ".txt", ".md", ".pdf", ".so", ".suprx", ".skprx", ".vpk", ".py",
        ".js", ".sh", ".bat", ".exe", ".dll", ".wav", ".ogg", ".mp3", NULL
    };
    for (int i = 0; bad[i]; i++) {
        if (strcasecmp(ext, bad[i]) == 0) return true;
    }
    return false;
}
static int detect_rom_ext_apptype(const char *fname) {
    if (!fname || !fname[0]) return -1;
    const char *ext = strrchr(fname, '.');
    if (!ext) return -1;
    if (strcasecmp(ext, ".gba") == 0) return 8;
    if (strcasecmp(ext, ".gbc") == 0) return 9;
    if (strcasecmp(ext, ".gb") == 0)  return 10;
    if (strcasecmp(ext, ".sfc") == 0 || strcasecmp(ext, ".smc") == 0) return 6;
    if (strcasecmp(ext, ".nes") == 0 || strcasecmp(ext, ".fds") == 0) return 7;
    if (strcasecmp(ext, ".n64") == 0 || strcasecmp(ext, ".z64") == 0 || strcasecmp(ext, ".v64") == 0) return 5;
    if (strcasecmp(ext, ".gen") == 0 || strcasecmp(ext, ".smd") == 0) return 14;
    if (strcasecmp(ext, ".md") == 0)  return is_doc_md_file(fname) ? -1 : 14;
    if (strcasecmp(ext, ".32x") == 0) return 13;
    if (strcasecmp(ext, ".sms") == 0) return 15;
    if (strcasecmp(ext, ".gg") == 0)  return 16;
    if (strcasecmp(ext, ".pce") == 0) return 19;
    if (strcasecmp(ext, ".wsc") == 0) return 23;
    if (strcasecmp(ext, ".ws") == 0)  return 24;
    if (strcasecmp(ext, ".a78") == 0) return 28;
    if (strcasecmp(ext, ".a52") == 0) return 29;
    if (strcasecmp(ext, ".a26") == 0) return 30;
    if (strcasecmp(ext, ".lnx") == 0) return 31;
    if (strcasecmp(ext, ".col") == 0) return 32;
    if (strcasecmp(ext, ".vec") == 0) return 33;
    if (strcasecmp(ext, ".ngc") == 0 || strcasecmp(ext, ".ngp") == 0) return 38;
    if (strcasecmp(ext, ".adf") == 0) return 21;
    if (strcasecmp(ext, ".d64") == 0 || strcasecmp(ext, ".t64") == 0 || strcasecmp(ext, ".prg") == 0) return 22;
    if (strcasecmp(ext, ".mx2") == 0) return 25;
    if (strcasecmp(ext, ".mx1") == 0) return 26;
    if (strcasecmp(ext, ".tzx") == 0 || strcasecmp(ext, ".tap") == 0 || strcasecmp(ext, ".z80") == 0) return 27;
    return -1;
}
static bool inspect_rom_zip(const char *path, int *out_apptype) {
    if (out_apptype) *out_apptype = -1;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    if (fsz < 22L) { fclose(fp); return false; }
    long tail_len = fsz < 65558L ? fsz : 65558L;
    uint8_t *tail = (uint8_t *)malloc((size_t)tail_len);
    if (!tail) { fclose(fp); return false; }
    fseek(fp, fsz - tail_len, SEEK_SET);
    size_t got = fread(tail, 1, (size_t)tail_len, fp);
    long eocd = -1;
    for (long i = (long)got - 22L; i >= 0; i--) {
        if (tail[i] == 0x50 && tail[i + 1] == 0x4B && tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0) { free(tail); fclose(fp); return false; }
    uint16_t entries = (uint16_t)(tail[eocd + 10] | (tail[eocd + 11] << 8));
    uint32_t cd_off  = rd_le32(tail + eocd + 16);
    free(tail);
    if (entries == 0 || (long)cd_off >= fsz) { fclose(fp); return false; }
    fseek(fp, (long)cd_off, SEEK_SET);
    int limit = entries > 32 ? 32 : (int)entries;
    int rom_like = 0;
    int detected_at = -1;
    bool ok = true;
    for (int i = 0; i < limit; i++) {
        uint8_t ch[46];
        if (fread(ch, 1, 46, fp) != 46) { ok = false; break; }
        if (ch[0] != 0x50 || ch[1] != 0x4B || ch[2] != 0x01 || ch[3] != 0x02) { ok = false; break; }
        uint16_t nlen = (uint16_t)(ch[28] | (ch[29] << 8));
        uint16_t elen = (uint16_t)(ch[30] | (ch[31] << 8));
        uint16_t clen = (uint16_t)(ch[32] | (ch[33] << 8));
        char fname[256];
        uint16_t rlen = nlen < 255 ? nlen : 255;
        if (rlen > 0 && fread(fname, 1, rlen, fp) != rlen) { ok = false; break; }
        fname[rlen] = '\0';
        long skip = (long)(nlen - rlen) + (long)elen + (long)clen;
        if (skip > 0 && fseek(fp, skip, SEEK_CUR) != 0) { ok = false; break; }
        if (rlen > 0 && fname[rlen - 1] != '/') {
            if (!is_non_rom_zip_entry(fname)) {
                rom_like++;
                if (detected_at < 0) {
                    const char *base = strrchr(fname, '/');
                    base = base ? (base + 1) : fname;
                    detected_at = detect_rom_ext_apptype(base);
                }
            }
        }
    }
    fclose(fp);
    if (out_apptype) *out_apptype = detected_at;
    return ok && rom_like > 0;
}
static DbHandle *s_auto_arc_dbs[4] = { NULL, NULL, NULL, NULL };
static const int s_auto_arc_types[4] = { 37, 34, 35, 36 };
static const char *s_auto_arc_files[4] = {
    "neogeo.db", "fba_2012.db", "mame_2003_plus.db", "mame_2000.db"
};
static int lookup_arcade_zip_db(const char *filename) {
    char stem[256];
    strip_ext(filename, stem, sizeof(stem));
    if (!stem[0] || strcasecmp(stem, "neogeo") == 0) return -1;
    char title[256];
    for (int i = 0; i < 4; i++) {
        if (!s_auto_arc_dbs[i]) continue;
        if (db_query_single_string(s_auto_arc_dbs[i], "SELECT title FROM games WHERE filename = ?", stem, title, sizeof(title))) {
            if (str_contains_ci_local(title, "bios")) return -1;
            return s_auto_arc_types[i];
        }
    }
    return -1;
}
static int auto_detect_apptype(const char *full_path, const char *filename) {
    if (is_excluded_rom_ext(filename)) return -1;
    const char *ext = strrchr(filename, '.');
    if (!ext) return -1;
    if (strcasecmp(ext, ".gba") == 0) return 8;
    if (strcasecmp(ext, ".gbc") == 0) return 9;
    if (strcasecmp(ext, ".gb") == 0)  return 10;
    if (strcasecmp(ext, ".sfc") == 0 || strcasecmp(ext, ".smc") == 0) return 6;
    if (strcasecmp(ext, ".nes") == 0 || strcasecmp(ext, ".fds") == 0) return 7;
    if (strcasecmp(ext, ".n64") == 0 || strcasecmp(ext, ".z64") == 0 || strcasecmp(ext, ".v64") == 0) return 5;
    if (strcasecmp(ext, ".gen") == 0 || strcasecmp(ext, ".smd") == 0) return 14;
    if (strcasecmp(ext, ".32x") == 0) return 13;
    if (strcasecmp(ext, ".sms") == 0) return 15;
    if (strcasecmp(ext, ".gg") == 0)  return 16;
    if (strcasecmp(ext, ".pce") == 0) return 19;
    if (strcasecmp(ext, ".wsc") == 0) return 23;
    if (strcasecmp(ext, ".ws") == 0)  return 24;
    if (strcasecmp(ext, ".gdi") == 0 || strcasecmp(ext, ".cdi") == 0) return 11;
    if (strcasecmp(ext, ".a78") == 0) return 28;
    if (strcasecmp(ext, ".a52") == 0) return 29;
    if (strcasecmp(ext, ".a26") == 0) return 30;
    if (strcasecmp(ext, ".adf") == 0) return 21;
    if (strcasecmp(ext, ".d64") == 0 || strcasecmp(ext, ".t64") == 0 || strcasecmp(ext, ".prg") == 0) return 22;
    if (strcasecmp(ext, ".mx2") == 0) return 25;
    if (strcasecmp(ext, ".mx1") == 0) return 26;
    if (strcasecmp(ext, ".tzx") == 0 || strcasecmp(ext, ".tap") == 0 || strcasecmp(ext, ".z80") == 0) return 27;
    if (strcasecmp(ext, ".nds") == 0) return 43;
    if (strcasecmp(ext, ".3ds") == 0 || strcasecmp(ext, ".cia") == 0) return 47;
    if (strcasecmp(ext, ".lnx") == 0) return 31;
    if (strcasecmp(ext, ".ngc") == 0 || strcasecmp(ext, ".ngp") == 0) return 38;
    char lp[512];
    size_t i = 0;
    for (; full_path[i] && i + 1 < sizeof(lp); i++) lp[i] = (char)tolower((unsigned char)full_path[i]);
    lp[i] = '\0';
    if (strcasecmp(ext, ".md") == 0) {
        return is_valid_megadrive_rom(full_path) ? 14 : -1;
    }
    if (strcasecmp(ext, ".col") == 0) {
        return is_valid_coleco_rom(full_path) ? 32 : -1;
    }
    if (strcasecmp(ext, ".vec") == 0) {
        return is_valid_vectrex_rom(full_path) ? 33 : -1;
    }
    if (strcasecmp(ext, ".zip") == 0) {
        int guess = -1;
        if (strstr(lp, "neogeo") || strstr(lp, "neo geo")) guess = 37;
        else if (strstr(lp, "mame2000") || strstr(lp, "mame 2000")) guess = 36;
        else if (strstr(lp, "mame"))      guess = 35;
        else if (strstr(lp, "fba") || strstr(lp, "cps") || strstr(lp, "arcade")) guess = 34;
        else if (strstr(lp, "/gba") || strstr(lp, "game boy advance")) guess = 8;
        else if (strstr(lp, "/gbc") || strstr(lp, "game boy color"))   guess = 9;
        else if (strstr(lp, "/gb/") || strstr(lp, "game boy/") || strstr(lp, "gameboy")) guess = 10;
        else if (strstr(lp, "snes") || strstr(lp, "super nintendo") || strstr(lp, "super famicom")) guess = 6;
        else if (strstr(lp, "/nes") || strstr(lp, "nintendo entertainment") || strstr(lp, "famicom")) guess = 7;
        else if (strstr(lp, "n64") || strstr(lp, "nintendo 64")) guess = 5;
        else if (strstr(lp, "genesis") || strstr(lp, "mega drive") || strstr(lp, "megadrive")) guess = 14;
        else if (strstr(lp, "master system") || strstr(lp, "/sms")) guess = 15;
        else if (strstr(lp, "game gear") || strstr(lp, "/gg")) guess = 16;
        else if (strstr(lp, "turbografx cd") || strstr(lp, "tgcd")) guess = 18;
        else if (strstr(lp, "turbografx") || strstr(lp, "tg16")) guess = 17;
        else if (strstr(lp, "pc engine") || strstr(lp, "/pce")) guess = 19;
        else if (strstr(lp, "wonderswan color") || strstr(lp, "/wsc")) guess = 23;
        else if (strstr(lp, "wonderswan") || strstr(lp, "/ws/")) guess = 24;
        else if (strstr(lp, "atari 7800") || strstr(lp, "a7800") || strstr(lp, "/7800")) guess = 28;
        else if (strstr(lp, "atari 5200") || strstr(lp, "a5200") || strstr(lp, "/5200")) guess = 29;
        else if (strstr(lp, "atari 2600") || strstr(lp, "a2600") || strstr(lp, "/2600") || strstr(lp, "atari")) guess = 30;
        else if (strstr(lp, "lynx")) guess = 31;
        else if (strstr(lp, "coleco")) guess = 32;
        else if (strstr(lp, "vectrex")) guess = 33;
        else if (strstr(lp, "ngpc") || strstr(lp, "neo geo pocket") || strstr(lp, "/ngp")) guess = 38;
        else if (strstr(lp, "c64") || strstr(lp, "commodore 64")) guess = 22;
        else if (strstr(lp, "msx2")) guess = 25;
        else if (strstr(lp, "msx")) guess = 26;
        int zip_at = -1;
        if (!inspect_rom_zip(full_path, &zip_at)) return -1;
        if (zip_at >= 0) return zip_at;
        if (guess < 0) guess = lookup_arcade_zip_db(filename);
        return guess;
    }
    if (strcasecmp(ext, ".chd") == 0 || strcasecmp(ext, ".cue") == 0 ||
        strcasecmp(ext, ".pbp") == 0 || strcasecmp(ext, ".iso") == 0 || strcasecmp(ext, ".cso") == 0) {
        if (strstr(lp, "dreamcast") || strstr(lp, "/dc/")) return 11;
        if (strstr(lp, "sega cd") || strstr(lp, "mega-cd") || strstr(lp, "megacd")) return 12;
        if (strstr(lp, "turbografx cd") || strstr(lp, "tgcd")) return 18;
        if (strstr(lp, "pc engine cd") || strstr(lp, "pcecd")) return 20;
        if (strstr(lp, "ps1") || strstr(lp, "psx") || strstr(lp, "playstation")) return 3;
        if (strstr(lp, "psp")) return 2;
    }
    return -1;
}
static void auto_scan_dir_rec(const char *dir_path, int depth, ScanProgressCb progress_cb, int step, int total_steps) {
    if (depth > 4 || !dir_path || !sys_does_dir_exist(dir_path)) return;
    debug_log_flush("scan_auto_dir: %s (d=%d)", dir_path, depth);
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir(dir_path, &ents);
    debug_log_flush("scan_auto_dir_count: %s (%d)", dir_path, n);
    for (int i = 0; i < n; i++) {
        if (ents[i].name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ents[i].name);
        if (ents[i].is_dir) {
            if (!auto_skip_dir_name(ents[i].name)) {
                auto_scan_dir_rec(full, depth + 1, progress_cb, step, total_steps);
            }
            continue;
        }
        bool is_eboot_pbp = (strcasecmp(ents[i].name, "EBOOT.PBP") == 0);
        int at = -1;
        SfoInfo pbp_sfo;
        char parent_name[256] = "";
        if (is_eboot_pbp) {
            if (path_already_scanned(dir_path) || path_already_scanned(full)) continue;
            memset(&pbp_sfo, 0, sizeof(pbp_sfo));
            sys_extract_pbp_sfo_and_icon(full, &pbp_sfo, NULL, NULL);
            if (pbp_sfo.category[0]) {
                at = (strcmp(pbp_sfo.category, "ME") == 0) ? 3 : 2;
            } else {
                at = auto_detect_apptype(full, ents[i].name);
                if (at < 0 || at >= 48) at = 2;
            }
            path_basename_trim(dir_path, parent_name, sizeof(parent_name));
        } else {
            at = auto_detect_apptype(full, ents[i].name);
            if (at < 0 || at >= 48) continue;
            if (path_already_scanned(full)) continue;
        }
        if (progress_cb && (i & 3) == 0) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Auto-scan: %s", ents[i].name);
            progress_cb(step * 1000, total_steps * 1000, msg);
        }
        GameEntry *g = (GameEntry *)calloc(1, sizeof(GameEntry));
        if (!g) continue;
        char stem[256];
        if (is_eboot_pbp) {
            const char *fb = parent_name[0] ? parent_name : "EBOOT";
            snprintf(stem, sizeof(stem), "%s", fb);
            if (pbp_sfo.title_id[0] && !psp_id_claimed_elsewhere(at, pbp_sfo.title_id, full)) {
                snprintf(g->name, sizeof(g->name), "%s", pbp_sfo.title_id);
            } else {
                snprintf(g->name, sizeof(g->name), "%s", fb);
            }
            if (pbp_sfo.title[0]) {
                char clean[256];
                snprintf(clean, sizeof(clean), "%s", pbp_sfo.title);
                clean_vita_title(clean);
                strip_region_tags(clean, g->apptitle, sizeof(g->apptitle));
            }
            if (!g->apptitle[0]) strip_region_tags(fb, g->apptitle, sizeof(g->apptitle));
        } else {
            strip_ext(ents[i].name, stem, sizeof(stem));
            bool got_psp_sfo = false;
            SfoInfo psp_sfo;
            memset(&psp_sfo, 0, sizeof(psp_sfo));
            if (at == 2) {
                const char *ext = strrchr(ents[i].name, '.');
                if (ext && (strcasecmp(ext, ".iso") == 0 || strcasecmp(ext, ".cso") == 0)) {
                    got_psp_sfo = read_psp_iso_sfo(full, &psp_sfo);
                }
            }
            if (got_psp_sfo && psp_sfo.title_id[0] && !psp_id_claimed_elsewhere(2, psp_sfo.title_id, full)) {
                snprintf(g->name, sizeof(g->name), "%s", psp_sfo.title_id);
                if (strcasecmp(stem, psp_sfo.title_id) != 0) cache_migrate_game_key(2, stem, psp_sfo.title_id);
            } else {
                snprintf(g->name, sizeof(g->name), "%s", stem);
            }
            if (got_psp_sfo && psp_sfo.title[0]) {
                char clean[256];
                snprintf(clean, sizeof(clean), "%s", psp_sfo.title);
                clean_vita_title(clean);
                strip_region_tags(clean, g->apptitle, sizeof(g->apptitle));
            } else {
                strip_region_tags(stem, g->apptitle, sizeof(g->apptitle));
            }
        }
        if (!g->apptitle[0]) snprintf(g->apptitle, sizeof(g->apptitle), "%s", stem);
        snprintf(g->name_title_search, sizeof(g->name_title_search), "%s", g->apptitle);
        snprintf(g->game_path, sizeof(g->game_path), "%s", full);
        g->app_type_default = at;
        int ov = config_get_override_apptype(g->name);
        g->app_type = (ov >= 0 && ov < 48) ? ov : at;
        scanner_resolve_artwork_paths(g);
        gamelist_add(&g_app.by_apptype[g->app_type], g);
        scan_pset_add(g->game_path);
        if (is_eboot_pbp) scan_pset_add(dir_path);
        free(g);
    }
    sys_free_dir_list(ents);
}
static bool path_under_dir(const char *game_path, const char *dir_prefix) {
    if (!game_path || !game_path[0] || !dir_prefix || !dir_prefix[0]) return false;
    size_t dlen = strlen(dir_prefix);
    while (dlen > 0 && dir_prefix[dlen - 1] == '/') dlen--;
    if (dlen == 0) return false;
    if (strncasecmp(game_path, dir_prefix, dlen) != 0) return false;
    return (game_path[dlen] == '\0' || game_path[dlen] == '/');
}
static bool path_is_vita_or_pspemu(const char *p) {
    if (!p || !p[0]) return false;
    if (strncasecmp(p, "ux0:/app/", 9) == 0 || strncasecmp(p, "gro0:/app/", 10) == 0) return true;
    if (strstr(p, "/pspemu/") != NULL || strstr(p, ":/pspemu") != NULL) return true;
    return false;
}
static bool path_in_any_configured_dir(const char *game_path, const char *skip_key) {
    char dirs[MF_MAX_DIRS_PER_SYS][512];
    for (int i = 0; i < sys_def_count(); i++) {
        const SystemDef *sd = sys_def_at(i);
        if (!sd->rom_dir_key) continue;
        if (skip_key && strcmp(sd->rom_dir_key, skip_key) == 0) continue;
        int n = sys_get_rom_dirs_list(sd->rom_dir_key, dirs, MF_MAX_DIRS_PER_SYS);
        for (int k = 0; k < n; k++) {
            if (path_under_dir(game_path, dirs[k])) return true;
        }
    }
    if (!skip_key || strcmp(skip_key, "AUTO_MIXED") != 0) {
        int n = sys_get_rom_dirs_list("AUTO_MIXED", dirs, MF_MAX_DIRS_PER_SYS);
        for (int k = 0; k < n; k++) {
            if (path_under_dir(game_path, dirs[k])) return true;
        }
    }
    return false;
}
static void prune_entries_under_dir(const char *dir_path, bool keep_vita_and_pspemu, bool skip_other_configured_dirs) {
    if (!dir_path || !dir_path[0]) return;
    for (int t = 0; t < 48; t++) {
        GameList *gl = &g_app.by_apptype[t];
        for (int i = gl->count - 1; i >= 0; i--) {
            const char *gp = gl->items[i].game_path;
            if (!path_under_dir(gp, dir_path)) continue;
            if (keep_vita_and_pspemu && path_is_vita_or_pspemu(gp)) continue;
            if (skip_other_configured_dirs && path_in_any_configured_dir(gp, NULL)) continue;
            gamelist_remove_at(gl, i);
        }
    }
}
static void finish_partial_scan(void) {
    crc_db_clear_cache();
    for (int t = 0; t < 48; t++) {
        if (g_app.by_apptype[t].count > 1) {
            qsort(g_app.by_apptype[t].items, (size_t)g_app.by_apptype[t].count, sizeof(GameEntry), cmp_entry_title);
        }
    }
    cache_save_all();
    cache_load_all();
    art_index_rescan();
}
static void scan_auto_rom_roots(ScanProgressCb progress_cb, int step, int total_steps) {
    char dirs[MF_MAX_DIRS_PER_SYS][512];
    int nd = sys_get_rom_dirs_list("AUTO_MIXED", dirs, MF_MAX_DIRS_PER_SYS);
    if (nd <= 0) return;
    for (int i = 0; i < 4; i++) {
        char dbp[512];
        snprintf(dbp, sizeof(dbp), "%s/%s", MF_DATABASES_DIR, s_auto_arc_files[i]);
        if (!sys_does_file_exist(dbp)) {
            snprintf(dbp, sizeof(dbp), "app0:/addons/%s", s_auto_arc_files[i]);
        }
        s_auto_arc_dbs[i] = db_open_readonly(dbp);
    }
    scan_pset_build_from_lists();
    for (int d = 0; d < nd; d++) {
        if (dirs[d][0] && sys_does_dir_exist(dirs[d])) {
            auto_scan_dir_rec(dirs[d], 0, progress_cb, step, total_steps);
        }
    }
    scan_pset_free();
    for (int i = 0; i < 4; i++) {
        if (s_auto_arc_dbs[i]) {
            db_close(s_auto_arc_dbs[i]);
            s_auto_arc_dbs[i] = NULL;
        }
    }
}
static DbHandle *open_sys_sqldb(const SystemDef *sd) {
    if (!sd || !sd->sqlite_db_file) return NULL;
    char dbp[512];
    snprintf(dbp, sizeof(dbp), "%s/%s", MF_DATABASES_DIR, sd->sqlite_db_file);
    if (!sys_does_file_exist(dbp)) {
        snprintf(dbp, sizeof(dbp), "app0:/addons/%s", sd->sqlite_db_file);
    }
    return db_open_readonly(dbp);
}
static void scan_adrenaline_configured(ScanProgressCb progress_cb, int step, int total_steps) {
    static const char *all_parts[] = { "ux0", "ur0", "imc0", "xmc0", "uma0" };
    /* Matches menus_settings.c: 0=uma0, 1=ux0, 2=ur0, 3=imc0, 4=xmc0, 5=All */
    static const char *adr_by_cfg[5] = { "uma0", "ux0", "ur0", "imc0", "xmc0" };
    if (g_app.cfg.Adrenaline_roms == 5) {
        for (int p = 0; p < 5; p++) {
            char iso[128], game[128];
            snprintf(iso, sizeof(iso), "%s:/pspemu/ISO", all_parts[p]);
            snprintf(game, sizeof(game), "%s:/pspemu/PSP/GAME", all_parts[p]);
            scan_psp_dir(iso, true, progress_cb, step, total_steps);
            scan_psp_dir(game, false, progress_cb, step, total_steps);
        }
    } else {
        int idx = g_app.cfg.Adrenaline_roms;
        if (idx < 0 || idx > 4) idx = 1;
        char iso[128], game[128];
        snprintf(iso, sizeof(iso), "%s:/pspemu/ISO", adr_by_cfg[idx]);
        snprintf(game, sizeof(game), "%s:/pspemu/PSP/GAME", adr_by_cfg[idx]);
        scan_psp_dir(iso, true, progress_cb, step, total_steps);
        scan_psp_dir(game, false, progress_cb, step, total_steps);
    }
}
void scanner_scan_system(int app_type, const char *old_dir, ScanProgressCb progress_cb) {
    if (app_type == 2) {
        if (progress_cb) progress_cb(0, 1000, "Scanning PSP & PS1...");
        gamelist_clear(&g_app.by_apptype[2]);
        GameList *ps1 = &g_app.by_apptype[3];
        for (int i = ps1->count - 1; i >= 0; i--) {
            if (path_is_vita_or_pspemu(ps1->items[i].game_path)) {
                gamelist_remove_at(ps1, i);
            }
        }
        scan_pset_build_from_lists();
        scan_adrenaline_configured(progress_cb, 0, 1);
        scan_pset_free();
        finish_partial_scan();
        return;
    }
    const SystemDef *sd = sys_def_by_apptype(app_type);
    if (!sd || !sd->rom_dir_key) return;
    const char *label = sd->cover_folder ? sd->cover_folder : "Scanning...";
    if (progress_cb) progress_cb(0, 1000, label);
    if (app_type >= 0 && app_type < 48) {
        GameList *gl = &g_app.by_apptype[app_type];
        for (int i = gl->count - 1; i >= 0; i--) {
            if (app_type == 3 && path_is_vita_or_pspemu(gl->items[i].game_path)) continue;
            gamelist_remove_at(gl, i);
        }
    }
    if (old_dir && old_dir[0]) {
        prune_entries_under_dir(old_dir, true, true);
    }
    char dirs[MF_MAX_DIRS_PER_SYS][512];
    int nd = sys_get_rom_dirs_list(sd->rom_dir_key, dirs, MF_MAX_DIRS_PER_SYS);
    for (int d = 0; d < nd; d++) {
        prune_entries_under_dir(dirs[d], true, false);
    }
    DbHandle *sqldb = open_sys_sqldb(sd);
    scan_pset_build_from_lists();
    for (int d = 0; d < nd; d++) {
        if (progress_cb) progress_cb(d * 1000, (nd > 0 ? nd : 1) * 1000, label);
        if (dirs[d][0] && sys_does_dir_exist(dirs[d])) {
            scan_rom_dir_recursive(sd, dirs[d], 0, sqldb, progress_cb, d, nd > 0 ? nd : 1);
        }
    }
    scan_pset_free();
    if (sqldb) db_close(sqldb);
    finish_partial_scan();
}
void scanner_scan_single_folder(int app_type, const char *dir_path, ScanProgressCb progress_cb) {
    if (!dir_path || !dir_path[0] || !sys_does_dir_exist(dir_path)) return;
    if (app_type < 0) {
        if (progress_cb) progress_cb(0, 1000, "Auto-Detect...");
        for (int i = 0; i < 4; i++) {
            char dbp[512];
            snprintf(dbp, sizeof(dbp), "%s/%s", MF_DATABASES_DIR, s_auto_arc_files[i]);
            if (!sys_does_file_exist(dbp)) {
                snprintf(dbp, sizeof(dbp), "app0:/addons/%s", s_auto_arc_files[i]);
            }
            s_auto_arc_dbs[i] = db_open_readonly(dbp);
        }
        scan_pset_build_from_lists();
        auto_scan_dir_rec(dir_path, 0, progress_cb, 0, 1);
        scan_pset_free();
        for (int i = 0; i < 4; i++) {
            if (s_auto_arc_dbs[i]) {
                db_close(s_auto_arc_dbs[i]);
                s_auto_arc_dbs[i] = NULL;
            }
        }
    } else {
        const SystemDef *sd = sys_def_by_apptype(app_type);
        if (!sd) return;
        const char *label = sd->cover_folder ? sd->cover_folder : "Scanning...";
        if (progress_cb) progress_cb(0, 1000, label);
        DbHandle *sqldb = open_sys_sqldb(sd);
        scan_pset_build_from_lists();
        scan_rom_dir_recursive(sd, dir_path, 0, sqldb, progress_cb, 0, 1);
        scan_pset_free();
        if (sqldb) db_close(sqldb);
    }
    finish_partial_scan();
}
void scanner_scan_auto_roots(const char *old_dir, ScanProgressCb progress_cb) {
    if (progress_cb) progress_cb(0, 1000, "Auto-Detect...");
    if (old_dir && old_dir[0]) {
        prune_entries_under_dir(old_dir, true, true);
    }
    scan_auto_rom_roots(progress_cb, 0, 1);
    finish_partial_scan();
}
void scanner_remove_folder_entries(int app_type, const char *removed_dir) {
    (void)app_type;
    if (!removed_dir || !removed_dir[0]) return;
    prune_entries_under_dir(removed_dir, true, true);
    finish_partial_scan();
}
void scanner_run_full_scan(ScanProgressCb progress_cb) {
    scan_pset_free();
    for (int i = 0; i < 48; i++) gamelist_clear(&g_app.by_apptype[i]);
    int total_steps = sys_def_count() + 3;
    int step = 0;
    if (progress_cb) progress_cb(step * 1000, total_steps * 1000, "Scanning PS Vita apps...");
    scan_vita_apps(progress_cb, step, total_steps);
    step++;
    if (progress_cb) progress_cb(step * 1000, total_steps * 1000, "Scanning PSP & PS1...");
    scan_adrenaline_configured(progress_cb, step, total_steps);
    step++;
    for (int i = 0; i < sys_def_count(); i++) {
        const SystemDef *sd = sys_def_at(i);
        if (progress_cb) progress_cb(step * 1000, total_steps * 1000, sd->cover_folder ? sd->cover_folder : "Scanning...");
        if (sd->rom_dir_key) {
            char dirs[MF_MAX_DIRS_PER_SYS][512];
            int nd = sys_get_rom_dirs_list(sd->rom_dir_key, dirs, MF_MAX_DIRS_PER_SYS);
            if (nd > 0) {
                DbHandle *sqldb = open_sys_sqldb(sd);
                for (int d = 0; d < nd; d++) {
                    if (dirs[d][0] && sys_does_dir_exist(dirs[d])) {
                        scan_rom_dir_recursive(sd, dirs[d], 0, sqldb, progress_cb, step, total_steps);
                    }
                }
                if (sqldb) db_close(sqldb);
            }
        }
        step++;
    }
    if (progress_cb) progress_cb(step * 1000, total_steps * 1000, "Auto-Detect...");
    scan_auto_rom_roots(progress_cb, step, total_steps);
    scan_pset_free();
    step++;
    scan_scummvm();
    scan_psm_and_sysapps();
    finish_partial_scan();
}
static uint32_t vita_id_hash(const char *s, bool lower) {
    uint32_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if (lower && c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        h ^= c;
        h *= 16777619u;
    }
    return h;
}
typedef struct { char id[32]; } VitaIdSlot;
static bool vita_id_set_add(VitaIdSlot *set, uint32_t mask, const char *id, bool lower) {
    if (!id || !id[0]) return false;
    uint32_t pos = vita_id_hash(id, lower) & mask;
    while (set[pos].id[0]) {
        if (lower ? (strcasecmp(set[pos].id, id) == 0) : (strcmp(set[pos].id, id) == 0)) return false;
        pos = (pos + 1u) & mask;
    }
    snprintf(set[pos].id, sizeof(set[pos].id), "%s", id);
    return true;
}
static bool vita_id_set_has(const VitaIdSlot *set, uint32_t mask, const char *id, bool lower) {
    if (!id || !id[0]) return false;
    uint32_t pos = vita_id_hash(id, lower) & mask;
    while (set[pos].id[0]) {
        if (lower ? (strcasecmp(set[pos].id, id) == 0) : (strcmp(set[pos].id, id) == 0)) return true;
        pos = (pos + 1u) & mask;
    }
    return false;
}
bool scanner_quick_detect_new_vita_apps(void) {
    bool changed = false;
    DirEntryInfo *ents = NULL;
    int n = sys_list_dir("ux0:/app", &ents);
    int existing_vita = 0;
    for (int t = 0; t < 48; t++) {
        const GameList *gl = &g_app.by_apptype[t];
        for (int i = 0; i < gl->count; i++) {
            const char *gp = gl->items[i].game_path;
            if (strncmp(gp, "ux0:/app/", 9) == 0 || strncmp(gp, "gro0:/app/", 10) == 0) existing_vita++;
        }
    }
    size_t vcap = 32;
    while (vcap < (size_t)(existing_vita + (n > 0 ? n : 0)) * 2u + 32u) vcap <<= 1;
    uint32_t vmask = (uint32_t)(vcap - 1u);
    VitaIdSlot *vita_set = (VitaIdSlot *)calloc(vcap, sizeof(VitaIdSlot));
    if (vita_set) {
        for (int t = 0; t < 48; t++) {
            const GameList *gl = &g_app.by_apptype[t];
            for (int i = 0; i < gl->count; i++) {
                const char *gp = gl->items[i].game_path;
                if (strncmp(gp, "ux0:/app/", 9) == 0 || strncmp(gp, "gro0:/app/", 10) == 0) {
                    vita_id_set_add(vita_set, vmask, gl->items[i].name, false);
                }
            }
        }
    }
    size_t ecap = 32;
    while (ecap < (size_t)(n > 0 ? n : 0) * 2u + 32u) ecap <<= 1;
    uint32_t emask = (uint32_t)(ecap - 1u);
    VitaIdSlot *ent_set = (VitaIdSlot *)calloc(ecap, sizeof(VitaIdSlot));
    if (ent_set) {
        for (int i = 0; i < n; i++) {
            if (ents[i].is_dir) vita_id_set_add(ent_set, emask, ents[i].name, true);
        }
    }
    for (int i = 0; i < n; i++) {
        if (!ents[i].is_dir) continue;
        if (is_ignored_vita_id(ents[i].name)) continue;
        bool present = vita_set ? vita_id_set_has(vita_set, vmask, ents[i].name, false) : false;
        if (!present) {
            int before = 0;
            for (int t = 0; t < 48; t++) before += g_app.by_apptype[t].count;
            add_vita_entry("ux0:/app", ents[i].name, false);
            int after = 0;
            for (int t = 0; t < 48; t++) after += g_app.by_apptype[t].count;
            if (after > before) {
                changed = true;
                if (vita_set) vita_id_set_add(vita_set, vmask, ents[i].name, false);
            }
        }
    }
    for (int t = 0; t < 48; t++) {
        GameList *gl = &g_app.by_apptype[t];
        for (int i = gl->count - 1; i >= 0; i--) {
            bool listed = false;
            if (strncmp(gl->items[i].game_path, "ux0:/app/", 9) == 0) {
                if (ent_set) {
                    listed = vita_id_set_has(ent_set, emask, gl->items[i].game_path + 9, true);
                } else {
                    for (int k = 0; k < n && !listed; k++)
                        listed = ents[k].is_dir && strcasecmp(ents[k].name, gl->items[i].game_path + 9) == 0;
                }
            }
            if (!listed && strncmp(gl->items[i].game_path, "ux0:/app/", 9) == 0 &&
                !sys_does_dir_exist(gl->items[i].game_path)) {
                gamelist_remove_at(gl, i);
                changed = true;
            }
        }
    }
    free(vita_set);
    free(ent_set);
    sys_free_dir_list(ents);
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

static char s_poll_id[32];
static volatile int s_poll_state = 0; /* 0 idle, 1 reading, 2 result ready */
static int cart_poll_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    scanner_get_inserted_cartridge_id(s_poll_id, sizeof(s_poll_id));
    __sync_synchronize();
    s_poll_state = 2;
    return sceKernelExitDeleteThread(0);
}
void scanner_poll_cartridge(void) {
    if (!g_app.cfg.setScanCartridges) return;
    if (s_poll_state == 1) return;
    char cur[32] = "";
    bool have = (s_poll_state == 2);
    if (have) snprintf(cur, sizeof(cur), "%s", s_poll_id);
    s_poll_state = 1;
    SceUID th = sceKernelCreateThread("mf_cart_poll", cart_poll_thread, 0x10000100, 0x4000, 0, 0, NULL);
    if (th < 0 || sceKernelStartThread(th, 0, NULL) < 0) {
        if (th >= 0) sceKernelDeleteThread(th);
        s_poll_state = 0;
    }
    if (!have) return;
    if (strcmp(cur, s_last_cart_id) != 0) {
        snprintf(s_last_cart_id, sizeof(s_last_cart_id), "%s", cur);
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
int scanner_backfill_psp_disc_ids(void) {
    static const int types[2] = { 2, 3 };
    int updated = 0;
    for (int ti = 0; ti < 2; ti++) {
        int t = types[ti];
        GameList *list = &g_app.by_apptype[t];
        for (int i = 0; i < list->count; i++) {
            GameEntry *g = &list->items[i];
            if (!g->game_path[0] || is_psp_title_id(g->name)) continue;
            SfoInfo sfo;
            memset(&sfo, 0, sizeof(sfo));
            bool ok = false;
            if (g->is_directory) {
                char pbp[544];
                snprintf(pbp, sizeof(pbp), "%s/EBOOT.PBP", g->game_path);
                if (!sys_does_file_exist(pbp)) {
                    snprintf(pbp, sizeof(pbp), "%s/eboot.pbp", g->game_path);
                    if (!sys_does_file_exist(pbp)) continue;
                }
                ok = sys_extract_pbp_sfo_and_icon(pbp, &sfo, NULL, NULL);
            } else {
                const char *ext = strrchr(g->game_path, '.');
                if (ext && strcasecmp(ext, ".pbp") == 0) {
                    ok = sys_extract_pbp_sfo_and_icon(g->game_path, &sfo, NULL, NULL);
                } else if (t == 2 && ext && (strcasecmp(ext, ".iso") == 0 || strcasecmp(ext, ".cso") == 0)) {
                    ok = read_psp_iso_sfo(g->game_path, &sfo);
                }
            }
            if (ok && sfo.title_id[0] && !psp_id_claimed_elsewhere(t, sfo.title_id, g->game_path)) {
                char old_name[256];
                snprintf(old_name, sizeof(old_name), "%s", g->name);
                snprintf(g->name, sizeof(g->name), "%s", sfo.title_id);
                cache_migrate_game_key(t, old_name, g->name);
                scanner_resolve_artwork_paths(g);
                updated++;
            }
        }
    }
    if (updated > 0) {
        cache_save_all();
        cache_rebuild_all_and_favorites();
        cache_rebuild_recently_played();
        cache_rebuild_active_list();
        art_index_mark_stale();
        ui_invalidate_art_caches();
    }
    return updated;
}
