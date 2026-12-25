#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <psp2/io/fcntl.h>
#include "ui/art_index.h"
#include "core/config.h"
#include "platform/dxt_cache.h"

#define IDX_SLOTS 131072u /* power of two */
#define IDX_MAX   100000u
#define IDX_FILE  MF_CACHE_DIR "/art_paths.idx"

typedef struct { uint64_t key; char *path; } IdxSlot;
static IdxSlot s_idx[IDX_SLOTS];
static unsigned s_n = 0;
static bool s_loaded = false, s_dirty = false;
static volatile bool s_stale = false;

static IdxSlot *slot_for(uint64_t key) {
    unsigned i = (unsigned)key & (IDX_SLOTS - 1u);
    while (s_idx[i].key && s_idx[i].key != key) i = (i + 1u) & (IDX_SLOTS - 1u);
    return &s_idx[i];
}
static void insert(uint64_t key, const char *path) {
    IdxSlot *s = slot_for(key);
    if (!s->key && s_n >= IDX_MAX) return;
    char *copy = strdup(path);
    if (!copy) return;
    if (!s->key) s_n++; else free(s->path);
    s->key = key;
    s->path = copy;
}
static void prepare(void) {
    if (s_stale) {
        s_stale = false;
        for (unsigned i = 0; i < IDX_SLOTS; i++) { free(s_idx[i].path); s_idx[i].path = NULL; s_idx[i].key = 0; }
        s_n = 0;
        s_dirty = false;
        s_loaded = true;
        sceIoRemove(IDX_FILE);
    }
    if (s_loaded) return;
    s_loaded = true;
    FILE *fp = fopen(IDX_FILE, "r");
    if (!fp) return;
    char line[700];
    while (fgets(line, sizeof(line), fp)) {
        char *tab = strchr(line, '\t'), *nl = strchr(line, '\n');
        if (!tab || !nl) continue; /* damaged or cut-off line */
        *nl = '\0';
        uint64_t key = strtoull(line, NULL, 16);
        if (key) insert(key, tab + 1);
    }
    fclose(fp);
}
static uint32_t game_hash(const GameEntry *g) {
    uint32_t h = 2166136261u;
    for (const char *p = g->game_path; *p; p++) { h ^= (unsigned char)*p; h *= 16777619u; }
    h ^= (uint32_t)g->app_type;
    return h ? h : 1u;
}
static uint64_t make_key(int kind, int shape, int src, const GameEntry *g) {
    char buf[1024];
    snprintf(buf, sizeof(buf), "%d|%d|%d|%d|%s|%s", kind, shape, src, g->app_type, g->name, g->game_path);
    uint64_t h = 1469598103934665603ULL;
    for (const char *p = buf; *p; p++) { h ^= (unsigned char)*p; h *= 1099511628211ULL; }
    uint32_t low = (uint32_t)(h ^ (h >> 32));
    return ((uint64_t)game_hash(g) << 32) | (low ? low : 1u);
}
bool art_index_get(int kind, int shape, int src, const GameEntry *g, char *out, size_t max) {
    prepare();
    IdxSlot *s = slot_for(make_key(kind, shape, src, g));
    if (!s->key || !s->path) return false; /* NULL path: game was refreshed */
    snprintf(out, max, "%s", s->path);
    return true;
}
void art_index_put(int kind, int shape, int src, const GameEntry *g, const char *path) {
    prepare();
    insert(make_key(kind, shape, src, g), path);
    s_dirty = true;
}
void art_index_save(void) {
    prepare();
    if (!s_dirty) return;
    FILE *fp = fopen(IDX_FILE ".tmp", "w");
    if (!fp) return;
    bool ok = true;
    for (unsigned i = 0; i < IDX_SLOTS && ok; i++)
        if (s_idx[i].key && s_idx[i].path) ok = fprintf(fp, "%llx\t%s\n", (unsigned long long)s_idx[i].key, s_idx[i].path) > 0;
    if (fclose(fp) != 0) ok = false;
    if (!ok) return;
    sceIoRemove(IDX_FILE);
    sceIoRename(IDX_FILE ".tmp", IDX_FILE);
    s_dirty = false;
}
void art_index_rescan(void) {
    s_stale = false;
    prepare();
    for (unsigned i = 0; i < IDX_SLOTS; i++)
        if (s_idx[i].key && s_idx[i].path) dxt_cache_drop_if_stale(s_idx[i].path);
    for (int i = 0; i < g_app.all_games.count; i++) {
        dxt_cache_drop_if_stale(g_app.all_games.items[i].icon_path);
        dxt_cache_drop_if_stale(g_app.all_games.items[i].icon2_path);
    }
    s_stale = true;
}
void art_index_forget(const GameEntry *g) {
    if (!g) return;
    prepare();
    uint32_t gh = game_hash(g);
    for (unsigned i = 0; i < IDX_SLOTS; i++) {
        if (s_idx[i].path && (uint32_t)(s_idx[i].key >> 32) == gh) {
            free(s_idx[i].path);
            s_idx[i].path = NULL;
            s_dirty = true;
        }
    }
}
#define IDX_DONE_KEY 1ULL /* present once every game has been listed */
bool art_index_complete(void) {
    prepare();
    return slot_for(IDX_DONE_KEY)->key == IDX_DONE_KEY;
}
void art_index_set_complete(void) {
    prepare();
    insert(IDX_DONE_KEY, "all");
    s_dirty = true;
}
void art_index_mark_stale(void) { s_stale = true; }
