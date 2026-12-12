#ifndef MODERNFLOW_VITA_DB_H
#define MODERNFLOW_VITA_DB_H

#include "platform/sqlite3_vita.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DbHandle DbHandle;

typedef bool (*DbRowCallback)(int col_count, const char **col_names, const char **col_vals, void *ctx);

void db_system_init(void);
DbHandle *db_open_readonly(const char *path);
void db_close(DbHandle *db);

bool db_exec_query(DbHandle *db, const char *sql, DbRowCallback cb, void *ctx);
bool db_query_single_string(DbHandle *db, const char *sql, const char *bind1, char *out, int out_max);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_VITA_DB_H */
