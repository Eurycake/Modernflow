#include "scanner/gamedesc.h"
#include "platform/vita_net.h"
#include "platform/vita_sys.h"
#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define DESC_CACHE_DIR   MF_DATA_DIR "/descriptions"
#define DESC_RAM_SLOTS   1024
#define DESC_MAX_LEN     896
#define DESC_SENTINEL    "__NONE__"
typedef struct {
    char key[160];
    GameDescState state;
    char text[DESC_MAX_LEN];
    uint32_t stamp;
} DescCacheSlot;
static DescCacheSlot s_ram[DESC_RAM_SLOTS];
static uint32_t s_stamp = 1;
static pthread_mutex_t s_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  s_cv  = PTHREAD_COND_INITIALIZER;
static pthread_t       s_thr;
static bool            s_inited = false;
static bool            s_quit   = false;
static bool s_has_job = false;
static char s_job_key[160] = "";
static char s_job_name[128] = "";
static char s_job_title[256] = "";
static char s_job_path[512] = "";
static int  s_job_apptype = 0;
static void trim_ws(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (unsigned char)s[len - 1] <= ' ') s[--len] = '\0';
    size_t st = 0;
    while (s[st] && (unsigned char)s[st] <= ' ') st++;
    if (st > 0) memmove(s, s + st, len - st + 1);
}
static bool contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        if (strncasecmp(p, needle, nlen) == 0) return true;
    }
    return false;
}
static const char *find_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return NULL;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        if (strncasecmp(p, needle, nlen) == 0) return p;
    }
    return NULL;
}
static void make_safe_key(const GameEntry *g, char *out, size_t max_len) {
    const char *src = (g && g->name[0]) ? g->name : ((g && g->apptitle[0]) ? g->apptitle : "game");
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_') out[j++] = (char)c;
        else if (c == ' ' || c == '.') out[j++] = '_';
    }
    if (j == 0 && max_len > 2) out[j++] = 'g';
    out[j] = '\0';
}
static void clean_search_query(const char *src, char *dst, size_t max_len) {
    if (!dst || max_len == 0) return;
    dst[0] = '\0';
    if (!src) return;
    size_t j = 0;
    int paren = 0, brack = 0;
    for (size_t i = 0; src[i] && j + 1 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == 0xE2 && (unsigned char)src[i + 1] == 0x84 && (unsigned char)src[i + 2] == 0xA2) {
            i += 2;
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
            continue;
        }
        if (c == 0xC2 && ((unsigned char)src[i + 1] == 0xAE || (unsigned char)src[i + 1] == 0xA9)) {
            i += 1;
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
            continue;
        }
        if (c == '(') { paren++; continue; }
        if (c == ')') { if (paren > 0) paren--; continue; }
        if (c == '[') { brack++; continue; }
        if (c == ']') { if (brack > 0) brack--; continue; }
        if (paren > 0 || brack > 0) continue;
        if (c == '\'' || (c == 0xE2 && (unsigned char)src[i + 1] == 0x80 &&
                          ((unsigned char)src[i + 2] == 0x99 || (unsigned char)src[i + 2] == 0x98))) {
            if (c == 0xE2) i += 2;
            continue;
        }
        if (c == ':' || c == '/' || c == '\\' || c == '.' || c == '-' || c == '_' ||
            c == ',' || c == '!' || c == '?' || c == '&' || c == '\r' || c == '\n' || c == '\t') {
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
            continue;
        }
        if (c == ' ' && (j == 0 || dst[j - 1] == ' ')) continue;
        if (c >= 0x20 && c < 0x7F) dst[j++] = (char)c;
        else if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
    }
    dst[j] = '\0';
    trim_ws(dst);
}
static void normalize_lower(const char *src, char *dst, size_t max_len) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == 0xE2 && (unsigned char)src[i + 1] == 0x84 && (unsigned char)src[i + 2] == 0xA2) { i += 2; continue; }
        if (c == 0xC2 && ((unsigned char)src[i + 1] == 0xAE || (unsigned char)src[i + 1] == 0xA9)) { i += 1; continue; }
        if (c == '\'' || (c == 0xE2 && (unsigned char)src[i + 1] == 0x80 &&
                          ((unsigned char)src[i + 2] == 0x99 || (unsigned char)src[i + 2] == 0x98))) {
            if (c == 0xE2) i += 2;
            continue;
        }
        if (isalnum(c)) dst[j++] = (char)tolower(c);
        else if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
    }
    dst[j] = '\0';
    trim_ws(dst);
}
static int count_words(const char *s) {
    int n = 0;
    bool in_w = false;
    for (const char *p = s; p && *p; p++) {
        if (*p == ' ') in_w = false;
        else if (!in_w) { in_w = true; n++; }
    }
    return n;
}
static const char *parse_json_string(const char *p, char *dst, size_t max_len) {
    size_t j = 0;
    while (*p) {
        if (*p == '"') { p++; break; }
        if (*p == '\\' && p[1]) {
            p++;
            char esc = *p++;
            if (esc == 'n' || esc == 'r' || esc == 't') {
                if (j > 0 && dst[j - 1] != ' ' && j + 1 < max_len) dst[j++] = ' ';
            } else if (esc == 'u' && isxdigit((unsigned char)p[0]) && isxdigit((unsigned char)p[1]) &&
                       isxdigit((unsigned char)p[2]) && isxdigit((unsigned char)p[3])) {
                char hex[5] = { p[0], p[1], p[2], p[3], '\0' };
                unsigned int cp = (unsigned int)strtoul(hex, NULL, 16);
                p += 4;
                if (cp == 0x2013 || cp == 0x2014) { if (j + 1 < max_len) dst[j++] = '-'; }
                else if (cp == 0x2018 || cp == 0x2019) { if (j + 1 < max_len) dst[j++] = '\''; }
                else if (cp == 0x201C || cp == 0x201D) { if (j + 1 < max_len) dst[j++] = '"'; }
                else if (cp == 0x2026) { if (j + 3 < max_len) { dst[j++] = '.'; dst[j++] = '.'; dst[j++] = '.'; } }
                else if (cp == 0x00A0) { if (j > 0 && dst[j - 1] != ' ' && j + 1 < max_len) dst[j++] = ' '; }
                else if (cp == 0x2122 || cp == 0x00AE) {  }
                else if (cp == 0x00A9) { if (j + 3 < max_len) { dst[j++] = '('; dst[j++] = 'C'; dst[j++] = ')'; } }
                else if (cp >= 0x20 && cp < 0x7F) { if (j + 1 < max_len) dst[j++] = (char)cp; }
                else if (cp >= 0x80 && cp < 0x800) {
                    if (j + 2 < max_len) {
                        dst[j++] = (char)(0xC0 | (cp >> 6));
                        dst[j++] = (char)(0x80 | (cp & 0x3F));
                    }
                } else if (cp >= 0x800 && cp <= 0xFFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) {
                    if (j + 3 < max_len) {
                        dst[j++] = (char)(0xE0 | (cp >> 12));
                        dst[j++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                        dst[j++] = (char)(0x80 | (cp & 0x3F));
                    }
                }
            } else {
                if (j + 1 < max_len) dst[j++] = esc;
            }
        } else {
            unsigned char c = (unsigned char)*p++;
            if (c == ' ' && (j == 0 || dst[j - 1] == ' ')) continue;
            if (j + 1 < max_len) dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
    trim_ws(dst);
    return p;
}
static void strip_html_and_clean(const char *src, char *dst, size_t max_len, bool strip_citations) {
    size_t j = 0;
    bool in_tag = false;
    bool in_cite = false;
    for (size_t i = 0; src && src[i] && j + 1 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '<') {
            in_tag = true;
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
            continue;
        }
        if (c == '>') { in_tag = false; continue; }
        if (in_tag) continue;
        if (strip_citations) {
            if (c == '[') { in_cite = true; continue; }
            if (c == ']' && in_cite) { in_cite = false; continue; }
            if (in_cite) continue;
        }
        if (c == 0xE2 && (unsigned char)src[i + 1] == 0x80) {
            unsigned char b2 = (unsigned char)src[i + 2];
            if (b2 == 0x98 || b2 == 0x99) { dst[j++] = '\''; i += 2; continue; }
            if (b2 == 0x9C || b2 == 0x9D) { dst[j++] = '"';  i += 2; continue; }
            if (b2 == 0x93 || b2 == 0x94) { dst[j++] = '-';  i += 2; continue; }
            if (b2 == 0xA6 && j + 3 < max_len) { dst[j++] = '.'; dst[j++] = '.'; dst[j++] = '.'; i += 2; continue; }
            if (b2 == 0xA2) { dst[j++] = '-'; i += 2; continue; }
        }
        if (c == 0xE2 && (unsigned char)src[i + 1] == 0x84 && (unsigned char)src[i + 2] == 0xA2) { i += 2; continue; }
        if (c == 0xC2 && (unsigned char)src[i + 1] == 0xAE) { i += 1; continue; }
        if (c == 0xC2 && (unsigned char)src[i + 1] == 0xA0) {
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
            i += 1;
            continue;
        }
        if (c == '&') {
            if (strncasecmp(src + i, "&amp;", 5) == 0) { dst[j++] = '&'; i += 4; continue; }
            if (strncasecmp(src + i, "&quot;", 6) == 0) { dst[j++] = '"'; i += 5; continue; }
            if (strncasecmp(src + i, "&apos;", 6) == 0 || strncasecmp(src + i, "&#39;", 5) == 0 ||
                strncasecmp(src + i, "&#039;", 6) == 0) {
                dst[j++] = '\'';
                i += (src[i + 2] == '0') ? 5 : ((src[i + 1] == '#') ? 4 : 5);
                continue;
            }
            if (strncasecmp(src + i, "&nbsp;", 6) == 0 || strncasecmp(src + i, "&#160;", 6) == 0) {
                if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
                i += 5;
                continue;
            }
            if (strncasecmp(src + i, "&lt;", 4) == 0) { dst[j++] = '<'; i += 3; continue; }
            if (strncasecmp(src + i, "&gt;", 4) == 0) { dst[j++] = '>'; i += 3; continue; }
            if (strncasecmp(src + i, "&trade;", 7) == 0) { i += 6; continue; }
            if (strncasecmp(src + i, "&reg;", 5) == 0) { i += 4; continue; }
            if (strncasecmp(src + i, "&copy;", 6) == 0) {
                if (j + 3 < max_len) { dst[j++] = '('; dst[j++] = 'C'; dst[j++] = ')'; }
                i += 5;
                continue;
            }
        }
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        if (c == ' ' && (j == 0 || dst[j - 1] == ' ')) continue;
        dst[j++] = (char)c;
    }
    dst[j] = '\0';
    trim_ws(dst);
}
static void clean_psn_blurb(char *s) {
    if (!s || !s[0]) return;
    for (int pass = 0; pass < 5; pass++) {
        trim_ws(s);
        if (strncasecmp(s, "To play this game on PS5", 24) == 0) {
            const char *end = find_ci(s, "more details.");
            if (end) { memmove(s, end + 13, strlen(end + 13) + 1); continue; }
        }
        if (strncasecmp(s, "Compatible with PlayStation", 27) == 0 ||
            strncasecmp(s, "Not compatible with PlayStation", 31) == 0 ||
            strncasecmp(s, "Gameplay requires PlayStation", 29) == 0 ||
            strncasecmp(s, "Minimum space required", 22) == 0 ||
            strncasecmp(s, "This product supports the following languages", 45) == 0) {
            const char *dot = strchr(s, '.');
            if (dot && (size_t)(dot - s) < 220) { memmove(s, dot + 1, strlen(dot + 1) + 1); continue; }
        }
        if (strncasecmp(s, "Note:", 5) == 0) {
            const char *end = find_ci(s, "memory card.");
            if (end && (size_t)(end - s) < 320) { memmove(s, end + 12, strlen(end + 12) + 1); continue; }
            const char *dot = strchr(s + 5, '.');
            if (dot && (size_t)(dot - s) < 260) { memmove(s, dot + 1, strlen(dot + 1) + 1); continue; }
        }
        if (strncasecmp(s, "Purchase this PS one", 20) == 0 ||
            strncasecmp(s, "Purchase this PSOne", 19) == 0 ||
            strncasecmp(s, "Download this PS one", 20) == 0 ||
            strncasecmp(s, "Purchasing this content entitles you", 36) == 0) {
            const char *bang = strchr(s, '!');
            const char *dot  = strchr(s, '.');
            const char *cut  = (bang && (!dot || bang < dot)) ? bang : dot;
            if (cut && (size_t)(cut - s) < 220) { memmove(s, cut + 1, strlen(cut + 1) + 1); continue; }
        }
        break;
    }
    static const char *cut_markers[] = {
        "Transferring to a PSP",
        "Transferring to a PS Vita",
        "Software subject to license",
        "Purchase or use of this item",
        "One-time fee for downloads",
        "One-time license fee",
        "Network Players",
        "1-4 player(s)",
        "1-2 player(s)",
        "1 player(s)",
        "DUALSHOCK",
        "Hardware Requirements",
        "Minimum save size",
        "Touchscreen",
        "Dual Analog Sticks",
        "In-game purchases optional",
        "(C) ",
        "\xC2\xA9"
    };
    for (size_t i = 0; i < sizeof(cut_markers) / sizeof(cut_markers[0]); i++) {
        const char *m = find_ci(s, cut_markers[i]);
        if (m && (size_t)(m - s) >= 50) {
            s[m - s] = '\0';
        }
    }
    trim_ws(s);
}
static void trim_to_display_len(char *s, size_t max_chars) {
    if (!s) return;
    size_t len = strlen(s);
    if (len <= max_chars) return;
    size_t cut = max_chars;
    while (cut > 140 && s[cut] != '.' && s[cut] != '!' && s[cut] != '?' && s[cut] != ' ') cut--;
    if (s[cut] == '.' || s[cut] == '!' || s[cut] == '?') {
        s[cut + 1] = '\0';
    } else {
        s[cut] = '\0';
        strncat(s, "...", max_chars + 4 - strlen(s));
    }
    trim_ws(s);
}
static bool fetch_psn_container(const char *region, const char *content_id, char *out_desc, size_t max_len) {
    if (!region || !content_id || !content_id[0]) return false;
    char url[512];
    snprintf(url, sizeof(url),
             "https://store.playstation.com/store/api/chihiro/00_09_000/container/%s/en/19/%s",
             region, content_id);
    size_t len = 0;
    char *json = net_http_get_string(url, NULL, &len);
    if (!json || len == 0) { free(json); return false; }
    const char *ld = strstr(json, "\"long_desc\"");
    if (!ld) { free(json); return false; }
    ld = strchr(ld + 11, '"');
    if (!ld) { free(json); return false; }
    char raw[3072] = "";
    parse_json_string(ld + 1, raw, sizeof(raw));
    free(json);
    char cleaned[3072] = "";
    strip_html_and_clean(raw, cleaned, sizeof(cleaned), false);
    clean_psn_blurb(cleaned);
    if (strlen(cleaned) < 28) return false;
    trim_to_display_len(cleaned, (max_len - 1 < 640) ? (max_len - 1) : 640);
    snprintf(out_desc, max_len, "%s", cleaned);
    return true;
}
static int score_psn_item(const char *wanted_norm, const char *title_id, int apptype,
                          const char *item_id, const char *item_name, const char *platforms, int idx) {
    if (!item_id || !item_id[0] || !item_name || !item_name[0]) return -1000;
    static const char *bad_tags[] = {
        "theme", "avatar", "soundtrack", "costume", "add-on", "addon",
        "pack", "dlc", "bundle", "trial", "demo", "mash-up", "mashup",
        "skin", "season pass", "currency", "coins", "upgrade", "pre-order"
    };
    for (size_t i = 0; i < sizeof(bad_tags) / sizeof(bad_tags[0]); i++) {
        if (contains_ci(item_name, bad_tags[i]) && !contains_ci(wanted_norm, bad_tags[i])) {
            return -500;
        }
    }
    int score = 60 - idx * 4;
    if (title_id && strlen(title_id) >= 9 && contains_ci(item_id, title_id)) {
        score += 500;
    }
    char inorm[256];
    normalize_lower(item_name, inorm, sizeof(inorm));
    static const char *ps_sufs[] = { " psone classic", " ps vita", " psp", " remastered", " hd" };
    for (size_t i = 0; i < sizeof(ps_sufs) / sizeof(ps_sufs[0]); i++) {
        char *m = strstr(inorm, ps_sufs[i]);
        if (m && !strstr(wanted_norm, ps_sufs[i] + 1)) *m = '\0';
    }
    trim_ws(inorm);
    int w_words = count_words(wanted_norm);
    int i_words = count_words(inorm);
    if (strcmp(inorm, wanted_norm) == 0) {
        score += 240;
    } else {
        size_t wl = strlen(wanted_norm);
        if (w_words <= 1) {
            return -300;
        }
        if (strncmp(inorm, wanted_norm, wl) == 0 && (inorm[wl] == '\0' || inorm[wl] == ' ')) {
            const char *tail = inorm + wl;
            while (*tail == ' ') tail++;
            if (isdigit((unsigned char)tail[0]) || strncmp(tail, "ii", 2) == 0 ||
                strncmp(tail, "iii", 3) == 0 || (i_words - w_words) > 2) {
                return -250;
            }
            score += 110;
        } else if (strstr(inorm, wanted_norm) != NULL && (i_words - w_words) <= 2) {
            score += 95;
        } else {
            return -300;
        }
    }
    if (platforms && platforms[0]) {
        if (apptype == 1 && contains_ci(platforms, "Vita")) score += 70;
        else if (apptype == 2 && (contains_ci(platforms, "PSP") || contains_ci(platforms, "Vita"))) score += 70;
        else if (apptype == 3 && (contains_ci(item_name, "PSOne") || contains_ci(platforms, "Vita"))) score += 70;
    }
    return score;
}
static bool fetch_psn_search_region(const char *region, const char *query_clean, const char *wanted_norm,
                                    const char *title_id, int apptype, char *out_desc, size_t max_len) {
    char enc[512];
    net_url_encode_segment(query_clean, enc, sizeof(enc));
    char url[1024];
    snprintf(url, sizeof(url),
             "https://store.playstation.com/store/api/chihiro/00_09_000/tumbler/%s/en/19/%s?suggested_size=10&mode=game",
             region, enc);
    size_t len = 0;
    char *json = net_http_get_string(url, NULL, &len);
    if (!json || len == 0) { free(json); return false; }
    const char *links = strstr(json, "\"links\"");
    if (!links) { free(json); return false; }
    const char *p = strchr(links, '[');
    if (!p) { free(json); return false; }
    p++;
    int best_score = 80;
    char best_id[128] = "";
    int idx = 0;
    while (*p) {
        while (*p && *p != '{' && *p != ']') p++;
        if (*p != '{') break;
        p++;
        char cid[128] = "";
        char cname[256] = "";
        char plats[128] = "";
        int depth = 1;
        bool in_plats = false;
        while (*p && depth > 0) {
            if (*p == '{') { depth++; p++; }
            else if (*p == '}') { depth--; p++; }
            else if (*p == ']' && in_plats) { in_plats = false; p++; }
            else if (*p == '"') {
                if (in_plats && depth == 1) {
                    char pv[48];
                    p = parse_json_string(p + 1, pv, sizeof(pv));
                    if (pv[0]) {
                        if (plats[0]) strncat(plats, ",", sizeof(plats) - strlen(plats) - 1);
                        strncat(plats, pv, sizeof(plats) - strlen(plats) - 1);
                    }
                    continue;
                }
                char key[64];
                p = parse_json_string(p + 1, key, sizeof(key));
                while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\r' || *p == '\n') p++;
                if (depth == 1 && strcmp(key, "id") == 0 && *p == '"') {
                    p = parse_json_string(p + 1, cid, sizeof(cid));
                } else if (depth == 1 && strcmp(key, "name") == 0 && *p == '"') {
                    p = parse_json_string(p + 1, cname, sizeof(cname));
                } else if (depth == 1 && strcmp(key, "playable_platform") == 0 && *p == '[') {
                    in_plats = true;
                    p++;
                } else if (*p == '"') {
                    char skip[8];
                    p = parse_json_string(p + 1, skip, sizeof(skip));
                }
            } else {
                p++;
            }
        }
        int sc = score_psn_item(wanted_norm, title_id, apptype, cid, cname, plats, idx);
        if (sc > best_score) {
            best_score = sc;
            snprintf(best_id, sizeof(best_id), "%s", cid);
        }
        idx++;
    }
    free(json);
    if (!best_id[0]) return false;
    return fetch_psn_container(region, best_id, out_desc, max_len);
}
static bool fetch_steam_store_desc(const char *query_clean, const char *wanted_norm,
                                   char *out_desc, size_t max_len) {
    char enc[512];
    net_url_encode_segment(query_clean, enc, sizeof(enc));
    char url[1024];
    snprintf(url, sizeof(url),
             "https://store.steampowered.com/api/storesearch/?term=%s&l=english&cc=US",
             enc);
    size_t len = 0;
    char *json = net_http_get_string(url, NULL, &len);
    if (!json || len == 0) { free(json); return false; }
    const char *items = strstr(json, "\"items\"");
    if (!items) { free(json); return false; }
    const char *p = strchr(items, '[');
    if (!p) { free(json); return false; }
    p++;
    int best_id = 0;
    int best_score = 90;
    int idx = 0;
    int w_words = count_words(wanted_norm);
    while (*p && idx < 6) {
        while (*p && *p != '{' && *p != ']') p++;
        if (*p != '{') break;
        p++;
        int appid = 0;
        char cname[256] = "";
        int depth = 1;
        while (*p && depth > 0) {
            if (*p == '{') { depth++; p++; }
            else if (*p == '}') { depth--; p++; }
            else if (*p == '"') {
                char key[64];
                p = parse_json_string(p + 1, key, sizeof(key));
                while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\r' || *p == '\n') p++;
                if (depth == 1 && strcmp(key, "id") == 0 && isdigit((unsigned char)*p)) {
                    appid = atoi(p);
                } else if (depth == 1 && strcmp(key, "name") == 0 && *p == '"') {
                    p = parse_json_string(p + 1, cname, sizeof(cname));
                } else if (*p == '"') {
                    char skip[8];
                    p = parse_json_string(p + 1, skip, sizeof(skip));
                }
            } else {
                p++;
            }
        }
        if (appid > 0 && cname[0] &&
            !contains_ci(cname, "soundtrack") && !contains_ci(cname, "demo") &&
            !contains_ci(cname, "dlc") && !contains_ci(cname, "pack")) {
            char inorm[256];
            normalize_lower(cname, inorm, sizeof(inorm));
            int i_words = count_words(inorm);
            int sc = 0;
            if (strcmp(inorm, wanted_norm) == 0) {
                sc = 220;
            } else if (w_words > 1 && strncmp(inorm, wanted_norm, strlen(wanted_norm)) == 0 &&
                       (inorm[strlen(wanted_norm)] == '\0' || inorm[strlen(wanted_norm)] == ' ')) {
                const char *tail = inorm + strlen(wanted_norm);
                while (*tail == ' ') tail++;
                if (!isdigit((unsigned char)tail[0]) && (i_words - w_words) <= 2) {
                    sc = 130 - idx * 8;
                }
            } else if (w_words > 1 && strstr(inorm, wanted_norm) != NULL && (i_words - w_words) <= 1) {
                sc = 110 - idx * 8;
            }
            if (sc > best_score) {
                best_score = sc;
                best_id = appid;
            }
        }
        idx++;
    }
    free(json);
    if (best_id <= 0) return false;
    snprintf(url, sizeof(url),
             "https://store.steampowered.com/api/appdetails?appids=%d&l=english&filters=basic",
             best_id);
    len = 0;
    json = net_http_get_string(url, NULL, &len);
    if (!json || len == 0) { free(json); return false; }
    const char *sd = strstr(json, "\"short_description\"");
    if (!sd) { free(json); return false; }
    sd = strchr(sd + 19, '"');
    if (!sd) { free(json); return false; }
    char raw[2048] = "";
    parse_json_string(sd + 1, raw, sizeof(raw));
    free(json);
    char cleaned[2048] = "";
    strip_html_and_clean(raw, cleaned, sizeof(cleaned), false);
    if (strlen(cleaned) < 24) return false;
    trim_to_display_len(cleaned, (max_len - 1 < 640) ? (max_len - 1) : 640);
    snprintf(out_desc, max_len, "%s", cleaned);
    return true;
}
static bool fetch_section_premise(const char *query_clean, const char *wanted_norm,
                                  char *out_desc, size_t max_len) {
    char q[320];
    snprintf(q, sizeof(q), "%s video game", query_clean);
    char enc[512];
    net_url_encode_segment(q, enc, sizeof(enc));
    char url[1024];
    snprintf(url, sizeof(url),
             "https://en.wikipedia.org/w/api.php?action=query&format=json&formatversion=2"
             "&list=search&srsearch=%s&srlimit=4",
             enc);
    size_t len = 0;
    char *json = net_http_get_string(url, NULL, &len);
    if (!json || len == 0) { free(json); return false; }
    char page_title[256] = "";
    int best_sc = 0;
    const char *p = strstr(json, "\"search\"");
    if (p) p = strchr(p, '[');
    while (p && *p) {
        const char *tk = strstr(p, "\"title\"");
        if (!tk) break;
        const char *qs = strchr(tk + 7, '"');
        if (!qs) break;
        char cand[256] = "";
        p = parse_json_string(qs + 1, cand, sizeof(cand));
        if (!cand[0] || contains_ci(cand, "list of ") || contains_ci(cand, "soundtrack") ||
            contains_ci(cand, "film") || contains_ci(cand, "character")) continue;
        char cn[256];
        normalize_lower(cand, cn, sizeof(cn));
        char *vg = strstr(cn, " video game");
        if (vg) {
            if (vg - cn >= 5 && isdigit((unsigned char)vg[-1]) && isdigit((unsigned char)vg[-4])) vg -= 5;
            *vg = '\0';
            trim_ws(cn);
        }
        int sc = 0;
        if (strcmp(cn, wanted_norm) == 0) sc = 200;
        else if (count_words(wanted_norm) > 1 && (strstr(cn, wanted_norm) != NULL || strstr(wanted_norm, cn) != NULL)) sc = 110;
        if (contains_ci(cand, "video game")) sc += 40;
        if (sc > best_sc) {
            best_sc = sc;
            snprintf(page_title, sizeof(page_title), "%s", cand);
        }
    }
    free(json);
    if (!page_title[0]) return false;
    net_url_encode_segment(page_title, enc, sizeof(enc));
    snprintf(url, sizeof(url),
             "https://en.wikipedia.org/w/api.php?action=parse&format=json&formatversion=2&page=%s&prop=sections",
             enc);
    len = 0;
    json = net_http_get_string(url, NULL, &len);
    if (!json || len == 0) { free(json); return false; }
    static const char *wanted_secs[] = { "Premise", "Synopsis", "Story", "Setting", "Plot", "Gameplay" };
    int best_prio = 99;
    char sec_idx[16] = "";
    const char *sp = strstr(json, "\"sections\"");
    if (sp) sp = strchr(sp, '[');
    while (sp && *sp) {
        while (*sp && *sp != '{' && *sp != ']') sp++;
        if (*sp != '{') break;
        sp++;
        char line_txt[128] = "";
        char idx_txt[16] = "";
        int depth = 1;
        while (*sp && depth > 0) {
            if (*sp == '{') { depth++; sp++; }
            else if (*sp == '}') { depth--; sp++; }
            else if (*sp == '"') {
                char key[64];
                sp = parse_json_string(sp + 1, key, sizeof(key));
                while (*sp == ' ' || *sp == ':' || *sp == '\t' || *sp == '\r' || *sp == '\n') sp++;
                if (depth == 1 && strcmp(key, "line") == 0 && *sp == '"') {
                    sp = parse_json_string(sp + 1, line_txt, sizeof(line_txt));
                } else if (depth == 1 && strcmp(key, "index") == 0 && *sp == '"') {
                    sp = parse_json_string(sp + 1, idx_txt, sizeof(idx_txt));
                } else if (*sp == '"') {
                    char skip[8];
                    sp = parse_json_string(sp + 1, skip, sizeof(skip));
                }
            } else {
                sp++;
            }
        }
        if (line_txt[0] && idx_txt[0]) {
            for (int pr = 0; pr < 6; pr++) {
                if (strcasecmp(line_txt, wanted_secs[pr]) == 0 ||
                    (pr < 5 && contains_ci(line_txt, wanted_secs[pr]))) {
                    if (pr < best_prio) {
                        best_prio = pr;
                        snprintf(sec_idx, sizeof(sec_idx), "%s", idx_txt);
                    }
                    break;
                }
            }
        }
    }
    free(json);
    if (!sec_idx[0]) return false;
    snprintf(url, sizeof(url),
             "https://en.wikipedia.org/w/api.php?action=parse&format=json&formatversion=2"
             "&page=%s&section=%s&prop=text&disableeditsection=1&disabletoc=1",
             enc, sec_idx);
    len = 0;
    json = net_http_get_string(url, NULL, &len);
    if (!json || len == 0) { free(json); return false; }
    const char *tk = strstr(json, "\"text\"");
    if (!tk) { free(json); return false; }
    tk = strchr(tk + 6, '"');
    if (!tk) { free(json); return false; }
    char *html = (char *)malloc(16384);
    if (!html) { free(json); return false; }
    parse_json_string(tk + 1, html, 16384);
    free(json);
    char out_acc[2048] = "";
    const char *hp = html;
    while (*hp && strlen(out_acc) < 620) {
        const char *ps = find_ci(hp, "<p");
        if (!ps) break;
        const char *pe_tag = strchr(ps, '>');
        if (!pe_tag) break;
        const char *p_end = find_ci(pe_tag + 1, "</p>");
        if (!p_end) break;
        size_t plen = (size_t)(p_end - (pe_tag + 1));
        if (plen > 20) {
            char para_raw[1536];
            if (plen >= sizeof(para_raw)) plen = sizeof(para_raw) - 1;
            memcpy(para_raw, pe_tag + 1, plen);
            para_raw[plen] = '\0';
            char para[1536];
            strip_html_and_clean(para_raw, para, sizeof(para), true);
            if (strlen(para) >= 35) {
                if (out_acc[0]) strncat(out_acc, " ", sizeof(out_acc) - strlen(out_acc) - 1);
                strncat(out_acc, para, sizeof(out_acc) - strlen(out_acc) - 1);
            }
        }
        hp = p_end + 4;
    }
    free(html);
    trim_ws(out_acc);
    if (strlen(out_acc) < 35) return false;
    trim_to_display_len(out_acc, (max_len - 1 < 640) ? (max_len - 1) : 640);
    snprintf(out_desc, max_len, "%s", out_acc);
    return true;
}
static void store_ram_slot(const char *key, GameDescState st, const char *text) {
    int slot = -1;
    uint32_t oldest = 0xFFFFFFFFU;
    int oldest_idx = 0;
    for (int i = 0; i < DESC_RAM_SLOTS; i++) {
        if (s_ram[i].key[0] && strcmp(s_ram[i].key, key) == 0) {
            slot = i;
            break;
        }
        if (!s_ram[i].key[0] && slot < 0) slot = i;
        if (s_ram[i].stamp < oldest) {
            oldest = s_ram[i].stamp;
            oldest_idx = i;
        }
    }
    if (slot < 0) slot = oldest_idx;
    snprintf(s_ram[slot].key, sizeof(s_ram[slot].key), "%s", key);
    s_ram[slot].state = st;
    snprintf(s_ram[slot].text, sizeof(s_ram[slot].text), "%s", text ? text : "");
    s_ram[slot].stamp = ++s_stamp;
}
static void *desc_worker_fn(void *arg) {
    (void)arg;
    for (;;) {
        char key[160] = "";
        char name[128] = "";
        char title[256] = "";
        char gpath[512] = "";
        int apptype = 0;
        pthread_mutex_lock(&s_mtx);
        while (!s_quit && !s_has_job) {
            pthread_cond_wait(&s_cv, &s_mtx);
        }
        if (s_quit) {
            pthread_mutex_unlock(&s_mtx);
            break;
        }
        snprintf(key, sizeof(key), "%s", s_job_key);
        snprintf(name, sizeof(name), "%s", s_job_name);
        snprintf(title, sizeof(title), "%s", s_job_title);
        snprintf(gpath, sizeof(gpath), "%s", s_job_path);
        apptype = s_job_apptype;
        s_has_job = false;
        pthread_mutex_unlock(&s_mtx);
        char content_id[64] = "";
        char full_title[256] = "";
        snprintf(full_title, sizeof(full_title), "%s", title);
        if ((apptype == 0 || apptype == 1 || apptype == 39) && gpath[0]) {
            char sfop[544];
            snprintf(sfop, sizeof(sfop), "%s/sce_sys/param.sfo", gpath);
            SfoInfo sfo;
            if (sys_extract_sfo(sfop, &sfo)) {
                if (sfo.content_id[0]) snprintf(content_id, sizeof(content_id), "%s", sfo.content_id);
                if (sfo.title[0] && strlen(sfo.title) > strlen(full_title)) {
                    snprintf(full_title, sizeof(full_title), "%s", sfo.title);
                }
            }
        }
        char query_clean[256];
        clean_search_query(full_title, query_clean, sizeof(query_clean));
        if (!query_clean[0]) snprintf(query_clean, sizeof(query_clean), "%s", full_title);
        char norm[256];
        normalize_lower(query_clean, norm, sizeof(norm));
        char desc[DESC_MAX_LEN] = "";
        bool ok = false;
        if (content_id[0] && strlen(content_id) >= 16) {
            const char *reg = "US";
            if (strncmp(content_id, "EP", 2) == 0) reg = "GB";
            else if (strncmp(content_id, "HP", 2) == 0) reg = "HK";
            ok = fetch_psn_container(reg, content_id, desc, sizeof(desc));
            if (!ok && strcmp(reg, "US") != 0) {
                ok = fetch_psn_container("US", content_id, desc, sizeof(desc));
            }
        }
        if (!ok && apptype != 0) {
            const char *r1 = (strncmp(name, "PCSB", 4) == 0 || strncmp(name, "SCES", 4) == 0 || strncmp(name, "SLES", 4) == 0) ? "GB" : "US";
            const char *r2 = (strcmp(r1, "US") == 0) ? "GB" : "US";
            ok = fetch_psn_search_region(r1, query_clean, norm, name, apptype, desc, sizeof(desc));
            if (!ok) {
                ok = fetch_psn_search_region(r2, query_clean, norm, name, apptype, desc, sizeof(desc));
            }
        }
        if (!ok) {
            ok = fetch_steam_store_desc(query_clean, norm, desc, sizeof(desc));
        }
        if (!ok && apptype != 0) {
            ok = fetch_section_premise(query_clean, norm, desc, sizeof(desc));
        }
        sys_create_dir_recursive(DESC_CACHE_DIR);
        char cpath[512];
        snprintf(cpath, sizeof(cpath), "%s/v3_%s.txt", DESC_CACHE_DIR, key);
        if (ok && desc[0]) {
            sys_write_file_all(cpath, desc, strlen(desc));
        } else if (net_is_wifi_enabled()) {
            sys_write_file_all(cpath, DESC_SENTINEL, strlen(DESC_SENTINEL));
        }
        pthread_mutex_lock(&s_mtx);
        store_ram_slot(key, (ok && desc[0]) ? GDESC_READY : GDESC_UNAVAILABLE, ok ? desc : "");
        pthread_mutex_unlock(&s_mtx);
    }
    return NULL;
}
void gamedesc_init(void) {
    if (s_inited) return;
    memset(s_ram, 0, sizeof(s_ram));
    s_quit = false;
    s_has_job = false;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 128 * 1024);
    if (pthread_create(&s_thr, &attr, desc_worker_fn, NULL) == 0) {
        s_inited = true;
    }
    pthread_attr_destroy(&attr);
}
void gamedesc_shutdown(void) {
    if (!s_inited) return;
    pthread_mutex_lock(&s_mtx);
    s_quit = true;
    pthread_cond_broadcast(&s_cv);
    pthread_mutex_unlock(&s_mtx);
    pthread_join(s_thr, NULL);
    s_inited = false;
}
GameDescState gamedesc_get(const GameEntry *g, char *out_buf, size_t max_len) {
    if (out_buf && max_len > 0) out_buf[0] = '\0';
    if (!g || !g->apptitle[0]) return GDESC_UNAVAILABLE;
    char key[160];
    make_safe_key(g, key, sizeof(key));
    pthread_mutex_lock(&s_mtx);
    for (int i = 0; i < DESC_RAM_SLOTS; i++) {
        if (s_ram[i].key[0] && strcmp(s_ram[i].key, key) == 0) {
            s_ram[i].stamp = ++s_stamp;
            GameDescState st = s_ram[i].state;
            if (st == GDESC_NONE) break;
            if (st == GDESC_READY && out_buf && max_len > 0) {
                snprintf(out_buf, max_len, "%s", s_ram[i].text);
            }
            pthread_mutex_unlock(&s_mtx);
            return st;
        }
    }
    bool no_file = false;
    bool offline_miss = false;
    for (int i = 0; i < DESC_RAM_SLOTS; i++) {
        if (s_ram[i].state == GDESC_NONE && strcmp(s_ram[i].key, key) == 0) {
            no_file = true;
            offline_miss = (s_ram[i].text[0] == 'O');
            break;
        }
    }
    pthread_mutex_unlock(&s_mtx);
    bool wifi_on = s_inited && net_is_wifi_enabled();
    if (no_file && !wifi_on) {
        return GDESC_UNAVAILABLE;
    }
    char cpath[512];
    snprintf(cpath, sizeof(cpath), "%s/v3_%s.txt", DESC_CACHE_DIR, key);
    size_t sz = 0;
    char *disk = (no_file && !offline_miss) ? NULL : (no_file ? NULL : (char *)sys_read_file_all(cpath, &sz));
    if (disk && sz > 0) {
        char buf[DESC_MAX_LEN];
        size_t cl = sz < (sizeof(buf) - 1) ? sz : (sizeof(buf) - 1);
        memcpy(buf, disk, cl);
        buf[cl] = '\0';
        free(disk);
        trim_ws(buf);
        bool valid = (buf[0] != '\0' && strcmp(buf, DESC_SENTINEL) != 0);
        pthread_mutex_lock(&s_mtx);
        store_ram_slot(key, valid ? GDESC_READY : GDESC_UNAVAILABLE, valid ? buf : "");
        pthread_mutex_unlock(&s_mtx);
        if (valid && out_buf && max_len > 0) snprintf(out_buf, max_len, "%s", buf);
        return valid ? GDESC_READY : GDESC_UNAVAILABLE;
    }
    free(disk);
    if (!wifi_on) {
        pthread_mutex_lock(&s_mtx);
        store_ram_slot(key, GDESC_NONE, "O");
        pthread_mutex_unlock(&s_mtx);
        return GDESC_UNAVAILABLE;
    }
    pthread_mutex_lock(&s_mtx);
    if (s_has_job && s_job_key[0] && strcmp(s_job_key, key) != 0) {
        for (int i = 0; i < DESC_RAM_SLOTS; i++) {
            if (s_ram[i].key[0] && strcmp(s_ram[i].key, s_job_key) == 0 &&
                s_ram[i].state == GDESC_LOADING) {
                s_ram[i].state = GDESC_NONE;
                break;
            }
        }
    }
    store_ram_slot(key, GDESC_LOADING, "");
    snprintf(s_job_key, sizeof(s_job_key), "%s", key);
    snprintf(s_job_name, sizeof(s_job_name), "%s", g->name);
    snprintf(s_job_title, sizeof(s_job_title), "%s", g->apptitle);
    snprintf(s_job_path, sizeof(s_job_path), "%s", g->game_path);
    s_job_apptype = g->app_type;
    s_has_job = true;
    pthread_cond_signal(&s_cv);
    pthread_mutex_unlock(&s_mtx);
    return GDESC_LOADING;
}


bool gamedesc_peek(const GameEntry *g, char *out_buf, size_t max_len) {
    if (!g || !g->apptitle[0] || !out_buf || max_len == 0) return false;
    out_buf[0] = '\0';
    char key[160];
    make_safe_key(g, key, sizeof(key));
    bool ok = false;
    pthread_mutex_lock(&s_mtx);
    for (int i = 0; i < DESC_RAM_SLOTS; i++) {
        if (s_ram[i].key[0] && strcmp(s_ram[i].key, key) == 0) {
            s_ram[i].stamp = ++s_stamp;
            if (s_ram[i].state == GDESC_READY) {
                snprintf(out_buf, max_len, "%s", s_ram[i].text);
                ok = true;
            }
            break;
        }
    }
    pthread_mutex_unlock(&s_mtx);
    return ok;
}


void gamedesc_preload(const GameEntry *g) {
    if (!g || !g->apptitle[0]) return;
    char key[160];
    make_safe_key(g, key, sizeof(key));
    pthread_mutex_lock(&s_mtx);
    for (int i = 0; i < DESC_RAM_SLOTS; i++) {
        if (s_ram[i].key[0] && strcmp(s_ram[i].key, key) == 0) {
            s_ram[i].stamp = ++s_stamp;
            pthread_mutex_unlock(&s_mtx);
            return;
        }
    }
    pthread_mutex_unlock(&s_mtx);
    char cpath[512];
    snprintf(cpath, sizeof(cpath), "%s/v3_%s.txt", DESC_CACHE_DIR, key);
    size_t sz = 0;
    char *disk = (char *)sys_read_file_all(cpath, &sz);
    if (disk && sz > 0) {
        char buf[DESC_MAX_LEN];
        size_t cl = sz < (sizeof(buf) - 1) ? sz : (sizeof(buf) - 1);
        memcpy(buf, disk, cl);
        buf[cl] = '\0';
        trim_ws(buf);
        bool valid = (buf[0] != '\0' && strcmp(buf, DESC_SENTINEL) != 0);
        pthread_mutex_lock(&s_mtx);
        store_ram_slot(key, valid ? GDESC_READY : GDESC_UNAVAILABLE, valid ? buf : "");
        pthread_mutex_unlock(&s_mtx);
    } else {
        pthread_mutex_lock(&s_mtx);
        store_ram_slot(key, GDESC_NONE, "");
        pthread_mutex_unlock(&s_mtx);
    }
    free(disk);
}
