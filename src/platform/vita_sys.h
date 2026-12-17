#ifndef MODERNFLOW_VITA_SYS_H
#define MODERNFLOW_VITA_SYS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char title[256];
    char stitle[256];
    char title_id[32];
    char content_id[64];
    char app_ver[32];
    char version[32];
    char category[16];
    bool valid;
} SfoInfo;

typedef struct {
    char name[256];
    bool is_dir;
    uint64_t size;
} DirEntryInfo;

void sys_init(void);
void sys_shutdown(void);
void sys_set_overclock(void);

uint64_t sys_get_time_ms(void);
void sys_sleep_ms(uint32_t ms);

void sys_get_boot_params(char *out, size_t max_len);
int sys_get_battery_percent(void);
bool sys_is_battery_charging(void);
int sys_get_model(void); /* 0=Vita 1000, 1=Vita 2000/Slim, 2=PSTV */
int sys_get_language(void);
void sys_get_datetime(int *year, int *month, int *day, int *hour, int *min, int *sec);
bool sys_get_partition_info(const char *dev, uint64_t *free_bytes, uint64_t *total_bytes);

bool sys_does_file_exist(const char *path);
bool sys_does_dir_exist(const char *path);
bool sys_create_dir(const char *path);
bool sys_create_dir_recursive(const char *path);
bool sys_delete_file(const char *path);
bool sys_delete_dir_recursive(const char *path);
bool sys_copy_file(const char *src, const char *dst);
bool sys_rename(const char *old_path, const char *new_path);
int64_t sys_file_size(const char *path);
void *sys_read_file_all(const char *path, size_t *out_size);
bool sys_write_file_all(const char *path, const void *data, size_t size);

int sys_list_dir(const char *dir_path, DirEntryInfo **out_entries);
void sys_free_dir_list(DirEntryInfo *entries);

bool sys_extract_sfo(const char *sfo_path, SfoInfo *out);
bool sys_extract_sfo_mem(const void *buf, size_t len, SfoInfo *out);
bool sys_extract_pbp_sfo_and_icon(const char *pbp_path, SfoInfo *out_sfo,
                                  const char *out_icon_path, const char *out_pic1_path);
bool sys_does_app_exist(const char *title_id);

int sys_launch_app(const char *title_id);
int sys_open_settings(void);
int sys_launch_sysapp(const char *title_id); /* NPXS app without a URI scheme */
int sys_execute_uri(const char *uri);
void sys_launch_eboot(const char *eboot_path);
void sys_reboot(void);
void sys_exit(void) __attribute__((noreturn));
bool sys_install_vpk(const char *vpk_path);
/* Same install, but on a worker thread so the screen keeps drawing.
   begin: false if a job is already running or the thread did not start.
   poll: 0 = running, 2 = done, 3 = failed. A done/failed result is cleared. */
bool sys_install_vpk_begin(const char *vpk_path);
int  sys_install_vpk_poll(void);
int  sys_install_vpk_percent(void);
bool sys_uninstall_app(const char *title_id, int *out_rc);
void sys_lock_home_button(void);
void sys_unlock_home_button(void);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_VITA_SYS_H */
