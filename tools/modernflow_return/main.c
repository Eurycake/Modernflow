#include <vitasdk.h>

void *memset(void *dst, int c, size_t n) {
    unsigned char *p = (unsigned char *)dst;
    while (n--) *p++ = (unsigned char)c;
    return dst;
}

#define TARGET_TITLEID "MODFLWC01"
#define TARGET_URI     "psgm:play?titleid=" TARGET_TITLEID
#define REQ_PATH       "ux0:/data/ModernflowReturn/launch.req"
#define DISABLE_PATH   "ux0:/data/ModernflowReturn/disable"

static volatile int s_running = 1;

static int str_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (*a == '\0' && *b == '\0');
}

static int file_exists(const char *path) {
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0;
}

static void launch_self(void) {
    for (int i = 0; i < 40 && s_running; i++) {
        if (sceAppMgrLaunchAppByUri(0xFFFFF, TARGET_URI) == 0) break;
        sceKernelDelayThread(100000);
    }
}

static int mfr_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;

    /* Wait until LiveArea shell is up (or max 10s) */
    for (int boot_wait = 0; boot_wait < 100 && s_running; boot_wait++) {
        SceInt32 app_ids[8];
        memset(app_ids, 0, sizeof(app_ids));
        int found_shell = 0;
        if (sceAppMgrGetRunningAppIdListForShell(app_ids, 8) >= 0) {
            for (int i = 0; i < 8; i++) {
                if (app_ids[i] == 0) continue;
                SceUID pid = sceAppMgrGetProcessIdByAppIdForShell(app_ids[i]);
                if (pid > 0) {
                    char name[16];
                    memset(name, 0, sizeof(name));
                    sceAppMgrGetNameById(pid, name);
                    if (str_eq(name, "NPXS10079")) {
                        found_shell = 1;
                        break;
                    }
                }
            }
        }
        if (found_shell) break;
        sceKernelDelayThread(100000);
    }

    int seen_game = 0;
    int ticks_waiting_game = 0;
    int ticks_idle_after_game = 0;

    while (s_running) {
        if (file_exists(DISABLE_PATH) || !file_exists(REQ_PATH)) {
            seen_game = 0;
            ticks_waiting_game = 0;
            ticks_idle_after_game = 0;
            sceKernelDelayThread(50000);
            continue;
        }

        SceInt32 app_ids[8];
        memset(app_ids, 0, sizeof(app_ids));
        int self_running = 0;
        int other_running = 0;

        if (sceAppMgrGetRunningAppIdListForShell(app_ids, 8) >= 0) {
            for (int i = 0; i < 8; i++) {
                if (app_ids[i] == 0) continue;
                SceUID pid = sceAppMgrGetProcessIdByAppIdForShell(app_ids[i]);
                if (pid > 0) {
                    char name[16];
                    memset(name, 0, sizeof(name));
                    sceAppMgrGetNameById(pid, name);
                    if (str_eq(name, TARGET_TITLEID)) {
                        self_running = 1;
                    } else if (name[0] != '\0' && !str_eq(name, "NPXS10079")) {
                        other_running = 1;
                    }
                }
            }
        }

        if (other_running) {
            seen_game = 1;
            ticks_waiting_game = 0;
            ticks_idle_after_game = 0;
        } else if (seen_game && !self_running) {
            ticks_idle_after_game++;
            if (ticks_idle_after_game >= 1) {
                /* Launched game exited back to LiveArea -> return to ModernFlow */
                sceIoRemove(REQ_PATH);
                seen_game = 0;
                ticks_waiting_game = 0;
                ticks_idle_after_game = 0;
                launch_self();
            }
        } else if (!seen_game) {
            ticks_waiting_game++;
            if (ticks_waiting_game > 300) {
                sceIoRemove(REQ_PATH);
                ticks_waiting_game = 0;
            }
        }

        sceKernelDelayThread(50000);
    }

    return 0;
}

void _start() __attribute__ ((weak, alias ("module_start")));
int module_start(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    SceUID thid = sceKernelCreateThread("modernflow_return_thr", mfr_thread, 0x40, 0x10000, 0, 0, NULL);
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    s_running = 0;
    return SCE_KERNEL_STOP_SUCCESS;
}
