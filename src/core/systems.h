#ifndef MODERNFLOW_CORE_SYSTEMS_H
#define MODERNFLOW_CORE_SYSTEMS_H
#include "core/lang_keys.h"
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MF_MAX_SYSTEM_DEFS 47
#define MF_MAX_CAT_DEFS    50
#define MF_MAX_DIRS_PER_SYS 8
typedef struct {
    int app_type;
    const char *table_name;
    const char *user_db_file;
    const char *rom_dir_key;
    const char *default_rom_dir;
    const char *cover_folder;
    const char *online_cover_url;
    const char *online_snap_url;
    const char *missing_cover;
    const char *icon_file;
    const char *crc_db_name;
    const char *sqlite_db_file;
    const char *scan_exts[12];
    int scan_depth;
} SystemDef;
typedef struct {
    int showcat;
    const char *key;
    LangKey label_key;
    int app_type;
} CategoryDef;
void systems_init(void);
const SystemDef *sys_def_by_apptype(int app_type);
int sys_def_count(void);
const SystemDef *sys_def_at(int index);
const char *sys_get_rom_dir(const char *rom_dir_key);
void sys_set_rom_dir(const char *rom_dir_key, const char *path);
int sys_get_rom_dirs_list(const char *rom_dir_key, char out_dirs[][512], int max_dirs);
bool sys_add_rom_dir(const char *rom_dir_key, const char *path);
bool sys_replace_rom_dir_at(const char *rom_dir_key, int idx, const char *new_path);
bool sys_remove_rom_dir_at(const char *rom_dir_key, int idx, char *removed_out, size_t removed_sz);
void sys_load_rom_dirs(void);
void sys_save_rom_dirs(void);
void sys_reset_rom_dirs(void);
const CategoryDef *cat_def_by_showcat(int showcat);
int apptype_to_showcat(int app_type);
const char *cat_get_label(int showcat);
#ifdef __cplusplus
}
#endif
#endif
