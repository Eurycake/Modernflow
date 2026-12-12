#ifndef MODERNFLOW_CORE_CORES_H
#define MODERNFLOW_CORE_CORES_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    EMU_RETROARCH = 0,
    EMU_EMU4VITA  = 1
} EmulatorKind;

typedef struct {
    const char *core_id;
    const char *display_name;
    EmulatorKind emulator;
    const char *core_file;
    const char *systems[6]; /* NULL-terminated */
} CoreDef;

void cores_init(void);

const CoreDef *core_find_by_id(const char *core_id);
const CoreDef *core_find_by_path(const char *core_path);
void core_id_to_path(const char *core_id, char *out, int max_len);

const char *cores_get_system_id_for_apptype(int app_type);
const char *cores_get_recommended(const char *system_id, bool emu4vita);
const char *cores_get_global_core(const char *system_id);
void cores_set_global_core(const char *system_id, const char *core_id);
void cores_reset_global_cores(void);

const char *cores_get_game_override(const char *rom_path);
void cores_set_game_override(const char *rom_path, const char *core_id);
void cores_reset_game_overrides(void);

/* Returns count of available cores for system_id, fills out_ids */
int cores_get_available(const char *system_id, const char **out_ids, int max_out);

/* Resolves final core_id & core_file for launching a game */
const char *cores_resolve_launch_core_id(int app_type, const char *rom_path);
void cores_format_display_name(const char *system_id, const char *core_id, char *out, int max_len);

/* Platform list for Menu 28 (sorted alphabetically by label) */
int cores_get_platform_list(int *out_app_types, int max_out);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_CORE_CORES_H */
