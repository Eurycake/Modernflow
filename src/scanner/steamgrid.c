#include "scanner/steamgrid.h"
#include "core/cache.h"
#include "core/systems.h"
#include "platform/vita_net.h"
#include "platform/vita_sys.h"
#include "platform/async_tex.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>
#include <psp2/rtc.h>
#include <ctype.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void trim_ws(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    size_t start = 0;
    while (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n') start++;
    if (start > 0) memmove(s, s + start, len - start + 1);
}
static bool s_sgdb_key_loaded = false;
static char s_sgdb_key_cache[160] = "";
static bool read_key_from_path(const char *path, char *out, size_t max_len) {
    if (!path || !out || max_len == 0) return false;
    out[0] = '\0';
    size_t sz = 0;
    char *raw = (char *)sys_read_file_all(path, &sz);
    if (!raw || sz == 0) { free(raw); return false; }
    size_t off = 0;
    if (sz >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) off = 3;
    size_t copy_len = (sz > off) ? (sz - off) : 0;
    if (copy_len >= max_len) copy_len = max_len - 1;
    memcpy(out, raw + off, copy_len);
    out[copy_len] = '\0';
    free(raw);
    char *nl = strpbrk(out, "\r\n");
    if (nl) *nl = '\0';
    trim_ws(out);
    return out[0] != '\0';
}
bool sgdb_reload_api_key_from_txt(char *found_path, size_t path_cap) {
    static const char *const k_paths[3] = {
        MF_SGDB_KEY_FILE,
        "ux0:/steamgriddb_key.txt",
        "ux0:/data/steamgriddb_key.txt"
    };
    if (found_path && path_cap > 0) found_path[0] = '\0';
    for (int i = 0; i < 3; i++) {
        char buf[160];
        if (read_key_from_path(k_paths[i], buf, sizeof(buf))) {
            sgdb_set_api_key(buf);
            if (found_path && path_cap > 0) snprintf(found_path, path_cap, "%s", k_paths[i]);
            return true;
        }
    }
    return false;
}
bool sgdb_get_api_key(char *out, size_t max_len) {
    if (!out || max_len == 0) return false;
    out[0] = '\0';
    if (!s_sgdb_key_loaded) {
        s_sgdb_key_loaded = true;
        s_sgdb_key_cache[0] = '\0';
        if (!read_key_from_path(MF_SGDB_KEY_FILE, s_sgdb_key_cache, sizeof(s_sgdb_key_cache))) {
            if (read_key_from_path("ux0:/steamgriddb_key.txt", s_sgdb_key_cache, sizeof(s_sgdb_key_cache))) {
                sys_create_dir_recursive(MF_DATA_DIR);
                sys_write_file_all(MF_SGDB_KEY_FILE, s_sgdb_key_cache, strlen(s_sgdb_key_cache));
            }
        }
    }
    if (!s_sgdb_key_cache[0]) return false;
    snprintf(out, max_len, "%s", s_sgdb_key_cache);
    return true;
}
bool sgdb_set_api_key(const char *key) {
    sys_create_dir_recursive(MF_DATA_DIR);
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", key ? key : "");
    trim_ws(buf);
    s_sgdb_key_loaded = false;
    s_sgdb_key_cache[0] = '\0';
    if (!buf[0]) {
        sys_delete_file(MF_SGDB_KEY_FILE);
        return true;
    }
    return sys_write_file_all(MF_SGDB_KEY_FILE, buf, strlen(buf));
}
bool sgdb_has_api_key(void) {
    char key[160];
    return sgdb_get_api_key(key, sizeof(key));
}
bool sgdb_test_api_key(const char *api_key) {
    if (!api_key || !api_key[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    char key[160];
    snprintf(key, sizeof(key), "%s", api_key);
    trim_ws(key);
    if (!key[0]) return false;
    size_t len = 0;
    char *body = net_http_get_string(
        "https://www.steamgriddb.com/api/v2/search/autocomplete/portal",
        key, &len);
    if (!body) return false;
    bool ok = (strstr(body, "\"success\":true") != NULL || strstr(body, "\"success\": true") != NULL);
    free(body);
    return ok;
}
static void sanitize_filename(const char *src, char *dst, size_t max_len) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < max_len; i++) {
        char c = src[i];
        if (c == '&' || c == '*' || c == '/' || c == ':' || c == '`' ||
            c == '<' || c == '>' || c == '?' || c == '\\' || c == '|' ||
            c == '"' || c == '\r' || c == '\n') {
            dst[j++] = '_';
        } else {
            dst[j++] = c;
        }
    }
    dst[j] = '\0';
    trim_ws(dst);
}
static void reorder_article(char *s, size_t max_len) {
    if (!s || !s[0] || max_len < 8) return;
    static const char *const arts[3] = { ", the", ", an", ", a" };
    static const char *const pre[3]  = { "The ", "An ", "A " };
    for (int a = 0; a < 3; a++) {
        size_t alen = strlen(arts[a]);
        size_t slen = strlen(s);
        if (slen > alen + 1 && strncasecmp(s + slen - alen, arts[a], alen) == 0) {
            char tmp[512];
            size_t head = slen - alen;
            if (head >= sizeof(tmp)) head = sizeof(tmp) - 1;
            memcpy(tmp, s, head);
            tmp[head] = '\0';
            snprintf(s, max_len, "%s%s", pre[a], tmp);
            trim_ws(s);
            return;
        }
        for (const char *p = s + 1; *p; p++) {
            if (strncasecmp(p, arts[a], alen) == 0 &&
                (strncmp(p + alen, " - ", 3) == 0 || strncmp(p + alen, ": ", 2) == 0)) {
                char head[256], tail[256];
                size_t hlen = (size_t)(p - s);
                if (hlen >= sizeof(head)) hlen = sizeof(head) - 1;
                memcpy(head, s, hlen);
                head[hlen] = '\0';
                snprintf(tail, sizeof(tail), "%s", p + alen);
                snprintf(s, max_len, "%s%s%s", pre[a], head, tail);
                trim_ws(s);
                return;
            }
        }
    }
}
static void clean_search_title(const char *src, char *dst, size_t max_len) {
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
        if (c == '\r' || c == '\n' || c == '\t' || c == '_') c = ' ';
        if (c == ' ' && (j == 0 || dst[j - 1] == ' ')) continue;
        dst[j++] = (char)c;
    }
    dst[j] = '\0';
    trim_ws(dst);
    reorder_article(dst, max_len);
}
static const char *fold_latin_c3(unsigned char b2) {
    switch (b2) {
        case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: return "A";
        case 0x86: return "AE";
        case 0x87: return "C";
        case 0x88: case 0x89: case 0x8A: case 0x8B: return "E";
        case 0x8C: case 0x8D: case 0x8E: case 0x8F: return "I";
        case 0x90: return "D";
        case 0x91: return "N";
        case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x98: return "O";
        case 0x99: case 0x9A: case 0x9B: case 0x9C: return "U";
        case 0x9D: return "Y";
        case 0x9F: return "ss";
        case 0xA0: case 0xA1: case 0xA2: case 0xA3: case 0xA4: case 0xA5: return "a";
        case 0xA6: return "ae";
        case 0xA7: return "c";
        case 0xA8: case 0xA9: case 0xAA: case 0xAB: return "e";
        case 0xAC: case 0xAD: case 0xAE: case 0xAF: return "i";
        case 0xB0: return "d";
        case 0xB1: return "n";
        case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB8: return "o";
        case 0xB9: case 0xBA: case 0xBB: case 0xBC: return "u";
        case 0xBD: case 0xBF: return "y";
        default: return NULL;
    }
}
static const char *fold_latin_c4_c5(unsigned char b1, unsigned char b2) {
    if (b1 == 0xC4) {
        if (b2 <= 0x85) return (b2 & 1) ? "a" : "A";
        if (b2 <= 0x8D) return (b2 & 1) ? "c" : "C";
        if (b2 <= 0x91) return (b2 & 1) ? "d" : "D";
        if (b2 <= 0x9B) return (b2 & 1) ? "e" : "E";
        if (b2 <= 0xA3) return (b2 & 1) ? "g" : "G";
        if (b2 <= 0xA7) return (b2 & 1) ? "h" : "H";
        if (b2 <= 0xB1) return (b2 & 1) ? "i" : "I";
        if (b2 == 0xB2) return "IJ";
        if (b2 == 0xB3) return "ij";
        if (b2 <= 0xB5) return (b2 & 1) ? "j" : "J";
        if (b2 <= 0xB7) return (b2 & 1) ? "k" : "K";
        if (b2 >= 0xB9 && b2 <= 0xBF) return (b2 & 1) ? "L" : "l";
    } else if (b1 == 0xC5) {
        if (b2 <= 0x82) return (b2 & 1) ? "L" : "l";
        if (b2 <= 0x88) return (b2 & 1) ? "N" : "n";
        if (b2 >= 0x8C && b2 <= 0x91) return (b2 & 1) ? "o" : "O";
        if (b2 == 0x92) return "OE";
        if (b2 == 0x93) return "oe";
        if (b2 <= 0x99) return (b2 & 1) ? "r" : "R";
        if (b2 <= 0xA1) return (b2 & 1) ? "s" : "S";
        if (b2 <= 0xA7) return (b2 & 1) ? "t" : "T";
        if (b2 <= 0xB3) return (b2 & 1) ? "u" : "U";
        if (b2 <= 0xB5) return (b2 & 1) ? "w" : "W";
        if (b2 <= 0xB7) return (b2 & 1) ? "y" : "Y";
        if (b2 == 0xB8) return "Y";
        if (b2 <= 0xBE) return (b2 & 1) ? "Z" : "z";
    }
    return NULL;
}
void mf_fold_accents_utf8(const char *src, char *dst, size_t max_len) {
    if (!dst || max_len == 0) return;
    dst[0] = '\0';
    if (!src) return;
    size_t i = 0, j = 0;
    while (src[i] && j + 1 < max_len) {
        unsigned char b1 = (unsigned char)src[i];
        if (b1 == 0xC3 && src[i + 1]) {
            const char *rep = fold_latin_c3((unsigned char)src[i + 1]);
            if (rep) {
                for (size_t k = 0; rep[k] && j + 1 < max_len; k++) dst[j++] = rep[k];
                i += 2;
                continue;
            }
        } else if ((b1 == 0xC4 || b1 == 0xC5) && src[i + 1]) {
            const char *rep = fold_latin_c4_c5(b1, (unsigned char)src[i + 1]);
            if (rep) {
                for (size_t k = 0; rep[k] && j + 1 < max_len; k++) dst[j++] = rep[k];
                i += 2;
                continue;
            }
        }
        if (b1 < 0x80) {
            dst[j++] = (char)b1;
            i++;
        } else if ((b1 & 0xE0) == 0xC0 && src[i + 1]) {
            if (j + 2 < max_len) { dst[j++] = src[i]; dst[j++] = src[i + 1]; }
            i += 2;
        } else if ((b1 & 0xF0) == 0xE0 && src[i + 1] && src[i + 2]) {
            if (j + 3 < max_len) { dst[j++] = src[i]; dst[j++] = src[i + 1]; dst[j++] = src[i + 2]; }
            i += 3;
        } else if ((b1 & 0xF8) == 0xF0 && src[i + 1] && src[i + 2] && src[i + 3]) {
            if (j + 4 < max_len) { dst[j++] = src[i]; dst[j++] = src[i + 1]; dst[j++] = src[i + 2]; dst[j++] = src[i + 3]; }
            i += 4;
        } else {
            i++;
        }
    }
    dst[j] = '\0';
}
static bool has_cjk_utf8(const char *s) {
    if (!s) return false;
    for (size_t i = 0; s[i]; ) {
        unsigned char b1 = (unsigned char)s[i];
        if ((b1 & 0xF0) == 0xE0 && s[i + 1] && s[i + 2]) {
            unsigned int cp = ((unsigned int)(b1 & 0x0F) << 12) |
                              ((unsigned int)((unsigned char)s[i + 1] & 0x3F) << 6) |
                              ((unsigned int)((unsigned char)s[i + 2] & 0x3F));
            if (cp >= 0x3040u && cp <= 0x9FFFu) return true;
            i += 3;
        } else if ((b1 & 0xE0) == 0xC0 && s[i + 1]) i += 2;
        else if ((b1 & 0xF8) == 0xF0 && s[i + 1] && s[i + 2] && s[i + 3]) i += 4;
        else i++;
    }
    return false;
}
int mf_detect_region_tag(const char *title) {
    if (!title || !title[0]) return 0;
    if (strstr(title, "(Japan)") || strstr(title, "(JP)") || strstr(title, "(J)") || strstr(title, "[J]") || has_cjk_utf8(title)) return 1;
    if (strstr(title, "(USA)") || strstr(title, "(US)") || strstr(title, "(U)") || strstr(title, "[U]")) return 2;
    if (strstr(title, "(Europe)") || strstr(title, "(EU)") || strstr(title, "(E)") || strstr(title, "[E]")) return 3;
    if (strstr(title, "(Asia)") || strstr(title, "(AS)")) return 4;
    return 0;
}
static void fold_roman_words(char *s, size_t max_len) {
    if (!s || !s[0]) return;
    char out[512];
    size_t j = 0;
    const char *p = s;
    while (*p && j + 1 < sizeof(out)) {
        while (*p == ' ' && j + 1 < sizeof(out)) out[j++] = *p++;
        if (!*p) break;
        const char *end = p;
        while (*end && *end != ' ') end++;
        size_t wlen = (size_t)(end - p);
        const char *rep = NULL;
        if (wlen == 2 && memcmp(p, "ii", 2) == 0) rep = "2";
        else if (wlen == 3 && memcmp(p, "iii", 3) == 0) rep = "3";
        else if (wlen == 2 && memcmp(p, "iv", 2) == 0) rep = "4";
        else if (wlen == 2 && memcmp(p, "vi", 2) == 0) rep = "6";
        else if (wlen == 3 && memcmp(p, "vii", 3) == 0) rep = "7";
        else if (wlen == 4 && memcmp(p, "viii", 4) == 0) rep = "8";
        else if (wlen == 2 && memcmp(p, "ix", 2) == 0) rep = "9";
        if (rep) {
            out[j++] = rep[0];
        } else {
            for (size_t k = 0; k < wlen && j + 1 < sizeof(out); k++) out[j++] = p[k];
        }
        p = end;
    }
    out[j] = '\0';
    snprintf(s, max_len, "%s", out);
}
static bool starts_with_sequel_num(const char *s) {
    if (!s || !s[0]) return false;
    while (*s == ' ') s++;
    char c = s[0];
    if (c >= '2' && c <= '9') {
        char n = s[1];
        if (n == '\0' || n == ' ' || n == 'n' || n == 'r' || n == 't') return true;
    }
    return false;
}
static void normalize_title(const char *src, char *dst, size_t max_len) {
    if (!dst || max_len == 0) return;
    dst[0] = '\0';
    if (!src) return;
    char folded[512];
    mf_fold_accents_utf8(src, folded, sizeof(folded));
    size_t j = 0;
    for (size_t i = 0; folded[i] && j + 1 < max_len; i++) {
        unsigned char c = (unsigned char)folded[i];
        if (c == 0xE2 && (unsigned char)folded[i + 1] == 0x84 && (unsigned char)folded[i + 2] == 0xA2) {
            i += 2;
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
            continue;
        }
        if (c == 0xC2 && ((unsigned char)folded[i + 1] == 0xAE || (unsigned char)folded[i + 1] == 0xA9)) {
            i += 1;
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
            continue;
        }
        if (c == 0xE2 && (unsigned char)folded[i + 1] == 0x80 &&
            ((unsigned char)folded[i + 2] == 0x98 || (unsigned char)folded[i + 2] == 0x99)) {
            i += 2;
            continue;
        }
        if (c == '\'') continue;
        if (c == '&') {
            if (j > 0 && dst[j - 1] != ' ' && j + 1 < max_len) dst[j++] = ' ';
            if (j + 4 < max_len) {
                dst[j++] = 'a'; dst[j++] = 'n'; dst[j++] = 'd'; dst[j++] = ' ';
            }
            continue;
        }
        if (c >= 0x80) {
            dst[j++] = (char)c;
        } else if (isalnum(c)) {
            dst[j++] = (char)tolower(c);
        } else {
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
        }
    }
    while (j > 0 && dst[j - 1] == ' ') j--;
    dst[j] = '\0';
    fold_roman_words(dst, max_len);
}
static void strip_trailing_year(const char *norm, char *out, size_t max_len) {
    snprintf(out, max_len, "%s", norm ? norm : "");
    size_t len = strlen(out);
    if (len > 6 && out[len - 5] == ' ' &&
        isdigit((unsigned char)out[len - 4]) && isdigit((unsigned char)out[len - 3]) &&
        isdigit((unsigned char)out[len - 2]) && isdigit((unsigned char)out[len - 1])) {
        int yr = atoi(out + len - 4);
        if (yr >= 1975 && yr <= 2035) {
            out[len - 5] = '\0';
        }
    }
}
static void strip_edition_suffixes(const char *norm, char *out, size_t max_len) {
    snprintf(out, max_len, "%s", norm ? norm : "");
    static const char *suffixes[] = {
        " playstation vita edition",
        " ps vita edition",
        " vita edition",
        " playstation vita",
        " ps vita",
        " vita",
        " ps4",
        " psp",
        " hd remaster",
        " hd collection",
        " hd",
        " remastered",
        " complete edition",
        " definitive edition",
        " deluxe edition",
        " special edition",
        " game of the year edition",
        " goty",
        " edition",
        " demo",
        " trial",
        " full game",
        NULL
    };
    bool changed = true;
    while (changed) {
        changed = false;
        size_t len = strlen(out);
        for (int i = 0; suffixes[i]; i++) {
            size_t slen = strlen(suffixes[i]);
            if (len > slen + 2 && strcmp(out + len - slen, suffixes[i]) == 0) {
                out[len - slen] = '\0';
                changed = true;
                break;
            }
        }
    }
}
static int count_words(const char *s) {
    int n = 0;
    bool in_w = false;
    for (; s && *s; s++) {
        if (*s == ' ') { in_w = false; }
        else if (!in_w) { in_w = true; n++; }
    }
    return n;
}
static bool contains_whole_word(const char *hay, const char *word, size_t wlen) {
    if (!hay || !word || wlen == 0) return false;
    const char *p = hay;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char *end = p;
        while (*end && *end != ' ') end++;
        if ((size_t)(end - p) == wlen && memcmp(p, word, wlen) == 0) return true;
        p = end;
    }
    return false;
}
static void apptype_era_window(int app_type, int *min_yr, int *max_yr, bool *is_retro) {
    *min_yr = 0; *max_yr = 0; *is_retro = false;
    switch (app_type) {
        case 1:  *min_yr = 2011; *max_yr = 2021; *is_retro = false; break; /* PS Vita */
        case 2:  *min_yr = 2004; *max_yr = 2015; *is_retro = true;  break; /* PSP */
        case 3:  *min_yr = 1994; *max_yr = 2006; *is_retro = true;  break; /* PS1 */
        case 5:  *min_yr = 1996; *max_yr = 2003; *is_retro = true;  break; /* N64 */
        case 6:  *min_yr = 1990; *max_yr = 2000; *is_retro = true;  break; /* SNES */
        case 7:  *min_yr = 1983; *max_yr = 1996; *is_retro = true;  break; /* NES */
        case 8:  *min_yr = 2001; *max_yr = 2009; *is_retro = true;  break; /* GBA */
        case 9:  *min_yr = 1998; *max_yr = 2004; *is_retro = true;  break; /* GBC */
        case 10: *min_yr = 1989; *max_yr = 2001; *is_retro = true;  break; /* GB */
        case 11: *min_yr = 1998; *max_yr = 2004; *is_retro = true;  break; /* Dreamcast */
        case 12: *min_yr = 1991; *max_yr = 1997; *is_retro = true;  break; /* Sega CD */
        case 13: *min_yr = 1994; *max_yr = 1997; *is_retro = true;  break; /* 32X */
        case 14: *min_yr = 1988; *max_yr = 1998; *is_retro = true;  break; /* Genesis */
        case 15: *min_yr = 1985; *max_yr = 1996; *is_retro = true;  break; /* Master System */
        case 16: *min_yr = 1990; *max_yr = 1998; *is_retro = true;  break; /* Game Gear */
        case 17:
        case 18:
        case 19:
        case 20: *min_yr = 1987; *max_yr = 1996; *is_retro = true;  break; /* TG16/PCE */
        case 21:
        case 22: *min_yr = 1982; *max_yr = 1996; *is_retro = true;  break; /* Amiga/C64 */
        case 23:
        case 24: *min_yr = 1999; *max_yr = 2004; *is_retro = true;  break; /* WonderSwan */
        case 25:
        case 26:
        case 27: *min_yr = 1982; *max_yr = 1994; *is_retro = true;  break; /* MSX/ZX */
        case 28:
        case 29:
        case 30: *min_yr = 1977; *max_yr = 1993; *is_retro = true;  break; /* Atari */
        case 43: *min_yr = 2004; *max_yr = 2014; *is_retro = true;  break; /* NDS */
        case 47: *min_yr = 2011; *max_yr = 2020; *is_retro = false; break; /* 3DS */
        default: break;
    }
}
static int extract_title_year(const char *s) {
    if (!s) return 0;
    for (const char *p = s; *p; p++) {
        if (*p == '(' && isdigit((unsigned char)p[1]) && isdigit((unsigned char)p[2]) &&
            isdigit((unsigned char)p[3]) && isdigit((unsigned char)p[4]) && p[5] == ')') {
            int yr = atoi(p + 1);
            if (yr >= 1975 && yr <= 2035) return yr;
        }
    }
    return 0;
}
static int score_sgdb_candidate(const char *query_norm, const char *query_base,
                                const char *cand_raw, bool strict_homebrew, bool verified, bool is_retro) {
    char cand_norm[256], cand_noyear[256];
    normalize_title(cand_raw, cand_norm, sizeof(cand_norm));
    if (!cand_norm[0] || !query_norm[0]) return 0;
    strip_trailing_year(cand_norm, cand_noyear, sizeof(cand_noyear));
    int bonus = (verified && !is_retro) ? 5 : 0;
    if (strcmp(cand_norm, query_norm) == 0 ||
        (query_base[0] && strcmp(cand_norm, query_base) == 0)) {
        return 100 + bonus;
    }
    if (strcmp(cand_noyear, query_norm) == 0 ||
        (query_base[0] && strcmp(cand_noyear, query_base) == 0)) {
        return (is_retro ? 100 : 96) + bonus;
    }
    if (strict_homebrew) return 0;
    const char *q = query_base[0] ? query_base : query_norm;
    const char *c = cand_noyear[0] ? cand_noyear : cand_norm;
    size_t qlen = strlen(q);
    size_t clen = strlen(c);
    int qwords = count_words(q);
    int cwords = count_words(c);
    if (qwords < 2 && qlen < 5) return 0;
    if (clen > qlen && memcmp(c, q, qlen) == 0 && c[qlen] == ' ') {
        if (starts_with_sequel_num(c + qlen + 1)) return 0;
        int len_pen = (int)((clen - qlen) / 8);
        if (len_pen > 8) len_pen = 8;
        return 90 - len_pen + bonus;
    }
    if (qlen > clen && memcmp(q, c, clen) == 0 && q[clen] == ' ' &&
        (cwords >= 2 || clen >= 5) && clen * 10 >= qlen * 6) {
        if (starts_with_sequel_num(q + clen + 1)) return 0;
        return 82 + bonus;
    }
    if (qwords >= 2 && cwords <= qwords + 3 && cwords >= qwords) {
        int matched = 0;
        const char *p = q;
        while (*p) {
            while (*p == ' ') p++;
            if (!*p) break;
            const char *end = p;
            while (*end && *end != ' ') end++;
            if (contains_whole_word(c, p, (size_t)(end - p))) matched++;
            p = end;
        }
        if (matched == qwords) {
            return 78 + bonus;
        }
    }
    return 0;
}
static const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}
static const char *parse_json_str(const char *p, char *dst, size_t max_len) {
    if (!p || *p != '"') return p;
    p++;
    size_t j = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            char c = *p;
            if (c == 'n' || c == 't' || c == 'r') c = ' ';
            else if (c == 'u' && p[1] && p[2] && p[3] && p[4]) {
                p += 4;
                c = 0;
            }
            if (c && dst && j + 1 < max_len) dst[j++] = c;
            p++;
        } else {
            if (dst && j + 1 < max_len) dst[j++] = *p;
            p++;
        }
    }
    if (dst && max_len > 0) dst[j] = '\0';
    if (*p == '"') p++;
    return p;
}
static const char *skip_json_val(const char *p) {
    p = skip_ws(p);
    if (!*p) return p;
    if (*p == '"') return parse_json_str(p, NULL, 0);
    if (*p == '{' || *p == '[') {
        char open = *p, close = (open == '{') ? '}' : ']';
        int depth = 1;
        p++;
        while (*p && depth > 0) {
            if (*p == '"') { p = parse_json_str(p, NULL, 0); continue; }
            if (*p == open) depth++;
            else if (*p == close) depth--;
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\r' && *p != '\n') p++;
    return p;
}
static const char *find_data_array(const char *json) {
    if (!json) return NULL;
    const char *p = strstr(json, "\"data\"");
    if (!p) return NULL;
    p += 6;
    p = skip_ws(p);
    if (*p != ':') return NULL;
    p = skip_ws(p + 1);
    if (*p != '[') return NULL;
    return p + 1;
}
static bool is_official_ps_title_id(const char *id) {
    if (!id || strlen(id) != 9) return false;
    for (int i = 0; i < 4; i++) {
        if (!isupper((unsigned char)id[i])) return false;
    }
    for (int i = 4; i < 9; i++) {
        if (!isdigit((unsigned char)id[i])) return false;
    }
    if (strncmp(id, "PCSI", 4) == 0) return false;
    return (strncmp(id, "PCS", 3) == 0 ||
            strncmp(id, "ULU", 3) == 0 || strncmp(id, "ULE", 3) == 0 ||
            strncmp(id, "ULJ", 3) == 0 || strncmp(id, "ULA", 3) == 0 ||
            strncmp(id, "UCU", 3) == 0 || strncmp(id, "UCE", 3) == 0 ||
            strncmp(id, "UCJ", 3) == 0 || strncmp(id, "UCA", 3) == 0 ||
            strncmp(id, "NPU", 3) == 0 || strncmp(id, "NPE", 3) == 0 ||
            strncmp(id, "NPJ", 3) == 0 || strncmp(id, "NPH", 3) == 0 ||
            strncmp(id, "SLU", 3) == 0 || strncmp(id, "SLE", 3) == 0 ||
            strncmp(id, "SLP", 3) == 0 || strncmp(id, "SCU", 3) == 0 ||
            strncmp(id, "SCE", 3) == 0 || strncmp(id, "SCP", 3) == 0);
}
static bool lookup_title_by_appid(const char *title_id, char *out_name, size_t max_len) {
    if (!out_name || max_len == 0) return false;
    out_name[0] = '\0';
    if (!is_official_ps_title_id(title_id)) return false;
    char url[128];
    snprintf(url, sizeof(url), "https://api.serialstation.com/v1/title-ids/%s", title_id);
    char *json = net_http_get_string(url, NULL, NULL);
    if (!json) return false;
    const char *p = skip_ws(json);
    if (*p == '{') {
        p++;
        while (*p) {
            p = skip_ws(p);
            if (*p == '}') break;
            if (*p == ',') { p++; continue; }
            if (*p != '"') { p = skip_json_val(p); continue; }
            char key[64];
            p = parse_json_str(p, key, sizeof(key));
            p = skip_ws(p);
            if (*p != ':') break;
            p = skip_ws(p + 1);
            if (strcmp(key, "name") == 0 && *p == '"') {
                p = parse_json_str(p, out_name, max_len);
                break;
            } else {
                p = skip_json_val(p);
            }
        }
    }
    free(json);
    trim_ws(out_name);
    return out_name[0] != '\0';
}
static int sgdb_search_game_id_term(const char *term, const char *api_key, bool strict_homebrew, int app_type) {
    if (!term || !term[0] || !api_key || !api_key[0]) return 0;
    int min_yr = 0, max_yr = 0;
    bool is_retro = false;
    apptype_era_window(app_type, &min_yr, &max_yr, &is_retro);
    char qnorm[256], qbase[256];
    normalize_title(term, qnorm, sizeof(qnorm));
    strip_edition_suffixes(qnorm, qbase, sizeof(qbase));
    if (!qnorm[0]) return 0;
    char enc[512];
    net_url_encode_segment(term, enc, sizeof(enc));
    char url[768];
    snprintf(url, sizeof(url), "https://www.steamgriddb.com/api/v2/search/autocomplete/%s", enc);
    char *json = net_http_get_string(url, api_key, NULL);
    if (!json) return 0;
    int best_id = 0;
    int best_rank = -9999;
    const char *p = find_data_array(json);
    while (p) {
        p = skip_ws(p);
        if (!*p || *p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') break;
        p++;
        int cur_id = 0;
        bool cur_verified = false;
        bool cur_is_steam = false;
        long long cur_rel = 0;
        char cur_name[256] = "";
        while (*p) {
            p = skip_ws(p);
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            if (*p != '"') { p = skip_json_val(p); continue; }
            char key[64];
            p = parse_json_str(p, key, sizeof(key));
            p = skip_ws(p);
            if (*p != ':') break;
            p = skip_ws(p + 1);
            if (strcmp(key, "id") == 0) {
                cur_id = atoi(p);
                p = skip_json_val(p);
            } else if (strcmp(key, "verified") == 0) {
                cur_verified = (strncmp(p, "true", 4) == 0);
                p = skip_json_val(p);
            } else if (strcmp(key, "release_date") == 0) {
                cur_rel = strtoll(p, NULL, 10);
                p = skip_json_val(p);
            } else if (strcmp(key, "types") == 0 && *p == '[') {
                const char *arr_end = skip_json_val(p);
                for (const char *s = p; s + 7 < arr_end; s++) {
                    if (strncmp(s, "\"steam\"", 7) == 0) { cur_is_steam = true; break; }
                }
                p = arr_end;
            } else if (strcmp(key, "name") == 0 && *p == '"') {
                p = parse_json_str(p, cur_name, sizeof(cur_name));
            } else {
                p = skip_json_val(p);
            }
        }
        if (cur_id > 0 && cur_name[0]) {
            int title_sc = score_sgdb_candidate(qnorm, qbase, cur_name, strict_homebrew, cur_verified, is_retro);
            if (title_sc >= 78) {
                int rank_sc = title_sc;
                int cand_yr = (cur_rel > 0) ? (1970 + (int)(cur_rel / 31557600LL)) : extract_title_year(cur_name);
                if (min_yr > 0 && cand_yr > 0) {
                    if (cand_yr >= min_yr && cand_yr <= max_yr) rank_sc += 12;
                    else if (cand_yr > max_yr + 2) rank_sc -= 6;
                }
                if (is_retro && cur_is_steam) rank_sc -= 4;
                if (rank_sc > best_rank) {
                    best_rank = rank_sc;
                    best_id = cur_id;
                }
            }
        }
    }
    free(json);
    return best_id;
}
static int try_sgdb_with_variants(const char *raw_title, const char *api_key, bool strict_hb, int app_type) {
    if (!raw_title || !raw_title[0]) return 0;
    char cleaned[256];
    clean_search_title(raw_title, cleaned, sizeof(cleaned));
    if (!cleaned[0]) return 0;
    int id = sgdb_search_game_id_term(cleaned, api_key, strict_hb, app_type);
    if (id > 0) return id;
    char folded[256];
    mf_fold_accents_utf8(cleaned, folded, sizeof(folded));
    if (folded[0] && strcmp(folded, cleaned) != 0) {
        id = sgdb_search_game_id_term(folded, api_key, strict_hb, app_type);
        if (id > 0) return id;
    }
    char norm[256], base[256];
    normalize_title(cleaned, norm, sizeof(norm));
    strip_edition_suffixes(norm, base, sizeof(base));
    if (base[0] && strcmp(base, norm) != 0) {
        id = sgdb_search_game_id_term(base, api_key, strict_hb, app_type);
        if (id > 0) return id;
    }
    return 0;
}
static char s_search_override[256];
static char s_platform_override[128];
static bool s_platform_override_active = false;
void sgdb_set_search_override(const char *title) {
    if (title && title[0]) {
        snprintf(s_search_override, sizeof(s_search_override), "%s", title);
        trim_ws(s_search_override);
    } else {
        s_search_override[0] = '\0';
    }
}
static int sgdb_find_game_id(const GameEntry *g, const char *api_key) {
    if (!g) return 0;
    bool official_id = is_official_ps_title_id(g->name);
    bool strict_hb = !official_id && (g->app_type == 0 || g->app_type == 42) && !s_platform_override_active;
    int era_type = s_platform_override_active ? -1 : g->app_type;
    if (s_search_override[0]) {
        return try_sgdb_with_variants(s_search_override, api_key, strict_hb, era_type);
    }
    if (cache_original_title(g) && g->apptitle[0]) {
        return try_sgdb_with_variants(g->apptitle, api_key, strict_hb, era_type);
    }
    if (official_id) {
        char official_name[256];
        if (lookup_title_by_appid(g->name, official_name, sizeof(official_name))) {
            int id = try_sgdb_with_variants(official_name, api_key, false, era_type);
            if (id > 0) return id;
        }
    }
    if ((g->app_type == 0 || g->app_type == 1) && g->game_path[0]) {
        char sfo_path[512];
        snprintf(sfo_path, sizeof(sfo_path), "%s/sce_sys/param.sfo", g->game_path);
        if (!sys_does_file_exist(sfo_path)) {
            snprintf(sfo_path, sizeof(sfo_path), "%s/sce_sys/PARAM.SFO", g->game_path);
        }
        SfoInfo sfo;
        if (sys_extract_sfo(sfo_path, &sfo) && sfo.title[0]) {
            int id = try_sgdb_with_variants(sfo.title, api_key, strict_hb, era_type);
            if (id > 0) return id;
        }
    }
    int id = try_sgdb_with_variants(g->apptitle, api_key, strict_hb, era_type);
    if (id > 0) return id;
    if (g->name_title_search[0] && !is_official_ps_title_id(g->name_title_search) &&
        strcmp(g->name_title_search, g->apptitle) != 0) {
        id = try_sgdb_with_variants(g->name_title_search, api_key, strict_hb, era_type);
        if (id > 0) return id;
    }
    return 0;
}
static bool sgdb_fetch_best_assets(const char *endpoint_url, const char *api_key,
                                   bool prefer_thumb, const char *dest_base,
                                   int max_variants, char *out_path, size_t out_path_sz) {
    if (max_variants < 1) max_variants = 1;
    if (max_variants > 5) max_variants = 5;
    char *json = net_http_get_string(endpoint_url, api_key, NULL);
    if (!json) return false;
    char chosen_urls[5][512];
    char fallback_urls[5][512];
    memset(chosen_urls, 0, sizeof(chosen_urls));
    memset(fallback_urls, 0, sizeof(fallback_urls));
    int chosen_n = 0;
    int fallback_n = 0;
    const char *p = find_data_array(json);
    while (p) {
        p = skip_ws(p);
        if (!*p || *p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') break;
        p++;
        char item_url[512] = "";
        char item_thumb[512] = "";
        char item_mime[64] = "";
        char item_style[64] = "";
        int w = 0, h = 0;
        while (*p) {
            p = skip_ws(p);
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            if (*p != '"') { p = skip_json_val(p); continue; }
            char key[64];
            p = parse_json_str(p, key, sizeof(key));
            p = skip_ws(p);
            if (*p != ':') break;
            p = skip_ws(p + 1);
            if (strcmp(key, "url") == 0 && *p == '"') {
                p = parse_json_str(p, item_url, sizeof(item_url));
            } else if (strcmp(key, "thumb") == 0 && *p == '"') {
                p = parse_json_str(p, item_thumb, sizeof(item_thumb));
            } else if (strcmp(key, "mime") == 0 && *p == '"') {
                p = parse_json_str(p, item_mime, sizeof(item_mime));
            } else if (strcmp(key, "style") == 0 && *p == '"') {
                p = parse_json_str(p, item_style, sizeof(item_style));
            } else if (strcmp(key, "width") == 0) {
                w = atoi(p);
                p = skip_json_val(p);
            } else if (strcmp(key, "height") == 0) {
                h = atoi(p);
                p = skip_json_val(p);
            } else {
                p = skip_json_val(p);
            }
        }
        bool is_jpeg = (strcmp(item_mime, "image/jpeg") == 0 || strcmp(item_mime, "image/jpg") == 0);
        bool ok_mime = is_jpeg || (strcmp(item_mime, "image/png") == 0) || (item_mime[0] == '\0');
        if (!ok_mime) continue;
        bool is_alt = (item_style[0] == '\0' || strcmp(item_style, "alternate") == 0);
        if (prefer_thumb) {
            const char *pick = item_thumb[0] ? item_thumb
                             : (item_url[0] ? item_url : NULL);
            if (!pick) continue;
            if (is_alt && item_thumb[0] && chosen_n < max_variants) {
                snprintf(chosen_urls[chosen_n++], 512, "%s", pick);
                if (chosen_n >= max_variants) break;
            } else if (fallback_n < max_variants) {
                snprintf(fallback_urls[fallback_n++], 512, "%s", pick);
            }
        } else {
            if (item_url[0] && is_alt && w >= 900 && w <= 1920 && h > 0 && h <= 1080 && chosen_n < max_variants) {
                bool dup = false;
                for (int k = 0; k < chosen_n; k++) {
                    if (strcmp(chosen_urls[k], item_url) == 0) { dup = true; break; }
                }
                if (!dup) {
                    snprintf(chosen_urls[chosen_n++], 512, "%s", item_url);
                    if (chosen_n >= max_variants) break;
                }
            } else if (fallback_n < max_variants) {
                const char *fb = NULL;
                if (item_url[0] && w > 0 && w <= 1920 && h > 0 && h <= 1080) fb = item_url;
                else if (item_url[0] && w <= 2048 && h <= 2048) fb = item_url;
                else if (item_thumb[0]) fb = item_thumb;
                if (fb) {
                    bool dup = false;
                    for (int k = 0; k < chosen_n; k++) if (strcmp(chosen_urls[k], fb) == 0) dup = true;
                    for (int k = 0; k < fallback_n; k++) if (strcmp(fallback_urls[k], fb) == 0) dup = true;
                    if (!dup) snprintf(fallback_urls[fallback_n++], 512, "%s", fb);
                }
            }
        }
    }
    free(json);
    if (max_variants > 5) max_variants = 5;
    char final_urls[5][512];
    int final_n = 0;
    for (int i = 0; i < chosen_n && final_n < max_variants; i++) {
        snprintf(final_urls[final_n++], 512, "%s", chosen_urls[i]);
    }
    for (int i = 0; i < fallback_n && final_n < max_variants; i++) {
        bool dup = false;
        for (int k = 0; k < final_n; k++) if (strcmp(final_urls[k], fallback_urls[i]) == 0) dup = true;
        if (!dup) snprintf(final_urls[final_n++], 512, "%s", fallback_urls[i]);
    }
    if (final_n == 0) return false;
    bool any_ok = false;
    for (int v = 0; v < final_n; v++) {
        if (net_is_cancelled()) break;
        const char *u = final_urls[v];
        const char *ext = ".jpg";
        size_t ulen = strlen(u);
        if (ulen >= 4 && strcasecmp(u + ulen - 4, ".png") == 0) ext = ".png";
        char dst[512], alt[512];
        if (v == 0) {
            snprintf(dst, sizeof(dst), "%s%s", dest_base, ext);
            snprintf(alt, sizeof(alt), "%s%s", dest_base, (strcmp(ext, ".png") == 0) ? ".jpg" : ".png");
        } else {
            snprintf(dst, sizeof(dst), "%s_%d%s", dest_base, v + 1, ext);
            snprintf(alt, sizeof(alt), "%s_%d%s", dest_base, v + 1, (strcmp(ext, ".png") == 0) ? ".jpg" : ".png");
        }
        if (!net_download_image(u, dst)) continue;
        if (sys_does_file_exist(alt)) {
            sys_delete_file(alt);
            async_tex_evict_path(alt);
        }
        async_tex_evict_path(dst);
        if (!any_ok && out_path && out_path_sz > 0) {
            snprintf(out_path, out_path_sz, "%s", dst);
        }
        any_ok = true;
    }
    return any_ok;
}
static bool sgdb_fetch_best_asset(const char *endpoint_url, const char *api_key,
                                  bool prefer_thumb, const char *dest_base,
                                  char *out_path, size_t out_path_sz) {
    return sgdb_fetch_best_assets(endpoint_url, api_key, prefer_thumb, dest_base, 1, out_path, out_path_sz);
}
static bool sgdb_download_logo_by_id(const GameEntry *g, int game_id, const char *api_key) {
    if (!g || game_id <= 0 || !api_key || !api_key[0]) return false;
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd || !sd->cover_folder) return false;
    char url[512];
    snprintf(url, sizeof(url),
             "https://www.steamgriddb.com/api/v2/logos/game/%d?types=static&mimes=image/png&nsfw=false&humor=false",
             game_id);
    char *json = net_http_get_string(url, api_key, NULL);
    if (!json) return false;
    char official_url[512] = "";
    char any_url[512] = "";
    const char *p = find_data_array(json);
    while (p) {
        p = skip_ws(p);
        if (!*p || *p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') break;
        p++;
        char item_url[512] = "";
        char item_thumb[512] = "";
        char item_mime[64] = "";
        char item_style[64] = "";
        int w = 0, h = 0;
        while (*p) {
            p = skip_ws(p);
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            if (*p != '"') { p = skip_json_val(p); continue; }
            char key[64];
            p = parse_json_str(p, key, sizeof(key));
            p = skip_ws(p);
            if (*p != ':') break;
            p = skip_ws(p + 1);
            if (strcmp(key, "url") == 0 && *p == '"') {
                p = parse_json_str(p, item_url, sizeof(item_url));
            } else if (strcmp(key, "thumb") == 0 && *p == '"') {
                p = parse_json_str(p, item_thumb, sizeof(item_thumb));
            } else if (strcmp(key, "mime") == 0 && *p == '"') {
                p = parse_json_str(p, item_mime, sizeof(item_mime));
            } else if (strcmp(key, "style") == 0 && *p == '"') {
                p = parse_json_str(p, item_style, sizeof(item_style));
            } else if (strcmp(key, "width") == 0) {
                w = atoi(p);
                p = skip_json_val(p);
            } else if (strcmp(key, "height") == 0) {
                h = atoi(p);
                p = skip_json_val(p);
            } else {
                p = skip_json_val(p);
            }
        }
        if (item_mime[0] && strcmp(item_mime, "image/png") != 0) continue;
        const char *pick = NULL;
        if (item_thumb[0]) {
            size_t tl = strlen(item_thumb);
            if (tl >= 4 && strcasecmp(item_thumb + tl - 4, ".png") == 0) pick = item_thumb;
        }
        if (!pick && item_url[0] && (w == 0 || (w <= 2048 && h <= 2048))) {
            pick = item_url;
        }
        if (!pick) continue;
        if (!any_url[0]) snprintf(any_url, sizeof(any_url), "%s", pick);
        if (strcmp(item_style, "official") == 0) {
            snprintf(official_url, sizeof(official_url), "%s", pick);
            break;
        }
    }
    free(json);
    const char *final_url = official_url[0] ? official_url : any_url;
    if (!final_url[0]) return false;
    char dir[384];
    snprintf(dir, sizeof(dir), "%s/%s", MF_LOGOS_DIR, sd->cover_folder);
    sys_create_dir_recursive(dir);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    char dst[512];
    snprintf(dst, sizeof(dst), "%s/%s.png", dir, san);
    if (!net_download_image(final_url, dst)) return false;
    async_tex_evict_path(dst);
    return true;
}
static bool sgdb_download_cover_by_id(GameEntry *g, int game_id, const char *api_key) {
    if (!g || !g->cover_path_local[0] || game_id <= 0) return false;
    sys_create_dir_recursive(g->cover_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    char base_port[512], base_sq[512], base_wide[512];
    snprintf(base_port, sizeof(base_port), "%s%s", g->cover_path_local, san);
    snprintf(base_sq, sizeof(base_sq), "%s%s_sq", g->cover_path_local, san);
    snprintf(base_wide, sizeof(base_wide), "%s%s_wide", g->cover_path_local, san);
    char url_port[512], url_sq[512], url_wide[512];
    snprintf(url_port, sizeof(url_port),
             "https://www.steamgriddb.com/api/v2/grids/game/%d?dimensions=600x900&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
             game_id);
    snprintf(url_sq, sizeof(url_sq),
             "https://www.steamgriddb.com/api/v2/grids/game/%d?dimensions=512x512,1024x1024&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
             game_id);
    snprintf(url_wide, sizeof(url_wide),
             "https://www.steamgriddb.com/api/v2/grids/game/%d?dimensions=920x430&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
             game_id);
    char path_port[512] = "";
    char path_sq[512] = "";
    char path_wide[512] = "";
    bool got_port = sgdb_fetch_best_asset(url_port, api_key, true,  base_port, path_port, sizeof(path_port));
    bool got_sq   = sgdb_fetch_best_asset(url_sq,   api_key, true,  base_sq,   path_sq,   sizeof(path_sq));
    bool got_wide = sgdb_fetch_best_assets(url_wide, api_key, true, base_wide, 1, path_wide, sizeof(path_wide));
    if (!got_port && !got_sq) {
        char url_any[512];
        snprintf(url_any, sizeof(url_any),
                 "https://www.steamgriddb.com/api/v2/grids/game/%d?types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
                 game_id);
        got_port = sgdb_fetch_best_asset(url_any, api_key, true, base_port, path_port, sizeof(path_port));
    }
    if (!got_port && !got_sq && !got_wide) return false;
    if (got_port) {
        snprintf(g->icon_path, sizeof(g->icon_path), "%s", path_port);
        if (got_sq) snprintf(g->icon2_path, sizeof(g->icon2_path), "%s", path_sq);
    } else if (got_sq) {
        snprintf(g->icon_path, sizeof(g->icon_path), "%s", path_sq);
        snprintf(g->icon2_path, sizeof(g->icon2_path), "%s", path_sq);
    } else if (got_wide) {
        snprintf(g->icon_path, sizeof(g->icon_path), "%s", path_wide);
    }
    g->has_cover = true;
    return true;
}
static bool sgdb_download_hero_by_id(const GameEntry *g, int game_id, const char *api_key, int max_variants, bool skip_wide) {
    if (!g || !g->snap_path_local[0] || game_id <= 0) return false;
    if (max_variants < 1) max_variants = 1;
    if (max_variants > 5) max_variants = 5;
    sys_create_dir_recursive(g->snap_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    char base_bg[512];
    snprintf(base_bg, sizeof(base_bg), "%s%s", g->snap_path_local, san);
    char url_hero[512];
    snprintf(url_hero, sizeof(url_hero),
             "https://www.steamgriddb.com/api/v2/heroes/game/%d?types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
             game_id);
    char path_bg[512] = "";
    bool got_hero = sgdb_fetch_best_assets(url_hero, api_key, true, base_bg, max_variants, path_bg, sizeof(path_bg));
    bool got_wide = false;
    if (!skip_wide && !net_is_cancelled() && g->cover_path_local[0]) {
        sys_create_dir_recursive(g->cover_path_local);
        char base_wide[512], url_wide[512], path_wide[512] = "";
        snprintf(base_wide, sizeof(base_wide), "%s%s_wide", g->cover_path_local, san);
        snprintf(url_wide, sizeof(url_wide),
                 "https://www.steamgriddb.com/api/v2/grids/game/%d?dimensions=920x430&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
                 game_id);
        got_wide = sgdb_fetch_best_assets(url_wide, api_key, true, base_wide, max_variants, path_wide, sizeof(path_wide));
    }
    return got_hero || got_wide;
}
static SgdbStageCb s_stage_cb = NULL;
void sgdb_set_stage_cb(SgdbStageCb cb) { s_stage_cb = cb; }
static void stage(const char *what, int idx, int count) { if (s_stage_cb) s_stage_cb(what, idx, count); }
bool sgdb_download_all_ex(GameEntry *g, bool want_cover, bool want_bg, bool want_logo, bool include_extra_wallpapers) {
    if (g && (g->app_type == 39 || g->app_type == 42)) return false;
    if (!g || (!want_cover && !want_bg && !want_logo)) return false;
    if (!net_is_wifi_enabled()) return false;
    char api_key[160];
    if (!sgdb_get_api_key(api_key, sizeof(api_key))) return false;
    int n = 1 + (want_cover ? 1 : 0) + (want_bg ? 1 : 0) + (want_logo ? 1 : 0), k = 0;
    stage("Searching", k++, n);
    int game_id = sgdb_find_game_id(g, api_key);
    if (game_id <= 0) return false;
    bool any = false;
    bool cov_ok = false;
    if (want_cover && !net_is_cancelled()) { stage("Cover", k++, n);      if (sgdb_download_cover_by_id(g, game_id, api_key)) { any = true; cov_ok = true; } }
    if (want_bg && !net_is_cancelled())    { stage("Background", k++, n); if (sgdb_download_hero_by_id(g, game_id, api_key, include_extra_wallpapers ? 5 : 1, cov_ok && !include_extra_wallpapers)) any = true; }
    if (want_logo && !net_is_cancelled())  { stage("Logo", k++, n);       if (sgdb_download_logo_by_id(g, game_id, api_key))  any = true; }
    if (!net_is_cancelled()) stage("Done", n, n);
    return any;
}
bool sgdb_download_logo(GameEntry *g) {
    if (g && (g->app_type == 39 || g->app_type == 42)) return false;
    return sgdb_download_all_ex(g, false, false, true, false);
}
bool sgdb_download_extra_wallpapers(GameEntry *g) {
    if (g && (g->app_type == 39 || g->app_type == 42)) return false;
    if (!g) return false;
    if (!net_is_wifi_enabled()) return false;
    char api_key[160];
    if (!sgdb_get_api_key(api_key, sizeof(api_key))) return false;
    stage("Searching", 0, 2);
    int game_id = sgdb_find_game_id(g, api_key);
    if (game_id <= 0 || net_is_cancelled()) return false;
    stage("Extra Wallpapers", 1, 2);
    bool ok = sgdb_download_hero_by_id(g, game_id, api_key, 5, false);
    if (!net_is_cancelled()) stage("Done", 2, 2);
    return ok;
}
static bool try_download_url_candidates(const char *base_url, const char *const *names, int n_names, const char *dest_png) {
    if (!base_url || !base_url[0] || !dest_png || !dest_png[0]) return false;
    for (int i = 0; i < n_names; i++) {
        if (!names[i] || !names[i][0]) continue;
        bool dup = false;
        for (int j = 0; j < i; j++) {
            if (names[j] && names[j][0] && strcmp(names[j], names[i]) == 0) { dup = true; break; }
        }
        if (dup) continue;
        char enc[512];
        net_url_encode_segment(names[i], enc, sizeof(enc));
        if (!enc[0]) continue;
        char url[1024];
        snprintf(url, sizeof(url), "%s%s.png", base_url, enc);
        if (net_download_image(url, dest_png)) return true;
    }
    return false;
}
static bool game_has_local_dl_cover_path(const GameEntry *g) {
    if (!g || !g->icon_path[0]) return false;
    return (strstr(g->icon_path, MF_COVERS_DIR) != NULL || strstr(g->icon_path, "/COVERS/") != NULL) &&
           sys_does_file_exist(g->icon_path);
}
static int hexflow_match_index(int app_type, const char *query, const char *game_path,
                               char out_fn[][320], int max_out);
bool sgdb_download_fallback_cover(GameEntry *g) {
    if (g && (g->app_type == 39 || g->app_type == 42)) return false;
    if (!g || !g->cover_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd) return false;
    bool has_u1 = (sd->online_cover_url && sd->online_cover_url[0]);
    bool has_u2 = (sd->online_snap_url && sd->online_snap_url[0]);
    if (!has_u1 && !has_u2) return false;
    sys_create_dir_recursive(g->cover_path_local);
    char san[256], folded_san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    mf_fold_accents_utf8(san, folded_san, sizeof(folded_san));
    char dst[512];
    snprintf(dst, sizeof(dst), "%s%s_hexflow.png", g->cover_path_local, san);
    const char *cands_id_first[5] = { g->name, g->name_title_search, g->apptitle, san, folded_san };
    const char *cands_title_first[5] = { g->name_title_search, g->apptitle, san, folded_san, g->name };
    const char *raw_q = s_search_override[0] ? s_search_override
                      : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
    bool ok = false;
    if (has_u1) {
        if (g->app_type == 0 || g->app_type == 1 || g->app_type == 2) {
            ok = try_download_url_candidates(sd->online_cover_url, cands_id_first, 5, dst);
        } else if (g->app_type == 3) {
            if (is_official_ps_title_id(g->name)) {
                const char *id_only[1] = { g->name };
                ok = try_download_url_candidates(sd->online_cover_url, id_only, 1, dst);
            }
            if (!ok) {
                char hf_fn[3][320];
                int n_hf = hexflow_match_index(3, raw_q, g->game_path, hf_fn, 3);
                for (int i = 0; i < n_hf && !ok; i++) {
                    char enc[512], url[1024];
                    net_url_encode_segment(hf_fn[i], enc, sizeof(enc));
                    if (!enc[0]) continue;
                    snprintf(url, sizeof(url), "%s%s", sd->online_cover_url, enc);
                    ok = net_download_image(url, dst);
                }
            }
            if (!ok) ok = try_download_url_candidates(sd->online_cover_url, cands_id_first, 5, dst);
        } else {
            bool is_arcade = (g->app_type == 34 || g->app_type == 35 || g->app_type == 36 || g->app_type == 37);
            char hf_fn[3][320];
            int n_hf = hexflow_match_index(g->app_type, raw_q, g->game_path, hf_fn, 3);
            for (int i = 0; i < n_hf && !ok; i++) {
                char enc[512], url[1024];
                net_url_encode_segment(hf_fn[i], enc, sizeof(enc));
                if (!enc[0]) continue;
                snprintf(url, sizeof(url), "%s%s", sd->online_cover_url, enc);
                ok = net_download_image(url, dst);
            }
            if (!ok && g->app_type == 34) {
                const SystemDef *ng_sd = sys_def_by_apptype(37);
                if (ng_sd && ng_sd->online_cover_url && ng_sd->online_cover_url[0]) {
                    int n_ng = hexflow_match_index(37, raw_q, g->game_path, hf_fn, 3);
                    for (int i = 0; i < n_ng && !ok; i++) {
                        char enc[512], url[1024];
                        net_url_encode_segment(hf_fn[i], enc, sizeof(enc));
                        if (!enc[0]) continue;
                        snprintf(url, sizeof(url), "%s%s", ng_sd->online_cover_url, enc);
                        ok = net_download_image(url, dst);
                    }
                }
            }
            if (!ok && !is_arcade) ok = try_download_url_candidates(sd->online_cover_url, cands_title_first, 5, dst);
        }
    }
    if (!ok && has_u2) {
        const char *const *snap_cands = (g->app_type == 2) ? cands_id_first : cands_title_first;
        ok = try_download_url_candidates(sd->online_snap_url, snap_cands, 5, dst);
    }
    if (!ok) return false;
    if (!game_has_local_dl_cover_path(g)) snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
    g->has_cover = true;
    async_tex_evict_path(dst);
    return true;
}
bool sgdb_download_fallback_bg(GameEntry *g) {
    if (g && (g->app_type == 39 || g->app_type == 42)) return false;
    if (!g || !g->snap_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd || !sd->online_snap_url || !sd->online_snap_url[0]) return false;
    sys_create_dir_recursive(g->snap_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    char dst[512];
    snprintf(dst, sizeof(dst), "%s%s.png", g->snap_path_local, san);
    bool ok = false;
    if (g->app_type == 2) {
        const char *cands[4] = { g->name, g->name_title_search, g->apptitle, san };
        ok = try_download_url_candidates(sd->online_snap_url, cands, 4, dst);
    } else {
        const char *raw_q = s_search_override[0] ? s_search_override
                          : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
        char hf_fn[2][320];
        int n_hf = hexflow_match_index(g->app_type, raw_q, g->game_path, hf_fn, 2);
        for (int i = 0; i < n_hf && !ok; i++) {
            char enc[512], url[1024];
            net_url_encode_segment(hf_fn[i], enc, sizeof(enc));
            if (!enc[0]) continue;
            snprintf(url, sizeof(url), "%s%s", sd->online_snap_url, enc);
            ok = net_download_image(url, dst);
        }
        if (!ok) {
            const char *cands[4] = { g->name_title_search, g->apptitle, san, g->name };
            ok = try_download_url_candidates(sd->online_snap_url, cands, 4, dst);
        }
    }
    if (!ok) return false;
    async_tex_evict_path(dst);
    return true;
}
static bool is_uuid_img_token(const char *s, size_t len) {
    if (len < 10 || len > 80) return false;
    bool has_dot = false;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (c == '.') has_dot = true;
        else if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    }
    if (!has_dot) return false;
    return (len > 4 && (strncasecmp(s + len - 4, ".png", 4) == 0 || strncasecmp(s + len - 4, ".jpg", 4) == 0));
}
static bool lb_extract_media_file(const char *html, const char *media_type, char *out_file, size_t out_sz) {
    char needle[64];
    snprintf(needle, sizeof(needle), "\"%s\"", media_type);
    const char *p = html;
    while ((p = strstr(p, needle)) != NULL) {
        const char *q = p + strlen(needle);
        const char *lim = q + 120;
        const char *best = NULL;
        size_t best_len = 0;
        for (const char *c = q; *c && c < lim; c++) {
            if (*c == '"') {
                const char *e = strchr(c + 1, '"');
                if (e && e < lim) {
                    size_t tok_len = (size_t)(e - (c + 1));
                    if (is_uuid_img_token(c + 1, tok_len)) {
                        best = c + 1;
                        best_len = tok_len;
                        break;
                    }
                    c = e;
                }
            }
        }
        if (!best) {
            const char *back_lim = (p - html > 80) ? (p - 80) : html;
            for (const char *c = p - 1; c > back_lim; c--) {
                if (*c == '"') {
                    const char *start = c - 1;
                    while (start > back_lim && *start != '"') start--;
                    if (*start == '"') {
                        size_t tok_len = (size_t)(c - (start + 1));
                        if (is_uuid_img_token(start + 1, tok_len)) {
                            best = start + 1;
                            best_len = tok_len;
                            break;
                        }
                    }
                }
            }
        }
        if (best && best_len < out_sz) {
            memcpy(out_file, best, best_len);
            out_file[best_len] = '\0';
            return true;
        }
        p = q;
    }
    return false;
}
static void lb_slugify(const char *src, char *out, size_t max_len) {
    size_t j = 0;
    bool prev_dash = true;
    for (size_t i = 0; src[i] && j + 1 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out[j++] = (char)c; prev_dash = false;
        } else if (c >= 'A' && c <= 'Z') {
            out[j++] = (char)(c + 32); prev_dash = false;
        } else if (!prev_dash) {
            out[j++] = '-'; prev_dash = true;
        }
    }
    if (j > 0 && out[j - 1] == '-') j--;
    out[j] = '\0';
}
static const char *lb_platform_for_apptype(int app_type) {
    switch (app_type) {
        case 1:  return "Sony Playstation Vita";
        case 2:  return "Sony PSP";
        case 3:  return "Sony Playstation";
        case 5:  return "Nintendo 64";
        case 6:  return "Super Nintendo Entertainment System";
        case 7:  return "Nintendo Entertainment System";
        case 8:  return "Nintendo Game Boy Advance";
        case 9:  return "Nintendo Game Boy Color";
        case 10: return "Nintendo Game Boy";
        case 11: return "Sega Dreamcast";
        case 12: return "Sega CD";
        case 13: return "Sega 32X";
        case 14: return "Sega Genesis";
        case 15: return "Sega Master System";
        case 16: return "Sega Game Gear";
        case 17: return "NEC TurboGrafx-16";
        case 18: return "NEC TurboGrafx-CD";
        case 19: return "PC Engine";
        case 20: return "PC Engine CD";
        case 21: return "Commodore Amiga";
        case 22: return "Commodore 64";
        case 23: return "WonderSwan Color";
        case 24: return "WonderSwan";
        case 25: return "Microsoft MSX2";
        case 26: return "Microsoft MSX";
        case 27: return "Sinclair ZX Spectrum";
        case 28: return "Atari 7800";
        case 29: return "Atari 5200";
        case 30: return "Atari 2600";
        case 43: return "Nintendo DS";
        case 47: return "Nintendo 3DS";
        default: return NULL;
    }
}
const char *sgdb_platform_short_name(int app_type) {
    switch (app_type) {
        case 1:  return "PS Vita";
        case 2:  return "PSP";
        case 3:  return "PS1";
        case 5:  return "N64";
        case 6:  return "SNES";
        case 7:  return "NES";
        case 8:  return "GBA";
        case 9:  return "GBC";
        case 10: return "GB";
        case 11: return "Dreamcast";
        case 12: return "Sega CD";
        case 13: return "32X";
        case 14: return "Genesis";
        case 15: return "Master System";
        case 16: return "Game Gear";
        case 17: return "TurboGrafx-16";
        case 18: return "TurboGrafx-CD";
        case 19: return "PC Engine";
        case 20: return "PC Engine CD";
        case 21: return "Amiga";
        case 22: return "C64";
        case 23: return "WonderSwan Color";
        case 24: return "WonderSwan";
        case 25: return "MSX2";
        case 26: return "MSX";
        case 27: return "ZX Spectrum";
        case 28: return "Atari 7800";
        case 29: return "Atari 5200";
        case 30: return "Atari 2600";
        default: return "";
    }
}
const char *sgdb_resolve_platform_fuzzy(const char *input) {
    if (!input || !input[0]) return NULL;
    char q[128];
    size_t j = 0;
    for (size_t i = 0; input[i] && j + 1 < sizeof(q); i++) {
        unsigned char c = (unsigned char)input[i];
        if (isalnum(c)) q[j++] = (char)tolower(c);
    }
    q[j] = '\0';
    if (!q[0]) return NULL;
    static const struct { const char *alias; const char *plat; } k_map[] = {
        { "vita", "Sony Playstation Vita" },
        { "psvita", "Sony Playstation Vita" },
        { "psv", "Sony Playstation Vita" },
        { "psp", "Sony PSP" },
        { "ps1", "Sony Playstation" },
        { "psx", "Sony Playstation" },
        { "psone", "Sony Playstation" },
        { "playstation", "Sony Playstation" },
        { "ps2", "Sony Playstation 2" },
        { "playstation2", "Sony Playstation 2" },
        { "ps3", "Sony Playstation 3" },
        { "playstation3", "Sony Playstation 3" },
        { "ps4", "Sony Playstation 4" },
        { "xbox", "Microsoft Xbox" },
        { "xbox360", "Microsoft Xbox 360" },
        { "x360", "Microsoft Xbox 360" },
        { "360", "Microsoft Xbox 360" },
        { "n64", "Nintendo 64" },
        { "nintendo64", "Nintendo 64" },
        { "snes", "Super Nintendo Entertainment System" },
        { "sfc", "Super Nintendo Entertainment System" },
        { "supernintendo", "Super Nintendo Entertainment System" },
        { "nes", "Nintendo Entertainment System" },
        { "fc", "Nintendo Entertainment System" },
        { "famicom", "Nintendo Entertainment System" },
        { "gba", "Nintendo Game Boy Advance" },
        { "gameboyadvance", "Nintendo Game Boy Advance" },
        { "gbc", "Nintendo Game Boy Color" },
        { "gameboycolor", "Nintendo Game Boy Color" },
        { "gb", "Nintendo Game Boy" },
        { "gameboy", "Nintendo Game Boy" },
        { "nds", "Nintendo DS" },
        { "ds", "Nintendo DS" },
        { "nintendods", "Nintendo DS" },
        { "3ds", "Nintendo 3DS" },
        { "n3ds", "Nintendo 3DS" },
        { "gc", "Nintendo GameCube" },
        { "ngc", "Nintendo GameCube" },
        { "gamecube", "Nintendo GameCube" },
        { "wii", "Nintendo Wii" },
        { "switch", "Nintendo Switch" },
        { "dc", "Sega Dreamcast" },
        { "dreamcast", "Sega Dreamcast" },
        { "saturn", "Sega Saturn" },
        { "segasaturn", "Sega Saturn" },
        { "segacd", "Sega CD" },
        { "megacd", "Sega CD" },
        { "scd", "Sega CD" },
        { "32x", "Sega 32X" },
        { "genesis", "Sega Genesis" },
        { "md", "Sega Genesis" },
        { "megadrive", "Sega Genesis" },
        { "sms", "Sega Master System" },
        { "mastersystem", "Sega Master System" },
        { "gg", "Sega Game Gear" },
        { "gamegear", "Sega Game Gear" },
        { "tg16", "NEC TurboGrafx-16" },
        { "turbografx", "NEC TurboGrafx-16" },
        { "turbografx16", "NEC TurboGrafx-16" },
        { "tgcd", "NEC TurboGrafx-CD" },
        { "turbografxcd", "NEC TurboGrafx-CD" },
        { "pce", "PC Engine" },
        { "pcengine", "PC Engine" },
        { "pcecd", "PC Engine CD" },
        { "pcenginecd", "PC Engine CD" },
        { "neogeo", "SNK Neo Geo" },
        { "ng", "SNK Neo Geo" },
        { "arcade", "Arcade" },
        { "mame", "Arcade" },
        { "fba", "Arcade" },
        { "amiga", "Commodore Amiga" },
        { "c64", "Commodore 64" },
        { "commodore64", "Commodore 64" },
        { "wsc", "WonderSwan Color" },
        { "wonderswancolor", "WonderSwan Color" },
        { "wswan", "WonderSwan" },
        { "wonderswan", "WonderSwan" },
        { "msx2", "Microsoft MSX2" },
        { "msx", "Microsoft MSX" },
        { "zx", "Sinclair ZX Spectrum" },
        { "zxspectrum", "Sinclair ZX Spectrum" },
        { "spectrum", "Sinclair ZX Spectrum" },
        { "atari7800", "Atari 7800" },
        { "7800", "Atari 7800" },
        { "atari5200", "Atari 5200" },
        { "5200", "Atari 5200" },
        { "atari2600", "Atari 2600" },
        { "2600", "Atari 2600" },
        { "pc", "Windows" },
        { "win", "Windows" },
        { "windows", "Windows" },
        { "dos", "MS-DOS" },
        { "msdos", "MS-DOS" },
        { "android", "Android" },
        { NULL, NULL }
    };
    for (int i = 0; k_map[i].alias; i++) {
        if (strcmp(q, k_map[i].alias) == 0) return k_map[i].plat;
    }
    for (int i = 0; k_map[i].alias; i++) {
        char pn[96]; size_t k = 0;
        for (size_t c = 0; k_map[i].plat[c] && k + 1 < sizeof(pn); c++) {
            unsigned char ch = (unsigned char)k_map[i].plat[c];
            if (isalnum(ch)) pn[k++] = (char)tolower(ch);
        }
        pn[k] = '\0';
        if (strstr(pn, q) || strstr(q, k_map[i].alias)) return k_map[i].plat;
    }
    return NULL;
}
void sgdb_set_platform_override(const char *platform_text, bool active) {
    s_platform_override_active = active;
    if (active && platform_text && platform_text[0]) {
        const char *resolved = sgdb_resolve_platform_fuzzy(platform_text);
        if (resolved) snprintf(s_platform_override, sizeof(s_platform_override), "%s", resolved);
        else snprintf(s_platform_override, sizeof(s_platform_override), "%s", platform_text);
        trim_ws(s_platform_override);
    } else {
        s_platform_override[0] = '\0';
    }
}
static bool lb_html_has_platform(const char *start, const char *end, const char *plat) {
    if (!start || !plat || !plat[0]) return false;
    size_t plen = strlen(plat);
    for (const char *s = start; s < end && *s; s++) {
        if (strncasecmp(s, plat, plen) == 0) return true;
    }
    return false;
}
bool sgdb_download_cart_art(GameEntry *g) {
    if (g && (g->app_type == 39 || g->app_type == 42)) return false;
    if (!g || !g->cover_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    const char *raw_title = s_search_override[0] ? s_search_override
                          : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
    const char *want_plat = (s_platform_override_active && s_platform_override[0])
                          ? s_platform_override
                          : lb_platform_for_apptype(g->app_type);
    char cleaned[256];
    clean_search_title(raw_title, cleaned, sizeof(cleaned));
    if (!cleaned[0]) snprintf(cleaned, sizeof(cleaned), "%s", raw_title);
    char enc[512];
    {
        static const char hex[] = "0123456789ABCDEF";
        size_t j = 0;
        for (size_t i = 0; cleaned[i] && j + 4 < sizeof(enc); i++) {
            unsigned char c = (unsigned char)cleaned[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
                enc[j++] = (char)c;
            } else if (c == ' ') {
                enc[j++] = '%'; enc[j++] = '2'; enc[j++] = '0';
            } else {
                enc[j++] = '%'; enc[j++] = hex[(c >> 4) & 0xF]; enc[j++] = hex[c & 0xF];
            }
        }
        enc[j] = '\0';
    }
    char search_url[768];
    snprintf(search_url, sizeof(search_url), "https://gamesdb.launchbox-app.com/games/results/%s", enc);
    stage("Cartridge Art", 0, 3);
    char *search_html = net_http_get_string(search_url, NULL, NULL);
    if (!search_html) return false;
    char target_slug[128];
    lb_slugify(cleaned, target_slug, sizeof(target_slug));
    char links[16][192];
    int nlinks = 0;
    int scores[16];
    const char *p = search_html;
    while ((p = strstr(p, "href=\"/games/details/")) != NULL && nlinks < 16) {
        p += 6;
        const char *q = strchr(p, '"');
        if (!q) break;
        size_t len = (size_t)(q - p);
        if (len > 15 && len < sizeof(links[0])) {
            char cand[192];
            memcpy(cand, p, len);
            cand[len] = '\0';
            bool dup = false;
            for (int i = 0; i < nlinks; i++) if (strcmp(links[i], cand) == 0) { dup = true; break; }
            if (!dup) {
                const char *dash = strchr(cand + 15, '-');
                const char *slug = dash ? (dash + 1) : cand;
                int sc = 0;
                if (target_slug[0] && strcmp(slug, target_slug) == 0) sc += 100;
                else if (target_slug[0] && strstr(slug, target_slug) != NULL) sc += 40;
                if (want_plat) {
                    const char *card_end = q + 2500;
                    const char *next_a = strstr(q, "href=\"/games/details/");
                    if (next_a && next_a < card_end) card_end = next_a;
                    if (lb_html_has_platform(q, card_end, want_plat)) sc += 200;
                }
                if (strstr(slug, "-recomp") || strstr(slug, "-hack") || strstr(slug, "-beta") || strstr(slug, "-demo")) sc -= 50;
                snprintf(links[nlinks], sizeof(links[nlinks]), "%s", cand);
                scores[nlinks] = sc;
                nlinks++;
            }
        }
        p = q;
    }
    free(search_html);
    if (nlinks == 0) return false;
    for (int i = 0; i < nlinks - 1; i++) {
        for (int j = i + 1; j < nlinks; j++) {
            if (scores[j] > scores[i]) {
                int ts = scores[i]; scores[i] = scores[j]; scores[j] = ts;
                char tmp[192]; memcpy(tmp, links[i], sizeof(tmp)); memcpy(links[i], links[j], sizeof(tmp)); memcpy(links[j], tmp, sizeof(tmp));
            }
        }
    }
    bool prefer_disc = (g->app_type == 2 || g->app_type == 3 || g->app_type == 4 || g->app_type == 39);
    const char *m1 = prefer_disc ? "Disc" : "Cart - Front";
    const char *m2 = prefer_disc ? "Cart - Front" : "Disc";
    char img_file[96] = "";
    char fallback_img[96] = "";
    int max_check = (nlinks < 6) ? nlinks : 6;
    for (int i = 0; i < max_check; i++) {
        if (net_is_cancelled()) return false;
        if (i > 0 && scores[0] >= 200 && scores[i] < 200) break;
        stage("Cartridge Art", 1, 3);
        char det_url[320];
        snprintf(det_url, sizeof(det_url), "https://gamesdb.launchbox-app.com%s", links[i]);
        char *det_html = net_http_get_string(det_url, NULL, NULL);
        if (!det_html) continue;
        bool plat_ok = !want_plat || lb_html_has_platform(det_html, det_html + strlen(det_html), want_plat);
        char found[96] = "";
        bool ok = lb_extract_media_file(det_html, m1, found, sizeof(found)) ||
                  lb_extract_media_file(det_html, m2, found, sizeof(found));
        free(det_html);
        if (ok && found[0]) {
            if (plat_ok) {
                snprintf(img_file, sizeof(img_file), "%s", found);
                break;
            } else if (!fallback_img[0]) {
                snprintf(fallback_img, sizeof(fallback_img), "%s", found);
            }
        }
    }
    if (!img_file[0] && fallback_img[0]) snprintf(img_file, sizeof(img_file), "%s", fallback_img);
    if (!img_file[0]) return false;
    sys_create_dir_recursive(g->cover_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    const char *ext = ".png";
    size_t ilen = strlen(img_file);
    if (ilen > 4 && strncasecmp(img_file + ilen - 4, ".jpg", 4) == 0) ext = ".jpg";
    char stale[512];
    snprintf(stale, sizeof(stale), "%s%s_cart.png", g->cover_path_local, san);
    if (sys_does_file_exist(stale)) { sys_delete_file(stale); async_tex_evict_path(stale); }
    snprintf(stale, sizeof(stale), "%s%s_cart.jpg", g->cover_path_local, san);
    if (sys_does_file_exist(stale)) { sys_delete_file(stale); async_tex_evict_path(stale); }
    char dst[512], img_url[256];
    snprintf(dst, sizeof(dst), "%s%s_cart%s", g->cover_path_local, san, ext);
    snprintf(img_url, sizeof(img_url), "https://images.launchbox-app.com/%s", img_file);
    stage("Cartridge Art", 2, 3);
    if (!net_download_image(img_url, dst)) return false;
    async_tex_evict_path(dst);
    stage("Done", 3, 3);
    return true;
}
static const char *libretro_system_for_apptype(int app_type) {
    switch (app_type) {
        case 1:  return "Sony_-_PlayStation_Vita";
        case 2:  return "Sony_-_PlayStation_Portable";
        case 3:  return "Sony_-_PlayStation";
        case 5:  return "Nintendo_-_Nintendo_64";
        case 6:  return "Nintendo_-_Super_Nintendo_Entertainment_System";
        case 7:  return "Nintendo_-_Nintendo_Entertainment_System";
        case 8:  return "Nintendo_-_Game_Boy_Advance";
        case 9:  return "Nintendo_-_Game_Boy_Color";
        case 10: return "Nintendo_-_Game_Boy";
        case 11: return "Sega_-_Dreamcast";
        case 12: return "Sega_-_Mega-CD_-_Sega_CD";
        case 13: return "Sega_-_32X";
        case 14: return "Sega_-_Mega_Drive_-_Genesis";
        case 15: return "Sega_-_Master_System_-_Mark_III";
        case 16: return "Sega_-_Game_Gear";
        case 17:
        case 19: return "NEC_-_PC_Engine_-_TurboGrafx_16";
        case 18:
        case 20: return "NEC_-_PC_Engine_CD_-_TurboGrafx-CD";
        case 21: return "Commodore_-_Amiga";
        case 22: return "Commodore_-_64";
        case 23: return "Bandai_-_WonderSwan_Color";
        case 24: return "Bandai_-_WonderSwan";
        case 25: return "Microsoft_-_MSX2";
        case 26: return "Microsoft_-_MSX";
        case 27: return "Sinclair_-_ZX_Spectrum";
        case 28: return "Atari_-_7800";
        case 29: return "Atari_-_5200";
        case 30: return "Atari_-_2600";
        case 43: return "Nintendo_-_Nintendo_DS";
        case 47: return "Nintendo_-_Nintendo_3DS";
        default: return NULL;
    }
}
static SceUID s_lr_mtx = -1;
static void lr_lock(void) {
    if (s_lr_mtx < 0) s_lr_mtx = sceKernelCreateMutex("mf_lr_mtx", 0, 0, NULL);
    if (s_lr_mtx >= 0) sceKernelLockMutex(s_lr_mtx, 1, NULL);
}
static void lr_unlock(void) {
    if (s_lr_mtx >= 0) sceKernelUnlockMutex(s_lr_mtx, 1);
}
static bool libretro_idx_is_expired(const char *idx_path) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(idx_path, &st) < 0) return true;
    time_t mtime_t = 0;
    if (sceRtcGetTime_t(&st.st_mtime, &mtime_t) < 0) return false;
    time_t now_t = time(NULL);
    if (now_t <= (time_t)1577836800 || now_t <= mtime_t) return false;
    return (now_t - mtime_t) > (time_t)(30 * 86400);
}
static char *libretro_load_or_fetch_index(int app_type, const char *repo_name, size_t *out_sz) {
    if (out_sz) *out_sz = 0;
    char idx_path[256];
    snprintf(idx_path, sizeof(idx_path), "%s/libretro_%d.idx", MF_CACHE_DIR, app_type);
    lr_lock();
    if (!libretro_idx_is_expired(idx_path)) {
        size_t sz = 0;
        char *cached = (char *)sys_read_file_all(idx_path, &sz);
        if (cached && sz > 16) {
            lr_unlock();
            if (out_sz) *out_sz = sz;
            return cached;
        }
        free(cached);
    }
    char root_url[320];
    snprintf(root_url, sizeof(root_url),
             "https://api.github.com/repos/libretro-thumbnails/%s/git/trees/master", repo_name);
    size_t rlen = 0;
    char *root_json = net_http_get_string(root_url, NULL, &rlen);
    if (!root_json || rlen == 0) {
        free(root_json);
        lr_unlock();
        return NULL;
    }
    char box_url[384] = "";
    const char *p = strstr(root_json, "\"tree\"");
    if (p) p = strchr(p, '[');
    while (p && *p && *p != ']') {
        p = strchr(p, '{');
        if (!p) break;
        p++;
        char item_path[128] = "";
        char item_sha[80] = "";
        while (*p && *p != '}') {
            p = skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p != '"') { p = skip_json_val(p); continue; }
            char k[32];
            p = parse_json_str(p, k, sizeof(k));
            p = skip_ws(p);
            if (*p != ':') break;
            p = skip_ws(p + 1);
            if (strcmp(k, "path") == 0 && *p == '"') p = parse_json_str(p, item_path, sizeof(item_path));
            else if (strcmp(k, "sha") == 0 && *p == '"') p = parse_json_str(p, item_sha, sizeof(item_sha));
            else p = skip_json_val(p);
        }
        if (strcmp(item_path, "Named_Boxarts") == 0 && item_sha[0]) {
            snprintf(box_url, sizeof(box_url),
                     "https://api.github.com/repos/libretro-thumbnails/%s/git/trees/%s",
                     repo_name, item_sha);
            break;
        }
        if (*p == '}') p++;
    }
    free(root_json);
    if (!box_url[0]) {
        lr_unlock();
        return NULL;
    }
    size_t out_len = 0;
    char *out = net_http_get_tree_paths(box_url, &out_len);
    if (out && out_len > 0) {
        sys_create_dir_recursive(MF_CACHE_DIR);
        sys_write_file_all(idx_path, out, out_len);
    }
    lr_unlock();
    if (!out || out_len == 0) {
        free(out);
        return NULL;
    }
    if (out_sz) *out_sz = out_len;
    return out;
}
static bool hexflow_tree_path_for_apptype(int app_type, char *out_path, size_t max_len) {
    if (!out_path || max_len == 0) return false;
    out_path[0] = '\0';
    if (app_type != 3 && app_type < 5) return false;
    const SystemDef *sd = sys_def_by_apptype(app_type);
    if (!sd || !sd->online_cover_url || !sd->online_cover_url[0]) return false;
    static const char *prefix = "https://raw.githubusercontent.com/jimbob4000/hexflow-covers/main/";
    size_t plen = strlen(prefix);
    if (strncmp(sd->online_cover_url, prefix, plen) != 0) return false;
    snprintf(out_path, max_len, "%s", sd->online_cover_url + plen);
    size_t len = strlen(out_path);
    while (len > 0 && out_path[len - 1] == '/') out_path[--len] = '\0';
    return len > 0;
}
static char *hexflow_load_or_fetch_index(int app_type, size_t *out_sz) {
    if (out_sz) *out_sz = 0;
    char tree_sub[160];
    if (!hexflow_tree_path_for_apptype(app_type, tree_sub, sizeof(tree_sub))) return NULL;
    char idx_path[256];
    snprintf(idx_path, sizeof(idx_path), "%s/hexflow_%d.idx", MF_CACHE_DIR, app_type);
    lr_lock();
    if (!libretro_idx_is_expired(idx_path)) {
        size_t sz = 0;
        char *cached = (char *)sys_read_file_all(idx_path, &sz);
        if (cached && sz > 16) {
            lr_unlock();
            if (out_sz) *out_sz = sz;
            return cached;
        }
        free(cached);
    }
    char ref_path[200];
    snprintf(ref_path, sizeof(ref_path), "main:%s", tree_sub);
    char enc_ref[320];
    net_url_encode_segment(ref_path, enc_ref, sizeof(enc_ref));
    char tree_url[512];
    snprintf(tree_url, sizeof(tree_url),
             "https://api.github.com/repos/jimbob4000/hexflow-covers/git/trees/%s", enc_ref);
    size_t out_len = 0;
    char *out = net_http_get_tree_paths(tree_url, &out_len);
    if (out && out_len > 0) {
        sys_create_dir_recursive(MF_CACHE_DIR);
        sys_write_file_all(idx_path, out, out_len);
    }
    lr_unlock();
    if (!out || out_len == 0) {
        free(out);
        return NULL;
    }
    if (out_sz) *out_sz = out_len;
    return out;
}
static int score_libretro_entry(const char *qnorm, int qregion, const char *filename) {
    char stem[320], cleaned[320], cnorm[320];
    snprintf(stem, sizeof(stem), "%s", filename);
    size_t slen = strlen(stem);
    if (slen > 4 && strcasecmp(stem + slen - 4, ".png") == 0) stem[slen - 4] = '\0';
    int cregion = mf_detect_region_tag(stem);
    clean_search_title(stem, cleaned, sizeof(cleaned));
    normalize_title(cleaned, cnorm, sizeof(cnorm));
    if (!cnorm[0] || !qnorm[0]) return 0;
    int score = 0;
    size_t qlen = strlen(qnorm);
    size_t clen = strlen(cnorm);
    if (strcmp(cnorm, qnorm) == 0) {
        score = 100;
    } else if (clen > qlen && memcmp(cnorm, qnorm, qlen) == 0 && cnorm[qlen] == ' ') {
        if (starts_with_sequel_num(cnorm + qlen + 1)) return 0;
        score = 88;
    } else {
        int qwords = count_words(qnorm);
        int matched = 0;
        const char *p = qnorm;
        while (*p) {
            while (*p == ' ') p++;
            if (!*p) break;
            const char *end = p;
            while (*end && *end != ' ') end++;
            if (contains_whole_word(cnorm, p, (size_t)(end - p))) matched++;
            p = end;
        }
        if (qwords > 0 && matched == qwords) score = 78;
        else if (qwords >= 2 && matched * 10 >= qwords * 7) score = 62;
        else return 0;
    }
    if (qregion > 0 && cregion == qregion) score += 14;
    else if (qregion == 0 && cregion == 2) score += 6;
    else if (qregion == 0 && cregion == 3) score += 4;
    if (strstr(filename, "(Beta)") || strstr(filename, "(Proto)") || strstr(filename, "(Demo)")) score -= 25;
    return score;
}
static int hexflow_match_index(int app_type, const char *query, const char *game_path,
                               char out_fn[][320], int max_out) {
    if (!query || !query[0] || !out_fn || max_out <= 0) return 0;
    size_t idx_sz = 0;
    char *idx = hexflow_load_or_fetch_index(app_type, &idx_sz);
    if (!idx || idx_sz == 0) {
        free(idx);
        return 0;
    }
    char cleaned[256], qnorm[256];
    clean_search_title(query, cleaned, sizeof(cleaned));
    normalize_title(cleaned, qnorm, sizeof(qnorm));
    int qregion = mf_detect_region_tag(query);
    if (qregion == 0 && game_path && game_path[0]) qregion = mf_detect_region_tag(game_path);
    char arcade_stem[128] = "";
    if ((app_type == 34 || app_type == 35 || app_type == 36 || app_type == 37) && game_path && game_path[0]) {
        const char *slash = strrchr(game_path, '/');
        const char *base = slash ? (slash + 1) : game_path;
        snprintf(arcade_stem, sizeof(arcade_stem), "%s", base);
        char *dot = strrchr(arcade_stem, '.');
        if (dot) *dot = '\0';
    }
    int cap = (max_out > 6) ? 6 : max_out;
    int top_sc[6] = { 0 };
    int top_n = 0;
    for (int i = 0; i < cap; i++) out_fn[i][0] = '\0';
    char *line = idx;
    while (line && *line) {
        char *eol = strchr(line, '\n');
        if (eol) *eol = '\0';
        if (line[0]) {
            bool skip = false;
            if (app_type == 3) {
                size_t ll = strlen(line);
                if (ll == 13 && strncasecmp(line + 9, ".png", 4) == 0) {
                    char stem[16];
                    memcpy(stem, line, 9);
                    stem[9] = '\0';
                    if (is_official_ps_title_id(stem)) skip = true;
                }
            }
            if (!skip) {
                int sc = 0;
                if (arcade_stem[0]) {
                    size_t sl = strlen(arcade_stem);
                    size_t ll = strlen(line);
                    if (ll == sl + 4 && strncasecmp(line, arcade_stem, sl) == 0 &&
                        strcasecmp(line + sl, ".png") == 0) {
                        sc = 200;
                    }
                }
                if (sc == 0) sc = score_libretro_entry(qnorm, qregion, line);
                if (sc >= 55) {
                    int pos = -1;
                    if (top_n < cap) pos = top_n++;
                    else if (sc > top_sc[cap - 1]) pos = cap - 1;
                    if (pos >= 0) {
                        top_sc[pos] = sc;
                        snprintf(out_fn[pos], 320, "%s", line);
                        for (int k = pos; k > 0 && top_sc[k] > top_sc[k - 1]; k--) {
                            int ts = top_sc[k]; top_sc[k] = top_sc[k - 1]; top_sc[k - 1] = ts;
                            char tf[320];
                            memcpy(tf, out_fn[k], sizeof(tf));
                            memcpy(out_fn[k], out_fn[k - 1], sizeof(tf));
                            memcpy(out_fn[k - 1], tf, sizeof(tf));
                        }
                    }
                }
            }
        }
        if (!eol) break;
        line = eol + 1;
    }
    free(idx);
    return top_n;
}
bool sgdb_download_libretro_cover(GameEntry *g) {
    if (!g || !g->cover_path_local[0]) return false;
    if (g->app_type == 39 || g->app_type == 42) return false;
    if (!net_is_wifi_enabled()) return false;
    const char *sys_name = libretro_system_for_apptype(g->app_type);
    if (!sys_name) return false;
    stage("Libretro Index", 0, 2);
    size_t idx_sz = 0;
    char *idx = libretro_load_or_fetch_index(g->app_type, sys_name, &idx_sz);
    if (!idx || idx_sz == 0) { free(idx); return false; }
    const char *raw = s_search_override[0] ? s_search_override
                    : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
    char cleaned[256], qnorm[256];
    clean_search_title(raw, cleaned, sizeof(cleaned));
    normalize_title(cleaned, qnorm, sizeof(qnorm));
    int qregion = mf_detect_region_tag(raw);
    if (qregion == 0) qregion = mf_detect_region_tag(g->game_path);
    int best_score = 0;
    char best_file[320] = "";
    char *line = idx;
    while (line && *line) {
        char *eol = strchr(line, '\n');
        if (eol) *eol = '\0';
        if (line[0]) {
            int sc = score_libretro_entry(qnorm, qregion, line);
            if (sc > best_score) {
                best_score = sc;
                snprintf(best_file, sizeof(best_file), "%s", line);
            }
        }
        if (!eol) break;
        line = eol + 1;
    }
    free(idx);
    if (best_score < 62 || !best_file[0]) return false;
    char enc_file[512];
    net_url_encode_segment(best_file, enc_file, sizeof(enc_file));
    char url[1024];
    snprintf(url, sizeof(url),
             "https://raw.githubusercontent.com/libretro-thumbnails/%s/master/Named_Boxarts/%s",
             sys_name, enc_file);
    sys_create_dir_recursive(g->cover_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    char dst[512];
    snprintf(dst, sizeof(dst), "%s%s_libretro.png", g->cover_path_local, san);
    stage("Libretro Cover", 1, 2);
    if (!net_download_image(url, dst)) return false;
    if (!game_has_local_dl_cover_path(g)) snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
    g->has_cover = true;
    async_tex_evict_path(dst);
    stage("Done", 2, 2);
    return true;
}
static bool lb_download_media_variant(GameEntry *g, const char *m1, const char *m2, const char *suffix, bool set_icon_if_empty) {
    if (g && (g->app_type == 39 || g->app_type == 42)) return false;
    if (!g || !g->cover_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    const char *raw_title = s_search_override[0] ? s_search_override
                          : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
    const char *want_plat = (s_platform_override_active && s_platform_override[0])
                          ? s_platform_override
                          : lb_platform_for_apptype(g->app_type);
    char cleaned[256];
    clean_search_title(raw_title, cleaned, sizeof(cleaned));
    if (!cleaned[0]) snprintf(cleaned, sizeof(cleaned), "%s", raw_title);
    char search_html_buf_folded[256];
    mf_fold_accents_utf8(cleaned, search_html_buf_folded, sizeof(search_html_buf_folded));
    char *search_html = NULL;
    for (int pass = 0; pass < 2 && !search_html; pass++) {
        const char *qstr = (pass == 0) ? cleaned : search_html_buf_folded;
        if (pass == 1 && strcmp(qstr, cleaned) == 0) break;
        char enc[512];
        net_url_encode_segment(qstr, enc, sizeof(enc));
        char search_url[768];
        snprintf(search_url, sizeof(search_url), "https://gamesdb.launchbox-app.com/games/results/%s", enc);
        search_html = net_http_get_string(search_url, NULL, NULL);
    }
    if (!search_html) return false;
    char target_slug[128];
    lb_slugify(search_html_buf_folded, target_slug, sizeof(target_slug));
    char links[12][192];
    int scores[12];
    int nlinks = 0;
    const char *p = search_html;
    while ((p = strstr(p, "href=\"/games/details/")) != NULL && nlinks < 12) {
        p += 6;
        const char *q = strchr(p, '"');
        if (!q) break;
        size_t len = (size_t)(q - p);
        if (len > 15 && len < sizeof(links[0])) {
            char cand[192];
            memcpy(cand, p, len);
            cand[len] = '\0';
            bool dup = false;
            for (int i = 0; i < nlinks; i++) if (strcmp(links[i], cand) == 0) { dup = true; break; }
            if (!dup) {
                const char *dash = strchr(cand + 15, '-');
                const char *slug = dash ? (dash + 1) : cand;
                int sc = 0;
                if (target_slug[0] && strcmp(slug, target_slug) == 0) sc += 100;
                else if (target_slug[0] && strstr(slug, target_slug) != NULL) sc += 40;
                if (want_plat) {
                    const char *card_end = q + 2500;
                    const char *next_a = strstr(q, "href=\"/games/details/");
                    if (next_a && next_a < card_end) card_end = next_a;
                    if (lb_html_has_platform(q, card_end, want_plat)) sc += 200;
                }
                if (strstr(slug, "-recomp") || strstr(slug, "-hack") || strstr(slug, "-beta") || strstr(slug, "-demo")) sc -= 50;
                snprintf(links[nlinks], sizeof(links[nlinks]), "%s", cand);
                scores[nlinks] = sc;
                nlinks++;
            }
        }
        p = q;
    }
    free(search_html);
    if (nlinks == 0) return false;
    for (int i = 0; i < nlinks - 1; i++) {
        for (int j = i + 1; j < nlinks; j++) {
            if (scores[j] > scores[i]) {
                int ts = scores[i]; scores[i] = scores[j]; scores[j] = ts;
                char tmp[192]; memcpy(tmp, links[i], sizeof(tmp)); memcpy(links[i], links[j], sizeof(tmp)); memcpy(links[j], tmp, sizeof(tmp));
            }
        }
    }
    char img_file[96] = "";
    char fallback_img[96] = "";
    int max_check = (nlinks < 5) ? nlinks : 5;
    for (int i = 0; i < max_check; i++) {
        if (net_is_cancelled()) return false;
        if (i > 0 && scores[0] >= 200 && scores[i] < 200) break;
        char det_url[320];
        snprintf(det_url, sizeof(det_url), "https://gamesdb.launchbox-app.com%s", links[i]);
        char *det_html = net_http_get_string(det_url, NULL, NULL);
        if (!det_html) continue;
        bool plat_ok = !want_plat || lb_html_has_platform(det_html, det_html + strlen(det_html), want_plat);
        char found[96] = "";
        bool ok = lb_extract_media_file(det_html, m1, found, sizeof(found)) ||
                  (m2 && lb_extract_media_file(det_html, m2, found, sizeof(found)));
        free(det_html);
        if (ok && found[0]) {
            if (plat_ok) { snprintf(img_file, sizeof(img_file), "%s", found); break; }
            else if (!fallback_img[0]) snprintf(fallback_img, sizeof(fallback_img), "%s", found);
        }
    }
    if (!img_file[0] && fallback_img[0]) snprintf(img_file, sizeof(img_file), "%s", fallback_img);
    if (!img_file[0]) return false;
    sys_create_dir_recursive(g->cover_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    const char *ext = ".png";
    size_t ilen = strlen(img_file);
    if (ilen > 4 && strncasecmp(img_file + ilen - 4, ".jpg", 4) == 0) ext = ".jpg";
    char dst[512], img_url[256];
    snprintf(dst, sizeof(dst), "%s%s%s%s", g->cover_path_local, san, suffix, ext);
    snprintf(img_url, sizeof(img_url), "https://images.launchbox-app.com/%s", img_file);
    if (!net_download_image(img_url, dst)) return false;
    if (set_icon_if_empty && !game_has_local_dl_cover_path(g)) {
        snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
        g->has_cover = true;
    }
    async_tex_evict_path(dst);
    return true;
}
bool sgdb_download_launchbox_cover(GameEntry *g) {
    stage("LaunchBox Cover", 0, 1);
    bool ok = lb_download_media_variant(g, "Box - Front", "Box - Front - Reconstructed", "_lb", true);
    if (ok) stage("Done", 1, 1);
    return ok;
}
bool sgdb_download_sources_for_game(GameEntry *g, int mode, int source_mask, bool has_key,
                                    bool redownload, bool cart_replace, int *out_sources_hit) {
    if (out_sources_hit) *out_sources_hit = 0;
    if (!g || g->app_type == 39 || g->app_type == 42) return false;
    if (source_mask <= 0) source_mask = ART_DL_DEFAULT;
    int hit = 0;
    bool want_cov = (mode == 0 || mode == 1 || mode == 5);
    bool want_bg  = (mode == 0 || mode == 2 || mode == 5);
    bool want_logo = (mode == 0 || mode == 3 || mode == 5);
    bool want_cart = (mode == 0 || mode == 6);
    if ((source_mask & ART_DL_SGDB) && has_key && !net_is_cancelled()) {
        if (sgdb_download_all_ex(g, want_cov, want_bg, want_logo, false)) hit |= ART_DL_SGDB;
        else if (net_was_rate_limited()) { if (out_sources_hit) *out_sources_hit = hit; return hit != 0; }
    }
    if ((source_mask & ART_DL_HEXFLOW) && !net_is_cancelled()) {
        bool ok_h = false;
        if (want_cov && sgdb_download_fallback_cover(g)) ok_h = true;
        if (want_bg && !net_is_cancelled() && sgdb_download_fallback_bg(g)) ok_h = true;
        if (ok_h) hit |= ART_DL_HEXFLOW;
    }
    if ((source_mask & ART_DL_LIBRETRO) && want_cov && !net_is_cancelled()) {
        if (sgdb_download_libretro_cover(g)) hit |= ART_DL_LIBRETRO;
        else if (net_was_rate_limited()) { if (out_sources_hit) *out_sources_hit = hit; return hit != 0; }
    }
    if ((source_mask & ART_DL_LAUNCHBOX) && !net_is_cancelled()) {
        bool ok_lb = false;
        if (want_cov && sgdb_download_launchbox_cover(g)) ok_lb = true;
        if (want_cart && cart_replace && !net_is_cancelled()) {
            if (sgdb_download_cart_art(g)) ok_lb = true;
        }
        if (ok_lb) hit |= ART_DL_LAUNCHBOX;
    }
    if (out_sources_hit) *out_sources_hit = hit;
    return hit != 0;
}
typedef struct {
    SgdbGameCandidate cand;
    int score;
} SgdbScoredGame;
int sgdb_search_game_candidates(const char *term, int app_type, SgdbGameCandidate *out, int max_out) {
    if (!term || !term[0] || !out || max_out <= 0) return 0;
    char api_key[160];
    if (!sgdb_get_api_key(api_key, sizeof(api_key))) return 0;
    int min_yr = 0, max_yr = 0;
    bool is_retro = false;
    int era_type = s_platform_override_active ? -1 : app_type;
    apptype_era_window(era_type, &min_yr, &max_yr, &is_retro);
    char cleaned[256];
    clean_search_title(term, cleaned, sizeof(cleaned));
    if (!cleaned[0]) snprintf(cleaned, sizeof(cleaned), "%s", term);
    char folded[256];
    mf_fold_accents_utf8(cleaned, folded, sizeof(folded));
    char *json = NULL;
    const char *used_q = cleaned;
    for (int pass = 0; pass < 2; pass++) {
        const char *qtry = (pass == 0) ? cleaned : folded;
        if (pass == 1 && strcmp(qtry, cleaned) == 0) break;
        char enc[512];
        net_url_encode_segment(qtry, enc, sizeof(enc));
        char url[768];
        snprintf(url, sizeof(url), "https://www.steamgriddb.com/api/v2/search/autocomplete/%s", enc);
        json = net_http_get_string(url, api_key, NULL);
        if (json && find_data_array(json)) {
            const char *chk = skip_ws(find_data_array(json));
            if (*chk == '{') {
                used_q = qtry;
                break;
            }
        }
        free(json);
        json = NULL;
    }
    if (!json) return 0;
    char qnorm[256], qbase[256];
    normalize_title(used_q, qnorm, sizeof(qnorm));
    strip_edition_suffixes(qnorm, qbase, sizeof(qbase));
    SgdbScoredGame tmp[32];
    int n = 0;
    const char *p = find_data_array(json);
    while (p && n < 32) {
        p = skip_ws(p);
        if (!*p || *p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') break;
        p++;
        int cur_id = 0;
        bool cur_verified = false;
        bool cur_is_steam = false;
        long long cur_rel = 0;
        char cur_name[256] = "";
        while (*p) {
            p = skip_ws(p);
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            if (*p != '"') { p = skip_json_val(p); continue; }
            char key[64];
            p = parse_json_str(p, key, sizeof(key));
            p = skip_ws(p);
            if (*p != ':') break;
            p = skip_ws(p + 1);
            if (strcmp(key, "id") == 0) {
                cur_id = atoi(p);
                p = skip_json_val(p);
            } else if (strcmp(key, "verified") == 0) {
                cur_verified = (strncmp(p, "true", 4) == 0);
                p = skip_json_val(p);
            } else if (strcmp(key, "release_date") == 0) {
                cur_rel = strtoll(p, NULL, 10);
                p = skip_json_val(p);
            } else if (strcmp(key, "types") == 0 && *p == '[') {
                const char *arr_end = skip_json_val(p);
                for (const char *s = p; s + 7 < arr_end; s++) {
                    if (strncmp(s, "\"steam\"", 7) == 0) { cur_is_steam = true; break; }
                }
                p = arr_end;
            } else if (strcmp(key, "name") == 0 && *p == '"') {
                p = parse_json_str(p, cur_name, sizeof(cur_name));
            } else {
                p = skip_json_val(p);
            }
        }
        if (cur_id > 0 && cur_name[0]) {
            bool dup = false;
            for (int k = 0; k < n; k++) if (tmp[k].cand.id == cur_id) { dup = true; break; }
            if (!dup) {
                int yr = (cur_rel > 0) ? (1970 + (int)(cur_rel / 31557600LL)) : extract_title_year(cur_name);
                int sc = score_sgdb_candidate(qnorm, qbase, cur_name, false, cur_verified, is_retro);
                if (min_yr > 0 && yr > 0) {
                    if (yr >= min_yr && yr <= max_yr) sc += 12;
                    else if (yr > max_yr + 2) sc -= 6;
                }
                if (is_retro && cur_is_steam) sc -= 4;
                tmp[n].cand.id = cur_id;
                snprintf(tmp[n].cand.name, sizeof(tmp[n].cand.name), "%s", cur_name);
                tmp[n].cand.year = yr;
                tmp[n].cand.verified = cur_verified;
                tmp[n].score = sc;
                n++;
            }
        }
    }
    free(json);
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n; j++) {
            if (tmp[j].score > tmp[i].score) {
                SgdbScoredGame sw = tmp[i];
                tmp[i] = tmp[j];
                tmp[j] = sw;
            }
        }
    }
    int copy_n = n < max_out ? n : max_out;
    for (int i = 0; i < copy_n; i++) out[i] = tmp[i].cand;
    return copy_n;
}
static int collect_sgdb_endpoint_candidates(const char *endpoint_url, const char *api_key,
                                            ArtCandidateKind kind, bool prefer_official,
                                            int max_items, int default_checked_n,
                                            ArtCandidate *out, int out_cap) {
    if (!endpoint_url || !api_key || max_items <= 0 || out_cap <= 0) return 0;
    char *json = net_http_get_string(endpoint_url, api_key, NULL);
    if (!json) return 0;
    ArtCandidate pri[16];
    ArtCandidate rest[16];
    int n_pri = 0, n_rest = 0;
    int lim = max_items < 16 ? max_items : 16;
    const char *p = find_data_array(json);
    while (p && (n_pri + n_rest) < lim * 2) {
        p = skip_ws(p);
        if (!*p || *p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') break;
        p++;
        char item_url[512] = "";
        char item_thumb[512] = "";
        char item_mime[64] = "";
        char item_style[64] = "";
        int w = 0, h = 0;
        while (*p) {
            p = skip_ws(p);
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            if (*p != '"') { p = skip_json_val(p); continue; }
            char key[64];
            p = parse_json_str(p, key, sizeof(key));
            p = skip_ws(p);
            if (*p != ':') break;
            p = skip_ws(p + 1);
            if (strcmp(key, "url") == 0 && *p == '"') p = parse_json_str(p, item_url, sizeof(item_url));
            else if (strcmp(key, "thumb") == 0 && *p == '"') p = parse_json_str(p, item_thumb, sizeof(item_thumb));
            else if (strcmp(key, "mime") == 0 && *p == '"') p = parse_json_str(p, item_mime, sizeof(item_mime));
            else if (strcmp(key, "style") == 0 && *p == '"') p = parse_json_str(p, item_style, sizeof(item_style));
            else if (strcmp(key, "width") == 0) { w = atoi(p); p = skip_json_val(p); }
            else if (strcmp(key, "height") == 0) { h = atoi(p); p = skip_json_val(p); }
            else p = skip_json_val(p);
        }
        bool is_png = (strcmp(item_mime, "image/png") == 0);
        bool is_jpg = (strcmp(item_mime, "image/jpeg") == 0 || strcmp(item_mime, "image/jpg") == 0);
        if (kind == ART_KIND_LOGO) {
            if (item_mime[0] && !is_png) continue;
        } else {
            if (item_mime[0] && !is_png && !is_jpg) continue;
        }
        const char *turl = item_thumb[0] ? item_thumb : item_url;
        if (!turl[0]) continue;
        const char *furl = turl;
        if (kind == ART_KIND_BG || kind == ART_KIND_WIDE) {
            if (item_url[0] && w > 0 && w <= 1920 && h > 0 && h <= 1080) furl = item_url;
        } else if (kind == ART_KIND_LOGO) {
            size_t tl = strlen(turl);
            if (tl >= 4 && strcasecmp(turl + tl - 4, ".png") == 0) furl = turl;
            else if (item_url[0]) furl = item_url;
        }
        ArtCandidate c;
        memset(&c, 0, sizeof(c));
        c.kind = kind;
        c.source_bit = ART_DL_SGDB;
        c.width = w;
        c.height = h;
        snprintf(c.thumb_url, sizeof(c.thumb_url), "%s", turl);
        snprintf(c.full_url, sizeof(c.full_url), "%s", furl);
        if (strcmp(item_style, "official") == 0) {
            snprintf(c.label, sizeof(c.label), "SGDB Official");
        } else if (w > 0 && h > 0) {
            snprintf(c.label, sizeof(c.label), "SGDB %dx%d", w, h);
        } else if (kind == ART_KIND_WIDE) {
            snprintf(c.label, sizeof(c.label), "SGDB Wide");
        } else {
            snprintf(c.label, sizeof(c.label), "SGDB");
        }
        bool is_pri = prefer_official ? (strcmp(item_style, "official") == 0)
                                      : (item_style[0] == '\0' || strcmp(item_style, "alternate") == 0);
        if (is_pri && n_pri < lim) pri[n_pri++] = c;
        else if (n_rest < lim) rest[n_rest++] = c;
    }
    free(json);
    int added = 0;
    for (int pass = 0; pass < 2 && added < max_items && added < out_cap; pass++) {
        ArtCandidate *arr = (pass == 0) ? pri : rest;
        int cnt = (pass == 0) ? n_pri : n_rest;
        for (int i = 0; i < cnt && added < max_items && added < out_cap; i++) {
            bool dup = false;
            for (int k = 0; k < added; k++) {
                if (strcmp(out[k].thumb_url, arr[i].thumb_url) == 0) { dup = true; break; }
            }
            if (dup) continue;
            arr[i].checked = (added < default_checked_n);
            out[added++] = arr[i];
        }
    }
    return added;
}
static int lb_collect_media_urls(const GameEntry *g, const char *search_term,
                                 bool want_cov, char *out_cov_url, size_t cov_sz,
                                 bool want_cart, const char *c1, const char *c2,
                                 char out_cart_urls[][256], int max_cart) {
    if (out_cov_url && cov_sz > 0) out_cov_url[0] = '\0';
    if (!g || g->app_type == 39 || g->app_type == 42 || (!want_cov && !want_cart)) return 0;
    const char *raw_title = (search_term && search_term[0]) ? search_term
                          : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
    const char *want_plat = (s_platform_override_active && s_platform_override[0])
                          ? s_platform_override
                          : lb_platform_for_apptype(g->app_type);
    char cleaned[256], folded[256];
    clean_search_title(raw_title, cleaned, sizeof(cleaned));
    if (!cleaned[0]) snprintf(cleaned, sizeof(cleaned), "%s", raw_title);
    mf_fold_accents_utf8(cleaned, folded, sizeof(folded));
    char *search_html = NULL;
    for (int pass = 0; pass < 2 && !search_html; pass++) {
        const char *qstr = (pass == 0) ? cleaned : folded;
        if (pass == 1 && strcmp(qstr, cleaned) == 0) break;
        char enc[512];
        net_url_encode_segment(qstr, enc, sizeof(enc));
        char search_url[768];
        snprintf(search_url, sizeof(search_url), "https://gamesdb.launchbox-app.com/games/results/%s", enc);
        search_html = net_http_get_string(search_url, NULL, NULL);
    }
    if (!search_html) return 0;
    char target_slug[128];
    lb_slugify(folded, target_slug, sizeof(target_slug));
    char links[12][192];
    int scores[12];
    int nlinks = 0;
    const char *p = search_html;
    while ((p = strstr(p, "href=\"/games/details/")) != NULL && nlinks < 12) {
        p += 6;
        const char *q = strchr(p, '"');
        if (!q) break;
        size_t len = (size_t)(q - p);
        if (len > 15 && len < sizeof(links[0])) {
            char cand[192];
            memcpy(cand, p, len);
            cand[len] = '\0';
            bool dup = false;
            for (int i = 0; i < nlinks; i++) if (strcmp(links[i], cand) == 0) { dup = true; break; }
            if (!dup) {
                const char *dash = strchr(cand + 15, '-');
                const char *slug = dash ? (dash + 1) : cand;
                int sc = 0;
                if (target_slug[0] && strcmp(slug, target_slug) == 0) sc += 100;
                else if (target_slug[0] && strstr(slug, target_slug) != NULL) sc += 40;
                if (want_plat) {
                    const char *card_end = q + 2500;
                    const char *next_a = strstr(q, "href=\"/games/details/");
                    if (next_a && next_a < card_end) card_end = next_a;
                    if (lb_html_has_platform(q, card_end, want_plat)) sc += 200;
                }
                if (strstr(slug, "-recomp") || strstr(slug, "-hack") || strstr(slug, "-beta") || strstr(slug, "-demo")) sc -= 50;
                snprintf(links[nlinks], sizeof(links[nlinks]), "%s", cand);
                scores[nlinks] = sc;
                nlinks++;
            }
        }
        p = q;
    }
    free(search_html);
    if (nlinks == 0) return 0;
    for (int i = 0; i < nlinks - 1; i++) {
        for (int j = i + 1; j < nlinks; j++) {
            if (scores[j] > scores[i]) {
                int ts = scores[i]; scores[i] = scores[j]; scores[j] = ts;
                char tmp[192]; memcpy(tmp, links[i], sizeof(tmp)); memcpy(links[i], links[j], sizeof(tmp)); memcpy(links[j], tmp, sizeof(tmp));
            }
        }
    }
    char cov_file[96] = "", cov_fb[96] = "";
    int n_cart = 0;
    char cart_fb[4][96];
    int n_cart_fb = 0;
    memset(cart_fb, 0, sizeof(cart_fb));
    int max_check = (nlinks < 5) ? nlinks : 5;
    for (int i = 0; i < max_check; i++) {
        if (net_is_cancelled()) break;
        if (i > 0 && scores[0] >= 200 && scores[i] < 200) break;
        bool need_cov = want_cov && !cov_file[0];
        bool need_cart = want_cart && (n_cart < max_cart);
        if (!need_cov && !need_cart) break;
        char det_url[320];
        snprintf(det_url, sizeof(det_url), "https://gamesdb.launchbox-app.com%s", links[i]);
        char *det_html = net_http_get_string(det_url, NULL, NULL);
        if (!det_html) continue;
        bool plat_ok = !want_plat || lb_html_has_platform(det_html, det_html + strlen(det_html), want_plat);
        if (need_cov) {
            char found[96] = "";
            bool ok = lb_extract_media_file(det_html, "Box - Front", found, sizeof(found)) ||
                      lb_extract_media_file(det_html, "Box - Front - Reconstructed", found, sizeof(found));
            if (ok && found[0]) {
                if (plat_ok) snprintf(cov_file, sizeof(cov_file), "%s", found);
                else if (!cov_fb[0]) snprintf(cov_fb, sizeof(cov_fb), "%s", found);
            }
        }
        if (need_cart) {
            char found[96] = "";
            bool ok = lb_extract_media_file(det_html, c1, found, sizeof(found)) ||
                      (c2 && lb_extract_media_file(det_html, c2, found, sizeof(found)));
            if (ok && found[0]) {
                char full[256];
                snprintf(full, sizeof(full), "https://images.launchbox-app.com/%s", found);
                if (plat_ok) {
                    bool dup = false;
                    for (int k = 0; k < n_cart; k++) if (strcmp(out_cart_urls[k], full) == 0) { dup = true; break; }
                    if (!dup && n_cart < max_cart) snprintf(out_cart_urls[n_cart++], 256, "%s", full);
                } else if (n_cart_fb < 4) {
                    snprintf(cart_fb[n_cart_fb++], 96, "%s", found);
                }
            }
        }
        free(det_html);
    }
    if (want_cov && out_cov_url && cov_sz > 0) {
        if (!cov_file[0] && cov_fb[0]) snprintf(cov_file, sizeof(cov_file), "%s", cov_fb);
        if (cov_file[0]) snprintf(out_cov_url, cov_sz, "https://images.launchbox-app.com/%s", cov_file);
    }
    if (want_cart && n_cart == 0 && n_cart_fb > 0) {
        for (int i = 0; i < n_cart_fb && n_cart < max_cart; i++) {
            snprintf(out_cart_urls[n_cart++], 256, "https://images.launchbox-app.com/%s", cart_fb[i]);
        }
    }
    return n_cart;
}

typedef struct {
    const GameEntry *g;
    int sgdb_game_id;
    int mode;
    int source_mask;
    bool want_cov;
    bool want_wide;
    bool want_bg;
    bool want_logo;
    bool want_cart;
    bool want_lb_cov;
    bool has_key;
    char api_key[160];
    char search_term[160];
    ArtCandidate sgdb_cov[10];
    int n_sgdb_cov;
    ArtCandidate sgdb_wide[10];
    int n_sgdb_wide;
    ArtCandidate sgdb_bg[10];
    int n_sgdb_bg;
    ArtCandidate sgdb_logo[8];
    int n_sgdb_logo;
    ArtCandidate lb_cov[1];
    int n_lb_cov;
    ArtCandidate lb_cart[4];
    int n_lb_cart;
} CollectCtx;

static int collect_cov_worker(SceSize args, void *argp) {
    (void)args;
    CollectCtx *ctx = *(CollectCtx **)argp;
    if (net_is_cancelled()) return 0;
    char url[512];
    snprintf(url, sizeof(url),
             "https://www.steamgriddb.com/api/v2/grids/game/%d?dimensions=600x900&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
             ctx->sgdb_game_id);
    int got = collect_sgdb_endpoint_candidates(url, ctx->api_key, ART_KIND_COVER, false, 10, 1,
                                               ctx->sgdb_cov, 10);
    if (got == 0 && !net_is_cancelled()) {
        snprintf(url, sizeof(url),
                 "https://www.steamgriddb.com/api/v2/grids/game/%d?types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
                 ctx->sgdb_game_id);
        got = collect_sgdb_endpoint_candidates(url, ctx->api_key, ART_KIND_COVER, false, 10, 1,
                                               ctx->sgdb_cov, 10);
    }
    ctx->n_sgdb_cov = got;
    return 0;
}
static int collect_wide_worker(SceSize args, void *argp) {
    (void)args;
    CollectCtx *ctx = *(CollectCtx **)argp;
    if (net_is_cancelled()) return 0;
    char url[512];
    snprintf(url, sizeof(url),
             "https://www.steamgriddb.com/api/v2/grids/game/%d?dimensions=920x430&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
             ctx->sgdb_game_id);
    int def_n = (ctx->mode == 4) ? 3 : 1;
    ctx->n_sgdb_wide = collect_sgdb_endpoint_candidates(url, ctx->api_key, ART_KIND_WIDE, false, 10, def_n,
                                                        ctx->sgdb_wide, 10);
    return 0;
}
static int collect_bg_worker(SceSize args, void *argp) {
    (void)args;
    CollectCtx *ctx = *(CollectCtx **)argp;
    if (net_is_cancelled()) return 0;
    char url[512];
    snprintf(url, sizeof(url),
             "https://www.steamgriddb.com/api/v2/heroes/game/%d?types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
             ctx->sgdb_game_id);
    int def_n = (ctx->mode == 4) ? 3 : 1;
    ctx->n_sgdb_bg = collect_sgdb_endpoint_candidates(url, ctx->api_key, ART_KIND_BG, false, 10, def_n,
                                                      ctx->sgdb_bg, 10);
    return 0;
}
static int collect_logo_worker(SceSize args, void *argp) {
    (void)args;
    CollectCtx *ctx = *(CollectCtx **)argp;
    if (net_is_cancelled()) return 0;
    char url[512];
    snprintf(url, sizeof(url),
             "https://www.steamgriddb.com/api/v2/logos/game/%d?types=static&mimes=image/png&nsfw=false&humor=false",
             ctx->sgdb_game_id);
    ctx->n_sgdb_logo = collect_sgdb_endpoint_candidates(url, ctx->api_key, ART_KIND_LOGO, true, 8, 1,
                                                        ctx->sgdb_logo, 8);
    return 0;
}
static int collect_lb_worker(SceSize args, void *argp) {
    (void)args;
    CollectCtx *ctx = *(CollectCtx **)argp;
    if (net_is_cancelled()) return 0;
    bool prefer_disc = (ctx->g->app_type == 2 || ctx->g->app_type == 3 || ctx->g->app_type == 4 || ctx->g->app_type == 39);
    const char *m1 = prefer_disc ? "Disc" : "Cart - Front";
    const char *m2 = prefer_disc ? "Cart - Front" : "Disc";
    char cov_url[256] = "";
    char cart_urls[4][256];
    memset(cart_urls, 0, sizeof(cart_urls));
    int n_cart = lb_collect_media_urls(ctx->g, ctx->search_term,
                                       ctx->want_lb_cov, cov_url, sizeof(cov_url),
                                       ctx->want_cart, m1, m2, cart_urls, 4);
    if (ctx->want_lb_cov && cov_url[0]) {
        ArtCandidate c;
        memset(&c, 0, sizeof(c));
        c.kind = ART_KIND_COVER;
        c.source_bit = ART_DL_LAUNCHBOX;
        snprintf(c.label, sizeof(c.label), "LaunchBox");
        snprintf(c.thumb_url, sizeof(c.thumb_url), "%s", cov_url);
        snprintf(c.full_url, sizeof(c.full_url), "%s", cov_url);
        c.checked = true;
        ctx->lb_cov[0] = c;
        ctx->n_lb_cov = 1;
    }
    if (ctx->want_cart && n_cart > 0) {
        const char *lbl = prefer_disc ? "LaunchBox Disc" : "LaunchBox Cart";
        for (int i = 0; i < n_cart && i < 4; i++) {
            ArtCandidate c;
            memset(&c, 0, sizeof(c));
            c.kind = ART_KIND_CART;
            c.source_bit = ART_DL_LAUNCHBOX;
            snprintf(c.label, sizeof(c.label), "%s", lbl);
            snprintf(c.thumb_url, sizeof(c.thumb_url), "%s", cart_urls[i]);
            snprintf(c.full_url, sizeof(c.full_url), "%s", cart_urls[i]);
            c.checked = (i == 0);
            ctx->lb_cart[ctx->n_lb_cart++] = c;
        }
    }
    return 0;
}

static SceUID spawn_collect_worker(const char *name, SceKernelThreadEntry entry, CollectCtx *ctx) {
    SceUID th = sceKernelCreateThread(name, entry, 0x10000108, 0x20000, 0, 0x00070000, NULL);
    if (th >= 0) {
        CollectCtx *arg = ctx;
        if (sceKernelStartThread(th, sizeof(arg), &arg) < 0) {
            sceKernelDeleteThread(th);
            return -1;
        }
    }
    return th;
}

int sgdb_collect_art_candidates(const GameEntry *g, int sgdb_game_id, int mode, int source_mask,
                                bool include_cart, const char *search_term, ArtCandidate *out, int max_out) {
    if (!g || !out || max_out <= 0) return 0;
    if (g->app_type == 39 || g->app_type == 42) return 0;
    if (source_mask <= 0) source_mask = ART_DL_DEFAULT;
    net_init();
    CollectCtx *ctx = (CollectCtx *)calloc(1, sizeof(CollectCtx));
    if (!ctx) return 0;
    ctx->g = g;
    ctx->sgdb_game_id = sgdb_game_id;
    ctx->mode = mode;
    ctx->source_mask = source_mask;
    ctx->want_cov  = (mode == 0 || mode == 1);
    ctx->want_wide = (mode == 2 || mode == 4 || (mode == 0 && !include_cart));
    ctx->want_bg   = (mode == 0 || mode == 2 || mode == 4);
    ctx->want_logo = (mode == 0 || mode == 3);
    ctx->want_cart = (mode == 5 || (mode == 0 && include_cart));
    ctx->want_lb_cov = (ctx->want_cov && ((source_mask & ART_DL_LAUNCHBOX) != 0));
    ctx->has_key = sgdb_get_api_key(ctx->api_key, sizeof(ctx->api_key));
    if (search_term && search_term[0]) {
        snprintf(ctx->search_term, sizeof(ctx->search_term), "%s", search_term);
    }

    bool do_sgdb = ((source_mask & ART_DL_SGDB) != 0) && sgdb_game_id > 0 && ctx->has_key;
    SceUID ths[5] = { -1, -1, -1, -1, -1 };
    if (!net_is_cancelled()) {
        if (do_sgdb && ctx->want_cov)  ths[0] = spawn_collect_worker("mf_col_cov",  collect_cov_worker,  ctx);
        if (do_sgdb && ctx->want_wide) ths[1] = spawn_collect_worker("mf_col_wide", collect_wide_worker, ctx);
        if (do_sgdb && ctx->want_bg)   ths[2] = spawn_collect_worker("mf_col_bg",   collect_bg_worker,   ctx);
        if (do_sgdb && ctx->want_logo) ths[3] = spawn_collect_worker("mf_col_logo", collect_logo_worker, ctx);
        if (ctx->want_lb_cov || ctx->want_cart) ths[4] = spawn_collect_worker("mf_col_lb", collect_lb_worker, ctx);
    }

    ArtCandidate lr_cov[6];
    int n_lr_cov = 0;
    char top_lr_fn[320] = "";
    char top_hf_fn[320] = "";
    if ((source_mask & ART_DL_LIBRETRO) && ctx->want_cov && !net_is_cancelled()) {
        const char *sys_name = libretro_system_for_apptype(g->app_type);
        if (sys_name) {
            size_t idx_sz = 0;
            char *idx = libretro_load_or_fetch_index(g->app_type, sys_name, &idx_sz);
            if (idx && idx_sz > 0) {
                const char *raw = (search_term && search_term[0]) ? search_term
                                : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
                char cleaned[256], qnorm[256];
                clean_search_title(raw, cleaned, sizeof(cleaned));
                normalize_title(cleaned, qnorm, sizeof(qnorm));
                int qregion = mf_detect_region_tag(raw);
                if (qregion == 0) qregion = mf_detect_region_tag(g->game_path);
                int top_sc[6] = { 0 };
                char top_fn[6][320];
                memset(top_fn, 0, sizeof(top_fn));
                int top_n = 0;
                char *line = idx;
                while (line && *line) {
                    char *eol = strchr(line, '\n');
                    if (eol) *eol = '\0';
                    if (line[0]) {
                        int sc = score_libretro_entry(qnorm, qregion, line);
                        if (sc >= 55) {
                            int pos = -1;
                            if (top_n < 6) {
                                pos = top_n++;
                            } else if (sc > top_sc[5]) {
                                pos = 5;
                            }
                            if (pos >= 0) {
                                top_sc[pos] = sc;
                                snprintf(top_fn[pos], sizeof(top_fn[pos]), "%s", line);
                                for (int k = pos; k > 0 && top_sc[k] > top_sc[k - 1]; k--) {
                                    int ts = top_sc[k]; top_sc[k] = top_sc[k - 1]; top_sc[k - 1] = ts;
                                    char tf[320]; memcpy(tf, top_fn[k], sizeof(tf)); memcpy(top_fn[k], top_fn[k - 1], sizeof(tf)); memcpy(top_fn[k - 1], tf, sizeof(tf));
                                }
                            }
                        }
                    }
                    if (!eol) break;
                    line = eol + 1;
                }
                free(idx);
                if (top_n > 0) snprintf(top_lr_fn, sizeof(top_lr_fn), "%s", top_fn[0]);
                for (int i = 0; i < top_n && n_lr_cov < 6; i++) {
                    char enc_file[512];
                    net_url_encode_segment(top_fn[i], enc_file, sizeof(enc_file));
                    ArtCandidate c;
                    memset(&c, 0, sizeof(c));
                    c.kind = ART_KIND_COVER;
                    c.source_bit = ART_DL_LIBRETRO;
                    int reg = mf_detect_region_tag(top_fn[i]);
                    const char *rtag = (reg == 1) ? " (JPN)" : (reg == 2) ? " (USA)" : (reg == 3) ? " (EUR)" : "";
                    snprintf(c.label, sizeof(c.label), "Libretro%s", rtag);
                    snprintf(c.thumb_url, sizeof(c.thumb_url),
                             "https://raw.githubusercontent.com/libretro-thumbnails/%s/master/Named_Boxarts/%s",
                             sys_name, enc_file);
                    snprintf(c.full_url, sizeof(c.full_url), "%s", c.thumb_url);
                    c.checked = (i == 0);
                    lr_cov[n_lr_cov++] = c;
                }
            } else {
                free(idx);
            }
        }
    }

    ArtCandidate hf_cov[4];
    int n_hf_cov = 0;
    ArtCandidate hf_bg[1];
    int n_hf_bg = 0;
    if ((source_mask & ART_DL_HEXFLOW) && !net_is_cancelled()) {
        const SystemDef *sd = sys_def_by_apptype(g->app_type);
        if (sd) {
            const char *raw_q = (search_term && search_term[0]) ? search_term
                              : (g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name));
            char san[256];
            sanitize_filename(raw_q, san, sizeof(san));
            if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
            if (ctx->want_cov && sd->online_cover_url && sd->online_cover_url[0]) {
                if (g->app_type == 0 || g->app_type == 1 || g->app_type == 2) {
                    char enc[512];
                    net_url_encode_segment(g->name, enc, sizeof(enc));
                    ArtCandidate c;
                    memset(&c, 0, sizeof(c));
                    c.kind = ART_KIND_COVER;
                    c.source_bit = ART_DL_HEXFLOW;
                    snprintf(c.label, sizeof(c.label), "HexFlow");
                    snprintf(c.thumb_url, sizeof(c.thumb_url), "%s%s.png", sd->online_cover_url, enc);
                    snprintf(c.full_url, sizeof(c.full_url), "%s", c.thumb_url);
                    if (strcmp(san, g->name) != 0) {
                        char aenc[512];
                        net_url_encode_segment(san, aenc, sizeof(aenc));
                        snprintf(c.alt_url, sizeof(c.alt_url), "%s%s.png", sd->online_cover_url, aenc);
                    }
                    c.checked = true;
                    hf_cov[n_hf_cov++] = c;
                } else {
                    if (g->app_type == 3 && is_official_ps_title_id(g->name)) {
                        char enc[512];
                        net_url_encode_segment(g->name, enc, sizeof(enc));
                        ArtCandidate c;
                        memset(&c, 0, sizeof(c));
                        c.kind = ART_KIND_COVER;
                        c.source_bit = ART_DL_HEXFLOW;
                        snprintf(c.label, sizeof(c.label), "HexFlow");
                        snprintf(c.thumb_url, sizeof(c.thumb_url), "%s%s.png", sd->online_cover_url, enc);
                        snprintf(c.full_url, sizeof(c.full_url), "%s", c.thumb_url);
                        c.checked = true;
                        hf_cov[n_hf_cov++] = c;
                    }
                    char hf_fn[4][320];
                    int n_match = hexflow_match_index(g->app_type, raw_q, g->game_path, hf_fn, 4);
                    if (n_match > 0) snprintf(top_hf_fn, sizeof(top_hf_fn), "%s", hf_fn[0]);
                    for (int i = 0; i < n_match && n_hf_cov < 4; i++) {
                        char enc[512], url[1024];
                        net_url_encode_segment(hf_fn[i], enc, sizeof(enc));
                        snprintf(url, sizeof(url), "%s%s", sd->online_cover_url, enc);
                        bool dup = false;
                        for (int k = 0; k < n_hf_cov; k++) {
                            if (strcmp(hf_cov[k].thumb_url, url) == 0) { dup = true; break; }
                        }
                        if (dup) continue;
                        ArtCandidate c;
                        memset(&c, 0, sizeof(c));
                        c.kind = ART_KIND_COVER;
                        c.source_bit = ART_DL_HEXFLOW;
                        int reg = mf_detect_region_tag(hf_fn[i]);
                        const char *rtag = (reg == 1) ? " (JPN)" : (reg == 2) ? " (USA)" : (reg == 3) ? " (EUR)" : "";
                        snprintf(c.label, sizeof(c.label), "HexFlow%s", rtag);
                        snprintf(c.thumb_url, sizeof(c.thumb_url), "%s", url);
                        snprintf(c.full_url, sizeof(c.full_url), "%s", url);
                        c.checked = (n_hf_cov == 0);
                        hf_cov[n_hf_cov++] = c;
                    }
                    if (n_hf_cov == 0 && g->app_type == 34) {
                        const SystemDef *ng_sd = sys_def_by_apptype(37);
                        if (ng_sd && ng_sd->online_cover_url && ng_sd->online_cover_url[0]) {
                            int n_ng = hexflow_match_index(37, raw_q, g->game_path, hf_fn, 4);
                            if (n_ng > 0 && !top_hf_fn[0]) snprintf(top_hf_fn, sizeof(top_hf_fn), "%s", hf_fn[0]);
                            for (int i = 0; i < n_ng && n_hf_cov < 4; i++) {
                                char enc[512], url[1024];
                                net_url_encode_segment(hf_fn[i], enc, sizeof(enc));
                                snprintf(url, sizeof(url), "%s%s", ng_sd->online_cover_url, enc);
                                bool dup = false;
                                for (int k = 0; k < n_hf_cov; k++) {
                                    if (strcmp(hf_cov[k].thumb_url, url) == 0) { dup = true; break; }
                                }
                                if (dup) continue;
                                ArtCandidate c;
                                memset(&c, 0, sizeof(c));
                                c.kind = ART_KIND_COVER;
                                c.source_bit = ART_DL_HEXFLOW;
                                snprintf(c.label, sizeof(c.label), "HexFlow (Neo Geo)");
                                snprintf(c.thumb_url, sizeof(c.thumb_url), "%s", url);
                                snprintf(c.full_url, sizeof(c.full_url), "%s", url);
                                c.checked = (n_hf_cov == 0);
                                hf_cov[n_hf_cov++] = c;
                            }
                        }
                    }
                    bool is_arcade = (g->app_type == 34 || g->app_type == 35 || g->app_type == 36 || g->app_type == 37);
                    if (n_hf_cov == 0 && !is_arcade) {
                        char folded_san[256];
                        mf_fold_accents_utf8(san, folded_san, sizeof(folded_san));
                        const char *pri_name = (search_term && search_term[0]) ? search_term
                                             : (g->name_title_search[0] ? g->name_title_search : san);
                        const char *alt_name = NULL;
                        if (strcmp(folded_san, pri_name) != 0) alt_name = folded_san;
                        else if (strcmp(san, pri_name) != 0) alt_name = san;
                        char enc[512];
                        net_url_encode_segment(pri_name, enc, sizeof(enc));
                        ArtCandidate c;
                        memset(&c, 0, sizeof(c));
                        c.kind = ART_KIND_COVER;
                        c.source_bit = ART_DL_HEXFLOW;
                        snprintf(c.label, sizeof(c.label), "HexFlow");
                        snprintf(c.thumb_url, sizeof(c.thumb_url), "%s%s.png", sd->online_cover_url, enc);
                        snprintf(c.full_url, sizeof(c.full_url), "%s", c.thumb_url);
                        if (alt_name && alt_name[0]) {
                            char aenc[512];
                            net_url_encode_segment(alt_name, aenc, sizeof(aenc));
                            snprintf(c.alt_url, sizeof(c.alt_url), "%s%s.png", sd->online_cover_url, aenc);
                        }
                        c.checked = true;
                        hf_cov[n_hf_cov++] = c;
                    }
                }
            }
            if (ctx->want_bg && sd->online_snap_url && sd->online_snap_url[0]) {
                char snap_san[256];
                sanitize_filename(raw_q, snap_san, sizeof(snap_san));
                ArtCandidate c;
                memset(&c, 0, sizeof(c));
                c.kind = ART_KIND_BG;
                c.source_bit = ART_DL_HEXFLOW;
                snprintf(c.label, sizeof(c.label), "HexFlow Snap");
                if (g->app_type == 2) {
                    char enc[512];
                    net_url_encode_segment(g->name, enc, sizeof(enc));
                    snprintf(c.thumb_url, sizeof(c.thumb_url), "%s%s.png", sd->online_snap_url, enc);
                    if (snap_san[0] && strcmp(snap_san, g->name) != 0) {
                        char aenc[512];
                        net_url_encode_segment(snap_san, aenc, sizeof(aenc));
                        snprintf(c.alt_url, sizeof(c.alt_url), "%s%s.png", sd->online_snap_url, aenc);
                    }
                } else {
                    const char *matched_fn = top_lr_fn[0] ? top_lr_fn : (top_hf_fn[0] ? top_hf_fn : NULL);
                    if (matched_fn) {
                        char enc[512];
                        net_url_encode_segment(matched_fn, enc, sizeof(enc));
                        snprintf(c.thumb_url, sizeof(c.thumb_url), "%s%s", sd->online_snap_url, enc);
                        const char *alt_fb = g->name_title_search[0] ? g->name_title_search : (snap_san[0] ? snap_san : san);
                        char aenc[512], aurl[1024];
                        net_url_encode_segment(alt_fb, aenc, sizeof(aenc));
                        snprintf(aurl, sizeof(aurl), "%s%s.png", sd->online_snap_url, aenc);
                        if (strcmp(aurl, c.thumb_url) != 0) snprintf(c.alt_url, sizeof(c.alt_url), "%s", aurl);
                    } else {
                        const char *pri_fb = g->name_title_search[0] ? g->name_title_search : (snap_san[0] ? snap_san : san);
                        char enc[512];
                        net_url_encode_segment(pri_fb, enc, sizeof(enc));
                        snprintf(c.thumb_url, sizeof(c.thumb_url), "%s%s.png", sd->online_snap_url, enc);
                        if (snap_san[0] && strcmp(snap_san, pri_fb) != 0) {
                            char aenc[512];
                            net_url_encode_segment(snap_san, aenc, sizeof(aenc));
                            snprintf(c.alt_url, sizeof(c.alt_url), "%s%s.png", sd->online_snap_url, aenc);
                        }
                    }
                }
                snprintf(c.full_url, sizeof(c.full_url), "%s", c.thumb_url);
                c.checked = false;
                hf_bg[0] = c;
                n_hf_bg = 1;
            }
        }
    }

    for (int i = 0; i < 5; i++) {
        if (ths[i] >= 0) {
            sceKernelWaitThreadEnd(ths[i], NULL, NULL);
            sceKernelDeleteThread(ths[i]);
        }
    }

    int total = 0;
    for (int i = 0; i < ctx->n_sgdb_cov && total < max_out; i++) out[total++] = ctx->sgdb_cov[i];
    for (int i = 0; i < n_lr_cov && total < max_out; i++)         out[total++] = lr_cov[i];
    for (int i = 0; i < n_hf_cov && total < max_out; i++)         out[total++] = hf_cov[i];
    for (int i = 0; i < ctx->n_lb_cov && total < max_out; i++)   out[total++] = ctx->lb_cov[i];
    for (int i = 0; i < ctx->n_sgdb_wide && total < max_out; i++) out[total++] = ctx->sgdb_wide[i];
    for (int i = 0; i < ctx->n_sgdb_bg && total < max_out; i++)  out[total++] = ctx->sgdb_bg[i];
    for (int i = 0; i < n_hf_bg && total < max_out; i++)          out[total++] = hf_bg[i];
    for (int i = 0; i < ctx->n_sgdb_logo && total < max_out; i++) out[total++] = ctx->sgdb_logo[i];
    for (int i = 0; i < ctx->n_lb_cart && total < max_out; i++)   out[total++] = ctx->lb_cart[i];

    free(ctx);
    return total;
}
bool sgdb_apply_picked_candidates(GameEntry *g, const ArtCandidate *items, int count, int *out_hit_mask) {
    if (out_hit_mask) *out_hit_mask = 0;
    if (!g || !items || count <= 0) return false;
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd || !sd->cover_folder) return false;
    if (!g->cover_path_local[0] || !g->snap_path_local[0]) {
        snprintf(g->cover_path_local, sizeof(g->cover_path_local), "%s/%s/", MF_COVERS_DIR, sd->cover_folder);
        snprintf(g->snap_path_local, sizeof(g->snap_path_local), "%s/%s/", MF_BACKGROUNDS_DIR, sd->cover_folder);
    }
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);
    int hit = 0;
    int bg_idx = 0;
    int wide_idx = 0;
    int total_chk = 0;
    bool picked_sgdb_cover = false;
    for (int i = 0; i < count; i++) {
        if (items[i].checked && items[i].full_url[0]) {
            total_chk++;
            if (items[i].kind == ART_KIND_COVER && items[i].source_bit == ART_DL_SGDB) {
                picked_sgdb_cover = true;
            }
        }
    }
    int done_chk = 0;
    for (int i = 0; i < count; i++) {
        if (net_is_cancelled()) break;
        const ArtCandidate *c = &items[i];
        if (!c->checked || !c->full_url[0]) continue;
        stage(c->label[0] ? c->label : "Downloading", done_chk++, total_chk > 0 ? total_chk : 1);
        const char *ext = ".png";
        size_t ulen = strlen(c->full_url);
        if (ulen >= 4 && (strcasecmp(c->full_url + ulen - 4, ".jpg") == 0 ||
                          (ulen >= 5 && strcasecmp(c->full_url + ulen - 5, ".jpeg") == 0))) {
            ext = ".jpg";
        }
        const char *opp = (strcmp(ext, ".png") == 0) ? ".jpg" : ".png";
        if (c->kind == ART_KIND_COVER) {
            sys_create_dir_recursive(g->cover_path_local);
            char dst[512], alt[512];
            if (c->source_bit == ART_DL_SGDB) {
                snprintf(dst, sizeof(dst), "%s%s%s", g->cover_path_local, san, ext);
                snprintf(alt, sizeof(alt), "%s%s%s", g->cover_path_local, san, opp);
                if (!net_download_image(c->full_url, dst)) continue;
                if (sys_does_file_exist(alt)) { sys_delete_file(alt); async_tex_evict_path(alt); }
                char sqp[512], sqj[512];
                snprintf(sqp, sizeof(sqp), "%s%s_sq.png", g->cover_path_local, san);
                snprintf(sqj, sizeof(sqj), "%s%s_sq.jpg", g->cover_path_local, san);
                if (sys_does_file_exist(sqp)) { sys_delete_file(sqp); async_tex_evict_path(sqp); }
                if (sys_does_file_exist(sqj)) { sys_delete_file(sqj); async_tex_evict_path(sqj); }
                snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
                g->icon2_path[0] = '\0';
                g->has_cover = true;
                async_tex_evict_path(dst);
            } else if (c->source_bit == ART_DL_LIBRETRO) {
                snprintf(dst, sizeof(dst), "%s%s_libretro.png", g->cover_path_local, san);
                if (!net_download_image(c->full_url, dst)) continue;
                if (!picked_sgdb_cover || !game_has_local_dl_cover_path(g)) {
                    snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
                    g->icon2_path[0] = '\0';
                }
                g->has_cover = true;
                async_tex_evict_path(dst);
            } else if (c->source_bit == ART_DL_HEXFLOW) {
                snprintf(dst, sizeof(dst), "%s%s_hexflow.png", g->cover_path_local, san);
                if (!net_download_image(c->full_url, dst)) continue;
                if (!picked_sgdb_cover || !game_has_local_dl_cover_path(g)) {
                    snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
                    g->icon2_path[0] = '\0';
                }
                g->has_cover = true;
                async_tex_evict_path(dst);
            } else if (c->source_bit == ART_DL_LAUNCHBOX) {
                snprintf(dst, sizeof(dst), "%s%s_lb%s", g->cover_path_local, san, ext);
                if (!net_download_image(c->full_url, dst)) continue;
                if (!picked_sgdb_cover || !game_has_local_dl_cover_path(g)) {
                    snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
                    g->icon2_path[0] = '\0';
                }
                g->has_cover = true;
                async_tex_evict_path(dst);
            } else {
                continue;
            }
            hit |= c->source_bit;
        } else if (c->kind == ART_KIND_WIDE) {
            if (wide_idx >= 5) continue;
            sys_create_dir_recursive(g->cover_path_local);
            char dst[512], alt[512];
            if (wide_idx == 0) {
                snprintf(dst, sizeof(dst), "%s%s_wide%s", g->cover_path_local, san, ext);
                snprintf(alt, sizeof(alt), "%s%s_wide%s", g->cover_path_local, san, opp);
            } else {
                snprintf(dst, sizeof(dst), "%s%s_wide_%d%s", g->cover_path_local, san, wide_idx + 1, ext);
                snprintf(alt, sizeof(alt), "%s%s_wide_%d%s", g->cover_path_local, san, wide_idx + 1, opp);
            }
            if (!net_download_image(c->full_url, dst)) continue;
            if (sys_does_file_exist(alt)) { sys_delete_file(alt); async_tex_evict_path(alt); }
            async_tex_evict_path(dst);
            wide_idx++;
            hit |= c->source_bit;
        } else if (c->kind == ART_KIND_BG) {
            if (bg_idx >= 5) continue;
            sys_create_dir_recursive(g->snap_path_local);
            char dst[512], alt[512];
            if (bg_idx == 0) {
                snprintf(dst, sizeof(dst), "%s%s%s", g->snap_path_local, san, ext);
                snprintf(alt, sizeof(alt), "%s%s%s", g->snap_path_local, san, opp);
            } else {
                snprintf(dst, sizeof(dst), "%s%s_%d%s", g->snap_path_local, san, bg_idx + 1, ext);
                snprintf(alt, sizeof(alt), "%s%s_%d%s", g->snap_path_local, san, bg_idx + 1, opp);
            }
            if (!net_download_image(c->full_url, dst)) continue;
            if (sys_does_file_exist(alt)) { sys_delete_file(alt); async_tex_evict_path(alt); }
            async_tex_evict_path(dst);
            bg_idx++;
            hit |= c->source_bit;
        } else if (c->kind == ART_KIND_LOGO) {
            char dir[384], dst[512];
            snprintf(dir, sizeof(dir), "%s/%s", MF_LOGOS_DIR, sd->cover_folder);
            sys_create_dir_recursive(dir);
            snprintf(dst, sizeof(dst), "%s/%s.png", dir, san);
            if (!net_download_image(c->full_url, dst)) continue;
            async_tex_evict_path(dst);
            hit |= c->source_bit;
        } else if (c->kind == ART_KIND_CART) {
            sys_create_dir_recursive(g->cover_path_local);
            char stale[512];
            snprintf(stale, sizeof(stale), "%s%s_cart.png", g->cover_path_local, san);
            if (sys_does_file_exist(stale)) { sys_delete_file(stale); async_tex_evict_path(stale); }
            snprintf(stale, sizeof(stale), "%s%s_cart.jpg", g->cover_path_local, san);
            if (sys_does_file_exist(stale)) { sys_delete_file(stale); async_tex_evict_path(stale); }
            char dst[512];
            snprintf(dst, sizeof(dst), "%s%s_cart%s", g->cover_path_local, san, ext);
            if (!net_download_image(c->full_url, dst)) continue;
            async_tex_evict_path(dst);
            hit |= c->source_bit;
        }
    }
    if (out_hit_mask) *out_hit_mask = hit;
    if (!net_is_cancelled() && hit != 0) stage("Done", total_chk, total_chk > 0 ? total_chk : 1);
    return hit != 0;
}
