#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include "core/cache.h"
#include "core/systems.h"
#include "core/config.h"
#include "scanner/scanner.h"
#include "platform/vita_sys.h"
#include <psp2/io/fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define MF_NATIVE_CACHE_PATH MF_CACHE_DIR "/mf_native.bin"
#define MF_CACHE_MAGIC "MFCACHE1"
typedef struct {
    char name[256];
    int app_type;
    char new_title[256];
} RenameRec;
typedef struct {
    char name[256];
    int app_type;
    char game_path[512];
} HiddenRec;
static RenameRec *s_renames = NULL; static int s_rename_n = 0; static int s_rename_cap = 0;
static HiddenRec *s_hiddens = NULL; static int s_hidden_n = 0; static int s_hidden_cap = 0;
static void parse_lua_entry_list(const char *path, GameList *out_list, int forced_apptype) {
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(path, &sz);
    if (!txt) return;
    GameEntry cur;
    memset(&cur, 0, sizeof(cur));
    bool in_item = false;
    int depth = 0;
    char *p = txt;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        bool in_quote = false;
        for (char *c = p; *c; c++) {
            if (*c == '\\' && in_quote && c[1]) { c++; continue; }
            if (*c == '"') { in_quote = !in_quote; continue; }
            if (in_quote) continue;
            if (*c == '{') {
                depth++;
                if (depth == 2) {
                    memset(&cur, 0, sizeof(cur));
                    cur.app_type = forced_apptype;
                    in_item = true;
                }
            } else if (*c == '}') {
                if (depth == 2 && in_item) {
                    if (cur.name[0] || cur.game_path[0]) {
                        if (!cur.name[0] && cur.game_path[0]) {
                            const char *sl = strrchr(cur.game_path, '/');
                            snprintf(cur.name, sizeof(cur.name), "%s", sl ? (sl + 1) : cur.game_path);
                        }
                        if (!cur.apptitle[0]) snprintf(cur.apptitle, sizeof(cur.apptitle), "%s", cur.name);
                        gamelist_add(out_list, &cur);
                    }
                    in_item = false;
                }
                if (depth > 0) depth--;
            }
        }
        if (in_item) {
            char *ks = strstr(p, "[\"");
            if (ks) {
                ks += 2;
                char *ke = strstr(ks, "\"]");
                if (ke) {
                    *ke = '\0';
                    char *eq = strchr(ke + 2, '=');
                    if (eq) {
                        eq++;
                        while (*eq == ' ' || *eq == '\t') eq++;
                        char val[512] = "";
                        if (*eq == '"') {
                            eq++;
                            size_t j = 0;
                            while (*eq && *eq != '"' && j < sizeof(val) - 1) {
                                if (*eq == '\\' && eq[1]) eq++;
                                val[j++] = *eq++;
                            }
                            val[j] = '\0';
                        } else {
                            size_t j = 0;
                            while (*eq && *eq != ',' && *eq != '\r' && j < sizeof(val) - 1) {
                                val[j++] = *eq++;
                            }
                            val[j] = '\0';
                        }
                        if (strcmp(ks, "name") == 0) snprintf(cur.name, sizeof(cur.name), "%s", val);
                        else if (strcmp(ks, "titleid") == 0 && !cur.name[0]) snprintf(cur.name, sizeof(cur.name), "%s", val);
                        else if (strcmp(ks, "apptitle") == 0) snprintf(cur.apptitle, sizeof(cur.apptitle), "%s", val);
                        else if (strcmp(ks, "title") == 0 && !cur.apptitle[0]) snprintf(cur.apptitle, sizeof(cur.apptitle), "%s", val);
                        else if (strcmp(ks, "name_title_search") == 0) snprintf(cur.name_title_search, sizeof(cur.name_title_search), "%s", val);
                        else if (strcmp(ks, "game_path") == 0) snprintf(cur.game_path, sizeof(cur.game_path), "%s", val);
                        else if (strcmp(ks, "icon_path") == 0) snprintf(cur.icon_path, sizeof(cur.icon_path), "%s", val);
                        else if (strcmp(ks, "snap_path_local") == 0) snprintf(cur.snap_path_local, sizeof(cur.snap_path_local), "%s", val);
                        else if (strcmp(ks, "icon2_path") == 0) snprintf(cur.icon2_path, sizeof(cur.icon2_path), "%s", val);
                        else if (strcmp(ks, "cover_path_local") == 0) snprintf(cur.cover_path_local, sizeof(cur.cover_path_local), "%s", val);
                        else if (strcmp(ks, "cover_path_online") == 0) snprintf(cur.cover_path_online, sizeof(cur.cover_path_online), "%s", val);
                        else if (strcmp(ks, "snap_path_online") == 0) snprintf(cur.snap_path_online, sizeof(cur.snap_path_online), "%s", val);
                        else if (strcmp(ks, "app_type") == 0) cur.app_type = atoi(val);
                        else if (strcmp(ks, "app_type_default") == 0) cur.app_type_default = atoi(val);
                        else if (strcmp(ks, "directory") == 0) cur.is_directory = (strcmp(val, "true") == 0);
                        else if (strcmp(ks, "cover") == 0) cur.has_cover = (strcmp(val, "true") == 0);
                        else if (strcmp(ks, "favourite") == 0) cur.is_favourite = (strcmp(val, "true") == 0);
                        else if (strcmp(ks, "hidden") == 0) cur.is_hidden = (strcmp(val, "true") == 0);
                        else if (strcmp(ks, "cartridge") == 0) cur.is_cartridge = (strcmp(val, "true") == 0);
                        else if (strcmp(ks, "custom_sort_order") == 0) cur.custom_sort_order = atoi(val);
                    }
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(txt);
}
static void write_lua_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const char *p = s ? s : ""; *p; p++) {
        if (*p == '"' || *p == '\\') fputc('\\', fp);
        if (*p == '\n') { fputs("\\n", fp); continue; }
        if (*p == '\r') continue;
        fputc(*p, fp);
    }
    fputc('"', fp);
}
static void save_lua_entry_list(const char *path, const GameList *list) {
    FILE *fp = fopen(path, "w");
    if (!fp) return;
    fprintf(fp, "return\n{\n");
    for (int i = 0; i < list->count; i++) {
        const GameEntry *g = &list->items[i];
        fprintf(fp, "\t{\n");
        fprintf(fp, "\t\t[\"name\"] = "); write_lua_escaped(fp, g->name); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"apptitle\"] = "); write_lua_escaped(fp, g->apptitle); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"name_title_search\"] = "); write_lua_escaped(fp, g->name_title_search); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"game_path\"] = "); write_lua_escaped(fp, g->game_path); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"icon_path\"] = "); write_lua_escaped(fp, g->icon_path); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"snap_path_local\"] = "); write_lua_escaped(fp, g->snap_path_local); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"app_type\"] = %d,\n", g->app_type);
        fprintf(fp, "\t\t[\"directory\"] = %s,\n", g->is_directory ? "true" : "false");
        fprintf(fp, "\t\t[\"cover\"] = %s,\n", g->has_cover ? "true" : "false");
        fprintf(fp, "\t\t[\"favourite\"] = %s,\n", g->is_favourite ? "true" : "false");
        fprintf(fp, "\t\t[\"hidden\"] = %s,\n", g->is_hidden ? "true" : "false");
        if (g->custom_sort_order > 0) {
            fprintf(fp, "\t\t[\"custom_sort_order\"] = %d,\n", g->custom_sort_order);
        }
        fprintf(fp, "\t},\n");
    }
    fprintf(fp, "}\n");
    fclose(fp);
}
void cache_init(void) {
    for (int i = 0; i < 48; i++) gamelist_init(&g_app.by_apptype[i]);
    gamelist_init(&g_app.all_games);
    gamelist_init(&g_app.favorites);
    gamelist_init(&g_app.recents_all);
    gamelist_init(&g_app.recently_played);
    gamelist_init(&g_app.search_results);
    gamelist_init(&g_app.active_view_list);
    g_app.collections = NULL;
    g_app.collection_count = 0;
    g_app.collection_cap = 0;
}
void cache_shutdown(void) {
    for (int i = 0; i < 48; i++) gamelist_free(&g_app.by_apptype[i]);
    gamelist_free(&g_app.all_games);
    gamelist_free(&g_app.favorites);
    gamelist_free(&g_app.recents_all);
    gamelist_free(&g_app.recently_played);
    gamelist_free(&g_app.search_results);
    gamelist_free(&g_app.active_view_list);
    for (int i = 0; i < g_app.collection_count; i++) gamelist_free(&g_app.collections[i].games);
    free(g_app.collections);
    g_app.collections = NULL;
    g_app.collection_count = 0;
}
bool cache_native_exists(void) {
    return sys_does_file_exist(MF_NATIVE_CACHE_PATH);
}
typedef struct { int app_type; char name[256]; char title[256]; } OrigTitle;
static OrigTitle *s_orig = NULL;
static int s_orig_n = 0, s_orig_cap = 0;
#define ORIG_FILE MF_DATA_DIR "/original_titles.dat"
const char *cache_original_title(const GameEntry *g) {
    if (!g) return NULL;
    for (int i = 0; i < s_orig_n; i++) {
        if (s_orig[i].app_type == g->app_type && strcmp(s_orig[i].name, g->name) == 0) return s_orig[i].title;
    }
    if (g->app_type_default != g->app_type) {
        for (int i = 0; i < s_orig_n; i++) {
            if (s_orig[i].app_type == g->app_type_default && strcmp(s_orig[i].name, g->name) == 0) return s_orig[i].title;
        }
    }
    return NULL;
}
const char *cache_art_title(const GameEntry *g) {
    if (!g) return "";
    const char *orig = cache_original_title(g);
    if (orig && orig[0]) return orig;
    return g->apptitle[0] ? g->apptitle : g->name;
}
typedef struct { char name[256]; int64_t bytes; } SizeRec;
static SizeRec *s_sizes = NULL;
static int s_size_n = 0, s_size_cap = 0;
static bool s_sizes_loaded = false;
#define GAME_SIZES_FILE MF_DATA_DIR "/game_sizes.dat"
static void sizes_add_mem(const char *name, int64_t bytes) {
    if (!name || !name[0] || bytes <= 0) return;
    for (int i = 0; i < s_size_n; i++) {
        if (strcmp(s_sizes[i].name, name) == 0) {
            s_sizes[i].bytes = bytes;
            return;
        }
    }
    if (s_size_n >= s_size_cap) {
        int cap = s_size_cap ? s_size_cap * 2 : 32;
        SizeRec *p = realloc(s_sizes, (size_t)cap * sizeof(SizeRec));
        if (!p) return;
        s_sizes = p;
        s_size_cap = cap;
    }
    snprintf(s_sizes[s_size_n].name, 256, "%s", name);
    s_sizes[s_size_n].bytes = bytes;
    s_size_n++;
}
static void sizes_load(void) {
    if (s_sizes_loaded) return;
    s_sizes_loaded = true;
    s_size_n = 0;
    FILE *fp = fopen(GAME_SIZES_FILE, "r");
    if (!fp) return;
    char line[320];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *t = strchr(line, '\t');
        if (!t) continue;
        *t = '\0';
        int64_t b = strtoll(t + 1, NULL, 10);
        if (b > 0) sizes_add_mem(line, b);
    }
    fclose(fp);
}
static void sizes_save(void) {
    FILE *fp = fopen(GAME_SIZES_FILE, "w");
    if (!fp) return;
    for (int i = 0; i < s_size_n; i++) {
        fprintf(fp, "%s\t%lld\n", s_sizes[i].name, (long long)s_sizes[i].bytes);
    }
    fclose(fp);
}
int64_t cache_get_game_size(const GameEntry *g) {
    if (!g || !g->name[0]) return -1;
    sizes_load();
    for (int i = 0; i < s_size_n; i++) {
        if (strcmp(s_sizes[i].name, g->name) == 0 && s_sizes[i].bytes > 0) return s_sizes[i].bytes;
    }
    return -1;
}
void cache_set_game_size(const GameEntry *g, int64_t bytes) {
    if (!g || !g->name[0] || bytes <= 0) return;
    sizes_load();
    sizes_add_mem(g->name, bytes);
    sizes_save();
}
void cache_remove_game_size(const GameEntry *g) {
    if (!g || !g->name[0]) return;
    sizes_load();
    bool changed = false;
    for (int i = 0; i < s_size_n; ) {
        if (strcmp(s_sizes[i].name, g->name) == 0) {
            if (i + 1 < s_size_n) {
                memmove(&s_sizes[i], &s_sizes[i + 1], (size_t)(s_size_n - i - 1) * sizeof(SizeRec));
            }
            s_size_n--;
            changed = true;
        } else {
            i++;
        }
    }
    if (changed) sizes_save();
}
void cache_format_size(int64_t bytes, char *out, size_t max_len) {
    if (!out || max_len == 0) return;
    out[0] = '\0';
    if (bytes <= 0) return;
    if (bytes >= 1024LL * 1024LL * 1024LL) {
        snprintf(out, max_len, "%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
    } else if (bytes >= 1024LL * 1024LL) {
        snprintf(out, max_len, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
    } else {
        snprintf(out, max_len, "%lld KB", (long long)(bytes / 1024));
    }
}
static bool orig_add(int app_type, const char *name, const char *title) {
    if (s_orig_n >= s_orig_cap) {
        int cap = s_orig_cap ? s_orig_cap * 2 : 32;
        OrigTitle *p = realloc(s_orig, (size_t)cap * sizeof(OrigTitle));
        if (!p) return false;
        s_orig = p;
        s_orig_cap = cap;
    }
    s_orig[s_orig_n].app_type = app_type;
    snprintf(s_orig[s_orig_n].name, 256, "%s", name);
    snprintf(s_orig[s_orig_n].title, 256, "%s", title);
    s_orig_n++;
    return true;
}
static void orig_remember(const GameEntry *g) {
    if (!g->apptitle[0] || cache_original_title(g)) return;
    if (!orig_add(g->app_type, g->name, g->apptitle)) return;
    FILE *fp = fopen(ORIG_FILE, "a");
    if (!fp) return;
    fprintf(fp, "%d\t%s\t%s\n", g->app_type, g->name, g->apptitle);
    fclose(fp);
}
static void orig_load(void) {
    s_orig_n = 0;
    FILE *fp = fopen(ORIG_FILE, "r");
    if (!fp) return;
    char line[600];
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *a = strchr(line, '\t');
        char *b = a ? strchr(a + 1, '\t') : NULL;
        if (!b) continue;
        *a = '\0';
        *b = '\0';
        orig_add(atoi(line), a + 1, b + 1);
    }
    fclose(fp);
}
static void apply_user_metadata_to_entry(GameEntry *g) {
    g->is_favourite = config_is_favorite(g->name);
    g->compat_status = config_compat_get(g);
    g->is_hidden = false;
    for (int h = 0; h < s_hidden_n; h++) {
        if (s_hiddens[h].app_type == g->app_type && strcmp(s_hiddens[h].name, g->name) == 0) {
            g->is_hidden = true;
            break;
        }
    }
    for (int r = 0; r < s_rename_n; r++) {
        if (s_renames[r].app_type == g->app_type && strcmp(s_renames[r].name, g->name) == 0) {
            if (strcmp(g->apptitle, s_renames[r].new_title) != 0) orig_remember(g);
            snprintf(g->apptitle, sizeof(g->apptitle), "%s", s_renames[r].new_title);
            break;
        }
    }
}
void mf_boot_mark(const char *name);

static SceUID s_pre_thread = -1;
static uint8_t *s_pre_bin = NULL;
static size_t s_pre_sz = 0;
unsigned long cache_prefetch_ms = 0;
static int cache_prefetch_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    uint64_t t0 = sceKernelGetProcessTimeWide();
    s_pre_bin = (uint8_t *)sys_read_file_all(MF_NATIVE_CACHE_PATH, &s_pre_sz);
    cache_prefetch_ms = (unsigned long)((sceKernelGetProcessTimeWide() - t0) / 1000ULL);
    return 0;
}
void cache_prefetch_start(void) {
    s_pre_thread = sceKernelCreateThread("mf_cache_read", cache_prefetch_thread, 0x10000100, 0x10000, 0, 0x00070000, NULL);
    if (s_pre_thread >= 0 && sceKernelStartThread(s_pre_thread, 0, NULL) < 0) {
        sceKernelDeleteThread(s_pre_thread);
        s_pre_thread = -1;
    }
}
static void sort_renamed_apptypes(void);
bool cache_load_all(void) {
    uint64_t bt_meta = 0, bt_art = 0;
    int bt_art_n = 0;
    static char bt_msg[96];
    for (int i = 0; i < 48; i++) gamelist_clear(&g_app.by_apptype[i]);
    cache_load_renamed_games();
    cache_load_hidden_games();
    mf_boot_mark("cache_renamed_hidden");
    bool loaded = false;
    int total_loaded = 0;
    size_t bin_sz = 0;
    uint8_t *bin = NULL;
    if (s_pre_thread >= 0) {
        sceKernelWaitThreadEnd(s_pre_thread, NULL, NULL);
        sceKernelDeleteThread(s_pre_thread);
        s_pre_thread = -1;
        bin = s_pre_bin;
        bin_sz = s_pre_sz;
        s_pre_bin = NULL;
    }
    if (!bin) bin = (uint8_t *)sys_read_file_all(MF_NATIVE_CACHE_PATH, &bin_sz);
    mf_boot_mark("cache_file_read");
    if (bin && bin_sz >= 8 && memcmp(bin, MF_CACHE_MAGIC, 8) == 0) {
        size_t pos = 8;
        for (int t = 0; t < 48; t++) {
            if (pos + sizeof(int32_t) > bin_sz) break;
            int32_t cnt = 0;
            memcpy(&cnt, bin + pos, sizeof(int32_t));
            pos += sizeof(int32_t);
            if (cnt < 0 || cnt > 20000) break;
            size_t need = (size_t)cnt * sizeof(GameEntry);
            if (pos + need > bin_sz) break;
            if (cnt > 0) {
                GameList *gl = &g_app.by_apptype[t];
                if (gl->capacity < cnt) {
                    GameEntry *ni = (GameEntry *)realloc(gl->items, (size_t)cnt * sizeof(GameEntry));
                    if (!ni) break;
                    gl->items = ni;
                    gl->capacity = cnt;
                }
                memcpy(gl->items, bin + pos, need);
                gl->count = cnt;
                pos += need;
                for (int i = 0; i < cnt; i++) {
                    GameEntry *e = &gl->items[i];
                    if (e->app_type_default == 0 && e->app_type != 0 && config_get_override_apptype(e->name) < 0) {
                        e->app_type_default = e->app_type;
                    }
                    uint64_t bt0 = sceKernelGetProcessTimeWide();
                    apply_user_metadata_to_entry(e);
                    uint64_t bt1 = sceKernelGetProcessTimeWide();
                    bt_meta += bt1 - bt0;
                    if (!e->icon_path[0] || !e->snap_path_local[0] || !e->cover_path_local[0]) {
                        scanner_resolve_artwork_paths(e);
                        bt_art += sceKernelGetProcessTimeWide() - bt1;
                        bt_art_n++;
                    }
                    total_loaded++;
                }
            }
        }
        loaded = (total_loaded > 0);
        if (!loaded) {
            for (int i = 0; i < 48; i++) gamelist_clear(&g_app.by_apptype[i]);
            total_loaded = 0;
        }
    }
    free(bin);
    snprintf(bt_msg, sizeof(bt_msg), "cache_entries games=%d meta_ms=%lu art_searched=%d art_ms=%lu",
             total_loaded, (unsigned long)(bt_meta / 1000ULL), bt_art_n, (unsigned long)(bt_art / 1000ULL));
    mf_boot_mark(bt_msg);
    if (!loaded && sys_does_file_exist(MF_CACHE_DIR "/db_games.lua")) {
        for (int i = 0; i < sys_def_count(); i++) {
            const SystemDef *sd = sys_def_at(i);
            char p[512];
            snprintf(p, sizeof(p), "%s/%s", MF_CACHE_DIR, sd->user_db_file);
            if (sys_does_file_exist(p)) {
                parse_lua_entry_list(p, &g_app.by_apptype[sd->app_type], sd->app_type);
                for (int j = 0; j < g_app.by_apptype[sd->app_type].count; j++) {
                    GameEntry *e = &g_app.by_apptype[sd->app_type].items[j];
                    apply_user_metadata_to_entry(e);
                    if (!e->icon_path[0] || strcmp(e->icon_path, "app0:/DATA/noimg.png") == 0 ||
                        !sys_does_file_exist(e->icon_path) || !e->snap_path_local[0] || !e->cover_path_local[0]) {
                        scanner_resolve_artwork_paths(e);
                    }
                    total_loaded++;
                }
            }
        }
        loaded = (total_loaded > 0);
        if (loaded) {
            cache_save_all();
        }
    }
    cache_load_recently_played();
    cache_load_collections();
    sort_renamed_apptypes();
    cache_rebuild_all_and_favorites();
    cache_rebuild_active_list();
    return loaded;
}
static bool sce_write_all(SceUID fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t left = len;
    while (left > 0) {
        size_t chunk = (left > 512 * 1024) ? (512 * 1024) : left;
        int w = sceIoWrite(fd, p, (SceSize)chunk);
        if (w <= 0) return false;
        p += (size_t)w;
        left -= (size_t)w;
    }
    return true;
}
bool cache_save_all(void) {
    sys_create_dir_recursive(MF_CACHE_DIR);
    const char *tmp_path = MF_NATIVE_CACHE_PATH ".tmp";
    SceUID fd = sceIoOpen(tmp_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) return false;
    bool ok = sce_write_all(fd, MF_CACHE_MAGIC, 8);
    for (int t = 0; ok && t < 48; t++) {
        int32_t cnt = g_app.by_apptype[t].count;
        ok = sce_write_all(fd, &cnt, sizeof(int32_t));
        if (ok && cnt > 0) {
            ok = sce_write_all(fd, g_app.by_apptype[t].items, sizeof(GameEntry) * (size_t)cnt);
        }
    }
    sceIoClose(fd);
    if (!ok) {
        sceIoRemove(tmp_path);
        return false;
    }
    sceIoRemove(MF_NATIVE_CACHE_PATH);
    if (sceIoRename(tmp_path, MF_NATIVE_CACHE_PATH) < 0) {
        sceIoRemove(tmp_path);
        return false;
    }
    return true;
}
void cache_rebuild_recently_played(void) {
    gamelist_clear(&g_app.recently_played);
    for (int i = 0; i < g_app.recents_all.count; i++) {
        const GameEntry *e = &g_app.recents_all.items[i];
        if (!g_app.cfg.showHidden && e->is_hidden) continue;
        gamelist_add(&g_app.recently_played, e);
    }
}
void cache_load_recently_played(void) {
    gamelist_clear(&g_app.recents_all);
    gamelist_clear(&g_app.recently_played);
    if (sys_does_file_exist(MF_DATA_DIR "/recently_played.lua")) {
        parse_lua_entry_list(MF_DATA_DIR "/recently_played.lua", &g_app.recents_all, 1);
        for (int i = 0; i < g_app.recents_all.count; i++) {
            GameEntry *e = &g_app.recents_all.items[i];
            int ov = config_get_override_apptype(e->name);
            if (ov >= 0 && ov < 48) e->app_type = ov;
            bool matched = false;
            if (e->app_type >= 0 && e->app_type < 48) {
                const GameList *src = &g_app.by_apptype[e->app_type];
                for (int j = 0; j < src->count; j++) {
                    const GameEntry *m = &src->items[j];
                    if ((e->game_path[0] && strcmp(m->game_path, e->game_path) == 0) ||
                        strcmp(m->name, e->name) == 0) {
                        *e = *m;
                        matched = true;
                        break;
                    }
                }
            }
            if (!e->icon_path[0] || strstr(e->icon_path, "noimg.png") ||
                !sys_does_file_exist(e->icon_path) ||
                (!matched && !e->cover_path_local[0])) {
                scanner_resolve_artwork_paths(e);
            }
            apply_user_metadata_to_entry(e);
        }
        for (int i = 0; i < g_app.recents_all.count; i++) {
            const GameEntry *a = &g_app.recents_all.items[i];
            for (int j = i + 1; j < g_app.recents_all.count; ) {
                const GameEntry *b = &g_app.recents_all.items[j];
                bool dup = (strcmp(a->name, b->name) == 0) ||
                           (a->game_path[0] && b->game_path[0] && strcmp(a->game_path, b->game_path) == 0);
                if (dup) gamelist_remove_at(&g_app.recents_all, j);
                else j++;
            }
        }
    }
    while (g_app.recents_all.count > 15) gamelist_remove_at(&g_app.recents_all, g_app.recents_all.count - 1);
    cache_rebuild_recently_played();
}
void cache_save_recently_played(void) {
    save_lua_entry_list(MF_DATA_DIR "/recently_played.lua", &g_app.recents_all);
}
void cache_push_recently_played(const GameEntry *g) {
    if (!g) return;
    for (int i = 0; i < g_app.recents_all.count; ) {
        const GameEntry *e = &g_app.recents_all.items[i];
        bool dup = (strcmp(e->name, g->name) == 0) ||
                   (g->game_path[0] && e->game_path[0] && strcmp(e->game_path, g->game_path) == 0);
        if (dup) gamelist_remove_at(&g_app.recents_all, i);
        else i++;
    }
    GameList tmp;
    gamelist_init(&tmp);
    gamelist_add(&tmp, g);
    for (int i = 0; i < g_app.recents_all.count && i < 14; i++) {
        gamelist_add(&tmp, &g_app.recents_all.items[i]);
    }
    gamelist_free(&g_app.recents_all);
    g_app.recents_all = tmp;
    cache_save_recently_played();
    cache_rebuild_recently_played();
}
void cache_remove_from_recently_played(const GameEntry *g) {
    if (!g) return;
    for (int i = 0; i < g_app.recents_all.count; i++) {
        if (g_app.recents_all.items[i].app_type == g->app_type &&
            strcmp(g_app.recents_all.items[i].name, g->name) == 0) {
            gamelist_remove_at(&g_app.recents_all, i);
            cache_save_recently_played();
            cache_rebuild_recently_played();
            break;
        }
    }
}
void cache_load_renamed_games(void) {
    orig_load();
    s_rename_n = 0;
    GameList tmp;
    gamelist_init(&tmp);
    if (sys_does_file_exist(MF_DATA_DIR "/renamed_games.lua")) {
        parse_lua_entry_list(MF_DATA_DIR "/renamed_games.lua", &tmp, 1);
        for (int i = 0; i < tmp.count; i++) {
            if (s_rename_n >= s_rename_cap) {
                s_rename_cap = s_rename_cap == 0 ? 32 : s_rename_cap * 2;
                s_renames = realloc(s_renames, (size_t)s_rename_cap * sizeof(RenameRec));
            }
            snprintf(s_renames[s_rename_n].name, 256, "%s", tmp.items[i].name);
            s_renames[s_rename_n].app_type = tmp.items[i].app_type;
            snprintf(s_renames[s_rename_n].new_title, 256, "%s", tmp.items[i].apptitle);
            s_rename_n++;
        }
    }
    gamelist_free(&tmp);
}
static int cmp_by_title(const void *a, const void *b);
static void sort_renamed_apptypes(void) {
    if (s_rename_n <= 0) return;
    bool dirty[48] = { false };
    for (int i = 0; i < s_rename_n; i++) {
        int t = s_renames[i].app_type;
        if (t >= 0 && t < 48) dirty[t] = true;
    }
    for (int t = 0; t < 48; t++) {
        if (dirty[t] && g_app.by_apptype[t].count > 1) {
            qsort(g_app.by_apptype[t].items, (size_t)g_app.by_apptype[t].count, sizeof(GameEntry), cmp_by_title);
        }
    }
}
static void rename_and_sort_list(GameList *gl, int app_type, const char *name, const char *new_title, bool keep_sorted) {
    if (!gl || !name || !name[0] || !new_title || !new_title[0]) return;
    int hit = -1;
    for (int i = 0; i < gl->count; i++) {
        if (gl->items[i].app_type == app_type && strcmp(gl->items[i].name, name) == 0) {
            snprintf(gl->items[i].apptitle, sizeof(gl->items[i].apptitle), "%s", new_title);
            hit = i;
        }
    }
    if (!keep_sorted || hit < 0 || gl->count < 2) return;
    GameEntry item = gl->items[hit];
    int dst = hit;
    while (dst > 0 && cmp_by_title(&item, &gl->items[dst - 1]) < 0) dst--;
    while (dst + 1 < gl->count && cmp_by_title(&item, &gl->items[dst + 1]) > 0) dst++;
    if (dst < hit) {
        memmove(&gl->items[dst + 1], &gl->items[dst], (size_t)(hit - dst) * sizeof(GameEntry));
        gl->items[dst] = item;
    } else if (dst > hit) {
        memmove(&gl->items[hit], &gl->items[hit + 1], (size_t)(dst - hit) * sizeof(GameEntry));
        gl->items[dst] = item;
    }
}
void cache_set_renamed_game_deferred(const GameEntry *g, const char *new_title) {
    if (!g || !new_title || !new_title[0]) return;
    orig_remember(g);
    bool found = false;
    for (int i = 0; i < s_rename_n; i++) {
        if (s_renames[i].app_type == g->app_type && strcmp(s_renames[i].name, g->name) == 0) {
            snprintf(s_renames[i].new_title, 256, "%s", new_title);
            found = true;
            break;
        }
    }
    if (!found) {
        if (s_rename_n >= s_rename_cap) {
            int ncap = s_rename_cap == 0 ? 32 : s_rename_cap * 2;
            RenameRec *nr = realloc(s_renames, (size_t)ncap * sizeof(RenameRec));
            if (!nr) return;
            s_renames = nr;
            s_rename_cap = ncap;
        }
        snprintf(s_renames[s_rename_n].name, 256, "%s", g->name);
        s_renames[s_rename_n].app_type = g->app_type;
        snprintf(s_renames[s_rename_n].new_title, 256, "%s", new_title);
        s_rename_n++;
    }
    if (g->app_type >= 0 && g->app_type < 48) {
        for (int i = 0; i < g_app.by_apptype[g->app_type].count; i++) {
            if (strcmp(g_app.by_apptype[g->app_type].items[i].name, g->name) == 0) {
                snprintf(g_app.by_apptype[g->app_type].items[i].apptitle, 256, "%s", new_title);
            }
        }
    }
    for (int i = 0; i < g_app.recents_all.count; i++) {
        if (g_app.recents_all.items[i].app_type == g->app_type &&
            strcmp(g_app.recents_all.items[i].name, g->name) == 0) {
            snprintf(g_app.recents_all.items[i].apptitle, 256, "%s", new_title);
        }
    }
    for (int c = 0; c < g_app.collection_count; c++) {
        GameList *gl = &g_app.collections[c].games;
        for (int i = 0; i < gl->count; i++) {
            if (gl->items[i].app_type == g->app_type && strcmp(gl->items[i].name, g->name) == 0) {
                snprintf(gl->items[i].apptitle, 256, "%s", new_title);
            }
        }
    }
    for (int i = 0; i < g_app.search_results.count; i++) {
        if (g_app.search_results.items[i].app_type == g->app_type &&
            strcmp(g_app.search_results.items[i].name, g->name) == 0) {
            snprintf(g_app.search_results.items[i].apptitle, 256, "%s", new_title);
        }
    }
}
void cache_flush_renamed_games(void) {
    GameList out; gamelist_init(&out);
    for (int i = 0; i < s_rename_n; i++) {
        GameEntry e; memset(&e, 0, sizeof(e));
        snprintf(e.name, 256, "%s", s_renames[i].name);
        snprintf(e.apptitle, 256, "%s", s_renames[i].new_title);
        e.app_type = s_renames[i].app_type;
        gamelist_add(&out, &e);
    }
    save_lua_entry_list(MF_DATA_DIR "/renamed_games.lua", &out);
    gamelist_free(&out);
    sort_renamed_apptypes();
}
void cache_set_renamed_game(const GameEntry *g, const char *new_title) {
    if (!g || !new_title || !new_title[0]) return;
    int at = g->app_type;
    char key[256];
    snprintf(key, sizeof(key), "%s", g->name);
    cache_set_renamed_game_deferred(g, new_title);
    cache_flush_renamed_games();
    if (at >= 0 && at < 48) rename_and_sort_list(&g_app.by_apptype[at], at, key, new_title, true);
    rename_and_sort_list(&g_app.all_games, at, key, new_title, true);
    rename_and_sort_list(&g_app.favorites, at, key, new_title, true);
    rename_and_sort_list(&g_app.recents_all, at, key, new_title, false);
    for (int c = 0; c < g_app.collection_count; c++) {
        rename_and_sort_list(&g_app.collections[c].games, at, key, new_title, false);
    }
    rename_and_sort_list(&g_app.search_results, at, key, new_title, false);
    cache_rebuild_active_list();
    for (int i = 0; i < g_app.active_view_list.count; i++) {
        if (g_app.active_view_list.items[i].app_type == at &&
            strcmp(g_app.active_view_list.items[i].name, key) == 0) {
            g_app.selected_index = i;
            break;
        }
    }
}
void cache_load_hidden_games(void) {
    s_hidden_n = 0;
    GameList tmp; gamelist_init(&tmp);
    if (sys_does_file_exist(MF_DATA_DIR "/hidden_games.lua")) {
        parse_lua_entry_list(MF_DATA_DIR "/hidden_games.lua", &tmp, 1);
        for (int i = 0; i < tmp.count; i++) {
            if (s_hidden_n >= s_hidden_cap) {
                s_hidden_cap = s_hidden_cap == 0 ? 32 : s_hidden_cap * 2;
                s_hiddens = realloc(s_hiddens, (size_t)s_hidden_cap * sizeof(HiddenRec));
            }
            snprintf(s_hiddens[s_hidden_n].name, 256, "%s", tmp.items[i].name);
            s_hiddens[s_hidden_n].app_type = tmp.items[i].app_type;
            snprintf(s_hiddens[s_hidden_n].game_path, 512, "%s", tmp.items[i].game_path);
            s_hidden_n++;
        }
    }
    gamelist_free(&tmp);
}
void cache_set_hidden_game(GameEntry *g, bool hidden) {
    if (!g) return;
    g->is_hidden = hidden;
    if (hidden) {
        bool exists = false;
        for (int i = 0; i < s_hidden_n; i++) {
            if (s_hiddens[i].app_type == g->app_type && strcmp(s_hiddens[i].name, g->name) == 0) { exists = true; break; }
        }
        if (!exists) {
            if (s_hidden_n >= s_hidden_cap) {
                s_hidden_cap = s_hidden_cap == 0 ? 32 : s_hidden_cap * 2;
                s_hiddens = realloc(s_hiddens, (size_t)s_hidden_cap * sizeof(HiddenRec));
            }
            snprintf(s_hiddens[s_hidden_n].name, 256, "%s", g->name);
            s_hiddens[s_hidden_n].app_type = g->app_type;
            snprintf(s_hiddens[s_hidden_n].game_path, 512, "%s", g->game_path);
            s_hidden_n++;
        }
    } else {
        for (int i = 0; i < s_hidden_n; i++) {
            if (s_hiddens[i].app_type == g->app_type && strcmp(s_hiddens[i].name, g->name) == 0) {
                memmove(&s_hiddens[i], &s_hiddens[i + 1], (size_t)(s_hidden_n - 1 - i) * sizeof(HiddenRec));
                s_hidden_n--;
                break;
            }
        }
    }
    GameList out; gamelist_init(&out);
    for (int i = 0; i < s_hidden_n; i++) {
        GameEntry e; memset(&e, 0, sizeof(e));
        snprintf(e.name, 256, "%s", s_hiddens[i].name);
        e.app_type = s_hiddens[i].app_type;
        snprintf(e.game_path, 512, "%s", s_hiddens[i].game_path);
        gamelist_add(&out, &e);
    }
    save_lua_entry_list(MF_DATA_DIR "/hidden_games.lua", &out);
    gamelist_free(&out);
    for (int i = 0; i < g_app.by_apptype[g->app_type].count; i++) {
        if (strcmp(g_app.by_apptype[g->app_type].items[i].name, g->name) == 0) {
            g_app.by_apptype[g->app_type].items[i].is_hidden = hidden;
        }
    }
    for (int i = 0; i < g_app.recents_all.count; i++) {
        if (g_app.recents_all.items[i].app_type == g->app_type &&
            strcmp(g_app.recents_all.items[i].name, g->name) == 0) {
            g_app.recents_all.items[i].is_hidden = hidden;
        }
    }
    for (int c = 0; c < g_app.collection_count; c++) {
        GameList *gl = &g_app.collections[c].games;
        for (int i = 0; i < gl->count; i++) {
            if (gl->items[i].app_type == g->app_type && strcmp(gl->items[i].name, g->name) == 0) {
                gl->items[i].is_hidden = hidden;
            }
        }
    }
    for (int i = 0; i < g_app.search_results.count; i++) {
        if (g_app.search_results.items[i].app_type == g->app_type &&
            strcmp(g_app.search_results.items[i].name, g->name) == 0) {
            g_app.search_results.items[i].is_hidden = hidden;
        }
    }
    cache_rebuild_all_and_favorites();
    cache_rebuild_recently_played();
    g_tab_vis_rev++;
    cache_rebuild_active_list();
}
static int cmp_custom_order(const void *a, const void *b) {
    const GameEntry *ga = (const GameEntry *)a;
    const GameEntry *gb = (const GameEntry *)b;
    return ga->custom_sort_order - gb->custom_sort_order;
}
void cache_load_collections(void) {
    for (int i = 0; i < g_app.collection_count; i++) gamelist_free(&g_app.collections[i].games);
    g_app.collection_count = 0;
    if (!sys_does_file_exist(MF_DATA_DIR "/collections.lua")) return;
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(MF_DATA_DIR "/collections.lua", &sz);
    if (!txt) return;
    Collection cur;
    memset(&cur, 0, sizeof(cur));
    bool in_item = false;
    int depth = 0;
    char *p = txt;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        for (char *c = p; *c; c++) {
            if (*c == '{') {
                depth++;
                if (depth == 2) { memset(&cur, 0, sizeof(cur)); in_item = true; }
            } else if (*c == '}') {
                if (depth == 2 && in_item) {
                    if (cur.filename[0]) {
                        if (g_app.collection_count >= g_app.collection_cap) {
                            g_app.collection_cap = g_app.collection_cap == 0 ? 8 : g_app.collection_cap * 2;
                            g_app.collections = realloc(g_app.collections, (size_t)g_app.collection_cap * sizeof(Collection));
                        }
                        gamelist_init(&cur.games);
                        char cpath[512];
                        snprintf(cpath, sizeof(cpath), "%s/%s", MF_COLLECTIONS_DIR, cur.filename);
                        parse_lua_entry_list(cpath, &cur.games, 1);
                        if (cur.games.count > 1 && cur.games.items[0].custom_sort_order > 0) {
                            qsort(cur.games.items, (size_t)cur.games.count, sizeof(GameEntry), cmp_custom_order);
                        }
                        for (int k = 0; k < cur.games.count; k++) {
                            GameEntry *e = &cur.games.items[k];
                            const GameEntry *src = NULL;
                            if (e->app_type >= 0 && e->app_type < 48) {
                                GameList *gl = &g_app.by_apptype[e->app_type];
                                for (int j = 0; j < gl->count; j++) {
                                    if (e->name[0] && strcmp(gl->items[j].name, e->name) == 0) {
                                        src = &gl->items[j];
                                        break;
                                    }
                                }
                            }
                            if (!src) {
                                for (int t = 0; t < 48 && !src; t++) {
                                    GameList *gl = &g_app.by_apptype[t];
                                    for (int j = 0; j < gl->count; j++) {
                                        if ((e->name[0] && strcmp(gl->items[j].name, e->name) == 0) ||
                                            (e->game_path[0] && gl->items[j].game_path[0] && strcmp(gl->items[j].game_path, e->game_path) == 0)) {
                                            src = &gl->items[j];
                                            break;
                                        }
                                    }
                                }
                            }
                            if (src) {
                                e->app_type = src->app_type;
                                e->app_type_default = src->app_type_default;
                                if (src->game_path[0]) snprintf(e->game_path, sizeof(e->game_path), "%s", src->game_path);
                                snprintf(e->icon_path, sizeof(e->icon_path), "%s", src->icon_path);
                                snprintf(e->icon2_path, sizeof(e->icon2_path), "%s", src->icon2_path);
                                snprintf(e->cover_path_local, sizeof(e->cover_path_local), "%s", src->cover_path_local);
                                snprintf(e->snap_path_local, sizeof(e->snap_path_local), "%s", src->snap_path_local);
                                e->has_cover = src->has_cover;
                            }
                            if (!e->icon_path[0] || !sys_does_file_exist(e->icon_path) || !e->cover_path_local[0]) {
                                scanner_resolve_artwork_paths(e);
                            }
                            apply_user_metadata_to_entry(e);
                        }
                        g_app.collections[g_app.collection_count++] = cur;
                    }
                    in_item = false;
                }
                if (depth > 0) depth--;
            }
        }
        if (in_item) {
            char *ks = strstr(p, "[\"");
            if (ks) {
                ks += 2;
                char *ke = strstr(ks, "\"]");
                if (ke) {
                    *ke = '\0';
                    char *vs = strchr(ke + 2, '"');
                    if (vs) {
                        vs++;
                        char *ve = strrchr(vs, '"');
                        if (ve) {
                            *ve = '\0';
                            if (strcmp(ks, "filename") == 0) snprintf(cur.filename, 128, "%s", vs);
                            else if (strcmp(ks, "display_name") == 0) snprintf(cur.display_name, 128, "%s", vs);
                            else if (strcmp(ks, "table_name") == 0) snprintf(cur.table_name, 128, "%s", vs);
                        }
                    }
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(txt);
}
void cache_save_collections_manifest(void) {
    FILE *fp = fopen(MF_DATA_DIR "/collections.lua", "w");
    if (!fp) return;
    fprintf(fp, "return\n{\n");
    for (int i = 0; i < g_app.collection_count; i++) {
        fprintf(fp, "\t{\n");
        fprintf(fp, "\t\t[\"filename\"] = "); write_lua_escaped(fp, g_app.collections[i].filename); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"display_name\"] = "); write_lua_escaped(fp, g_app.collections[i].display_name); fprintf(fp, ",\n");
        fprintf(fp, "\t\t[\"table_name\"] = "); write_lua_escaped(fp, g_app.collections[i].table_name); fprintf(fp, ",\n");
        fprintf(fp, "\t},\n");
    }
    fprintf(fp, "}\n");
    fclose(fp);
}
void cache_save_collection(int col_idx) {
    if (col_idx < 0 || col_idx >= g_app.collection_count) return;
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", MF_COLLECTIONS_DIR, g_app.collections[col_idx].filename);
    save_lua_entry_list(p, &g_app.collections[col_idx].games);
}
int cache_create_collection(const char *display_name) {
    if (!display_name || !display_name[0]) return -1;
    if (g_app.collection_count >= g_app.collection_cap) {
        g_app.collection_cap = g_app.collection_cap == 0 ? 8 : g_app.collection_cap * 2;
        g_app.collections = realloc(g_app.collections, (size_t)g_app.collection_cap * sizeof(Collection));
    }
    int idx = g_app.collection_count++;
    Collection *c = &g_app.collections[idx];
    memset(c, 0, sizeof(*c));
    snprintf(c->display_name, sizeof(c->display_name), "%s", display_name);
    static unsigned s_col_seq = 0;
    unsigned long long ts = (unsigned long long)sys_get_time_ms();
    char fn[128];
    for (;;) {
        snprintf(fn, sizeof(fn), "col_%llu_%u.lua", ts, ++s_col_seq);
        bool taken = false;
        for (int i = 0; i < idx; i++) {
            if (strcmp(g_app.collections[i].filename, fn) == 0) { taken = true; break; }
        }
        if (!taken) break;
    }
    snprintf(c->filename, sizeof(c->filename), "%s", fn);
    int tnum = idx + 1;
    char tn[64];
    for (;;) {
        snprintf(tn, sizeof(tn), "Collection_%d", tnum++);
        bool taken = false;
        for (int i = 0; i < idx; i++) {
            if (strcmp(g_app.collections[i].table_name, tn) == 0) { taken = true; break; }
        }
        if (!taken) break;
    }
    snprintf(c->table_name, sizeof(c->table_name), "%s", tn);
    gamelist_init(&c->games);
    cache_save_collection(idx);
    cache_save_collections_manifest();
    return idx;
}
void cache_rename_collection(int col_idx, const char *new_name) {
    if (col_idx < 0 || col_idx >= g_app.collection_count || !new_name || !new_name[0]) return;
    snprintf(g_app.collections[col_idx].display_name, 128, "%s", new_name);
    cache_save_collections_manifest();
}
void cache_delete_collection(int col_idx) {
    if (col_idx < 0 || col_idx >= g_app.collection_count) return;
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", MF_COLLECTIONS_DIR, g_app.collections[col_idx].filename);
    sys_delete_file(p);
    gamelist_free(&g_app.collections[col_idx].games);
    if (col_idx < g_app.collection_count - 1) {
        memmove(&g_app.collections[col_idx], &g_app.collections[col_idx + 1],
                (size_t)(g_app.collection_count - 1 - col_idx) * sizeof(Collection));
    }
    g_app.collection_count--;
    cache_save_collections_manifest();
}
bool cache_is_in_collection(int col_idx, const GameEntry *g) {
    if (col_idx < 0 || col_idx >= g_app.collection_count || !g) return false;
    const GameList *gl = &g_app.collections[col_idx].games;
    for (int i = 0; i < gl->count; i++) {
        if (gl->items[i].app_type == g->app_type && strcmp(gl->items[i].name, g->name) == 0) return true;
    }
    return false;
}
void cache_add_to_collection_deferred(int col_idx, const GameEntry *g) {
    if (col_idx < 0 || col_idx >= g_app.collection_count || !g) return;
    if (cache_is_in_collection(col_idx, g)) return;
    GameEntry copy = *g;
    copy.custom_sort_order = g_app.collections[col_idx].games.count + 1;
    gamelist_add(&g_app.collections[col_idx].games, &copy);
}
void cache_add_to_collection(int col_idx, const GameEntry *g) {
    if (col_idx < 0 || col_idx >= g_app.collection_count || !g) return;
    if (cache_is_in_collection(col_idx, g)) return;
    cache_add_to_collection_deferred(col_idx, g);
    cache_save_collection(col_idx);
}
void cache_remove_from_collection(int col_idx, const GameEntry *g) {
    if (col_idx < 0 || col_idx >= g_app.collection_count || !g) return;
    GameList *gl = &g_app.collections[col_idx].games;
    for (int i = 0; i < gl->count; i++) {
        if (gl->items[i].app_type == g->app_type && strcmp(gl->items[i].name, g->name) == 0) {
            gamelist_remove_at(gl, i);
            cache_save_collection(col_idx);
            break;
        }
    }
}
static int cmp_by_title(const void *a, const void *b) {
    const GameEntry *ga = (const GameEntry *)a;
    const GameEntry *gb = (const GameEntry *)b;
    return strcasecmp(ga->apptitle, gb->apptitle);
}
void cache_apply_category_override(const GameEntry *g, int target_apptype) {
    if (!g || !g->name[0]) return;
    config_set_override_apptype(g->name, target_apptype);
    char name_copy[256];
    char path_copy[512];
    snprintf(name_copy, sizeof(name_copy), "%s", g->name);
    snprintf(path_copy, sizeof(path_copy), "%s", g->game_path);
    int old_t = -1, found_idx = -1;
    for (int t = 0; t < 48 && found_idx < 0; t++) {
        GameList *gl = &g_app.by_apptype[t];
        for (int i = 0; i < gl->count; i++) {
            if (strcmp(gl->items[i].name, name_copy) == 0 &&
                (!path_copy[0] || strcmp(gl->items[i].game_path, path_copy) == 0)) {
                old_t = t;
                found_idx = i;
                break;
            }
        }
    }
    if (old_t >= 0 && found_idx >= 0) {
        GameEntry moved = g_app.by_apptype[old_t].items[found_idx];
        int def_t = moved.app_type_default;
        if (def_t < 0 || def_t >= 48) def_t = old_t;
        int new_t = (target_apptype >= 0 && target_apptype < 48) ? target_apptype : def_t;
        if (new_t != old_t) {
            gamelist_remove_at(&g_app.by_apptype[old_t], found_idx);
            moved.app_type = new_t;
            gamelist_add(&g_app.by_apptype[new_t], &moved);
            if (g_app.by_apptype[new_t].count > 1) {
                qsort(g_app.by_apptype[new_t].items, (size_t)g_app.by_apptype[new_t].count,
                      sizeof(GameEntry), cmp_by_title);
            }
            bool rec_upd = false;
            for (int i = 0; i < g_app.recents_all.count; i++) {
                if (strcmp(g_app.recents_all.items[i].name, name_copy) == 0 &&
                    (!path_copy[0] || strcmp(g_app.recents_all.items[i].game_path, path_copy) == 0)) {
                    g_app.recents_all.items[i].app_type = new_t;
                    rec_upd = true;
                }
            }
            if (rec_upd) {
                cache_save_recently_played();
                cache_rebuild_recently_played();
            }
            bool orig_upd = false;
            for (int i = 0; i < s_orig_n; i++) {
                if (s_orig[i].app_type == old_t && strcmp(s_orig[i].name, name_copy) == 0) {
                    s_orig[i].app_type = new_t;
                    orig_upd = true;
                }
            }
            if (orig_upd) {
                FILE *fp = fopen(ORIG_FILE, "w");
                if (fp) {
                    for (int i = 0; i < s_orig_n; i++) {
                        fprintf(fp, "%d\t%s\t%s\n", s_orig[i].app_type, s_orig[i].name, s_orig[i].title);
                    }
                    fclose(fp);
                }
            }
            bool ren_upd = false;
            for (int i = 0; i < s_rename_n; i++) {
                if (s_renames[i].app_type == old_t && strcmp(s_renames[i].name, name_copy) == 0) {
                    s_renames[i].app_type = new_t;
                    ren_upd = true;
                }
            }
            if (ren_upd) cache_flush_renamed_games();
        }
        cache_save_all();
    }
    cache_rebuild_all_and_favorites();
    cache_rebuild_active_list();
    for (int i = 0; i < g_app.active_view_list.count; i++) {
        if (strcmp(g_app.active_view_list.items[i].name, name_copy) == 0 &&
            (!path_copy[0] || strcmp(g_app.active_view_list.items[i].game_path, path_copy) == 0)) {
            g_app.selected_index = i;
            break;
        }
    }
}
void cache_remove_game_everywhere(const GameEntry *g) {
    if (!g || (!g->name[0] && !g->game_path[0])) return;
    char name_cp[256], path_cp[512];
    snprintf(name_cp, sizeof(name_cp), "%s", g->name);
    snprintf(path_cp, sizeof(path_cp), "%s", g->game_path);
    for (int t = 0; t < 48; t++) {
        GameList *gl = &g_app.by_apptype[t];
        for (int i = gl->count - 1; i >= 0; i--) {
            bool match = (path_cp[0] && strcmp(gl->items[i].game_path, path_cp) == 0) ||
                         (!path_cp[0] && name_cp[0] && strcmp(gl->items[i].name, name_cp) == 0);
            if (match) gamelist_remove_at(gl, i);
        }
    }
    bool rec_dirty = false;
    for (int i = g_app.recents_all.count - 1; i >= 0; i--) {
        bool match = (path_cp[0] && strcmp(g_app.recents_all.items[i].game_path, path_cp) == 0) ||
                     (name_cp[0] && strcmp(g_app.recents_all.items[i].name, name_cp) == 0);
        if (match) {
            gamelist_remove_at(&g_app.recents_all, i);
            rec_dirty = true;
        }
    }
    if (rec_dirty) {
        cache_save_recently_played();
        cache_rebuild_recently_played();
    }
    for (int c = 0; c < g_app.collection_count; c++) {
        GameList *gl = &g_app.collections[c].games;
        bool col_dirty = false;
        for (int i = gl->count - 1; i >= 0; i--) {
            bool match = (path_cp[0] && strcmp(gl->items[i].game_path, path_cp) == 0) ||
                         (name_cp[0] && strcmp(gl->items[i].name, name_cp) == 0);
            if (match) {
                gamelist_remove_at(gl, i);
                col_dirty = true;
            }
        }
        if (col_dirty) cache_save_collection(c);
    }
    if (name_cp[0]) {
        config_set_favorite(name_cp, false);
        config_set_override_apptype(name_cp, -1);
    }
    config_sync_new_games_after_scan(NULL, 0);
    cache_save_all();
    cache_rebuild_all_and_favorites();
    cache_rebuild_active_list();
}
static void set_fav_in_list(GameList *list, const char *key, bool nv) {
    if (!list || !key || !key[0]) return;
    for (int i = 0; i < list->count; i++) {
        if (strcmp(list->items[i].name, key) == 0) {
            list->items[i].is_favourite = nv;
        }
    }
}
void cache_toggle_favorite(GameEntry *g) {
    if (!g || !g->name[0]) return;
    char key[256];
    snprintf(key, sizeof(key), "%s", g->name);
    bool nv = !g->is_favourite;
    GameEntry snap = *g;
    snap.is_favourite = nv;

    config_set_favorite(key, nv);
    g->is_favourite = nv;

    for (int t = 0; t < 48; t++) {
        set_fav_in_list(&g_app.by_apptype[t], key, nv);
    }
    set_fav_in_list(&g_app.all_games, key, nv);
    set_fav_in_list(&g_app.recents_all, key, nv);
    set_fav_in_list(&g_app.recently_played, key, nv);
    for (int c = 0; c < g_app.collection_count; c++) {
        set_fav_in_list(&g_app.collections[c].games, key, nv);
    }
    set_fav_in_list(&g_app.search_results, key, nv);
    set_fav_in_list(&g_app.active_view_list, key, nv);

    if (nv) {
        bool exists = false;
        for (int i = 0; i < g_app.favorites.count; i++) {
            if (strcmp(g_app.favorites.items[i].name, key) == 0) {
                g_app.favorites.items[i].is_favourite = true;
                exists = true;
                break;
            }
        }
        if (!exists) {
            gamelist_add(&g_app.favorites, &snap);
            if (g_app.favorites.count > 1) {
                qsort(g_app.favorites.items, (size_t)g_app.favorites.count, sizeof(GameEntry), cmp_by_title);
            }
        }
    } else {
        for (int i = 0; i < g_app.favorites.count; ) {
            if (strcmp(g_app.favorites.items[i].name, key) == 0) {
                gamelist_remove_at(&g_app.favorites, i);
            } else {
                i++;
            }
        }
    }

    if (g_app.current_category == 48 || g_app.cfg.filterGames == 1) {
        cache_rebuild_active_list();
    }
}
void cache_rebuild_all_and_favorites(void) {
    gamelist_clear(&g_app.all_games);
    gamelist_clear(&g_app.favorites);
    for (int t = 0; t < 48; t++) {
        int showcat = apptype_to_showcat(t);
        bool sys_vis = config_is_category_visible(showcat);
        for (int i = 0; i < g_app.by_apptype[t].count; i++) {
            GameEntry *g = &g_app.by_apptype[t].items[i];
            g->is_favourite = config_is_favorite(g->name);
            if (g->is_favourite) {
                gamelist_add(&g_app.favorites, g);
            }
            if (sys_vis) {
                gamelist_add(&g_app.all_games, g);
            }
        }
    }
    if (g_app.all_games.count > 1) {
        qsort(g_app.all_games.items, (size_t)g_app.all_games.count, sizeof(GameEntry), cmp_by_title);
    }
    if (g_app.favorites.count > 1) {
        qsort(g_app.favorites.items, (size_t)g_app.favorites.count, sizeof(GameEntry), cmp_by_title);
    }
    g_tab_vis_rev++;
}
GameList *cache_get_raw_category_list(int showcat) {
    if (showcat == 0) return &g_app.all_games;
    if (showcat == 48) return &g_app.favorites;
    if (showcat == 49) return &g_app.recently_played;
    if (showcat == 50) return &g_app.search_results;
    if (showcat >= 51) {
        int cidx = showcat - 51;
        if (cidx >= 0 && cidx < g_app.collection_count) return &g_app.collections[cidx].games;
        return &g_app.all_games;
    }
    const CategoryDef *d = cat_def_by_showcat(showcat);
    if (d && d->app_type >= 0 && d->app_type < 48) {
        return &g_app.by_apptype[d->app_type];
    }
    return &g_app.all_games;
}
static bool str_contains_ci(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay || !hay[0]) return false;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        if (strncasecmp(p, needle, nl) == 0) return true;
    }
    return false;
}
void cache_rebuild_active_list(void) {
    cache_rebuild_recently_played();
    gamelist_clear(&g_app.active_view_list);
    if (g_app.current_category == MF_CAT_HIDDEN) {
        for (int i = 0; i < g_app.all_games.count; i++) {
            const GameEntry *g = &g_app.all_games.items[i];
            if (g->is_hidden) gamelist_add(&g_app.active_view_list, g);
        }
        if (g_app.selected_index >= g_app.active_view_list.count) {
            g_app.selected_index = g_app.active_view_list.count > 0 ? g_app.active_view_list.count - 1 : 0;
        }
        if (g_app.selected_index < 0) g_app.selected_index = 0;
        return;
    }
    GameList *src = cache_get_raw_category_list(g_app.current_category);
    if (!src) return;
    for (int i = 0; i < src->count; i++) {
        const GameEntry *g = &src->items[i];
        if (g->is_hidden) continue;
        if (g_app.current_category != 49 && !g_app.cfg.showMissingCovers && !g->has_cover) continue;
        if (g_app.cfg.filterGames == 1 && !g->is_favourite) continue;
        else if (g_app.cfg.filterGames == 3 && g->has_cover) continue;
        else if (g_app.cfg.filterGames == 4 && g->compat_status == 0) continue;
        if (g_app.current_category == 50 && g_app.search_query[0]) {
            if (!str_contains_ci(g->apptitle, g_app.search_query) &&
                !str_contains_ci(g->name, g_app.search_query)) {
                continue;
            }
        }
        gamelist_add(&g_app.active_view_list, g);
    }
    if (g_app.selected_index >= g_app.active_view_list.count) {
        g_app.selected_index = g_app.active_view_list.count > 0 ? g_app.active_view_list.count - 1 : 0;
    }
    if (g_app.selected_index < 0) g_app.selected_index = 0;
}
void cache_migrate_game_key(int app_type, const char *old_name, const char *new_name) {
    if (!old_name || !new_name || !old_name[0] || !new_name[0]) return;
    if (strcasecmp(old_name, new_name) == 0) return;

    if (config_is_favorite(old_name) && !config_is_favorite(new_name)) {
        config_set_favorite(new_name, true);
    }

    int ov = config_get_override_apptype(old_name);
    if (ov >= 0 && config_get_override_apptype(new_name) < 0) {
        config_set_override_apptype(new_name, ov);
    }

    int saved_style = g_app.cfg.ps5ViewStyle;
    bool any_art = false;
    for (int st = 0; st < MF_VIEW_COUNT; st++) {
        g_app.cfg.ps5ViewStyle = st;
        for (int k = 0; k < 6; k++) {
            int s = config_get_art_source(old_name, k);
            if (s != 0 && config_get_art_source(new_name, k) == 0) {
                if (!any_art) { config_art_sources_batch(true); any_art = true; }
                config_set_art_source(new_name, k, s);
            }
        }
    }
    if (any_art) config_art_sources_batch(false);

    GameEntry g_old, g_new;
    memset(&g_old, 0, sizeof(g_old));
    memset(&g_new, 0, sizeof(g_new));
    g_old.app_type = app_type;
    g_new.app_type = app_type;
    snprintf(g_old.name, sizeof(g_old.name), "%s", old_name);
    snprintf(g_new.name, sizeof(g_new.name), "%s", new_name);

    int col = config_cart_color_get(&g_old);
    if (col > 0 && config_cart_color_get(&g_new) == 0) {
        config_cart_color_set(&g_new, col);
    }
    for (int st = 0; st < MF_VIEW_COUNT; st++) {
        g_app.cfg.ps5ViewStyle = st;
        for (int ck = 0; ck < ART_CROP_COUNT; ck++) {
            CartLabelCrop crop, existing;
            if (config_art_crop_get(&g_old, ck, &crop) && !config_art_crop_get(&g_new, ck, &existing)) {
                config_art_crop_set(&g_new, ck, &crop);
            }
        }
    }
    g_app.cfg.ps5ViewStyle = saved_style;

    bool ren_exists = false;
    for (int i = 0; i < s_rename_n; i++) {
        if (s_renames[i].app_type == app_type && strcasecmp(s_renames[i].name, new_name) == 0) {
            ren_exists = true;
            break;
        }
    }
    bool ren_changed = false;
    if (!ren_exists) {
        for (int i = 0; i < s_rename_n; i++) {
            if (s_renames[i].app_type == app_type && strcasecmp(s_renames[i].name, old_name) == 0) {
                snprintf(s_renames[i].name, 256, "%s", new_name);
                ren_changed = true;
            }
        }
    }
    if (ren_changed) {
        GameList out;
        gamelist_init(&out);
        for (int i = 0; i < s_rename_n; i++) {
            GameEntry e;
            memset(&e, 0, sizeof(e));
            snprintf(e.name, 256, "%s", s_renames[i].name);
            snprintf(e.apptitle, 256, "%s", s_renames[i].new_title);
            e.app_type = s_renames[i].app_type;
            gamelist_add(&out, &e);
        }
        save_lua_entry_list(MF_DATA_DIR "/renamed_games.lua", &out);
        gamelist_free(&out);
    }

    bool orig_changed = false;
    for (int i = 0; i < s_orig_n; i++) {
        if (s_orig[i].app_type == app_type && strcasecmp(s_orig[i].name, old_name) == 0) {
            snprintf(s_orig[i].name, 256, "%s", new_name);
            orig_changed = true;
        }
    }
    if (orig_changed) {
        FILE *fp = fopen(ORIG_FILE, "w");
        if (fp) {
            for (int i = 0; i < s_orig_n; i++) {
                fprintf(fp, "%d\t%s\t%s\n", s_orig[i].app_type, s_orig[i].name, s_orig[i].title);
            }
            fclose(fp);
        }
    }

    bool hid_exists = false;
    for (int i = 0; i < s_hidden_n; i++) {
        if (s_hiddens[i].app_type == app_type && strcasecmp(s_hiddens[i].name, new_name) == 0) {
            hid_exists = true;
            break;
        }
    }
    bool hid_changed = false;
    if (!hid_exists) {
        for (int i = 0; i < s_hidden_n; i++) {
            if (s_hiddens[i].app_type == app_type && strcasecmp(s_hiddens[i].name, old_name) == 0) {
                snprintf(s_hiddens[i].name, 256, "%s", new_name);
                hid_changed = true;
            }
        }
    }
    if (hid_changed) {
        GameList out;
        gamelist_init(&out);
        for (int i = 0; i < s_hidden_n; i++) {
            GameEntry e;
            memset(&e, 0, sizeof(e));
            snprintf(e.name, 256, "%s", s_hiddens[i].name);
            e.app_type = s_hiddens[i].app_type;
            snprintf(e.game_path, 512, "%s", s_hiddens[i].game_path);
            gamelist_add(&out, &e);
        }
        save_lua_entry_list(MF_DATA_DIR "/hidden_games.lua", &out);
        gamelist_free(&out);
    }

    for (int c = 0; c < g_app.collection_count; c++) {
        GameList *gl = &g_app.collections[c].games;
        bool col_changed = false;
        for (int i = 0; i < gl->count; i++) {
            if (gl->items[i].app_type == app_type && strcasecmp(gl->items[i].name, old_name) == 0) {
                snprintf(gl->items[i].name, sizeof(gl->items[i].name), "%s", new_name);
                col_changed = true;
            }
        }
        if (col_changed) cache_save_collection(c);
    }

    bool rec_changed = false;
    for (int i = 0; i < g_app.recents_all.count; i++) {
        if (g_app.recents_all.items[i].app_type == app_type &&
            strcasecmp(g_app.recents_all.items[i].name, old_name) == 0) {
            snprintf(g_app.recents_all.items[i].name, sizeof(g_app.recents_all.items[i].name), "%s", new_name);
            rec_changed = true;
        }
    }
    if (rec_changed) cache_save_recently_played();
}
