#include "core/retroflow_import.h"
#include "core/cache.h"
#include "core/config.h"
#include "core/systems.h"
#include "platform/vita_sys.h"
#include "platform/vita_input.h"
#include "ui/ui_common.h"
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static void rf_trim(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    size_t st = 0;
    while (s[st] == ' ' || s[st] == '\t' || s[st] == '\r' || s[st] == '\n') st++;
    if (st > 0) memmove(s, s + st, len - st + 1);
}

static void rf_sanitize(const char *src, char *dst, size_t max_len) {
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
    rf_trim(dst);
}

static const char *rf_short_subfolder_for_apptype(int app_type) {
    switch (app_type) {
        case 0:  return "Homebrew";
        case 1:  return "PS Vita";
        case 2:  return "PSP";
        case 3:  return "PS1";
        case 5:  return "N64";
        case 6:  return "SNES";
        case 7:  return "NES";
        case 8:  return "GBA";
        case 9:  return "GBC";
        case 10: return "GB";
        case 11: return "Dreamcast";
        case 12: return "Sega CD";
        case 13: return "Sega 32X";
        case 14: return "Genesis";
        case 15: return "SMS";
        case 16: return "GG";
        case 17: return "TG16";
        case 18: return "TGCD";
        case 19: return "PCE";
        case 20: return "PCECD";
        case 21: return "Amiga";
        case 22: return "C64";
        case 23: return "WonderSwan Color";
        case 24: return "WonderSwan";
        case 25: return "MSX2";
        case 26: return "MSX";
        case 27: return "ZX Spectrum";
        case 28: return "Atari 7800";
        case 29: return "Atari 5200";
        case 30: return "Atari 2600";
        case 31: return "Atari Lynx";
        case 32: return "ColecoVision";
        case 33: return "Vectrex";
        case 34: return "FBA";
        case 35: return "MAME";
        case 36: return "MAME";
        case 37: return "Neo Geo";
        case 38: return "NGPC";
        case 41: return "Pico-8";
        case 43: return "NDS";
        case 44: return "Atari ST";
        case 45: return "DOS";
        case 46: return "EasyRPG";
        case 47: return "3DS";
        default: return NULL;
    }
}

#define RF_DIR_CACHE_MAX 64
typedef struct {
    char dir[256];
    uint64_t *hashes;
    int count;
    bool valid;
} RfDirEntry;
static RfDirEntry s_rf_dirs[RF_DIR_CACHE_MAX];
static int s_ra_has_dir = -1;
static SceKernelLwMutexWork s_rf_mtx;
static bool s_rf_mtx_ok = false;
static void rf_lock(void) {
    if (!s_rf_mtx_ok)
        s_rf_mtx_ok = sceKernelCreateLwMutex(&s_rf_mtx, "mf_rf_mtx", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL) >= 0;
    if (s_rf_mtx_ok) sceKernelLockLwMutex(&s_rf_mtx, 1, NULL);
}
static void rf_unlock(void) {
    if (s_rf_mtx_ok) sceKernelUnlockLwMutex(&s_rf_mtx, 1);
}

static uint64_t rf_fnv1a_lower(const char *s) {
    uint64_t h = 14695981039346656037ULL;
    if (!s) return h;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        h ^= (uint64_t)c;
        h *= 1099511628211ULL;
    }
    return h;
}

static int rf_u64_cmp(const void *a, const void *b) {
    uint64_t va = *(const uint64_t *)a;
    uint64_t vb = *(const uint64_t *)b;
    return (va < vb) ? -1 : ((va > vb) ? 1 : 0);
}

void rf_clear_dir_cache(void) {
    rf_lock();
    for (int i = 0; i < RF_DIR_CACHE_MAX; i++) {
        free(s_rf_dirs[i].hashes);
        s_rf_dirs[i].hashes = NULL;
        s_rf_dirs[i].dir[0] = '\0';
        s_rf_dirs[i].count = 0;
        s_rf_dirs[i].valid = false;
    }
    s_ra_has_dir = -1;
    rf_unlock();
}

static bool rf_file_exists(const char *full_path) {
    if (!full_path || !full_path[0]) return false;
    const char *slash = strrchr(full_path, '/');
    if (!slash || slash == full_path || !slash[1]) return sys_does_file_exist(full_path);
    size_t dlen = (size_t)(slash - full_path);
    if (dlen >= 255) return sys_does_file_exist(full_path);
    char dir[256];
    memcpy(dir, full_path, dlen);
    dir[dlen] = '\0';
    const char *fname = slash + 1;

    rf_lock();
    int slot = -1;
    for (int i = 0; i < RF_DIR_CACHE_MAX; i++) {
        if (s_rf_dirs[i].valid) {
            if (strcmp(s_rf_dirs[i].dir, dir) == 0) {
                slot = i;
                break;
            }
        } else if (slot < 0) {
            slot = i;
        }
    }
    if (slot < 0) {
        rf_unlock();
        return sys_does_file_exist(full_path);
    }

    RfDirEntry *e = &s_rf_dirs[slot];
    if (!e->valid) {
        e->valid = true;
        e->count = 0;
        e->hashes = NULL;
        snprintf(e->dir, sizeof(e->dir), "%s", dir);
        SceUID dfd = sceIoDopen(dir);
        if (dfd >= 0) {
            int cap = 0;
            SceIoDirent ent;
            while (sceIoDread(dfd, &ent) > 0) {
                if (!ent.d_name[0] || ent.d_name[0] == '.') continue;
                if (e->count >= cap) {
                    int ncap = (cap == 0) ? 128 : (cap * 2);
                    if (ncap > 8192) break;
                    uint64_t *nh = (uint64_t *)realloc(e->hashes, (size_t)ncap * sizeof(uint64_t));
                    if (!nh) break;
                    e->hashes = nh;
                    cap = ncap;
                }
                e->hashes[e->count++] = rf_fnv1a_lower(ent.d_name);
            }
            sceIoDclose(dfd);
            if (e->count > 1) qsort(e->hashes, (size_t)e->count, sizeof(uint64_t), rf_u64_cmp);
        }
    }
    if (e->count <= 0) {
        rf_unlock();
        return false;
    }
    uint64_t target = rf_fnv1a_lower(fname);
    int lo = 0, hi = e->count - 1;
    bool found = false;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        uint64_t v = e->hashes[mid];
        if (v == target) { found = true; break; }
        if (v < target) lo = mid + 1;
        else hi = mid - 1;
    }
    rf_unlock();
    return found;
}

static bool rf_cand_dup(const char *const cands[], int ci) {
    if (!cands[ci] || !cands[ci][0]) return true;
    for (int pj = 0; pj < ci; pj++) {
        if (cands[pj] && cands[pj][0] && strcasecmp(cands[pj], cands[ci]) == 0) return true;
    }
    return false;
}

static bool rf_find_in_root(const char *root, const GameEntry *g, char *out, size_t max_len) {
    if (!g || !out || max_len == 0 || !g_app.cfg.useRetroFlowArt) return false;
    out[0] = '\0';
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    const char *subs[3];
    int nsub = 0;
    if (sd && sd->cover_folder && sd->cover_folder[0]) subs[nsub++] = sd->cover_folder;
    const char *sh = rf_short_subfolder_for_apptype(g->app_type);
    if (sh && (nsub == 0 || strcmp(subs[0], sh) != 0)) subs[nsub++] = sh;
    if (g->app_type >= 0 && g->app_type <= 3) subs[nsub++] = "";
    if (nsub == 0) return false;

    char san_title[256], stem[256];
    rf_sanitize(g->apptitle[0] ? g->apptitle : g->name, san_title, sizeof(san_title));
    stem[0] = '\0';
    if (g->game_path[0]) {
        const char *slash = strrchr(g->game_path, '/');
        const char *base = slash ? (slash + 1) : g->game_path;
        snprintf(stem, sizeof(stem), "%s", base);
        char *dot = strrchr(stem, '.');
        if (dot && dot != stem) *dot = '\0';
    }

    const char *cands[4] = { g->name, san_title, g->name_title_search, stem };
    static const char *const exts[2] = { ".png", ".jpg" };
    char probe[512];
    for (int s = 0; s < nsub; s++) {
        for (int i = 0; i < 4; i++) {
            if (rf_cand_dup(cands, i)) continue;
            for (int e = 0; e < 2; e++) {
                if (subs[s][0]) snprintf(probe, sizeof(probe), "%s/%s/%s%s", root, subs[s], cands[i], exts[e]);
                else            snprintf(probe, sizeof(probe), "%s/%s%s", root, cands[i], exts[e]);
                if (rf_file_exists(probe)) {
                    snprintf(out, max_len, "%s", probe);
                    return true;
                }
            }
        }
    }
    return false;
}

bool ra_find_local_thumb(const GameEntry *g, bool is_snap, char *out, size_t max_len) {
    if (!g || !out || max_len == 0) return false;
    out[0] = '\0';
    rf_lock();
    if (s_ra_has_dir < 0) s_ra_has_dir = sys_does_dir_exist("ux0:/data/retroarch/thumbnails") ? 1 : 0;
    int has_ra = s_ra_has_dir;
    rf_unlock();
    if (!has_ra) return false;
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd || !sd->cover_folder || !sd->cover_folder[0]) return false;

    char san_title[256], san_search[256], san_stem[256];
    rf_sanitize(g->apptitle[0] ? g->apptitle : g->name, san_title, sizeof(san_title));
    rf_sanitize(g->name_title_search, san_search, sizeof(san_search));
    san_stem[0] = '\0';
    if (g->game_path[0]) {
        const char *slash = strrchr(g->game_path, '/');
        const char *base = slash ? (slash + 1) : g->game_path;
        char raw_stem[256];
        snprintf(raw_stem, sizeof(raw_stem), "%s", base);
        char *dot = strrchr(raw_stem, '.');
        if (dot && dot != raw_stem) *dot = '\0';
        rf_sanitize(raw_stem, san_stem, sizeof(san_stem));
    }

    const char *kind_dir = is_snap ? "Named_Snaps" : "Named_Boxarts";
    const char *cands[4] = { san_stem, san_search, san_title, g->name };
    char probe[512];
    for (int i = 0; i < 4; i++) {
        if (rf_cand_dup(cands, i)) continue;
        snprintf(probe, sizeof(probe), "ux0:/data/retroarch/thumbnails/%s/%s/%s.png",
                 sd->cover_folder, kind_dir, cands[i]);
        if (rf_file_exists(probe)) {
            snprintf(out, max_len, "%s", probe);
            return true;
        }
    }
    return false;
}

bool rf_is_installed(void) {
    return sys_does_dir_exist(MF_RETROFLOW_DIR);
}

bool rf_find_cover(const GameEntry *g, char *out, size_t max_len) {
    return rf_find_in_root(MF_RETROFLOW_DIR "/COVERS", g, out, max_len);
}

bool rf_find_bg(const GameEntry *g, char *out, size_t max_len) {
    return rf_find_in_root(MF_RETROFLOW_DIR "/BACKGROUNDS", g, out, max_len);
}

static GameEntry *find_game_by_key_or_name(const char *token) {
    if (!token || !token[0]) return NULL;
    for (int i = 0; i < g_app.all_games.count; i++) {
        GameEntry *g = &g_app.all_games.items[i];
        if (strcmp(g->name, token) == 0 || strcasecmp(g->apptitle, token) == 0) return g;
    }
    return NULL;
}

static bool copy_file_if_missing(const char *src, const char *dst) {
    if (!src || !dst || !src[0] || !dst[0]) return false;
    if (sys_does_file_exist(dst)) return false;
    SceUID in_fd = sceIoOpen(src, SCE_O_RDONLY, 0);
    if (in_fd < 0) return false;
    SceUID out_fd = sceIoOpen(dst, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (out_fd < 0) {
        sceIoClose(in_fd);
        return false;
    }
    uint8_t buf[16384];
    bool ok = true;
    for (;;) {
        int r = sceIoRead(in_fd, buf, sizeof(buf));
        if (r < 0) { ok = false; break; }
        if (r == 0) break;
        if (sceIoWrite(out_fd, buf, (SceSize)r) != r) { ok = false; break; }
    }
    sceIoClose(in_fd);
    sceIoClose(out_fd);
    if (!ok) sys_delete_file(dst);
    return ok;
}

static bool parse_lua_kv(const char *line, char *key, size_t ksz, char *val, size_t vsz) {
    if (!line || !key || !val) return false;
    key[0] = '\0'; val[0] = '\0';
    const char *eq = strchr(line, '=');
    if (!eq) return false;
    const char *ks = line;
    const char *ke = eq;
    while (ks < ke && (*ks == ' ' || *ks == '\t' || *ks == '[' || *ks == '"')) ks++;
    while (ke > ks && (ke[-1] == ' ' || ke[-1] == '\t' || ke[-1] == ']' || ke[-1] == '"')) ke--;
    size_t klen = (size_t)(ke - ks);
    if (klen == 0 || klen >= ksz) return false;
    memcpy(key, ks, klen);
    key[klen] = '\0';

    const char *vs = eq + 1;
    while (*vs == ' ' || *vs == '\t' || *vs == '"') vs++;
    const char *ve = vs + strlen(vs);
    while (ve > vs && (ve[-1] == ' ' || ve[-1] == '\t' || ve[-1] == '\r' || ve[-1] == '\n' ||
                       ve[-1] == ',' || ve[-1] == '"')) ve--;
    size_t vlen = (size_t)(ve - vs);
    if (vlen == 0 || vlen >= vsz) return false;
    memcpy(val, vs, vlen);
    val[vlen] = '\0';
    return true;
}

int rf_import_data(char *summary, size_t cap) {
    if (!rf_is_installed()) {
        if (summary && cap > 0) snprintf(summary, cap, "RetroFlow folder not found at ux0:/data/RetroFlow/.");
        return 0;
    }
    int imp_favs = 0, imp_cols = 0, imp_renames = 0, imp_dirs = 0;

    {
        size_t sz = 0;
        char *buf = (char *)sys_read_file_all(MF_RETROFLOW_DIR "/favorites.dat", &sz);
        if (buf && sz > 0) {
            char *p = buf;
            while (*p) {
                char *eol = strchr(p, '\n');
                if (eol) *eol = '\0';
                rf_trim(p);
                if (p[0] && !config_is_favorite(p)) {
                    config_set_favorite(p, true);
                    imp_favs++;
                }
                if (!eol) break;
                p = eol + 1;
            }
            if (imp_favs > 0) config_save_favorites();
        }
        free(buf);
    }

    {
        DirEntryInfo *ents = NULL;
        int n = sys_list_dir(MF_RETROFLOW_DIR "/COLLECTIONS", &ents);
        for (int i = 0; i < n; i++) {
            if (ents[i].is_dir) continue;
            const char *ext = strrchr(ents[i].name, '.');
            if (!ext || (strcasecmp(ext, ".dat") != 0 && strcasecmp(ext, ".txt") != 0)) continue;
            char col_name[128];
            size_t nlen = (size_t)(ext - ents[i].name);
            if (nlen == 0 || nlen >= sizeof(col_name)) continue;
            memcpy(col_name, ents[i].name, nlen);
            col_name[nlen] = '\0';
            int cidx = -1;
            for (int c = 0; c < g_app.collection_count; c++) {
                if (strcasecmp(g_app.collections[c].display_name, col_name) == 0) {
                    cidx = c;
                    break;
                }
            }
            if (cidx < 0) cidx = cache_create_collection(col_name);
            if (cidx < 0) continue;
            char path[512];
            snprintf(path, sizeof(path), "%s/COLLECTIONS/%s", MF_RETROFLOW_DIR, ents[i].name);
            size_t sz = 0;
            char *buf = (char *)sys_read_file_all(path, &sz);
            if (buf && sz > 0) {
                int added_here = 0;
                char *p = buf;
                while (*p) {
                    char *eol = strchr(p, '\n');
                    if (eol) *eol = '\0';
                    rf_trim(p);
                    if (p[0]) {
                        GameEntry *g = find_game_by_key_or_name(p);
                        if (g && !cache_is_in_collection(cidx, g)) {
                            cache_add_to_collection(cidx, g);
                            added_here++;
                        }
                    }
                    if (!eol) break;
                    p = eol + 1;
                }
                if (added_here > 0) {
                    cache_save_collection(cidx);
                    imp_cols++;
                }
            }
            free(buf);
        }
        sys_free_dir_list(ents);
        if (imp_cols > 0) cache_save_collections_manifest();
    }

    {
        static const char *const k_ren[2] = {
            MF_RETROFLOW_DIR "/renamed_games.lua",
            MF_RETROFLOW_DIR "/renamed_games.dat"
        };
        for (int f = 0; f < 2; f++) {
            size_t sz = 0;
            char *buf = (char *)sys_read_file_all(k_ren[f], &sz);
            if (!buf || sz == 0) { free(buf); continue; }
            char *p = buf;
            while (*p) {
                char *eol = strchr(p, '\n');
                if (eol) *eol = '\0';
                char k[256], v[256];
                if (parse_lua_kv(p, k, sizeof(k), v, sizeof(v))) {
                    GameEntry *g = find_game_by_key_or_name(k);
                    if (g && !cache_original_title(g)) {
                        cache_set_renamed_game(g, v);
                        imp_renames++;
                    }
                }
                if (!eol) break;
                p = eol + 1;
            }
            free(buf);
        }
    }

    {
        static const char *const k_rom[2] = {
            MF_RETROFLOW_DIR "/rom_directories.lua",
            MF_RETROFLOW_DIR "/rom_directories.dat"
        };
        for (int f = 0; f < 2; f++) {
            size_t sz = 0;
            char *buf = (char *)sys_read_file_all(k_rom[f], &sz);
            if (!buf || sz == 0) { free(buf); continue; }
            char *p = buf;
            while (*p) {
                char *eol = strchr(p, '\n');
                if (eol) *eol = '\0';
                char k[128], v[512];
                if (parse_lua_kv(p, k, sizeof(k), v, sizeof(v))) {
                    const char *cur = sys_get_rom_dir(k);
                    if ((!cur || !cur[0]) && sys_does_dir_exist(v)) {
                        sys_set_rom_dir(k, v);
                        imp_dirs++;
                    }
                }
                if (!eol) break;
                p = eol + 1;
            }
            free(buf);
        }
        if (imp_dirs > 0) sys_save_rom_dirs();
    }

    if (imp_favs > 0 || imp_cols > 0 || imp_renames > 0) {
        cache_rebuild_all_and_favorites();
        cache_rebuild_active_list();
    }

    int total = imp_favs + imp_cols + imp_renames + imp_dirs;
    if (summary && cap > 0) {
        if (total == 0) {
            snprintf(summary, cap, "No new RetroFlow entries to import.\nExisting ModernFlow data was kept unchanged.");
        } else {
            snprintf(summary, cap,
                     "Imported %d collections, %d favorites,\n%d renamed games, and %d ROM folders.",
                     imp_cols, imp_favs, imp_renames, imp_dirs);
        }
    }
    return total;
}

int rf_copy_art_to_modernflow(void) {
    if (!rf_is_installed()) return 0;
    int saved_flag = g_app.cfg.useRetroFlowArt;
    g_app.cfg.useRetroFlowArt = 1;
    int copied = 0;
    int total = g_app.all_games.count;
    uint32_t cancel_btn = g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CROSS : SCE_CTRL_CIRCLE;
    for (int i = 0; i < total; i++) {
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed() || input_held(cancel_btn)) break;
        const GameEntry *g = &g_app.all_games.items[i];
        char msg[192];
        snprintf(msg, sizeof(msg), "Copying RetroFlow art (%d/%d): %s", i + 1, total, g->apptitle);
        ui_render_scan_progress(i + 1, total, msg);
        char src[512], dst[512], san[256];
        rf_sanitize(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
        if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
        if (g->cover_path_local[0] && rf_find_cover(g, src, sizeof(src))) {
            const char *ext = strrchr(src, '.');
            sys_create_dir_recursive(g->cover_path_local);
            snprintf(dst, sizeof(dst), "%s%s%s", g->cover_path_local, san, ext ? ext : ".png");
            if (copy_file_if_missing(src, dst)) copied++;
        }
        if (g->snap_path_local[0] && rf_find_bg(g, src, sizeof(src))) {
            const char *ext = strrchr(src, '.');
            sys_create_dir_recursive(g->snap_path_local);
            snprintf(dst, sizeof(dst), "%s%s%s", g->snap_path_local, san, ext ? ext : ".png");
            if (copy_file_if_missing(src, dst)) copied++;
        }
    }
    g_app.cfg.useRetroFlowArt = saved_flag;
    return copied;
}
