#include "ui/art_index.h"
#include "ui/art_picker.h"
#include "ui/menus_game.h"
#include "ui/menus_settings.h"
#include "ui/menus_skin.h"
#include "ui/cart_3d.h"
#include "ui/ui_common.h"
#include "core/config.h"
#include "core/cache.h"
#include "core/cores.h"
#include "core/systems.h"
#include "core/plugins.h"
#include "core/lang.h"
#include "scanner/launcher.h"
#include "scanner/steamgrid.h"
#include "scanner/scanner.h"
#include "scanner/gamedesc.h"
#include "platform/vita_gfx.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_sys.h"
#include "platform/vita_net.h"
#include "platform/async_tex.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
static int s_gsel = 0;
static int s_gscroll = 0;
static int s_prev_gmenu = 0;
static int s_m20_parent = 1;
static int  s_det_imgcat = 0;
static int  s_dk_art_row = 0;
static int  s_dk_opt_row = 0;
static int  s_det_ovr_sel = 0;
static int  s_dk_zone = 0;
static int  s_dk_act_col = 0;
static int  s_dk_tab = 0;
static bool s_dk_behind = false;
static int  s_ps_zone = 0;
static int  s_ps_tab = 0;
static int  s_ps_tab_row = 0;
static int  s_ps_opt_scroll = 0;
static bool s_ps_behind = false;
static bool det_ps5_style(void) {
    int st = g_app.cfg.ps5ViewStyle;
    return st == VIEW_PSISH || st == VIEW_XISH || st == VIEW_NSWISH;
}
static int det_skin(void) {
    int st = g_app.cfg.ps5ViewStyle;
    if (st == VIEW_XISH) return 1;
    if (st == VIEW_NSWISH) return 2;
    return 0;
}
static int det_r(int r) {
    int sk = det_skin();
    if (sk == 1) return (r <= 4) ? r : (r * 3 + 2) / 5;
    if (sk == 2) return (r <= 0) ? 0 : ((r >= 10) ? 3 : 2);
    return r;
}
static bool s_art_pick_open   = false;
static uint64_t s_art_pick_open_ms = 0;
static float s_art_pick_gy = -1000.0f;
static uint64_t s_det_open_ms = 0;
static float s_ct_gx = -1000.0f, s_ct_gy = 0.0f, s_ct_gw = 0.0f, s_ct_gh = 0.0f;
static bool s_dk_tab_reset = true;
static uint64_t s_crop_open_ms = 0;
static int  s_art_pick_kind   = 0;
static int  s_art_pick_sel    = 0;
static int  s_art_pick_scroll = 0;
static int  s_art_pick_cnt    = 0;
static int  s_art_pick_srcs[20];
static char s_art_pick_paths[20][512];
static char s_cached_key[300] = "";
static char s_cached_ver[32] = "";
static char s_cached_size[32] = "";
static char s_cached_pt[64] = "";
static char s_cached_lp[64] = "";
static volatile int s_sz_running = 0;
static volatile int s_sz_done = 0;
static volatile int s_sz_cancel = 0;
static char s_sz_key[256] = "";
static char s_sz_path[512] = "";
static int s_sz_apptype = 0;
static int64_t s_sz_result = 0;
static SceUID s_sz_thread = -1;
static bool det_has_size_btn(const GameEntry *g) {
    return g && g->is_directory && g->app_type != 42 && g->game_path[0] != '\0';
}
static const char *det_size_btn_label(const GameEntry *g) {
    if (g && s_sz_running && strcmp(s_sz_key, g->name) == 0) return "Checking...";
    if (s_cached_size[0]) return s_cached_size;
    return "Check Size";
}
static int64_t sum_dir_bytes(const char *root, volatile int *cancel) {
    if (!root || !root[0]) return 0;
    const int MAX_STACK = 512;
    char (*stack)[512] = (char (*)[512])malloc((size_t)MAX_STACK * sizeof(*stack));
    if (!stack) return 0;
    int top = 0;
    snprintf(stack[top++], 512, "%s", root);
    int64_t total = 0;
    int entries = 0;
    while (top > 0 && !(cancel && *cancel)) {
        char cur[512];
        snprintf(cur, sizeof(cur), "%s", stack[--top]);
        SceUID dfd = sceIoDopen(cur);
        if (dfd < 0) continue;
        SceIoDirent ent;
        while (!(cancel && *cancel)) {
            memset(&ent, 0, sizeof(ent));
            int r = sceIoDread(dfd, &ent);
            if (r <= 0) break;
            if (strcmp(ent.d_name, ".") == 0 || strcmp(ent.d_name, "..") == 0) continue;
            if (SCE_S_ISDIR(ent.d_stat.st_mode) || SCE_SO_ISDIR(ent.d_stat.st_attr)) {
                if (top < MAX_STACK) {
                    size_t cl = strlen(cur);
                    if (cl > 0 && (cur[cl - 1] == '/' || cur[cl - 1] == ':')) {
                        snprintf(stack[top], 512, "%s%s", cur, ent.d_name);
                    } else {
                        snprintf(stack[top], 512, "%s/%s", cur, ent.d_name);
                    }
                    top++;
                }
            } else if (ent.d_stat.st_size > 0) {
                total += (int64_t)ent.d_stat.st_size;
            }
            if ((++entries & 63) == 0) sceKernelDelayThread(1000);
        }
        sceIoDclose(dfd);
    }
    free(stack);
    return total;
}
static bool is_retail_pcs_tid(const char *tid) {
    return tid && strncmp(tid, "PCS", 3) == 0;
}
static bool is_shared_data_dir(const char *name) {
    static const char *deny[] = {
        "external", "tai", "pspemu", "VitaShell", "VitaDB", "ModernFlow", "RetroFlow",
        "downloads", "kubridge", "libshacccg", "tmp", "temp", "pkgj", "pkgi",
        "AutoPlugin", "AutoPlugin2", "Adrenaline"
    };
    for (size_t i = 0; i < sizeof(deny) / sizeof(deny[0]); i++) {
        if (strcasecmp(name, deny[i]) == 0) return true;
    }
    return false;
}
static void scan_data_dirs_buf(const uint8_t *buf, size_t total, char out[][128], int *count, int max_out) {
    if (!buf || !out || !count || *count >= max_out) return;
    static const char *drvs[4] = { "ux0", "uma0", "imc0", "ur0" };
    size_t limit = (total > 12) ? (total - 10) : 0;
    for (size_t i = 0; i < limit && *count < max_out; i++) {
        unsigned char c0 = buf[i];
        if (c0 != 'u' && c0 != 'U' && c0 != 'i' && c0 != 'I') continue;
        const char *drv = NULL;
        size_t dlen = 0;
        for (int d = 0; d < 4; d++) {
            size_t l = strlen(drvs[d]);
            if (i + l + 6 < total && strncasecmp((const char *)&buf[i], drvs[d], l) == 0 && buf[i + l] == ':') {
                drv = drvs[d];
                dlen = l;
                break;
            }
        }
        if (!drv) continue;
        size_t j = i + dlen + 1;
        if (buf[j] == '/') j++;
        if (j + 5 >= total || strncasecmp((const char *)&buf[j], "data/", 5) != 0) continue;
        j += 5;
        char seg[64];
        size_t sl = 0;
        while (j + sl < total && sl < 63) {
            unsigned char c = buf[j + sl];
            if (c == '/' || c == '\\' || c == '\0') break;
            if (!(isalnum(c) || c == '_' || c == '-' || c == '.' || c == ' ')) { sl = 0; break; }
            seg[sl++] = (char)c;
        }
        if (j + sl >= total) continue;
        while (sl > 0 && seg[sl - 1] == ' ') sl--;
        if (sl < 2 || seg[0] == '.' || seg[0] == ' ') continue;
        seg[sl] = '\0';
        if (is_shared_data_dir(seg)) continue;
        char full[128];
        snprintf(full, sizeof(full), "%s:/data/%s", drv, seg);
        bool dup = false;
        for (int k = 0; k < *count; k++) {
            if (strcasecmp(out[k], full) == 0) { dup = true; break; }
        }
        if (dup) continue;
        SceIoStat st;
        if (sceIoGetstat(full, &st) >= 0 && (SCE_S_ISDIR(st.st_mode) || SCE_SO_ISDIR(st.st_attr))) {
            snprintf(out[*count], 128, "%s", full);
            (*count)++;
        }
        i = j + sl;
    }
}
static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}
static int find_eboot_data_dirs(const char *eboot_path, char out[][128], int max_out, volatile int *cancel) {
    if (!eboot_path || !eboot_path[0] || !out || max_out <= 0) return 0;
    SceUID fd = sceIoOpen(eboot_path, SCE_O_RDONLY, 0);
    if (fd < 0) return 0;
    uint8_t *hdr = (uint8_t *)malloc(4096);
    if (!hdr) { sceIoClose(fd); return 0; }
    int hdr_rd = sceIoRead(fd, hdr, 4096);
    int count = 0;
    const size_t IN_SZ = 16384;
    const size_t OUT_SZ = 32768;
    const size_t TAIL = 128;
    uint8_t *inbuf = NULL;
    uint8_t *outbuf = NULL;
    if (hdr_rd >= 0x60 && rd_le32(hdr) == 0x00454353U) {
        uint64_t ehdr_off = rd_le64(hdr + 0x40);
        uint64_t sec_off = rd_le64(hdr + 0x58);
        if (ehdr_off + 0x2E <= (uint64_t)hdr_rd && sec_off < (uint64_t)hdr_rd) {
            uint16_t e_phnum = rd_le16(hdr + (size_t)ehdr_off + 0x2C);
            if (e_phnum > 16) e_phnum = 16;
            inbuf = (uint8_t *)malloc(IN_SZ);
            outbuf = (uint8_t *)malloc(OUT_SZ + TAIL + 1);
            if (inbuf && outbuf) {
                for (uint16_t i = 0; i < e_phnum && !(cancel && *cancel) && count < max_out; i++) {
                    uint64_t ent_off = sec_off + (uint64_t)i * 32ULL;
                    if (ent_off + 32ULL > (uint64_t)hdr_rd) break;
                    const uint8_t *se = hdr + (size_t)ent_off;
                    uint64_t seg_off  = rd_le64(se + 0);
                    uint64_t seg_len  = rd_le64(se + 8);
                    uint64_t seg_comp = rd_le64(se + 16);
                    uint64_t seg_enc  = rd_le64(se + 24);
                    if (seg_enc != 2 || seg_len == 0 || seg_len > 64ULL * 1024ULL * 1024ULL) continue;
                    if (sceIoLseek(fd, (SceOff)seg_off, SCE_SEEK_SET) < 0) continue;
                    uint64_t rem = seg_len;
                    size_t carry = 0;
                    int chunks = 0;
                    if (seg_comp == 2) {
                        z_stream zs;
                        memset(&zs, 0, sizeof(zs));
                        if (inflateInit(&zs) != Z_OK) continue;
                        int zrc = Z_OK;
                        while (rem > 0 && !(cancel && *cancel) && count < max_out && zrc == Z_OK) {
                            size_t want = (rem > IN_SZ) ? IN_SZ : (size_t)rem;
                            int rd = sceIoRead(fd, inbuf, (SceSize)want);
                            if (rd <= 0) break;
                            rem -= (uint64_t)rd;
                            zs.next_in = inbuf;
                            zs.avail_in = (uInt)rd;
                            while (zs.avail_in > 0 && !(cancel && *cancel) && count < max_out) {
                                zs.next_out = outbuf + carry;
                                zs.avail_out = (uInt)OUT_SZ;
                                zrc = inflate(&zs, Z_NO_FLUSH);
                                size_t got = OUT_SZ - (size_t)zs.avail_out;
                                if (got > 0) {
                                    size_t total = carry + got;
                                    outbuf[total] = '\0';
                                    scan_data_dirs_buf(outbuf, total, out, &count, max_out);
                                    carry = (total > TAIL) ? TAIL : total;
                                    if (carry > 0) memmove(outbuf, outbuf + total - carry, carry);
                                    if ((++chunks & 7) == 0) sceKernelDelayThread(1000);
                                }
                                if (zrc == Z_STREAM_END) break;
                                if (zrc != Z_OK && zrc != Z_BUF_ERROR) break;
                                if (got == 0) break;
                            }
                        }
                        inflateEnd(&zs);
                    } else if (seg_comp == 1) {
                        while (rem > 0 && !(cancel && *cancel) && count < max_out) {
                            size_t want = (rem > OUT_SZ) ? OUT_SZ : (size_t)rem;
                            int rd = sceIoRead(fd, outbuf + carry, (SceSize)want);
                            if (rd <= 0) break;
                            rem -= (uint64_t)rd;
                            size_t total = carry + (size_t)rd;
                            outbuf[total] = '\0';
                            scan_data_dirs_buf(outbuf, total, out, &count, max_out);
                            carry = (total > TAIL) ? TAIL : total;
                            if (carry > 0) memmove(outbuf, outbuf + total - carry, carry);
                            if ((++chunks & 7) == 0) sceKernelDelayThread(1000);
                        }
                    }
                }
            }
        }
    }
    free(outbuf);
    free(inbuf);
    free(hdr);
    sceIoClose(fd);
    return count;
}
static int size_worker_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    int64_t total = sum_dir_bytes(s_sz_path, &s_sz_cancel);
    if (!s_sz_cancel && (s_sz_apptype == 0 || s_sz_apptype == 1 || s_sz_apptype == 39) && s_sz_key[0]) {
        const char *extra[6] = {
            "ux0:/patch", "ux0:/addcont", "ux0:/rePatch", "ux0:/reAddcont",
            "ux0:/user/00/savedata", "ux0:/data"
        };
        char p[512];
        for (int i = 0; i < 6 && !s_sz_cancel; i++) {
            snprintf(p, sizeof(p), "%s/%s", extra[i], s_sz_key);
            if (strcmp(p, s_sz_path) != 0) total += sum_dir_bytes(p, &s_sz_cancel);
        }
        const char *alt_drv[4] = { "uma0:", "imc0:", "ur0:", "xmc0:" };
        for (int d = 0; d < 4 && !s_sz_cancel; d++) {
            size_t dl = strlen(alt_drv[d]);
            if (strncmp(s_sz_path, alt_drv[d], dl) == 0) {
                snprintf(p, sizeof(p), "%spatch/%s", alt_drv[d], s_sz_key);
                if (strcmp(p, s_sz_path) != 0) total += sum_dir_bytes(p, &s_sz_cancel);
                if (!s_sz_cancel) {
                    snprintf(p, sizeof(p), "%saddcont/%s", alt_drv[d], s_sz_key);
                    if (strcmp(p, s_sz_path) != 0) total += sum_dir_bytes(p, &s_sz_cancel);
                }
                break;
            }
        }
        if (!s_sz_cancel && !is_retail_pcs_tid(s_sz_key) && strcmp(s_sz_key, "MODFLWC01") != 0) {
            char eboot_p[544];
            size_t pl = strlen(s_sz_path);
            if (pl > 0 && (s_sz_path[pl - 1] == '/' || s_sz_path[pl - 1] == ':')) {
                snprintf(eboot_p, sizeof(eboot_p), "%seboot.bin", s_sz_path);
            } else {
                snprintf(eboot_p, sizeof(eboot_p), "%s/eboot.bin", s_sz_path);
            }
            char ddirs[4][128];
            int nd = find_eboot_data_dirs(eboot_p, ddirs, 4, &s_sz_cancel);
            char ux0_tid_data[128];
            snprintf(ux0_tid_data, sizeof(ux0_tid_data), "ux0:/data/%s", s_sz_key);
            for (int i = 0; i < nd && !s_sz_cancel; i++) {
                if (strcasecmp(ddirs[i], ux0_tid_data) == 0 || strcmp(ddirs[i], s_sz_path) == 0) continue;
                total += sum_dir_bytes(ddirs[i], &s_sz_cancel);
            }
        }
    }
    s_sz_result = total;
    s_sz_done = 1;
    s_sz_running = 0;
    return 0;
}
static void cancel_game_size_check(void) {
    if (s_sz_running) {
        s_sz_cancel = 1;
        if (s_sz_thread >= 0) {
            SceUInt timeout = 2000000;
            sceKernelWaitThreadEnd(s_sz_thread, NULL, &timeout);
        }
    }
    if (s_sz_thread >= 0) {
        sceKernelDeleteThread(s_sz_thread);
        s_sz_thread = -1;
    }
    s_sz_running = 0;
    s_sz_done = 0;
}
static void start_game_size_check(const GameEntry *g) {
    if (!det_has_size_btn(g)) return;
    if (s_sz_running) {
        if (strcmp(s_sz_key, g->name) == 0) return;
        s_sz_cancel = 1;
        if (s_sz_thread >= 0) {
            SceUInt timeout = 2000000;
            sceKernelWaitThreadEnd(s_sz_thread, NULL, &timeout);
        }
    }
    if (s_sz_thread >= 0) {
        sceKernelDeleteThread(s_sz_thread);
        s_sz_thread = -1;
    }
    snprintf(s_sz_key, sizeof(s_sz_key), "%s", g->name);
    snprintf(s_sz_path, sizeof(s_sz_path), "%s", g->game_path);
    s_sz_apptype = g->app_type;
    s_sz_cancel = 0;
    s_sz_done = 0;
    s_sz_result = 0;
    s_sz_running = 1;
    s_sz_thread = sceKernelCreateThread("mf_size_chk", size_worker_thread, 0x10000100 + 8, 0x10000, 0, 0, NULL);
    if (s_sz_thread < 0) {
        s_sz_running = 0;
        return;
    }
    if (sceKernelStartThread(s_sz_thread, 0, NULL) < 0) {
        sceKernelDeleteThread(s_sz_thread);
        s_sz_thread = -1;
        s_sz_running = 0;
    }
}
static void poll_game_size_worker(const GameEntry *g) {
    if (!s_sz_done) return;
    s_sz_done = 0;
    if (!s_sz_cancel && s_sz_result > 0) {
        GameEntry tmp;
        memset(&tmp, 0, sizeof(tmp));
        snprintf(tmp.name, sizeof(tmp.name), "%s", s_sz_key);
        cache_set_game_size(&tmp, s_sz_result);
        if (g && strcmp(g->name, s_sz_key) == 0) {
            cache_format_size(s_sz_result, s_cached_size, sizeof(s_cached_size));
        }
    }
    if (s_sz_thread >= 0 && !s_sz_running) {
        sceKernelWaitThreadEnd(s_sz_thread, NULL, NULL);
        sceKernelDeleteThread(s_sz_thread);
        s_sz_thread = -1;
    }
}
typedef enum {
    M20_FAV = 0,
    M20_COMPAT,
    M20_CART_COLOR,
    M20_RENAME,
    M20_HIDE,
    M20_ADD_COL,
    M20_REM_COL,
    M20_ADR_OPTS,
    M20_EMU_CORE,
    M20_DSVITA,
    M20_REM_RECENT,
    M20_UNINSTALL
} M20Action;
typedef struct {
    M20Action act;
    char label[128];
    int compat;
} M20Row;
static AdrenalineGameOpts s_adr_edit;
static int s_col_pick_idx = 0;
static int s_rem_col_indices[64];
static int s_rem_col_count = 0;
static int s_rem_pick_idx = 0;
static int s_edit_col_idx = 0;
static int s_sort_col_idx = 0;
static bool s_sort_grabbed = false;
static int s_filter_pick = 0;
static int s_gcore_idx = 0;
static GameEntry *focused_game_mut(void) {
    if (g_app.active_view_list.count <= 0 || g_app.selected_index >= g_app.active_view_list.count) return NULL;
    return &g_app.active_view_list.items[g_app.selected_index];
}
static bool can_override_category(const GameEntry *g) {
    return (g != NULL);
}
static bool can_uninstall_game(const GameEntry *g) {
    if (!g || g->is_cartridge) return false;
    int def_t = g->app_type_default;
    if (def_t == 0 && g->app_type != 0 && config_get_override_apptype(g->name) < 0) {
        def_t = g->app_type;
    }
    if (def_t == 42) return false;
    if (strncmp(g->name, "NPXS", 4) == 0 || strcmp(g->name, "MODFLWC01") == 0) return false;
    if (strncmp(g->game_path, "vs0:", 4) == 0 || strncmp(g->game_path, "gro0:", 5) == 0) return false;
    if (!g->game_path[0] || strlen(g->game_path) < 10) return false;
    return true;
}
static void gback(int parent);
static bool perform_uninstall_game(const GameEntry *g) {
    if (!can_uninstall_game(g)) return false;
    GameEntry copy = *g;
    int def_t = copy.app_type_default;
    if (def_t == 0 && copy.app_type != 0 && config_get_override_apptype(copy.name) < 0) {
        def_t = copy.app_type;
    }
    const char *title = copy.apptitle[0] ? copy.apptitle : copy.name;
    bool is_pkg = (strncmp(copy.game_path, "ux0:/app/", 9) == 0 ||
                   strncmp(copy.game_path, "ux0:/psm/", 9) == 0 ||
                   def_t == 0 || def_t == 1 || def_t == 39);
    char prompt[512];
    if (is_pkg) {
        char tid_chk[32] = "";
        if (strncmp(copy.game_path, "ux0:/app/", 9) == 0 || strncmp(copy.game_path, "ux0:/psm/", 9) == 0) {
            const char *s = copy.game_path + 9;
            size_t j = 0;
            while (s[j] && s[j] != '/' && j + 1 < sizeof(tid_chk)) { tid_chk[j] = s[j]; j++; }
            tid_chk[j] = '\0';
        }
        if (strlen(tid_chk) != 9) snprintf(tid_chk, sizeof(tid_chk), "%s", copy.name);
        char ep1[128], ep2[128];
        SceIoStat st;
        snprintf(ep1, sizeof(ep1), "ux0:/rePatch/%s", tid_chk);
        snprintf(ep2, sizeof(ep2), "ux0:/data/%s", tid_chk);
        bool has_extra = (def_t == 0 || sceIoGetstat(ep1, &st) >= 0 || sceIoGetstat(ep2, &st) >= 0);
        snprintf(prompt, sizeof(prompt),
                 "Uninstall \"%s\"?\n\nThis will permanently remove the game from your PS Vita.%s",
                 title,
                 has_extra ? "\n\nNote: Extra files in ux0:/data/ or ux0:/rePatch/ must be removed in VitaShell." : "");
    } else {
        snprintf(prompt, sizeof(prompt),
                 "Remove \"%s\" from ModernFlow?\n\nYour ROM files will NOT be deleted.",
                 title);
    }
    if (!input_msg_confirm(prompt)) return false;
    cancel_game_size_check();
    bool ok = false;
    int rc = 0;
    sys_lock_home_button();
    if (is_pkg) {
        char tid[32] = "";
        if (strncmp(copy.game_path, "ux0:/app/", 9) == 0) {
            const char *s = copy.game_path + 9;
            size_t j = 0;
            while (s[j] && s[j] != '/' && j + 1 < sizeof(tid)) { tid[j] = s[j]; j++; }
            tid[j] = '\0';
        } else if (strncmp(copy.game_path, "ux0:/psm/", 9) == 0) {
            const char *s = copy.game_path + 9;
            size_t j = 0;
            while (s[j] && s[j] != '/' && j + 1 < sizeof(tid)) { tid[j] = s[j]; j++; }
            tid[j] = '\0';
        }
        if (strlen(tid) != 9) snprintf(tid, sizeof(tid), "%s", copy.name);
        ok = sys_uninstall_app(tid, &rc);
    } else {
        ok = true;
    }
    sys_unlock_home_button();
    if (!ok) {
        char err[256];
        snprintf(err, sizeof(err), "Failed to uninstall \"%s\" (0x%08X).", title, (unsigned int)rc);
        input_msg_alert(err);
        return false;
    }
    cache_remove_game_everywhere(&copy);
    cache_remove_game_size(&copy);
    gback(0);
    char done[256];
    if (is_pkg) {
        snprintf(done, sizeof(done), "\"%s\" has been uninstalled.", title);
    } else {
        snprintf(done, sizeof(done), "\"%s\" has been removed from ModernFlow.\n\nYour files were kept.", title);
    }
    input_msg_alert(done);
    return true;
}
static int s_ovr_apptypes[64];
static int s_ovr_count = 0;
static void build_ovr_options(MskinDdOpt *opts, int *out_cnt) {
    int n = 0;
    s_ovr_apptypes[n] = -1;
    if (opts) snprintf(opts[n].label, 96, "%s", lang_get(LK_Default));
    n++;
    for (int sc = 1; sc < MF_MAX_CAT_DEFS && n < MSKIN_DD_MAX_OPTS; sc++) {
        const CategoryDef *cd = cat_def_by_showcat(sc);
        if (!cd || cd->app_type < 0 || cd->app_type >= 48) continue;
        s_ovr_apptypes[n] = cd->app_type;
        if (opts) snprintf(opts[n].label, 96, "%s", cat_get_label(sc));
        n++;
    }
    s_ovr_count = n;
    if (out_cnt) *out_cnt = n;
}
static const char *ovr_name(int ov_apptype) {
    if (ov_apptype < 0 || ov_apptype >= 48) return lang_get(LK_Default);
    int sc = apptype_to_showcat(ov_apptype);
    const char *lbl = cat_get_label(sc);
    return (lbl && lbl[0]) ? lbl : lang_get(LK_Default);
}
static void refresh_game_meta_cache(const GameEntry *g) {
    poll_game_size_worker(g);
    if (!g) return;
    if (strcmp(s_cached_key, g->name) == 0) return;
    snprintf(s_cached_key, sizeof(s_cached_key), "%s", g->name);
    s_cached_ver[0] = '\0';
    s_cached_size[0] = '\0';
    s_cached_pt[0] = '\0';
    s_cached_lp[0] = '\0';
    if ((g->app_type == 0 || g->app_type == 1 || g->app_type == 39) && g->game_path[0]) {
        char sfop[512];
        snprintf(sfop, sizeof(sfop), "%s/sce_sys/param.sfo", g->game_path);
        SfoInfo sfo;
        if (sys_extract_sfo(sfop, &sfo)) {
            const char *v = sfo.app_ver[0] ? sfo.app_ver : sfo.version;
            if (v && v[0]) snprintf(s_cached_ver, sizeof(s_cached_ver), "%s", v);
        }
    }
    int64_t saved_sz = cache_get_game_size(g);
    if (saved_sz > 0) {
        cache_format_size(saved_sz, s_cached_size, sizeof(s_cached_size));
    } else if (!g->is_directory && g->game_path[0]) {
        int64_t sz = sys_file_size(g->game_path);
        if (sz > 0) cache_format_size(sz, s_cached_size, sizeof(s_cached_size));
    }
    plugin_get_playtime(g->name, s_cached_pt, sizeof(s_cached_pt));
    for (int i = 0; i < g_app.recently_played.count; i++) {
        if (strcmp(g_app.recently_played.items[i].name, g->name) == 0) {
            snprintf(s_cached_lp, sizeof(s_cached_lp), "%s", (i == 0) ? "Most recent" : "Recently played");
            break;
        }
    }
}
static bool is_in_recent(const GameEntry *g) {
    if (!g) return false;
    if (g_app.current_category == 49) return true;
    for (int i = 0; i < g_app.recently_played.count; i++) {
        if (strcmp(g_app.recently_played.items[i].name, g->name) == 0) return true;
    }
    return false;
}
static void build_m20_rows(const GameEntry *g, M20Row *out, int *out_count) {
    int n = 0;
    if (!g) { *out_count = 0; return; }
    out[n].act = M20_FAV;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s",
             g->is_favourite ? lang_get(LK_Remove_from_favorites) : lang_get(LK_Add_to_favorites));
    n++;
    out[n].act = M20_COMPAT;
    out[n].compat = g->compat_status;
    snprintf(out[n].label, sizeof(out[n].label), "Compatibility:");
    n++;
    out[n].act = M20_RENAME;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Rename));
    n++;
    out[n].act = M20_HIDE;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s",
             g->is_hidden ? lang_get(LK_Unhide_game) : lang_get(LK_Hide_game));
    n++;
    out[n].act = M20_ADD_COL;
    out[n].compat = -1;
    snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Add_to_collection));
    n++;
    bool any_rem = false;
    for (int ci = 0; ci < g_app.collection_count; ci++) {
        if (cache_is_in_collection(ci, g)) { any_rem = true; break; }
    }
    if (any_rem) {
        out[n].act = M20_REM_COL;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Remove_from_collection));
        n++;
    }
    bool adr_flag = false;
    if ((g->app_type >= 1 && g->app_type <= 4) && strstr(g->game_path, "pspemu") != NULL) {
        size_t gl = strlen(g->game_path);
        bool path_is_eboot = (gl >= 9 && strcasecmp(g->game_path + gl - 9, "EBOOT.PBP") == 0);
        if (!path_is_eboot) {
            static char s_adr_path[512];
            static bool s_adr_res = false;
            if (strcmp(s_adr_path, g->game_path) != 0) {
                char ebp[544];
                snprintf(ebp, sizeof(ebp), "%s/EBOOT.PBP", g->game_path);
                s_adr_res = !sys_does_file_exist(ebp);
                snprintf(s_adr_path, sizeof(s_adr_path), "%s", g->game_path);
            }
            adr_flag = s_adr_res;
        }
    }
    if (adr_flag) {
        out[n].act = M20_ADR_OPTS;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Adrenaline_options));
        n++;
    } else if (g->app_type == 43) {
        out[n].act = M20_DSVITA;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Configure_game_in_DSVita));
        n++;
    } else if (g_app.cfg.setShowCores == 1 && cores_get_system_id_for_apptype(g->app_type) != NULL) {
        out[n].act = M20_EMU_CORE;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Emulator_core));
        n++;
    }
    if (is_in_recent(g)) {
        out[n].act = M20_REM_RECENT;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "%s", lang_get(LK_Remove_from_recently_played));
        n++;
    }
    if (can_uninstall_game(g)) {
        out[n].act = M20_UNINSTALL;
        out[n].compat = -1;
        snprintf(out[n].label, sizeof(out[n].label), "Uninstall");
        n++;
    }
    *out_count = n;
}
static void gnav(int count, int vis) {
    if (count <= 0) { s_gsel = 0; s_gscroll = 0; return; }
    if (s_gsel >= count) s_gsel = count - 1;
    if (s_gsel < 0) s_gsel = 0;
    if (input_repeated(SCE_CTRL_UP)) {
        s_gsel = (s_gsel > 0) ? s_gsel - 1 : count - 1;
        audio_play_click();
    }
    if (input_repeated(SCE_CTRL_DOWN)) {
        s_gsel = (s_gsel + 1) % count;
        audio_play_click();
    }
    if (s_gsel < s_gscroll) s_gscroll = s_gsel;
    if (s_gsel >= s_gscroll + vis) s_gscroll = s_gsel - vis + 1;
    if (s_gscroll < 0) s_gscroll = 0;
}
static void gback(int parent) {
    if (parent == 0) cancel_game_size_check();
    if (parent == 0) audio_play_deck_modal(false);
    else audio_play_click();
    g_app.show_menu = parent;
    menus_game_reset(parent);
}
void menus_game_reset(int menu_id) {
    if (s_prev_gmenu == menu_id && menu_id != 0) return;
    int prev = s_prev_gmenu;
    s_prev_gmenu = menu_id;
    s_art_pick_open = false;
    mskin_dd_close();
    mskin_reset_scroll();
    s_gsel = 0;
    s_gscroll = 0;
    s_sort_grabbed = false;
    if (menu_id == 1) {
        s_dk_behind = false;
        s_ps_behind = false;
        s_det_open_ms = sys_get_time_ms();
        s_ct_gx = -1000.0f;
        s_dk_tab_reset = true;
        bool from_opt_sub = (prev == 20 || (prev >= 21 && prev <= 23) || prev == 27);
        if (!from_opt_sub) {
            s_dk_zone = 0;
            s_dk_act_col = 0;
            s_dk_tab = 0;
            s_dk_opt_row = 0;
            s_ps_zone = 0;
            s_ps_tab = 0;
            s_ps_tab_row = 0;
            s_ps_opt_scroll = 0;
        }
        s_det_imgcat = 0;
        s_dk_art_row = 0;
        const GameEntry *g = focused_game_mut();
        if (g) config_mark_game_seen(g);
        s_det_ovr_sel = g ? config_get_override_apptype(g->name) : -1;
        s_cached_key[0] = '\0';
        refresh_game_meta_cache(g);
    } else if (menu_id == 20) {
        if (prev == 0 || prev == 1) s_m20_parent = prev;
        if (prev == 1 && (g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) s_dk_behind = true;
        if (prev == 1 && det_ps5_style()) s_ps_behind = true;
    } else if ((menu_id >= 21 && menu_id <= 23) || menu_id == 27) {
    } else {
        s_dk_behind = false;
        s_ps_behind = false;
    }
    if (menu_id == 21) {
        GameEntry *g = focused_game_mut();
        if (g) launcher_get_adrenaline_opts(g->name, &s_adr_edit);
    } else if (menu_id == 22) {
        s_col_pick_idx = (g_app.collection_count > 0) ? 1 : 0;
    } else if (menu_id == 23) {
        s_rem_col_count = 0;
        const GameEntry *g = focused_game_mut();
        for (int ci = 0; ci < g_app.collection_count && s_rem_col_count < 64; ci++) {
            if (g && cache_is_in_collection(ci, g)) s_rem_col_indices[s_rem_col_count++] = ci;
        }
        s_rem_pick_idx = 0;
    } else if (menu_id == 24) {
        if (s_edit_col_idx >= g_app.collection_count) s_edit_col_idx = 0;
    } else if (menu_id == 25) {
        int fg = g_app.cfg.filterGames;
        s_filter_pick = (fg == 1) ? 1 : (fg == 3) ? 2 : (fg == 4) ? 3 : 0;
    } else if (menu_id == 27) {
        const GameEntry *g = focused_game_mut();
        s_gcore_idx = 0;
        if (g) {
            const char *sid = cores_get_system_id_for_apptype(g->app_type);
            const char *cur_ov = cores_get_game_override(g->game_path);
            if (sid && cur_ov) {
                const char *avail[16];
                int acnt = cores_get_available(sid, avail, 16);
                for (int i = 0; i < acnt; i++) {
                    if (strcmp(avail[i], cur_ov) == 0) { s_gcore_idx = i + 1; break; }
                }
            }
        }
    }
}
static unsigned int art_dialog_contrast_fg(unsigned int bg) {
    unsigned int r = bg & 0xFFu;
    unsigned int g = (bg >> 8) & 0xFFu;
    unsigned int b = (bg >> 16) & 0xFFu;
    unsigned int lum = (r * 299u + g * 587u + b * 114u) / 1000u;
    return (lum > 145u) ? gfx_rgba(14, 18, 24, 255) : gfx_rgba(255, 255, 255, 255);
}
static int core_scope_dialog_run(void) {
    /* returns: 0 = This game only, 1 = Whole category, -1 = Cancel */
    int sel = 0;
    uint64_t open_ms = sys_get_time_ms();
    float gx = -1000.0f, gy = 0.0f, gw = 0.0f, gh = 0.0f;
    UiPopupPalette pal;
    ui_popup_palette(&pal);
    input_update(g_app.cfg.setSwap_X_O_buttons != 0);
    while (g_app.running) {
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) {
            audio_play_click();
            input_update(g_app.cfg.setSwap_X_O_buttons != 0);
            return -1;
        }
        if (input_repeated(SCE_CTRL_LEFT) || input_repeated(SCE_CTRL_RIGHT)) {
            sel = 1 - sel;
            audio_play_click();
        }
        if (input_accept_pressed()) {
            audio_play_click();
            input_update(g_app.cfg.setSwap_X_O_buttons != 0);
            return sel;
        }
        bool bar_footer = ui_modal_uses_bottom_bar();
        float mw = 480.0f, mh = UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD + UI_DIM_CTRL_H + (bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H);
        float avail_h = bar_footer ? 496.0f : 544.0f;
        float mx = (960.0f - mw) * 0.5f, my = (avail_h - mh) * 0.5f;
        float bw = 208.0f, bh = UI_DIM_CTRL_H, bgap = UI_DIM_GAP_MD;
        float bx0 = mx + UI_DIM_PAD_X;
        float bx1 = bx0 + bw + bgap;
        float by = my + UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD;
        const InputState *in = input_get();
        if (in->touch_just_released &&
            fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            if (tx < mx || tx > mx + mw || ty < my || ty > my + mh) {
                audio_play_click();
                input_update(g_app.cfg.setSwap_X_O_buttons != 0);
                return -1;
            }
            if (ty >= by && ty <= by + bh) {
                if (tx >= bx0 && tx <= bx0 + bw) {
                    audio_play_click();
                    input_update(g_app.cfg.setSwap_X_O_buttons != 0);
                    return 0;
                }
                if (tx >= bx1 && tx <= bx1 + bw) {
                    audio_play_click();
                    input_update(g_app.cfg.setSwap_X_O_buttons != 0);
                    return 1;
                }
            }
        }
        float sc = 1.0f, dy = 0.0f;
        float anim_t = ui_theme_open_anim(open_ms, &sc, &dy);
        float px = mx, py = my + dy;
        gfx_begin_frame();
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, ui_alpha_mul(pal.backdrop, anim_t));
        ui_theme_draw_modal_panel(px, py, mw, mh, &pal, anim_t);
        ui_theme_draw_modal_header(px, py, mw, "Apply Core",
                                   "Apply this core to this game only or the whole category?", &pal, anim_t);
        const char *blbls[2] = { lang_get(LK_This_game_only), lang_get(LK_Whole_category) };
        float fby = by + dy;
        for (int bi = 0; bi < 2; bi++) {
            float bx = bx0 + (float)bi * (bw + bgap);
            ui_theme_draw_item_bg(bx, fby, bw, bh, false, &pal, anim_t);
        }
        {
            float tbx = bx0 + (float)sel * (bw + bgap);
            ui_glide_rect_ex(&gx, &gy, &gw, &gh, tbx, fby, bw, bh, 26.0f);
            ui_theme_draw_focus_overlay(gx, gy, gw, gh, true, &pal, anim_t);
        }
        unsigned int foc_fg = ui_theme_focus_text_color(&pal);
        for (int bi = 0; bi < 2; bi++) {
            float bx = bx0 + (float)bi * (bw + bgap);
            bool bsel = (sel == bi);
            gfx_draw_text_center(bx + bw * 0.5f, GFX_TEXT_MID(fby + bh * 0.5f, 15), 15,
                                 ui_alpha_mul(bsel ? foc_fg : pal.ink_primary, anim_t), blbls[bi]);
        }
        vita2d_texture *ics[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
        const char *lbs[2] = { "Confirm", mskin_o_label() };
        ui_theme_draw_modal_footer(px, py, mw, mh, ics, lbs, 2, &pal, anim_t);
        gfx_end_frame();
    }
    return -1;
}
static bool art_search_dialog_run(const GameEntry *g, char *out_name, size_t name_sz, char *out_sys, size_t sys_sz) {
    if (!g || !out_name || !out_sys) return false;
    snprintf(out_name, name_sz, "%s", g->apptitle);
    int ovr = config_get_override_apptype(g->name);
    int sys_at = (ovr >= 0) ? ovr : g->app_type;
    snprintf(out_sys, sys_sz, "%s", sgdb_platform_short_name(sys_at));
    int sel = 2; /* 0 = Search Name, 1 = Game System, 2 = Search & Download */
    uint64_t open_ms = sys_get_time_ms();
    float gx = -1000.0f, gy = 0.0f, gw = 0.0f, gh = 0.0f;
    UiPopupPalette pal;
    ui_popup_palette(&pal);
    input_update(g_app.cfg.setSwap_X_O_buttons != 0);
    while (g_app.running) {
        input_update(g_app.cfg.setSwap_X_O_buttons != 0);
        if (input_cancel_pressed()) {
            audio_play_click();
            input_update(g_app.cfg.setSwap_X_O_buttons != 0);
            return false;
        }
        if (input_repeated(SCE_CTRL_UP)) {
            sel = (sel + 2) % 3;
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_DOWN)) {
            sel = (sel + 1) % 3;
            audio_play_click();
        } else if (input_accept_pressed()) {
            audio_play_click();
            if (sel == 0) {
                char tmp[128];
                snprintf(tmp, sizeof(tmp), "%s", out_name);
                if (input_ime_run(lang_get(LK_Search_Name), tmp, tmp, sizeof(tmp))) {
                    snprintf(out_name, name_sz, "%s", tmp);
                }
            } else if (sel == 1) {
                char tmp[96];
                snprintf(tmp, sizeof(tmp), "%s", out_sys);
                if (input_ime_run(lang_get(LK_Game_System), tmp, tmp, sizeof(tmp))) {
                    snprintf(out_sys, sys_sz, "%s", tmp);
                }
            } else {
                if (out_name[0]) {
                    input_update(g_app.cfg.setSwap_X_O_buttons != 0);
                    return true;
                }
            }
        }
        bool bar_footer = ui_modal_uses_bottom_bar();
        float mw = 544.0f, mh = 248.0f + UI_DIM_CTRL_H + (bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H);
        float avail_h = bar_footer ? 496.0f : 544.0f;
        float mx = (960.0f - mw) * 0.5f, my = (avail_h - mh) * 0.5f;
        float fx = mx + UI_DIM_PAD_X, fw = mw - UI_DIM_PAD_X * 2.0f, fh = UI_DIM_CTRL_H;
        float f0y = my + 92.0f;
        float f1y = my + 172.0f;
        float bw = 240.0f, bh = UI_DIM_CTRL_H;
        float bx = mx + (mw - bw) * 0.5f, by = my + 248.0f;
        const InputState *in = input_get();
        if (in->touch_just_released &&
            fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            if (tx < mx || tx > mx + mw || ty < my || ty > my + mh) {
                audio_play_click();
                input_update(g_app.cfg.setSwap_X_O_buttons != 0);
                return false;
            }
            if (tx >= fx && tx <= fx + fw && ty >= f0y && ty <= f0y + fh) {
                sel = 0;
                audio_play_click();
                char tmp[128];
                snprintf(tmp, sizeof(tmp), "%s", out_name);
                if (input_ime_run(lang_get(LK_Search_Name), tmp, tmp, sizeof(tmp))) snprintf(out_name, name_sz, "%s", tmp);
            } else if (tx >= fx && tx <= fx + fw && ty >= f1y && ty <= f1y + fh) {
                sel = 1;
                audio_play_click();
                char tmp[96];
                snprintf(tmp, sizeof(tmp), "%s", out_sys);
                if (input_ime_run(lang_get(LK_Game_System), tmp, tmp, sizeof(tmp))) snprintf(out_sys, sys_sz, "%s", tmp);
            } else if (tx >= bx && tx <= bx + bw && ty >= by && ty <= by + bh) {
                sel = 2;
                audio_play_click();
                if (out_name[0]) {
                    input_update(g_app.cfg.setSwap_X_O_buttons != 0);
                    return true;
                }
            }
        }
        float sc = 1.0f, dy = 0.0f;
        float anim_t = ui_theme_open_anim(open_ms, &sc, &dy);
        float px = mx, py = my + dy;
        float df0y = f0y + dy, df1y = f1y + dy, dby = by + dy;
        gfx_begin_frame();
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, ui_alpha_mul(pal.backdrop, anim_t));
        ui_theme_draw_modal_panel(px, py, mw, mh, &pal, anim_t);
        ui_theme_draw_modal_header(px, py, mw, lang_get(LK_Download_Artwork), NULL, &pal, anim_t);
        gfx_draw_text(fx, df0y - 20.0f, 14, ui_alpha_mul(pal.ink_muted, anim_t), lang_get(LK_Search_Name));
        ui_theme_draw_item_bg(fx, df0y, fw, fh, false, &pal, anim_t);
        gfx_draw_text(fx, df1y - 20.0f, 14, ui_alpha_mul(pal.ink_muted, anim_t), lang_get(LK_Game_System));
        ui_theme_draw_item_bg(fx, df1y, fw, fh, false, &pal, anim_t);
        ui_theme_draw_item_bg(bx, dby, bw, bh, true, &pal, anim_t);
        {
            float tx = (sel == 2) ? bx : fx;
            float ty = (sel == 0) ? df0y : (sel == 1 ? df1y : dby);
            float tw = (sel == 2) ? bw : fw;
            float th = (sel == 2) ? bh : fh;
            ui_glide_rect_ex(&gx, &gy, &gw, &gh, tx, ty, tw, th, 26.0f);
            ui_theme_draw_focus_overlay(gx, gy, gw, gh, sel == 2, &pal, anim_t);
        }
        unsigned int foc_fg = ui_theme_focus_text_color(&pal);
        gfx_draw_text_clipped(fx + 12.0f, GFX_TEXT_MID(df0y + fh * 0.5f, 15), fw - 24.0f, 15,
                              ui_alpha_mul((sel == 0) ? foc_fg : pal.ink_primary, anim_t),
                              out_name[0] ? out_name : "(empty)");
        gfx_draw_text_clipped(fx + 12.0f, GFX_TEXT_MID(df1y + fh * 0.5f, 15), fw - 24.0f, 15,
                              ui_alpha_mul((sel == 1) ? foc_fg : (out_sys[0] ? pal.ink_primary : pal.ink_muted), anim_t),
                              out_sys[0] ? out_sys : "Auto (optional, e.g. PS2, N64, PC)");
        const char *matched = sgdb_resolve_platform_fuzzy(out_sys);
        char mline[160];
        if (matched) snprintf(mline, sizeof(mline), "%s%s", lang_get(LK_Matched_prefix), matched);
        else snprintf(mline, sizeof(mline), "%sAuto", lang_get(LK_Matched_prefix));
        gfx_draw_text_clipped(fx + 4.0f, df1y + fh + 6.0f, fw - 8.0f, 12,
                              ui_alpha_mul(matched ? pal.ink_primary : pal.ink_muted, anim_t), mline);
        gfx_draw_text_center(bx + bw * 0.5f, GFX_TEXT_MID(dby + bh * 0.5f, 15), 15,
                             ui_alpha_mul((sel == 2) ? foc_fg : pal.ink_primary, anim_t), "Search & Download");
        vita2d_texture *ics[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
        const char *lbs[2] = { (sel == 2) ? "Download" : "Edit", mskin_o_label() };
        ui_theme_draw_modal_footer(px, py, mw, mh, ics, lbs, 2, &pal, anim_t);
        gfx_end_frame();
    }
    return false;
}
static void run_single_art_download(GameEntry *g, int mode) {
    if (!g) return;
    if (!net_is_wifi_enabled()) {
        ui_no_connection_popup();
        return;
    }
    int src_mask = g_app.cfg.artSourcesMask ? g_app.cfg.artSourcesMask : ART_DL_DEFAULT;
    if (mode == 0 || mode == 1 || mode == 2) {
        if (ui_pick_art_sources_popup(&src_mask) < 0) return;
        g_app.cfg.artSourcesMask = src_mask;
        config_save();
    }
    bool has_key = sgdb_has_api_key();
    if (mode != 5 && ((src_mask & ART_DL_SGDB) || mode == 3 || mode == 4) && !has_key) {
        has_key = ui_ensure_sgdb_api_key();
        if ((mode == 3 || mode == 4) && !has_key) return;
    }
    char search_name[128];
    char search_sys[96];
    if (!art_search_dialog_run(g, search_name, sizeof(search_name), search_sys, sizeof(search_sys)) || !search_name[0]) {
        return;
    }
    net_clear_last_error();
    net_clear_cancel();
    {
        bool include_cart = (mode == 5) || (mode == 0 && g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
        int eff_mask = (mode == 3 || mode == 4) ? ART_DL_SGDB
                     : ((mode == 5) ? ART_DL_LAUNCHBOX : src_mask);
        int hit_mask = 0;
        sgdb_set_platform_override(search_sys, true);
        int pr = ui_art_picker_run(g, mode, eff_mask, has_key, include_cart, search_name, &hit_mask);
        sgdb_set_platform_override(NULL, false);
        net_clear_cancel();
        if (pr < 0) return;
        if (pr > 0) {
            cache_save_all();
            if (mode == 0 || mode == 1 || mode == 2) {
                char hit_desc[192] = "";
                if (hit_mask & ART_DL_SGDB) snprintf(hit_desc + strlen(hit_desc), sizeof(hit_desc) - strlen(hit_desc), "%sSteamGridDB", hit_desc[0] ? " + " : "");
                if (hit_mask & ART_DL_HEXFLOW) snprintf(hit_desc + strlen(hit_desc), sizeof(hit_desc) - strlen(hit_desc), "%sHexFlow", hit_desc[0] ? " + " : "");
                if (hit_mask & ART_DL_LIBRETRO) snprintf(hit_desc + strlen(hit_desc), sizeof(hit_desc) - strlen(hit_desc), "%sLibretro", hit_desc[0] ? " + " : "");
                if (hit_mask & ART_DL_LAUNCHBOX) snprintf(hit_desc + strlen(hit_desc), sizeof(hit_desc) - strlen(hit_desc), "%sLaunchBox", hit_desc[0] ? " + " : "");
                char done_buf[256];
                snprintf(done_buf, sizeof(done_buf), "%s\n%s", lang_get(LK_Downloaded_art_from), hit_desc[0] ? hit_desc : "-");
                ui_themed_alert(lang_get(LK_Download_Complete), done_buf);
            } else {
                const char *done_msg = (mode == 3) ? lang_get(LK_Downloaded_logo_sgdb)
                                     : ((mode == 5) ? "Downloaded cartridge/disc art from LaunchBox."
                                                    : "Downloaded extra wallpapers from SteamGridDB.");
                ui_themed_alert(lang_get(LK_Download_Complete), done_msg);
            }
        } else {
            char uerr[220];
            net_format_user_error(uerr, sizeof(uerr));
            char msg[280];
            snprintf(msg, sizeof(msg), "%s\n%s", lang_get(LK_Download_failed_using_app), uerr);
            ui_themed_alert(lang_get(LK_Download_Failed), msg);
        }
    }
}
static void apply_category_override(GameEntry *g, int target_apptype) {
    if (!g) return;
    cache_apply_category_override(g, target_apptype);
}
static int s_dd_art_kind = 0;
static int s_dd_adr_field = 0;
static void dd_game_dl_art(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > 6) return;
    s_det_imgcat = sel - 1;
    run_single_art_download(g, s_det_imgcat);
}
static void dd_game_ovr_cat(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > s_ovr_count) return;
    int target_t = s_ovr_apptypes[sel - 1];
    s_det_ovr_sel = target_t;
    apply_category_override(g, target_t);
}
static void dd_game_compat(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > 4) return;
    int tgt = sel - 1;
    for (int k = 0; k < 4 && g->compat_status != tgt; k++) {
        config_compat_cycle(g);
    }
}
static void dd_game_cart_color(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > CART_COLOR_COUNT) return;
    config_cart_color_set(g, sel - 1);
}
static void dd_adr_opt(int sel, void *u) {
    (void)u;
    int v = sel - 1;
    if (v < 0) return;
    switch (s_dd_adr_field) {
        case 1: s_adr_edit.driver  = v % 4;  break;
        case 2: s_adr_edit.bin     = v % 4;  break;
        case 3: s_adr_edit.plugins = v % 3;  break;
        case 4: s_adr_edit.speed   = v % 15; break;
        case 5: s_adr_edit.hm      = v % 3;  break;
        case 6: s_adr_edit.nonpdrm = v % 3;  break;
        case 7: s_adr_edit.suspend = v % 2;  break;
        default: break;
    }
}
static void dd_col_pick(int sel, void *u)      { (void)u; if (sel >= 1) s_col_pick_idx = sel - 1; }
static void dd_rem_pick(int sel, void *u)      { (void)u; if (sel >= 1 && sel <= s_rem_col_count) s_rem_pick_idx = sel - 1; }
static void dd_edit_col_pick(int sel, void *u) { (void)u; if (sel >= 1 && sel <= g_app.collection_count) s_edit_col_idx = sel - 1; }
static void dd_gcore_pick(int sel, void *u)    { (void)u; if (sel >= 1) s_gcore_idx = sel - 1; }
static void dd_filter_pick(int sel, void *u) {
    (void)u;
    if (sel < 1 || sel > 4) return;
    static const int map[4] = { 0, 1, 3, 4 };
    s_filter_pick = sel - 1;
    g_app.cfg.filterGames = map[s_filter_pick];
    config_save();
    cache_rebuild_active_list();
    gback(0);
}
static void open_dl_art_dd(int menu_id, int row_idx) {
    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    MskinDdOpt opts[6];
    memset(opts, 0, sizeof(opts));
    snprintf(opts[0].label, 96, "%s", is_cart ? "All (Cover + BG + Logo + Cart)" : "All (Cover + BG + Logo)");
    snprintf(opts[1].label, 96, "%s", lang_get(LK_Download_Cover));
    snprintf(opts[2].label, 96, "%s", lang_get(LK_Download_Background));
    snprintf(opts[3].label, 96, "%s", "Download Title Logo");
    snprintf(opts[4].label, 96, "%s", "Extra Wallpapers");
    int cnt = 5;
    if (is_cart) {
        snprintf(opts[5].label, 96, "%s", "Cartridge Art (LaunchBox)");
        cnt = 6;
    }
    int cur = s_det_imgcat + 1;
    if (cur < 1 || cur > cnt) cur = 1;
    mskin_dd_open(menu_id, row_idx, opts, cnt, cur, false, true, dd_game_dl_art, NULL, NULL);
}
static const char *art_picker_src_label(int kind, int src) {
    if (src == ART_SRC_CART_LB) return "Cart / Disc (LaunchBox)";
    if (src == ART_SRC_STEAMGRID && kind != 2) return "Cover 1 (SteamGridDB)";
    if (src == ART_SRC_LIBRETRO) return "Cover (Libretro)";
    if (src == ART_SRC_HEXFLOW) return "Cover (HexFlow)";
    if (src == ART_SRC_LAUNCHBOX) return "Cover (LaunchBox)";
    if (kind == 2 && src == ART_SRC_STEAMGRID) return "SteamGridDB";
    return config_art_source_name(src);
}
static void art_picker_clamp_scroll(void) {
    const int vis = 7;
    if (s_art_pick_sel < s_art_pick_scroll) s_art_pick_scroll = s_art_pick_sel;
    if (s_art_pick_sel >= s_art_pick_scroll + vis) s_art_pick_scroll = s_art_pick_sel - vis + 1;
    if (s_art_pick_scroll < 0) s_art_pick_scroll = 0;
    if (s_art_pick_cnt > vis && s_art_pick_scroll > s_art_pick_cnt - vis) s_art_pick_scroll = s_art_pick_cnt - vis;
    if (s_art_pick_cnt <= vis) s_art_pick_scroll = 0;
}
static void open_art_src_dd(int menu_id, int row_idx, const GameEntry *g, int kind) {
    (void)menu_id;
    (void)row_idx;
    if (!g) return;
    s_dd_art_kind = kind;
    s_art_pick_kind = kind;
    s_art_pick_open = true;
    s_art_pick_open_ms = sys_get_time_ms();
    s_art_pick_gy = -1000.0f;
    s_art_pick_cnt = 0;
    s_art_pick_scroll = 0;
    int cur = config_get_art_source(g->name, kind);
    if (kind == 2) {
        static const int logo_srcs[4] = { ART_SRC_AUTO, ART_SRC_ORIGINAL, ART_SRC_STEAMGRID, ART_SRC_CUSTOM };
        for (int i = 0; i < 4; i++) {
            s_art_pick_srcs[s_art_pick_cnt] = logo_srcs[i];
            ui_resolve_art_source_preview(g, kind, logo_srcs[i], 0,
                                          s_art_pick_paths[s_art_pick_cnt], sizeof(s_art_pick_paths[0]));
            s_art_pick_cnt++;
        }
    } else {
        static const int art_srcs[20] = {
            ART_SRC_AUTO, ART_SRC_CART_LB, ART_SRC_BG_CART, ART_SRC_ORIGINAL,
            ART_SRC_STEAMGRID, ART_SRC_LIBRETRO, ART_SRC_HEXFLOW, ART_SRC_LAUNCHBOX,
            ART_SRC_SQUARE,
            ART_SRC_WIDE, ART_SRC_WIDE2, ART_SRC_WIDE3, ART_SRC_WIDE4, ART_SRC_WIDE5,
            ART_SRC_HERO, ART_SRC_HERO2, ART_SRC_HERO3, ART_SRC_HERO4, ART_SRC_HERO5,
            ART_SRC_CUSTOM
        };
        for (int i = 0; i < 20; i++) {
            int s = art_srcs[i];
            if ((s == ART_SRC_CART_LB || s == ART_SRC_BG_CART) && kind != 5) continue;
            char tmp[512] = "";
            ui_resolve_art_source_preview(g, kind, s, 0, tmp, sizeof(tmp));
            bool is_extra = (s == ART_SRC_WIDE2 || s == ART_SRC_WIDE3 || s == ART_SRC_WIDE4 || s == ART_SRC_WIDE5 ||
                             s == ART_SRC_HERO2 || s == ART_SRC_HERO3 || s == ART_SRC_HERO4 || s == ART_SRC_HERO5 ||
                             s == ART_SRC_LIBRETRO || s == ART_SRC_HEXFLOW || s == ART_SRC_LAUNCHBOX);
            if (is_extra && !tmp[0] && s != cur) continue;
            s_art_pick_srcs[s_art_pick_cnt] = s;
            snprintf(s_art_pick_paths[s_art_pick_cnt], sizeof(s_art_pick_paths[0]), "%s", tmp);
            s_art_pick_cnt++;
        }
    }
    s_art_pick_sel = 0;
    for (int i = 0; i < s_art_pick_cnt; i++) {
        if (s_art_pick_srcs[i] == cur) s_art_pick_sel = i;
        if (s_art_pick_paths[i][0]) async_tex_request(s_art_pick_paths[i]);
    }
    art_picker_clamp_scroll();
}
static bool s_art_scope_open = false;
static int  s_art_scope_sel = 0;
static int  s_art_scope_kind = 0;
static int  s_art_scope_src = 0;
static unsigned int art_scope_contrast_fg(unsigned int bg) {
    unsigned int r = bg & 0xFFu;
    unsigned int g = (bg >> 8) & 0xFFu;
    unsigned int b = (bg >> 16) & 0xFFu;
    unsigned int lum = (r * 299u + g * 587u + b * 114u) / 1000u;
    return (lum > 145u) ? gfx_rgba(14, 18, 24, 255) : gfx_rgba(255, 255, 255, 255);
}
static void art_scope_commit(const GameEntry *g, bool all_themes) {
    if (!g) return;
    if (all_themes) {
        int saved = g_app.cfg.ps5ViewStyle;
        config_art_sources_batch(true);
        for (int v = 0; v < MF_VIEW_COUNT; v++) {
            g_app.cfg.ps5ViewStyle = v;
            config_set_art_source(g->name, s_art_scope_kind, s_art_scope_src);
        }
        g_app.cfg.ps5ViewStyle = saved;
        config_art_sources_batch(false);
    } else {
        config_set_art_source(g->name, s_art_scope_kind, s_art_scope_src);
    }
    art_index_forget(g);
    ui_invalidate_art_caches();
    ui_bg_request_crossfade();
    s_art_scope_open = false;
    s_art_pick_open = false;
}
static bool art_picker_apply_source(const GameEntry *g, int kind, int src) {
    if (kind == 0 || kind == 1 || kind == 3 || kind == 4) {
        s_art_scope_open = true;
        s_art_scope_sel = 0;
        s_art_scope_kind = kind;
        s_art_scope_src = src;
        return false;
    }
    config_set_art_source(g->name, kind, src);
    return true;
}
static bool art_picker_update(GameEntry *g) {
    if (!s_art_pick_open) return false;
    if (!g) { s_art_scope_open = false; s_art_pick_open = false; return true; }
    if (s_art_scope_open) {
        if (input_cancel_pressed()) {
            audio_play_click();
            s_art_scope_open = false;
            return true;
        }
        if (input_repeated(SCE_CTRL_LEFT) || input_repeated(SCE_CTRL_RIGHT)) {
            s_art_scope_sel = 1 - s_art_scope_sel;
            audio_play_click();
            return true;
        }
        if (input_accept_pressed()) {
            audio_play_click();
            art_scope_commit(g, s_art_scope_sel == 1);
            return true;
        }
        const InputState *in = input_get();
        if (in->touch_just_released &&
            fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            bool bar_footer = ui_modal_uses_bottom_bar();
            float avail_h = bar_footer ? 496.0f : 544.0f;
            float mw = 480.0f, mh = UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD + UI_DIM_CTRL_H + (bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H);
            float mx = (960.0f - mw) * 0.5f, my = (avail_h - mh) * 0.5f;
            if (tx < mx || tx > mx + mw || ty < my || ty > my + mh) {
                audio_play_click();
                s_art_scope_open = false;
                return true;
            }
            float bw = 208.0f, bh = UI_DIM_CTRL_H, gap = UI_DIM_GAP_MD;
            float bx0 = mx + UI_DIM_PAD_X;
            float bx1 = bx0 + bw + gap;
            float by = my + UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD;
            if (ty >= by && ty <= by + bh) {
                if (tx >= bx0 && tx <= bx0 + bw) {
                    audio_play_click();
                    art_scope_commit(g, false);
                    return true;
                }
                if (tx >= bx1 && tx <= bx1 + bw) {
                    audio_play_click();
                    art_scope_commit(g, true);
                    return true;
                }
            }
        }
        return true;
    }
    if (input_cancel_pressed()) {
        audio_play_click();
        s_art_pick_open = false;
        return true;
    }
    if (input_repeated(SCE_CTRL_UP)) {
        s_art_pick_sel = (s_art_pick_sel - 1 + s_art_pick_cnt) % s_art_pick_cnt;
        art_picker_clamp_scroll();
        audio_play_click();
    } else if (input_repeated(SCE_CTRL_DOWN)) {
        s_art_pick_sel = (s_art_pick_sel + 1) % s_art_pick_cnt;
        art_picker_clamp_scroll();
        audio_play_click();
    } else if (input_accept_pressed()) {
        audio_play_click();
        bool applied = art_picker_apply_source(g, s_art_pick_kind, s_art_pick_srcs[s_art_pick_sel]);
        if (!applied) return true;
        if (s_art_pick_kind == 5) {
            CartLabelCrop c;
            config_cart_crop_get(g, &c);
            c.art_src = 0;
            config_cart_crop_set(g, &c);
        }
        art_index_forget(g);
        ui_invalidate_art_caches();
        ui_bg_request_crossfade();
        s_art_pick_open = false;
        return true;
    }
    const InputState *in = input_get();
    if (in->touch_just_released &&
        fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        float tx = (float)in->touch_x, ty = (float)in->touch_y;
        bool bar_footer = ui_modal_uses_bottom_bar();
        float mw = 824.0f, mh = bar_footer ? 412.0f : 436.0f;
        float avail_h = bar_footer ? 496.0f : 544.0f;
        float mx = (960.0f - mw) * 0.5f, my = (avail_h - mh) * 0.5f;
        if (tx < mx || tx > mx + mw || ty < my || ty > my + mh) {
            audio_play_click();
            s_art_pick_open = false;
            return true;
        }
        const int vis = 7;
        float lx = mx + UI_DIM_PAD_X, lw = 264.0f, ly = my + UI_DIM_HDR_H + UI_DIM_GAP_MD, row_h = 40.0f, gap = 6.0f;
        for (int vi = 0; vi < vis && (s_art_pick_scroll + vi) < s_art_pick_cnt; vi++) {
            int i = s_art_pick_scroll + vi;
            float ry = ly + (float)vi * (row_h + gap);
            if (tx >= lx && tx <= lx + lw && ty >= ry && ty <= ry + row_h) {
                audio_play_click();
                if (s_art_pick_sel == i) {
                    if (art_picker_apply_source(g, s_art_pick_kind, s_art_pick_srcs[i])) {
                        if (s_art_pick_kind == 5) {
                            CartLabelCrop c;
                            config_cart_crop_get(g, &c);
                            c.art_src = 0;
                            config_cart_crop_set(g, &c);
                        }
                        art_index_forget(g);
                        ui_invalidate_art_caches();
                        ui_bg_request_crossfade();
                        s_art_pick_open = false;
                    }
                } else {
                    s_art_pick_sel = i;
                    art_picker_clamp_scroll();
                }
                return true;
            }
        }
    }
    return true;
}
static void art_picker_draw(const GameEntry *g) {
    if (!s_art_pick_open || !g) return;
    UiPopupPalette pal;
    ui_popup_palette(&pal);
    float ap_sc = 1.0f, ap_dy = 0.0f;
    float ap_t = ui_theme_open_anim(s_art_pick_open_ms, &ap_sc, &ap_dy);
    gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, ui_alpha_mul(pal.backdrop, ap_t));
    bool bar_footer = ui_modal_uses_bottom_bar();
    float avail_h = bar_footer ? 496.0f : 544.0f;
    float mw = 824.0f, mh = bar_footer ? 412.0f : 436.0f;
    float mx = (960.0f - mw) * 0.5f, my = (avail_h - mh) * 0.5f + ap_dy;
    ui_theme_draw_modal_panel(mx, my, mw, mh, &pal, ap_t);
    const char *hdr = (s_art_pick_kind == 0) ? "Choose Portrait Cover"
                    : ((s_art_pick_kind == 4) ? "Choose Square Cover"
                    : ((s_art_pick_kind == 1) ? "Choose Background Asset"
                    : ((s_art_pick_kind == 3) ? "Choose Enlarged Cover"
                    : ((s_art_pick_kind == 5) ? "Choose Cart Art" : "Choose Logo Asset"))));
    int hw = gfx_text_width(hdr, 20);
    gfx_draw_text(mx + UI_DIM_PAD_X, GFX_TEXT_MID(my + UI_DIM_HDR_H * 0.5f, 20), 20, ui_alpha_mul(pal.ink_primary, ap_t), hdr);
    const char *gtitle = g->apptitle[0] ? g->apptitle : g->name;
    float gtx = mx + UI_DIM_PAD_X + (float)hw + 16.0f;
    float gtw = (mx + mw - UI_DIM_PAD_X) - gtx;
    if (gtw > 40.0f) {
        gfx_draw_text_clipped(gtx, GFX_TEXT_MID(my + UI_DIM_HDR_H * 0.5f, 15), gtw, 15, ui_alpha_mul(pal.ink_muted, ap_t), gtitle);
    }
    gfx_fill_rect(mx + UI_DIM_PAD_X, my + UI_DIM_HDR_H, mw - UI_DIM_PAD_X * 2.0f, 1.0f, ui_alpha_mul(pal.divider, ap_t));
    int cur_src = config_get_art_source(g->name, s_art_pick_kind);
    const int vis = 7;
    float lx = mx + UI_DIM_PAD_X, ly = my + UI_DIM_HDR_H + UI_DIM_GAP_MD, lw = 264.0f, row_h = 40.0f, gap = 6.0f;
    for (int vi = 0; vi < vis && (s_art_pick_scroll + vi) < s_art_pick_cnt; vi++) {
        float ry = ly + (float)vi * (row_h + gap);
        ui_theme_draw_item_bg(lx, ry, lw, row_h, false, &pal, ap_t);
    }
    if (s_art_pick_sel >= s_art_pick_scroll && s_art_pick_sel < s_art_pick_scroll + vis) {
        float tgt_ry = ly + (float)(s_art_pick_sel - s_art_pick_scroll) * (row_h + gap);
        if (s_art_pick_gy < -900.0f) s_art_pick_gy = tgt_ry;
        else {
            float d = tgt_ry - s_art_pick_gy;
            s_art_pick_gy = (fabsf(d) < 0.8f) ? tgt_ry : (s_art_pick_gy + d * ui_glide_alpha(24.0f));
        }
        ui_theme_draw_focus_overlay(lx, s_art_pick_gy, lw, row_h, false, &pal, ap_t);
    }
    unsigned int foc_fg = ui_theme_focus_text_color(&pal);
    for (int vi = 0; vi < vis && (s_art_pick_scroll + vi) < s_art_pick_cnt; vi++) {
        int i = s_art_pick_scroll + vi;
        float ry = ly + (float)vi * (row_h + gap);
        bool sel = (i == s_art_pick_sel);
        bool active = (s_art_pick_srcs[i] == cur_src);
        bool has_file = (s_art_pick_paths[i][0] != '\0');
        unsigned int fg = sel ? foc_fg : pal.ink_primary;
        unsigned int sub_c = has_file ? (sel ? ui_alpha_mul(foc_fg, 0.85f) : (pal.is_light ? gfx_rgba(24, 128, 62, 255) : gfx_rgba(125, 215, 155, 255)))
                                      : (sel ? ui_alpha_mul(foc_fg, 0.65f) : pal.ink_muted);
        gfx_draw_text_clipped(lx + 14.0f, ry + 5.0f, lw - 78.0f, 16, ui_alpha_mul(fg, ap_t),
                              art_picker_src_label(s_art_pick_kind, s_art_pick_srcs[i]));
        gfx_draw_text(lx + 14.0f, ry + 22.0f, 11, ui_alpha_mul(sub_c, ap_t), has_file ? "Available" : "Not found");
        if (active) {
            gfx_draw_text(lx + lw - 60.0f, ry + 12.0f, 13,
                          ui_alpha_mul(sel ? foc_fg : (pal.is_light ? gfx_rgba(24, 88, 178, 255) : gfx_rgba(120, 188, 255, 255)), ap_t),
                          "Active");
        }
    }
    if (s_art_pick_cnt > vis) {
        float track_h = (float)vis * row_h + (float)(vis - 1) * gap;
        float sb_h = fmaxf(28.0f, track_h * ((float)vis / (float)s_art_pick_cnt));
        float sb_y = ly + (track_h - sb_h) * ((float)s_art_pick_scroll / (float)(s_art_pick_cnt - vis));
        gfx_draw_rounded_rect(lx + lw + 6.0f, ly, 4.0f, track_h, 2.0f, ui_alpha_mul(pal.divider, ap_t));
        gfx_draw_rounded_rect(lx + lw + 6.0f, sb_y, 4.0f, sb_h, 2.0f, ui_alpha_mul(pal.ink_muted, ap_t));
    }
    float px = lx + lw + 20.0f, py = ly, pw = (mx + mw - UI_DIM_PAD_X) - px, ph = 316.0f;
    int pr = ui_concentric_radius(pal.radius, 8.0f, 4);
    ui_ps5_round_rect(px - 1.0f, py - 1.0f, px + pw + 1.0f, py + ph + 1.0f, pr + 1, ui_alpha_mul(pal.border, ap_t));
    ui_ps5_round_rect(px, py, px + pw, py + ph, pr, ui_alpha_mul(pal.is_light ? pal.surface : gfx_rgba(11, 14, 20, 255), ap_t));
    const char *pp = s_art_pick_paths[s_art_pick_sel];
    if (pp[0]) {
        vita2d_texture *ptex = async_tex_request(pp);
        if (ptex) {
            int tw = (int)vita2d_texture_get_width(ptex);
            int th = (int)vita2d_texture_get_height(ptex);
            if (tw > 0 && th > 0) {
                float box_w = pw - 24.0f, box_h = ph - 52.0f;
                float sc = fminf(box_w / (float)tw, box_h / (float)th);
                float dw = floorf((float)tw * sc + 0.5f);
                float dh = floorf((float)th * sc + 0.5f);
                float ix = floorf(px + (pw - dw) * 0.5f + 0.5f);
                float iy = floorf(py + 12.0f + (box_h - dh) * 0.5f + 0.5f);
                gfx_draw_image_scaled(ptex, ix, iy, dw, dh, gfx_rgba(255, 255, 255, 255));
                const char *fname = strrchr(pp, '/');
                fname = fname ? (fname + 1) : pp;
                char info[192];
                snprintf(info, sizeof(info), "%dx%d  |  %s", tw, th, fname);
                gfx_draw_text_clipped(px + 14.0f, py + ph - 28.0f, pw - 28.0f, 14, ui_alpha_mul(pal.ink_muted, ap_t), info);
            }
        } else {
            gfx_draw_text_center(px + pw * 0.5f, py + ph * 0.5f - 8.0f, 16, ui_alpha_mul(pal.ink_muted, ap_t), lang_get(LK_Loading_preview));
        }
    } else {
        gfx_draw_text_center(px + pw * 0.5f, py + ph * 0.5f - 8.0f, 16, ui_alpha_mul(pal.ink_muted, ap_t), lang_get(LK_No_asset_for_source));
    }
    vita2d_texture *f_ics[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
    const char *f_lbs[2] = { lang_get(LK_Apply), lang_get(LK_Cancel) };
    ui_theme_draw_modal_footer(mx, my, mw, mh, f_ics, f_lbs, 2, &pal, ap_t);
    if (s_art_scope_open) {
        static float s_sc_gx = -1000.0f, s_sc_gy = 0.0f, s_sc_gw = 0.0f, s_sc_gh = 0.0f;
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, pal.backdrop);
        float smw = 480.0f, smh = UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD + UI_DIM_CTRL_H + (bar_footer ? UI_DIM_PAD_Y : UI_DIM_FOOT_H);
        float smx = (960.0f - smw) * 0.5f, smy = (avail_h - smh) * 0.5f;
        ui_theme_draw_modal_panel(smx, smy, smw, smh, &pal, 1.0f);
        ui_theme_draw_modal_header(smx, smy, smw, "Apply Artwork",
                                   "Apply this artwork to this theme only or all themes?", &pal, 1.0f);
        const char *blbls[2] = { lang_get(LK_This_theme_only), lang_get(LK_All_themes) };
        float bw = 208.0f, bh = UI_DIM_CTRL_H, bgap = UI_DIM_GAP_MD;
        float bx0 = smx + UI_DIM_PAD_X;
        float by = smy + UI_DIM_HDR_SUB_H + UI_DIM_GAP_MD;
        for (int bi = 0; bi < 2; bi++) {
            ui_theme_draw_item_bg(bx0 + (float)bi * (bw + bgap), by, bw, bh, false, &pal, 1.0f);
        }
        ui_glide_rect_ex(&s_sc_gx, &s_sc_gy, &s_sc_gw, &s_sc_gh, bx0 + (float)s_art_scope_sel * (bw + bgap), by, bw, bh, 26.0f);
        ui_theme_draw_focus_overlay(s_sc_gx, s_sc_gy, s_sc_gw, s_sc_gh, true, &pal, 1.0f);
        for (int bi = 0; bi < 2; bi++) {
            float bx = bx0 + (float)bi * (bw + bgap);
            bool bsel = (s_art_scope_sel == bi);
            gfx_draw_text_center(bx + bw * 0.5f, GFX_TEXT_MID(by + bh * 0.5f, 15), 15,
                                 bsel ? foc_fg : pal.ink_primary, blbls[bi]);
        }
        vita2d_texture *s_ics[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
        const char *s_lbs[2] = { "Confirm", mskin_o_label() };
        ui_theme_draw_modal_footer(smx, smy, smw, smh, s_ics, s_lbs, 2, &pal, 1.0f);
    }
}
static const char *s_cat_core_avail[16];
static int s_cat_core_cnt = 0;
static char s_cat_core_sys[64] = "";
static char s_cat_core_path[512] = "";
static void dd_cat_core_pick(int sel, void *u) {
    (void)u;
    if (!s_cat_core_path[0]) return;
    if (sel == 1) {
        cores_set_game_override(s_cat_core_path, NULL);
        return;
    }
    int idx = sel - 2;
    if (idx < 0 || idx >= s_cat_core_cnt) return;
    int scope = core_scope_dialog_run();
    if (scope < 0) return;
    if (scope == 1 && s_cat_core_sys[0]) {
        cores_set_global_core(s_cat_core_sys, s_cat_core_avail[idx]);
        cores_set_game_override(s_cat_core_path, NULL);
    } else {
        cores_set_game_override(s_cat_core_path, s_cat_core_avail[idx]);
    }
}
static void open_cat_core_dd(int menu_id, int row_idx, const GameEntry *g) {
    if (!g) return;
    const char *sys_id = cores_get_system_id_for_apptype(g->app_type);
    if (!sys_id) return;
    s_cat_core_cnt = cores_get_available(sys_id, s_cat_core_avail, 16);
    if (s_cat_core_cnt <= 0) return;
    snprintf(s_cat_core_sys, sizeof(s_cat_core_sys), "%s", sys_id);
    snprintf(s_cat_core_path, sizeof(s_cat_core_path), "%s", g->game_path);
    const char *ovr = cores_get_game_override(g->game_path);
    int cur = 1;
    MskinDdOpt opts[17];
    memset(opts, 0, sizeof(opts));
    snprintf(opts[0].label, 96, "%s", lang_get(LK_Use_Global));
    for (int i = 0; i < s_cat_core_cnt && i < 16; i++) {
        cores_format_display_name(sys_id, s_cat_core_avail[i], opts[i + 1].label, 96);
        if (ovr && strcmp(ovr, s_cat_core_avail[i]) == 0) cur = i + 2;
    }
    mskin_dd_open(menu_id, row_idx, opts, s_cat_core_cnt + 1, cur, false, true, dd_cat_core_pick, NULL, NULL);
}
static void cat_core_value_str(const GameEntry *g, char *out, size_t max_len) {
    out[0] = '\0';
    if (!g) return;
    const char *sys_id = cores_get_system_id_for_apptype(g->app_type);
    if (!sys_id) return;
    const char *ovr = cores_get_game_override(g->game_path);
    const char *cur = (ovr && ovr[0]) ? ovr : cores_resolve_launch_core_id(g->app_type, g->game_path);
    const CoreDef *cd = cur ? core_find_by_id(cur) : NULL;
    snprintf(out, max_len, "%s", cd ? cd->display_name : lang_get(LK_Use_Global));
}
static void open_ovr_cat_dd(int menu_id, int row_idx, const GameEntry *g) {
    if (!g) return;
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    memset(opts, 0, sizeof(opts));
    int cnt = 0;
    build_ovr_options(opts, &cnt);
    int cur_t = config_get_override_apptype(g->name);
    int cur_1based = 1;
    for (int i = 0; i < cnt; i++) {
        if (s_ovr_apptypes[i] == cur_t) { cur_1based = i + 1; break; }
    }
    mskin_dd_open(menu_id, row_idx, opts, cnt, cur_1based, false, true, dd_game_ovr_cat, NULL, NULL);
}
static void open_compat_dd(int menu_id, int row_idx, const GameEntry *g) {
    if (!g) return;
    MskinDdOpt opts[4];
    memset(opts, 0, sizeof(opts));
    for (int i = 0; i < 4; i++) {
        snprintf(opts[i].label, 96, "%s", ui_compat_label(i));
    }
    mskin_dd_open(menu_id, row_idx, opts, 4, (g->compat_status % 4) + 1, false, true, dd_game_compat, NULL, NULL);
}
static void open_cart_color_dd(int menu_id, int row_idx, const GameEntry *g) {
    if (!g) return;
    MskinDdOpt opts[CART_COLOR_COUNT];
    memset(opts, 0, sizeof(opts));
    for (int i = 0; i < CART_COLOR_COUNT; i++) {
        snprintf(opts[i].label, 96, "%s", cart_3d_color_name(i));
        if (i > 0) {
            cart_3d_color_rgb(i, opts[i].rgb);
            opts[i].has_rgb = true;
        }
    }
    int cur = config_cart_color_get(g);
    if (cur < 0 || cur >= CART_COLOR_COUNT) cur = 0;
    mskin_dd_open(menu_id, row_idx, opts, CART_COLOR_COUNT, cur + 1, false, true, dd_game_cart_color, NULL, NULL);
}
static void open_adr_opt_dd(int row_idx) {
    static const char *speeds[15] = {
        NULL, "20/10", "50/25", "75/37", "100/50", "111/55", "122/61", "133/66",
        "166/83", "200/100", "222/111", "266/133", "288/144", "300/150", "333/166"
    };
    const char *drvs[4] = { lang_get(LK_Default), "INFERNO", "MARCH33", "NP9660" };
    const char *bins[4] = { lang_get(LK_Default), "EBOOT.BIN", "EBOOT.OLD", "BOOT.BIN" };
    const char *togs[3] = { lang_get(LK_Default), lang_get(LK_Enable), lang_get(LK_Disable) };
    MskinDdOpt opts[15];
    memset(opts, 0, sizeof(opts));
    s_dd_adr_field = row_idx;
    int cnt = 0, cur = 1;
    switch (row_idx) {
        case 1: cnt = 4; cur = (s_adr_edit.driver % 4) + 1; for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", drvs[i]); break;
        case 2: cnt = 4; cur = (s_adr_edit.bin % 4) + 1;    for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", bins[i]); break;
        case 3: cnt = 3; cur = (s_adr_edit.plugins % 3) + 1; for (int i = 0; i < 3; i++) snprintf(opts[i].label, 96, "%s", togs[i]); break;
        case 4:
            cnt = 15; cur = (s_adr_edit.speed % 15) + 1;
            for (int i = 0; i < 15; i++) snprintf(opts[i].label, 96, "%s", i == 0 ? lang_get(LK_Default) : speeds[i]);
            break;
        case 5: cnt = 3; cur = (s_adr_edit.hm % 3) + 1;      for (int i = 0; i < 3; i++) snprintf(opts[i].label, 96, "%s", togs[i]); break;
        case 6: cnt = 3; cur = (s_adr_edit.nonpdrm % 3) + 1; for (int i = 0; i < 3; i++) snprintf(opts[i].label, 96, "%s", togs[i]); break;
        case 7:
            cnt = 2; cur = (s_adr_edit.suspend ? 2 : 1);
            snprintf(opts[0].label, 96, "%s", lang_get(LK_No));
            snprintf(opts[1].label, 96, "%s", lang_get(LK_Yes));
            break;
        default: return;
    }
    mskin_dd_open(21, row_idx, opts, cnt, cur, false, true, dd_adr_opt, NULL, NULL);
}
static void exec_m20_action(GameEntry *g, M20Action act, bool from_details_tab) {
    if (!g) return;
    switch (act) {
        case M20_FAV:
            cache_toggle_favorite(g);
            break;
        case M20_COMPAT: {
            int dd_menu = from_details_tab ? 1 : 20;
            int dd_row  = from_details_tab
                        ? (det_ps5_style() ? s_ps_tab_row : s_dk_opt_row)
                        : s_gsel;
            open_compat_dd(dd_menu, dd_row, g);
            break;
        }
        case M20_CART_COLOR: {
            int dd_menu = from_details_tab ? 1 : 20;
            int dd_row  = from_details_tab
                        ? (det_ps5_style() ? s_ps_tab_row : s_dk_opt_row)
                        : s_gsel;
            open_cart_color_dd(dd_menu, dd_row, g);
            break;
        }
        case M20_RENAME: {
            char out[256]; snprintf(out, sizeof(out), "%s", g->apptitle);
            if (input_ime_run(lang_get(LK_Rename), out, out, 128) && out[0]) {
                cache_set_renamed_game(g, out);
            }
            break;
        }
        case M20_HIDE:
            cache_set_hidden_game(g, !g->is_hidden);
            cache_rebuild_all_and_favorites();
            cache_rebuild_active_list();
            gback(0);
            return;
        case M20_ADD_COL:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if ((g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) s_dk_behind = true;
            }
            g_app.show_menu = 22; menus_game_reset(22); return;
        case M20_REM_COL:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if ((g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) s_dk_behind = true;
            }
            g_app.show_menu = 23; menus_game_reset(23); return;
        case M20_ADR_OPTS:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if ((g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) s_dk_behind = true;
            }
            g_app.show_menu = 21; menus_game_reset(21); return;
        case M20_EMU_CORE:
            if (from_details_tab) {
                if (det_ps5_style()) s_ps_behind = true;
                else if ((g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) s_dk_behind = true;
            }
            g_app.show_menu = 27; menus_game_reset(27); return;
        case M20_DSVITA:
            if (sys_does_app_exist("DSVITA000")) {
                if (sys_launch_app("DSVITA000") >= 0) {
                    audio_stop_bgm();
                    sys_exit();
                }
            } else {
                input_msg_alert(lang_get(LK_Emulator_not_installed_DSVita));
            }
            break;
        case M20_REM_RECENT:
            cache_remove_from_recently_played(g);
            cache_rebuild_active_list();
            gback(0);
            return;
        case M20_UNINSTALL:
            perform_uninstall_game(g);
            return;
    }
}
static int det_build_tabs(const GameEntry *g, const char *tabs[4]) {
    int nt = 0;
    if (!g || g->app_type != 42) tabs[nt++] = "INFO";
    if (g && g->app_type != 39 && g->app_type != 41 && g->app_type != 42) tabs[nt++] = "ARTWORK";
    if (can_override_category(g)) tabs[nt++] = "CATEGORY";
    tabs[nt++] = "OPTIONS";
    return nt;
}
static const char *det_tab_label(const char *id) {
    if (!id) return "";
    if (strcmp(id, "INFO") == 0) return lang_get(LK_Info_tab);
    if (strcmp(id, "ARTWORK") == 0) return lang_get(LK_Artwork);
    if (strcmp(id, "CATEGORY") == 0) return lang_get(LK_Category);
    if (strcmp(id, "OPTIONS") == 0) return lang_get(LK_Options_tab);
    return id;
}
static void draw_ps5_opt_icon(M20Action act, float x, float y, unsigned int col, const GameEntry *g);

static void det_value(float left, float right, float y, unsigned int size, unsigned int col, const char *text) {
    char fit[192];
    gfx_fit_text(fit, sizeof(fit), text, size, right - left);
    gfx_draw_text(right - (float)gfx_text_width(fit, size), y, size, col, fit);
}

static const char *det_tab_fit(const char *label, unsigned int size, float max_w) {
    static char fit[96];
    gfx_fit_text(fit, sizeof(fit), label, size, max_w);
    return fit;
}
static float s_flix_px = 370.0f;
static float s_flix_py = 47.0f;
static const float k_flix_pw = 510.0f;
static void flix_poster_and_btns(const GameEntry *g,
                                 float *pcx, float *pcy, float *pdw, float *pdh,
                                 float *play_x, float *play_y,
                                 float *fav_x, float *fav_y,
                                 float *panel_x, float *panel_y) {
    const char *p = ui_game_cover_path(g, 0);
    const vita2d_texture *cov = p[0] ? async_tex_request(p) : NULL;
    if (!cov) cov = g_ui_assets.noimg;
    float dw = 250.0f, dh = 328.0f;
    if (cov) {
        int iw = (int)vita2d_texture_get_width(cov), ih = (int)vita2d_texture_get_height(cov);
        if (iw > 0 && ih > 0) {
            float sc = fminf(276.0f / (float)iw, 342.0f / (float)ih);
            dw = floorf((float)iw * sc + 0.5f);
            dh = floorf((float)ih * sc + 0.5f);
        }
    }
    const float col_gap = 24.0f;
    float total_w = dw + col_gap + k_flix_pw;
    float cx = floorf((960.0f - total_w) * 0.5f);
    float px_panel = cx + dw + col_gap;
    float left_h = dh + 60.0f;
    float right_h = 402.0f;
    float group_h = fmaxf(left_h, right_h);
    float top_y = floorf((496.0f - group_h) * 0.5f) + 26.0f;
    float cy = top_y + floorf((group_h - left_h) * 0.5f);
    float py_panel = top_y + floorf((group_h - right_h) * 0.5f);
    s_flix_px = px_panel;
    s_flix_py = py_panel;
    float px = cx + floorf((dw - 196.0f) * 0.5f);
    float py = cy + dh + 16.0f;
    if (pcx) *pcx = cx;
    if (pcy) *pcy = cy;
    if (pdw) *pdw = dw;
    if (pdh) *pdh = dh;
    if (play_x) *play_x = px;
    if (play_y) *play_y = py;
    if (fav_x)  *fav_x  = px_panel + k_flix_pw - 42.0f;
    if (fav_y)  *fav_y  = py_panel - 4.0f;
    if (panel_x) *panel_x = px_panel;
    if (panel_y) *panel_y = py_panel;
}
static void dk_opt_rect(int cnt, int i, float *ox, float *oy, float *ow, float *oh) {
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        int col = i & 1, row = i >> 1;
        int nrows = (cnt + 1) >> 1;
        if (nrows < 1) nrows = 1;
        float gap = 6.0f, h = floorf((236.0f - (float)(nrows - 1) * gap) / (float)nrows);
        if (h > 38.0f) h = 38.0f;
        bool last_single = ((cnt & 1) == 1 && i == cnt - 1);
        *oh = h;
        *oy = 224.0f + (float)row * (h + gap);
        if (last_single) { *ox = 354.0f; *ow = 478.0f; }
        else { *ox = (col == 0) ? 354.0f : 598.0f; *ow = 234.0f; }
        return;
    }
    bool is_flix = ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE));
    const float area_y = is_flix ? (s_flix_py + 136.0f) : 298.0f;
    const float area_h = is_flix ? 266.0f : 186.0f;
    const float gap = is_flix ? 8.0f : 5.0f;
    int rows = (cnt + 1) / 2;
    if (rows < 1) rows = 1;
    float h = (area_h - (float)(rows - 1) * gap) / (float)rows;
    if (h > 48.0f) h = 48.0f;
    if (h < 26.0f) h = 26.0f;
    float total = (float)rows * h + (float)(rows - 1) * gap;
    float y0 = area_y + floorf((area_h - total) * 0.5f);
    int col = i & 1, row = i >> 1;
    bool last_single = ((cnt & 1) == 1 && i == cnt - 1);
    *oh = floorf(h);
    *oy = y0 + (float)row * (floorf(h) + gap);
    if (is_flix) {
        if (last_single) { *ox = s_flix_px; *ow = k_flix_pw; }
        else { *ox = (col == 0) ? s_flix_px : (s_flix_px + 260.0f); *ow = 250.0f; }
    } else {
        if (last_single) { *ox = 78.0f; *ow = 804.0f; }
        else { *ox = (col == 0) ? 78.0f : 488.0f; *ow = 394.0f; }
    }
}
static void add_to_new_category(GameEntry *g) {
    char cname[64] = "";
    if (!input_ime_run(lang_get(LK_New_collection_name), "", cname, 40) || !cname[0]) return;
    int nc = cache_create_collection(cname);
    if (nc < 0) return;
    cache_add_to_collection(nc, g);
    g_app.cfg.showCollections = 1;
    config_set_collection_visible(nc, true);
    config_save_hidden_collections();
    config_save();
}
static void dd_cat_col(int sel, void *u) {
    (void)u;
    GameEntry *g = focused_game_mut();
    if (!g || sel < 1) return;
    if (sel > g_app.collection_count || sel > MSKIN_DD_MAX_OPTS - 1) { add_to_new_category(g); return; }
    cache_add_to_collection(sel - 1, g);
    char msg[96];
    snprintf(msg, sizeof(msg), "Added to %s", g_app.collections[sel - 1].display_name);
    mskin_toast_show(msg, 2000);
}
static void open_cat_col_dd(const GameEntry *g) {
    MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
    memset(opts, 0, sizeof(opts));
    int n = 0;
    for (int ci = 0; ci < g_app.collection_count && n < MSKIN_DD_MAX_OPTS - 1; ci++, n++)
        snprintf(opts[n].label, 96, "%s%s", g_app.collections[ci].display_name,
                 cache_is_in_collection(ci, g) ? "  (added)" : "");
    snprintf(opts[n].label, 96, "%s", "+ Add New");
    n++;
    mskin_dd_open(1, 1, opts, n, 1, false, true, dd_cat_col, NULL, NULL);
}
static void dk_cat_rect(int row, float *x, float *y, float *w, float *h) {
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        *x = 354.0f; *w = 478.0f; *h = 46.0f; *y = 228.0f + (float)row * 58.0f;
    } else if (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH) {
        *x = s_flix_px; *w = k_flix_pw; *h = 58.0f; *y = s_flix_py + 164.0f + (float)row * 76.0f;
    } else {
        *x = 84.0f; *w = 792.0f; *h = 52.0f; *y = 308.0f + (float)row * 60.0f;
    }
}
static struct { const vita2d_texture *src; vita2d_texture *inv; } s_crop_inv[12];
static void crop_inv_free(void) {
    bool waited = false;
    for (int i = 0; i < 12; i++) {
        if (!s_crop_inv[i].inv) continue;
        if (!waited) { vita2d_wait_rendering_done(); waited = true; }
        vita2d_free_texture(s_crop_inv[i].inv);
        s_crop_inv[i].inv = NULL; s_crop_inv[i].src = NULL;
    }
}
static vita2d_texture *crop_inv_tex(vita2d_texture *t) {
    for (int i = 0; i < 12; i++) if (s_crop_inv[i].src == t && s_crop_inv[i].inv) return s_crop_inv[i].inv;
    int w = vita2d_texture_get_width(t), h = vita2d_texture_get_height(t);
    vita2d_texture *n = vita2d_create_empty_texture(w, h);
    if (!n) return t;
    const uint8_t *a = vita2d_texture_get_datap(t); uint8_t *d = vita2d_texture_get_datap(n);
    unsigned sa = vita2d_texture_get_stride(t), sd = vita2d_texture_get_stride(n);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const uint8_t *p = a + y * sa + x * 4; uint8_t *q = d + y * sd + x * 4;
        q[0] = 255 - p[0]; q[1] = 255 - p[1]; q[2] = 255 - p[2]; q[3] = p[3];
    }
    vita2d_texture_set_filters(n, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
    for (int i = 0; i < 12; i++) if (!s_crop_inv[i].inv) { s_crop_inv[i].src = t; s_crop_inv[i].inv = n; return n; }
    vita2d_free_texture(n);
    return t;
}
static bool          s_crop_open = false;
static int           s_crop_kind = ART_CROP_CART;
static CartLabelCrop s_crop_all[ART_CROP_COUNT];
static CartLabelCrop s_crop_orig[ART_CROP_COUNT];
static float         s_crop_rx   = 0.04f;
static float         s_crop_ry   = -0.06f;
static const char *crop_kind_name(int k) {
    switch (k) {
        case ART_CROP_CART:     return "Cartridge Label";
        case ART_CROP_PORTRAIT: return "Portrait Cover";
        case ART_CROP_SQUARE:   return "Square Cover";
        case ART_CROP_ENLARGED: return "Enlarged Cover";
        case ART_CROP_BG:       return "Background";
        case ART_CROP_LOGO:     return "Title Logo";
        default:                return "Artwork";
    }
}
static const char *cart_art_src_name(int src) {
    switch (src) {
        case 1:  return "Portrait";
        case 2:  return "Cart/Disc";
        case 3:  return "Enlarged";
        default: return "Square";
    }
}
static void open_crop_modal(const GameEntry *g, int initial_kind) {
    if (!g) return;
    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    if (is_cart) {
        if (initial_kind != ART_CROP_CART && initial_kind != ART_CROP_SQUARE && initial_kind != ART_CROP_LOGO) {
            initial_kind = ART_CROP_CART;
        }
    } else if (initial_kind == ART_CROP_CART) {
        initial_kind = ART_CROP_PORTRAIT;
    }
    if (g_app.cfg.ps5ViewStyle == VIEW_PSISH && g_ui.grid_mode && initial_kind == ART_CROP_PORTRAIT) {
        initial_kind = ART_CROP_SQUARE;
    }
    if (initial_kind < 0 || initial_kind >= ART_CROP_COUNT) initial_kind = is_cart ? ART_CROP_CART : ART_CROP_PORTRAIT;
    for (int i = 0; i < ART_CROP_COUNT; i++) {
        config_art_crop_get(g, i, &s_crop_all[i]);
        s_crop_orig[i] = s_crop_all[i];
    }
    s_crop_kind = initial_kind;
    s_crop_rx = 0.04f;
    s_crop_ry = -0.06f;
    s_crop_open = true;
    s_crop_open_ms = sys_get_time_ms();
}
static void crop_step_target(int dir) {
    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    if (is_cart) {
        static const int cart_kinds[3] = { ART_CROP_CART, ART_CROP_SQUARE, ART_CROP_LOGO };
        int pos = 0;
        for (int i = 0; i < 3; i++) {
            if (cart_kinds[i] == s_crop_kind) { pos = i; break; }
        }
        s_crop_kind = cart_kinds[(pos + dir + 3) % 3];
        return;
    }
    for (int step = 0; step < ART_CROP_COUNT; step++) {
        s_crop_kind = (s_crop_kind + dir + ART_CROP_COUNT) % ART_CROP_COUNT;
        if (s_crop_kind != ART_CROP_CART) break;
    }
}
static void crop_modal_clamp(CartLabelCrop *c) {
    if (c->zoom < 0.50f) c->zoom = 0.50f;
    if (c->zoom > 4.00f) c->zoom = 4.00f;
    float lim = (s_crop_kind == ART_CROP_CART || s_crop_kind == ART_CROP_LOGO) ? 0.75f : 4.0f;
    if (c->off_x < -lim) c->off_x = -lim;
    if (c->off_x >  lim) c->off_x =  lim;
    if (c->off_y < -lim) c->off_y = -lim;
    if (c->off_y >  lim) c->off_y =  lim;
}
static void open_cart_art_dd(int menu_id, int row_idx, const GameEntry *g) {
    open_art_src_dd(menu_id, row_idx, g, 5);
}
static int s_crop_pick_kinds[ART_CROP_COUNT];
static void dd_crop_pick(int sel, void *u) {
    (void)u;
    const GameEntry *g = focused_game_mut();
    if (!g || sel < 1 || sel > ART_CROP_COUNT) return;
    open_crop_modal(g, s_crop_pick_kinds[sel - 1]);
}
static void open_crop_pick_dd(int menu_id, int row_idx) {
    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    MskinDdOpt opts[ART_CROP_COUNT];
    memset(opts, 0, sizeof(opts));
    int n = 0;
    if (is_cart) {
        s_crop_pick_kinds[n] = ART_CROP_CART;   snprintf(opts[n++].label, 96, "Cartridge Label");
        s_crop_pick_kinds[n] = ART_CROP_SQUARE; snprintf(opts[n++].label, 96, "Square Cover");
        s_crop_pick_kinds[n] = ART_CROP_LOGO;   snprintf(opts[n++].label, 96, "Title Logo");
    } else {
        s_crop_pick_kinds[n] = ART_CROP_PORTRAIT; snprintf(opts[n++].label, 96, "Portrait Cover");
        s_crop_pick_kinds[n] = ART_CROP_SQUARE;   snprintf(opts[n++].label, 96, "Square Cover");
        s_crop_pick_kinds[n] = ART_CROP_ENLARGED; snprintf(opts[n++].label, 96, "Enlarged Cover");
        s_crop_pick_kinds[n] = ART_CROP_BG;       snprintf(opts[n++].label, 96, "Background");
        s_crop_pick_kinds[n] = ART_CROP_LOGO;     snprintf(opts[n++].label, 96, "Title Logo");
    }
    mskin_dd_open(menu_id, row_idx, opts, n, 1, false, true, dd_crop_pick, NULL, NULL);
}
static void clamp_crop_pan_for_aspect(const vita2d_texture *tex, float target_w, float target_h, CartLabelCrop *ce) {
    if (!tex || !ce || target_w <= 0.0f || target_h <= 0.0f) return;
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    float sw, sh;
    if (ce->fit_fill) {
        sw = (float)iw;
        sh = (float)ih;
    } else {
        float s0 = fmaxf(target_w / (float)iw, target_h / (float)ih);
        sw = target_w / s0;
        sh = target_h / s0;
    }
    float z = (ce->zoom > 0.05f) ? ce->zoom : 1.0f;
    float nsw = fminf((float)iw, sw / z);
    float nsh = fminf((float)ih, sh / z);
    float max_ox = (sw > 0.0f) ? fmaxf(0.0f, ((float)iw - nsw) * 0.5f / sw) : 0.0f;
    float max_oy = (sh > 0.0f) ? fmaxf(0.0f, ((float)ih - nsh) * 0.5f / sh) : 0.0f;
    if (ce->off_x < -max_ox) ce->off_x = -max_ox;
    if (ce->off_x >  max_ox) ce->off_x =  max_ox;
    if (ce->off_y < -max_oy) ce->off_y = -max_oy;
    if (ce->off_y >  max_oy) ce->off_y =  max_oy;
}
static void draw_crop_box_preview(const vita2d_texture *tex, float px, float py, float pw, float ph,
                                  float aspect_w, float aspect_h, const CartLabelCrop *ce,
                                  unsigned int card_bd, unsigned int btn_bg, unsigned int acc_bg,
                                  const char *empty_msg, unsigned int fg_dim) {
    ui_ps5_round_rect(px - 2.0f, py - 2.0f, px + pw + 2.0f, py + ph + 2.0f, 12, card_bd);
    ui_ps5_round_rect(px, py, px + pw, py + ph, 10, btn_bg);
    if (!tex) {
        if (empty_msg && empty_msg[0]) {
            gfx_draw_text_center(px + pw * 0.5f, GFX_TEXT_MID(py + ph * 0.5f, 16), 16, fg_dim, empty_msg);
        }
        return;
    }
    int iw = (int)vita2d_texture_get_width(tex);
    int ih = (int)vita2d_texture_get_height(tex);
    if (iw <= 0 || ih <= 0) return;
    float sc = fminf(pw / (float)iw, ph / (float)ih);
    float dw = (float)iw * sc, dh = (float)ih * sc;
    float dx = px + (pw - dw) * 0.5f;
    float dy = py + (ph - dh) * 0.5f;
    gfx_draw_image_scaled(tex, dx, dy, dw, dh, 0xFFFFFFFF);
    float sx, sy, sw, sh;
    if (ce && ce->fit_fill) {
        sx = 0.0f;
        sy = 0.0f;
        sw = (float)iw;
        sh = (float)ih;
    } else {
        float s0 = fmaxf(aspect_w / (float)iw, aspect_h / (float)ih);
        sw = aspect_w / s0;
        sh = aspect_h / s0;
        sx = ((float)iw - sw) * 0.5f;
        sy = ((float)ih - sh) * 0.5f;
    }
    ui_apply_uv_crop(iw, ih, ce, &sx, &sy, &sw, &sh);
    float cx = dx + sx * sc, cy = dy + sy * sc, cw = sw * sc, ch = sh * sc;
    unsigned int shade = gfx_rgba(0, 0, 0, 150);
    if (cy > dy) gfx_fill_rect(dx, dy, dw, cy - dy, shade);
    if (cy + ch < dy + dh) gfx_fill_rect(dx, cy + ch, dw, (dy + dh) - (cy + ch), shade);
    if (cx > dx) gfx_fill_rect(dx, cy, cx - dx, ch, shade);
    if (cx + cw < dx + dw) gfx_fill_rect(cx + cw, cy, (dx + dw) - (cx + cw), ch, shade);
    gfx_fill_rect(cx, cy, cw, 2.0f, acc_bg);
    gfx_fill_rect(cx, cy + ch - 2.0f, cw, 2.0f, acc_bg);
    gfx_fill_rect(cx, cy, 2.0f, ch, acc_bg);
    gfx_fill_rect(cx + cw - 2.0f, cy, 2.0f, ch, acc_bg);
}
static void crop_modal_update(GameEntry *g) {
    const InputState *in = input_get();
    CartLabelCrop *ce = &s_crop_all[s_crop_kind];
    if (input_cancel_pressed()) {
        for (int i = 0; i < ART_CROP_COUNT; i++) s_crop_all[i] = s_crop_orig[i];
        s_crop_open = false; crop_inv_free();
        audio_play_click();
        return;
    }
    if (input_accept_pressed()) {
        for (int i = 0; i < ART_CROP_COUNT; i++) {
            if (memcmp(&s_crop_all[i], &s_crop_orig[i], sizeof(CartLabelCrop)) != 0) {
                config_art_crop_set(g, i, &s_crop_all[i]);
            }
        }
        s_crop_open = false; crop_inv_free();
        audio_play_click();
        return;
    }
    if (input_pressed(SCE_CTRL_SELECT)) {
        crop_step_target(1);
        audio_play_click();
        return;
    }
    if (input_pressed(SCE_CTRL_START) && s_crop_kind == ART_CROP_CART) {
        static const int cart_cycle[6] = { ART_SRC_AUTO, ART_SRC_CART_LB, ART_SRC_SQUARE, ART_SRC_ORIGINAL, ART_SRC_WIDE, ART_SRC_CUSTOM };
        int cur = config_get_art_source(g->name, 5), nxt = cart_cycle[0];
        for (int i = 0; i < 6; i++) { if (cart_cycle[i] == cur) { nxt = cart_cycle[(i + 1) % 6]; break; } }
        config_set_art_source(g->name, 5, nxt);
        ce->art_src = 0;
        art_index_forget(g);
        ui_invalidate_art_caches();
        audio_play_click();
        if (nxt == ART_SRC_CART_LB && !ui_game_cart_art_path(g)[0]) run_single_art_download(g, 5);
    }
    if (input_pressed(SCE_CTRL_SQUARE)) {
        ce->fit_fill = ce->fit_fill ? 0 : 1;
        audio_play_click();
    }
    if (input_pressed(SCE_CTRL_TRIANGLE)) {
        uint8_t keep_src = ce->art_src;
        *ce = (CartLabelCrop){ 1.0f, 0.0f, 0.0f, 0, keep_src };
        audio_play_click();
    }
    float pan_dir = (s_crop_kind == ART_CROP_CART || s_crop_kind == ART_CROP_LOGO) ? -1.0f : 1.0f;
    float px_step = 0.0025f / (ce->zoom > 0.25f ? ce->zoom : 1.0f);
    if (input_repeated(SCE_CTRL_LEFT))  ce->off_x -= px_step * pan_dir;
    if (input_repeated(SCE_CTRL_RIGHT)) ce->off_x += px_step * pan_dir;
    if (input_repeated(SCE_CTRL_UP))    ce->off_y -= px_step * pan_dir;
    if (input_repeated(SCE_CTRL_DOWN))  ce->off_y += px_step * pan_dir;
    float stick_step = 0.0018f / (ce->zoom > 0.25f ? ce->zoom : 1.0f);
    if (abs((int)in->lx) > 28) ce->off_x += ((float)in->lx / 128.0f) * stick_step * pan_dir;
    if (abs((int)in->ly) > 28) ce->off_y += ((float)in->ly / 128.0f) * stick_step * pan_dir;
    static int s_l_hold = 0, s_r_hold = 0;
    if (input_held(SCE_CTRL_LTRIGGER) && input_held(SCE_CTRL_RTRIGGER)) {
        ce->off_x = 0.0f;
        ce->off_y = 0.0f;
        s_l_hold = 0;
        s_r_hold = 0;
    } else {
        if (input_pressed(SCE_CTRL_LTRIGGER)) { ce->zoom -= 0.01f; s_l_hold = 1; }
        else if (input_held(SCE_CTRL_LTRIGGER)) {
            s_l_hold++;
            if (s_l_hold > 32) ce->zoom -= 0.02f;
            else if (s_l_hold > 12 && (s_l_hold & 1) == 0) ce->zoom -= 0.01f;
        } else { s_l_hold = 0; }
        if (input_pressed(SCE_CTRL_RTRIGGER)) { ce->zoom += 0.01f; s_r_hold = 1; }
        else if (input_held(SCE_CTRL_RTRIGGER)) {
            s_r_hold++;
            if (s_r_hold > 32) ce->zoom += 0.02f;
            else if (s_r_hold > 12 && (s_r_hold & 1) == 0) ce->zoom += 0.01f;
        } else { s_r_hold = 0; }
    }
    if (abs((int)in->rx) > 24 || abs((int)in->ry) > 24) {
        if (abs((int)in->rx) > 24) s_crop_ry += ((float)in->rx / 128.0f) * 0.06f;
        if (abs((int)in->ry) > 24) s_crop_rx += ((float)in->ry / 128.0f) * 0.05f;
        if (s_crop_rx >  0.85f) s_crop_rx =  0.85f;
        if (s_crop_rx < -0.85f) s_crop_rx = -0.85f;
    } else {
        s_crop_rx += (0.04f - s_crop_rx) * 0.12f;
        s_crop_ry += (-0.06f - s_crop_ry) * 0.12f;
    }
    static bool s_prev_td = false;
    static int s_prev_tx = 0, s_prev_ty = 0;
    if (in->touch_down && in->touch_start_x < 500) {
        if (s_prev_td) {
            float dx = (float)(in->touch_x - s_prev_tx);
            float dy = (float)(in->touch_y - s_prev_ty);
            if (fabsf(dx) > 0.5f || fabsf(dy) > 0.5f) {
                float tscale = 0.0032f / (ce->zoom > 0.25f ? ce->zoom : 1.0f);
                ce->off_x += dx * tscale * pan_dir;
                ce->off_y += dy * tscale * pan_dir;
            }
        }
        s_prev_tx = in->touch_x;
        s_prev_ty = in->touch_y;
        s_prev_td = true;
    } else {
        s_prev_td = false;
    }
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        float tx = (float)in->touch_x, ty = (float)in->touch_y;
        if (tx >= 540.0f && tx <= 892.0f && ty >= 106.0f && ty <= 144.0f) {
            crop_step_target(1);
            audio_play_click();
        } else if (s_crop_kind == ART_CROP_CART && tx >= 540.0f && tx <= 740.0f && ty >= 154.0f && ty <= 192.0f) {
            static const int cart_cycle[6] = { ART_SRC_AUTO, ART_SRC_CART_LB, ART_SRC_SQUARE, ART_SRC_ORIGINAL, ART_SRC_WIDE, ART_SRC_CUSTOM };
            int cur = config_get_art_source(g->name, 5), nxt = cart_cycle[0];
            for (int i = 0; i < 6; i++) { if (cart_cycle[i] == cur) { nxt = cart_cycle[(i + 1) % 6]; break; } }
            config_set_art_source(g->name, 5, nxt);
            ce->art_src = 0;
            art_index_forget(g);
            ui_invalidate_art_caches();
            audio_play_click();
        } else if (s_crop_kind == ART_CROP_CART && tx >= 750.0f && tx <= 892.0f && ty >= 154.0f && ty <= 192.0f) {
            audio_play_click();
            run_single_art_download(g, 5);
        } else if (tx >= 540.0f && tx <= 892.0f && ty >= 204.0f && ty <= 242.0f) {
            ce->fit_fill = ce->fit_fill ? 0 : 1;
            audio_play_click();
        } else if (tx >= 540.0f && tx <= 606.0f && ty >= 282.0f && ty <= 322.0f) {
            ce->zoom -= 0.01f;
            audio_play_click();
        } else if (tx >= 826.0f && tx <= 892.0f && ty >= 282.0f && ty <= 322.0f) {
            ce->zoom += 0.01f;
            audio_play_click();
        } else if (tx >= 760.0f && tx <= 892.0f && ty >= 334.0f && ty <= 370.0f) {
            ce->off_x = 0.0f;
            ce->off_y = 0.0f;
            audio_play_click();
        } else if (tx >= 540.0f && tx <= 648.0f && ty >= 410.0f && ty <= 452.0f) {
            uint8_t keep_src = ce->art_src;
            *ce = (CartLabelCrop){ 1.0f, 0.0f, 0.0f, 0, keep_src };
            audio_play_click();
        } else if (tx >= 660.0f && tx <= 770.0f && ty >= 410.0f && ty <= 452.0f) {
            for (int i = 0; i < ART_CROP_COUNT; i++) s_crop_all[i] = s_crop_orig[i];
            s_crop_open = false; crop_inv_free();
            audio_play_click();
            return;
        } else if (tx >= 782.0f && tx <= 892.0f && ty >= 410.0f && ty <= 452.0f) {
            for (int i = 0; i < ART_CROP_COUNT; i++) {
                if (memcmp(&s_crop_all[i], &s_crop_orig[i], sizeof(CartLabelCrop)) != 0) {
                    config_art_crop_set(g, i, &s_crop_all[i]);
                }
            }
            s_crop_open = false; crop_inv_free();
            audio_play_click();
            return;
        }
    }
    crop_modal_clamp(ce);
    if (g && s_crop_kind != ART_CROP_CART && s_crop_kind != ART_CROP_LOGO) {
        char pbuf[512] = "";
        const char *cp = NULL;
        float tw = 1.0f, th = 1.0f;
        if (s_crop_kind == ART_CROP_PORTRAIT) {
            cp = ui_game_cover_path(g, 1);
            tw = 2.0f; th = 3.0f;
        } else if (s_crop_kind == ART_CROP_SQUARE) {
            cp = ui_game_cover_path(g, 2);
            tw = 1.0f; th = 1.0f;
        } else if (s_crop_kind == ART_CROP_ENLARGED) {
            cp = ui_get_deckish_enlarged_path(g);
            if (!cp || !cp[0]) cp = ui_game_cover_path(g, 2);
            tw = 380.0f; th = 214.0f;
        } else if (s_crop_kind == ART_CROP_BG) {
            cp = ui_resolve_game_bg_path(g, pbuf, sizeof(pbuf));
            tw = 960.0f; th = 544.0f;
        }
        const vita2d_texture *tex = (cp && cp[0]) ? async_tex_get_cached(cp) : NULL;
        if (tex) clamp_crop_pan_for_aspect(tex, tw, th, ce);
    }
}
static void crop_draw_btn(vita2d_texture *ic, float x, float y, float h, unsigned int tint) {
    if (!ic) return;
    if ((((tint & 0xFF) + ((tint >> 8) & 0xFF) + ((tint >> 16) & 0xFF)) / 3) < 128) { ic = crop_inv_tex(ic); tint = 0xFFFFFFFFu; }
    float iw = (float)vita2d_texture_get_width(ic);
    float ih = (float)vita2d_texture_get_height(ic);
    if (iw <= 0.0f || ih <= 0.0f) { gfx_draw_image_scaled(ic, x, y, h, h, tint); return; }
    float dw = iw * (h / ih);
    gfx_draw_image_scaled(ic, x, y, dw, h, tint);
}
static void crop_modal_draw(const GameEntry *g) {
    int st = g_app.cfg.ps5ViewStyle;
    bool is_cart = (st == VIEW_CARTRIDGE);
    bool is_flix = (st == VIEW_FLIXISH);
    bool is_ns   = (st == VIEW_NSWISH);
    bool is_dk   = (st == VIEW_DECKISH);
    CartThemePalette pal; ui_cart_palette(&pal);
    unsigned int dim     = is_cart ? pal.backdrop : gfx_rgba(8, 10, 14, 218);
    unsigned int card_bg = is_cart ? pal.surface_bg : gfx_rgba(24, 28, 36, 248);
    unsigned int card_bd = is_cart ? pal.surface_border : gfx_rgba(255, 255, 255, 42);
    unsigned int btn_bg  = is_cart ? pal.surface_alt : gfx_rgba(44, 50, 62, 255);
    unsigned int fg      = is_cart ? pal.ink_primary : gfx_rgba(244, 246, 250, 255);
    unsigned int fg_dim  = is_cart ? pal.ink_muted : gfx_rgba(164, 174, 190, 255);
    unsigned int acc_bg  = is_cart ? pal.pill_bg
                         : is_flix ? ui_steam_accent(255)
                         : is_ns   ? gfx_rgba(0, 255, 197, 255)
                         : gfx_rgba(64, 144, 246, 255);
    unsigned int acc_fg  = is_cart ? pal.pill_text : (is_ns ? gfx_rgba(20, 24, 28, 255) : gfx_rgba(255, 255, 255, 255));
    gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, dim);
    const CartLabelCrop *ce = &s_crop_all[s_crop_kind];
    if (g) {
        if (s_crop_kind == ART_CROP_CART) {
            const char *cov_p = ui_game_cart_label_path(g, ce);
            const vita2d_texture *cov = cov_p[0] ? async_tex_request(cov_p) : NULL;
            if (!cov) cov = g_ui_assets.noimg;
            float bx, by, bw, bh, shell_rgba[4];
            bool is_foil = false;
            cart_3d_default_style(g->app_type, g, shell_rgba, &is_foil);
            CartMeshId mid = cart_3d_mesh_for_apptype(g->app_type);
            cart_3d_draw_ex(mid, cov, 270.0f, 258.0f, 320.0f, s_crop_rx, s_crop_ry, 0.0f,
                            shell_rgba, is_foil, 1.0f, ce, &bx, &by, &bw, &bh);
        } else if (s_crop_kind == ART_CROP_PORTRAIT) {
            const char *cp = ui_game_cover_path(g, 1);
            const vita2d_texture *tex = (cp && cp[0]) ? async_tex_request(cp) : NULL;
            if (!tex) tex = g_ui_assets.noimg;
            draw_crop_box_preview(tex, 70.0f, 78.0f, 400.0f, 360.0f, 2.0f, 3.0f, ce,
                                  card_bd, btn_bg, acc_bg, NULL, fg_dim);
        } else if (s_crop_kind == ART_CROP_SQUARE) {
            const char *cp = ui_game_cover_path(g, 2);
            const vita2d_texture *tex = (cp && cp[0]) ? async_tex_request(cp) : NULL;
            if (!tex) tex = g_ui_assets.noimg;
            draw_crop_box_preview(tex, 70.0f, 78.0f, 400.0f, 360.0f, 1.0f, 1.0f, ce,
                                  card_bd, btn_bg, acc_bg, NULL, fg_dim);
        } else if (s_crop_kind == ART_CROP_ENLARGED) {
            const char *wp = ui_get_deckish_enlarged_path(g);
            if (!wp || !wp[0]) wp = ui_game_cover_path(g, 2);
            const vita2d_texture *tex = (wp && wp[0]) ? async_tex_request(wp) : NULL;
            if (!tex) tex = g_ui_assets.noimg;
            draw_crop_box_preview(tex, 80.0f, 152.0f, 380.0f, 214.0f, 380.0f, 214.0f, ce,
                                  card_bd, btn_bg, acc_bg, NULL, fg_dim);
        } else if (s_crop_kind == ART_CROP_BG) {
            char bgbuf[512] = "";
            const char *bp = ui_resolve_game_bg_path(g, bgbuf, sizeof(bgbuf));
            const vita2d_texture *tex = (bp && bp[0]) ? async_tex_request(bp) : NULL;
            draw_crop_box_preview(tex, 70.0f, 148.0f, 400.0f, 226.0f, 960.0f, 544.0f, ce,
                                  card_bd, btn_bg, acc_bg, lang_get(LK_No_Background), fg_dim);
        } else {
            char lbuf[512] = "";
            const char *lp = ui_resolve_game_logo_path(g, lbuf, sizeof(lbuf));
            const vita2d_texture *tex = (lp && lp[0]) ? async_tex_request(lp) : NULL;
            float px = 80.0f, py = 172.0f, pw = 380.0f, ph = 180.0f;
            ui_ps5_round_rect(px - 2.0f, py - 2.0f, px + pw + 2.0f, py + ph + 2.0f, 12, card_bd);
            ui_ps5_round_rect(px, py, px + pw, py + ph, 10, btn_bg);
            if (tex) ui_draw_cropped_tex(tex, px + 16.0f, py + 16.0f, pw - 32.0f, ph - 32.0f, ce, 0xFFFFFFFF);
            else gfx_draw_text(px + 140.0f, py + 82.0f, 16, fg_dim, lang_get(LK_No_Logo));
        }
    }
    int cr_card = (st == VIEW_XISH) ? 0
                : (st == VIEW_NSWISH) ? 2
                : (st == VIEW_CARTRIDGE) ? 22
                : (st == VIEW_DECKISH) ? 6
                : (st == VIEW_FLIXISH) ? 10 : 16;
    ui_ps5_round_rect(516.0f, 52.0f, 916.0f, 474.0f, cr_card + 1, card_bd);
    ui_ps5_round_rect(517.0f, 53.0f, 915.0f, 473.0f, cr_card, card_bg);
    gfx_draw_text(540.0f, 70.0f, 20, fg, lang_get(LK_Crop_Adjust_Art));
    ui_ps5_round_rect(540.0f, 106.0f, 892.0f, 144.0f, 10, btn_bg);
    gfx_draw_text_clipped(556.0f, 117.0f, 260.0f, 15, fg, crop_kind_name(s_crop_kind));
    crop_draw_btn(g_ui_assets.btn_select, 830.0f, 115.0f, 20.0f, fg);
    if (s_crop_kind == ART_CROP_CART) {
        ui_ps5_round_rect(540.0f, 154.0f, 740.0f, 192.0f, 10, btn_bg);
        char sbuf[64];
        int csrc = g ? config_get_art_source(g->name, 5) : ART_SRC_AUTO;
        const char *sname = (csrc == ART_SRC_AUTO && ce->art_src != 0) ? cart_art_src_name(ce->art_src) : art_picker_src_label(5, csrc);
        snprintf(sbuf, sizeof(sbuf), "Art: %s", sname);
        gfx_draw_text_clipped(552.0f, 165.0f, 134.0f, 14, fg, sbuf);
        crop_draw_btn(g_ui_assets.btn_start, 686.0f, 163.0f, 20.0f, fg);
        ui_ps5_round_rect(750.0f, 154.0f, 892.0f, 192.0f, 10, acc_bg);
        gfx_draw_text_clipped(764.0f, 165.0f, 116.0f, 14, acc_fg, "DL Cart/Disc");
    } else {
        gfx_draw_text(540.0f, 166.0f, 13, fg_dim, "Applies to all views using this artwork.");
    }
    ui_ps5_round_rect(540.0f, 204.0f, 892.0f, 242.0f, 10, card_bd);
    ui_ps5_round_rect(541.0f, 205.0f, 891.0f, 241.0f, 9, btn_bg);
    const char *fit_lbl = (s_crop_kind == ART_CROP_CART)
                        ? (ce->fit_fill ? "Fit: Auto-Fill (No Stretch)" : "Fit: Stretch (Default)")
                        : (ce->fit_fill ? "Fit: Stretch to Fill" : "Fit: Auto-Fill (Default)");
    gfx_draw_text(556.0f, 215.0f, 15, fg, fit_lbl);
    crop_draw_btn(g_ui_assets.btn_square, 858.0f, 213.0f, 20.0f, fg);
    char zbuf[64];
    snprintf(zbuf, sizeof(zbuf), "Zoom: %d%%", (int)(ce->zoom * 100.0f + 0.5f));
    gfx_draw_text(540.0f, 256.0f, 15, fg, zbuf);
    crop_draw_btn(g_ui_assets.btn_l, 816.0f, 254.0f, 20.0f, fg);
    crop_draw_btn(g_ui_assets.btn_r, 854.0f, 254.0f, 20.0f, fg);
    ui_ps5_round_rect(540.0f, 282.0f, 606.0f, 322.0f, 10, btn_bg);
    gfx_draw_text(566.0f, 291.0f, 18, fg, "-");
    ui_ps5_round_rect(826.0f, 282.0f, 892.0f, 322.0f, 10, btn_bg);
    gfx_draw_text(852.0f, 291.0f, 18, fg, "+");
    float bar_x = 618.0f, bar_w = 196.0f, bar_y = 299.0f;
    ui_ps5_round_rect(bar_x, bar_y, bar_x + bar_w, bar_y + 6.0f, 3, card_bd);
    float zt = (ce->zoom - 0.50f) / 3.50f;
    if (zt < 0.0f) zt = 0.0f;
    if (zt > 1.0f) zt = 1.0f;
    ui_ps5_round_rect(bar_x, bar_y, bar_x + bar_w * zt, bar_y + 6.0f, 3, acc_bg);
    char pbuf[96];
    snprintf(pbuf, sizeof(pbuf), "Pos: %+.2f, %+.2f", ce->off_x, ce->off_y);
    gfx_draw_text(540.0f, 342.0f, 15, fg, pbuf);
    ui_ps5_round_rect(748.0f, 334.0f, 892.0f, 370.0f, 10, btn_bg);
    gfx_draw_text(762.0f, 343.0f, 14, fg, "Center");
    crop_draw_btn(g_ui_assets.btn_l, 822.0f, 343.0f, 18.0f, fg);
    crop_draw_btn(g_ui_assets.btn_r, 856.0f, 343.0f, 18.0f, fg);
    gfx_draw_text(540.0f, 378.0f, 12, fg_dim,
                  (s_crop_kind == ART_CROP_CART)
                  ? "D-Pad / L-Stick: Pan  |  R-Stick: Tilt"
                  : "D-Pad / L-Stick / Touch: Pan");
    ui_ps5_round_rect(540.0f, 410.0f, 648.0f, 452.0f, 12, btn_bg);
    crop_draw_btn(g_ui_assets.btn_triangle, 552.0f, 421.0f, 18.0f, fg);
    gfx_draw_text(576.0f, 422.0f, 15, fg, "Reset");
    ui_ps5_round_rect(660.0f, 410.0f, 770.0f, 452.0f, 12, btn_bg);
    crop_draw_btn(g_ui_assets.btn_o, 672.0f, 421.0f, 18.0f, fg);
    gfx_draw_text(696.0f, 422.0f, 15, fg, "Cancel");
    ui_ps5_round_rect(782.0f, 410.0f, 892.0f, 452.0f, 12, acc_bg);
    crop_draw_btn(g_ui_assets.btn_x, 796.0f, 421.0f, 18.0f, acc_fg);
    gfx_draw_text(820.0f, 422.0f, 15, acc_fg, "Save");
    if (is_cart) {
        MskinFooterItem fitems[4] = {
            { g_ui_assets.btn_o, "Cancel" },
            { g_ui_assets.btn_x, "Save" },
            { g_ui_assets.btn_square, "Fit" },
            { g_ui_assets.btn_triangle, "Reset" }
        };
        float xr = 924.0f;
        for (int i = 0; i < 4; i++) {
            float tw = (float)gfx_text_width(fitems[i].label, 18);
            float tx = xr - tw;
            gfx_draw_text(tx, 509.0f, 18, pal.ink_primary, fitems[i].label);
            float iw = 18.0f;
            if (fitems[i].icon) {
                float tex_w = (float)vita2d_texture_get_width(fitems[i].icon);
                float tex_h = (float)vita2d_texture_get_height(fitems[i].icon);
                iw = (tex_w > 0.0f && tex_h > 0.0f) ? tex_w * (18.0f / tex_h) : 18.0f;
                crop_draw_btn(fitems[i].icon, tx - 6.0f - iw, 510.0f, 18.0f, pal.ink_primary);
            }
            xr = tx - 6.0f - iw - 28.0f;
        }
    } else {
        MskinFooterItem fitems[4] = {
            { g_ui_assets.btn_o, "Cancel" },
            { g_ui_assets.btn_x, "Save" },
            { g_ui_assets.btn_square, "Fit" },
            { g_ui_assets.btn_triangle, "Reset" }
        };
        mskin_draw_footer_hints(fitems, 4, is_dk);
    }
}
static void dk_art_rect(int i, float *x, float *y, float *w, float *h) {
    int col = i & 1, row = i >> 1;
    if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
        *w = 234.0f; *h = 44.0f;
        *x = (col == 0) ? 354.0f : 598.0f;
        *y = 228.0f + (float)row * 54.0f;
    } else if (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH) {
        *w = 248.0f; *h = 46.0f;
        *x = (col == 0) ? s_flix_px : (s_flix_px + 262.0f);
        *y = s_flix_py + 154.0f + (float)row * 64.0f;
    } else {
        *w = 388.0f; *h = 34.0f;
        *x = (col == 0) ? 84.0f : 488.0f;
        *y = 314.0f + (float)row * 42.0f;
    }
}
static void ct_btn(float x, float y, float w, float h, bool sel, unsigned int sel_col) {
    CartThemePalette p; ui_cart_palette(&p);
    ui_ps5_round_rect(x, y, x + w, y + h, (int)(h * 0.5f), sel ? sel_col : p.surface_border);
    if (!sel) ui_ps5_round_rect(x + 1.0f, y + 1.0f, x + w - 1.0f, y + h - 1.0f, (int)(h * 0.5f) - 1, p.surface_alt);
}
static void ct_glide(float x, float y, float w, float h, unsigned int col) {
    ui_glide_rect_ex(&s_ct_gx, &s_ct_gy, &s_ct_gw, &s_ct_gh, x, y, w, h, 24.0f);
    ui_ps5_round_rect(s_ct_gx, s_ct_gy, s_ct_gx + s_ct_gw, s_ct_gy + s_ct_gh, (int)(s_ct_gh * 0.5f), col);
}
static void dk_det_update(GameEntry *g) {
    if (!g) return;
    if (s_crop_open) { crop_modal_update(g); return; }
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_dk_tab >= nt) s_dk_tab = 0;
    const char *tabname = tabs[s_dk_tab];
    bool has_sz = det_has_size_btn(g);
    if (strcmp(tabname, "INFO") == 0) {
        if (!has_sz) s_dk_art_row = 0;
        else if (s_dk_art_row > 1) s_dk_art_row = 1;
    }
    bool has_content = true;
    M20Row opt_rows[12];
    int opt_cnt = 0;
    build_m20_rows(g, opt_rows, &opt_cnt);
    if (opt_cnt > 0 && s_dk_opt_row >= opt_cnt) s_dk_opt_row = opt_cnt - 1;
    if (s_dk_opt_row < 0) s_dk_opt_row = 0;
    if (input_cancel_pressed()) { gback(0); return; }
    if (input_pressed(SCE_CTRL_TRIANGLE)) {
        audio_play_deck_tab();
        s_dk_tab = nt - 1;
        s_dk_zone = 2;
        s_dk_opt_row = 0;
        return;
    }
    if (input_pressed(SCE_CTRL_SQUARE)) {
        if (s_dk_zone == 2 && strcmp(tabname, "ARTWORK") == 0 && s_dk_art_row >= 1) {
            if (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE) {
                if (s_dk_art_row != 3 && s_dk_art_row < 5) {
                    static const int cart_crop_map[5] = {
                        ART_CROP_CART, ART_CROP_SQUARE, ART_CROP_LOGO, ART_CROP_CART, ART_CROP_CART
                    };
                    audio_play_click();
                    open_crop_modal(g, cart_crop_map[s_dk_art_row]);
                    return;
                }
            } else if (s_dk_art_row < 6) {
                static const int std_crop_map[6] = {
                    ART_CROP_PORTRAIT, ART_CROP_PORTRAIT, ART_CROP_SQUARE, ART_CROP_ENLARGED,
                    ART_CROP_BG, ART_CROP_LOGO
                };
                audio_play_click();
                open_crop_modal(g, std_crop_map[s_dk_art_row]);
                return;
            }
        }
        audio_play_click();
        cache_toggle_favorite(g);
        return;
    }
    bool is_flix = ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE));
    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    if (is_cart) {
        int dx = input_repeated(SCE_CTRL_LEFT) ? -1 : input_repeated(SCE_CTRL_RIGHT) ? 1 : 0;
        int dy = input_repeated(SCE_CTRL_UP) ? -1 : input_repeated(SCE_CTRL_DOWN) ? 1 : 0;
        int z = s_dk_zone, col = s_dk_act_col, tab = s_dk_tab, art = s_dk_art_row, opt = s_dk_opt_row;
        bool grid_art = strcmp(tabname, "ARTWORK") == 0, grid_opt = strcmp(tabname, "OPTIONS") == 0;
        int cnt = grid_art ? 6 : grid_opt ? (opt_cnt < 10 ? opt_cnt : 10) : (strcmp(tabname, "INFO") == 0 ? 1 : 2);
        int *sel = grid_opt ? &s_dk_opt_row : &s_dk_art_row;
        if (s_dk_zone == 0 && s_dk_act_col == 0) {
            if (dx != 0 || dy < 0) s_dk_zone = 1;
        } else if (s_dk_zone == 0) {
            if (dy > 0) s_dk_zone = 1;
            else if (dx < 0) { s_dk_act_col = 0; }
        } else if (s_dk_zone == 1) {
            if (dy < 0) { s_dk_zone = 0; s_dk_act_col = 1; }
            else if (dy > 0 && has_content) { s_dk_zone = 2; s_dk_art_row = 0; s_dk_opt_row = 0; }
            else if (dx < 0 && s_dk_tab == 0) { s_dk_zone = 0; s_dk_act_col = 0; }
            else if (dx && s_dk_tab + dx >= 0 && s_dk_tab + dx < nt) { s_dk_tab += dx; s_dk_art_row = 0; s_dk_opt_row = 0; }
        } else if (grid_art || grid_opt) {
            int i = *sel;
            if (dy < 0) { if (i >= 2) *sel = i - 2; else s_dk_zone = 1; }
            else if (dy > 0) { if (i + 2 < cnt) *sel = i + 2; else if ((i | 1) + 1 < cnt) *sel = cnt - 1; }
            else if (dx > 0) { if (!(i & 1) && i + 1 < cnt) *sel = i + 1; }
            else if (dx < 0) { if (i & 1) *sel = i - 1; else { s_dk_zone = 0; s_dk_act_col = 0; } }
        } else {
            if (strcmp(tabname, "INFO") == 0) {
                if (dy < 0) s_dk_zone = 1;
                else if (dx > 0 && has_sz && s_dk_art_row == 0) s_dk_art_row = 1;
                else if (dx < 0) {
                    if (s_dk_art_row == 1) s_dk_art_row = 0;
                    else { s_dk_zone = 0; s_dk_act_col = 0; }
                }
            } else {
                int max_cr = cores_get_system_id_for_apptype(g->app_type) ? 2 : 1;
                if (dy < 0) { if (s_dk_art_row > 0) s_dk_art_row--; else s_dk_zone = 1; }
                else if (dy > 0) { if (s_dk_art_row < max_cr) s_dk_art_row++; }
                else if (dx < 0) { s_dk_zone = 0; s_dk_act_col = 0; }
            }
        }
        if (s_dk_tab != tab) audio_play_deck_tab();
        else if (z != s_dk_zone || col != s_dk_act_col || art != s_dk_art_row || opt != s_dk_opt_row) audio_play_click();
    } else if (input_repeated(SCE_CTRL_UP)) {
        if (s_dk_zone == 2) {
            if (strcmp(tabname, "ARTWORK") == 0 && s_dk_art_row >= 2) s_dk_art_row -= 2;
            else if (strcmp(tabname, "OPTIONS") == 0 && s_dk_opt_row >= 2) s_dk_opt_row -= 2;
            else if (strcmp(tabname, "CATEGORY") == 0 && s_dk_art_row > 0) s_dk_art_row--;
            else s_dk_zone = 1;
        } else if (s_dk_zone == 1) {
            s_dk_zone = 0;
            if (is_flix) s_dk_act_col = 1;
        }
        audio_play_click();
    } else if (input_repeated(SCE_CTRL_DOWN)) {
        if (s_dk_zone == 0) {
            if (!is_flix || s_dk_act_col == 1) s_dk_zone = 1;
        } else if (s_dk_zone == 1 && has_content) {
            s_dk_zone = 2;
            s_dk_art_row = 0;
            s_dk_opt_row = 0;
        } else if (s_dk_zone == 2 && strcmp(tabname, "ARTWORK") == 0) {
            if (s_dk_art_row + 2 < 7) s_dk_art_row += 2;
            else if ((s_dk_art_row | 1) + 1 < 7) s_dk_art_row = 6;
        } else if (s_dk_zone == 2 && strcmp(tabname, "CATEGORY") == 0) {
            int max_cr = cores_get_system_id_for_apptype(g->app_type) ? 2 : 1;
            if (s_dk_art_row < max_cr) s_dk_art_row++;
        } else if (s_dk_zone == 2 && strcmp(tabname, "OPTIONS") == 0) {
            if (s_dk_opt_row + 2 < opt_cnt) s_dk_opt_row += 2;
            else if ((s_dk_opt_row | 1) + 1 < opt_cnt) s_dk_opt_row = opt_cnt - 1;
        }
        audio_play_click();
    }
    int lr = 0;
    if (!is_cart && input_repeated(SCE_CTRL_LEFT)) lr = -1;
    else if (!is_cart && input_repeated(SCE_CTRL_RIGHT)) lr = 1;
    if (input_pressed(SCE_CTRL_LTRIGGER)) {
        s_dk_tab = (s_dk_tab - 1 + nt) % nt;
        s_dk_zone = 1;
        s_dk_art_row = 0; s_dk_opt_row = 0;
        audio_play_deck_tab();
    } else if (input_pressed(SCE_CTRL_RTRIGGER)) {
        s_dk_tab = (s_dk_tab + 1) % nt;
        s_dk_zone = 1;
        s_dk_art_row = 0; s_dk_opt_row = 0;
        audio_play_deck_tab();
    } else if (lr != 0) {
        if (is_flix) {
            if (s_dk_zone == 0) {
                if (lr < 0 && s_dk_act_col == 1) { s_dk_act_col = 0; audio_play_click(); }
                else if (lr > 0 && s_dk_act_col == 0) { s_dk_zone = 1; s_dk_tab = 0; audio_play_click(); }
                else if (lr > 0 && s_dk_act_col == 1) { s_dk_zone = 1; s_dk_tab = 0; audio_play_click(); }
            } else if (s_dk_zone == 1) {
                if (lr < 0) {
                    if (s_dk_tab > 0) {
                        s_dk_tab--;
                        s_dk_art_row = 0; s_dk_opt_row = 0;
                        audio_play_deck_tab();
                    } else {
                        s_dk_zone = 0; s_dk_act_col = 0;
                        audio_play_click();
                    }
                } else if (s_dk_tab + 1 < nt) {
                    s_dk_tab++;
                    s_dk_art_row = 0; s_dk_opt_row = 0;
                    audio_play_deck_tab();
                }
            } else if (s_dk_zone == 2) {
                if (strcmp(tabname, "INFO") == 0) {
                    if (lr > 0 && has_sz && s_dk_art_row == 0) { s_dk_art_row = 1; audio_play_click(); }
                    else if (lr < 0) {
                        if (s_dk_art_row == 1) { s_dk_art_row = 0; audio_play_click(); }
                        else { s_dk_zone = 0; s_dk_act_col = 0; audio_play_click(); }
                    }
                } else if (strcmp(tabname, "ARTWORK") == 0) {
                    if (lr < 0 && (s_dk_art_row & 1) == 0) { s_dk_zone = 0; s_dk_act_col = 0; audio_play_click(); }
                    else { int alt = s_dk_art_row ^ 1; if (alt < 7) { s_dk_art_row = alt; audio_play_click(); } }
                } else if (strcmp(tabname, "OPTIONS") == 0) {
                    if (lr < 0 && (s_dk_opt_row & 1) == 0) { s_dk_zone = 0; s_dk_act_col = 0; audio_play_click(); }
                    else { int alt = s_dk_opt_row ^ 1; if (alt < opt_cnt) { s_dk_opt_row = alt; audio_play_click(); } }
                } else if (strcmp(tabname, "CATEGORY") == 0 && lr < 0) {
                    s_dk_zone = 0; s_dk_act_col = 0; audio_play_click();
                }
            }
        } else {
            if (s_dk_zone == 0) {
                int nc = s_dk_act_col + lr;
                if (nc < 0) nc = 0;
                if (nc > 2) nc = 2;
                if (nc != s_dk_act_col) { s_dk_act_col = nc; audio_play_click(); }
            } else if (s_dk_zone == 1) {
                s_dk_tab = (s_dk_tab + lr + nt) % nt;
                if (s_dk_zone == 2 && strcmp(tabs[s_dk_tab], "INFO") == 0) s_dk_zone = 1;
                s_dk_art_row = 0; s_dk_opt_row = 0;
                audio_play_deck_tab();
            } else if (s_dk_zone == 2 && strcmp(tabname, "INFO") == 0 && has_sz) {
                int nxt = (lr > 0) ? 1 : 0;
                if (nxt != s_dk_art_row) { s_dk_art_row = nxt; audio_play_click(); }
            } else if (s_dk_zone == 2 && strcmp(tabname, "ARTWORK") == 0) {
                int alt = s_dk_art_row ^ 1;
                if (alt < 7) { s_dk_art_row = alt; audio_play_click(); }
            } else if (s_dk_zone == 2 && strcmp(tabname, "OPTIONS") == 0) {
                int alt = s_dk_opt_row ^ 1;
                if (alt < opt_cnt) { s_dk_opt_row = alt; audio_play_click(); }
            }
        }
    }
    if (input_accept_pressed()) {
        if (s_dk_zone == 0) {
            if (s_dk_act_col == 0) {
                audio_play_deck_launch();
                launcher_launch_game(g);
                return;
            } else if (s_dk_act_col == 1) {
                audio_play_click();
                cache_toggle_favorite(g);
                return;
            } else {
                audio_play_deck_tab();
                s_dk_tab = nt - 1;
                s_dk_zone = 2;
                s_dk_opt_row = 0;
                return;
            }
        } else if (s_dk_zone == 1) {
            if (has_content) { s_dk_zone = 2; s_dk_art_row = 0; s_dk_opt_row = 0; audio_play_click(); }
        } else if (s_dk_zone == 2) {
            audio_play_click();
            if (strcmp(tabname, "INFO") == 0) {
                if (has_sz && s_dk_art_row == 1) start_game_size_check(g);
                else config_show_info_toggle(focused_game_mut());
                return;
            } else if (strcmp(tabname, "ARTWORK") == 0) {
                if (is_cart) {
                    if (s_dk_art_row == 0) open_dl_art_dd(1, 0);
                    else if (s_dk_art_row == 1) open_art_src_dd(1, 1, g, 4);
                    else if (s_dk_art_row == 2) open_art_src_dd(1, 2, g, 2);
                    else if (s_dk_art_row == 3) open_cart_color_dd(1, 3, g);
                    else if (s_dk_art_row == 4) open_cart_art_dd(1, 4, g);
                    else if (s_dk_art_row == 5) open_crop_pick_dd(1, 5);
                } else {
                    static const int dk_kinds[6] = { -1, 0, 4, 3, 1, 2 };
                    if (s_dk_art_row == 0) open_dl_art_dd(1, 0);
                    else if (s_dk_art_row >= 1 && s_dk_art_row < 6) open_art_src_dd(1, s_dk_art_row, g, dk_kinds[s_dk_art_row]);
                    else if (s_dk_art_row == 6) open_crop_pick_dd(1, 6);
                }
            } else if (strcmp(tabname, "CATEGORY") == 0) {
                if (s_dk_art_row == 2) open_cat_core_dd(1, 2, g);
                else if (s_dk_art_row == 1) open_cat_col_dd(g);
                else open_ovr_cat_dd(1, 0, g);
            } else if (strcmp(tabname, "OPTIONS") == 0 && s_dk_opt_row < opt_cnt) {
                exec_m20_action(g, opt_rows[s_dk_opt_row].act, true);
                return;
            }
        }
    }
    const InputState *in = input_get();
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        float tx = (float)in->touch_x, ty = (float)in->touch_y;
        bool is_flix = ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE));
        float px0_btn, px1_btn, py0_btn, py1_btn;
        float fx0_btn, fx1_btn, fy0_btn, fy1_btn;
        float ox0_btn = -1.0f, ox1_btn = -1.0f, oy0_btn = -1.0f, oy1_btn = -1.0f;
        float pan_x = 370.0f, pan_y = 47.0f;
        if (is_cart) {
            px0_btn = 136.0f; px1_btn = 314.0f; py0_btn = 412.0f; py1_btn = 454.0f;
            fx0_btn = 788.0f; fx1_btn = 838.0f; fy0_btn = 114.0f; fy1_btn = 164.0f;
            pan_x = 354.0f;   pan_y = 122.0f;
        } else if (is_flix) {
            float plx, ply, fx, fy;
            flix_poster_and_btns(g, NULL, NULL, NULL, NULL, &plx, &ply, &fx, &fy, &pan_x, &pan_y);
            px0_btn = plx; px1_btn = plx + 196.0f; py0_btn = ply; py1_btn = ply + 44.0f;
            fx0_btn = fx;  fx1_btn = fx + 42.0f;   fy0_btn = fy;  fy1_btn = fy + 42.0f;
        } else {
            px0_btn = 60.0f;  px1_btn = 250.0f; py0_btn = 192.0f; py1_btn = 236.0f;
            fx0_btn = 804.0f; fx1_btn = 848.0f; fy0_btn = 192.0f; fy1_btn = 236.0f;
            ox0_btn = 856.0f; ox1_btn = 900.0f; oy0_btn = 192.0f; oy1_btn = 236.0f;
        }
        float ty0_tab = is_cart ? 180.0f : (is_flix ? (pan_y + 82.0f) : 246.0f);
        float ty1_tab = is_cart ? 216.0f : (is_flix ? (pan_y + 118.0f) : 286.0f);
        if (tx >= px0_btn && tx <= px1_btn && ty >= py0_btn && ty <= py1_btn) {
            audio_play_deck_launch(); launcher_launch_game(g); return;
        } else if (tx >= fx0_btn && tx <= fx1_btn && ty >= fy0_btn && ty <= fy1_btn) {
            audio_play_click();
            cache_toggle_favorite(g);
            return;
        } else if (tx >= ox0_btn && tx <= ox1_btn && ty >= oy0_btn && ty <= oy1_btn) {
            audio_play_deck_tab();
            s_dk_tab = nt - 1; s_dk_zone = 2; s_dk_opt_row = 0; return;
        } else if (ty >= ty0_tab && ty <= ty1_tab) {
            if (is_cart) {
                float tabx = 354.0f;
                for (int i = 0; i < nt; i++) {
                    float tw_p = (float)gfx_text_width(det_tab_label(tabs[i]), 15) + 26.0f;
                    if (tx >= tabx && tx <= tabx + tw_p) {
                        s_dk_tab = i; s_dk_zone = 1; s_dk_art_row = 0; s_dk_opt_row = 0;
                        audio_play_deck_tab();
                        break;
                    }
                    tabx += tw_p + 8.0f;
                }
            } else {
                float pill_w = is_flix ? 110.0f : 136.0f;
                float gap = is_flix ? 22.0f : 12.0f;
                float total = (float)nt * pill_w + (float)(nt - 1) * gap;
                float tabx = is_flix ? pan_x : (480.0f - floorf(total * 0.5f));
                for (int i = 0; i < nt; i++) {
                    if (tx >= tabx && tx <= tabx + pill_w) {
                        s_dk_tab = i; s_dk_zone = 1; s_dk_art_row = 0; s_dk_opt_row = 0;
                        audio_play_deck_tab();
                        break;
                    }
                    tabx += pill_w + gap;
                }
            }
        } else if (strcmp(tabname, "INFO") == 0) {
            float ix = is_cart ? 354.0f : (is_flix ? pan_x : 80.0f);
            float iy = is_cart ? 446.0f : (is_flix ? (pan_y + 368.0f) : 444.0f);
            float iw = is_cart ? 478.0f : (is_flix ? k_flix_pw : 528.0f);
            float ih = is_cart ? 28.0f : 34.0f;
            const float sz_gap = 8.0f, sz_w = 122.0f;
            float info_w = has_sz ? (iw - sz_w - sz_gap) : iw;
            if (ty >= iy && ty <= iy + ih) {
                if (tx >= ix && tx <= ix + info_w) {
                    s_dk_zone = 2; s_dk_art_row = 0; audio_play_click();
                    config_show_info_toggle(focused_game_mut());
                } else if (has_sz && tx >= ix + iw - sz_w && tx <= ix + iw) {
                    s_dk_zone = 2; s_dk_art_row = 1; audio_play_click();
                    start_game_size_check(g);
                }
            }
        } else if (strcmp(tabname, "ARTWORK") == 0) {
            static const int dk_kinds[6] = { -1, 0, 4, 3, 1, 2 };
            int art_cnt = is_cart ? 6 : 7;
            for (int i = 0; i < art_cnt; i++) {
                float ax, ay, aw, ah;
                dk_art_rect(i, &ax, &ay, &aw, &ah);
                if (tx >= ax && tx <= ax + aw && ty >= ay && ty <= ay + ah) {
                    s_dk_zone = 2; s_dk_art_row = i; audio_play_click();
                    if (is_cart) {
                        if (i == 0) open_dl_art_dd(1, 0);
                        else if (i == 1) open_art_src_dd(1, 1, g, 4);
                        else if (i == 2) open_art_src_dd(1, 2, g, 2);
                        else if (i == 3) open_cart_color_dd(1, 3, g);
                        else if (i == 4) open_cart_art_dd(1, 4, g);
                        else open_crop_pick_dd(1, 5);
                    } else {
                        if (i == 0) open_dl_art_dd(1, 0);
                        else if (i < 6) open_art_src_dd(1, i, g, dk_kinds[i]);
                        else open_crop_pick_dd(1, 6);
                    }
                    break;
                }
            }
        } else if (strcmp(tabname, "CATEGORY") == 0) {
            int n_cr = cores_get_system_id_for_apptype(g->app_type) ? 3 : 2;
            for (int i = 0; i < n_cr; i++) {
                float cx_, cy_, cw_, ch_;
                dk_cat_rect(i, &cx_, &cy_, &cw_, &ch_);
                if (tx >= cx_ && tx <= cx_ + cw_ && ty >= cy_ && ty <= cy_ + ch_) {
                    s_dk_zone = 2; s_dk_art_row = i; audio_play_click();
                    if (i == 2) open_cat_core_dd(1, 2, g);
                    else if (i == 1) open_cat_col_dd(g);
                    else open_ovr_cat_dd(1, 0, g);
                    break;
                }
            }
        } else if (strcmp(tabname, "OPTIONS") == 0) {
            for (int i = 0; i < opt_cnt; i++) {
                float ox, oy, ow, oh;
                dk_opt_rect(opt_cnt, i, &ox, &oy, &ow, &oh);
                if (tx >= ox && tx <= ox + ow && ty >= oy && ty <= oy + oh) {
                    s_dk_zone = 2; s_dk_opt_row = i; audio_play_click();
                    exec_m20_action(g, opt_rows[i].act, true);
                    return;
                }
            }
        }
    }
}
static void dk_det_draw(GameEntry *g, bool inactive) {
    if (!g) return;
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_dk_tab >= nt) s_dk_tab = 0;
    const char *tabname = tabs[s_dk_tab];
    int zone = inactive ? -1 : s_dk_zone;
    bool is_cart = (g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE);
    bool is_flix = ((g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || is_cart));
    CartThemePalette ct_pal;
    if (is_cart) ui_cart_palette(&ct_pal);
    if (!is_cart) ui_draw_background(g, is_flix ? 0.07f : 0.20f);
    if (is_cart) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, ct_pal.backdrop);
        ui_ps5_round_rect(92.0f, 54.0f, 868.0f, 490.0f, 22, ct_pal.surface_bg);
        if (g_ui_assets.btn_triangle) { gfx_draw_circle(126.0f, 84.0f, 8.5f, ct_pal.pill_text); gfx_draw_image_scaled(g_ui_assets.btn_triangle, 116.0f, 74.0f, 20.0f, 20.0f, ct_pal.pill_bg); }
        gfx_draw_text(142.0f, GFX_TEXT_MID(84, 14), 14, ct_pal.ink_muted, "GAME DETAILS");
        if (g_ui_assets.btn_o) { gfx_draw_circle(786.0f, 84.0f, 8.5f, ct_pal.pill_text); gfx_draw_image_scaled(g_ui_assets.btn_o, 776.0f, 74.0f, 20.0f, 20.0f, ct_pal.pill_bg); }
        gfx_draw_text(802.0f, GFX_TEXT_MID(84, 14), 14, ct_pal.ink_primary, lang_get(LK_Close));
    } else if (is_flix) {
        gfx_fill_rect(0.0f, 0.0f, 960.0f, 496.0f, gfx_rgba(13, 13, 15, 238));
        gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(13, 13, 15, 255));
    } else {
        for (int i = 0; i < 12; i++) {
            uint8_t a = (uint8_t)((238 * (i + 1)) / 12);
            gfx_fill_rect(0.0f, 114.0f + (float)i * 6.0f, 960.0f, 6.0f, gfx_rgba(13, 18, 25, a));
        }
        gfx_fill_rect(0.0f, 186.0f, 960.0f, 310.0f, gfx_rgba(13, 18, 25, 240));
        gfx_fill_rect(0.0f, 496.0f, 960.0f, 48.0f, gfx_rgba(0, 0, 0, 255));
        ui_draw_dk_top_status(-10.0f);
    }
    const char *kind = cat_get_label(apptype_to_showcat(g->app_type));
    CartLabelCrop dk_crop;
    bool dk_has_crop = is_cart ? config_cart_crop_get(g, &dk_crop) : false;
    const char *dk_cov_p = is_cart ? ui_game_cart_label_path(g, dk_has_crop ? &dk_crop : NULL) : ui_game_cover_path(g, 0);
    const vita2d_texture *cov = dk_cov_p[0] ? async_tex_request(dk_cov_p) : NULL;
    if (!cov) cov = g_ui_assets.noimg;
    float pan_x = 370.0f, pan_y = 47.0f;
    if (is_cart) {
        if (s_dk_act_col > 1) s_dk_act_col = 1;
        float cx, cy, dw, dh, plx, ply, fx, fy;
        flix_poster_and_btns(g, &cx, &cy, &dw, &dh, &plx, &ply, &fx, &fy, &pan_x, &pan_y);
        pan_x = 354.0f; pan_y = 122.0f;
        ui_ps5_round_rect(128.0f, 126.0f, 322.0f, 396.0f, 24, ct_pal.surface_alt);
        {
            static const GameEntry *s_det_idle_g = NULL;
            static uint64_t s_det_idle_t0 = 0;
            uint64_t now = sys_get_time_ms();
            if (s_det_idle_g != g || now - s_det_idle_t0 > 600000ULL) {
                s_det_idle_g = g;
                s_det_idle_t0 = now;
            }
            uint64_t idle_ms = now - s_det_idle_t0;
            float irx = 0.0f, iry = 0.0f, irz = 0.0f;
            if (idle_ms > 500ULL) {
                float t_s = (float)(idle_ms - 500ULL) / 1000.0f;
                float blend = fminf(1.0f, t_s / 0.6f);
                iry = t_s * 0.55f * blend;
                irx = sinf(t_s * 0.37f) * 0.42f * blend;
                irz = sinf(t_s * 0.23f) * 0.14f * blend;
            }
            float bx, by, bw, bh, shell_rgba[4];
            bool is_foil = false;
            cart_3d_default_style(g->app_type, g, shell_rgba, &is_foil);
            CartMeshId mid = cart_3d_mesh_for_apptype(g->app_type);
            CartLabelCrop crop;
            bool has_crop = config_cart_crop_get(g, &crop);
            cart_3d_draw_ex(mid, cov, 225.0f, 260.0f, 224.0f, 0.06f + irx, -0.18f + iry, irz,
                            shell_rgba, is_foil, 1.0f, has_crop ? &crop : NULL, &bx, &by, &bw, &bh);
        }
        bool start_sel = (zone == 0 && s_dk_act_col == 0);
        if (start_sel) {
            ui_ps5_round_rect(132.0f, 408.0f, 318.0f, 458.0f, 25, ct_pal.pill_bg);
            ui_ps5_round_rect(134.0f, 410.0f, 316.0f, 456.0f, 23, ct_pal.surface_alt);
        }
        ui_ps5_round_rect(136.0f, 412.0f, 314.0f, 454.0f, 21, ct_pal.pill_bg);
        const char *st_lbl = lang_get(LK_Start);
        float st_w = 24.0f + (float)gfx_text_width(st_lbl, 16);
        float st_x = floorf(225.0f - st_w * 0.5f);
        if (g_ui_assets.btn_x) gfx_draw_image_scaled(g_ui_assets.btn_x, st_x, 424.0f, 18.0f, 18.0f, ct_pal.pill_text);
        gfx_draw_text(st_x + 24.0f, GFX_TEXT_MID(433, 16), 16, ct_pal.pill_text, st_lbl);
        char tfit[128];
        gfx_fit_text(tfit, sizeof(tfit), g->apptitle, 24, 420.0f);
        gfx_draw_text(pan_x, pan_y, 24, ct_pal.ink_primary, tfit);
        bool fav_sel = (zone == 0 && s_dk_act_col == 1);
        ui_ps5_round_rect(794.0f, 120.0f, 832.0f, 158.0f, 19, fav_sel ? ct_pal.pill_bg : ct_pal.surface_border);
        ui_ps5_round_rect(795.0f, 121.0f, 831.0f, 157.0f, 18, ct_pal.surface_alt);
        vita2d_texture *fimg = g->is_favourite ? g_ui_assets.fav_large_on : g_ui_assets.fav_large_off;
        if (fimg) {
            int fw = (int)vita2d_texture_get_width(fimg), fh = (int)vita2d_texture_get_height(fimg);
            unsigned int fcol = g->is_favourite ? gfx_rgba(232, 58, 86, 255) : ct_pal.ink_primary;
            gfx_draw_image_scaled(fimg, 813.0f - (float)fw * 0.45f, 139.0f - (float)fh * 0.45f, (float)fw * 0.9f, (float)fh * 0.9f, fcol);
        }
        if (g->app_type != 42) {
            char meta_sub[160];
            const char *pt_v = s_cached_pt[0] ? s_cached_pt : "-";
            const char *sz_v = s_cached_size[0] ? s_cached_size : "-";
            snprintf(meta_sub, sizeof(meta_sub), "%s   |   %s   |   %s", kind, pt_v, sz_v);
            char mfit[160];
            gfx_fit_text(mfit, sizeof(mfit), meta_sub, 14, 470.0f);
            gfx_draw_text(pan_x, pan_y + 34.0f, 14, ct_pal.ink_muted, mfit);
        }
    } else if (is_flix) {
        if (s_dk_act_col > 1) s_dk_act_col = 1;
        float cx, cy, dw, dh, plx, ply, fx, fy;
        flix_poster_and_btns(g, &cx, &cy, &dw, &dh, &plx, &ply, &fx, &fy, &pan_x, &pan_y);
        if (cov) {
            ui_ps5_round_rect(cx - 4.0f, cy + 4.0f, cx + dw + 4.0f, cy + dh + 10.0f, 6, gfx_rgba(0, 0, 0, 140));
            ui_draw_cover_rounded_game(g, cov, cx, cy, dw, dh, 0, 4, false, -1, 0xFFFFFFFFU);
        }
        if (zone == 0 && s_dk_act_col == 0) ui_ps5_round_rect(plx - 2.0f, ply - 2.0f, plx + 198.0f, ply + 46.0f, 8, gfx_rgba(255, 255, 255, 255));
        ui_ps5_round_rect(plx, ply, plx + 196.0f, ply + 44.0f, 6, ui_steam_accent(255));
        const char *stxt = "Start";
        float stw = (float)gfx_text_width(stxt, 21);
        float sx_p = plx + floorf((196.0f - (19.0f + stw)) * 0.5f);
        for (int k = 0; k <= 7; k++) {
            gfx_fill_rect(sx_p + (float)k, ply + 14.0f + (float)k, 1.0f, 16.0f - 2.0f * (float)k, gfx_rgba(255, 255, 255, 255));
        }
        gfx_draw_text(sx_p + 19.0f, ply + 9.0f, 21, gfx_rgba(255, 255, 255, 255), stxt);
        char tfit[128];
        gfx_fit_text(tfit, sizeof(tfit), g->apptitle, 28, k_flix_pw - 56.0f);
        gfx_draw_text(pan_x, pan_y, 28, gfx_rgba(255, 255, 255, 255), tfit);
        if (zone == 0 && s_dk_act_col == 1) ui_ps5_round_rect(fx - 2.0f, fy - 2.0f, fx + 44.0f, fy + 44.0f, 23, ui_steam_accent(255));
        ui_ps5_round_rect(fx, fy, fx + 42.0f, fy + 42.0f, 21, gfx_rgba(26, 28, 36, 255));
        vita2d_texture *fimg = g->is_favourite ? g_ui_assets.fav_large_on : g_ui_assets.fav_large_off;
        if (fimg) {
            int fw = (int)vita2d_texture_get_width(fimg), fh = (int)vita2d_texture_get_height(fimg);
            gfx_draw_image(fimg, fx + floorf((42.0f - (float)fw) * 0.5f), fy + floorf((42.0f - (float)fh) * 0.5f));
        }
        if (g->app_type != 42) {
            char meta_sub[160];
            const char *pt_v = s_cached_pt[0] ? s_cached_pt : "-";
            const char *sz_v = s_cached_size[0] ? s_cached_size : "-";
            snprintf(meta_sub, sizeof(meta_sub), "%s   |   %s   |   %s", kind, pt_v, sz_v);
            char mfit[160];
            gfx_fit_text(mfit, sizeof(mfit), meta_sub, 15, k_flix_pw);
            gfx_draw_text(pan_x, pan_y + 40.0f, 15, gfx_rgba(126, 130, 140, 255), mfit);
        }
    } else {
        float tx = 60.0f;
        if (cov) {
            int iw = (int)vita2d_texture_get_width(cov), ih = (int)vita2d_texture_get_height(cov);
            if (iw > 0 && ih > 0) {
                float sc = fminf(104.0f / (float)iw, 130.0f / (float)ih);
                float dw = floorf((float)iw * sc + 0.5f);
                float dh = floorf((float)ih * sc + 0.5f);
                float cx = 60.0f, cy = 46.0f + (130.0f - dh);
                ui_ps5_round_rect(cx - 3.0f, cy - 1.0f, cx + dw + 3.0f, cy + dh + 7.0f, 9, gfx_rgba(0, 0, 0, 110));
                ui_ps5_round_rect(cx - 2.0f, cy - 2.0f, cx + dw + 2.0f, cy + dh + 2.0f, 8, gfx_rgba(52, 60, 72, 255));
                ui_draw_cover_rounded_game(g, cov, cx, cy, dw, dh, 0, 6, false, -1, 0xFFFFFFFFU);
                tx = cx + dw + 22.0f;
            }
        }
        char tfit[128];
        gfx_fit_text(tfit, sizeof(tfit), g->apptitle, 24, 900.0f - tx);
        gfx_draw_text(tx + 1.0f, 123.0f, 24, gfx_rgba(0, 0, 0, 255), tfit);
        gfx_draw_text(tx, 122.0f, 24, gfx_rgba(255, 255, 255, 255), tfit);
        gfx_draw_text(tx + 1.0f, 154.0f, 18, gfx_rgba(0, 0, 0, 255), kind);
        gfx_draw_text(tx, 153.0f, 18, gfx_rgba(236, 240, 246, 255), kind);
        float ry0 = 192.0f, ry1 = 236.0f;
        if (zone == 0 && s_dk_act_col == 0) ui_ps5_round_rect(58.0f, ry0 - 2.0f, 252.0f, ry1 + 2.0f, 11, ui_steam_hl(255));
        ui_ps5_round_rect(60.0f, ry0, 250.0f, ry1, 9, gfx_rgba(98, 200, 38, 255));
        const char *ptxt = lang_get(LK_Play_Game);
        float ptw = (float)gfx_text_width(ptxt, 22);
        float px = 60.0f + floorf((190.0f - (21.0f + ptw)) * 0.5f);
        for (int k = 0; k <= 8; k++) {
            gfx_fill_rect(px + (float)k, 205.0f + (float)k, 1.0f, 18.0f - 2.0f * (float)k, gfx_rgba(255, 255, 255, 255));
        }
        gfx_draw_text(px + 21.0f, 200.0f, 22, gfx_rgba(255, 255, 255, 255), ptxt);
        struct { const char *h; const char *v; float x; } cols[2] = {
            { lang_get(LK_PLAY_TIME),   s_cached_pt[0] ? s_cached_pt : "-", 282.0f },
            { "SIZE",        (g->app_type != 42 && s_cached_size[0]) ? s_cached_size : "-", 452.0f }
        };
        for (int i = 0; i < 2; i++) {
            gfx_draw_text(cols[i].x, 194.0f, 14, gfx_rgba(150, 160, 174, 255), cols[i].h);
            char vfit[64];
            gfx_fit_text(vfit, sizeof(vfit), cols[i].v, 20, 150.0f);
            gfx_draw_text(cols[i].x, 212.0f, 20, gfx_rgba(255, 255, 255, 255), vfit);
        }
        if (zone == 0 && s_dk_act_col == 1) ui_ps5_round_rect(802.0f, ry0 - 2.0f, 850.0f, ry1 + 2.0f, 11, ui_steam_hl(255));
        ui_ps5_round_rect(804.0f, ry0, 848.0f, ry1, 9, gfx_rgba(40, 48, 60, 240));
        if (zone == 0 && s_dk_act_col == 2) ui_ps5_round_rect(854.0f, ry0 - 2.0f, 902.0f, ry1 + 2.0f, 11, ui_steam_hl(255));
        ui_ps5_round_rect(856.0f, ry0, 900.0f, ry1, 9, gfx_rgba(40, 48, 60, 240));
        vita2d_texture *fimg = g->is_favourite ? g_ui_assets.fav_large_on : g_ui_assets.fav_large_off;
        if (fimg) {
            int fw = (int)vita2d_texture_get_width(fimg), fh = (int)vita2d_texture_get_height(fimg);
            gfx_draw_image(fimg, 804.0f + floorf((44.0f - (float)fw) * 0.5f), ry0 + floorf((44.0f - (float)fh) * 0.5f));
        }
        if (g_ui_assets.xish_gear) {
            gfx_draw_image_scaled(g_ui_assets.xish_gear, 866.0f, ry0 + 10.0f, 24.0f, 24.0f, gfx_rgba(255, 255, 255, 255));
        } else if (g_ui_assets.btn_triangle) {
            int tw_ = (int)vita2d_texture_get_width(g_ui_assets.btn_triangle), th_ = (int)vita2d_texture_get_height(g_ui_assets.btn_triangle);
            gfx_draw_image(g_ui_assets.btn_triangle, 856.0f + floorf((44.0f - (float)tw_) * 0.5f), ry0 + floorf((44.0f - (float)th_) * 0.5f));
        }
    }
    static float s_dk_det_tab_x = -1.0f;
    static bool s_dk_det_tab_flix = false;
    if (s_dk_det_tab_flix != is_flix || s_dk_tab_reset) { s_dk_det_tab_x = -1.0f; s_dk_det_tab_flix = is_flix; s_dk_tab_reset = false; }
    float pill_w = is_flix ? 110.0f : 136.0f;
    float gap = is_flix ? 22.0f : 12.0f;
    float total = (float)nt * pill_w + (float)(nt - 1) * gap;
    float tabx0 = is_flix ? pan_x : (480.0f - floorf(total * 0.5f));
    float tgt_tx = tabx0 + (float)s_dk_tab * (pill_w + gap);
    if (s_dk_det_tab_x < 0.0f) s_dk_det_tab_x = tgt_tx;
    else { float d = tgt_tx - s_dk_det_tab_x; s_dk_det_tab_x = (fabsf(d) < 0.8f) ? tgt_tx : (s_dk_det_tab_x + d * ui_glide_alpha(22.0f)); }
    if (is_cart) {
        float tabx = 354.0f, taby = 184.0f;
        float onx = tabx, onw = 0.0f, mx = tabx;
        for (int i = 0; i < nt; i++) {
            float tw_p = (float)gfx_text_width(det_tab_label(tabs[i]), 15) + 26.0f;
            ct_btn(mx, taby, tw_p, 28.0f, false, 0);
            if (i == s_dk_tab) { onx = mx; onw = tw_p; }
            mx += tw_p + 8.0f;
        }
        { static float gx = -1000.0f, gy, gw, gh;
          ui_glide_rect(&gx, &gy, &gw, &gh, onx, taby, onw, 28.0f);
          if (zone == 1) {
              ui_ps5_round_rect(gx - 3.0f, gy - 3.0f, gx + gw + 3.0f, gy + gh + 3.0f, 17, ct_pal.pill_bg);
              ui_ps5_round_rect(gx - 1.5f, gy - 1.5f, gx + gw + 1.5f, gy + gh + 1.5f, 15, ct_pal.surface_bg);
          }
          ui_ps5_round_rect(gx, gy, gx + gw, gy + gh, 14, ct_pal.pill_bg); }
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_dk_tab);
            float tw_p = (float)gfx_text_width(det_tab_label(tabs[i]), 15) + 26.0f;
            gfx_draw_text_center(tabx + tw_p * 0.5f, GFX_TEXT_MID(taby + 14.0f, 15), 15, on ? ct_pal.pill_text : ct_pal.ink_primary, det_tab_fit(det_tab_label(tabs[i]), 15, tw_p - 10.0f));
            tabx += tw_p + 8.0f;
        }
    } else if (is_flix) {
        float tabx = tabx0;
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_dk_tab);
            if (on && zone == 1) {
                ui_ps5_round_rect(tabx, pan_y + 82.0f, tabx + pill_w, pan_y + 110.0f, 5, gfx_rgba(255, 255, 255, 28));
            }
            unsigned int tcol = on ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(110, 114, 124, 255);
            gfx_draw_text_center(tabx + pill_w * 0.5f, pan_y + 87.0f, 16, tcol, det_tab_fit(det_tab_label(tabs[i]), 16, pill_w - 10.0f));
            tabx += pill_w + gap;
        }
        float gtx = floorf(s_dk_det_tab_x + 0.5f);
        gfx_fill_rect(gtx + 18.0f, pan_y + 112.0f, pill_w - 36.0f, 3.0f, ui_steam_accent(255));
    } else {
        float tabx = tabx0;
        for (int i = 0; i < nt; i++) {
            ui_ps5_round_rect(tabx, 250.0f, tabx + pill_w, 282.0f, 16, gfx_rgba(32, 39, 50, 210));
            tabx += pill_w + gap;
        }
        {
            float gtx = floorf(s_dk_det_tab_x + 0.5f);
            float tsc = ui_press_scale(zone == 1);
            float pw = pill_w * tsc, ph = 32.0f * tsc;
            float px0 = gtx + (pill_w - pw) * 0.5f, py0 = 250.0f + (32.0f - ph) * 0.5f;
            ui_ps5_round_rect(px0, py0, px0 + pw, py0 + ph, 16,
                              (zone == 1) ? gfx_rgba(228, 232, 240, 255) : gfx_rgba(61, 68, 80, 255));
        }
        tabx = tabx0;
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_dk_tab);
            unsigned int tcol = on ? ((zone == 1) ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(255, 255, 255, 255))
                                   : gfx_rgba(164, 174, 188, 255);
            gfx_draw_text_center(tabx + pill_w * 0.5f, 255.0f, 18, tcol, det_tab_fit(det_tab_label(tabs[i]), 18, pill_w - 10.0f));
            tabx += pill_w + gap;
        }
    }
    if (!is_flix) {
        ui_ps5_round_rect(60.0f, 294.0f, 900.0f, 488.0f, 11, gfx_rgba(52, 60, 72, 255));
        ui_ps5_round_rect(61.0f, 295.0f, 899.0f, 487.0f, 10, gfx_rgba(22, 29, 39, 250));
    }
    if (strcmp(tabname, "INFO") == 0) {
        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
        struct { const char *k; const char *v; } rows[5];
        int nr = 0;
        rows[nr].k = "System"; rows[nr].v = kind; nr++;
        if ((g->app_type <= 3 || g->app_type == 39 || g->app_type == 40 || g->app_type == 42) && g->name[0]) {
            rows[nr].k = "App ID"; rows[nr].v = g->name; nr++;
        }
        rows[nr].k = "Compat"; rows[nr].v = ui_compat_label(g->compat_status); nr++;
        if (g->app_type <= 1 && s_cached_ver[0] && nr < 5) {
            rows[nr].k = "Version"; rows[nr].v = s_cached_ver; nr++;
        }
        if (g->game_path[0] && nr < 5) {
            rows[nr].k = "Path"; rows[nr].v = g->game_path; nr++;
        }
        if (is_cart) {
            float dx = 354.0f, dy = 224.0f, dw_desc = 478.0f;
            if (dst == GDESC_READY && desc[0]) {
                gfx_draw_text_wrapped(dx, dy, dw_desc, 22.0f, 16, ct_pal.ink_primary, desc, 4);
            } else if (dst == GDESC_LOADING) {
                gfx_draw_text(dx, dy + 4.0f, 16, ct_pal.ink_muted, lang_get(LK_Loading_description));
            } else {
                gfx_draw_text(dx, dy + 4.0f, 16, ct_pal.ink_muted, lang_get(LK_No_description));
            }
            float row_h = 26.0f, tbl_y = 440.0f - (float)nr * row_h;
            ui_ps5_round_rect(dx, tbl_y, dx + dw_desc, tbl_y + (float)nr * row_h, 10, ct_pal.surface_border);
            ui_ps5_round_rect(dx + 1.0f, tbl_y + 1.0f, dx + dw_desc - 1.0f, tbl_y + (float)nr * row_h - 1.0f, 9, ct_pal.surface_alt);
            for (int i = 0; i < nr; i++) {
                float ry = tbl_y + (float)i * row_h;
                if (i > 0) gfx_fill_rect(dx + 12.0f, ry, dw_desc - 24.0f, 1.0f, ct_pal.surface_border);
                gfx_draw_text(dx + 14.0f, ry + 5.0f, 15, ct_pal.ink_muted, rows[i].k);
                char rf[128];
                gfx_fit_text(rf, sizeof(rf), rows[i].v, 15, dw_desc - 130.0f);
                int rw = gfx_text_width(rf, 15);
                gfx_draw_text(dx + dw_desc - 14.0f - (float)rw, ry + 5.0f, 15, ct_pal.ink_primary, rf);
            }
            {
                float ty = 446.0f, th = 28.0f;
                bool has_sz = det_has_size_btn(g);
                const float sz_gap = 8.0f, sz_w = 122.0f;
                float info_w = has_sz ? (dw_desc - sz_w - sz_gap) : dw_desc;
                bool sel0 = (zone == 2 && (!has_sz || s_dk_art_row == 0));
                bool sel1 = (zone == 2 && has_sz && s_dk_art_row == 1);
                ct_btn(dx, ty, info_w, th, false, 0);
                if (has_sz) ct_btn(dx + dw_desc - sz_w, ty, sz_w, th, false, 0);
                if (sel0) ct_glide(dx, ty, info_w, th, ct_pal.pill_bg);
                else if (sel1) ct_glide(dx + dw_desc - sz_w, ty, sz_w, th, ct_pal.pill_bg);
                unsigned int fg0 = sel0 ? ct_pal.pill_text : ct_pal.ink_primary;
                const char *val = config_show_info_get(focused_game_mut()) ? "On" : "Off";
                float val_w = (float)gfx_text_width(val, 15);
                char ilbl[64];
                gfx_fit_text(ilbl, sizeof(ilbl), "Show Info in Main Screen", 15, info_w - val_w - 40.0f);
                gfx_draw_text(dx + 14.0f, GFX_TEXT_MID(ty + th * 0.5f, 15), 15, fg0, ilbl);
                det_value(dx + 14.0f + (float)gfx_text_width(ilbl, 15) + 12.0f, dx + info_w - 14.0f, GFX_TEXT_MID(ty + th * 0.5f, 15), 15, fg0, val);
                if (has_sz) {
                    unsigned int fg1 = sel1 ? ct_pal.pill_text : ct_pal.ink_primary;
                    gfx_draw_text_center(dx + dw_desc - sz_w * 0.5f, GFX_TEXT_MID(ty + th * 0.5f, 15), 15, fg1, det_size_btn_label(g));
                }
            }
        } else if (is_flix) {
            float dx = pan_x, dy = pan_y + 134.0f, dw_desc = k_flix_pw;
            if (dst == GDESC_READY && desc[0]) {
                gfx_draw_text_wrapped(dx, dy, dw_desc, 22.0f, 16, gfx_rgba(184, 188, 196, 255), desc, 5);
            } else if (dst == GDESC_LOADING) {
                gfx_draw_text(dx, dy + 4.0f, 16, gfx_rgba(140, 144, 154, 255), lang_get(LK_Loading_description));
            } else {
                gfx_draw_text(dx, dy + 4.0f, 16, gfx_rgba(120, 124, 134, 220), lang_get(LK_No_description));
            }
            for (int i = 0; i < nr; i++) {
                float ry = pan_y + 266.0f + (float)(i * 26);
                gfx_draw_text(pan_x, ry, 16, gfx_rgba(110, 114, 124, 255), rows[i].k);
                char rf[128];
                gfx_fit_text(rf, sizeof(rf), rows[i].v, 16, k_flix_pw - 110.0f);
                gfx_draw_text(pan_x + 110.0f, ry, 16, gfx_rgba(204, 208, 216, 255), rf);
            }
            {
                float ty = pan_y + 368.0f, th = 34.0f;
                bool has_sz = det_has_size_btn(g);
                const float sz_gap = 8.0f, sz_w = 122.0f;
                float info_w = has_sz ? (k_flix_pw - sz_w - sz_gap) : k_flix_pw;
                bool sel0 = (zone == 2 && (!has_sz || s_dk_art_row == 0));
                bool sel1 = (zone == 2 && has_sz && s_dk_art_row == 1);
                if (sel0) ui_ps5_round_rect(pan_x - 2.0f, ty - 2.0f, pan_x + info_w + 2.0f, ty + th + 2.0f, 8, ui_steam_accent(255));
                ui_ps5_round_rect(pan_x, ty, pan_x + info_w, ty + th, 6, sel0 ? gfx_rgba(40, 44, 56, 255) : gfx_rgba(26, 28, 36, 255));
                const char *val = config_show_info_get(focused_game_mut()) ? "On" : "Off";
                float val_w = (float)gfx_text_width(val, 16);
                char ilbl[64];
                gfx_fit_text(ilbl, sizeof(ilbl), "Show Info in Main Screen", 16, info_w - val_w - 40.0f);
                gfx_draw_text(pan_x + 14.0f, ty + 7.0f, 16, gfx_rgba(244, 246, 250, 255), ilbl);
                det_value(pan_x + 14.0f + (float)gfx_text_width(ilbl, 16) + 12.0f, pan_x + info_w - 14.0f, ty + 7.0f, 16, gfx_rgba(244, 246, 250, 255), val);
                if (has_sz) {
                    float sx = pan_x + k_flix_pw - sz_w;
                    if (sel1) ui_ps5_round_rect(sx - 2.0f, ty - 2.0f, sx + sz_w + 2.0f, ty + th + 2.0f, 8, ui_steam_accent(255));
                    ui_ps5_round_rect(sx, ty, sx + sz_w, ty + th, 6, sel1 ? gfx_rgba(40, 44, 56, 255) : gfx_rgba(26, 28, 36, 255));
                    gfx_draw_text_center(sx + sz_w * 0.5f, ty + 7.0f, 16, gfx_rgba(244, 246, 250, 255), det_size_btn_label(g));
                }
            }
        } else {
            float dx = 80.0f, dy = 306.0f, dw_desc = 528.0f;
            if (dst == GDESC_READY && desc[0]) {
                gfx_draw_text_wrapped(dx, dy, dw_desc, 22.0f, 16, gfx_rgba(226, 232, 242, 255), desc, 6);
            } else if (dst == GDESC_LOADING) {
                gfx_draw_text(dx, dy + 6.0f, 16, gfx_rgba(150, 160, 174, 255), lang_get(LK_Loading_description));
            } else {
                gfx_draw_text(dx, dy + 6.0f, 16, gfx_rgba(130, 140, 156, 220), lang_get(LK_No_description));
            }
            {
                float ty = 444.0f, th = 34.0f;
                bool has_sz = det_has_size_btn(g);
                const float sz_gap = 8.0f, sz_w = 122.0f;
                float info_w = has_sz ? (dw_desc - sz_w - sz_gap) : dw_desc;
                bool sel0 = (zone == 2 && (!has_sz || s_dk_art_row == 0));
                bool sel1 = (zone == 2 && has_sz && s_dk_art_row == 1);
                if (sel0) ui_ps5_round_rect(dx - 2.0f, ty - 2.0f, dx + info_w + 2.0f, ty + th + 2.0f, 8, gfx_rgba(255, 255, 255, 255));
                ui_ps5_round_rect(dx, ty, dx + info_w, ty + th, 6, sel0 ? gfx_rgba(228, 232, 240, 255) : gfx_rgba(61, 68, 80, 255));
                unsigned int fg0 = sel0 ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(244, 246, 250, 255);
                const char *val = config_show_info_get(focused_game_mut()) ? "On" : "Off";
                float val_w = (float)gfx_text_width(val, 16);
                char ilbl[64];
                gfx_fit_text(ilbl, sizeof(ilbl), "Show Info in Main Screen", 16, info_w - val_w - 40.0f);
                gfx_draw_text(dx + 14.0f, ty + 8.0f, 16, fg0, ilbl);
                det_value(dx + 14.0f + (float)gfx_text_width(ilbl, 16) + 12.0f, dx + info_w - 14.0f, ty + 8.0f, 16, fg0, val);
                if (has_sz) {
                    float sx = dx + dw_desc - sz_w;
                    if (sel1) ui_ps5_round_rect(sx - 2.0f, ty - 2.0f, sx + sz_w + 2.0f, ty + th + 2.0f, 8, gfx_rgba(255, 255, 255, 255));
                    ui_ps5_round_rect(sx, ty, sx + sz_w, ty + th, 6, sel1 ? gfx_rgba(228, 232, 240, 255) : gfx_rgba(61, 68, 80, 255));
                    unsigned int fg1 = sel1 ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(244, 246, 250, 255);
                    gfx_draw_text_center(sx + sz_w * 0.5f, ty + 8.0f, 16, fg1, det_size_btn_label(g));
                }
            }
            gfx_fill_rect(622.0f, 308.0f, 1.0f, 166.0f, gfx_rgba(255, 255, 255, 26));
            for (int i = 0; i < nr; i++) {
                float ry = 310.0f + (float)(i * 32);
                gfx_draw_text(636.0f, ry, 13, gfx_rgba(150, 160, 174, 255), rows[i].k);
                char rf[128];
                gfx_fit_text(rf, sizeof(rf), rows[i].v, 15, 248.0f);
                gfx_draw_text(636.0f, ry + 14.0f, 15, gfx_rgba(255, 255, 255, 255), rf);
            }
        }
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        char pills[7][128];
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background"
                           : ((s_det_imgcat == 3) ? "Logo"
                           : ((is_cart && s_det_imgcat == 5) ? "Cart/Disc" : "Extra Wallpapers"))));
        int art_cnt = is_cart ? 6 : 7;
        if (s_dk_art_row >= art_cnt) s_dk_art_row = art_cnt - 1;
        snprintf(pills[0], sizeof(pills[0]), "Download: %s", base_a);
        if (is_cart) {
            snprintf(pills[1], sizeof(pills[1]), "Square: %s",     config_art_source_name(config_get_art_source(g->name, 4)));
            snprintf(pills[2], sizeof(pills[2]), "Logo: %s",       art_picker_src_label(2, config_get_art_source(g->name, 2)));
            snprintf(pills[3], sizeof(pills[3]), "Cart Color: %s", cart_3d_color_name(config_cart_color_get(g)));
            CartLabelCrop lcrop;
            bool has_lcrop = config_cart_crop_get(g, &lcrop);
            bool cropped = has_lcrop && (lcrop.fit_fill || fabsf(lcrop.zoom - 1.0f) > 0.01f || fabsf(lcrop.off_x) > 0.01f || fabsf(lcrop.off_y) > 0.01f);
            int csrc = config_get_art_source(g->name, 5);
            const char *cs_lbl = (csrc == ART_SRC_AUTO && lcrop.art_src != 0) ? cart_art_src_name(lcrop.art_src) : art_picker_src_label(5, csrc);
            snprintf(pills[4], sizeof(pills[4]), "Cart Art: %s%s", cs_lbl, cropped ? " (Crop)" : "");
            snprintf(pills[5], sizeof(pills[5]), "Crop & Adjust");
        } else {
            snprintf(pills[1], sizeof(pills[1]), "Portrait: %s", config_art_source_name(config_get_art_source(g->name, 0)));
            snprintf(pills[2], sizeof(pills[2]), "Square: %s",   config_art_source_name(config_get_art_source(g->name, 4)));
            snprintf(pills[3], sizeof(pills[3]), "Enlarged: %s", config_art_source_name(config_get_art_source(g->name, 3)));
            snprintf(pills[4], sizeof(pills[4]), "BG: %s",       config_art_source_name(config_get_art_source(g->name, 1)));
            snprintf(pills[5], sizeof(pills[5]), "Logo: %s",     art_picker_src_label(2, config_get_art_source(g->name, 2)));
            snprintf(pills[6], sizeof(pills[6]), "Crop & Adjust");
        }
        if (is_cart) {
            float ax, ay, pw, ph;
            for (int i = 0; i < art_cnt; i++) { dk_art_rect(i, &ax, &ay, &pw, &ph); ct_btn(ax, ay, pw, ph, false, 0); }
            dk_art_rect(s_dk_art_row, &ax, &ay, &pw, &ph);
            if (zone == 2) ct_glide(ax, ay, pw, ph, ct_pal.pill_bg);
        }
        for (int i = 0; i < art_cnt; i++) {
            float ax, ay, pw, ph;
            dk_art_rect(i, &ax, &ay, &pw, &ph);
            bool sel = (zone == 2 && s_dk_art_row == i);
            if (is_cart) {
                unsigned int fg = sel ? ct_pal.pill_text : ct_pal.ink_primary;
                gfx_draw_text_clipped(ax + 18.0f, GFX_TEXT_MID(ay + ph * 0.5f, 15), pw - 48.0f, 15, fg, pills[i]);
                mskin_draw_dropdown_caret(ax + pw - 24.0f, ay + floorf(ph * 0.5f) - 2.0f, fg);
            } else {
                if (sel) ui_ps5_round_rect(ax - 2.0f, ay - 2.0f, ax + pw + 2.0f, ay + ph + 2.0f, 10,
                                           is_flix ? ui_steam_accent(255) : gfx_rgba(255, 255, 255, 255));
                ui_ps5_round_rect(ax, ay, ax + pw, ay + ph, 8,
                                  sel ? (is_flix ? gfx_rgba(40, 44, 56, 255) : gfx_rgba(228, 232, 240, 255))
                                      : (is_flix ? gfx_rgba(26, 28, 36, 255) : gfx_rgba(61, 68, 80, 255)));
                unsigned int fg = (sel && !is_flix) ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(244, 246, 250, 255);
                int fsz = is_flix ? 16 : 18;
                gfx_draw_text_clipped(ax + 14.0f, ay + floorf((ph - (float)fsz) * 0.5f) - 1.0f, pw - 40.0f, fsz, fg, pills[i]);
                mskin_draw_dropdown_caret(ax + pw - 22.0f, ay + floorf(ph * 0.5f) - 2.0f, fg);
            }
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        bool sel = (zone == 2 && s_dk_art_row == 0);
        float px_c, py_c, pw, ph;
        dk_cat_rect(0, &px_c, &py_c, &pw, &ph);
        const char *ov = ovr_name(cur_ov);
        if (is_cart) {
            float bx, by, bw, bh;
            ct_btn(px_c, py_c, pw, ph, false, 0);
            dk_cat_rect(1, &bx, &by, &bw, &bh);
            ct_btn(bx, by, bw, bh, false, 0);
            if (cores_get_system_id_for_apptype(g->app_type) != NULL) {
                dk_cat_rect(2, &bx, &by, &bw, &bh);
                ct_btn(bx, by, bw, bh, false, 0);
            }
            if (zone == 2) { dk_cat_rect(s_dk_art_row, &bx, &by, &bw, &bh); ct_glide(bx, by, bw, bh, ct_pal.pill_bg); }
            unsigned int fg = sel ? ct_pal.pill_text : ct_pal.ink_primary;
            gfx_draw_text(px_c + 20.0f, GFX_TEXT_MID(py_c + ph * 0.5f, 16), 16, fg, lang_get(LK_Override_Category_colon));
            det_value(px_c + 20.0f + (float)gfx_text_width(lang_get(LK_Override_Category_colon), 16) + 16.0f, px_c + pw - 44.0f, GFX_TEXT_MID(py_c + ph * 0.5f, 16), 16, fg, ov);
            mskin_draw_dropdown_caret(px_c + pw - 26.0f, py_c + floorf(ph * 0.5f) - 2.0f, fg);
        } else {
            if (sel) ui_ps5_round_rect(px_c - 2.0f, py_c - 2.0f, px_c + pw + 2.0f, py_c + ph + 2.0f, 10,
                                       is_flix ? ui_steam_accent(255) : gfx_rgba(255, 255, 255, 255));
            ui_ps5_round_rect(px_c, py_c, px_c + pw, py_c + ph, 8,
                              sel ? (is_flix ? gfx_rgba(40, 44, 56, 255) : gfx_rgba(228, 232, 240, 255))
                                  : (is_flix ? gfx_rgba(26, 28, 36, 255) : gfx_rgba(61, 68, 80, 255)));
            unsigned int fg = (sel && !is_flix) ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(244, 246, 250, 255);
            int fsz = is_flix ? 17 : 20;
            gfx_draw_text(px_c + 18.0f, py_c + floorf((ph - (float)fsz) * 0.5f) - 1.0f, fsz, fg, lang_get(LK_Override_Category_colon));
            det_value(px_c + 18.0f + (float)gfx_text_width(lang_get(LK_Override_Category_colon), fsz) + 16.0f, px_c + pw - 48.0f, py_c + floorf((ph - (float)fsz) * 0.5f) - 1.0f, fsz, fg, ov);
            mskin_draw_dropdown_caret(px_c + pw - 30.0f, py_c + floorf(ph * 0.5f) - 2.0f, fg);
        }
        {
            bool sel2 = (zone == 2 && s_dk_art_row == 1);
            float ax, ay, aw, ah;
            dk_cat_rect(1, &ax, &ay, &aw, &ah);
            if (is_cart) {
                unsigned int fg2 = sel2 ? ct_pal.pill_text : ct_pal.ink_primary;
                gfx_draw_text(ax + 20.0f, GFX_TEXT_MID(ay + ah * 0.5f, 16), 16, fg2, lang_get(LK_Add_to_collection));
            } else {
                if (sel2) ui_ps5_round_rect(ax - 2.0f, ay - 2.0f, ax + aw + 2.0f, ay + ah + 2.0f, 10,
                                            is_flix ? ui_steam_accent(255) : gfx_rgba(255, 255, 255, 255));
                ui_ps5_round_rect(ax, ay, ax + aw, ay + ah, 8,
                                  sel2 ? (is_flix ? gfx_rgba(40, 44, 56, 255) : gfx_rgba(228, 232, 240, 255))
                                       : (is_flix ? gfx_rgba(26, 28, 36, 255) : gfx_rgba(61, 68, 80, 255)));
                unsigned int fg2 = (sel2 && !is_flix) ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(244, 246, 250, 255);
                int fsz = is_flix ? 17 : 20;
                gfx_draw_text(ax + 18.0f, ay + floorf((ah - (float)fsz) * 0.5f) - 1.0f, fsz, fg2, lang_get(LK_Add_to_collection));
            }
        }
        if (cores_get_system_id_for_apptype(g->app_type) != NULL) {
            bool sel3 = (zone == 2 && s_dk_art_row == 2);
            float kx, ky, kw, kh;
            dk_cat_rect(2, &kx, &ky, &kw, &kh);
            char cval[96];
            cat_core_value_str(g, cval, sizeof(cval));
            if (is_cart) {
                unsigned int fg = sel3 ? ct_pal.pill_text : ct_pal.ink_primary;
                gfx_draw_text(kx + 20.0f, GFX_TEXT_MID(ky + kh * 0.5f, 16), 16, fg, lang_get(LK_Core_colon));
                det_value(kx + 20.0f + (float)gfx_text_width(lang_get(LK_Core_colon), 16) + 16.0f, kx + kw - 44.0f, GFX_TEXT_MID(ky + kh * 0.5f, 16), 16, fg, cval);
                mskin_draw_dropdown_caret(kx + kw - 26.0f, ky + floorf(kh * 0.5f) - 2.0f, fg);
            } else {
                if (sel3) ui_ps5_round_rect(kx - 2.0f, ky - 2.0f, kx + kw + 2.0f, ky + kh + 2.0f, 10,
                                            is_flix ? ui_steam_accent(255) : gfx_rgba(255, 255, 255, 255));
                ui_ps5_round_rect(kx, ky, kx + kw, ky + kh, 8,
                                  sel3 ? (is_flix ? gfx_rgba(40, 44, 56, 255) : gfx_rgba(228, 232, 240, 255))
                                       : (is_flix ? gfx_rgba(26, 28, 36, 255) : gfx_rgba(61, 68, 80, 255)));
                unsigned int fg = (sel3 && !is_flix) ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(244, 246, 250, 255);
                int fsz = is_flix ? 17 : 20;
                gfx_draw_text(kx + 18.0f, ky + floorf((kh - (float)fsz) * 0.5f) - 1.0f, fsz, fg, lang_get(LK_Core_colon));
                det_value(kx + 18.0f + (float)gfx_text_width(lang_get(LK_Core_colon), fsz) + 16.0f, kx + kw - 48.0f, ky + floorf((kh - (float)fsz) * 0.5f) - 1.0f, fsz, fg, cval);
                mskin_draw_dropdown_caret(kx + kw - 30.0f, ky + floorf(kh * 0.5f) - 2.0f, fg);
            }
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        if (is_cart) {
            float ox, oy, ow, oh;
            for (int i = 0; i < opt_cnt && i < 10; i++) { dk_opt_rect(opt_cnt, i, &ox, &oy, &ow, &oh); ct_btn(ox, oy, ow, oh, false, 0); }
            if (zone == 2 && opt_cnt > 0 && s_dk_opt_row < 10) {
                dk_opt_rect(opt_cnt, s_dk_opt_row, &ox, &oy, &ow, &oh);
                ct_glide(ox, oy, ow, oh, opt_rows[s_dk_opt_row].act == M20_UNINSTALL ? gfx_rgba(218, 56, 72, 255) : ct_pal.pill_bg);
            }
        }
        for (int i = 0; i < opt_cnt && i < 10; i++) {
            float ox, oy, ow, oh;
            dk_opt_rect(opt_cnt, i, &ox, &oy, &ow, &oh);
            bool sel = (zone == 2 && s_dk_opt_row == i);
            bool is_un = (opt_rows[i].act == M20_UNINSTALL);
            if (is_cart) {
            } else {
                if (sel) ui_ps5_round_rect(ox - 2.0f, oy - 2.0f, ox + ow + 2.0f, oy + oh + 2.0f, 10,
                                           is_un ? gfx_rgba(255, 118, 130, 255)
                                                 : (is_flix ? ui_steam_accent(255) : gfx_rgba(255, 255, 255, 255)));
                ui_ps5_round_rect(ox, oy, ox + ow, oy + oh, 8,
                                  sel ? (is_un ? gfx_rgba(218, 56, 72, 255)
                                               : (is_flix ? gfx_rgba(40, 44, 56, 255) : gfx_rgba(228, 232, 240, 255)))
                                      : (is_flix ? gfx_rgba(26, 28, 36, 255) : gfx_rgba(44, 52, 64, 240)));
            }
            unsigned int fg = is_un
                            ? (sel ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(218, 56, 72, 255))
                            : (is_cart ? (sel ? ct_pal.pill_text : ct_pal.ink_primary)
                                       : ((sel && !is_flix) ? gfx_rgba(16, 22, 30, 255) : gfx_rgba(244, 246, 250, 255)));
            draw_ps5_opt_icon(opt_rows[i].act, ox + (is_cart ? 14.0f : 10.0f), oy + floorf((oh - 24.0f) * 0.5f), fg, g);
            char rlabel[160];
            bool is_dd = (opt_rows[i].act == M20_COMPAT || opt_rows[i].act == M20_CART_COLOR);
            if (opt_rows[i].act == M20_COMPAT) {
                snprintf(rlabel, sizeof(rlabel), "Compatibility: %s", ui_compat_label(g->compat_status));
            } else if (opt_rows[i].act == M20_CART_COLOR) {
                snprintf(rlabel, sizeof(rlabel), "Cartridge Color: %s", cart_3d_color_name(config_cart_color_get(g)));
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                snprintf(rlabel, sizeof(rlabel), "Core: %s", cname[0] ? cname : lang_get(LK_Use_Global));
            } else {
                snprintf(rlabel, sizeof(rlabel), "%s", opt_rows[i].label);
            }
            gfx_draw_text_clipped(ox + (is_cart ? 46.0f : 42.0f), is_cart ? GFX_TEXT_MID(oy + oh * 0.5f, 17) : oy + floorf((oh - 17.0f) * 0.5f) - 1.0f, ow - (is_dd ? 68.0f : 52.0f) - (is_cart ? 8.0f : 0.0f), 17, fg, rlabel);
            if (is_dd) mskin_draw_dropdown_caret(ox + ow - 20.0f, oy + floorf(oh * 0.5f) - 2.0f, fg);
        }
    }
    if (s_crop_open) {
        crop_modal_draw(g);
    } else if (!inactive) {
        bool can_crop = (zone == 2 && strcmp(tabname, "ARTWORK") == 0 && s_dk_art_row >= 1 &&
                         (is_cart ? (s_dk_art_row != 3) : (s_dk_art_row < 6)));
        MskinFooterItem fitems[3] = {
            { g_ui_assets.btn_o, mskin_o_label() },
            { g_ui_assets.btn_x, (zone == 0 && s_dk_act_col == 0) ? lang_get(LK_Launch) : lang_get(LK_Select) },
            { g_ui_assets.btn_square, "Crop" }
        };
        mskin_draw_footer_hints(fitems, can_crop ? 3 : 2, true);
    }
}
static void draw_ps5_opt_icon(M20Action act, float x, float y, unsigned int col, const GameEntry *g) {
    float sz = 24.0f;
    vita2d_texture *ic = NULL;
    if (act == M20_FAV) {
        ic = (g && g->is_favourite) ? g_ui_assets.opt_heart_on : g_ui_assets.opt_heart_off;
        if (ic) {
            unsigned int hcol = (g && g->is_favourite) ? gfx_rgba(255, 92, 118, 255) : col;
            gfx_draw_image_scaled(ic, x, y, sz, sz, hcol);
            return;
        }
    } else if (act == M20_COMPAT) {
        if (g && g->compat_status >= 1 && g->compat_status <= 3 && g_ui_assets.compat[g->compat_status]) {
            gfx_draw_image_scaled(g_ui_assets.compat[g->compat_status], x, y, sz, sz, 0xFFFFFFFFU);
            return;
        }
        ic = g_ui_assets.opt_compat ? g_ui_assets.opt_compat : g_ui_assets.nsw_grid_controller;
    } else if (act == M20_CART_COLOR) {
        int cidx = g ? config_cart_color_get(g) : 0;
        if (cidx > 0) {
            uint8_t rgb[3];
            cart_3d_color_rgb(cidx, rgb);
            gfx_fill_rect(x + 3.0f, y + 3.0f, sz - 6.0f, sz - 6.0f, gfx_rgba(rgb[0], rgb[1], rgb[2], 255));
            return;
        }
        ic = g_ui_assets.opt_compat ? g_ui_assets.opt_compat : g_ui_assets.nsw_grid_controller;
    } else if (act == M20_RENAME) {
        ic = g_ui_assets.opt_rename;
    } else if (act == M20_HIDE) {
        ic = g_ui_assets.opt_hide ? g_ui_assets.opt_hide : g_ui_assets.hidden_large;
    } else if (act == M20_ADD_COL || act == M20_REM_COL) {
        ic = g_ui_assets.opt_folder ? g_ui_assets.opt_folder : g_ui_assets.fb_folder_closed;
    } else if (act == M20_ADR_OPTS || act == M20_EMU_CORE || act == M20_DSVITA) {
        ic = g_ui_assets.opt_core ? g_ui_assets.opt_core : g_ui_assets.xish_gear;
    } else if (act == M20_REM_RECENT) {
        ic = g_ui_assets.opt_trash;
    } else if (act == M20_UNINSTALL) {
        ic = g_ui_assets.opt_trash;
        if (ic) {
            gfx_draw_image_scaled(ic, x, y, sz, sz, gfx_rgba(255, 92, 108, 255));
            return;
        }
    }
    if (ic) {
        gfx_draw_image_scaled(ic, x, y, sz, sz, col);
        return;
    }
    gfx_draw_circle(x + sz * 0.5f, y + sz * 0.5f, 6.0f, col);
}
static float s_det_hl_y = -1.0f;
static int   s_det_hl_tab = -1;
static void det_glide_rect(float *x0, float *y0, float *x1, float *y1) {
    if (s_ps_tab != s_det_hl_tab || s_ps_zone != 2) {
        s_det_hl_y = -1.0f;
        s_det_hl_tab = s_ps_tab;
    }
    float h = *y1 - *y0;
    if (s_det_hl_y < 0.0f) s_det_hl_y = *y0;
    else {
        float d = *y0 - s_det_hl_y;
        if (fabsf(d) < 0.8f) s_det_hl_y = *y0;
        else s_det_hl_y += d * ui_glide_alpha(22.0f);
    }
    *y0 = floorf(s_det_hl_y + 0.5f);
    *y1 = *y0 + h;
    if (input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) {
        float w = *x1 - *x0;
        float dx = w * 0.015f, dy = h * 0.015f;
        *x0 += dx; *x1 -= dx; *y0 += dy; *y1 -= dy;
    }
}
static void draw_ps5_row_pill(float x0, float y0, float x1, float y1) {
    det_glide_rect(&x0, &y0, &x1, &y1);
    ui_ps5_round_rect(x0, y0, x1, y1, det_r(8), gfx_rgba(255, 255, 255, 215));
    ui_ps5_round_rect(x0 + 2.0f, y0 + 2.0f, x1 - 2.0f, y1 - 2.0f, det_r(6), gfx_rgba(28, 30, 38, 252));
    ui_ps5_round_rect(x0 + 2.0f, y0 + 2.0f, x1 - 2.0f, y1 - 2.0f, det_r(6), gfx_rgba(255, 255, 255, 20));
}
static float draw_ps5_wrapped_title_with_heart(float x, float y, float max_w, const GameEntry *g,
                                               float *out_hx, float *out_hy) {
    const unsigned int sz = 24;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int shad  = gfx_rgba(0, 0, 0, 175);
    const char *title = (g && g->apptitle[0]) ? g->apptitle : "";
    float text_max = max_w - 40.0f;
    float hx = x, hy = y + 2.0f, bot_y = y + 30.0f;
    if ((float)gfx_text_width(title, sz) <= text_max) {
        gfx_draw_text(x + 1.0f, y + 1.0f, sz, shad, title);
        gfx_draw_text(x, y, sz, white, title);
        hx = x + (float)gfx_text_width(title, sz) + 12.0f;
        hy = y + 2.0f;
        bot_y = y + 30.0f;
    } else {
        char line1[128] = "", line2[128] = "";
        size_t len = strlen(title), split = 0, last_space = 0;
        for (size_t i = 0; i < len && i < 120; i++) {
            line1[i] = title[i];
            line1[i + 1] = '\0';
            if (title[i] == ' ') last_space = i;
            if ((float)gfx_text_width(line1, sz) > text_max) {
                split = (last_space > 0) ? last_space : (i > 0 ? i : 1);
                break;
            }
        }
        if (split == 0) split = len;
        if (split >= sizeof(line1)) split = sizeof(line1) - 1;
        memcpy(line1, title, split);
        line1[split] = '\0';
        while (split > 0 && line1[split - 1] == ' ') line1[--split] = '\0';
        const char *rest = title + split;
        while (*rest == ' ') rest++;
        gfx_fit_text(line2, sizeof(line2), rest, sz, text_max);
        gfx_draw_text(x + 1.0f, y + 1.0f, sz, shad, line1);
        gfx_draw_text(x, y, sz, white, line1);
        if (line2[0]) {
            gfx_draw_text(x + 1.0f, y + 29.0f, sz, shad, line2);
            gfx_draw_text(x, y + 28.0f, sz, white, line2);
            hx = x + (float)gfx_text_width(line2, sz) + 12.0f;
            hy = y + 30.0f;
            bot_y = y + 58.0f;
        } else {
            hx = x + (float)gfx_text_width(line1, sz) + 12.0f;
            hy = y + 2.0f;
            bot_y = y + 30.0f;
        }
    }
    if (hx > x + max_w - 28.0f) hx = x + max_w - 28.0f;
    vita2d_texture *heart = (g && g->is_favourite)
        ? (g_ui_assets.opt_heart_on ? g_ui_assets.opt_heart_on : g_ui_assets.fav_large_on)
        : (g_ui_assets.opt_heart_off ? g_ui_assets.opt_heart_off : g_ui_assets.fav_large_off);
    if (heart) {
        unsigned int hcol = (g && g->is_favourite) ? gfx_rgba(255, 92, 118, 255) : gfx_rgba(255, 255, 255, 180);
        gfx_draw_image_scaled(heart, hx, hy, 24.0f, 24.0f, hcol);
    }
    if (out_hx) *out_hx = hx;
    if (out_hy) *out_hy = hy;
    return bot_y;
}
static float s_ps_heart_x = 0.0f, s_ps_heart_y = 0.0f;
static void ps5_det_update(GameEntry *g) {
    if (!g) return;
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];
    M20Row opt_rows[12];
    int opt_cnt = 0;
    build_m20_rows(g, opt_rows, &opt_cnt);
    const int opt_vis = 6;
    bool has_sz = det_has_size_btn(g);
    int tab_row_cnt = (strcmp(tabname, "INFO") == 0) ? 1
                    : ((strcmp(tabname, "ARTWORK") == 0) ? 7
                    : ((strcmp(tabname, "CATEGORY") == 0) ? (cores_get_system_id_for_apptype(g->app_type) ? 3 : 2)
                    : ((strcmp(tabname, "OPTIONS") == 0) ? opt_cnt : 0)));
    if (tab_row_cnt == 0 && s_ps_zone == 2) s_ps_zone = 1;
    if (strcmp(tabname, "INFO") == 0) {
        if (!has_sz) s_ps_tab_row = 0;
        else if (s_ps_tab_row > 1) s_ps_tab_row = 1;
    } else if (tab_row_cnt > 0 && s_ps_tab_row >= tab_row_cnt) {
        s_ps_tab_row = tab_row_cnt - 1;
    }
    if (s_ps_tab_row < 0) s_ps_tab_row = 0;
    if (strcmp(tabname, "OPTIONS") == 0) {
        if (s_ps_tab_row < s_ps_opt_scroll) s_ps_opt_scroll = s_ps_tab_row;
        if (s_ps_tab_row >= s_ps_opt_scroll + opt_vis) s_ps_opt_scroll = s_ps_tab_row - opt_vis + 1;
        if (s_ps_opt_scroll < 0) s_ps_opt_scroll = 0;
        if (opt_cnt > opt_vis && s_ps_opt_scroll > opt_cnt - opt_vis) s_ps_opt_scroll = opt_cnt - opt_vis;
        if (opt_cnt <= opt_vis) s_ps_opt_scroll = 0;
    }
    bool xs = (det_skin() == 1);
    bool nsw = (det_skin() == 2);
    bool wide_tabs = nsw || xs;
    const float btn_x = xs ? 40.0f : (nsw ? 34.0f : 56.0f);
    const float btn_w = xs ? 238.0f : (nsw ? 249.0f : 236.0f);
    const float btn_h = 48.0f;
    const float play_y = xs ? 432.0f : (nsw ? 424.0f : 432.0f);
    const float main_x = xs ? 304.0f : (nsw ? 303.0f : 316.0f);
    const float main_w = xs ? 615.0f : (nsw ? 621.0f : 588.0f);
    const float tab_pill_y = xs ? 132.0f : (nsw ? 94.0f : 126.0f);
    const float tab_pill_h = xs ? 31.0f : (nsw ? 35.0f : 32.0f);
    const float tab_pill_gap = xs ? 10.0f : (nsw ? 10.0f : 12.0f);
    const float tab_strip_x = xs ? 304.0f : 303.0f;
    const float tab_strip_w = xs ? 615.0f : 621.0f;
    const float tab_row_y0 = xs ? 190.0f : (nsw ? 154.0f : 180.0f);
    const float tab_row_h = xs ? 46.0f : (nsw ? 42.0f : 46.0f);
    const float art_rh = xs ? 39.0f : (nsw ? 39.0f : 35.0f);
    if (input_cancel_pressed()) { gback(0); return; }
    if (input_pressed(SCE_CTRL_SQUARE)) {
        audio_play_click();
        cache_toggle_favorite(g);
        return;
    }
    if (input_pressed(SCE_CTRL_TRIANGLE)) {
        audio_play_click();
        s_ps_tab = nt - 1;
        s_ps_zone = 2;
        s_ps_tab_row = 0;
        s_ps_opt_scroll = 0;
        return;
    }
    if (input_pressed(SCE_CTRL_LTRIGGER) && nt > 1) {
        s_ps_tab = (s_ps_tab - 1 + nt) % nt;
        s_ps_zone = 1;
        s_ps_tab_row = 0; s_ps_opt_scroll = 0;
        audio_play_click();
        return;
    } else if (input_pressed(SCE_CTRL_RTRIGGER) && nt > 1) {
        s_ps_tab = (s_ps_tab + 1) % nt;
        s_ps_zone = 1;
        s_ps_tab_row = 0; s_ps_opt_scroll = 0;
        audio_play_click();
        return;
    }
    if (input_repeated(SCE_CTRL_UP)) {
        if (s_ps_zone == 1) {
            s_ps_zone = 3;
            audio_play_click();
        } else if (s_ps_zone == 2) {
            if (strcmp(tabname, "INFO") == 0) s_ps_zone = 1;
            else if (s_ps_tab_row > 0) s_ps_tab_row--;
            else s_ps_zone = 1;
            audio_play_click();
        }
    } else if (input_repeated(SCE_CTRL_DOWN)) {
        if (s_ps_zone == 3) {
            s_ps_zone = 1;
            audio_play_click();
        } else if (s_ps_zone == 1) {
            if (tab_row_cnt > 0) {
                s_ps_zone = 2;
                s_ps_tab_row = 0;
                s_ps_opt_scroll = 0;
                audio_play_click();
            }
        } else if (s_ps_zone == 2) {
            if (s_ps_tab_row + 1 < tab_row_cnt) {
                s_ps_tab_row++;
                audio_play_click();
            }
        }
    }
    if (input_repeated(SCE_CTRL_RIGHT)) {
        if (s_ps_zone == 0) {
            s_ps_zone = 1;
            audio_play_click();
        } else if (s_ps_zone == 1 && s_ps_tab + 1 < nt) {
            s_ps_tab++;
            s_ps_tab_row = 0; s_ps_opt_scroll = 0;
            audio_play_click();
        } else if (s_ps_zone == 2 && strcmp(tabname, "INFO") == 0 && has_sz && s_ps_tab_row == 0) {
            s_ps_tab_row = 1;
            audio_play_click();
        }
    } else if (input_repeated(SCE_CTRL_LEFT)) {
        if (s_ps_zone == 1) {
            if (s_ps_tab > 0) {
                s_ps_tab--;
                s_ps_tab_row = 0; s_ps_opt_scroll = 0;
            } else {
                s_ps_zone = 0;
            }
            audio_play_click();
        } else if (s_ps_zone == 2 && strcmp(tabname, "INFO") == 0) {
            if (s_ps_tab_row == 1) {
                s_ps_tab_row = 0;
                audio_play_click();
            } else {
                s_ps_zone = 0;
                audio_play_click();
            }
        } else if (s_ps_zone == 2 || s_ps_zone == 3) {
            s_ps_zone = 0;
            audio_play_click();
        }
    }
    if (strcmp(tabname, "OPTIONS") == 0) {
        if (s_ps_tab_row < s_ps_opt_scroll) s_ps_opt_scroll = s_ps_tab_row;
        if (s_ps_tab_row >= s_ps_opt_scroll + opt_vis) s_ps_opt_scroll = s_ps_tab_row - opt_vis + 1;
    }
    if (input_accept_pressed()) {
        if (s_ps_zone == 0) {
            audio_play_ps_click();
            launcher_launch_game(g);
            return;
        } else if (s_ps_zone == 1) {
            if (tab_row_cnt > 0) {
                s_ps_zone = 2;
                s_ps_tab_row = 0;
                s_ps_opt_scroll = 0;
                audio_play_click();
            }
        } else if (s_ps_zone == 2) {
            audio_play_click();
            if (strcmp(tabname, "INFO") == 0) {
                if (has_sz && s_ps_tab_row == 1) start_game_size_check(g);
                else config_show_info_toggle(focused_game_mut());
                return;
            } else if (strcmp(tabname, "ARTWORK") == 0) {
                static const int ps_kinds[6] = { -1, 0, 4, 3, 1, 2 };
                if (s_ps_tab_row == 0) open_dl_art_dd(1, 0);
                else if (s_ps_tab_row >= 1 && s_ps_tab_row < 6) open_art_src_dd(1, s_ps_tab_row, g, ps_kinds[s_ps_tab_row]);
                else if (s_ps_tab_row == 6) open_crop_pick_dd(1, 6);
            } else if (strcmp(tabname, "CATEGORY") == 0) {
                if (s_ps_tab_row == 2) open_cat_core_dd(1, 2, g);
                else if (s_ps_tab_row == 1) open_cat_col_dd(g);
                else open_ovr_cat_dd(1, 0, g);
            } else if (strcmp(tabname, "OPTIONS") == 0 && s_ps_tab_row < opt_cnt) {
                exec_m20_action(g, opt_rows[s_ps_tab_row].act, true);
                return;
            }
        } else if (s_ps_zone == 3) {
            audio_play_click();
            cache_toggle_favorite(g);
            return;
        }
    }
    const InputState *in = input_get();
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        float tx = (float)in->touch_x, ty = (float)in->touch_y;
        if (tx >= s_ps_heart_x - 8.0f && tx <= s_ps_heart_x + 32.0f &&
            ty >= s_ps_heart_y - 8.0f && ty <= s_ps_heart_y + 32.0f) {
            s_ps_zone = 3;
            audio_play_click();
            cache_toggle_favorite(g);
            return;
        }
        if (tx >= btn_x && tx <= btn_x + btn_w && ty >= play_y && ty <= play_y + btn_h) {
            audio_play_ps_click(); launcher_launch_game(g); return;
        } else if (ty >= tab_pill_y - 4.0f && ty <= tab_pill_y + tab_pill_h + 4.0f) {
            float tpw = wide_tabs ? (tab_strip_w - (float)(nt - 1) * tab_pill_gap) / (float)nt : 134.0f;
            float total_tw = (float)nt * tpw + (float)(nt - 1) * tab_pill_gap;
            float tab_cur_x = wide_tabs ? tab_strip_x
                                        : (main_x + floorf((main_w - total_tw) * 0.5f));
            for (int i = 0; i < nt; i++) {
                if (tx >= tab_cur_x && tx <= tab_cur_x + tpw) {
                    s_ps_tab = i; s_ps_tab_row = 0; s_ps_opt_scroll = 0;
                    s_ps_zone = 1;
                    audio_play_click();
                    break;
                }
                tab_cur_x += tpw + tab_pill_gap;
            }
        } else if (strcmp(tabname, "INFO") == 0) {
            float iy = xs ? 424.0f : (nsw ? 432.0f : 436.0f);
            float ih = xs ? 36.0f : 34.0f;
            float pad = xs ? 12.0f : (nsw ? 14.0f : 16.0f);
            float bx0 = main_x + pad, total_w = main_w - pad * 2.0f;
            const float sz_gap = 8.0f, sz_w = 122.0f;
            float info_w = has_sz ? (total_w - sz_w - sz_gap) : total_w;
            if (ty >= iy && ty <= iy + ih) {
                if (tx >= bx0 && tx <= bx0 + info_w) {
                    s_ps_zone = 2; s_ps_tab_row = 0; audio_play_click();
                    config_show_info_toggle(focused_game_mut());
                } else if (has_sz && tx >= bx0 + total_w - sz_w && tx <= bx0 + total_w) {
                    s_ps_zone = 2; s_ps_tab_row = 1; audio_play_click();
                    start_game_size_check(g);
                }
            }
        } else if (strcmp(tabname, "ARTWORK") == 0 && tx >= main_x && tx <= main_x + main_w &&
                   ty >= tab_row_y0 && ty <= tab_row_y0 + 7.0f * art_rh) {
            static const int ps_kinds[6] = { -1, 0, 4, 3, 1, 2 };
            int r = (int)((ty - tab_row_y0) / art_rh);
            if (r >= 0 && r < 7) {
                s_ps_zone = 2; s_ps_tab_row = r; audio_play_click();
                if (r == 0) open_dl_art_dd(1, 0);
                else if (r < 6) open_art_src_dd(1, r, g, ps_kinds[r]);
                else open_crop_pick_dd(1, 6);
            }
        } else if (strcmp(tabname, "CATEGORY") == 0 && tx >= main_x && tx <= main_x + main_w &&
                   ty >= tab_row_y0 && ty <= tab_row_y0 + (cores_get_system_id_for_apptype(g->app_type) ? 3.0f : 2.0f) * tab_row_h) {
            int r = (int)((ty - tab_row_y0) / tab_row_h);
            int max_cr = cores_get_system_id_for_apptype(g->app_type) ? 2 : 1;
            if (r < 0) r = 0;
            if (r > max_cr) r = max_cr;
            s_ps_zone = 2; s_ps_tab_row = r; audio_play_click();
            if (r == 2) open_cat_core_dd(1, 2, g);
            else if (r == 1) open_cat_col_dd(g);
            else open_ovr_cat_dd(1, 0, g);
        } else if (strcmp(tabname, "OPTIONS") == 0 && tx >= main_x && tx <= main_x + main_w &&
                   ty >= tab_row_y0 && ty <= tab_row_y0 + (float)opt_vis * tab_row_h) {
            int r = s_ps_opt_scroll + (int)((ty - tab_row_y0) / tab_row_h);
            if (r >= 0 && r < opt_cnt) {
                s_ps_zone = 2; s_ps_tab_row = r; audio_play_click();
                exec_m20_action(g, opt_rows[r].act, true);
                return;
            }
        }
    }
}
static vita2d_texture *nsw_info_icon(int id, const GameEntry *g) {
    switch (id) {
        case 0: return g_ui_assets.nsw_grid_controller;
        case 1: return g_ui_assets.nsw_grid_icon;
        case 2: {
            int st = g ? g->compat_status : 0;
            if (st < 0 || st > 3) st = 0;
            return g_ui_assets.compat[st];
        }
        case 3: return g_ui_assets.opt_core;
        default: return g_ui_assets.fb_folder_closed ? g_ui_assets.fb_folder_closed : g_ui_assets.opt_folder;
    }
}
static void nsw_row_sel(float x0, float y0, float x1, float y1, unsigned int hl) {
    det_glide_rect(&x0, &y0, &x1, &y1);
    ui_ps5_round_rect(x0, y0, x1, y1, 4, gfx_rgba(255, 255, 255, 26));
    ui_mf_outline(x0, y0, x1 - x0, y1 - y0, 4, hl, 2, 0);
}
static void nsw_det_draw(GameEntry *g, bool inactive) {
    if (!g) return;
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];
    const float cov_x = 34.0f, cov_y = 94.0f, cov_w = 249.0f, cov_h = 318.0f;
    const float btn_x = 34.0f, btn_w = 249.0f, btn_h = 48.0f, play_y = 424.0f;
    const float main_x = 303.0f, main_w = 621.0f;
    const float tab_x0 = 303.0f, tab_w = 621.0f;
    const float tab_y = 94.0f, tab_h = 35.0f, tab_gap = 10.0f;
    const float panel_y0 = 142.0f, panel_y1 = 472.0f;
    const float row_y0 = 148.0f, row_h = 42.0f;
    int zone = inactive ? -1 : s_ps_zone;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int muted = gfx_rgba(200, 204, 208, 240);
    unsigned int dim   = gfx_rgba(152, 156, 160, 225);
    unsigned int hl    = gfx_rgba(38, 184, 226, 255);
    unsigned int panel_bg = gfx_rgba(30, 33, 37, 225);
    ui_draw_background(g, 0.0f);
    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(14, 16, 20, 150));
    gfx_fill_rect(34.0f, 78.0f, 890.0f, 1.0f, gfx_rgba(150, 154, 160, 170));
    gfx_fill_rect(34.0f, 488.0f, 890.0f, 1.0f, gfx_rgba(150, 154, 160, 170));
    draw_ps5_wrapped_title_with_heart(36.0f, 29.0f, 470.0f, g, &s_ps_heart_x, &s_ps_heart_y);
    if (zone == 3) {
        ui_mf_outline(s_ps_heart_x - 6.0f, s_ps_heart_y - 6.0f, 36.0f, 36.0f, 18, hl, 2, 2);
    }
    {
        const float cy = 44.0f;
        if (sys_get_model() != 2) {
            vita2d_texture *bt = (sys_is_battery_charging() && g_ui_assets.bat_ch) ? g_ui_assets.bat_ch : g_ui_assets.bat;
            if (bt) {
                float by = floorf(cy - vita2d_texture_get_height(bt) * 0.5f);
                gfx_draw_image(bt, 924.0f - vita2d_texture_get_width(bt), by);
                if (bt == g_ui_assets.bat)
                    gfx_fill_rect(924.0f - vita2d_texture_get_width(bt) + 3.0f, by + 4.0f,
                                  (float)sys_get_battery_percent() / 5.2f, 8.0f, white);
            }
        }
        int yr, mo, dy, hh, mm, ss;
        sys_get_datetime(&yr, &mo, &dy, &hh, &mm, &ss);
        char tstr[16];
        const char *ap = "";
        if (g_app.cfg.setTime != 0) {
            ap = (hh >= 12) ? "PM" : "AM";
            hh = (hh % 12) ? hh % 12 : 12;
        }
        snprintf(tstr, sizeof(tstr), "%d:%02d", hh, mm);
        float rx = 884.0f;
        if (ap[0]) {
            rx -= (float)gfx_text_width(ap, 12);
            gfx_draw_text(rx, cy - 6.0f, 12, white, ap);
            rx -= 3.0f;
        }
        gfx_draw_text(rx - (float)gfx_text_width(tstr, 18), cy - 12.0f, 18, white, tstr);
        if (net_is_wifi_enabled() && g_ui_assets.wifi) {
            gfx_draw_image(g_ui_assets.wifi,
                           floorf(795.0f - vita2d_texture_get_width(g_ui_assets.wifi) * 0.5f),
                           floorf(cy - vita2d_texture_get_height(g_ui_assets.wifi) * 0.5f));
        }
    }
    ui_ps5_round_rect(cov_x + 2.0f, cov_y + 3.0f, cov_x + cov_w + 2.0f, cov_y + cov_h + 5.0f, 12, gfx_rgba(0, 0, 0, 110));
    {
        const char *ps_cov_p = ui_game_cover_path(g, 1);
        const vita2d_texture *cov = ps_cov_p[0] ? async_tex_request(ps_cov_p) : NULL;
        if (!cov) cov = g_ui_assets.noimg;
        if (cov) {
            ui_draw_cover_rounded_game(g, cov, cov_x, cov_y, cov_w, cov_h, 1, 12, false, -1, 0xFFFFFFFFU);
        } else {
            ui_ps5_round_rect(cov_x, cov_y, cov_x + cov_w, cov_y + cov_h, 8, gfx_rgba(24, 26, 30, 230));
        }
    }
    ui_mf_outline(cov_x, cov_y, cov_w, cov_h, 12, gfx_rgba(255, 255, 255, 60), 1, 0);
    {
        bool play_sel = (zone == 0);
        float psc = (play_sel && input_held(g_app.cfg.setSwap_X_O_buttons ? SCE_CTRL_CIRCLE : SCE_CTRL_CROSS)) ? 0.97f : 1.0f;
        float pbx = btn_x + btn_w * (1.0f - psc) * 0.5f;
        float pby = play_y + btn_h * (1.0f - psc) * 0.5f;
        float pbw = btn_w * psc, pbh = btn_h * psc;
        if (play_sel) {
            ui_ps5_round_rect(pbx - 2.0f, pby - 1.0f, pbx + pbw + 2.0f, pby + pbh + 3.0f, 26, hl);
            ui_ps5_round_rect(pbx - 0.0f, pby + 1.0f, pbx + pbw, pby + pbh + 1.0f, 24, gfx_rgba(27, 29, 33, 255));
        }
        ui_ps5_round_rect(pbx + 1.0f, pby + 2.0f, pbx + pbw - 1.0f, pby + pbh, 23, play_sel ? white : gfx_rgba(48, 51, 56, 255));
        const char *pl = lang_get(LK_Play_Game);
        int lw = gfx_text_width(pl, 18);
        float gx = pbx + floorf((pbw - (20.0f + 10.0f + (float)lw)) * 0.5f);
        float cy = pby + 1.0f + pbh * 0.5f;
        if (g_ui_assets.btn_x)
            gfx_draw_image_scaled(g_ui_assets.btn_x, gx, cy - 10.0f, 20.0f, 20.0f, play_sel ? gfx_rgba(20, 22, 26, 255) : white);
        gfx_draw_text(gx + 30.0f, cy - 12.0f, 18, play_sel ? gfx_rgba(20, 22, 26, 255) : white, pl);
    }
    {
        float sx = btn_x + 4.0f, sy = 502.0f;
        if (g->is_cartridge && g_ui_assets.cart_on) {
            gfx_draw_image_scaled(g_ui_assets.cart_on, sx, sy, 22.0f, 22.0f, white);
            sx += 28.0f;
        }
        if (g->is_hidden && g_ui_assets.opt_hide) {
            gfx_draw_image_scaled(g_ui_assets.opt_hide, sx, sy, 22.0f, 22.0f, muted);
        } else if (g->is_hidden && g_ui_assets.hidden_large) {
            gfx_draw_image_scaled(g_ui_assets.hidden_large, sx, sy, 22.0f, 22.0f, white);
        }
    }
    {
        static float s_nsw_tab_x = -1.0f;
        float tpw = ((tab_w - (float)(nt - 1) * tab_gap) / (float)nt);
        float tgt_bx = tab_x0 + (float)s_ps_tab * (tpw + tab_gap);
        if (s_nsw_tab_x < 0.0f) s_nsw_tab_x = tgt_bx;
        else { float d = tgt_bx - s_nsw_tab_x; s_nsw_tab_x = (fabsf(d) < 0.8f) ? tgt_bx : (s_nsw_tab_x + d * 0.42f); }
        float bx = tab_x0;
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_ps_tab);
            unsigned int bg = (on && zone != 1) ? gfx_rgba(86, 90, 97, 255) : gfx_rgba(48, 51, 56, 255);
            ui_ps5_round_rect(bx, tab_y, bx + tpw, tab_y + tab_h, 17, bg);
            bx += tpw + tab_gap;
        }
        if (zone == 1) {
            float tsc = ui_press_scale(true);
            float pw = tpw * tsc, ph = tab_h * tsc;
            float gx = floorf(s_nsw_tab_x + 0.5f) + (tpw - pw) * 0.5f;
            float gy = tab_y + (tab_h - ph) * 0.5f;
            ui_ps5_round_rect(gx - 3.0f, gy - 3.0f, gx + pw + 3.0f, gy + ph + 3.0f, 20, hl);
            ui_ps5_round_rect(gx - 1.0f, gy - 1.0f, gx + pw + 1.0f, gy + ph + 1.0f, 19, gfx_rgba(27, 29, 33, 255));
            ui_ps5_round_rect(gx + 1.0f, gy + 1.0f, gx + pw - 1.0f, gy + ph - 1.0f, 17, gfx_rgba(244, 246, 248, 250));
        }
        bx = tab_x0;
        for (int i = 0; i < nt; i++) {
            bool foc = (i == s_ps_tab && zone == 1);
            unsigned int fg = foc ? gfx_rgba(18, 20, 24, 255) : gfx_rgba(222, 226, 230, 250);
            gfx_draw_text_center(bx + tpw * 0.5f, tab_y + 8.0f, 15, fg, det_tab_fit(det_tab_label(tabs[i]), 15, tpw - 10.0f));
            bx += tpw + tab_gap;
        }
    }
    ui_ps5_round_rect(main_x, panel_y0, main_x + main_w, panel_y1, 12, panel_bg);
    ui_mf_outline(main_x, panel_y0, main_w, panel_y1 - panel_y0, 12, gfx_rgba(160, 164, 168, 110), 1, 0);
    if (strcmp(tabname, "INFO") == 0) {
        const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
        if (!sys_lbl || !sys_lbl[0]) sys_lbl = "PS Vita";
        const char *k[5] = { "System", "App ID", "Compat", "Version", "Path" };
        const char *v[5] = { sys_lbl, g->name, ui_compat_label(g->compat_status),
                             s_cached_ver[0] ? s_cached_ver : "--",
                             g->game_path[0] ? g->game_path : "--" };
        int st = g->compat_status;
        unsigned int dot = st == 3 ? gfx_rgba(245, 96, 112, 255) : gfx_rgba(64, 214, 122, 255);
        for (int i = 0; i < 5; i++) {
            float ty = 160.0f + 31.0f * i;
            float vx = main_x + 164.0f;
            gfx_draw_text(main_x + 26.0f, ty, 16, dim, k[i]);
            if (i == 0) {
                vita2d_texture *ic = nsw_info_icon(0, g);
                if (ic) {
                    float iw = (float)vita2d_texture_get_width(ic), ih = (float)vita2d_texture_get_height(ic);
                    float k_ = fminf(26.0f / iw, 22.0f / ih);
                    gfx_draw_image_scaled(ic, vx, floorf(ty + 10.0f - ih * k_ * 0.5f), iw * k_, ih * k_, white);
                    vx += iw * k_ + 7.0f;
                }
            }
            gfx_draw_text_clipped(vx, ty, main_x + main_w - 24.0f - vx, 16, white, v[i]);
            if (i == 2 && st > 0) gfx_draw_circle(vx + gfx_text_width(v[i], 16) + 11.0f, ty + 10.0f, 4.0f, dot);
        }
        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
        const float dx = main_x + 26.0f, dw = main_w - 52.0f, dy0 = 328.0f;
        gfx_fill_rect(dx, 316.0f, dw, 1.0f, gfx_rgba(255, 255, 255, 36));
        if (dst == GDESC_READY && desc[0]) {
            gfx_draw_text_wrapped(dx, dy0, dw, 25.0f, 18, gfx_rgba(228, 232, 236, 250), desc, 4);
        } else {
            gfx_draw_text(dx, dy0, 18, dim, dst == GDESC_LOADING ? lang_get(LK_Loading_description) : lang_get(LK_No_description));
        }
        {
            float iy = 432.0f, ih = 34.0f;
            bool has_sz = det_has_size_btn(g);
            float bx0 = main_x + 14.0f, total_w = main_w - 28.0f;
            const float sz_gap = 8.0f, sz_w = 122.0f;
            float info_w = has_sz ? (total_w - sz_w - sz_gap) : total_w;
            bool sel0 = (zone == 2 && (!has_sz || s_ps_tab_row == 0));
            bool sel1 = (zone == 2 && has_sz && s_ps_tab_row == 1);
            if (sel0) nsw_row_sel(bx0, iy, bx0 + info_w, iy + ih, hl);
            else gfx_fill_rect(bx0, iy, info_w, ih, gfx_rgba(255, 255, 255, 14));
            const char *val = config_show_info_get(focused_game_mut()) ? "On" : "Off";
            float val_w = (float)gfx_text_width(val, 16);
            char ilbl[64];
            gfx_fit_text(ilbl, sizeof(ilbl), "Show Info in Main Screen", 16, info_w - val_w - 40.0f);
            gfx_draw_text(main_x + 26.0f, iy + 7.0f, 16, sel0 ? white : muted, ilbl);
            det_value(main_x + 26.0f + (float)gfx_text_width(ilbl, 16) + 12.0f, bx0 + info_w - 14.0f, iy + 7.0f, 16, white, val);
            if (has_sz) {
                float sx = bx0 + total_w - sz_w;
                if (sel1) nsw_row_sel(sx, iy, sx + sz_w, iy + ih, hl);
                else gfx_fill_rect(sx, iy, sz_w, ih, gfx_rgba(255, 255, 255, 14));
                gfx_draw_text_center(sx + sz_w * 0.5f, iy + 7.0f, 16, sel1 ? white : muted, det_size_btn_label(g));
            }
        }
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background"
                           : ((s_det_imgcat == 3) ? "Logo" : "Extra Wallpapers")));
        const char *labels[7] = { lang_get(LK_Download_Artwork), lang_get(LK_Portrait_Cover), lang_get(LK_Square_Cover), lang_get(LK_Enlarged_Cover), lang_get(LK_Background_Source), lang_get(LK_Logo_Source), "Crop & Adjust" };
        const char *vals[7] = {
            base_a,
            config_art_source_name(config_get_art_source(g->name, 0)),
            config_art_source_name(config_get_art_source(g->name, 4)),
            config_art_source_name(config_get_art_source(g->name, 3)),
            config_art_source_name(config_get_art_source(g->name, 1)),
            art_picker_src_label(2, config_get_art_source(g->name, 2)),
            ""
        };
        float xs_art_rh = 39.0f;
        for (int r = 0; r < 7; r++) {
            float ry = row_y0 + 6.0f + (float)r * xs_art_rh;
            bool sel = (zone == 2 && s_ps_tab_row == r);
            if (sel) {
                nsw_row_sel(main_x + 14.0f, ry, main_x + main_w - 14.0f, ry + xs_art_rh - 4.0f, hl);
            } else if (r + 1 < 7) {
                gfx_fill_rect(main_x + 22.0f, ry + xs_art_rh - 2.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 24));
            }
            gfx_draw_text(main_x + 30.0f, ry + 8.0f, 16, sel ? white : muted, labels[r]);
            if (vals[r][0]) det_value(main_x + 30.0f + (float)gfx_text_width(labels[r], 16) + 16.0f, main_x + main_w - 46.0f, ry + 9.0f, 15, white, vals[r]);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 14.0f, sel ? white : muted);
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        float ry = row_y0 + 6.0f;
        bool sel = (zone == 2 && s_ps_tab_row == 0);
        if (sel) {
            nsw_row_sel(main_x + 14.0f, ry, main_x + main_w - 14.0f, ry + row_h - 4.0f, hl);
        }
        const char *val_s = ovr_name(cur_ov);
        gfx_draw_text(main_x + 30.0f, ry + 10.0f, 17, sel ? white : muted, "Override Category");
        det_value(main_x + 30.0f + (float)gfx_text_width("Override Category", 17) + 16.0f, main_x + main_w - 46.0f, ry + 10.0f, 17, white, val_s);
        mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 17.0f, sel ? white : muted);
        {
            float ay = ry + row_h;
            bool sel2 = (zone == 2 && s_ps_tab_row == 1);
            if (sel2) nsw_row_sel(main_x + 14.0f, ay, main_x + main_w - 14.0f, ay + row_h - 4.0f, hl);
            gfx_draw_text(main_x + 30.0f, ay + 10.0f, 17, sel2 ? white : muted, lang_get(LK_Add_to_collection));
        }
        if (cores_get_system_id_for_apptype(g->app_type) != NULL) {
            float ky = ry + 2.0f * row_h;
            bool sel3 = (zone == 2 && s_ps_tab_row == 2);
            if (sel3) nsw_row_sel(main_x + 14.0f, ky, main_x + main_w - 14.0f, ky + row_h - 4.0f, hl);
            char cval[96];
            cat_core_value_str(g, cval, sizeof(cval));
            gfx_draw_text(main_x + 30.0f, ky + 10.0f, 17, sel3 ? white : muted, lang_get(LK_Core_colon));
            det_value(main_x + 30.0f + (float)gfx_text_width(lang_get(LK_Core_colon), 17) + 16.0f, main_x + main_w - 46.0f, ky + 10.0f, 17, white, cval);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ky + 17.0f, sel3 ? white : muted);
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        const int opt_vis = 6;
        int end_opt = s_ps_opt_scroll + opt_vis;
        if (end_opt > opt_cnt) end_opt = opt_cnt;
        for (int i = s_ps_opt_scroll; i < end_opt; i++) {
            int vr = i - s_ps_opt_scroll;
            float ry = row_y0 + 6.0f + (float)vr * row_h;
            bool sel = (zone == 2 && s_ps_tab_row == i);
            if (sel) {
                nsw_row_sel(main_x + 14.0f, ry, main_x + main_w - 16.0f, ry + row_h - 4.0f, hl);
            } else if (i + 1 < end_opt) {
                gfx_fill_rect(main_x + 22.0f, ry + row_h - 2.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            }
            unsigned int rcol = (opt_rows[i].act == M20_UNINSTALL)
                              ? (sel ? gfx_rgba(255, 118, 130, 255) : gfx_rgba(245, 96, 112, 235))
                              : (sel ? white : muted);
            draw_ps5_opt_icon(opt_rows[i].act, main_x + 26.0f, ry + 10.0f, rcol, g);
            if (opt_rows[i].act == M20_COMPAT) {
                const char *cv = ui_compat_label(g->compat_status);
                gfx_draw_text(main_x + 62.0f, ry + 11.0f, 17, rcol, "Compatibility");
                det_value(main_x + 62.0f + (float)gfx_text_width("Compatibility", 17) + 16.0f, main_x + main_w - 48.0f, ry + 11.0f, 17, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 18.0f, rcol);
            } else if (opt_rows[i].act == M20_CART_COLOR) {
                const char *cv = cart_3d_color_name(config_cart_color_get(g));
                gfx_draw_text(main_x + 62.0f, ry + 11.0f, 17, rcol, "Cartridge Color");
                det_value(main_x + 62.0f + (float)gfx_text_width("Cartridge Color", 17) + 16.0f, main_x + main_w - 48.0f, ry + 11.0f, 17, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 18.0f, rcol);
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                const char *cv = cname[0] ? cname : lang_get(LK_Use_Global);
                gfx_draw_text(main_x + 62.0f, ry + 11.0f, 17, rcol, lang_get(LK_Emulator_Core));
                det_value(main_x + 62.0f + (float)gfx_text_width(lang_get(LK_Emulator_Core), 17) + 16.0f, main_x + main_w - 34.0f, ry + 12.0f, 16, white, cv);
            } else {
                gfx_draw_text_clipped(main_x + 62.0f, ry + 11.0f, main_w - 92.0f, 17, rcol, opt_rows[i].label);
            }
        }
        if (opt_cnt > opt_vis) {
            float track_y = row_y0 + 8.0f;
            float track_h = (float)opt_vis * row_h - 14.0f;
            float thumb_h = fmaxf(28.0f, track_h * ((float)opt_vis / (float)opt_cnt));
            float frac = (float)s_ps_opt_scroll / (float)(opt_cnt - opt_vis);
            float thumb_y = track_y + frac * (track_h - thumb_h);
            ui_ps5_round_rect(main_x + main_w - 10.0f, track_y, main_x + main_w - 6.0f, track_y + track_h, 2, gfx_rgba(255, 255, 255, 24));
            ui_ps5_round_rect(main_x + main_w - 10.0f, thumb_y, main_x + main_w - 6.0f, thumb_y + thumb_h, 2, gfx_rgba(255, 255, 255, 130));
        }
    }
    if (!inactive) {
        const char *xlbl = (zone == 0) ? lang_get(LK_Launch)
                         : ((zone == 3) ? lang_get(LK_Favorites) : lang_get(LK_Select));
        const vita2d_texture *ic[2] = { g_ui_assets.btn_o, g_ui_assets.btn_x };
        const char *lb[2] = { mskin_o_label(), xlbl };
        float xr = 924.0f;
        for (int i = 0; i < (zone == 0 ? 1 : 2); i++) {
            float tx = xr - (float)gfx_text_width(lb[i], 15);
            gfx_draw_text(tx, 505.0f, 15, white, lb[i]);
            if (ic[i]) gfx_draw_image_scaled(ic[i], tx - 25.0f, 506.0f, 18.0f, 18.0f, white);
            xr = tx - 25.0f - 24.0f;
        }
    }
}
static void xish_det_draw(GameEntry *g, bool inactive) {
    if (!g) return;
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];
    const float cov_x = 40.0f, cov_y = 80.0f, cov_w = 238.0f, cov_h = 336.0f;
    const float btn_x = 40.0f, btn_w = 238.0f, btn_h = 48.0f, play_y = 432.0f;
    const float main_x = 304.0f, main_w = 615.0f;
    const float tab_x0 = 304.0f, tab_w = 615.0f;
    const float tab_y = 132.0f, tab_h = 31.0f, tab_gap = 10.0f;
    const float panel_y0 = 178.0f, panel_y1 = 479.0f;
    const float row_y0 = 190.0f, row_h = 46.0f;
    int zone = inactive ? -1 : s_ps_zone;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int muted = gfx_rgba(196, 202, 198, 240);
    unsigned int dim   = gfx_rgba(150, 158, 154, 230);
    unsigned int hl    = ui_xbox_hl(255);
    unsigned int panel_bg = gfx_rgba(20, 24, 22, 226);
    unsigned int line  = gfx_rgba(255, 255, 255, 30);
    ui_draw_background(g, 0.0f);
    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(5, 9, 7, 168));
    gfx_draw_gradient_v(0.0f, 0.0f, SCREEN_W, 90.0f, gfx_rgba(2, 5, 3, 170), gfx_rgba(2, 5, 3, 0));
    gfx_draw_gradient_v(0.0f, SCREEN_H - 90.0f, SCREEN_W, 90.0f, gfx_rgba(2, 5, 3, 0), gfx_rgba(2, 5, 3, 190));
    {
        const float cy = 40.0f;
        vita2d_texture *av = g_ui_assets.xish_avatar ? g_ui_assets.xish_avatar : g_ui_assets.user_circle;
        if (av) gfx_draw_image_scaled(av, 40.0f, cy - 14.0f, 28.0f, 28.0f, white);
        float rx = 919.0f;
        if (sys_get_model() != 2) {
            vita2d_texture *bt = (sys_is_battery_charging() && g_ui_assets.bat_ch) ? g_ui_assets.bat_ch : g_ui_assets.bat;
            if (bt) {
                float by = floorf(cy - vita2d_texture_get_height(bt) * 0.5f);
                gfx_draw_image(bt, rx - vita2d_texture_get_width(bt), by);
                if (bt == g_ui_assets.bat)
                    gfx_fill_rect(rx - vita2d_texture_get_width(bt) + 3.0f, by + 4.0f,
                                  (float)sys_get_battery_percent() / 5.2f, 8.0f, white);
                rx -= vita2d_texture_get_width(bt) + 16.0f;
            }
        }
        int yr, mo, dy, hh, mm, ss;
        sys_get_datetime(&yr, &mo, &dy, &hh, &mm, &ss);
        char tstr[16];
        const char *ap = "";
        if (g_app.cfg.setTime != 0) {
            ap = (hh >= 12) ? "PM" : "AM";
            hh = (hh % 12) ? hh % 12 : 12;
        }
        snprintf(tstr, sizeof(tstr), "%d:%02d", hh, mm);
        if (ap[0]) {
            rx -= (float)gfx_text_width(ap, 12);
            gfx_draw_text(rx, cy - 6.0f, 12, white, ap);
            rx -= 4.0f;
        }
        rx -= (float)gfx_text_width(tstr, 18);
        gfx_draw_text(rx, cy - 12.0f, 18, white, tstr);
        if (net_is_wifi_enabled() && g_ui_assets.wifi) {
            gfx_draw_image(g_ui_assets.wifi,
                           floorf(rx - 18.0f - vita2d_texture_get_width(g_ui_assets.wifi) * 0.5f),
                           floorf(cy - vita2d_texture_get_height(g_ui_assets.wifi) * 0.5f));
        }
    }
    ui_ps5_round_rect(cov_x + 2.0f, cov_y + 3.0f, cov_x + cov_w + 2.0f, cov_y + cov_h + 5.0f, 10, gfx_rgba(0, 0, 0, 110));
    {
        const char *cp = ui_game_cover_path(g, 1);
        const vita2d_texture *cov = cp[0] ? async_tex_request(cp) : NULL;
        if (!cov) cov = g_ui_assets.noimg;
        if (cov) ui_draw_cover_rounded_game(g, cov, cov_x, cov_y, cov_w, cov_h, 1, 10, false, -1, 0xFFFFFFFFU);
        else ui_ps5_round_rect(cov_x, cov_y, cov_x + cov_w, cov_y + cov_h, 10, gfx_rgba(34, 38, 52, 235));
    }
    ui_mf_outline(cov_x, cov_y, cov_w, cov_h, 10, gfx_rgba(255, 255, 255, 50), 1, 0);
    {
        bool sel = (zone == 0);
        ui_ps5_round_rect(btn_x, play_y, btn_x + btn_w, play_y + btn_h, 8, gfx_rgba(30, 34, 38, 240));
        ui_mf_outline(btn_x, play_y, btn_w, btn_h, 8, sel ? hl : gfx_rgba(255, 255, 255, 34), sel ? 2 : 1, 0);
        const char *pl = lang_get(LK_Play_Game);
        int lw = gfx_text_width(pl, 18);
        float gx = btn_x + floorf((btn_w - (22.0f + 10.0f + (float)lw)) * 0.5f);
        float cy = play_y + btn_h * 0.5f;
        if (g_ui_assets.btn_x)
            gfx_draw_image_scaled(g_ui_assets.btn_x, gx, cy - 11.0f, 22.0f, 22.0f, sel ? hl : muted);
        gfx_draw_text(gx + 32.0f, cy - 12.0f, 18, white, pl);
    }
    {
        float sx = btn_x + 4.0f, sy = 500.0f;
        if (g->is_cartridge && g_ui_assets.cart_on) {
            gfx_draw_image_scaled(g_ui_assets.cart_on, sx, sy, 22.0f, 22.0f, white);
            sx += 28.0f;
        }
        if (g->is_hidden && g_ui_assets.opt_hide)
            gfx_draw_image_scaled(g_ui_assets.opt_hide, sx, sy, 22.0f, 22.0f, muted);
        else if (g->is_hidden && g_ui_assets.hidden_large)
            gfx_draw_image_scaled(g_ui_assets.hidden_large, sx, sy, 22.0f, 22.0f, white);
    }
    {
        char tt[160];
        const char *title = g->apptitle[0] ? g->apptitle : g->name;
        gfx_fit_text(tt, sizeof(tt), title, 26, main_w - 48.0f);
        gfx_draw_text(main_x + 1.0f, 85.0f, 26, gfx_rgba(0, 0, 0, 170), tt);
        gfx_draw_text(main_x, 84.0f, 26, white, tt);
        float hx = main_x + (float)gfx_text_width(tt, 26) + 12.0f;
        float hy = 86.0f;
        if (hx > main_x + main_w - 26.0f) hx = main_x + main_w - 26.0f;
        vita2d_texture *heart = g->is_favourite
            ? (g_ui_assets.opt_heart_on ? g_ui_assets.opt_heart_on : g_ui_assets.fav_large_on)
            : (g_ui_assets.opt_heart_off ? g_ui_assets.opt_heart_off : g_ui_assets.fav_large_off);
        if (heart)
            gfx_draw_image_scaled(heart, hx, hy, 24.0f, 24.0f,
                                  g->is_favourite ? gfx_rgba(255, 92, 118, 255) : gfx_rgba(255, 255, 255, 190));
        s_ps_heart_x = hx;
        s_ps_heart_y = hy;
        if (zone == 3) ui_mf_outline(hx - 6.0f, hy - 6.0f, 36.0f, 36.0f, 18, hl, 2, 2);
    }
    {
        static float s_xs_tab_x = -1.0f;
        float tpw = (tab_w - (float)(nt - 1) * tab_gap) / (float)nt;
        float tgt_bx = tab_x0 + (float)s_ps_tab * (tpw + tab_gap);
        if (s_xs_tab_x < 0.0f) s_xs_tab_x = tgt_bx;
        else { float d = tgt_bx - s_xs_tab_x; s_xs_tab_x = (fabsf(d) < 0.8f) ? tgt_bx : (s_xs_tab_x + d * 0.42f); }
        float bx = tab_x0;
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_ps_tab);
            unsigned int bg = on ? gfx_rgba(58, 66, 62, 250) : gfx_rgba(30, 35, 33, 240);
            ui_ps5_round_rect(bx, tab_y, bx + tpw, tab_y + tab_h, 8, bg);
            ui_mf_outline(bx, tab_y, tpw, tab_h, 8, gfx_rgba(255, 255, 255, on ? 60 : 34), 1, 0);
            gfx_draw_text_center(bx + tpw * 0.5f, tab_y + 7.0f, 15, on ? white : muted, det_tab_fit(det_tab_label(tabs[i]), 15, tpw - 10.0f));
            bx += tpw + tab_gap;
        }
        if (zone == 1) {
            float tsc = ui_press_scale(true);
            float pw = tpw * tsc, ph = tab_h * tsc;
            float gx = floorf(s_xs_tab_x + 0.5f) + (tpw - pw) * 0.5f;
            float gy = tab_y + (tab_h - ph) * 0.5f;
            ui_mf_outline(gx, gy, pw, ph, 8, hl, 2, 0);
        }
    }
    ui_ps5_round_rect(main_x, panel_y0, main_x + main_w, panel_y1, 10, panel_bg);
    ui_mf_outline(main_x, panel_y0, main_w, panel_y1 - panel_y0, 10, gfx_rgba(255, 255, 255, 46), 1, 0);
    if (strcmp(tabname, "INFO") == 0) {
        const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
        if (!sys_lbl || !sys_lbl[0]) sys_lbl = "PS Vita";
        const char *k[5] = { "System", "App ID", "Compat", "Version", "Path" };
        const char *v[5] = { sys_lbl, g->name, ui_compat_label(g->compat_status),
                             s_cached_ver[0] ? s_cached_ver : "--",
                             g->game_path[0] ? g->game_path : "--" };
        int st = g->compat_status;
        unsigned int dot = st == 3 ? gfx_rgba(245, 96, 112, 255) : gfx_rgba(64, 214, 122, 255);
        const float lx = main_x + 24.0f, vx0 = main_x + 160.0f, rh = 40.0f, top = panel_y0 + 6.0f;
        for (int i = 0; i < 5; i++) {
            float ry = top + rh * (float)i;
            float ty = ry + 11.0f;
            float vx = vx0;
            gfx_draw_text(lx, ty, 16, dim, k[i]);
            if (i == 0) {
                vita2d_texture *ic = nsw_info_icon(0, g);
                if (ic) {
                    float iw = (float)vita2d_texture_get_width(ic), ih = (float)vita2d_texture_get_height(ic);
                    float kk = fminf(26.0f / iw, 20.0f / ih);
                    gfx_draw_image_scaled(ic, vx, floorf(ty + 10.0f - ih * kk * 0.5f), iw * kk, ih * kk, white);
                    vx += iw * kk + 8.0f;
                }
            } else if (i == 2 && st > 0) {
                gfx_draw_circle(vx + 5.0f, ty + 10.0f, 5.0f, dot);
                vx += 18.0f;
            }
            gfx_draw_text_clipped(vx, ty, main_x + main_w - 24.0f - vx, 17, white, v[i]);
            gfx_fill_rect(main_x + 18.0f, ry + rh - 1.0f, main_w - 36.0f, 1.0f, line);
        }
        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
        float dy = top + rh * 5.0f + 12.0f;
        gfx_draw_text(lx, dy, 16, dim, "Description");
        if (dst == GDESC_READY && desc[0])
            gfx_draw_text_wrapped(vx0, dy, main_x + main_w - 24.0f - vx0, 22.0f, 16, gfx_rgba(228, 232, 230, 250), desc, 2);
        else
            gfx_draw_text(vx0, dy, 16, dim, dst == GDESC_LOADING ? lang_get(LK_Loading_description) : lang_get(LK_No_description));
        {
            float iy = 424.0f, ih = 36.0f;
            bool has_sz = det_has_size_btn(g);
            float bx0 = main_x + 12.0f, total_w = main_w - 24.0f;
            const float sz_gap = 8.0f, sz_w = 122.0f;
            float info_w = has_sz ? (total_w - sz_w - sz_gap) : total_w;
            bool sel0 = (zone == 2 && (!has_sz || s_ps_tab_row == 0));
            bool sel1 = (zone == 2 && has_sz && s_ps_tab_row == 1);
            if (!sel0 && !sel1) gfx_fill_rect(main_x + 18.0f, iy, main_w - 36.0f, 1.0f, line);
            if (sel0) nsw_row_sel(bx0, iy + 1.0f, bx0 + info_w, iy + ih - 2.0f, hl);
            else if (has_sz) gfx_fill_rect(bx0, iy + 1.0f, info_w, ih - 3.0f, gfx_rgba(255, 255, 255, 12));
            const char *val = config_show_info_get(focused_game_mut()) ? "On" : "Off";
            float val_w = (float)gfx_text_width(val, 16);
            char ilbl[64];
            gfx_fit_text(ilbl, sizeof(ilbl), "Show Info in Main Screen", 16, info_w - val_w - 42.0f);
            gfx_draw_text(main_x + 28.0f, iy + 9.0f, 16, sel0 ? white : muted, ilbl);
            det_value(main_x + 28.0f + (float)gfx_text_width(ilbl, 16) + 12.0f, bx0 + info_w - 14.0f, iy + 9.0f, 16, white, val);
            if (has_sz) {
                float sx = bx0 + total_w - sz_w;
                if (sel1) nsw_row_sel(sx, iy + 1.0f, sx + sz_w, iy + ih - 2.0f, hl);
                else gfx_fill_rect(sx, iy + 1.0f, sz_w, ih - 3.0f, gfx_rgba(255, 255, 255, 12));
                gfx_draw_text_center(sx + sz_w * 0.5f, iy + 9.0f, 16, sel1 ? white : muted, det_size_btn_label(g));
            }
        }
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background"
                           : ((s_det_imgcat == 3) ? "Logo" : "Extra Wallpapers")));
        const char *labels[7] = { lang_get(LK_Download_Artwork), lang_get(LK_Portrait_Cover), lang_get(LK_Square_Cover), lang_get(LK_Enlarged_Cover), lang_get(LK_Background_Source), lang_get(LK_Logo_Source), "Crop & Adjust" };
        const char *vals[7] = {
            base_a,
            config_art_source_name(config_get_art_source(g->name, 0)),
            config_art_source_name(config_get_art_source(g->name, 4)),
            config_art_source_name(config_get_art_source(g->name, 3)),
            config_art_source_name(config_get_art_source(g->name, 1)),
            art_picker_src_label(2, config_get_art_source(g->name, 2)),
            ""
        };
        float nsw_art_rh = 39.0f;
        for (int r = 0; r < 7; r++) {
            float ry = row_y0 + (float)r * nsw_art_rh;
            bool sel = (zone == 2 && s_ps_tab_row == r);
            if (sel) nsw_row_sel(main_x + 12.0f, ry + 1.0f, main_x + main_w - 12.0f, ry + nsw_art_rh - 2.0f, hl);
            else if (r + 1 < 7) gfx_fill_rect(main_x + 20.0f, ry + nsw_art_rh - 1.0f, main_w - 40.0f, 1.0f, line);
            gfx_draw_text(main_x + 28.0f, ry + 10.0f, 16, sel ? white : muted, labels[r]);
            if (vals[r][0]) det_value(main_x + 28.0f + (float)gfx_text_width(labels[r], 16) + 16.0f, main_x + main_w - 46.0f, ry + 11.0f, 15, white, vals[r]);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 16.0f, sel ? white : muted);
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        float ry = row_y0;
        bool sel = (zone == 2 && s_ps_tab_row == 0);
        if (sel) nsw_row_sel(main_x + 12.0f, ry + 1.0f, main_x + main_w - 12.0f, ry + row_h - 2.0f, hl);
        const char *val_s = ovr_name(cur_ov);
        gfx_draw_text(main_x + 28.0f, ry + 13.0f, 17, sel ? white : muted, "Override Category");
        det_value(main_x + 28.0f + (float)gfx_text_width("Override Category", 17) + 16.0f, main_x + main_w - 46.0f, ry + 13.0f, 17, white, val_s);
        mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 20.0f, sel ? white : muted);
        {
            float ay = ry + row_h;
            bool sel2 = (zone == 2 && s_ps_tab_row == 1);
            if (sel2) nsw_row_sel(main_x + 12.0f, ay + 1.0f, main_x + main_w - 12.0f, ay + row_h - 2.0f, hl);
            gfx_draw_text(main_x + 28.0f, ay + 13.0f, 17, sel2 ? white : muted, lang_get(LK_Add_to_collection));
        }
        if (cores_get_system_id_for_apptype(g->app_type) != NULL) {
            float ky = ry + 2.0f * row_h;
            bool sel3 = (zone == 2 && s_ps_tab_row == 2);
            if (sel3) nsw_row_sel(main_x + 12.0f, ky + 1.0f, main_x + main_w - 12.0f, ky + row_h - 2.0f, hl);
            char cval[96];
            cat_core_value_str(g, cval, sizeof(cval));
            gfx_draw_text(main_x + 28.0f, ky + 13.0f, 17, sel3 ? white : muted, lang_get(LK_Core_colon));
            det_value(main_x + 28.0f + (float)gfx_text_width(lang_get(LK_Core_colon), 17) + 16.0f, main_x + main_w - 46.0f, ky + 13.0f, 17, white, cval);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ky + 20.0f, sel3 ? white : muted);
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        const int opt_vis = 6;
        int end_opt = s_ps_opt_scroll + opt_vis;
        if (end_opt > opt_cnt) end_opt = opt_cnt;
        for (int i = s_ps_opt_scroll; i < end_opt; i++) {
            int vr = i - s_ps_opt_scroll;
            float ry = row_y0 + (float)vr * row_h;
            bool sel = (zone == 2 && s_ps_tab_row == i);
            if (sel) nsw_row_sel(main_x + 12.0f, ry + 1.0f, main_x + main_w - 16.0f, ry + row_h - 2.0f, hl);
            else if (i + 1 < end_opt) gfx_fill_rect(main_x + 20.0f, ry + row_h - 1.0f, main_w - 40.0f, 1.0f, line);
            unsigned int rcol = (opt_rows[i].act == M20_UNINSTALL)
                              ? (sel ? gfx_rgba(255, 118, 130, 255) : gfx_rgba(245, 96, 112, 235))
                              : (sel ? white : muted);
            draw_ps5_opt_icon(opt_rows[i].act, main_x + 26.0f, ry + 11.0f, rcol, g);
            if (opt_rows[i].act == M20_COMPAT) {
                const char *cv = ui_compat_label(g->compat_status);
                gfx_draw_text(main_x + 62.0f, ry + 13.0f, 17, rcol, "Compatibility");
                det_value(main_x + 62.0f + (float)gfx_text_width("Compatibility", 17) + 16.0f, main_x + main_w - 48.0f, ry + 13.0f, 17, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 20.0f, rcol);
            } else if (opt_rows[i].act == M20_CART_COLOR) {
                const char *cv = cart_3d_color_name(config_cart_color_get(g));
                gfx_draw_text(main_x + 62.0f, ry + 13.0f, 17, rcol, "Cartridge Color");
                det_value(main_x + 62.0f + (float)gfx_text_width("Cartridge Color", 17) + 16.0f, main_x + main_w - 48.0f, ry + 13.0f, 17, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 20.0f, rcol);
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                const char *cv = cname[0] ? cname : lang_get(LK_Use_Global);
                gfx_draw_text(main_x + 62.0f, ry + 13.0f, 17, rcol, lang_get(LK_Emulator_Core));
                det_value(main_x + 62.0f + (float)gfx_text_width(lang_get(LK_Emulator_Core), 17) + 16.0f, main_x + main_w - 34.0f, ry + 14.0f, 16, white, cv);
            } else {
                gfx_draw_text_clipped(main_x + 62.0f, ry + 13.0f, main_w - 92.0f, 17, rcol, opt_rows[i].label);
            }
        }
        if (opt_cnt > opt_vis) {
            float track_y = row_y0 + 4.0f;
            float track_h = (float)opt_vis * row_h - 10.0f;
            float thumb_h = fmaxf(28.0f, track_h * ((float)opt_vis / (float)opt_cnt));
            float frac = (float)s_ps_opt_scroll / (float)(opt_cnt - opt_vis);
            float thumb_y = track_y + frac * (track_h - thumb_h);
            ui_ps5_round_rect(main_x + main_w - 10.0f, track_y, main_x + main_w - 6.0f, track_y + track_h, 2, gfx_rgba(255, 255, 255, 24));
            ui_ps5_round_rect(main_x + main_w - 10.0f, thumb_y, main_x + main_w - 6.0f, thumb_y + thumb_h, 2, gfx_rgba(255, 255, 255, 130));
        }
    }
    if (!inactive) {
        const char *xlbl = (zone == 0) ? lang_get(LK_Launch)
                         : ((zone == 3) ? lang_get(LK_Favorites) : lang_get(LK_Select));
        const vita2d_texture *ic[2] = { g_ui_assets.btn_x, g_ui_assets.btn_o };
        const char *lb[2] = { xlbl, mskin_o_label() };
        float xr = 919.0f;
        for (int i = 0; i < 2; i++) {
            float tx = xr - (float)gfx_text_width(lb[i], 15);
            gfx_draw_text(tx, 505.0f, 15, white, lb[i]);
            if (ic[i]) gfx_draw_image_scaled(ic[i], tx - 25.0f, 506.0f, 18.0f, 18.0f, white);
            xr = tx - 25.0f - 22.0f;
        }
    }
}
static void ps5_det_draw(GameEntry *g, bool inactive) {
    if (det_skin() == 1) { xish_det_draw(g, inactive); return; }
    if (det_skin() == 2) { nsw_det_draw(g, inactive); return; }
    if (!g) return;
    refresh_game_meta_cache(g);
    const char *tabs[4];
    int nt = det_build_tabs(g, tabs);
    if (s_ps_tab >= nt) s_ps_tab = 0;
    const char *tabname = tabs[s_ps_tab];
    const float cov_x = 56.0f, cov_y = 48.0f, cov_w = 236.0f, cov_h = 366.0f;
    const float btn_x = 56.0f, btn_w = 236.0f, btn_h = 48.0f;
    const float play_y = 432.0f;
    const float main_x = 316.0f, main_w = 588.0f;
    const float panel_y0 = 114.0f, panel_y1 = 480.0f;
    const float tab_pill_y = 126.0f, tab_pill_h = 32.0f, tab_pill_w = 134.0f, tab_pill_gap = 12.0f;
    const float tab_div_y = 168.0f, tab_row_y0 = 180.0f, tab_row_h = 46.0f;
    int zone = inactive ? -1 : s_ps_zone;
    bool sw = (det_skin() == 2);
    unsigned int white   = gfx_rgba(255, 255, 255, 255);
    unsigned int muted   = sw ? gfx_rgba(198, 202, 206, 240) : gfx_rgba(182, 188, 200, 235);
    unsigned int dim_txt = sw ? gfx_rgba(152, 156, 160, 225) : gfx_rgba(148, 154, 168, 215);
    unsigned int hl_col  = sw ? gfx_rgba(38, 184, 226, 255) : ui_ps5_hl(255);
    unsigned int panel_bg   = sw ? gfx_rgba(44, 46, 48, 246) : gfx_rgba(14, 15, 22, 218);
    unsigned int panel_edge = sw ? gfx_rgba(150, 154, 158, 150) : gfx_rgba(255, 255, 255, 50);
    ui_draw_background(g, 0.0f);
    if (sw) {
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(26, 28, 30, 208));
    } else {
        gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(8, 10, 16, 146));
        ui_draw_corner_vignette();
    }
    ui_ps5_round_rect(cov_x + 2.0f, cov_y + 4.0f, cov_x + cov_w + 4.0f, cov_y + cov_h + 6.0f, det_r(12), gfx_rgba(0, 0, 0, 115));
    const char *ps_cov_p = ui_game_cover_path(g, 1);
    const vita2d_texture *cov = ps_cov_p[0] ? async_tex_request(ps_cov_p) : NULL;
    if (!cov) cov = g_ui_assets.noimg;
    if (cov) {
        ui_draw_cover_rounded_game(g, cov, cov_x, cov_y, cov_w, cov_h, 1, det_r(10), false, -1, 0xFFFFFFFFU);
    } else {
        ui_ps5_round_rect(cov_x, cov_y, cov_x + cov_w, cov_y + cov_h, det_r(10), gfx_rgba(24, 26, 36, 230));
    }
    ui_mf_outline(cov_x, cov_y, cov_w, cov_h, det_r(10), gfx_rgba(255, 255, 255, 65), 1, 0);
    bool play_sel = (zone == 0);
    if (play_sel) ui_mf_outline(btn_x, play_y, btn_w, btn_h, (int)(btn_h * 0.5f), hl_col, 2, 3);
    ui_ps5_round_rect(btn_x, play_y, btn_x + btn_w, play_y + btn_h, (int)(btn_h * 0.5f),
                      play_sel ? gfx_rgba(202, 208, 218, 168) : gfx_rgba(182, 188, 198, 132));
    {
        const unsigned int pf_ = 24;
        const float isz = 22.0f, igap = 9.0f;
        char ptxt_[64];
        gfx_fit_text(ptxt_, sizeof(ptxt_), lang_get(LK_Play_Game), pf_, btn_w - 70.0f);
        float tw_ = (float)gfx_text_width(ptxt_, pf_);
        float cw_ = (g_ui_assets.btn_x ? (isz + igap) : 0.0f) + tw_;
        float cx_ = btn_x + (btn_w - cw_) * 0.5f;
        float pcy_ = play_y + btn_h * 0.5f;
        if (g_ui_assets.btn_x) {
            gfx_draw_image_scaled(g_ui_assets.btn_x, floorf(cx_ + 0.5f), floorf(pcy_ - isz * 0.525f + 0.5f), isz, isz, gfx_rgba(255, 255, 255, 255));
            cx_ += isz + igap;
        }
        float ty_ = pcy_ - 0.6375f * (float)pf_;
        gfx_draw_text(cx_ + 1.0f, ty_ + 1.0f, pf_, gfx_rgba(0, 0, 0, 95), ptxt_);
        gfx_draw_text(cx_, ty_, pf_, gfx_rgba(255, 255, 255, 255), ptxt_);
    }
    {
        float sx = cov_x + 8.0f, sy = cov_y + 8.0f;
        if (g->is_cartridge && g_ui_assets.cart_on) {
            gfx_draw_image_scaled(g_ui_assets.cart_on, sx, sy, 22.0f, 22.0f, white);
            sx += 28.0f;
        }
        if (g->is_hidden && g_ui_assets.opt_hide) {
            gfx_draw_image_scaled(g_ui_assets.opt_hide, sx, sy, 22.0f, 22.0f, muted);
        } else if (g->is_hidden && g_ui_assets.hidden_large) {
            gfx_draw_image_scaled(g_ui_assets.hidden_large, sx, sy, 22.0f, 22.0f, white);
        }
    }
    float title_y = ((float)gfx_text_width(g->apptitle, 24) > main_w - 40.0f) ? 28.0f : 48.0f;
    float after_title_y = draw_ps5_wrapped_title_with_heart(main_x, title_y, main_w, g, &s_ps_heart_x, &s_ps_heart_y);
    if (zone == 3) {
        ui_mf_outline(s_ps_heart_x - 6.0f, s_ps_heart_y - 6.0f, 36.0f, 36.0f, 18, hl_col, 2, 2);
    }
    {
        const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
        if (!sys_lbl || !sys_lbl[0]) sys_lbl = "PS Vita";
        char sys_up[48];
        int si = 0;
        for (; sys_lbl[si] && si < 47; si++) {
            char ch = sys_lbl[si];
            if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
            sys_up[si] = ch;
        }
        sys_up[si] = '\0';
        float by = after_title_y + 4.0f;
        float bh = 22.0f;
        int sw = gfx_text_width(sys_up, 13);
        float bw = (float)sw + 16.0f;
        ui_ps5_round_rect(main_x, by, main_x + bw, by + bh, det_r(4), gfx_rgba(242, 246, 252, 238));
        gfx_draw_text(main_x + 8.0f, by + 3.0f, 13, gfx_rgba(32, 36, 46, 255), sys_up);
        char mline[256] = "";
        if (s_cached_ver[0]) snprintf(mline, sizeof(mline), "v%s", s_cached_ver);
        if (s_cached_size[0] && g->app_type != 42) {
            if (mline[0]) strncat(mline, "   •   ", sizeof(mline) - strlen(mline) - 1);
            strncat(mline, s_cached_size, sizeof(mline) - strlen(mline) - 1);
        }
        if (s_cached_pt[0]) {
            if (mline[0]) strncat(mline, "   •   ", sizeof(mline) - strlen(mline) - 1);
            strncat(mline, s_cached_pt, sizeof(mline) - strlen(mline) - 1);
        }
        if (s_cached_lp[0]) {
            if (mline[0]) strncat(mline, "   •   ", sizeof(mline) - strlen(mline) - 1);
            strncat(mline, s_cached_lp, sizeof(mline) - strlen(mline) - 1);
        }
        if (mline[0]) {
            gfx_draw_text_clipped(main_x + bw + 14.0f, by + 1.0f, main_w - bw - 14.0f, 16, muted, mline);
        }
    }
    ui_ps5_round_rect(main_x, panel_y0, main_x + main_w, panel_y1, det_r(14), panel_bg);
    ui_mf_outline(main_x, panel_y0, main_w, panel_y1 - panel_y0, det_r(14), panel_edge, 1, 0);
    gfx_fill_rect(main_x + 18.0f, tab_div_y, main_w - 36.0f, 1.0f, gfx_rgba(255, 255, 255, 30));
    {
        static float s_ps_tab_x = -1.0f;
        float total_tw = (float)nt * tab_pill_w + (float)(nt - 1) * tab_pill_gap;
        float bx0 = main_x + floorf((main_w - total_tw) * 0.5f);
        float tgt_x = bx0 + (float)s_ps_tab * (tab_pill_w + tab_pill_gap);
        if (s_ps_tab_x < 0.0f) s_ps_tab_x = tgt_x;
        else {
            float d = tgt_x - s_ps_tab_x;
            s_ps_tab_x = (fabsf(d) < 0.8f) ? tgt_x : (s_ps_tab_x + d * 0.42f);
        }
        float bx = bx0;
        for (int i = 0; i < nt; i++) {
            bool on = (i == s_ps_tab);
            bool focused_pill = (on && zone == 1);
            unsigned int bg, fg;
            if (focused_pill) {
                bg = sw ? gfx_rgba(38, 184, 226, 255) : gfx_rgba(232, 236, 244, 240);
                fg = gfx_rgba(16, 18, 26, 255);
            } else if (on) {
                bg = sw ? gfx_rgba(66, 70, 74, 255) : gfx_rgba(255, 255, 255, 44);
                fg = white;
            } else {
                bg = sw ? gfx_rgba(52, 54, 56, 240) : gfx_rgba(255, 255, 255, 14);
                fg = dim_txt;
            }
            ui_ps5_round_rect(bx, tab_pill_y, bx + tab_pill_w, tab_pill_y + tab_pill_h, det_r(16), bg);
            gfx_draw_text_center(bx + tab_pill_w * 0.5f, tab_pill_y + 6.0f, 16, fg, det_tab_fit(det_tab_label(tabs[i]), 16, tab_pill_w - 10.0f));
            bx += tab_pill_w + tab_pill_gap;
        }
        float gx = floorf(s_ps_tab_x + 0.5f);
        float tsc = ui_press_scale(zone == 1);
        float pw = tab_pill_w * tsc, ph = tab_pill_h * tsc;
        gx += (tab_pill_w - pw) * 0.5f;
        float gy = tab_pill_y + (tab_pill_h - ph) * 0.5f;
        if (zone == 1) {
            ui_mf_outline(gx, gy, pw, ph, det_r(16), hl_col, 2, 3);
        } else {
            ui_mf_outline(gx, gy, pw, ph, det_r(16), gfx_rgba(255, 255, 255, 96), 1, 0);
        }
    }
    if (strcmp(tabname, "INFO") == 0) {
        char desc[768] = "";
        GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
        float meta_y0 = tab_row_y0;
        if (dst == GDESC_READY && desc[0]) {
            int lines = gfx_draw_text_wrapped(main_x + 22.0f, tab_row_y0, main_w - 44.0f, 21.0f, 16,
                                              gfx_rgba(234, 240, 250, 248), desc, 10);
            if (lines < 1) lines = 1;
            float div_y = tab_row_y0 + (float)lines * 21.0f + 8.0f;
            if (div_y + 24.0f < panel_y1) {
                gfx_fill_rect(main_x + 22.0f, div_y, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 26));
                meta_y0 = div_y + 9.0f;
            } else {
                meta_y0 = panel_y1;
            }
        } else if (dst == GDESC_LOADING) {
            gfx_draw_text(main_x + 22.0f, tab_row_y0 + 2.0f, 16, dim_txt, lang_get(LK_Loading_description));
            gfx_fill_rect(main_x + 22.0f, tab_row_y0 + 28.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            meta_y0 = tab_row_y0 + 38.0f;
        } else {
            gfx_draw_text(main_x + 22.0f, tab_row_y0 + 2.0f, 16, dim_txt, lang_get(LK_No_description));
            gfx_fill_rect(main_x + 22.0f, tab_row_y0 + 28.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            meta_y0 = tab_row_y0 + 38.0f;
        }
        struct { const char *k; char v[256]; } irows[6];
        int nr = 0;
        if ((g->app_type <= 3 || g->app_type == 39 || g->app_type == 40 || g->app_type == 42) && g->name[0]) {
            irows[nr].k = "App ID";
            snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", g->name);
            nr++;
        }
        irows[nr].k = "Compatibility";
        snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", ui_compat_label(g->compat_status));
        nr++;
        if (g_app.cfg.setShowCores == 1 && cores_get_system_id_for_apptype(g->app_type) != NULL) {
            const char *sid = cores_get_system_id_for_apptype(g->app_type);
            const char *cov_id = cores_get_game_override(g->game_path);
            char cname[96] = "";
            if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
            irows[nr].k = "Emulator Core";
            snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", cname[0] ? cname : lang_get(LK_Use_Global));
            nr++;
        }
        {
            char cols_str[256] = "";
            for (int ci = 0; ci < g_app.collection_count; ci++) {
                if (cache_is_in_collection(ci, g)) {
                    if (cols_str[0]) strncat(cols_str, ", ", sizeof(cols_str) - strlen(cols_str) - 1);
                    strncat(cols_str, g_app.collections[ci].display_name, sizeof(cols_str) - strlen(cols_str) - 1);
                }
            }
            if (cols_str[0]) {
                irows[nr].k = "Collections";
                snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", cols_str);
                nr++;
            }
        }
        if (g->game_path[0] && nr < 6) {
            irows[nr].k = "Location";
            snprintf(irows[nr].v, sizeof(irows[nr].v), "%s", g->game_path);
            nr++;
        }
        int grid_cnt = nr;
        bool has_loc_full = (nr > 0 && strcmp(irows[nr - 1].k, "Location") == 0);
        if (has_loc_full) grid_cnt = nr - 1;
        float col_w = (main_w - 56.0f) * 0.5f;
        int pairs = (grid_cnt + 1) / 2;
        for (int i = 0; i < grid_cnt; i++) {
            int c = i % 2;
            int r = i / 2;
            float rx = main_x + 22.0f + (float)c * (col_w + 16.0f);
            float ry = meta_y0 + (float)r * 34.0f;
            if (ry + 28.0f > panel_y1 - 6.0f) break;
            gfx_draw_text(rx, ry, 12, dim_txt, irows[i].k);
            gfx_draw_text_clipped(rx, ry + 13.0f, col_w - 4.0f, 15, white, irows[i].v);
        }
        if (has_loc_full) {
            float ly = meta_y0 + (float)pairs * 34.0f;
            if (ly + 28.0f <= panel_y1 - 48.0f) {
                gfx_draw_text(main_x + 22.0f, ly, 12, dim_txt, "Location");
                gfx_draw_text_clipped(main_x + 22.0f, ly + 13.0f, main_w - 44.0f, 14, muted, irows[nr - 1].v);
            }
        }
        {
            float iy = panel_y1 - 44.0f, ih = 34.0f;
            bool has_sz = det_has_size_btn(g);
            float bx0 = main_x + 16.0f, total_w = main_w - 32.0f;
            const float sz_gap = 8.0f, sz_w = 122.0f;
            float info_w = has_sz ? (total_w - sz_w - sz_gap) : total_w;
            bool sel0 = (zone == 2 && (!has_sz || s_ps_tab_row == 0));
            bool sel1 = (zone == 2 && has_sz && s_ps_tab_row == 1);
            if (!sel0 && !sel1) {
                gfx_fill_rect(main_x + 22.0f, iy - 4.0f, main_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 24));
            }
            if (sel0) {
                draw_ps5_row_pill(bx0, iy, bx0 + info_w, iy + ih);
            } else if (has_sz) {
                ui_ps5_round_rect(bx0, iy, bx0 + info_w, iy + ih, det_r(8), gfx_rgba(255, 255, 255, 14));
            }
            const char *val = config_show_info_get(focused_game_mut()) ? "On" : "Off";
            float val_w = (float)gfx_text_width(val, 16);
            char ilbl[64];
            gfx_fit_text(ilbl, sizeof(ilbl), "Show Info in Main Screen", 16, info_w - val_w - 40.0f);
            gfx_draw_text(main_x + 30.0f, iy + 7.0f, 16, sel0 ? white : muted, ilbl);
            det_value(main_x + 30.0f + (float)gfx_text_width(ilbl, 16) + 12.0f, bx0 + info_w - 14.0f, iy + 7.0f, 16, white, val);
            if (has_sz) {
                float sx = bx0 + total_w - sz_w;
                if (sel1) {
                    draw_ps5_row_pill(sx, iy, sx + sz_w, iy + ih);
                } else {
                    ui_ps5_round_rect(sx, iy, sx + sz_w, iy + ih, det_r(8), gfx_rgba(255, 255, 255, 14));
                }
                gfx_draw_text_center(sx + sz_w * 0.5f, iy + 7.0f, 16, sel1 ? white : muted, det_size_btn_label(g));
            }
        }
    } else if (strcmp(tabname, "ARTWORK") == 0) {
        const char *base_a = (s_det_imgcat == 0) ? "All"
                           : ((s_det_imgcat == 1) ? "Cover"
                           : ((s_det_imgcat == 2) ? "Background"
                           : ((s_det_imgcat == 3) ? "Logo" : "Extra Wallpapers")));
        const char *labels[7] = { lang_get(LK_Download_Artwork), lang_get(LK_Portrait_Cover), lang_get(LK_Square_Cover), lang_get(LK_Enlarged_Cover), lang_get(LK_Background_Source), lang_get(LK_Logo_Source), "Crop & Adjust" };
        const char *vals[7] = {
            base_a,
            config_art_source_name(config_get_art_source(g->name, 0)),
            config_art_source_name(config_get_art_source(g->name, 4)),
            config_art_source_name(config_get_art_source(g->name, 3)),
            config_art_source_name(config_get_art_source(g->name, 1)),
            art_picker_src_label(2, config_get_art_source(g->name, 2)),
            ""
        };
        float art_rh = 35.0f;
        for (int r = 0; r < 7; r++) {
            float ry = tab_row_y0 + (float)r * art_rh;
            bool sel = (zone == 2 && s_ps_tab_row == r);
            if (sel) {
                draw_ps5_row_pill(main_x + 16.0f, ry, main_x + main_w - 16.0f, ry + art_rh - 4.0f);
            } else if (r + 1 < 7) {
                gfx_fill_rect(main_x + 24.0f, ry + art_rh - 2.0f, main_w - 48.0f, 1.0f, gfx_rgba(255, 255, 255, 24));
            }
            gfx_draw_text(main_x + 30.0f, ry + 6.0f, 16, sel ? white : muted, labels[r]);
            if (vals[r][0]) {
                det_value(main_x + 30.0f + (float)gfx_text_width(labels[r], 16) + 16.0f, main_x + main_w - 46.0f, ry + 6.0f, 16, white, vals[r]);
            }
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 13.0f, sel ? white : muted);
        }
    } else if (strcmp(tabname, "CATEGORY") == 0) {
        int cur_ov = config_get_override_apptype(g->name);
        float ry = tab_row_y0;
        bool sel = (zone == 2 && s_ps_tab_row == 0);
        if (sel) {
            draw_ps5_row_pill(main_x + 16.0f, ry, main_x + main_w - 16.0f, ry + tab_row_h - 4.0f);
        }
        const char *lbl = "Override Category";
        const char *val_s = ovr_name(cur_ov);
        gfx_draw_text(main_x + 30.0f, ry + 10.0f, 18, sel ? white : muted, lbl);
        det_value(main_x + 30.0f + (float)gfx_text_width(lbl, 18) + 16.0f, main_x + main_w - 46.0f, ry + 10.0f, 18, white, val_s);
        mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ry + 19.0f, sel ? white : muted);
        {
            float ay = ry + tab_row_h;
            bool sel2 = (zone == 2 && s_ps_tab_row == 1);
            if (sel2) draw_ps5_row_pill(main_x + 16.0f, ay, main_x + main_w - 16.0f, ay + tab_row_h - 4.0f);
            gfx_draw_text(main_x + 30.0f, ay + 10.0f, 18, sel2 ? white : muted, lang_get(LK_Add_to_collection));
        }
        if (cores_get_system_id_for_apptype(g->app_type) != NULL) {
            float ky = ry + 2.0f * tab_row_h;
            bool sel3 = (zone == 2 && s_ps_tab_row == 2);
            if (sel3) draw_ps5_row_pill(main_x + 16.0f, ky, main_x + main_w - 16.0f, ky + tab_row_h - 4.0f);
            char cval[96];
            cat_core_value_str(g, cval, sizeof(cval));
            gfx_draw_text(main_x + 30.0f, ky + 10.0f, 18, sel3 ? white : muted, lang_get(LK_Core_colon));
            det_value(main_x + 30.0f + (float)gfx_text_width(lang_get(LK_Core_colon), 18) + 16.0f, main_x + main_w - 46.0f, ky + 10.0f, 18, white, cval);
            mskin_draw_dropdown_caret(main_x + main_w - 36.0f, ky + 19.0f, sel3 ? white : muted);
        }
    } else if (strcmp(tabname, "OPTIONS") == 0) {
        M20Row opt_rows[12];
        int opt_cnt = 0;
        build_m20_rows(g, opt_rows, &opt_cnt);
        const int opt_vis = 6;
        int end_opt = s_ps_opt_scroll + opt_vis;
        if (end_opt > opt_cnt) end_opt = opt_cnt;
        for (int i = s_ps_opt_scroll; i < end_opt; i++) {
            int vr = i - s_ps_opt_scroll;
            float ry = tab_row_y0 + (float)vr * tab_row_h;
            bool sel = (zone == 2 && s_ps_tab_row == i);
            if (sel) {
                draw_ps5_row_pill(main_x + 16.0f, ry, main_x + main_w - 18.0f, ry + tab_row_h - 4.0f);
            } else if (i + 1 < end_opt) {
                gfx_fill_rect(main_x + 24.0f, ry + tab_row_h - 2.0f, main_w - 48.0f, 1.0f, gfx_rgba(255, 255, 255, 22));
            }
            unsigned int rcol = (opt_rows[i].act == M20_UNINSTALL)
                              ? (sel ? gfx_rgba(255, 118, 130, 255) : gfx_rgba(245, 96, 112, 235))
                              : (sel ? white : muted);
            draw_ps5_opt_icon(opt_rows[i].act, main_x + 28.0f, ry + 9.0f, rcol, g);
            if (opt_rows[i].act == M20_COMPAT) {
                const char *cv = ui_compat_label(g->compat_status);
                gfx_draw_text(main_x + 64.0f, ry + 10.0f, 18, rcol, "Compatibility");
                det_value(main_x + 64.0f + (float)gfx_text_width("Compatibility", 18) + 16.0f, main_x + main_w - 48.0f, ry + 10.0f, 18, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 19.0f, rcol);
            } else if (opt_rows[i].act == M20_CART_COLOR) {
                const char *cv = cart_3d_color_name(config_cart_color_get(g));
                gfx_draw_text(main_x + 64.0f, ry + 10.0f, 18, rcol, "Cartridge Color");
                det_value(main_x + 64.0f + (float)gfx_text_width("Cartridge Color", 18) + 16.0f, main_x + main_w - 48.0f, ry + 10.0f, 18, white, cv);
                mskin_draw_dropdown_caret(main_x + main_w - 38.0f, ry + 19.0f, rcol);
            } else if (opt_rows[i].act == M20_EMU_CORE) {
                const char *sid = cores_get_system_id_for_apptype(g->app_type);
                const char *cov_id = cores_get_game_override(g->game_path);
                char cname[64] = "";
                if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
                const char *cv = cname[0] ? cname : lang_get(LK_Use_Global);
                gfx_draw_text(main_x + 64.0f, ry + 10.0f, 18, rcol, lang_get(LK_Emulator_Core));
                det_value(main_x + 64.0f + (float)gfx_text_width(lang_get(LK_Emulator_Core), 18) + 16.0f, main_x + main_w - 34.0f, ry + 11.0f, 17, white, cv);
            } else {
                gfx_draw_text_clipped(main_x + 64.0f, ry + 10.0f, main_w - 94.0f, 18, rcol, opt_rows[i].label);
            }
        }
        if (opt_cnt > opt_vis) {
            float track_y = tab_row_y0 + 4.0f;
            float track_h = (float)opt_vis * tab_row_h - 12.0f;
            float thumb_h = fmaxf(28.0f, track_h * ((float)opt_vis / (float)opt_cnt));
            float frac = (float)s_ps_opt_scroll / (float)(opt_cnt - opt_vis);
            float thumb_y = track_y + frac * (track_h - thumb_h);
            ui_ps5_round_rect(main_x + main_w - 10.0f, track_y, main_x + main_w - 6.0f, track_y + track_h, 2, gfx_rgba(255, 255, 255, 24));
            ui_ps5_round_rect(main_x + main_w - 10.0f, thumb_y, main_x + main_w - 6.0f, thumb_y + thumb_h, 2, gfx_rgba(255, 255, 255, 130));
        }
    }
    if (!inactive) {
        const char *xlbl = (zone == 0) ? lang_get(LK_Launch)
                         : ((zone == 3) ? lang_get(LK_Favorites) : lang_get(LK_Select));
        MskinFooterItem fitems[2] = {
            { g_ui_assets.btn_x, xlbl },
            { g_ui_assets.btn_o, mskin_o_label() }
        };
        mskin_draw_footer_hints(fitems, 2, false);
    }
}
static void ps5_draw_options_popup(const GameEntry *g, const M20Row *rows, int cnt) {
    const float card_x = 474.0f, card_y = 32.0f, card_w = 446.0f, card_h = 456.0f;
    const float opt_y0 = 100.0f, opt_rh = 46.0f;
    const int   opt_vis = 8;
    unsigned int white = gfx_rgba(255, 255, 255, 255);
    unsigned int muted = gfx_rgba(196, 202, 214, 240);
    gfx_fill_rect(0.0f, 0.0f, SCREEN_W, SCREEN_H, gfx_rgba(0, 0, 0, 118));
    ui_ps5_round_rect(card_x + 5.0f, card_y + 7.0f, card_x + card_w + 7.0f, card_y + card_h + 9.0f, 18, gfx_rgba(0, 0, 0, 155));
    ui_ps5_round_rect(card_x, card_y, card_x + card_w, card_y + card_h, 16, gfx_rgba(16, 17, 24, 248));
    ui_mf_outline(card_x, card_y, card_w, card_h, 16, gfx_rgba(255, 255, 255, 68), 1, 0);
    gfx_draw_text_center(card_x + card_w * 0.5f, card_y + 18.0f, 23, white, lang_get(LK_Options));
    gfx_fill_rect(card_x + 22.0f, card_y + 56.0f, card_w - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 38));
    int end_opt = s_gscroll + opt_vis;
    if (end_opt > cnt) end_opt = cnt;
    for (int i = s_gscroll; i < end_opt; i++) {
        int vr = i - s_gscroll;
        float ry = opt_y0 + (float)vr * opt_rh;
        bool sel = (s_gsel == i);
        if (sel) {
            draw_ps5_row_pill(card_x + 14.0f, ry, card_x + card_w - 14.0f, ry + opt_rh - 4.0f);
        }
        unsigned int rcol = sel ? white : muted;
        draw_ps5_opt_icon(rows[i].act, card_x + 28.0f, ry + 9.0f, rcol, g);
        char rlabel[160];
        bool is_dd = (rows[i].act == M20_COMPAT || rows[i].act == M20_CART_COLOR);
        if (rows[i].act == M20_COMPAT) {
            snprintf(rlabel, sizeof(rlabel), "Compatibility: %s", ui_compat_label(g->compat_status));
        } else if (rows[i].act == M20_CART_COLOR) {
            snprintf(rlabel, sizeof(rlabel), "Cartridge Color: %s", cart_3d_color_name(config_cart_color_get(g)));
        } else if (rows[i].act == M20_EMU_CORE) {
            const char *sid = cores_get_system_id_for_apptype(g->app_type);
            const char *cov_id = cores_get_game_override(g->game_path);
            char cname[64] = "";
            if (sid && cov_id) cores_format_display_name(sid, cov_id, cname, sizeof(cname));
            snprintf(rlabel, sizeof(rlabel), "Emulator Core: %s", cname[0] ? cname : lang_get(LK_Use_Global));
        } else {
            snprintf(rlabel, sizeof(rlabel), "%s", rows[i].label);
        }
        gfx_draw_text_clipped(card_x + 66.0f, ry + 10.0f, card_w - (is_dd ? 106.0f : 86.0f), 20, rcol, rlabel);
        if (is_dd) {
            mskin_draw_dropdown_caret(card_x + card_w - 34.0f, ry + 19.0f, rcol);
        }
    }
    MskinFooterItem fitems[2] = {
        { g_ui_assets.btn_x, lang_get(LK_Select) },
        { g_ui_assets.btn_o, mskin_o_label() }
    };
    mskin_draw_footer_hints(fitems, 2, false);
}
void menus_game_update(void) {
    if (mskin_dd_update()) return;
    if (art_picker_update(focused_game_mut())) return;
    int m = g_app.show_menu;
    GameEntry *g = focused_game_mut();
    if (!g && m != 24 && m != 25 && m != 26) { gback(0); return; }
    const InputState *in = input_get();
    int touched_row = -1;
    if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
        fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
        touched_row = mskin_check_row_hit(in->touch_x, in->touch_y);
    }
    if (m == 1) {
        if ((g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) { dk_det_update(g); return; }
        if (s_crop_open && g) { crop_modal_update(g); return; }
        if (det_ps5_style()) { ps5_det_update(g); return; }
        if (input_cancel_pressed()) {
            gback(0);
            return;
        }
        if (input_pressed(SCE_CTRL_TRIANGLE)) {
            audio_play_click();
            g_app.show_menu = 20;
            menus_game_reset(20);
            return;
        }
        if (input_pressed(SCE_CTRL_SQUARE)) {
            audio_play_click();
            cache_toggle_favorite(g);
            return;
        }
        bool has_ovr = can_override_category(g);
        bool has_art = (g->app_type != 39 && g->app_type != 41 && g->app_type != 42);
        bool has_un  = can_uninstall_game(g);
        int row_cnt = 1 + (has_art ? 6 : 0) + (has_ovr ? 1 : 0) + (has_un ? 1 : 0);
        int ovr_row = 1 + (has_art ? 6 : 0);
        int un_row  = ovr_row + (has_ovr ? 1 : 0);
        if (s_gsel >= row_cnt) s_gsel = row_cnt - 1;
        if (s_gsel < 0) s_gsel = 0;
        if (input_repeated(SCE_CTRL_UP)) {
            s_gsel = (s_gsel > 0) ? (s_gsel - 1) : (row_cnt - 1);
            audio_play_click();
        } else if (input_repeated(SCE_CTRL_DOWN)) {
            s_gsel = (s_gsel + 1) % row_cnt;
            audio_play_click();
        }
        bool accept_touch = false;
        if (in->touch_just_released && fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            bool wide = lang_is_wide_info_screen(g_app.cfg.setLanguage);
            float px1 = wide ? 494.0f : 470.0f;
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            if (tx >= px1 - 62.0f && tx <= px1 - 12.0f && ty >= 164.0f && ty <= 206.0f) {
                audio_play_click();
                cache_toggle_favorite(g);
                return;
            }
            if (tx >= 24.0f && tx <= px1 && ty >= 244.0f && ty <= 244.0f + (float)row_cnt * 26.0f) {
                int r = (int)((ty - 244.0f) / 26.0f);
                if (r >= 0 && r < row_cnt) {
                    s_gsel = r;
                    accept_touch = true;
                }
            }
        }
        if (input_accept_pressed() || accept_touch) {
            audio_play_click();
            if (s_gsel == 0) {
                launcher_launch_game(g);
                return;
            } else if (has_art && s_gsel == 1) {
                open_dl_art_dd(1, 1);
            } else if (has_art && s_gsel >= 2 && s_gsel <= 6) {
                static const int std_kinds[5] = { 0, 4, 3, 1, 2 };
                open_art_src_dd(1, s_gsel, g, std_kinds[s_gsel - 2]);
            } else if (has_ovr && s_gsel == ovr_row) {
                open_ovr_cat_dd(1, ovr_row, g);
            } else if (has_un && s_gsel == un_row) {
                perform_uninstall_game(g);
                return;
            }
        }
    } else if (m == 20) {
        M20Row rows[12];
        int cnt = 0;
        build_m20_rows(g, rows, &cnt);
        bool ps_pop = (s_ps_behind && det_ps5_style());
        gnav(cnt, ps_pop ? 8 : 10);
        if (ps_pop && in->touch_just_released &&
            fabsf((float)(in->touch_x - in->touch_start_x)) < 16.0f &&
            fabsf((float)(in->touch_y - in->touch_start_y)) < 16.0f) {
            float tx = (float)in->touch_x, ty = (float)in->touch_y;
            if (tx >= 474.0f && tx <= 920.0f && ty >= 100.0f && ty <= 488.0f) {
                int r = s_gscroll + (int)((ty - 100.0f) / 46.0f);
                if (r >= 0 && r < cnt) touched_row = r;
            } else {
                gback(1);
                return;
            }
        }
        if (touched_row >= 0 && touched_row < cnt) s_gsel = touched_row;
        if (input_cancel_pressed() || (ps_pop && input_pressed(SCE_CTRL_TRIANGLE))) {
            gback((s_dk_behind || s_ps_behind) ? 1 : s_m20_parent);
            return;
        }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            exec_m20_action(g, rows[s_gsel].act, false);
            return;
        }
    } else if (m == 21) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        gnav(8, 8);
        if (touched_row >= 0 && touched_row < 8) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) {
                launcher_set_adrenaline_opts(g->name, &s_adr_edit);
                gback(opt_ret);
                return;
            }
            if (s_gsel >= 1 && s_gsel <= 7) {
                open_adr_opt_dd(s_gsel);
            }
        }
    } else if (m == 22) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        gnav(3, 3);
        if (touched_row >= 0 && touched_row < 3) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        int total_opts = 1 + g_app.collection_count;
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { gback(opt_ret); return; }
            if (s_gsel == 1) {
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                memset(opts, 0, sizeof(opts));
                int cnt = (total_opts < MSKIN_DD_MAX_OPTS) ? total_opts : MSKIN_DD_MAX_OPTS;
                snprintf(opts[0].label, 96, "%s", lang_get(LK_New_collection));
                for (int i = 1; i < cnt; i++) {
                    snprintf(opts[i].label, 96, "%s", g_app.collections[i - 1].display_name);
                }
                mskin_dd_open(22, 1, opts, cnt, s_col_pick_idx + 1, false, true, dd_col_pick, NULL, NULL);
            } else if (s_gsel == 2) {
                if (s_col_pick_idx == 0) {
                    char cname[64] = "";
                    if (input_ime_run(lang_get(LK_New_collection_name), "", cname, 40) && cname[0]) {
                        int nc = cache_create_collection(cname);
                        if (nc >= 0) {
                            cache_add_to_collection(nc, g);
                            gback(opt_ret);
                            return;
                        }
                    }
                } else {
                    int ci = s_col_pick_idx - 1;
                    if (ci >= 0 && ci < g_app.collection_count) {
                        cache_add_to_collection(ci, g);
                        gback(opt_ret);
                        return;
                    }
                }
            }
        }
    } else if (m == 23) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        gnav(3, 3);
        if (touched_row >= 0 && touched_row < 3) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { gback(opt_ret); return; }
            if (s_gsel == 1 && s_rem_col_count > 0) {
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                memset(opts, 0, sizeof(opts));
                int cnt = (s_rem_col_count < MSKIN_DD_MAX_OPTS) ? s_rem_col_count : MSKIN_DD_MAX_OPTS;
                for (int i = 0; i < cnt; i++) {
                    snprintf(opts[i].label, 96, "%s", g_app.collections[s_rem_col_indices[i]].display_name);
                }
                mskin_dd_open(23, 1, opts, cnt, s_rem_pick_idx + 1, false, true, dd_rem_pick, NULL, NULL);
            } else if (s_gsel == 2 && s_rem_pick_idx >= 0 && s_rem_pick_idx < s_rem_col_count) {
                cache_remove_from_collection(s_rem_col_indices[s_rem_pick_idx], g);
                gback(opt_ret);
                return;
            }
        }
    } else if (m == 24) {
        gnav(6, 6);
        if (touched_row >= 0 && touched_row < 6) s_gsel = touched_row;
        if (input_cancel_pressed()) { g_app.show_menu = 3; menus_settings_reset(3); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { g_app.show_menu = 3; menus_settings_reset(3); return; }
            if (s_gsel == 5) {
                char nn[64] = "";
                if (input_ime_run("Add Category", "", nn, 40) && nn[0]) {
                    int nci = cache_create_collection(nn);
                    if (nci >= 0) s_edit_col_idx = nci;
                }
                return;
            }
            if (g_app.collection_count == 0) return;
            if (s_gsel == 1) {
                MskinDdOpt opts[MSKIN_DD_MAX_OPTS];
                memset(opts, 0, sizeof(opts));
                int cnt = (g_app.collection_count < MSKIN_DD_MAX_OPTS) ? g_app.collection_count : MSKIN_DD_MAX_OPTS;
                for (int i = 0; i < cnt; i++) {
                    snprintf(opts[i].label, 96, "%s", g_app.collections[i].display_name);
                }
                mskin_dd_open(24, 1, opts, cnt, s_edit_col_idx + 1, false, false, dd_edit_col_pick, NULL, NULL);
            } else if (s_gsel == 2) {
                s_sort_col_idx = s_edit_col_idx;
                g_app.show_menu = 26;
                menus_game_reset(26);
            } else if (s_gsel == 3) {
                char nn[64]; snprintf(nn, sizeof(nn), "%s", g_app.collections[s_edit_col_idx].display_name);
                if (input_ime_run(lang_get(LK_Rename), nn, nn, 40) && nn[0]) {
                    cache_rename_collection(s_edit_col_idx, nn);
                }
            } else if (s_gsel == 4) {
                if (input_msg_confirm(lang_get(LK_Delete_collection_q))) {
                    cache_delete_collection(s_edit_col_idx);
                    if (s_edit_col_idx >= g_app.collection_count && s_edit_col_idx > 0) s_edit_col_idx--;
                }
            }
        }
    } else if (m == 25) {
        gnav(6, 6);
        if (touched_row >= 0 && touched_row < 6) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(0); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            switch (s_gsel) {
                case 0: {
                    const char *fnames[4] = {
                        lang_get(LK_All_Games), lang_get(LK_Favorites_Only), lang_get(LK_Missing_Covers), lang_get(LK_Compatibility_Tagged)
                    };
                    MskinDdOpt opts[4];
                    memset(opts, 0, sizeof(opts));
                    for (int i = 0; i < 4; i++) snprintf(opts[i].label, 96, "%s", fnames[i]);
                    mskin_dd_open(25, 0, opts, 4, (s_filter_pick % 4) + 1, false, true, dd_filter_pick, NULL, NULL);
                    return;
                }
                case 1:
                    gback(0);
                    ui_open_random_game();
                    return;
                case 2: ui_select_category(47); gback(0); return;
                case 3: ui_select_category(48); gback(0); return;
                case 4: ui_select_category(2);  gback(0); return;
                case 5:
                    if (g) { g_app.show_menu = 22; menus_game_reset(22); }
                    else gback(0);
                    return;
            }
        }
    } else if (m == 26) {
        if (s_sort_col_idx < 0 || s_sort_col_idx >= g_app.collection_count) { gback(24); return; }
        GameList *gl = &g_app.collections[s_sort_col_idx].games;
        int cnt = gl->count + 1;
        if (input_cancel_pressed()) {
            s_sort_grabbed = false;
            cache_save_collection(s_sort_col_idx);
            gback(24);
            return;
        }
        if (input_repeated(SCE_CTRL_UP) && cnt > 1) {
            if (s_sort_grabbed) {
                if (s_gsel >= 2) {
                    GameEntry tmp = gl->items[s_gsel - 1];
                    gl->items[s_gsel - 1] = gl->items[s_gsel - 2];
                    gl->items[s_gsel - 2] = tmp;
                    s_gsel--;
                }
            } else {
                s_gsel = (s_gsel > 0) ? (s_gsel - 1) : (cnt - 1);
            }
            audio_play_click();
        }
        if (input_repeated(SCE_CTRL_DOWN) && cnt > 1) {
            if (s_sort_grabbed) {
                if (s_gsel >= 1 && s_gsel < cnt - 1) {
                    GameEntry tmp = gl->items[s_gsel - 1];
                    gl->items[s_gsel - 1] = gl->items[s_gsel];
                    gl->items[s_gsel] = tmp;
                    s_gsel++;
                }
            } else {
                s_gsel = (s_gsel + 1) % cnt;
            }
            audio_play_click();
        }
        if (s_gsel < s_gscroll) s_gscroll = s_gsel;
        if (s_gsel >= s_gscroll + 8) s_gscroll = s_gsel - 7;
        if (input_pressed(SCE_CTRL_SQUARE) && !s_sort_grabbed && s_gsel >= 1 && s_gsel < cnt) {
            char q[192];
            snprintf(q, sizeof(q), "Remove \"%s\" from this collection?", gl->items[s_gsel - 1].apptitle);
            if (input_msg_confirm(q)) {
                cache_remove_from_collection(s_sort_col_idx, &gl->items[s_gsel - 1]);
                if (s_gsel > gl->count) s_gsel = gl->count;
                if (s_gsel < s_gscroll) s_gscroll = s_gsel;
                audio_play_click();
            }
            return;
        }
        if (input_accept_pressed() || touched_row >= 0) {
            if (touched_row >= 0 && touched_row < cnt) s_gsel = touched_row;
            audio_play_click();
            if (s_gsel == 0) {
                s_sort_grabbed = false;
                cache_save_collection(s_sort_col_idx);
                gback(24);
                return;
            }
            s_sort_grabbed = !s_sort_grabbed;
        }
    } else if (m == 27) {
        int opt_ret = (s_ps_behind || s_dk_behind) ? 1 : 20;
        const char *sys_id = cores_get_system_id_for_apptype(g->app_type);
        const char *avail[16];
        int acnt = sys_id ? cores_get_available(sys_id, avail, 16) : 0;
        gnav(4, 4);
        if (touched_row >= 0 && touched_row < 4) s_gsel = touched_row;
        if (input_cancel_pressed()) { gback(opt_ret); return; }
        if (input_accept_pressed() || touched_row >= 0) {
            audio_play_click();
            if (s_gsel == 0) { gback(opt_ret); return; }
            if (s_gsel == 1 && acnt > 0) {
                MskinDdOpt opts[17];
                memset(opts, 0, sizeof(opts));
                snprintf(opts[0].label, 96, "%s", lang_get(LK_Use_Global));
                for (int i = 0; i < acnt && i < 16; i++) {
                    cores_format_display_name(sys_id, avail[i], opts[i + 1].label, 96);
                }
                mskin_dd_open(27, 1, opts, acnt + 1, s_gcore_idx + 1, false, true, dd_gcore_pick, NULL, NULL);
            } else if (s_gsel == 3) {
                if (s_gcore_idx == 0) {
                    cores_set_game_override(g->game_path, NULL);
                    gback(opt_ret);
                    return;
                }
                if (s_gcore_idx - 1 < acnt) {
                    int scope = core_scope_dialog_run();
                    if (scope < 0) return;
                    if (scope == 1 && sys_id) {
                        cores_set_global_core(sys_id, avail[s_gcore_idx - 1]);
                        cores_set_game_override(g->game_path, NULL);
                    } else {
                        cores_set_game_override(g->game_path, avail[s_gcore_idx - 1]);
                    }
                }
                gback(opt_ret);
                return;
            }
        }
    }
}
void menus_game_draw(void) {
    int m = g_app.show_menu;
    GameEntry *g = focused_game_mut();
    char val[256];
    if (s_dk_behind && ((m >= 20 && m <= 23) || m == 27) && (g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) && g) {
        dk_det_draw(g, true);
    }
    if (s_ps_behind && ((m >= 20 && m <= 23) || m == 27) && det_ps5_style() && g) {
        ps5_det_draw(g, true);
    }
    if (m == 1 && g) {
        if ((g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) {
            dk_det_draw(g, false);
        } else if (det_ps5_style()) {
            ps5_det_draw(g, false);
        } else {
            refresh_game_meta_cache(g);
            ui_draw_background(g, 0.35f);
            int st = g_app.cfg.ps5ViewStyle;
            bool wide = lang_is_wide_info_screen(g_app.cfg.setLanguage);
            float px1 = wide ? 494.0f : 470.0f;
            if (st == VIEW_NSWISH) {
                gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(45, 45, 45, 220));
                gfx_fill_rect(23.0f, 33.0f, (px1 - 24.0f) + 2.0f, 434.0f, gfx_rgba(84, 84, 84, 255));
                gfx_fill_rect(24.0f, 34.0f, px1 - 24.0f, 432.0f, gfx_rgba(36, 36, 36, 250));
                gfx_fill_rect(46.0f, 488.0f, 868.0f, 1.0f, gfx_rgba(120, 120, 120, 255));
                if (g_ui_assets.nsw_grid_controller) gfx_draw_image(g_ui_assets.nsw_grid_controller, 40.0f, 501.0f);
            } else {
                gfx_fill_rect(0.0f, 0.0f, 960.0f, 544.0f, gfx_rgba(0, 0, 0, 110));
                ui_ps5_round_rect(23.0f, 33.0f, px1 + 1.0f, 467.0f, 12, ui_theme_color(160));
                ui_ps5_round_rect(24.0f, 34.0f, px1, 466.0f, 11, ui_panel_color(230));
            }
            const char *std_cov_p = ui_game_cover_path(g, 0);
            const vita2d_texture *cov = std_cov_p[0] ? async_tex_request(std_cov_p) : NULL;
            if (!cov) cov = g_ui_assets.noimg;
            if (cov) {
                int cw = (int)vita2d_texture_get_width(cov), ch = (int)vita2d_texture_get_height(cov);
                if (cw > 0 && ch > 0) {
                    float sc = fminf(170.0f / (float)cw, 116.0f / (float)ch);
                    float dw = floorf((float)cw * sc + 0.5f), dh = floorf((float)ch * sc + 0.5f);
                    gfx_draw_image_scaled(cov, 24.0f + floorf(((px1 - 24.0f) - dw) * 0.5f),
                                          46.0f + floorf((116.0f - dh) * 0.5f), dw, dh, 0xFFFFFFFFU);
                }
            }
            float ix = wide ? 444.0f : 420.0f;
            if (g->is_cartridge && g_ui_assets.cart_on) {
                gfx_draw_image(g_ui_assets.cart_on, ix, 46.0f);
                ix -= 37.0f;
            }
            if (g->is_hidden && g_ui_assets.hidden_large) { gfx_draw_image(g_ui_assets.hidden_large, ix, 46.0f); }
            char tfit[128];
            gfx_fit_text(tfit, sizeof(tfit), g->apptitle, 22, px1 - 108.0f);
            gfx_draw_text(46.0f, 170.0f, 22, gfx_rgba(255, 255, 255, 255), tfit);
            float tw_t = (float)gfx_text_width(tfit, 22);
            float hx = fminf(46.0f + tw_t + 10.0f, px1 - 44.0f);
            vita2d_texture *fimg = g->is_favourite ? g_ui_assets.fav_large_on : g_ui_assets.fav_large_off;
            if (fimg) {
                unsigned int hcol = g->is_favourite ? gfx_rgba(255, 92, 118, 255) : gfx_rgba(255, 255, 255, 130);
                gfx_draw_image_scaled(fimg, hx, 170.0f, 24.0f, 24.0f, hcol);
            }
            float my = 200.0f;
            const char *sys_lbl = cat_get_label(apptype_to_showcat(g->app_type));
            char meta1[192];
            if (g->app_type <= 3 || g->app_type == 39 || g->app_type == 40 || g->app_type == 42) {
                snprintf(meta1, sizeof(meta1), "%s  ·  %s", sys_lbl, g->name);
            } else {
                snprintf(meta1, sizeof(meta1), "%s", sys_lbl);
            }
            gfx_draw_text_clipped(46.0f, my, px1 - 64.0f, 17, gfx_rgba(220, 225, 232, 255), meta1);
            my += 21.0f;
            char meta2[192] = "";
            if (s_cached_ver[0]) snprintf(meta2, sizeof(meta2), "v%s", s_cached_ver);
            if (s_cached_size[0] && g->app_type != 42) {
                if (meta2[0]) strncat(meta2, "  ·  ", sizeof(meta2) - strlen(meta2) - 1);
                strncat(meta2, s_cached_size, sizeof(meta2) - strlen(meta2) - 1);
            }
            if (s_cached_pt[0]) {
                if (meta2[0]) strncat(meta2, "  ·  ", sizeof(meta2) - strlen(meta2) - 1);
                strncat(meta2, s_cached_pt, sizeof(meta2) - strlen(meta2) - 1);
            }
            if (meta2[0]) {
                gfx_draw_text_clipped(46.0f, my, px1 - 64.0f, 16, gfx_rgba(190, 198, 212, 255), meta2);
            }
            bool has_art = (g->app_type != 39 && g->app_type != 41 && g->app_type != 42);
            bool has_ovr = can_override_category(g);
            bool has_un  = can_uninstall_game(g);
            int row_cnt = 1 + (has_art ? 6 : 0) + (has_ovr ? 1 : 0) + (has_un ? 1 : 0);
            int ovr_row = 1 + (has_art ? 6 : 0);
            int un_row  = ovr_row + (has_ovr ? 1 : 0);
            float row_y0 = 244.0f;
            float row_h  = 26.0f;
            for (int r = 0; r < row_cnt; r++) {
                float ry = row_y0 + (float)r * row_h;
                bool sel = (s_gsel == r);
                bool is_un = (has_un && r == un_row);
                if (sel) {
                    if (is_un) {
                        if (st == VIEW_NSWISH) gfx_fill_rect(24.0f, ry, px1 - 24.0f, 24.0f, gfx_rgba(220, 62, 78, 255));
                        else ui_ps5_round_rect(28.0f, ry, px1 - 4.0f, ry + 24.0f, 7, gfx_rgba(215, 58, 74, 245));
                    } else if (st == VIEW_NSWISH) {
                        gfx_fill_rect(24.0f, ry, px1 - 24.0f, 24.0f, gfx_rgba(38, 184, 226, 255));
                    } else {
                        ui_ps5_round_rect(28.0f, ry, px1 - 4.0f, ry + 24.0f, 7, ui_theme_color(240));
                    }
                } else if (r == 0) {
                    if (st == VIEW_NSWISH) gfx_fill_rect(24.0f, ry, px1 - 24.0f, 24.0f, gfx_rgba(52, 54, 60, 230));
                    else ui_ps5_round_rect(28.0f, ry, px1 - 4.0f, ry + 24.0f, 7, gfx_rgba(255, 255, 255, 26));
                }
                unsigned int fg = is_un
                    ? (sel ? gfx_rgba(255, 255, 255, 255) : gfx_rgba(255, 110, 122, 255))
                    : ((sel && st == VIEW_NSWISH) ? gfx_rgba(16, 20, 24, 255) : gfx_rgba(255, 255, 255, 255));
                if (r == 0) {
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 68.0f, 17, fg, lang_get(LK_Play_Game));
                } else if (has_art && r == 1) {
                    const char *imgt = (s_det_imgcat == 0) ? "All"
                                     : ((s_det_imgcat == 1) ? "Cover"
                                     : ((s_det_imgcat == 2) ? "Background"
                                     : ((s_det_imgcat == 3) ? "Logo" : "Extra Wallpapers")));
                    snprintf(val, sizeof(val), "Download Artwork:  %s", imgt);
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 90.0f, 16, fg, val);
                    mskin_draw_dropdown_caret(px1 - 26.0f, ry + 10.0f, fg);
                } else if (has_art && r >= 2 && r <= 6) {
                    static const char *slbls[5] = { "Portrait Cover:  ", "Square Cover:  ", "Enlarged Cover:  ", "BG Source:  ", "Logo Source:  " };
                    static const int std_kinds[5] = { 0, 4, 3, 1, 2 };
                    snprintf(val, sizeof(val), "%s%s", slbls[r - 2],
                             art_picker_src_label(std_kinds[r - 2], config_get_art_source(g->name, std_kinds[r - 2])));
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 90.0f, 16, fg, val);
                    mskin_draw_dropdown_caret(px1 - 26.0f, ry + 10.0f, fg);
                } else if (has_ovr && r == ovr_row) {
                    int cur_ov = config_get_override_apptype(g->name);
                    snprintf(val, sizeof(val), "%s%s", lang_get(LK_Override_Category_colon), ovr_name(cur_ov));
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 90.0f, 16, fg, val);
                    mskin_draw_dropdown_caret(px1 - 26.0f, ry + 10.0f, fg);
                } else if (is_un) {
                    gfx_draw_text_clipped(46.0f, ry + 2.0f, px1 - 68.0f, 16, fg, "Uninstall");
                }
            }
            {
                float dx0 = px1 + 18.0f, dx1 = 936.0f, dw_c = dx1 - dx0;
                if (st == VIEW_NSWISH) {
                    gfx_fill_rect(dx0 - 1.0f, 33.0f, dw_c + 2.0f, 434.0f, gfx_rgba(84, 84, 84, 255));
                    gfx_fill_rect(dx0, 34.0f, dw_c, 432.0f, gfx_rgba(36, 36, 36, 250));
                } else {
                    ui_ps5_round_rect(dx0 - 1.0f, 33.0f, dx1 + 1.0f, 467.0f, 12, ui_theme_color(160));
                    ui_ps5_round_rect(dx0, 34.0f, dx1, 466.0f, 11, ui_panel_color(230));
                }
                gfx_draw_text(dx0 + 22.0f, 52.0f, 20, gfx_rgba(255, 255, 255, 255), "About");
                gfx_fill_rect(dx0 + 22.0f, 82.0f, dw_c - 44.0f, 1.0f, gfx_rgba(255, 255, 255, 42));
                char desc[768] = "";
                GameDescState dst = gamedesc_get(g, desc, sizeof(desc));
                if (dst == GDESC_READY && desc[0]) {
                    gfx_draw_text_wrapped(dx0 + 22.0f, 98.0f, dw_c - 44.0f, 24.0f, 17,
                                          gfx_rgba(232, 238, 246, 255), desc, 13);
                } else if (dst == GDESC_LOADING) {
                    gfx_draw_text(dx0 + 22.0f, 98.0f, 17, gfx_rgba(180, 188, 202, 235), lang_get(LK_Loading_description));
                } else {
                    gfx_draw_text(dx0 + 22.0f, 98.0f, 17, gfx_rgba(160, 168, 182, 215), lang_get(LK_No_description));
                }
            }
            MskinFooterItem fitems[4] = {
                { g_ui_assets.btn_o, mskin_o_label() },
                { g_ui_assets.btn_triangle, lang_get(LK_Options) },
                { g_ui_assets.btn_square, lang_get(LK_Favorites) },
                { g_ui_assets.btn_x, (s_gsel == 0) ? lang_get(LK_Play_Game) : lang_get(LK_Select) }
            };
            mskin_draw_footer_hints(fitems, 4, false);
        }
    } else if (m == 20 && g) {
        M20Row rows[12];
        int cnt = 0;
        build_m20_rows(g, rows, &cnt);
        if (s_ps_behind && det_ps5_style()) {
            ps5_draw_options_popup(g, rows, cnt);
        } else {
            mskin_begin_mini(20, g->apptitle, cnt, s_gsel, 0.0f);
            for (int i = 0; i < cnt; i++) {
                mskin_draw_mini_row(i, rows[i].label, NULL, s_gsel == i, NULL, rows[i].compat);
            }
            mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
            mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
            mskin_end_mini();
        }
    } else if (m == 21) {
        static const char *speeds[15] = {
            NULL, "20/10", "50/25", "75/37", "100/50", "111/55", "122/61", "133/66",
            "166/83", "200/100", "222/111", "266/133", "288/144", "300/150", "333/166"
        };
        const char *drvs[4] = { lang_get(LK_Default), "INFERNO", "MARCH33", "NP9660" };
        const char *bins[4] = { lang_get(LK_Default), "EBOOT.BIN", "EBOOT.OLD", "BOOT.BIN" };
        const char *togs[3] = { lang_get(LK_Default), lang_get(LK_Enable), lang_get(LK_Disable) };
        mskin_begin_mini(21, lang_get(LK_Adrenaline_options), 8, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);
        mskin_mark_dropdown();
        mskin_draw_mini_row(1, lang_get(LK_Driver_colon), drvs[s_adr_edit.driver % 4], s_gsel == 1, NULL, -1);
        mskin_mark_dropdown();
        mskin_draw_mini_row(2, lang_get(LK_Execute_colon), bins[s_adr_edit.bin % 4], s_gsel == 2, NULL, -1);
        mskin_mark_dropdown();
        mskin_draw_mini_row(3, lang_get(LK_Plugins_colon), togs[s_adr_edit.plugins % 3], s_gsel == 3, NULL, -1);
        const char *sp = (s_adr_edit.speed == 0) ? lang_get(LK_Default) : speeds[s_adr_edit.speed % 15];
        mskin_mark_dropdown();
        mskin_draw_mini_row(4, lang_get(LK_CPU_speed_colon), sp ? sp : lang_get(LK_Default), s_gsel == 4, NULL, -1);
        mskin_mark_dropdown();
        mskin_draw_mini_row(5, lang_get(LK_High_memory_colon), togs[s_adr_edit.hm % 3], s_gsel == 5, NULL, -1);
        mskin_mark_dropdown();
        mskin_draw_mini_row(6, lang_get(LK_NoDRM_engine_colon), togs[s_adr_edit.nonpdrm % 3], s_gsel == 6, NULL, -1);
        mskin_mark_dropdown();
        mskin_draw_mini_row(7, lang_get(LK_Suspend_threads_colon), s_adr_edit.suspend ? lang_get(LK_Yes) : lang_get(LK_No), s_gsel == 7, NULL, -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, (s_gsel == 0) ? lang_get(LK_Save) : lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 22) {
        mskin_begin_mini(22, lang_get(LK_Add_to_collection), 3, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);
        const char *cname = (s_col_pick_idx == 0) ? lang_get(LK_New_collection)
                                                  : g_app.collections[s_col_pick_idx - 1].display_name;
        mskin_mark_dropdown();
        mskin_draw_mini_row(1, lang_get(LK_Collections_colon), cname, s_gsel == 1, NULL, -1);
        mskin_draw_mini_row(2, lang_get(LK_Add_to_collection), NULL, s_gsel == 2, NULL, -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 23) {
        mskin_begin_mini(23, lang_get(LK_Remove_from_collection), 3, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);
        if (s_rem_col_count == 0) {
            snprintf(val, sizeof(val), "%s", lang_get(LK_No_collections));
        } else {
            int ci = s_rem_col_indices[s_rem_pick_idx];
            snprintf(val, sizeof(val), "%s", g_app.collections[ci].display_name);
            mskin_mark_dropdown();
        }
        mskin_draw_mini_row(1, lang_get(LK_Collections_colon), val, s_gsel == 1, NULL, -1);
        mskin_draw_mini_row(2, lang_get(LK_Remove_from_collection), NULL, s_gsel == 2, NULL, -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 24) {
        mskin_begin_page(24, lang_get(LK_Edit_collections), s_gsel, 6, 1, false);
        bool has_c = (g_app.collection_count > 0);
        if (has_c) snprintf(val, sizeof(val), "%s", g_app.collections[s_edit_col_idx].display_name);
        else snprintf(val, sizeof(val), "%s", lang_get(LK_No_collections));
        mskin_draw_row(0, 92.0f, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, false);
        if (has_c) mskin_mark_dropdown();
        mskin_draw_row(1, 139.0f, lang_get(LK_Collections_colon), val, s_gsel == 1, NULL, !has_c);
        mskin_draw_row(2, 186.0f, "Customize Collection", NULL, s_gsel == 2, NULL, !has_c);
        mskin_draw_row(3, 233.0f, lang_get(LK_Rename), NULL, s_gsel == 3, NULL, !has_c);
        mskin_draw_row(4, 280.0f, lang_get(LK_Delete), NULL, s_gsel == 4, NULL, !has_c);
        mskin_draw_row(5, 327.0f, "Add Category", NULL, s_gsel == 5, NULL, false);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_page(8, 0, 6);
    } else if (m == 25) {
        const char *fnames[4] = {
            lang_get(LK_All_Games), lang_get(LK_Favorites_Only), lang_get(LK_Missing_Covers), lang_get(LK_Compatibility_Tagged)
        };
        mskin_begin_mini(25, lang_get(LK_Category), 6, s_gsel, 0.0f);
        mskin_mark_dropdown();
        mskin_draw_mini_row(0, fnames[s_filter_pick % 4], NULL, s_gsel == 0, g_ui_assets.setting_icon[SET_IC_FILTER], -1);
        mskin_draw_mini_row(1, lang_get(LK_Random_Game), NULL, s_gsel == 1, g_ui_assets.setting_icon[SET_IC_RANDOM], -1);
        mskin_draw_mini_row(2, lang_get(LK_System_Apps), NULL, s_gsel == 2, g_ui_assets.setting_icon[SET_IC_CATEGORIES], -1);
        mskin_draw_mini_row(3, lang_get(LK_Favorites), NULL, s_gsel == 3, g_ui_assets.setting_icon[SET_IC_HEART], -1);
        mskin_draw_mini_row(4, lang_get(LK_Homebrews), NULL, s_gsel == 4, g_ui_assets.setting_icon[SET_IC_CATEGORIES], -1);
        mskin_draw_mini_row(5, lang_get(LK_Add_to_collection), NULL, s_gsel == 5, g_ui_assets.setting_icon[SET_IC_CATEGORIES], -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, lang_get(LK_Select));
        mskin_end_mini();
    } else if (m == 26) {
        const char *ctitle = (s_sort_col_idx >= 0 && s_sort_col_idx < g_app.collection_count)
                           ? g_app.collections[s_sort_col_idx].display_name : "Customize Collection";
        GameList *gl = (s_sort_col_idx >= 0 && s_sort_col_idx < g_app.collection_count)
                     ? &g_app.collections[s_sort_col_idx].games : NULL;
        int cnt = gl ? (gl->count + 1) : 1;
        mskin_begin_page(26, ctitle, s_gsel, cnt, 1, false);
        int win = (!mskin_is_sidebar_style() || (g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE))) ? s_gscroll : 0;
        for (int r = 0; r < cnt; r++) {
            if (win > 0 && (r < win || r >= win + 8)) continue;
            float y = (!mskin_is_sidebar_style() || (g_app.cfg.ps5ViewStyle == VIEW_DECKISH || (g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)))
                    ? (92.0f + (float)(r - win) * 47.0f) : (92.0f + (float)r * 47.0f);
            if (r == 0) {
                mskin_draw_row(0, y, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, false);
            } else if (gl) {
                bool grabbed = (s_sort_grabbed && s_gsel == r);
                if (grabbed) {
                    snprintf(val, sizeof(val), "UP/DOWN  #%d  [MOVING]", r);
                } else {
                    snprintf(val, sizeof(val), "#%d", r);
                }
                mskin_draw_row(r, y, gl->items[r - 1].apptitle, val, s_gsel == r, NULL, false);
            }
        }
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, s_sort_grabbed ? "Drop" : "Move");
        if (!s_sort_grabbed && s_gsel >= 1 && s_gsel < cnt) mskin_add_footer(g_ui_assets.btn_square, "Remove");
        mskin_end_page(8, win, cnt);
    } else if (m == 27 && g) {
        const char *sys_id = cores_get_system_id_for_apptype(g->app_type);
        const char *avail[16];
        int acnt = sys_id ? cores_get_available(sys_id, avail, 16) : 0;
        const char *glob_id = sys_id ? cores_get_global_core(sys_id) : NULL;
        char glob_name[96] = "-", pick_name[128] = "-";
        if (sys_id && glob_id) cores_format_display_name(sys_id, glob_id, glob_name, sizeof(glob_name));
        if (s_gcore_idx == 0) {
            snprintf(pick_name, sizeof(pick_name), "%s", lang_get(LK_Use_Global));
        } else if (sys_id && s_gcore_idx - 1 < acnt) {
            cores_format_display_name(sys_id, avail[s_gcore_idx - 1], pick_name, sizeof(pick_name));
        }
        mskin_begin_mini(27, lang_get(LK_Emulator_core), 4, s_gsel, 0.0f);
        mskin_draw_mini_row(0, lang_get(LK_Back_Chevron), NULL, s_gsel == 0, NULL, -1);
        if (acnt > 0) mskin_mark_dropdown();
        mskin_draw_mini_row(1, lang_get(LK_Core_colon), pick_name, s_gsel == 1, NULL, -1);
        mskin_draw_mini_row(2, lang_get(LK_Global_core_colon), glob_name, s_gsel == 2, NULL, -1);
        mskin_draw_mini_row(3, lang_get(LK_Save), NULL, s_gsel == 3, NULL, -1);
        mskin_add_footer(g_ui_assets.btn_o, mskin_o_label());
        mskin_add_footer(g_ui_assets.btn_x, (s_gsel == 3) ? lang_get(LK_Save) : lang_get(LK_Select));
        mskin_end_mini();
    }
    if (m == 1 && g && s_crop_open && !(g_app.cfg.ps5ViewStyle == VIEW_DECKISH || g_app.cfg.ps5ViewStyle == VIEW_FLIXISH || g_app.cfg.ps5ViewStyle == VIEW_CARTRIDGE)) crop_modal_draw(g);
    art_picker_draw(g);
    mskin_dd_draw();
}
