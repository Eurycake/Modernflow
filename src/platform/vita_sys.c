#include "valcover/valcover.h"
#include <psp2/vshbridge.h>
#include "platform/vita_sys.h"
#include "platform/vita_zip.h"
#include "platform/vita_audio.h"
#include "platform/vita_net.h"
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/io/devctl.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/common_dialog.h>
#include <psp2/shellutil.h>
#include <psp2/promoterutil.h>
#include <psp2/vshbridge.h>
#include <psp2/sysmodule.h>
#include <psp2/system_param.h>
#include "head_bin.h"
#include "vita_zip.h"
#include <bearssl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
static bool s_sys_inited = false;
static bool s_shellutil_inited = false;
static volatile bool s_suspended = false;
static volatile bool s_app_suspended = false;
static SceUID s_pwr_cb = -1;
static int power_cb(int notifyId, int notifyCount, int powerInfo, void *common) {
    (void)notifyId; (void)notifyCount; (void)common;
    if (powerInfo & (SCE_POWER_CB_SYSTEM_SUSPEND |
                     SCE_POWER_CB_LOW_BATTERY_SUSPEND |
                     SCE_POWER_CB_THERMAL_SUSPEND)) {
        s_suspended = true;
        audio_set_suspended(true);
        net_close_idle_connections();
    }
    if (powerInfo & SCE_POWER_CB_APP_SUSPEND) {
        s_app_suspended = true;
    }
    if (powerInfo & (SCE_POWER_CB_SYSTEM_RESUMING |
                     SCE_POWER_CB_SYSTEM_RESUME |
                     SCE_POWER_CB_AFTER_SYSTEM_RESUME)) {
        s_suspended = false;
        audio_set_suspended(false);
    }
    if (powerInfo & (SCE_POWER_CB_APP_RESUMING |
                     SCE_POWER_CB_APP_RESUME)) {
        s_suspended = false;
        s_app_suspended = false;
        audio_set_suspended(false);
    }
    return 0;
}
void sys_init(void) {
    if (s_sys_inited) return;
    s_sys_inited = true;
    SceAppUtilInitParam init_param;
    SceAppUtilBootParam boot_param;
    memset(&init_param, 0, sizeof(init_param));
    memset(&boot_param, 0, sizeof(boot_param));
    sceAppUtilInit(&init_param, &boot_param);
    SceCommonDialogConfigParam cd_param;
    sceCommonDialogConfigParamInit(&cd_param);
    int lang = SCE_SYSTEM_PARAM_LANG_ENGLISH_US;
    int enter_btn = SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &enter_btn);
    cd_param.language = (SceSystemParamLang)lang;
    cd_param.enterButtonAssign = (SceSystemParamEnterButtonAssign)enter_btn;
    sceCommonDialogSetConfigParam(&cd_param);
    sceShellUtilInitEvents(0);
    s_shellutil_inited = true;
    s_pwr_cb = sceKernelCreateCallback("mf_pwr_cb", 0, power_cb, NULL);
    if (s_pwr_cb >= 0) {
        scePowerRegisterCallback(s_pwr_cb);
    }
    sys_set_overclock();
}
void sys_shutdown(void) {
    if (!s_sys_inited) return;
    if (s_pwr_cb >= 0) {
        scePowerUnregisterCallback(s_pwr_cb);
        sceKernelDeleteCallback(s_pwr_cb);
        s_pwr_cb = -1;
    }
    sceAppUtilShutdown();
    s_sys_inited = false;
}
void sys_set_overclock(void) {
    if (scePowerSetArmClockFrequency(500) < 0) {
        scePowerSetArmClockFrequency(444);
    }
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
}
void sys_poll_power_events(void) {
    sceKernelCheckCallback();
}
bool sys_is_suspended(void) {
    return s_suspended || (scePowerIsSuspendRequired() == SCE_TRUE);
}
bool sys_is_app_suspended(void) {
    return s_app_suspended;
}
void sys_clear_app_suspended(void) {
    s_app_suspended = false;
}
uint64_t sys_get_time_ms(void) {
    return sceKernelGetProcessTimeWide() / 1000ULL;
}
void sys_sleep_ms(uint32_t ms) {
    sceKernelDelayThread((SceUInt)ms * 1000U);
}
void sys_get_boot_params(char *out, size_t max_len) {
    if (!out || max_len == 0) return;
    out[0] = '\0';
    char buf[1024];
    memset(buf, 0, sizeof(buf));
    if (sceAppMgrGetAppParam(buf) >= 0) {
        snprintf(out, max_len, "%s", buf);
    }
}

static int s_bat_pct = 100;
static bool s_bat_chg = false;
static void battery_refresh(void) {
    static uint64_t next = 0;
    uint64_t now = sceKernelGetProcessTimeWide();
    if (now < next) return;
    next = now + 1000000;
    int p = scePowerGetBatteryLifePercent();
    s_bat_pct = (p < 0) ? 100 : p;
    s_bat_chg = scePowerIsBatteryCharging() == SCE_TRUE;
}
int sys_get_battery_percent(void) {
    battery_refresh();
    return s_bat_pct;
}
bool sys_is_battery_charging(void) {
    battery_refresh();
    return s_bat_chg;
}
int sys_get_model(void) {
    static int model = -1;
    if (model < 0) model = vshSblAimgrIsDolce() ? 2 : 0;
    return model;
}
int sys_get_language(void) {
    int lang = SCE_SYSTEM_PARAM_LANG_ENGLISH_US;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
    return lang;
}
void sys_get_datetime(int *year, int *month, int *day, int *hour, int *min, int *sec) {
    SceDateTime dt;
    memset(&dt, 0, sizeof(dt));
    sceRtcGetCurrentClockLocalTime(&dt);
    if (year)  *year  = dt.year;
    if (month) *month = dt.month;
    if (day)   *day   = dt.day;
    if (hour)  *hour  = dt.hour;
    if (min)   *min   = dt.minute;
    if (sec)   *sec   = dt.second;
}
bool sys_get_partition_info(const char *dev, uint64_t *free_bytes, uint64_t *total_bytes) {
    if (!dev) return false;
    char dev_colon[32];
    if (strchr(dev, ':')) {
        snprintf(dev_colon, sizeof(dev_colon), "%s", dev);
    } else {
        snprintf(dev_colon, sizeof(dev_colon), "%s:", dev);
    }
    SceIoDevInfo info;
    memset(&info, 0, sizeof(info));
    if (sceIoDevctl(dev_colon, 0x3001, NULL, 0, &info, sizeof(info)) < 0) {
        return false;
    }
    if (free_bytes)  *free_bytes  = info.free_size;
    if (total_bytes) *total_bytes = info.max_size;
    return true;
}
static inline bool stat_is_dir(const SceIoStat *st) {
    return SCE_S_ISDIR(st->st_mode) || SCE_SO_ISDIR(st->st_attr);
}
bool sys_does_file_exist(const char *path) {
    if (!path || !path[0]) return false;
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    int rc = sceIoGetstat(path, &st);
    if (rc < 0 && rc != (int)0x80010002) {
        sceKernelDelayThread(1000);
        memset(&st, 0, sizeof(st));
        rc = sceIoGetstat(path, &st);
    }
    if (rc < 0) return false;
    return !stat_is_dir(&st);
}
bool sys_does_dir_exist(const char *path) {
    if (!path || !path[0]) return false;
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return false;
    return stat_is_dir(&st);
}
bool sys_create_dir(const char *path) {
    if (!path || !path[0]) return false;
    if (sys_does_dir_exist(path)) return true;
    int r = sceIoMkdir(path, 0777);
    return r >= 0 || r == (int)0x80010011;
}
bool sys_create_dir_recursive(const char *path) {
    if (!path || !path[0]) return false;
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }
    char *start = strchr(tmp, ':');
    start = start ? (start + 1) : tmp;
    if (*start == '/') start++;
    for (char *p = start; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            sys_create_dir(tmp);
            *p = '/';
        }
    }
    return sys_create_dir(tmp);
}
bool sys_delete_file(const char *path) {
    if (!path || !path[0]) return false;
    return sceIoRemove(path) >= 0;
}
bool sys_delete_dir_recursive(const char *path) {
    if (!path || !path[0]) return false;
    if (!sys_does_dir_exist(path)) return false;
    DirEntryInfo *entries = NULL;
    int count = sys_list_dir(path, &entries);
    for (int i = 0; i < count; i++) {
        char child[512];
        size_t plen = strlen(path);
        if (plen > 0 && path[plen - 1] == '/')
            snprintf(child, sizeof(child), "%s%s", path, entries[i].name);
        else
            snprintf(child, sizeof(child), "%s/%s", path, entries[i].name);
        if (entries[i].is_dir) {
            sys_delete_dir_recursive(child);
        } else {
            sceIoRemove(child);
        }
    }
    sys_free_dir_list(entries);
    return sceIoRmdir(path) >= 0;
}
bool sys_copy_file(const char *src, const char *dst) {
    SceUID in_fd = sceIoOpen(src, SCE_O_RDONLY, 0);
    if (in_fd < 0) return false;
    SceUID out_fd = sceIoOpen(dst, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (out_fd < 0) {
        sceIoClose(in_fd);
        return false;
    }
    uint8_t buf[32768];
    int rd;
    bool ok = true;
    while ((rd = sceIoRead(in_fd, buf, sizeof(buf))) > 0) {
        int wr = sceIoWrite(out_fd, buf, rd);
        if (wr != rd) { ok = false; break; }
    }
    if (rd < 0) ok = false;
    sceIoClose(out_fd);
    sceIoClose(in_fd);
    return ok;
}
bool sys_rename(const char *old_path, const char *new_path) {
    if (!old_path || !new_path) return false;
    return sceIoRename(old_path, new_path) >= 0;
}
int64_t sys_file_size(const char *path) {
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return -1;
    return (int64_t)st.st_size;
}
void *sys_read_file_all(const char *path, size_t *out_size) {
    if (out_size) *out_size = 0;
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return NULL;
    SceOff sz = sceIoLseek(fd, 0, SCE_SEEK_END);
    if (sz < 0 || sz > 64 * 1024 * 1024) {
        sceIoClose(fd);
        return NULL;
    }
    sceIoLseek(fd, 0, SCE_SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) {
        sceIoClose(fd);
        return NULL;
    }
    size_t total = 0;
    while (total < (size_t)sz) {
        int rd = sceIoRead(fd, buf + total, (SceSize)((size_t)sz - total));
        if (rd <= 0) break;
        total += (size_t)rd;
    }
    sceIoClose(fd);
    buf[total] = '\0';
    if (out_size) *out_size = total;
    return buf;
}
bool sys_write_file_all(const char *path, const void *data, size_t size) {
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) return false;
    const uint8_t *p = (const uint8_t *)data;
    size_t rem = size;
    bool ok = true;
    while (rem > 0) {
        int wr = sceIoWrite(fd, p, (SceSize)(rem > 65536 ? 65536 : rem));
        if (wr <= 0) { ok = false; break; }
        p += wr;
        rem -= (size_t)wr;
    }
    sceIoClose(fd);
    return ok;
}
int sys_list_dir(const char *dir_path, DirEntryInfo **out_entries) {
    *out_entries = NULL;
    if (!dir_path || !dir_path[0]) return 0;
    SceUID dfd = sceIoDopen(dir_path);
    if (dfd < 0) {
        const char *cs = strstr(dir_path, ":/");
        if (cs) {
            char alt[512];
            size_t prefix = (size_t)(cs - dir_path) + 1;
            if (prefix < sizeof(alt)) {
                memcpy(alt, dir_path, prefix);
                snprintf(alt + prefix, sizeof(alt) - prefix, "%s", cs + 2);
                dfd = sceIoDopen(alt);
            }
        }
    }
    if (dfd < 0) return 0;
    int cap = 32;
    int count = 0;
    DirEntryInfo *arr = (DirEntryInfo *)malloc((size_t)cap * sizeof(DirEntryInfo));
    if (!arr) {
        sceIoDclose(dfd);
        return 0;
    }
    size_t dlen = strlen(dir_path);
    bool has_slash = (dlen > 0 && dir_path[dlen - 1] == '/');
    SceIoDirent ent;
    memset(&ent, 0, sizeof(ent));
    while (sceIoDread(dfd, &ent) > 0) {
        if (strcmp(ent.d_name, ".") == 0 || strcmp(ent.d_name, "..") == 0) {
            memset(&ent, 0, sizeof(ent));
            continue;
        }
        if (count >= cap) {
            cap *= 2;
            DirEntryInfo *tmp = (DirEntryInfo *)realloc(arr, (size_t)cap * sizeof(DirEntryInfo));
            if (!tmp) break;
            arr = tmp;
        }
        snprintf(arr[count].name, sizeof(arr[count].name), "%s", ent.d_name);
        bool is_d = stat_is_dir(&ent.d_stat);
        if (ent.d_stat.st_mode == 0 && ent.d_stat.st_attr == 0) {
            char child[512];
            snprintf(child, sizeof(child), "%s%s%s", dir_path, has_slash ? "" : "/", ent.d_name);
            SceIoStat st;
            memset(&st, 0, sizeof(st));
            if (sceIoGetstat(child, &st) >= 0) {
                is_d = stat_is_dir(&st);
            }
        }
        arr[count].is_dir = is_d;
        arr[count].size = (uint64_t)ent.d_stat.st_size;
        count++;
        memset(&ent, 0, sizeof(ent));
    }
    sceIoDclose(dfd);
    *out_entries = arr;
    return count;
}
void sys_free_dir_list(DirEntryInfo *entries) {
    free(entries);
}
static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
bool sys_extract_sfo_mem(const void *buf, size_t len, SfoInfo *out) {
    if (!buf || !out || len < 20) return false;
    memset(out, 0, sizeof(*out));
    const uint8_t *d = (const uint8_t *)buf;
    if (d[0] != 0x00 || d[1] != 'P' || d[2] != 'S' || d[3] != 'F') return false;
    uint32_t key_off = rd32(d + 8);
    uint32_t data_off = rd32(d + 12);
    uint32_t count = rd32(d + 16);
    if (20 + (size_t)count * 16 > len) return false;
    char title_en[256] = "";
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = d + 20 + i * 16;
        uint16_t koff = rd16(e + 0);
        uint16_t dtype = rd16(e + 2);
        uint32_t dlen = rd32(e + 4);
        uint32_t voff = rd32(e + 12);
        if ((size_t)key_off + koff >= len) continue;
        const char *key = (const char *)(d + key_off + koff);
        size_t max_k = len - (key_off + koff);
        if (strnlen(key, max_k) == max_k) continue;
        if ((size_t)data_off + voff >= len) continue;
        size_t avail = len - (data_off + voff);
        if (dlen > avail) dlen = (uint32_t)avail;
        const char *val = (const char *)(d + data_off + voff);
        if (dtype == 0x0204 || dtype == 0x0004) {
            char tmp[256];
            size_t cp = dlen < sizeof(tmp) - 1 ? dlen : sizeof(tmp) - 1;
            memcpy(tmp, val, cp);
            tmp[cp] = '\0';
            if (strcmp(key, "TITLE") == 0) snprintf(out->title, sizeof(out->title), "%s", tmp);
            else if (strcmp(key, "TITLE_01") == 0) snprintf(title_en, sizeof(title_en), "%s", tmp);
            else if (strcmp(key, "STITLE") == 0) snprintf(out->stitle, sizeof(out->stitle), "%s", tmp);
            else if (strcmp(key, "TITLE_ID") == 0) snprintf(out->title_id, sizeof(out->title_id), "%s", tmp);
            else if (strcmp(key, "DISC_ID") == 0 && !out->title_id[0]) snprintf(out->title_id, sizeof(out->title_id), "%s", tmp);
            else if (strcmp(key, "CONTENT_ID") == 0) snprintf(out->content_id, sizeof(out->content_id), "%s", tmp);
            else if (strcmp(key, "APP_VER") == 0) snprintf(out->app_ver, sizeof(out->app_ver), "%s", tmp);
            else if (strcmp(key, "VERSION") == 0) snprintf(out->version, sizeof(out->version), "%s", tmp);
            else if (strcmp(key, "CATEGORY") == 0) snprintf(out->category, sizeof(out->category), "%s", tmp);
        }
    }
    if (title_en[0]) {
        bool title_non_ascii = false;
        for (size_t k = 0; out->title[k]; k++) {
            if ((unsigned char)out->title[k] >= 0x80) { title_non_ascii = true; break; }
        }
        if (!out->title[0] || title_non_ascii) {
            snprintf(out->title, sizeof(out->title), "%s", title_en);
        }
    }
    if (!out->title[0] && out->stitle[0]) {
        snprintf(out->title, sizeof(out->title), "%s", out->stitle);
    }
    out->valid = true;
    return true;
}
bool sys_extract_sfo(const char *sfo_path, SfoInfo *out) {
    if (out) memset(out, 0, sizeof(*out));
    size_t sz = 0;
    void *data = sys_read_file_all(sfo_path, &sz);
    if (!data) return false;
    bool ok = sys_extract_sfo_mem(data, sz, out);
    free(data);
    return ok;
}
bool sys_extract_pbp_sfo_and_icon(const char *pbp_path, SfoInfo *out_sfo,
                                  const char *out_icon_path, const char *out_pic1_path) {
    SceUID fd = sceIoOpen(pbp_path, SCE_O_RDONLY, 0);
    if (fd < 0) return false;
    uint8_t hdr[40];
    if (sceIoRead(fd, hdr, 40) != 40 || hdr[0] != 0x00 || hdr[1] != 'P' || hdr[2] != 'B' || hdr[3] != 'P') {
        sceIoClose(fd);
        return false;
    }
    uint32_t off_sfo   = rd32(hdr + 8);
    uint32_t off_icon  = rd32(hdr + 12);
    uint32_t off_icon1 = rd32(hdr + 16);
    uint32_t off_pic0  = rd32(hdr + 20);
    uint32_t off_pic1  = rd32(hdr + 24);
    uint32_t off_snd0  = rd32(hdr + 28);
    (void)off_pic0;
    bool ok = false;
    if (out_sfo && off_sfo >= 40 && off_icon > off_sfo && (off_icon - off_sfo) < 65536) {
        uint32_t sz = off_icon - off_sfo;
        void *buf = malloc(sz);
        if (buf) {
            if (sceIoLseek(fd, off_sfo, SCE_SEEK_SET) >= 0 && sceIoRead(fd, buf, sz) == (int)sz) {
                ok = sys_extract_sfo_mem(buf, sz, out_sfo);
            }
            free(buf);
        }
    }
    if (out_icon_path && off_icon >= 40 && off_icon1 > off_icon && (off_icon1 - off_icon) < 2 * 1024 * 1024) {
        uint32_t sz = off_icon1 - off_icon;
        void *buf = malloc(sz);
        if (buf) {
            if (sceIoLseek(fd, off_icon, SCE_SEEK_SET) >= 0 && sceIoRead(fd, buf, sz) == (int)sz) {
                sys_write_file_all(out_icon_path, buf, sz);
            }
            free(buf);
        }
    }
    if (out_pic1_path && off_pic1 >= 40 && off_snd0 > off_pic1 && (off_snd0 - off_pic1) < 4 * 1024 * 1024) {
        uint32_t sz = off_snd0 - off_pic1;
        void *buf = malloc(sz);
        if (buf) {
            if (sceIoLseek(fd, off_pic1, SCE_SEEK_SET) >= 0 && sceIoRead(fd, buf, sz) == (int)sz) {
                sys_write_file_all(out_pic1_path, buf, sz);
            }
            free(buf);
        }
    }
    sceIoClose(fd);
    return ok;
}
bool sys_does_app_exist(const char *title_id) {
    if (!title_id || !title_id[0]) return false;
    static const char *mounts[5] = { "ux0:/app", "ur0:/app", "gro0:/app", "uma0:/app", "vs0:/app" };
    static const char *probes[4] = { "eboot.bin", "EBOOT.BIN", "sce_sys/param.sfo", "sce_sys/PARAM.SFO" };
    char path[160];
    for (int m = 0; m < 5; m++) {
        for (int p = 0; p < 4; p++) {
            snprintf(path, sizeof(path), "%s/%s/%s", mounts[m], title_id, probes[p]);
            if (sys_does_file_exist(path)) return true;
        }
    }
    return false;
}
static void write_launch_hint(const char *uri) {
    const char *p = strstr(uri, "psgm:play?titleid=");
    if (!p) return;
    p += strlen("psgm:play?titleid=");
    char tid[10];
    int n = 0;
    while (n < 9 && ((p[n] >= 'A' && p[n] <= 'Z') || (p[n] >= '0' && p[n] <= '9'))) { tid[n] = p[n]; n++; }
    if (n != 9) return;
    tid[9] = 0;
    sys_create_dir_recursive("ux0:/data/ReturnToLauncher");
    sys_write_file_all("ux0:/data/ReturnToLauncher/launch.txt", tid, 9);
}
#define VALD "ux0:/data/VitaAutoLauncher"
static bool uri_tid(const char *uri, char *tid) {
    const char *p = strstr(uri, "titleid=");
    if (!p) return false;
    p += 8;
    int n = 0;
    while (n < 9 && ((p[n] >= 'A' && p[n] <= 'Z') || (p[n] >= '0' && p[n] <= '9'))) { tid[n] = p[n]; n++; }
    tid[n] = 0;
    return n == 9;
}
static int s_val_cover = 0;
static int val_note(const char *uri) {
    s_val_cover = 0;
    if (!sys_does_file_exist(VALD "/config.txt") || sys_does_file_exist(VALD "/disabled")) return 0;
    char tid[10] = "";
    bool has = uri_tid(uri, tid);
    if (has && strcmp(tid, "MODFLWC01") == 0) return 0;
    if (!has || strncmp(tid, "NPXS", 4) == 0) { sys_write_file_all(VALD "/return", "1", 1); return 2; }
    sys_write_file_all(VALD "/launched", tid, 9);
    if (!sys_does_file_exist(VALD "/nocover")) {
        int found[2] = { 0, 0 };
        if (_vshKernelSearchModuleByName("ValCover", found) >= 0) { valCoverShow(5000); s_val_cover = 1; }
    }
    return 1;
}
static void val_undo(int note) {
    if (s_val_cover) valCoverHide();
    s_val_cover = 0;
    if (note == 1) sys_delete_file(VALD "/launched");
    if (note == 2) sys_delete_file(VALD "/return");
}
static int exec_uri(const char *uri, bool resend) {
    write_launch_hint(uri);
    int rc = sceAppMgrLaunchAppByUri(0xFFFFF, uri);
    if (rc >= 0) {
        (void)resend;
        if (strncmp(uri, "psgm:play", 9) == 0) sceKernelExitProcess(0);
        return rc;
    }
    for (int attempt = 0; attempt < 2; attempt++) {
        sceKernelDelayThread(50000);
        rc = sceAppMgrLaunchAppByUri(0x20000, uri);
        if (rc >= 0) { if (strncmp(uri, "psgm:play", 9) == 0) sceKernelExitProcess(0); return rc; }
    }
    return rc;
}
int sys_execute_uri(const char *uri) {
    if (!uri || !uri[0]) return -1;
    int note = val_note(uri);
    int rc = exec_uri(uri, note == 1);
    if (rc < 0) val_undo(note);
    return rc;
}
int sys_launch_app(const char *title_id) {
    if (!title_id || !title_id[0]) return -1;
    char uri[128];
    snprintf(uri, sizeof(uri), "psgm:play?titleid=%s", title_id);
    int note = val_note(uri);
    int rc = exec_uri(uri, note == 1);
    if (rc < 0) { char hb[10]; snprintf(hb, sizeof(hb), "%.9s", title_id); sys_write_file_all("ux0:/data/ReturnToLauncher/launch.txt", hb, 9); }
    if (rc < 0) rc = sceAppMgrLaunchAppByName(0x60000, title_id, "");
    if (rc < 0) val_undo(note);
    return rc;
}
int sys_launch_sysapp(const char *title_id) {
    if (!title_id || !title_id[0]) return -1;
    int rc = sceAppMgrLaunchAppByName2(title_id, NULL, NULL);
    if (rc < 0) rc = sceAppMgrLaunchAppByName(0x60000, title_id, NULL);
    if (rc < 0) rc = sceAppMgrLaunchAppByName2ForShell(title_id, NULL, NULL);
    return rc;
}
int sys_open_settings(void) {
    return sceAppMgrLaunchAppByUri(0xFFFFF, "settings_dlg:");
}
void sys_reboot(void) {
    for (int attempt = 0; attempt < 3; attempt++) {
        scePowerRequestColdReset();
        for (int i = 0; i < 20; i++) sceKernelDelayThread(100 * 1000);
    }
}
void sys_exit(void) {
    sceKernelExitProcess(0);
    while (1) { sceKernelDelayThread(100000); }
}
static bool s_paf_loaded = false;
static bool promoter_load_modules(void) {
    if (!s_paf_loaded) {
        static uint32_t argp[] = { 0x180000, (uint32_t)-1, (uint32_t)-1, 1, (uint32_t)-1, (uint32_t)-1 };
        int result = -1;
        SceSysmoduleOpt opt;
        memset(&opt, 0, sizeof(opt));
        opt.flags = sizeof(opt);
        opt.result = &result;
        opt.unused[0] = -1;
        opt.unused[1] = -1;
        if (sceSysmoduleLoadModuleInternalWithArg(SCE_SYSMODULE_INTERNAL_PAF, sizeof(argp), argp, &opt) < 0) return false;
        s_paf_loaded = true;
    }
    if (sceSysmoduleLoadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL) < 0) return false;
    return true;
}
static void promoter_unload_modules(void) {
    sceSysmoduleUnloadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
    if (s_paf_loaded) {
        SceSysmoduleOpt opt;
        memset(&opt, 0, sizeof(opt));
        sceSysmoduleUnloadModuleInternalWithArg(SCE_SYSMODULE_INTERNAL_PAF, 0, NULL, &opt);
        s_paf_loaded = false;
    }
}
static volatile int s_vpk_stage = 0;
int sys_install_vpk_percent(void) {
    if (s_vpk_stage == 0) return g_zip_total ? (int)((uint64_t)g_zip_done * 60 / g_zip_total) : 0;
    return s_vpk_stage == 1 ? 65 : (s_vpk_stage == 2 ? 75 : 100);
}
static void fpkg_hmac(const uint8_t *data, size_t len, uint8_t out[16]) {
    br_sha1_context c;
    uint8_t h[20], b[64];
    br_sha1_init(&c); br_sha1_update(&c, data, len); br_sha1_out(&c, h);
    memset(b, 0, sizeof(b));
    memcpy(b, h + 4, 8); memcpy(b + 8, h + 4, 8); memcpy(b + 16, h + 12, 4);
    b[20] = h[16]; b[21] = h[1]; b[22] = h[2]; b[23] = h[3];
    memcpy(b + 24, b + 16, 8);
    br_sha1_init(&c); br_sha1_update(&c, b, 64); br_sha1_out(&c, h);
    memcpy(out, h, 16);
}
static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static bool make_head_bin(const char *dir, const char *title_id) {
    char path[320];
    snprintf(path, sizeof(path), "%s/sce_sys/package/head.bin", dir);
    if (sys_does_file_exist(path)) return true;
    uint8_t hb[sizeof(k_head_bin)];
    memcpy(hb, k_head_bin, sizeof(hb));
    char full[64];
    memset(full, 0, sizeof(full));
    snprintf(full, sizeof(full), "EP9000-%s_00-0000000000000000", title_id);
    memcpy(hb + 0x30, full, 48);
    uint32_t len = be32(hb + 0xD0);
    fpkg_hmac(hb, len, hb + len);
    uint32_t off = be32(hb + 0x8), ilen = be32(hb + 0x10), out = be32(hb + 0xD4);
    fpkg_hmac(hb + off, ilen - 64, hb + out);
    len = be32(hb + 0xE8);
    fpkg_hmac(hb, len, hb + len);
    char pdir[320];
    snprintf(pdir, sizeof(pdir), "%s/sce_sys/package", dir);
    sys_create_dir_recursive(pdir);
    return sys_write_file_all(path, hb, sizeof(hb));
}
bool sys_install_vpk(const char *vpk_path) {
    s_vpk_stage = 0;
    g_zip_done = g_zip_total = 0;
    if (!vpk_path || !sys_does_file_exist(vpk_path)) return false;
    const char *tmp_dir = "ux0:/data/pkg";
    sys_delete_dir_recursive(tmp_dir);
    if (!zip_extract_all(vpk_path, tmp_dir)) {
        sys_delete_dir_recursive(tmp_dir);
        return false;
    }
    s_vpk_stage = 1;
    char sfop[320], tid[16] = "";
    snprintf(sfop, sizeof(sfop), "%s/sce_sys/param.sfo", tmp_dir);
    SfoInfo sfo;
    if (sys_extract_sfo(sfop, &sfo)) snprintf(tid, sizeof(tid), "%s", sfo.title_id);
    if (strlen(tid) != 9 || !make_head_bin(tmp_dir, tid)) {
        sys_delete_dir_recursive(tmp_dir);
        return false;
    }
    s_vpk_stage = 2;
    if (!promoter_load_modules() || scePromoterUtilityInit() < 0) {
        promoter_unload_modules();
        sys_delete_dir_recursive(tmp_dir);
        return false;
    }
    int res = scePromoterUtilityPromotePkgWithRif(tmp_dir, 1);
    scePromoterUtilityExit();
    promoter_unload_modules();
    s_vpk_stage = 3;
    if (res < 0) {
        sys_delete_dir_recursive(tmp_dir);
        return false;
    }
    return true;
}
static volatile int s_vpk_job = 0;

int sys_install_vpk_poll(void) {
    int st = s_vpk_job;
    if (st == 2 || st == 3) s_vpk_job = 0;
    return st;
}
bool sys_uninstall_app(const char *title_id, int *out_rc) {
    if (out_rc) *out_rc = -1;
    if (!title_id || strlen(title_id) != 9) return false;
    if (strcmp(title_id, "MODFLWC01") == 0 || strncmp(title_id, "NPXS", 4) == 0) return false;
    if (!promoter_load_modules()) return false;
    int rc = scePromoterUtilityInit();
    if (rc < 0) {
        if (out_rc) *out_rc = rc;
        return false;
    }
    int del_rc = scePromoterUtilityDeletePkg(title_id);
    if (del_rc >= 0) {
        int state = 1;
        int waited_ms = 0;
        while (state != 0 && waited_ms < 60000) {
            if (scePromoterUtilityGetState(&state) < 0) break;
            if (state == 0) break;
            sceKernelDelayThread(50 * 1000);
            waited_ms += 50;
        }
        int res = 0;
        if (scePromoterUtilityGetResult(&res) >= 0 && res < 0) {
            del_rc = res;
        }
    }
    scePromoterUtilityExit();
    promoter_unload_modules();
    if (out_rc) *out_rc = del_rc;
    return (del_rc >= 0);
}
void sys_lock_home_button(void) {
    if (s_shellutil_inited) {
        sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
    }
}
void sys_unlock_home_button(void) {
    if (s_shellutil_inited) {
        sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
    }
}
