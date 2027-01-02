#ifndef MODERNFLOW_SCANNER_LAUNCHER_H
#define MODERNFLOW_SCANNER_LAUNCHER_H
#include "core/types.h"
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    int driver;
    int bin;
    int plugins;
    int speed;
    int hm;
    int nonpdrm;
    int suspend;
} AdrenalineGameOpts;
void launcher_load_adrenaline_opts(void);
void launcher_get_adrenaline_opts(const char *game_id, AdrenalineGameOpts *out);
void launcher_set_adrenaline_opts(const char *game_id, const AdrenalineGameOpts *opts);
bool launcher_launch_game(const GameEntry *g);
bool launcher_launch_default_app(const char *title_id);
bool launcher_install_adrenaline_vpk(void);
int  launcher_install_adrenaline_vpk_poll(void);
bool launcher_ensure_adrenaline_modules(bool silent_if_ok);
bool launcher_restore_last_launched(void);
#ifdef __cplusplus
}
#endif
#endif
