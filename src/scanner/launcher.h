#ifndef MODERNFLOW_SCANNER_LAUNCHER_H
#define MODERNFLOW_SCANNER_LAUNCHER_H

#include "core/types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int driver;   /* 0=default(NP9660), 1=INFERNO, 2=MARCH33, 3=NP9660 */
    int bin;      /* 0=default(EBOOT.BIN), 1=EBOOT.BIN, 2=EBOOT.OLD, 3=BOOT.BIN */
    int plugins;  /* 0=default, 1=enable, 2=disable */
    int speed;    /* 0..14 */
    int hm;       /* 0..2 */
    int nonpdrm;  /* 0..2 */
    int suspend;  /* 0..1 */
} AdrenalineGameOpts;

void launcher_load_adrenaline_opts(void);
void launcher_get_adrenaline_opts(const char *game_id, AdrenalineGameOpts *out);
void launcher_set_adrenaline_opts(const char *game_id, const AdrenalineGameOpts *opts);

bool launcher_launch_game(const GameEntry *g);
bool launcher_launch_default_app(const char *title_id);
bool launcher_install_adrenaline_vpk(void);
bool launcher_install_adrenaline_vpk_begin(void);
int  launcher_install_adrenaline_vpk_poll(void);
bool launcher_restore_last_launched(void);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_SCANNER_LAUNCHER_H */
