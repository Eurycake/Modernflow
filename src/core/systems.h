#ifndef MODERNFLOW_CORE_SYSTEMS_H
#define MODERNFLOW_CORE_SYSTEMS_H

#include "core/lang_keys.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MF_MAX_SYSTEM_DEFS 47
#define MF_MAX_CAT_DEFS    50

typedef struct {
    int app_type;                 /* 0..47 */
    const char *table_name;       /* e.g. "games_table" */
    const char *user_db_file;     /* e.g. "db_games.lua" */
    const char *rom_dir_key;      /* e.g. "Super_Nintendo" or NULL */
    const char *default_rom_dir;  /* e.g. "ux0:/data/ModernFlow/ROMS/Nintendo - Super Nintendo Entertainment System" */
    const char *cover_folder;     /* subfolder inside COVERS/ and BACKGROUNDS/ and ICONS/ */
    const char *online_cover_url;
    const char *online_snap_url;
    const char *missing_cover;    /* filename inside app0:/DATA/ */
    const char *icon_file;        /* filename inside app0:/DATA/ */
    const char *crc_db_name;      /* filename stem in app0:/data/crc/<name>.mfc or NULL */
    const char *sqlite_db_file;   /* filename in app0:/addons/<name>.db or NULL */
    const char *scan_exts[12];    /* NULL-terminated list, or {NULL} for all non-excluded files */
    int scan_depth;               /* 0 or 1 */
} SystemDef;

typedef struct {
    int showcat;                  /* 0..49 */
    const char *key;
    LangKey label_key;
    int app_type;                 /* -1 if virtual (All, Favorites, Recently Played) */
} CategoryDef;

void systems_init(void);
const SystemDef *sys_def_by_apptype(int app_type);
int sys_def_count(void);
const SystemDef *sys_def_at(int index);

const char *sys_get_rom_dir(const char *rom_dir_key);
void sys_set_rom_dir(const char *rom_dir_key, const char *path);
void sys_load_rom_dirs(void);
void sys_save_rom_dirs(void);
void sys_reset_rom_dirs(void);

const CategoryDef *cat_def_by_showcat(int showcat);
int apptype_to_showcat(int app_type);
const char *cat_get_label(int showcat);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_CORE_SYSTEMS_H */
