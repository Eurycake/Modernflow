#include "scanner/launcher.h"
#include "core/config.h"
#include "core/cores.h"
#include "core/cache.h"
#include "core/plugins.h"
#include "core/lang.h"
#include "platform/vita_sys.h"
#include "platform/vita_net.h"
#include "platform/vita_input.h"
#include "platform/vita_audio.h"
#include "platform/vita_db.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <zlib.h>
#include <psp2/io/fcntl.h>
#define ADR_OPTS_FILE MF_DATA_DIR "/adrenaline_overrides.dat"
#define LAST_LAUNCHED_FILE MF_DATA_DIR "/last_launched.dat"
#define RETROLNCR_DIR "ux0:/app/RETROLNCR"
#define RETROLNCR_VPK "app0:/payloads/RetroFlow Adrenaline Launcher.vpk"
typedef struct {
    char id[256];
    AdrenalineGameOpts opts;
} AdrOptRec;
static AdrOptRec *s_adr_opts = NULL;
static int s_adr_n = 0;
static int s_adr_cap = 0;
void launcher_load_adrenaline_opts(void) {
    s_adr_n = 0;
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(ADR_OPTS_FILE, &sz);
    if (!txt) return;
    char *p = txt;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        AdrOptRec r;
        memset(&r, 0, sizeof(r));
        char *t = strchr(p, '\t');
        if (t) {
            *t = '\0';
            snprintf(r.id, sizeof(r.id), "%s", p);
            sscanf(t + 1, "%d,%d,%d,%d,%d,%d,%d",
                   &r.opts.driver, &r.opts.bin, &r.opts.plugins,
                   &r.opts.speed, &r.opts.hm, &r.opts.nonpdrm, &r.opts.suspend);
            if (s_adr_n >= s_adr_cap) {
                s_adr_cap = s_adr_cap == 0 ? 16 : s_adr_cap * 2;
                s_adr_opts = realloc(s_adr_opts, (size_t)s_adr_cap * sizeof(AdrOptRec));
            }
            s_adr_opts[s_adr_n++] = r;
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(txt);
}
static void save_adr_opts(void) {
    FILE *fp = fopen(ADR_OPTS_FILE, "w");
    if (!fp) return;
    for (int i = 0; i < s_adr_n; i++) {
        const AdrenalineGameOpts *o = &s_adr_opts[i].opts;
        fprintf(fp, "%s\t%d,%d,%d,%d,%d,%d,%d\n",
                s_adr_opts[i].id, o->driver, o->bin, o->plugins,
                o->speed, o->hm, o->nonpdrm, o->suspend);
    }
    fclose(fp);
}
void launcher_get_adrenaline_opts(const char *game_id, AdrenalineGameOpts *out) {
    memset(out, 0, sizeof(*out));
    if (!game_id) return;
    for (int i = 0; i < s_adr_n; i++) {
        if (strcmp(s_adr_opts[i].id, game_id) == 0) {
            *out = s_adr_opts[i].opts;
            return;
        }
    }
}
void launcher_set_adrenaline_opts(const char *game_id, const AdrenalineGameOpts *opts) {
    if (!game_id || !game_id[0] || !opts) return;
    for (int i = 0; i < s_adr_n; i++) {
        if (strcmp(s_adr_opts[i].id, game_id) == 0) {
            s_adr_opts[i].opts = *opts;
            save_adr_opts();
            return;
        }
    }
    if (s_adr_n >= s_adr_cap) {
        s_adr_cap = s_adr_cap == 0 ? 16 : s_adr_cap * 2;
        s_adr_opts = realloc(s_adr_opts, (size_t)s_adr_cap * sizeof(AdrOptRec));
    }
    snprintf(s_adr_opts[s_adr_n].id, 256, "%s", game_id);
    s_adr_opts[s_adr_n].opts = *opts;
    s_adr_n++;
    save_adr_opts();
}
static void wr_le32(uint8_t *buf, uint32_t off, uint32_t val) {
    buf[off + 0] = (uint8_t)(val & 0xFF);
    buf[off + 1] = (uint8_t)((val >> 8) & 0xFF);
    buf[off + 2] = (uint8_t)((val >> 16) & 0xFF);
    buf[off + 3] = (uint8_t)((val >> 24) & 0xFF);
}
static bool write_adrenaline_boot_bin(const char *rom_path, const AdrenalineGameOpts *opts) {
    if (!sys_does_dir_exist(RETROLNCR_DIR "/data")) return false;
    size_t sz = 0;
    uint8_t *bin = (uint8_t *)sys_read_file_all("app0:/payloads/boot.bin", &sz);
    if (!bin || sz < 0x140) {
        free(bin);
        bin = (uint8_t *)calloc(1, 320);
        sz = 320;
    }
    sys_delete_file(RETROLNCR_DIR "/data/boot.inf");
    sys_delete_file(RETROLNCR_DIR "/data/boot.bin");
    sys_delete_file(RETROLNCR_DIR "/data/config.bin");
    uint32_t drv = 0;
    if (opts->driver == 1) drv = 1;
    else if (opts->driver == 2) drv = 2;
    wr_le32(bin, 0x04, drv);
    memcpy(bin + 0x2C, "BBD1", 4);
    uint32_t bval = (opts->bin >= 1 && opts->bin <= 3) ? (uint32_t)(opts->bin - 1) : 0;
    wr_le32(bin, 0x08, bval);
    wr_le32(bin, 0x14, (uint32_t)g_app.cfg.setAdrPSButton);
    if (opts->suspend != 0) wr_le32(bin, 0x18, (uint32_t)opts->suspend);
    if (opts->speed != 0)   wr_le32(bin, 0x1C, (uint32_t)opts->speed);
    if (opts->plugins != 0) wr_le32(bin, 0x20, (uint32_t)opts->plugins);
    if (opts->nonpdrm != 0) wr_le32(bin, 0x24, (uint32_t)opts->nonpdrm);
    if (opts->hm != 0)      wr_le32(bin, 0x28, (uint32_t)opts->hm);
    char p2g[512];
    char check_pbp[544];
    snprintf(check_pbp, sizeof(check_pbp), "%s/EBOOT.PBP", rom_path);
    if (sys_does_file_exist(check_pbp)) {
        snprintf(p2g, sizeof(p2g), "%s", check_pbp);
    } else {
        snprintf(p2g, sizeof(p2g), "%s", rom_path);
    }
    char *pspe = strstr(p2g, "/pspemu/");
    if (pspe) memmove(pspe, pspe + 1, strlen(pspe + 1) + 1);
    for (char *c = p2g; *c; c++) *c = (char)tolower((unsigned char)*c);
    memset(bin + 0x40, 0, 256);
    size_t pl = strlen(p2g);
    if (pl > 255) pl = 255;
    memcpy(bin + 0x40, p2g, pl);
    bool ok = sys_write_file_all(RETROLNCR_DIR "/data/boot.bin", bin, sz);
    free(bin);
    return ok;
}
static bool ensure_emulator(const char *title_id, const char *err_msg) {
    if (sys_does_app_exist(title_id)) return true;
    input_msg_alert(err_msg);
    return false;
}
static bool is_pspemu_path(const char *path) {
    return path && (strstr(path, "/pspemu/") != NULL || strstr(path, ":/pspemu/") != NULL);
}
static bool finish_launch_res(int rc, const char *label, bool exit_on_success) {
    if (rc < 0) {
        plugin_clear_stale_launch_req();
        char msg[256];
        snprintf(msg, sizeof(msg), "Failed to launch %s (0x%08X)",
                 (label && label[0]) ? label : "application", (unsigned int)rc);
        input_msg_alert(msg);
        return false;
    }
    if (exit_on_success) {
        audio_stop_bgm();
        sys_exit();
    }
    return true;
}
static bool launch_sysapp_uri(const char *tid) {
    struct { const char *id; const char *uri; } map[] = {
        {"NPXS10000", "near:"},
        {"NPXS10001", "pspy:"},
        {"NPXS10002", "psns:browse?category=STORE-MSF73008-VITAGAMES:"},
        {"NPXS10003", "wbapp0:"},
        {"NPXS10004", "photo:"},
        {"NPXS10008", "pstc:"},
        {"NPXS10009", "music:"},
        {"NPXS10014", "psnmsg:"},
        {"NPXS10072", "email:"},
        {"NPXS10078", "scecomboplay:"},
        {"NPXS10091", "scecalendar:"},
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (strcmp(tid, map[i].id) == 0) {
            return finish_launch_res(sys_execute_uri(map[i].uri), tid, false);
        }
    }
    return finish_launch_res(sys_launch_sysapp(tid), tid, false);
}
static void emu4_encode(const char *src, char *dst, size_t max_len) {
    static const char hex[] = "0123456789ABCDEF";
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 4 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == ':' || c == '/') {
            dst[j++] = (char)c;
        } else {
            dst[j++] = '%';
            dst[j++] = hex[(c >> 4) & 0xF];
            dst[j++] = hex[c & 0xF];
        }
    }
    dst[j] = '\0';
}
bool launcher_install_adrenaline_vpk(void) {
    return sys_install_vpk(RETROLNCR_VPK);
}
int launcher_install_adrenaline_vpk_poll(void) {
    return sys_install_vpk_poll();
}
static bool adr_file_crc32(const char *path, uint32_t *out_crc) {
    if (!path || !out_crc) return false;
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return false;
    uint8_t buf[16384];
    uLong crc = crc32(0L, Z_NULL, 0);
    int rd;
    while ((rd = sceIoRead(fd, buf, sizeof(buf))) > 0) {
        crc = crc32(crc, buf, (uInt)rd);
    }
    sceIoClose(fd);
    if (rd < 0) return false;
    *out_crc = (uint32_t)crc;
    return true;
}
static bool adr_in_list(uint32_t crc, const uint32_t *list, int n) {
    for (int i = 0; i < n; i++) {
        if (crc == list[i]) return true;
    }
    return false;
}
bool launcher_ensure_adrenaline_modules(bool silent_if_ok) {
    const char *adr_dir = "ux0:/app/PSPEMUCFW";
    const char *mod_dir = "ux0:/app/PSPEMUCFW/sce_module";
    if (!sys_does_dir_exist(mod_dir)) return false;

    static const char *const k_names[5] = {
        "adrbubblebooter.suprx",
        "adrenaline_kernel.skprx",
        "adrenaline_user.suprx",
        "adrenaline_vsh.suprx",
        "bootconv.suprx"
    };
    static const uint32_t k_target_v7[5]   = { 0x039095fdU, 0x21bd6d72U, 0x2c6fb429U, 0x485293a1U, 0xd072fe17U };
    static const uint32_t k_target_802[5]  = { 0x02c3104eU, 0x373bd9d6U, 0xa046ad91U, 0x2a23114dU, 0x84bf1418U };
    static const uint32_t k_target_810[5]  = { 0x0fb44ed7U, 0xe4ed80a9U, 0x594f61c5U, 0x00e238abU, 0x508a48eaU };

    static const uint32_t k_v7_k[]  = { 0x20f7c5cdU, 0xc9f84053U, 0x21bd6d72U };
    static const uint32_t k_v7_u[]  = { 0x5487a9c3U, 0xf5116106U, 0x9e1b321aU, 0x2c6fb429U };
    static const uint32_t k_v7_v[]  = { 0xfa85cd74U, 0x485293a1U };

    static const uint32_t k_802_k[] = { 0x3b998f83U, 0x373bd9d6U };
    static const uint32_t k_802_u[] = { 0xeddf100eU, 0xcb75a035U, 0x6c4b9257U, 0xa046ad91U };
    static const uint32_t k_802_v[] = { 0xcae14c01U, 0x2a23114dU };

    static const uint32_t k_810_k[] = { 0xa075dc96U, 0xe4ed80a9U };
    static const uint32_t k_810_u[] = { 0x440f05dfU, 0x594f61c5U };
    static const uint32_t k_810_v[] = { 0x0c0f9dd8U, 0x00e238abU };

    uint32_t ck = 0, cu = 0, cv = 0;
    bool hk = adr_file_crc32("ux0:/app/PSPEMUCFW/sce_module/adrenaline_kernel.skprx", &ck);
    bool hu = adr_file_crc32("ux0:/app/PSPEMUCFW/sce_module/adrenaline_user.suprx", &cu);
    bool hv = adr_file_crc32("ux0:/app/PSPEMUCFW/sce_module/adrenaline_vsh.suprx", &cv);

    const char *src_dir = NULL;
    const uint32_t *target = NULL;
    const char *fam_label = NULL;
    if (hk && hu && hv &&
        adr_in_list(ck, k_v7_k, 3) && adr_in_list(cu, k_v7_u, 4) && adr_in_list(cv, k_v7_v, 2)) {
        src_dir = "app0:/payloads/abm/modules/sce_module_abm_v7";
        target = k_target_v7;
        fam_label = "Adrenaline v7";
    } else if (hk && hu && hv &&
               adr_in_list(ck, k_802_k, 2) && adr_in_list(cu, k_802_u, 4) && adr_in_list(cv, k_802_v, 2)) {
        src_dir = "app0:/payloads/abm/modules/sce_module_abm_8.0.2";
        target = k_target_802;
        fam_label = "Adrenaline 8.0.2";
    } else if (hk && hu && hv &&
               adr_in_list(ck, k_810_k, 2) && adr_in_list(cu, k_810_u, 2) && adr_in_list(cv, k_810_v, 2)) {
        src_dir = "app0:/payloads/abm/modules/sce_module_abm_8.1.0";
        target = k_target_810;
        fam_label = "Adrenaline 8.1.0";
    } else {
        if (!silent_if_ok) {
            input_msg_alert("Unsupported Adrenaline version detected.\nNo Adrenaline files were modified.");
        }
        return false;
    }

    bool need_copy[5] = { false, false, false, false, false };
    int update_cnt = 0;
    char dst_p[256], src_p[256], new_p[256];
    for (int i = 0; i < 5; i++) {
        snprintf(dst_p, sizeof(dst_p), "%s/%s", mod_dir, k_names[i]);
        uint32_t cur_crc = 0;
        if (!adr_file_crc32(dst_p, &cur_crc) || cur_crc != target[i]) {
            need_copy[i] = true;
            update_cnt++;
        }
    }
    char abin_dst[256], mcol_dst[256];
    snprintf(abin_dst, sizeof(abin_dst), "%s/adrenaline.bin", adr_dir);
    snprintf(mcol_dst, sizeof(mcol_dst), "%s/menucolor.bin", adr_dir);
    bool copy_bins = false;
    if (!sys_does_file_exist(abin_dst) && sys_does_file_exist("app0:/payloads/abm/bubbles/adrenaline.bin")) {
        sys_copy_file("app0:/payloads/abm/bubbles/adrenaline.bin", abin_dst);
        copy_bins = true;
    }
    if (!sys_does_file_exist(mcol_dst) && sys_does_file_exist("app0:/payloads/abm/bubbles/menucolor.bin")) {
        sys_copy_file("app0:/payloads/abm/bubbles/menucolor.bin", mcol_dst);
        copy_bins = true;
    }
    if (update_cnt == 0 && !copy_bins) return true;
    if (update_cnt == 0) {
        if (!silent_if_ok) input_msg_alert("Adrenaline launcher files are up to date.");
        return true;
    }

    bool ready = true;
    for (int i = 0; i < 5; i++) {
        if (!need_copy[i]) continue;
        snprintf(src_p, sizeof(src_p), "%s/%s", src_dir, k_names[i]);
        snprintf(new_p, sizeof(new_p), "%s/%s.new", mod_dir, k_names[i]);
        if (sys_does_file_exist(new_p)) sys_delete_file(new_p);
        uint32_t scrc = 0, ncrc = 0;
        if (ready && adr_file_crc32(src_p, &scrc) && scrc == target[i] &&
            sys_copy_file(src_p, new_p) && adr_file_crc32(new_p, &ncrc) && ncrc == target[i]) {
            continue;
        }
        ready = false;
    }
    if (!ready) {
        for (int i = 0; i < 5; i++) {
            if (!need_copy[i]) continue;
            snprintf(new_p, sizeof(new_p), "%s/%s.new", mod_dir, k_names[i]);
            if (sys_does_file_exist(new_p)) sys_delete_file(new_p);
        }
        if (!silent_if_ok) input_msg_alert("Failed to prepare Adrenaline module updates.");
        return false;
    }

    bool failed = false;
    for (int i = 0; i < 5; i++) {
        if (!need_copy[i]) continue;
        snprintf(src_p, sizeof(src_p), "%s/%s", src_dir, k_names[i]);
        snprintf(dst_p, sizeof(dst_p), "%s/%s", mod_dir, k_names[i]);
        snprintf(new_p, sizeof(new_p), "%s/%s.new", mod_dir, k_names[i]);
        if (sys_does_file_exist(dst_p)) sys_delete_file(dst_p);
        sys_rename(new_p, dst_p);
        uint32_t dcrc = 0;
        if (!adr_file_crc32(dst_p, &dcrc) || dcrc != target[i]) {
            sys_copy_file(src_p, dst_p);
            if (!adr_file_crc32(dst_p, &dcrc) || dcrc != target[i]) failed = true;
        }
    }
    if (failed) {
        input_msg_alert("Failed to install some Adrenaline modules.\nPlease reinstall Adrenaline if issues occur.");
        return false;
    }
    char msg[256];
    snprintf(msg, sizeof(msg),
             "Updated Adrenaline modules for %s.\n\nRestart your PS Vita now for changes to take effect?",
             fam_label);
    if (input_msg_confirm(msg)) {
        sys_reboot();
    }
    return false;
}
bool launcher_launch_default_app(const char *title_id) {
    if (!title_id || !title_id[0]) return false;
    if (strcmp(title_id, "NPXS10015") == 0) {
        return finish_launch_res(sys_open_settings(), title_id, false);
    }
    if (strncmp(title_id, "NPXS", 4) == 0) {
        return launch_sysapp_uri(title_id);
    }
    if (!sys_does_app_exist(title_id)) {
        input_msg_alert(lang_get(LK_Game_not_installed_rescan));
        return false;
    }
    plugin_mark_launch_req();
    return finish_launch_res(sys_launch_app(title_id), title_id, true);
}
static void derive_tid_from_path(const GameEntry *g, char *out, size_t max_len) {
    if (g->name[0]) {
        snprintf(out, max_len, "%s", g->name);
        return;
    }
    out[0] = '\0';
    if (!g->game_path[0]) return;
    const char *slash = strrchr(g->game_path, '/');
    const char *seg = slash ? (slash + 1) : g->game_path;
    snprintf(out, max_len, "%s", seg);
}
static bool is_emulator_title_id(const char *tid) {
    if (!tid || !tid[0]) return false;
    static const char *k_emus[] = {
        "RETROVITA", "RBOX00001", "EMU4VPLUS", "DEDALOX64",
        "FLYCASTDC", "DSVITA000", "AZAHARPSV", "VSCU00001",
        "EASYRPG01", "RETROLNCR", "PSPEMUCFW", NULL
    };
    for (int i = 0; k_emus[i]; i++) {
        if (strcasecmp(tid, k_emus[i]) == 0) return true;
    }
    return false;
}
static void save_last_launched(const GameEntry *g) {
    if (!g) return;
    if ((g->app_type == 0 || g->app_type == 1) && is_emulator_title_id(g->name)) return;
    FILE *fp = fopen(LAST_LAUNCHED_FILE, "w");
    if (!fp) return;
    fprintf(fp, "%d\t%d\t%s\t%s\n", g_app.current_category, g->app_type, g->name, g->game_path);
    fclose(fp);
}
static int find_game_in_list(const GameList *list, int app_type, const char *name, const char *game_path) {
    if (!list || list->count <= 0) return -1;
    if (game_path && game_path[0]) {
        for (int i = 0; i < list->count; i++) {
            if (list->items[i].app_type == app_type &&
                strcmp(list->items[i].game_path, game_path) == 0) {
                return i;
            }
        }
    }
    if (name && name[0]) {
        for (int i = 0; i < list->count; i++) {
            if (list->items[i].app_type == app_type &&
                strcmp(list->items[i].name, name) == 0) {
                return i;
            }
        }
        for (int i = 0; i < list->count; i++) {
            if (strcmp(list->items[i].name, name) == 0) {
                return i;
            }
        }
    }
    return -1;
}
bool launcher_restore_last_launched(void) {
    size_t sz = 0;
    char *txt = (char *)sys_read_file_all(LAST_LAUNCHED_FILE, &sz);
    int saved_cat = -1;
    int app_type = -1;
    char name[256] = "";
    char gpath[512] = "";
    if (txt) {
        char *eol = strchr(txt, '\n');
        if (eol) *eol = '\0';
        char *t1 = strchr(txt, '\t');
        char *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        char *t3 = t2 ? strchr(t2 + 1, '\t') : NULL;
        if (t1 && t2 && t3) {
            *t1 = '\0'; *t2 = '\0'; *t3 = '\0';
            saved_cat = atoi(txt);
            app_type  = atoi(t1 + 1);
            snprintf(name, sizeof(name), "%s", t2 + 1);
            snprintf(gpath, sizeof(gpath), "%s", t3 + 1);
        }
        free(txt);
    } else if (g_app.recently_played.count > 0) {
        const GameEntry *r = &g_app.recently_played.items[0];
        app_type = r->app_type;
        snprintf(name, sizeof(name), "%s", r->name);
        snprintf(gpath, sizeof(gpath), "%s", r->game_path);
    } else {
        return false;
    }
    if ((app_type == 0 || app_type == 1) && is_emulator_title_id(name)) {
        name[0] = '\0'; gpath[0] = '\0';
        for (int ri = 0; ri < g_app.recently_played.count; ri++) {
            const GameEntry *r = &g_app.recently_played.items[ri];
            if ((r->app_type == 0 || r->app_type == 1) && is_emulator_title_id(r->name)) continue;
            app_type = r->app_type;
            snprintf(name, sizeof(name), "%s", r->name);
            snprintf(gpath, sizeof(gpath), "%s", r->game_path);
            break;
        }
    }
    if (!name[0] && !gpath[0]) return false;
    int idx = find_game_in_list(&g_app.active_view_list, app_type, name, gpath);
    if (idx >= 0) {
        g_app.selected_index = idx;
        return true;
    }
    if (g_app.cfg.startCategory != 50) {
        return false;
    }
    if (saved_cat >= 0 && saved_cat != g_app.current_category &&
        (saved_cat < 51 || (saved_cat - 51 < g_app.collection_count)) &&
        config_is_category_visible(saved_cat)) {
        int prev_cat = g_app.current_category;
        g_app.current_category = saved_cat;
        cache_rebuild_active_list();
        idx = find_game_in_list(&g_app.active_view_list, app_type, name, gpath);
        if (idx >= 0) {
            g_app.selected_index = idx;
            return true;
        }
        g_app.current_category = prev_cat;
        cache_rebuild_active_list();
    }
    int fallbacks[2] = { 0, 2 };
    for (int f = 0; f < 2; f++) {
        int fc = fallbacks[f];
        if (fc == g_app.current_category) continue;
        if (fc == 2 && !config_is_category_visible(2)) continue;
        int prev_cat = g_app.current_category;
        g_app.current_category = fc;
        cache_rebuild_active_list();
        idx = find_game_in_list(&g_app.active_view_list, app_type, name, gpath);
        if (idx >= 0) {
            g_app.selected_index = idx;
            return true;
        }
        g_app.current_category = prev_cat;
        cache_rebuild_active_list();
    }
    return false;
}
static void record_game_launch(const GameEntry *g) {
    config_mark_game_seen(g);
    cache_push_recently_played(g);
    save_last_launched(g);
    plugin_mark_launch_req();
    audio_wait_sfx_brief(500);
}
bool launcher_launch_game(const GameEntry *g) {
    if (!g) return false;
    GameEntry entry = *g;
    g = &entry;
    int t = g->app_type_default;
    if (t == 0 && g->app_type != 0 && config_get_override_apptype(g->name) < 0) {
        t = g->app_type;
    }
    if (t == 0 || t == 1) {
        char tid[64];
        derive_tid_from_path(g, tid, sizeof(tid));
        if (!tid[0] || !sys_does_app_exist(tid)) {
            input_msg_alert(g->is_cartridge ? lang_get(LK_Insert_cartridge_try_again) : lang_get(LK_Game_not_installed_rescan));
            return false;
        }
        record_game_launch(g);
        return finish_launch_res(sys_launch_app(tid), g->apptitle[0] ? g->apptitle : tid, true);
    }
    if (t == 42) {
        config_mark_game_seen(g);
        return launch_sysapp_uri(g->name);
    }
    if (t == 39) {
        DbHandle *db = db_open_readonly("ur0:shell/db/app.db");
        char out[256] = "";
        bool ok = false;
        if (db) {
            ok = db_query_single_string(db, "SELECT title FROM tbl_appinfo_icon WHERE titleid = ?", g->name, out, sizeof(out));
            db_close(db);
        }
        if (!ok) ok = sys_does_app_exist(g->name);
        if (!ok) {
            input_msg_alert(lang_get(LK_Game_not_installed_rescan));
            return false;
        }
        record_game_launch(g);
        return finish_launch_res(sys_launch_app(g->name), g->apptitle[0] ? g->apptitle : g->name, true);
    }
    if (t == 2 || (t == 3 && is_pspemu_path(g->game_path))) {
        if (!sys_does_app_exist("RETROLNCR")) {
            if (input_msg_confirm("RetroFlow Adrenaline Launcher (RETROLNCR) is not installed.\nInstall it now?")) {
                if (launcher_install_adrenaline_vpk()) {
                    input_msg_alert(lang_get(LK_RETROLNCR_Installed));
                }
            }
            return false;
        }
        if (!ensure_emulator("PSPEMUCFW", lang_get(LK_Emulator_not_installed_Adrenaline))) return false;
        if (!launcher_ensure_adrenaline_modules(true)) return false;
        if (!sys_does_file_exist(g->game_path) && !sys_does_dir_exist(g->game_path)) {
            input_msg_alert(lang_get(LK_Game_not_installed_rescan));
            return false;
        }
        AdrenalineGameOpts opts;
        launcher_get_adrenaline_opts(g->name, &opts);
        record_game_launch(g);
        if (write_adrenaline_boot_bin(g->game_path, &opts)) {
            return finish_launch_res(sys_execute_uri("psgm:play?titleid=RETROLNCR"), "RETROLNCR", true);
        }
        plugin_clear_stale_launch_req();
        return false;
    }
    if (!sys_does_file_exist(g->game_path) && !sys_does_dir_exist(g->game_path)) {
        input_msg_alert(lang_get(LK_Game_not_installed_rescan));
        return false;
    }
    char uri[1024];
    if (t == 40) {
        if (!ensure_emulator("VSCU00001", lang_get(LK_Emulator_not_installed_ScummVM))) return false;
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=VSCU00001&path=%s&game_id=%s", g->game_path, g->name);
        return finish_launch_res(sys_execute_uri(uri), "ScummVM", true);
    }
    if (t == 41) {
        if (!ensure_emulator("FAKE00008", lang_get(LK_Emulator_not_installed_Pico8))) return false;
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=FAKE00008&param=%s", g->game_path);
        return finish_launch_res(sys_execute_uri(uri), "FAKE-08", true);
    }
    if (t == 5) {
        if (!ensure_emulator("DEDALOX64", lang_get(LK_Emulator_not_installed_DaedalusX64))) return false;
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=DEDALOX64&param=%s", g->game_path);
        return finish_launch_res(sys_execute_uri(uri), "DaedalusX64", true);
    }
    if (t == 11) {
        if (!ensure_emulator("FLYCASTDC", lang_get(LK_Emulator_not_installed_Flycast))) return false;
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=FLYCASTDC&param=%s", g->game_path);
        return finish_launch_res(sys_execute_uri(uri), "Flycast", true);
    }
    if (t == 43) {
        if (!ensure_emulator("DSVITA000", lang_get(LK_Emulator_not_installed_DSVita))) return false;
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=DSVITA000&param=%s", g->game_path);
        return finish_launch_res(sys_execute_uri(uri), "DSVita", true);
    }
    if (t == 47) {
        if (!ensure_emulator("AZAHARPSV", lang_get(LK_Emulator_not_installed_Azahar))) return false;
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=AZAHARPSV&param=%s", g->game_path);
        return finish_launch_res(sys_execute_uri(uri), "Azahar", true);
    }
    if (t == 46) {
        if (!ensure_emulator("EASYRPG01", lang_get(LK_Emulator_not_installed_EasyRPG))) return false;
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=EASYRPG01&project-path=%s", g->game_path);
        return finish_launch_res(sys_execute_uri(uri), "EasyRPG", true);
    }
    const char *core_id = cores_resolve_launch_core_id(t, g->game_path);
    const CoreDef *cd = core_find_by_id(core_id);
    if (cd && cd->emulator == EMU_REBOX) {
        if (!ensure_emulator("RBOX00001", "ReBOX (RBOX00001) is not installed.")) return false;
        sys_create_dir_recursive("ux0:data/rebox");
        FILE *rfp = fopen("ux0:data/rebox/rbx_game", "wb");
        if (!rfp) {
            return finish_launch_res(-1, "ReBOX (could not write rbx_game)", false);
        }
        fprintf(rfp, "%s\n", g->game_path);
        fclose(rfp);
        record_game_launch(g);
        return finish_launch_res(sys_launch_app("RBOX00001"), "ReBOX", true);
    }
    if (cd && cd->emulator == EMU_EMU4VITA) {
        if (!ensure_emulator("EMU4VPLUS", lang_get(LK_Emulator_not_installed_Emu4Vita))) return false;
        const char *cf = cd->core_file;
        if (strncmp(cf, "eboot_", 6) == 0) cf += 6;
        char enc_core[256], enc_rom[768];
        emu4_encode(cf, enc_core, sizeof(enc_core));
        emu4_encode(g->game_path, enc_rom, sizeof(enc_rom));
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=EMU4VPLUS&core=%s&rom=%s", enc_core, enc_rom);
        return finish_launch_res(sys_execute_uri(uri), "Emu4Vita++", true);
    } else {
        if (!ensure_emulator("RETROVITA", lang_get(LK_Emulator_not_installed_Retroarch))) return false;
        char core_path[256];
        core_id_to_path(core_id, core_path, sizeof(core_path));
        record_game_launch(g);
        snprintf(uri, sizeof(uri), "psgm:play?titleid=RETROVITA&param=%s&param2=%s", core_path, g->game_path);
        return finish_launch_res(sys_execute_uri(uri), "RetroArch", true);
    }
}
