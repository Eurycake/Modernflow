#ifndef MODERNFLOW_CORE_PLUGINS_H
#define MODERNFLOW_CORE_PLUGINS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MF_PLUGIN_RETURN = 0,
    MF_PLUGIN_TRACKPLUG = 1,
    MF_PLUGIN_AUTOBOOT = 2,
    MF_PLUGIN_VAL = 3,      /* VitaAutoLauncher.suprx (Fanatiikon) */
    MF_PLUGIN_VALCOVER = 4, /* ValCover.skprx (Fanatiikon) */
    MF_PLUGIN_MFRETURN = 5  /* ModernflowReturn.suprx (own plugin) */
} MfPluginId;

bool plugin_is_enabled(MfPluginId id);
bool plugin_is_managed(MfPluginId id);
bool plugin_legacy_return_present(void);
bool plugin_install(MfPluginId id, char *err_buf, int err_max);
bool plugin_remove(MfPluginId id, char *err_buf, int err_max);

void plugin_repair(void);
void plugin_mark_launch_req(void);
void plugin_clear_stale_launch_req(void);

bool plugin_get_playtime(const char *title_id, char *out, int out_max);

/* Return to Launcher settings: ux0:/data/ReturnToLauncher/config.txt */
bool rtl_config_get(const char *key, char *out, int out_max);
bool rtl_config_set(const char *key, const char *value);
int  rtl_get_int(const char *key, int def);
bool rtl_launchers_has_self(void);
bool rtl_launchers_has_others(void);
bool rtl_launchers_set_self(bool enable);
bool rtl_write_defaults(void);

/* Vita Auto Launcher: ux0:/data/VitaAutoLauncher/config.txt holds the launcher title ID */
bool val_is_set_to_self(void);
bool val_set_self(bool enable);

/* Two groups conflict only inside the group: RETURN (Return to Launcher, Vita Auto Launcher) and
   BOOT (AutoBoot, Return to Launcher's own startup option, other autoboot plugins).
   Selecting one pauses (comments out in tai/config.txt) the others of the same group only. */
typedef enum { AL_RTL = 0, AL_AUTOBOOT = 1, AL_VAL = 2, AL_RTL_STARTUP = 3, AL_MFRETURN = 4, AL_ALL = -1 } MfAutoLaunch;
int  plugin_autolaunch_select(MfAutoLaunch keep, char *names, int names_max); /* returns number paused */
int  plugin_autolaunch_resume(MfAutoLaunch which);                            /* AL_ALL = restore every paused one */
bool plugin_autolaunch_is_paused(MfAutoLaunch which);

bool autoboot_get_target(char *out, int max_len);
bool autoboot_is_set_to_self(void);
bool autoboot_set_self(bool enable);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_CORE_PLUGINS_H */
