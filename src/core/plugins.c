#include "core/plugins.h"
#include "core/types.h"
#include "platform/vita_sys.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MFR_DIR "ux0:/data/ModernflowReturn" /* old ModernflowReturn data folder */
#define RTL_DIR "ux0:/data/ReturnToLauncher"
#define RTL_CFG RTL_DIR "/config.txt"
#define RTL_SELF_ID "MODFLWC01"
#define AUTOBOOT_DIR "ux0:/data/AutoBoot"
#define AUTOBOOT_CFG AUTOBOOT_DIR "/boot.cfg"
#define AUTOBOOT_BAK AUTOBOOT_DIR "/boot.cfg.bak_modernflow"
#define AUTOBOOT_SELF_ID "MODFLWC01"
#define VAL_DIR "ux0:/data/VitaAutoLauncher"
#define VAL_CFG VAL_DIR "/config.txt"
#define VAL_SELF_ID "MODFLWC01"
#define AL_PAUSED_FILE MF_DATA_DIR "/paused_autolaunch.txt"

typedef struct {
    const char *file;
    const char *section;
    const char *bundled;
    const char *match_names[2];
} PluginMeta;

static const PluginMeta s_plugins[6] = {
    { "return-to-launcher.suprx", "main", "app0:/payloads/return_to_launcher/return-to-launcher.suprx", { "return-to-launcher.suprx", NULL } },
    { "BetterTrackPlug.skprx",  "KERNEL", "app0:/payloads/plugins/BetterTrackPlug.skprx",            { "bettertrackplug.skprx", "trackplug.skprx" } },
    { "AutoBoot.suprx",         "main",   "app0:/payloads/plugins/AutoBoot.suprx",                   { "autoboot.suprx", NULL } },
    { "VitaAutoLauncher.suprx", "main",   "app0:/payloads/plugins/VitaAutoLauncher.suprx",         { "vitaautolauncher.suprx", NULL } },
    { "ValCover.skprx",        "KERNEL", "app0:/payloads/plugins/ValCover.skprx",                  { "valcover.skprx", NULL } },
    { "ModernflowReturn.suprx", "main", "app0:/payloads/modernflow_return/ModernflowReturn.suprx", { "modernflowreturn.suprx", NULL } },
};

static const char *tai_dir(void) {
    if (sys_does_file_exist("ux0:tai/config.txt")) return "ux0:tai";
    return "ur0:tai";
}

static bool line_has_name(const char *line, const char *name) {
    while (*line == ' ' || *line == '\t') line++;
    if (!*line || *line == '#' || *line == '*') return false;
    const char *last_sep = strrchr(line, '/');
    const char *s2 = strrchr(line, '\\');
    const char *s3 = strrchr(line, ':');
    if (s2 && (!last_sep || s2 > last_sep)) last_sep = s2;
    if (s3 && (!last_sep || s3 > last_sep)) last_sep = s3;
    const char *base = last_sep ? last_sep + 1 : line;

    char clean[128];
    size_t i = 0;
    while (base[i] && base[i] != '\r' && base[i] != '\n' && base[i] != ' ' && base[i] != '\t' && i < sizeof(clean) - 1) {
        clean[i] = base[i];
        i++;
    }
    clean[i] = '\0';
    return strcasecmp(clean, name) == 0;
}

static bool line_matches_plugin(const char *line, const PluginMeta *pm) {
    for (int k = 0; k < 2 && pm->match_names[k]; k++) {
        if (line_has_name(line, pm->match_names[k])) return true;
    }
    return false;
}

static void rtl_trim(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = '\0';
}

bool rtl_config_get(const char *key, char *out, int out_max) {
    if (!key || !out || out_max <= 0) return false;
    out[0] = '\0';
    size_t sz = 0;
    char *cfg = (char *)sys_read_file_all(RTL_CFG, &sz);
    if (!cfg) return false;
    size_t klen = strlen(key);
    char *p = cfg;
    bool found = false;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        char *q = p;
        while (*q == ' ' || *q == '\t') q++;
        if (strncmp(q, key, klen) == 0 && q[klen] == '=') {
            char *v = q + klen + 1;
            while (*v == ' ' || *v == '\t') v++;
            rtl_trim(v);
            snprintf(out, (size_t)out_max, "%s", v);
            found = true;
        }
        if (!eol) break;
        p = eol + 1;
        if (found) break;
    }
    free(cfg);
    return found;
}

bool rtl_config_set(const char *key, const char *value) {
    if (!key || !key[0]) return false;
    sys_create_dir_recursive(RTL_DIR);
    size_t sz = 0;
    char *cfg = (char *)sys_read_file_all(RTL_CFG, &sz);
    size_t klen = strlen(key);
    size_t cap = (cfg ? sz : 0) + klen + (value ? strlen(value) : 0) + 8;
    char *out = (char *)malloc(cap);
    if (!out) { free(cfg); return false; }
    size_t olen = 0;
    bool replaced = false;
    if (cfg) {
        char *p = cfg;
        while (*p) {
            char *eol = strchr(p, '\n');
            size_t ll = eol ? (size_t)(eol - p) : strlen(p);
            char *q = p;
            while (*q == ' ' || *q == '\t') q++;
            if (!replaced && strncmp(q, key, klen) == 0 && q[klen] == '=') {
                olen += (size_t)snprintf(out + olen, cap - olen, "%s=%s\n", key, value ? value : "");
                replaced = true;
            } else {
                memcpy(out + olen, p, ll);
                olen += ll;
                out[olen++] = '\n';
            }
            if (!eol) break;
            p = eol + 1;
        }
    }
    if (!replaced) olen += (size_t)snprintf(out + olen, cap - olen, "%s=%s\n", key, value ? value : "");
    bool ok = sys_write_file_all(RTL_CFG, out, olen);
    free(out);
    free(cfg);
    return ok;
}

int rtl_get_int(const char *key, int def) {
    char v[32];
    if (!rtl_config_get(key, v, sizeof(v)) || !v[0]) return def;
    return atoi(v);
}

static bool rtl_list_has_id(const char *list, const char *id) {
    size_t n = strlen(id);
    const char *p = list;
    while (*p) {
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        const char *e = p;
        while (*e && *e != ',') e++;
        size_t len = (size_t)(e - p);
        while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
        if (len == n && strncasecmp(p, id, n) == 0) return true;
        if (!*e) break;
        p = e + 1;
    }
    return false;
}

bool rtl_launchers_has_self(void) {
    char cur[256];
    if (!rtl_config_get("launchers", cur, sizeof(cur))) return false;
    return rtl_list_has_id(cur, RTL_SELF_ID);
}

bool rtl_launchers_has_others(void) {
    char cur[256];
    if (!rtl_config_get("launchers", cur, sizeof(cur))) return false;
    const char *p = cur;
    while (*p) {
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        const char *e = p;
        while (*e && *e != ',') e++;
        size_t len = (size_t)(e - p);
        while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
        if (len > 0 && !(len == strlen(RTL_SELF_ID) && strncasecmp(p, RTL_SELF_ID, len) == 0)) return true;
        if (!*e) break;
        p = e + 1;
    }
    return false;
}

bool rtl_launchers_set_self(bool enable) {
    char cur[256];
    if (!rtl_config_get("launchers", cur, sizeof(cur))) cur[0] = '\0';
    if (enable) {
        if (rtl_list_has_id(cur, RTL_SELF_ID)) return true;
        char nv[320];
        if (cur[0]) snprintf(nv, sizeof(nv), "%s,%s", cur, RTL_SELF_ID);
        else snprintf(nv, sizeof(nv), "%s", RTL_SELF_ID);
        return rtl_config_set("launchers", nv);
    }
    char nv[256];
    size_t o = 0;
    nv[0] = '\0';
    const char *p = cur;
    while (*p) {
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        const char *e = p;
        while (*e && *e != ',') e++;
        size_t len = (size_t)(e - p);
        while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
        bool self = (len == strlen(RTL_SELF_ID) && strncasecmp(p, RTL_SELF_ID, len) == 0);
        if (!self && len > 0 && o + len + 2 < sizeof(nv)) {
            if (o) nv[o++] = ',';
            memcpy(nv + o, p, len);
            o += len;
            nv[o] = '\0';
        }
        if (!*e) break;
        p = e + 1;
    }
    return rtl_config_set("launchers", nv);
}

bool rtl_write_defaults(void) {
    sys_create_dir_recursive(RTL_DIR);
    static const char def[] =
        "# ReturnToLauncher (ux0:data/ReturnToLauncher/config.txt)\n"
        "# enabled 1 = on, 0 = off\n"
        "# launchers launcher title IDs, comma separated\n"
        "# autoboot title to open at start-up; empty = off\n"
        "# skip_button hold it on LiveArea to stay there\n"
        "# input_cancels 1 = a touch or press on LiveArea also stays\n"
        "# return_delay_ms wait before the launcher opens (0-30000)\n"
        "\n"
        "enabled=1\n"
        "launchers=" RTL_SELF_ID "\n"
        "autoboot=\n"
        "skip_button=UP\n"
        "input_cancels=1\n"
        "return_delay_ms=1000\n";
    return sys_write_file_all(RTL_CFG, def, strlen(def));
}

static void plugin_marker_path(const PluginMeta *pm, char *out, size_t max_len) {
    snprintf(out, max_len, MF_DATA_DIR "/managed_%s", pm->file);
}

/* taiHEN reads only one config: ux0:tai if present, else ur0:tai. */
static bool plugin_active_path(MfPluginId id, char *path, size_t max) {
    const PluginMeta *pm = &s_plugins[id];
    char cfgp[128];
    snprintf(cfgp, sizeof(cfgp), "%s/config.txt", tai_dir());
    size_t sz = 0;
    char *cfg = (char *)sys_read_file_all(cfgp, &sz);
    if (!cfg) return false;
    char *p = cfg;
    bool found = false;
    while (*p) {
        char *eol = strchr(p, '\n');
        if (eol) *eol = '\0';
        if (line_matches_plugin(p, pm)) {
            found = true;
            if (path) {
                char *q = p;
                while (*q == ' ' || *q == '\t') q++;
                snprintf(path, max, "%s", q);
                rtl_trim(path);
            }
            break;
        }
        if (!eol) break;
        p = eol + 1;
    }
    free(cfg);
    return found;
}

bool plugin_is_enabled(MfPluginId id) {
    return plugin_active_path(id, NULL, 0);
}

bool plugin_legacy_return_present(void) {
    const char *dirs[2] = { "ux0:tai", "ur0:tai" };
    for (int d = 0; d < 2; d++) {
        char cfgp[128];
        snprintf(cfgp, sizeof(cfgp), "%s/config.txt", dirs[d]);
        size_t sz = 0;
        char *cfg = (char *)sys_read_file_all(cfgp, &sz);
        if (!cfg) continue;
        char *p = cfg;
        bool found = false;
        while (*p) {
            char *eol = strchr(p, '\n');
            if (eol) *eol = '\0';
            if (line_has_name(p, "modernflowreturn.suprx")) { found = true; break; }
            if (!eol) break;
            p = eol + 1;
        }
        free(cfg);
        if (found) return true;
    }
    return false;
}

bool plugin_is_managed(MfPluginId id) {
    if (id < 0 || id > MF_PLUGIN_MFRETURN) return false;
    if (!plugin_is_enabled(id)) return false;
    char marker[160];
    plugin_marker_path(&s_plugins[id], marker, sizeof(marker));
    return sys_does_file_exist(marker);
}

static char *find_section_line(char *cfg, const char *section) {
    size_t slen = strlen(section);
    char *p = cfg;
    while (*p) {
        if (*p == '*') {
            if (strncasecmp(p + 1, section, slen) == 0) {
                char nxt = p[1 + slen];
                if (nxt == '\0' || nxt == '\r' || nxt == '\n' || nxt == ' ' || nxt == '\t') {
                    return p;
                }
            }
        }
        char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    return NULL;
}

/* Remove the old ModernflowReturn.suprx file and its tai lines before the new plugin is added. */
static void plugin_strip_legacy_return(void) {
    const char *dirs[2] = { "ux0:tai", "ur0:tai" };
    for (int d = 0; d < 2; d++) {
        const char *names[2] = { "ModernflowReturn.suprx", "modernflowreturn.suprx" };
        for (int n = 0; n < 2; n++) {
            char oldp[128];
            snprintf(oldp, sizeof(oldp), "%s/%s", dirs[d], names[n]);
            if (sys_does_file_exist(oldp)) sys_delete_file(oldp);
        }

        char cfgp[128], bakp[160];
        snprintf(cfgp, sizeof(cfgp), "%s/config.txt", dirs[d]);
        snprintf(bakp, sizeof(bakp), "%s.bak_modernflow_legacy", cfgp);
        size_t sz = 0;
        char *cfg = (char *)sys_read_file_all(cfgp, &sz);
        if (!cfg) continue;
        char *out = (char *)malloc(sz + 4);
        if (!out) { free(cfg); continue; }
        size_t olen = 0;
        bool changed = false;
        char *p = cfg;
        while (*p) {
            char *eol = strchr(p, '\n');
            if (eol) *eol = '\0';
            if (line_has_name(p, "modernflowreturn.suprx")) {
                changed = true;
            } else {
                size_t ll = strlen(p);
                memcpy(out + olen, p, ll);
                olen += ll;
                out[olen++] = '\n';
            }
            if (!eol) break;
            p = eol + 1;
        }
        out[olen] = '\0';
        if (changed) {
            sys_write_file_all(bakp, cfg, sz);
            sys_write_file_all(cfgp, out, olen);
        }
        free(out);
        free(cfg);
    }
}

bool plugin_install(MfPluginId id, char *err_buf, int err_max) {
    const PluginMeta *pm = &s_plugins[id];
    const char *td = tai_dir();
    char cfgp[128], plug_dst[128], bakp[160];
    snprintf(cfgp, sizeof(cfgp), "%s/config.txt", td);
    snprintf(plug_dst, sizeof(plug_dst), "%s/%s", td, pm->file);
    snprintf(bakp, sizeof(bakp), "%s.bak_modernflow", cfgp);

    size_t cfg_sz = 0;
    char *cfg = (char *)sys_read_file_all(cfgp, &cfg_sz);
    if (!cfg) {
        if (err_buf) snprintf(err_buf, (size_t)err_max, "tai/config.txt not found");
        return false;
    }
    int64_t want = sys_file_size(pm->bundled);
    if (want <= 0) {
        free(cfg);
        if (err_buf) snprintf(err_buf, (size_t)err_max, "plugin file missing from app");
        return false;
    }
    if (!sys_write_file_all(bakp, cfg, cfg_sz)) {
        free(cfg);
        if (err_buf) snprintf(err_buf, (size_t)err_max, "could not back up config.txt");
        return false;
    }

    if (sys_does_file_exist(plug_dst)) sys_delete_file(plug_dst);
    sys_copy_file(pm->bundled, plug_dst);
    if (sys_file_size(plug_dst) != want) {
        free(cfg);
        if (err_buf) snprintf(err_buf, (size_t)err_max, "could not copy plugin");
        return false;
    }

    if (!plugin_is_enabled(id)) {
        size_t new_cap = cfg_sz + strlen(plug_dst) + 64;
        char *new_cfg = (char *)malloc(new_cap);
        if (!new_cfg) { free(cfg); return false; }

        char *sec_pos = find_section_line(cfg, pm->section);
        if (sec_pos) {
            char *eol = strchr(sec_pos, '\n');
            size_t prefix_len = eol ? (size_t)(eol - cfg + 1) : strlen(cfg);
            memcpy(new_cfg, cfg, prefix_len);
            int n = snprintf(new_cfg + prefix_len, new_cap - prefix_len, "%s%s\n%s",
                             eol ? "" : "\n", plug_dst, eol ? (eol + 1) : "");
            (void)n;
        } else {
            snprintf(new_cfg, new_cap, "%s\n*%s\n%s\n", cfg, pm->section, plug_dst);
        }
        if (!sys_write_file_all(cfgp, new_cfg, strlen(new_cfg))) {
            sys_write_file_all(cfgp, cfg, cfg_sz);
            free(new_cfg);
            free(cfg);
            if (err_buf) snprintf(err_buf, (size_t)err_max, "could not write config.txt");
            return false;
        }
        free(new_cfg);
    }

    free(cfg);
    char marker[160];
    plugin_marker_path(pm, marker, sizeof(marker));
    sys_create_dir_recursive(MF_DATA_DIR);
    sys_write_file_all(marker, "1", 1);
    if (id == MF_PLUGIN_RETURN) {
        /* Set up the ReturnToLauncher settings file and add ModernFlow to launchers. */
        if (!sys_does_file_exist(RTL_CFG)) rtl_write_defaults();
        rtl_config_set("enabled", "1");
        rtl_launchers_set_self(true);
    }
    return true;
}

bool plugin_remove(MfPluginId id, char *err_buf, int err_max) {
    const PluginMeta *pm = &s_plugins[id];
    const char *dirs[2] = { "ux0:tai", "ur0:tai" };
    bool any_cfg = false;

    char marker[160];
    plugin_marker_path(pm, marker, sizeof(marker));
    if (sys_does_file_exist(marker)) sys_delete_file(marker);

    for (int d = 0; d < 2; d++) {
        char cfgp[128], bakp[160], plugp[128];
        snprintf(cfgp, sizeof(cfgp), "%s/config.txt", dirs[d]);
        snprintf(bakp, sizeof(bakp), "%s.bak_modernflow", cfgp);
        snprintf(plugp, sizeof(plugp), "%s/%s", dirs[d], pm->file);
        if (sys_does_file_exist(plugp)) sys_delete_file(plugp);

        size_t sz = 0;
        char *cfg = (char *)sys_read_file_all(cfgp, &sz);
        if (!cfg) continue;
        any_cfg = true;

        char *out = (char *)malloc(sz + 4);
        if (!out) { free(cfg); continue; }
        out[0] = '\0';
        size_t out_len = 0;
        bool changed = false;

        char *p = cfg;
        while (*p) {
            char *eol = strchr(p, '\n');
            if (eol) *eol = '\0';
            if (line_matches_plugin(p, pm)) {
                changed = true;
            } else {
                size_t ll = strlen(p);
                memcpy(out + out_len, p, ll);
                out_len += ll;
                out[out_len++] = '\n';
            }
            if (!eol) break;
            p = eol + 1;
        }
        out[out_len] = '\0';

        if (changed) {
            sys_write_file_all(bakp, cfg, sz);
            if (!sys_write_file_all(cfgp, out, out_len)) {
                free(out); free(cfg);
                if (err_buf) snprintf(err_buf, (size_t)err_max, "could not write config.txt");
                return false;
            }
        }
        free(out);
        free(cfg);
    }

    if (!any_cfg) {
        if (err_buf) snprintf(err_buf, (size_t)err_max, "tai/config.txt not found");
        return false;
    }
    if (id == MF_PLUGIN_RETURN) {
        rtl_launchers_set_self(false);
    }
    return true;
}

void plugin_mark_launch_req(void) {
    /* The own ModernflowReturn plugin needs a request file before a launch.
       Return to Launcher needs no file; it uses launchers= and launch.txt. */
    if (plugin_is_enabled(MF_PLUGIN_MFRETURN)) {
        sys_create_dir_recursive(MFR_DIR);
        sys_write_file_all(MFR_DIR "/launch.req", "1", 1);
    }
}

void plugin_clear_stale_launch_req(void) {
    sys_delete_file(RTL_DIR "/launch.txt");
    /* Remove files left by the old ModernflowReturn plugin. */
    if (sys_does_file_exist(MFR_DIR "/launch.req")) {
        sys_delete_file(MFR_DIR "/launch.req");
    }
    /* Keep the managed return-to-launcher.suprx and VitaAutoLauncher.suprx in tai/ synced with the app0: bundle */
    static const MfPluginId sync_ids[3] = { MF_PLUGIN_RETURN, MF_PLUGIN_VAL, MF_PLUGIN_MFRETURN };
    for (int si = 0; si < 3; si++) if (plugin_is_managed(sync_ids[si])) {
        const PluginMeta *pm = &s_plugins[sync_ids[si]];
        int64_t want = sys_file_size(pm->bundled);
        if (want > 0) {
            char dst[128];
            snprintf(dst, sizeof(dst), "%s/%s", tai_dir(), pm->file);
            if (sys_does_file_exist(dst) && sys_file_size(dst) != want) {
                sys_delete_file(dst);
                sys_copy_file(pm->bundled, dst);
            }
        }
    }
}

typedef struct {
    char tid[64];
    char text[32];
    bool has_data;
} PlaytimeCacheEntry;

#define PT_CACHE_MAX 64
static PlaytimeCacheEntry s_pt_cache[PT_CACHE_MAX];
static int s_pt_next = 0;

bool plugin_get_playtime(const char *title_id, char *out, int out_max) {
    if (!title_id || !title_id[0] || !out || out_max <= 0) return false;
    out[0] = '\0';

    for (int i = 0; i < PT_CACHE_MAX; i++) {
        if (s_pt_cache[i].tid[0] && strcmp(s_pt_cache[i].tid, title_id) == 0) {
            if (!s_pt_cache[i].has_data) return false;
            snprintf(out, (size_t)out_max, "%s", s_pt_cache[i].text);
            return true;
        }
    }

    char path[256];
    snprintf(path, sizeof(path), "ux0:/data/TrackPlug/Records/%s.bin", title_id);
    size_t sz = 0;
    uint8_t *d = (uint8_t *)sys_read_file_all(path, &sz);

    PlaytimeCacheEntry *slot = &s_pt_cache[s_pt_next];
    s_pt_next = (s_pt_next + 1) % PT_CACHE_MAX;
    snprintf(slot->tid, sizeof(slot->tid), "%s", title_id);

    if (!d || sz < 4) {
        free(d);
        slot->has_data = false;
        slot->text[0] = '\0';
        return false;
    }
    uint32_t secs = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
    free(d);

    uint32_t h = secs / 3600U;
    uint32_t m = (secs % 3600U) / 60U;
    if (h > 0) snprintf(slot->text, sizeof(slot->text), "%uh %um", h, m);
    else if (m > 0) snprintf(slot->text, sizeof(slot->text), "%um", m);
    else snprintf(slot->text, sizeof(slot->text), "%us", secs);
    slot->has_data = true;

    snprintf(out, (size_t)out_max, "%s", slot->text);
    return true;
}

bool autoboot_get_target(char *out, int max_len) {
    if (!out || max_len <= 0) return false;
    out[0] = '\0';
    size_t sz = 0;
    char *d = (char *)sys_read_file_all(AUTOBOOT_CFG, &sz);
    if (!d) return false;
    size_t i = 0;
    while (i < sz && (d[i] == ' ' || d[i] == '\t' || d[i] == '\r' || d[i] == '\n')) i++;
    int j = 0;
    while (i < sz && j < 9 && j < max_len - 1 &&
           d[i] != '\r' && d[i] != '\n' && d[i] != ' ' && d[i] != '\t' && d[i] != '\0') {
        out[j++] = d[i++];
    }
    out[j] = '\0';
    free(d);
    return out[0] != '\0';
}

bool autoboot_is_set_to_self(void) {
    char tid[16];
    if (!autoboot_get_target(tid, sizeof(tid))) return false;
    return strcasecmp(tid, AUTOBOOT_SELF_ID) == 0;
}

bool autoboot_set_self(bool enable) {
    if (enable) {
        sys_create_dir_recursive(AUTOBOOT_DIR);
        return sys_write_file_all(AUTOBOOT_CFG, AUTOBOOT_SELF_ID, strlen(AUTOBOOT_SELF_ID));
    }

    /* Off removes boot.cfg. The old target is not restored, otherwise another launcher
       (e.g. RETROMD01) would come back every time. */
    if (sys_does_file_exist(AUTOBOOT_BAK)) sys_delete_file(AUTOBOOT_BAK);
    if (sys_does_file_exist(AUTOBOOT_CFG)) return sys_delete_file(AUTOBOOT_CFG);
    return true;
}

/* ---------- Vita Auto Launcher (Fanatiikon) ---------- */

bool val_is_set_to_self(void) {
    size_t sz = 0;
    char *d = (char *)sys_read_file_all(VAL_CFG, &sz);
    if (!d) return false;
    bool ok = sz >= 9 && strncasecmp(d, VAL_SELF_ID, 9) == 0;
    free(d);
    return ok;
}

bool val_set_self(bool enable) {
    if (enable) {
        sys_create_dir_recursive(VAL_DIR);
        if (sys_does_file_exist(VAL_DIR "/disabled")) sys_delete_file(VAL_DIR "/disabled");
        return sys_write_file_all(VAL_CFG, VAL_SELF_ID, 9);
    }
    if (val_is_set_to_self() && sys_does_file_exist(VAL_CFG)) sys_delete_file(VAL_CFG);
    return true;
}

/* ---------- Auto-launch conflict handling ---------- */

static const char *s_al_known[] = {
    "autoboot", "autolaunch", "autostart", "auto_start", "auto-boot",
    "returntolauncher", "return-to-launcher", "modernflowreturn", NULL
};

/* Basename of a tai config line (a leading '#' is allowed). Returns false for blank, '*' or plain comments without a path. */
static bool al_line_base(const char *line, bool *commented, char *out, size_t max) {
    while (*line == ' ' || *line == '\t') line++;
    bool c = false;
    if (*line == '#') { c = true; line++; while (*line == ' ' || *line == '\t' || *line == '#') line++; }
    if (!*line || *line == '*' || *line == '\r' || *line == '\n') return false;
    const char *ls = strrchr(line, '/');
    const char *s2 = strrchr(line, '\\');
    const char *s3 = strrchr(line, ':');
    if (s2 && (!ls || s2 > ls)) ls = s2;
    if (s3 && (!ls || s3 > ls)) ls = s3;
    const char *b = ls ? ls + 1 : line;
    size_t i = 0;
    while (b[i] && b[i] != '\r' && b[i] != '\n' && b[i] != ' ' && b[i] != '\t' && i < max - 1) { out[i] = b[i]; i++; }
    out[i] = '\0';
    if (commented) *commented = c;
    return i > 0;
}

/* -1 = not an auto-launch plugin, 0/1/2 = known one, 3 = unknown auto-launch plugin */
static int al_classify(const char *base) {
    if (strcasecmp(base, "return-to-launcher.suprx") == 0) return AL_RTL;
    if (strcasecmp(base, "modernflowreturn.suprx") == 0) return AL_MFRETURN;
    if (strcasecmp(base, "autoboot.suprx") == 0) return AL_AUTOBOOT;
    if (strcasecmp(base, "vitaautolauncher.suprx") == 0) return AL_VAL;
    char low[128];
    size_t i = 0;
    for (; base[i] && i < sizeof(low) - 1; i++) low[i] = (char)((base[i] >= 'A' && base[i] <= 'Z') ? base[i] + 32 : base[i]);
    low[i] = '\0';
    for (int k = 0; s_al_known[k]; k++) if (strstr(low, s_al_known[k])) return 3;
    return -1;
}

static bool al_paused_has(const char *list, const char *base) {
    size_t n = strlen(base);
    const char *p = list;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len && p[len - 1] == '\r') len--;
        if (len == n && strncasecmp(p, base, n) == 0) return true;
        if (!e) break;
        p = e + 1;
    }
    return false;
}

static void al_paused_add(const char *base) {
    size_t sz = 0;
    char *d = (char *)sys_read_file_all(AL_PAUSED_FILE, &sz);
    if (d && al_paused_has(d, base)) { free(d); return; }
    size_t cap = (d ? sz : 0) + strlen(base) + 4;
    char *o = (char *)malloc(cap);
    if (!o) { free(d); return; }
    size_t ol = 0;
    if (d) { memcpy(o, d, sz); ol = sz; if (ol && o[ol - 1] != '\n') o[ol++] = '\n'; }
    ol += (size_t)snprintf(o + ol, cap - ol, "%s\n", base);
    sys_create_dir_recursive(MF_DATA_DIR);
    sys_write_file_all(AL_PAUSED_FILE, o, ol);
    free(o);
    free(d);
}

bool plugin_autolaunch_is_paused(MfAutoLaunch which) {
    size_t sz = 0;
    char *d = (char *)sys_read_file_all(AL_PAUSED_FILE, &sz);
    if (!d) return false;
    const char *name = NULL;
    if (which == AL_RTL) name = "return-to-launcher.suprx";
    else if (which == AL_AUTOBOOT) name = "AutoBoot.suprx";
    else if (which == AL_VAL) name = "VitaAutoLauncher.suprx";
    else if (which == AL_MFRETURN) name = "ModernflowReturn.suprx";
    bool r = name ? al_paused_has(d, name) : false;
    free(d);
    return r;
}

/* 0 = RETURN group (reopen launcher after a game closes), 1 = BOOT group (open at boot) */
static int al_group(int k, const char *base) {
    if (k == AL_RTL || k == AL_VAL || k == AL_MFRETURN) return 0;
    if (k == AL_AUTOBOOT) return 1;
    char low[128];
    size_t i = 0;
    for (; base[i] && i < sizeof(low) - 1; i++) low[i] = (char)((base[i] >= 'A' && base[i] <= 'Z') ? base[i] + 32 : base[i]);
    low[i] = '\0';
    return strstr(low, "return") ? 0 : 1;
}

/* Does turning on `keep` turn off plugin k?
   Modernflow Return: Return to Launcher, Vita Auto Launcher (AutoBoot may stay on).
   Return to Launcher / Vita Auto Launcher: every other launcher plugin and AutoBoot.
   AutoBoot: Return to Launcher and Vita Auto Launcher.
   RTL "Open at startup": AutoBoot only. */
static bool al_conflict(int keep, int k, const char *base) {
    int g = (k == 3) ? al_group(k, base) : -1;
    bool is_ret = (k == AL_RTL || k == AL_VAL || k == AL_MFRETURN || (k == 3 && g == 0));
    bool is_ab  = (k == AL_AUTOBOOT || (k == 3 && g == 1));
    switch (keep) {
        case AL_MFRETURN: return (k == AL_RTL || k == AL_VAL || (k == 3 && g == 0));
        case AL_RTL:
        case AL_VAL:      return is_ret || is_ab;
        case AL_AUTOBOOT: return (k == AL_RTL || k == AL_VAL || (k == 3 && g == 0));
        case AL_RTL_STARTUP: return is_ab;
    }
    return false;
}

int plugin_autolaunch_select(MfAutoLaunch keep, char *names, int names_max) {
    if (names && names_max > 0) names[0] = '\0';
    int total = 0;
    int keepk = (keep == AL_RTL_STARTUP) ? (int)AL_RTL : (int)keep;
    plugin_autolaunch_resume((MfAutoLaunch)keepk);
    const char *dirs[2] = { "ux0:tai", "ur0:tai" };
    for (int d = 0; d < 2; d++) {
        char cfgp[128], bakp[160];
        snprintf(cfgp, sizeof(cfgp), "%s/config.txt", dirs[d]);
        snprintf(bakp, sizeof(bakp), "%s.bak_modernflow_al", cfgp);
        size_t sz = 0;
        char *cfg = (char *)sys_read_file_all(cfgp, &sz);
        if (!cfg) continue;
        char *out = (char *)malloc(sz * 2 + 8);
        if (!out) { free(cfg); continue; }
        size_t ol = 0;
        bool changed = false;
        char *p = cfg;
        while (*p) {
            char *eol = strchr(p, '\n');
            if (eol) *eol = '\0';
            char base[128];
            bool commented = false;
            bool pause = false;
            if (al_line_base(p, &commented, base, sizeof(base)) && !commented) {
                int k = al_classify(base);
                if (k >= 0 && k != keepk && al_conflict((int)keep, k, base)) {
                    pause = true;
                    al_paused_add(base);
                    total++;
                    if (names && (int)strlen(names) + (int)strlen(base) + 3 < names_max) {
                        if (names[0]) strcat(names, ", ");
                        strcat(names, base);
                    }
                }
            }
            size_t ll = strlen(p);
            if (pause) out[ol++] = '#';
            memcpy(out + ol, p, ll);
            ol += ll;
            if (eol) out[ol++] = '\n';
            changed = changed || pause;
            if (!eol) break;
            p = eol + 1;
        }
        out[ol] = '\0';
        if (changed) {
            sys_write_file_all(bakp, cfg, sz);
            sys_write_file_all(cfgp, out, ol);
        }
        free(out);
        free(cfg);
    }
    return total;
}

/* Un-comment lines that ModernFlow paused. which = AL_ALL restores all of them. */
int plugin_autolaunch_resume(MfAutoLaunch which) {
    size_t psz = 0;
    char *paused = (char *)sys_read_file_all(AL_PAUSED_FILE, &psz);
    if (!paused) return 0;
    int total = 0;
    const char *dirs[2] = { "ux0:tai", "ur0:tai" };
    char *rest = (char *)calloc(psz + 4, 1);
    size_t rl = 0;
    for (int d = 0; d < 2; d++) {
        char cfgp[128];
        snprintf(cfgp, sizeof(cfgp), "%s/config.txt", dirs[d]);
        size_t sz = 0;
        char *cfg = (char *)sys_read_file_all(cfgp, &sz);
        if (!cfg) continue;
        char *out = (char *)malloc(sz + 8);
        if (!out) { free(cfg); continue; }
        size_t ol = 0;
        bool changed = false;
        char *p = cfg;
        while (*p) {
            char *eol = strchr(p, '\n');
            if (eol) *eol = '\0';
            char base[128];
            bool commented = false;
            const char *w = p;
            if (al_line_base(p, &commented, base, sizeof(base)) && commented && al_paused_has(paused, base)) {
                int k = al_classify(base);
                if (which == AL_ALL || k == (int)which) {
                    while (*w == ' ' || *w == '\t') w++;
                    while (*w == '#' || *w == ' ' || *w == '\t') w++;
                    changed = true;
                    total++;
                }
            }
            size_t ll = strlen(w);
            memcpy(out + ol, w, ll);
            ol += ll;
            if (eol) out[ol++] = '\n';
            if (!eol) break;
            p = eol + 1;
        }
        out[ol] = '\0';
        if (changed) sys_write_file_all(cfgp, out, ol);
        free(out);
        free(cfg);
    }
    /* Keep only names still commented out (not restored) in the record. */
    if (rest) {
        char *p = paused;
        while (*p) {
            char *eol = strchr(p, '\n');
            size_t len = eol ? (size_t)(eol - p) : strlen(p);
            if (len && p[len - 1] == '\r') len--;
            char nm[128];
            if (len > 0 && len < sizeof(nm)) {
                memcpy(nm, p, len);
                nm[len] = '\0';
                int k = al_classify(nm);
                if (!(which == AL_ALL || k == (int)which)) { memcpy(rest + rl, nm, len); rl += len; rest[rl++] = '\n'; }
            }
            if (!eol) break;
            p = eol + 1;
        }
        if (rl) sys_write_file_all(AL_PAUSED_FILE, rest, rl);
        else sys_delete_file(AL_PAUSED_FILE);
        free(rest);
    }
    free(paused);
    /* Restoring everything must never leave Vita Auto Launcher on beside the other two. */
    if (which == AL_ALL) {
        if (plugin_is_enabled(MF_PLUGIN_MFRETURN)) plugin_autolaunch_select(AL_MFRETURN, NULL, 0);
        else if (plugin_is_enabled(MF_PLUGIN_VAL)) plugin_autolaunch_select(AL_VAL, NULL, 0);
        else if (plugin_is_enabled(MF_PLUGIN_RETURN)) plugin_autolaunch_select(AL_RTL, NULL, 0);
    }
    return total;
}

/* Start-up repair: un-pause plugins whose conflict is gone (older builds paused too many),
   and put back a plugin file that config.txt lists but is missing. */
void plugin_repair(void) {

    for (int i = 0; i <= MF_PLUGIN_MFRETURN; i++) {
        char path[160];
        if (!plugin_active_path((MfPluginId)i, path, sizeof(path))) continue;
        if (strncmp(path, "ux0:", 4) != 0 && strncmp(path, "ur0:", 4) != 0) continue;
        /* never put our file under the old plugin's name */
        if (line_has_name(path, "trackplug.skprx")) continue;
        if (!sys_does_file_exist(path)) sys_copy_file(s_plugins[i].bundled, path);
    }
}
