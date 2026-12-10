#include "core/plugins.h"
#include "core/types.h"
#include "platform/vita_sys.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MFR_DIR "ux0:/data/ModernflowReturn"
#define RTL_DIR "ux0:/data/ReturnToLauncher"
#define RTL_CFG RTL_DIR "/config.txt"
#define RTL_SELF_ID "MODFLWC01"
#define AUTOBOOT_DIR "ux0:/data/AutoBoot"
#define AUTOBOOT_CFG AUTOBOOT_DIR "/boot.cfg"
#define AUTOBOOT_BAK AUTOBOOT_DIR "/boot.cfg.bak_modernflow"
#define AUTOBOOT_SELF_ID "MODFLWC01"

typedef struct {
    const char *file;
    const char *section;
    const char *bundled;
    const char *match_names[2];
} PluginMeta;

static const PluginMeta s_plugins[3] = {
    { "return-to-launcher.suprx", "main", "app0:/payloads/return_to_launcher/return-to-launcher.suprx", { "return-to-launcher.suprx", "modernflowreturn.suprx" } },
    { "BetterTrackPlug.skprx",  "KERNEL", "app0:/payloads/plugins/BetterTrackPlug.skprx",            { "bettertrackplug.skprx", "trackplug.skprx" } },
    { "AutoBoot.suprx",         "main",   "app0:/payloads/plugins/AutoBoot.suprx",                   { "autoboot.suprx", NULL } },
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

bool plugin_is_enabled(MfPluginId id) {
    const PluginMeta *pm = &s_plugins[id];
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
            if (line_matches_plugin(p, pm)) { found = true; break; }
            if (!eol) break;
            p = eol + 1;
        }
        free(cfg);
        if (found) return true;
    }
    return false;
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
    if (id < 0 || id > MF_PLUGIN_AUTOBOOT) return false;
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

    if (id == MF_PLUGIN_RETURN) plugin_strip_legacy_return();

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
        if (id == MF_PLUGIN_RETURN) {
            char oldp[128];
            snprintf(oldp, sizeof(oldp), "%s/ModernflowReturn.suprx", dirs[d]);
            if (sys_does_file_exist(oldp)) sys_delete_file(oldp);
        }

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

}

void plugin_clear_stale_launch_req(void) {

    if (sys_does_file_exist(MFR_DIR "/launch.req")) {
        sys_delete_file(MFR_DIR "/launch.req");
    }

    if (plugin_is_managed(MF_PLUGIN_RETURN)) {
        const PluginMeta *pm = &s_plugins[MF_PLUGIN_RETURN];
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
        size_t old_sz = 0;
        char *old_cfg = (char *)sys_read_file_all(AUTOBOOT_CFG, &old_sz);
        if (old_cfg) {
            if (!autoboot_is_set_to_self()) {
                sys_write_file_all(AUTOBOOT_BAK, old_cfg, old_sz);
            }
            free(old_cfg);
        }
        return sys_write_file_all(AUTOBOOT_CFG, AUTOBOOT_SELF_ID, strlen(AUTOBOOT_SELF_ID));
    }

    size_t bak_sz = 0;
    char *bak = (char *)sys_read_file_all(AUTOBOOT_BAK, &bak_sz);
    if (bak) {
        bool ok = sys_write_file_all(AUTOBOOT_CFG, bak, bak_sz);
        free(bak);
        if (ok) sys_delete_file(AUTOBOOT_BAK);
        return ok;
    }
    if (sys_does_file_exist(AUTOBOOT_CFG)) {
        return sys_delete_file(AUTOBOOT_CFG);
    }
    return true;
}
