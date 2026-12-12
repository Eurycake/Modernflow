#include "platform/vita_db.h"

#include <psp2/sqlite.h>
#include <psp2/sysmodule.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

struct DbHandle {
    sqlite3 *db;
};

static bool s_sqlite_inited = false;

static void *vita_sqlite_malloc(int sz) { return malloc((size_t)sz); }
static void *vita_sqlite_realloc(void *p, int sz) { return realloc(p, (size_t)sz); }
static void  vita_sqlite_free(void *p) { free(p); }

void db_system_init(void) {
    if (s_sqlite_inited) return;
    s_sqlite_inited = true;
    sceSysmoduleLoadModule(SCE_SYSMODULE_SQLITE);
    SceSqliteMallocMethods m = { vita_sqlite_malloc, vita_sqlite_realloc, vita_sqlite_free };
    sceSqliteConfigMallocMethods(&m);
}

DbHandle *db_open_readonly(const char *path) {
    db_system_init();
    sqlite3 *raw = NULL;
    if (sqlite3_open_v2(path, &raw, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK || !raw) {
        if (raw) sqlite3_close(raw);
        return NULL;
    }
    DbHandle *h = (DbHandle *)malloc(sizeof(DbHandle));
    if (!h) {
        sqlite3_close(raw);
        return NULL;
    }
    h->db = raw;
    return h;
}

void db_close(DbHandle *db) {
    if (!db) return;
    if (db->db) sqlite3_close(db->db);
    free(db);
}

bool db_exec_query(DbHandle *db, const char *sql, DbRowCallback cb, void *ctx) {
    if (!db || !db->db || !sql) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->db, sql, -1, &stmt, NULL) != SQLITE_OK || !stmt) {
        return false;
    }

    int cols = sqlite3_column_count(stmt);
    const char **names = cols > 0 ? (const char **)calloc((size_t)cols, sizeof(char *)) : NULL;
    const char **vals  = cols > 0 ? (const char **)calloc((size_t)cols, sizeof(char *)) : NULL;
    for (int i = 0; i < cols; i++) {
        names[i] = sqlite3_column_name(stmt, i);
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        for (int i = 0; i < cols; i++) {
            const unsigned char *t = sqlite3_column_text(stmt, i);
            vals[i] = t ? (const char *)t : "";
        }
        if (cb && !cb(cols, names, vals, ctx)) break;
    }

    free(names);
    free(vals);
    sqlite3_finalize(stmt);
    return true;
}

bool db_query_single_string(DbHandle *db, const char *sql, const char *bind1, char *out, int out_max) {
    if (!db || !db->db || !sql || !out || out_max <= 0) return false;
    out[0] = '\0';
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->db, sql, -1, &stmt, NULL) != SQLITE_OK || !stmt) {
        return false;
    }
    if (bind1) {
        sqlite3_bind_text(stmt, 1, bind1, -1, NULL);
    }
    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char *t = sqlite3_column_text(stmt, 0);
        if (t && t[0]) {
            snprintf(out, (size_t)out_max, "%s", (const char *)t);
            found = true;
        }
    }
    sqlite3_finalize(stmt);
    return found;
}
