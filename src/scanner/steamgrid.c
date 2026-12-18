#include "scanner/steamgrid.h"
#include "core/systems.h"
#include "platform/vita_net.h"
#include "platform/vita_sys.h"
#include "platform/async_tex.h"

#include <ctype.h>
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

bool sgdb_get_api_key(char *out, size_t max_len) {
    if (!out || max_len == 0) return false;
    out[0] = '\0';
    size_t sz = 0;
    char *raw = (char *)sys_read_file_all(MF_SGDB_KEY_FILE, &sz);
    if (!raw || sz == 0) {
        free(raw);
        return false;
    }
    size_t copy_len = sz < (max_len - 1) ? sz : (max_len - 1);
    memcpy(out, raw, copy_len);
    out[copy_len] = '\0';
    free(raw);
    char *nl = strpbrk(out, "\r\n");
    if (nl) *nl = '\0';
    trim_ws(out);
    return out[0] != '\0';
}

bool sgdb_set_api_key(const char *key) {
    sys_create_dir_recursive(MF_DATA_DIR);
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", key ? key : "");
    trim_ws(buf);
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

/* Strip region tags like "(USA)", "[!]", replace trademark symbols with space separator, collapse spaces */
static void clean_search_title(const char *src, char *dst, size_t max_len) {
    if (!dst || max_len == 0) return;
    dst[0] = '\0';
    if (!src) return;

    size_t j = 0;
    int paren = 0, brack = 0;
    for (size_t i = 0; src[i] && j + 1 < max_len; i++) {
        unsigned char c = (unsigned char)src[i];
        /* Replace UTF-8 trademark / registered / copyright (™, ®, ©) with a space separator
           so "PlayStation®All-Stars" becomes "PlayStation All-Stars" */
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
}

/* Normalize title to lowercase ASCII alphanumeric words separated by single spaces.
   Converts '&' -> 'and', drops apostrophes, and replaces ™, ®, © with spaces. */
static void normalize_title(const char *src, char *dst, size_t max_len) {
    if (!dst || max_len == 0) return;
    dst[0] = '\0';
    if (!src) return;

    size_t j = 0;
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
        if (c == 0xE2 && (unsigned char)src[i + 1] == 0x80 &&
            ((unsigned char)src[i + 2] == 0x98 || (unsigned char)src[i + 2] == 0x99)) {
            i += 2;
            continue;
        }
        if (c == '\'') continue; /* "assassin's" -> "assassins" */
        if (c == '&') {
            if (j > 0 && dst[j - 1] != ' ' && j + 1 < max_len) dst[j++] = ' ';
            if (j + 4 < max_len) {
                dst[j++] = 'a'; dst[j++] = 'n'; dst[j++] = 'd'; dst[j++] = ' ';
            }
            continue;
        }
        if (isalnum(c)) {
            dst[j++] = (char)tolower(c);
        } else {
            if (j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
        }
    }
    while (j > 0 && dst[j - 1] == ' ') j--;
    dst[j] = '\0';
}

/* Strip trailing 4-digit year (e.g. "mortal kombat 2011" -> "mortal kombat") */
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

/* Strip trailing Vita/edition qualifiers from normalized title */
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

/* Scores how accurately a SteamGridDB candidate matches the game title.
   Returns 0 if rejected (so caller falls back to the app's own icon/bg). */
static int score_sgdb_candidate(const char *query_norm, const char *query_base,
                                const char *cand_raw, bool strict_homebrew, bool verified) {
    char cand_norm[256], cand_noyear[256];
    normalize_title(cand_raw, cand_norm, sizeof(cand_norm));
    if (!cand_norm[0] || !query_norm[0]) return 0;
    strip_trailing_year(cand_norm, cand_noyear, sizeof(cand_noyear));

    int bonus = verified ? 5 : 0;

    /* Tier 1: Exact normalized match (or exact match ignoring edition suffix / trailing year) */
    if (strcmp(cand_norm, query_norm) == 0 ||
        (query_base[0] && strcmp(cand_norm, query_base) == 0)) {
        return 100 + bonus;
    }
    if (strcmp(cand_noyear, query_norm) == 0 ||
        (query_base[0] && strcmp(cand_noyear, query_base) == 0)) {
        return 96 + bonus;
    }

    /* For homebrew utilities, ONLY allow exact normalized matches so Vita tools
       (Save Manager, App DB Tool, Vita Bible Reader, etc.) never match random Steam games */
    if (strict_homebrew) return 0;

    const char *q = query_base[0] ? query_base : query_norm;
    const char *c = cand_noyear[0] ? cand_noyear : cand_norm;
    size_t qlen = strlen(q);
    size_t clen = strlen(c);
    int qwords = count_words(q);
    int cwords = count_words(c);

    if (qwords < 2 && qlen < 5) return 0;

    /* Tier 2: Subtitle prefix match (e.g., "ys viii" -> "ys viii lacrimosa of dana") */
    if (clen > qlen && memcmp(c, q, qlen) == 0 && c[qlen] == ' ') {
        int len_pen = (int)((clen - qlen) / 8);
        if (len_pen > 8) len_pen = 8;
        return 90 - len_pen + bonus;
    }

    /* Tier 3: Query starts with candidate title + extra words */
    if (qlen > clen && memcmp(q, c, clen) == 0 && q[clen] == ' ' &&
        (cwords >= 2 || clen >= 5) && clen * 10 >= qlen * 6) {
        return 82 + bonus;
    }

    /* Tier 4: Every word in query exists as a whole word in candidate (or vice versa) */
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

/* ---------- Minimal Brace-Aware JSON Helpers ---------- */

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

/* True if id is a standard 9-char PlayStation Title ID (Vita PCS*, PSP UL/UC/NP*, PS1 SL/SC*) */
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

/* Resolves an official PlayStation Title ID (e.g. PCSE00582, PCSG00004, ULUS10218)
   to its canonical English game title via SerialStation's public API. */
static bool lookup_title_by_appid(const char *title_id, char *out_name, size_t max_len) {
    if (!out_name || max_len == 0) return false;
    out_name[0] = '\0';
    if (!is_official_ps_title_id(title_id)) return false;

    char url[128];
    snprintf(url, sizeof(url), "https://api.serialstation.com/v1/title-ids/%s", title_id);
    char *json = net_http_get_string(url, NULL, NULL);
    if (!json) return false;

    /* Extract top-level "name" from {"title_id":..., "name":"...", ...} */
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

static int sgdb_search_game_id_term(const char *term, const char *api_key, bool strict_homebrew, bool prefer_vita_era) {
    if (!term || !term[0] || !api_key || !api_key[0]) return 0;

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
    int best_score = 0;

    const char *p = find_data_array(json);
    while (p) {
        p = skip_ws(p);
        if (!*p || *p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') break;
        p++;

        int cur_id = 0;
        bool cur_verified = false;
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
            } else if (strcmp(key, "name") == 0 && *p == '"') {
                p = parse_json_str(p, cur_name, sizeof(cur_name));
            } else {
                p = skip_json_val(p);
            }
        }
        if (cur_id > 0 && cur_name[0]) {
            int sc = score_sgdb_candidate(qnorm, qbase, cur_name, strict_homebrew, cur_verified);
            if (sc > 0 && prefer_vita_era && cur_rel >= 1293840000LL && cur_rel <= 1609459200LL) {
                sc += 2; /* Slight tie-breaker toward 2011..2020 Vita-era release */
            }
            if (sc > best_score) {
                best_score = sc;
                best_id = cur_id;
            }
        }
    }

    free(json);
    return (best_score >= 78) ? best_id : 0;
}

static int try_sgdb_with_variants(const char *raw_title, const char *api_key, bool strict_hb, bool prefer_vita_era) {
    if (!raw_title || !raw_title[0]) return 0;
    char cleaned[256];
    clean_search_title(raw_title, cleaned, sizeof(cleaned));
    if (!cleaned[0]) return 0;

    int id = sgdb_search_game_id_term(cleaned, api_key, strict_hb, prefer_vita_era);
    if (id > 0) return id;

    char norm[256], base[256];
    normalize_title(cleaned, norm, sizeof(norm));
    strip_edition_suffixes(norm, base, sizeof(base));
    if (base[0] && strcmp(base, norm) != 0) {
        id = sgdb_search_game_id_term(base, api_key, strict_hb, prefer_vita_era);
        if (id > 0) return id;
    }
    return 0;
}

static int sgdb_find_game_id(const GameEntry *g, const char *api_key) {
    if (!g) return 0;

    /* NOTE: app_type == 1 is OFFICIAL PS Vita retail games; app_type == 0 is Homebrew!
       Only apply strict exact-match mode to non-official homebrew/system apps. */
    bool official_id = is_official_ps_title_id(g->name);
    bool strict_hb = !official_id && (g->app_type == 0 || g->app_type == 42);
    bool vita_era = (g->app_type == 1);

    /* 1. For official PlayStation Title IDs, resolve canonical English title via SerialStation first */
    if (official_id) {
        char official_name[256];
        if (lookup_title_by_appid(g->name, official_name, sizeof(official_name))) {
            int id = try_sgdb_with_variants(official_name, api_key, false, vita_era);
            if (id > 0) return id;
        }
    }

    /* 2. For Vita apps, also try the full PARAM.SFO TITLE (including English TITLE_01 fallback) */
    if ((g->app_type == 0 || g->app_type == 1) && g->game_path[0]) {
        char sfo_path[512];
        snprintf(sfo_path, sizeof(sfo_path), "%s/sce_sys/param.sfo", g->game_path);
        if (!sys_does_file_exist(sfo_path)) {
            snprintf(sfo_path, sizeof(sfo_path), "%s/sce_sys/PARAM.SFO", g->game_path);
        }
        SfoInfo sfo;
        if (sys_extract_sfo(sfo_path, &sfo) && sfo.title[0]) {
            int id = try_sgdb_with_variants(sfo.title, api_key, strict_hb, vita_era);
            if (id > 0) return id;
        }
    }

    /* 3. Try display apptitle */
    int id = try_sgdb_with_variants(g->apptitle, api_key, strict_hb, vita_era);
    if (id > 0) return id;

    /* 4. Try name_title_search if it's a real title (not a raw 9-char Title ID) */
    if (g->name_title_search[0] && !is_official_ps_title_id(g->name_title_search) &&
        strcmp(g->name_title_search, g->apptitle) != 0) {
        id = try_sgdb_with_variants(g->name_title_search, api_key, strict_hb, vita_era);
        if (id > 0) return id;
    }

    return 0;
}

/* Queries a SteamGridDB asset endpoint (grids or heroes) and downloads up to max_variants
   distinct PNG/JPEG assets to dest_base (.jpg/.png), dest_base_2, dest_base_3. */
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
                             : ((item_url[0] && w <= 1600 && h <= 1600) ? item_url : NULL);
            if (!pick) continue;
            if (is_alt && item_thumb[0] && chosen_n < max_variants) {
                snprintf(chosen_urls[chosen_n++], 512, "%s", pick);
                if (chosen_n >= max_variants) break;
            } else if (fallback_n < max_variants) {
                snprintf(fallback_urls[fallback_n++], 512, "%s", pick);
            }
        } else {
            /* HD full-res selection (for backgrounds & wide capsules): prefer full URL up to 1920x1080 (PNG or JPEG) */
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

    /* Merge chosen_urls + fallback_urls up to max_variants */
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
    bool got_wide = sgdb_fetch_best_assets(url_wide, api_key, false, base_wide, 3, path_wide, sizeof(path_wide));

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

static bool sgdb_download_hero_by_id(const GameEntry *g, int game_id, const char *api_key, int max_variants) {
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
    bool got_hero = sgdb_fetch_best_assets(url_hero, api_key, false, base_bg, max_variants, path_bg, sizeof(path_bg));

    /* Also fetch wide 920x430 wallpaper variants into COVERS/ so Background Asset Picker has wide choices too */
    bool got_wide = false;
    if (!net_is_cancelled() && g->cover_path_local[0]) {
        sys_create_dir_recursive(g->cover_path_local);
        char base_wide[512], url_wide[512], path_wide[512] = "";
        snprintf(base_wide, sizeof(base_wide), "%s%s_wide", g->cover_path_local, san);
        snprintf(url_wide, sizeof(url_wide),
                 "https://www.steamgriddb.com/api/v2/grids/game/%d?dimensions=920x430&types=static&mimes=image/png,image/jpeg&nsfw=false&humor=false",
                 game_id);
        got_wide = sgdb_fetch_best_assets(url_wide, api_key, false, base_wide, max_variants, path_wide, sizeof(path_wide));
    }
    return got_hero || got_wide;
}

static SgdbStageCb s_stage_cb = NULL;
void sgdb_set_stage_cb(SgdbStageCb cb) { s_stage_cb = cb; }
static void stage(const char *what, int idx, int count) { if (s_stage_cb) s_stage_cb(what, idx, count); }

bool sgdb_download_all_ex(GameEntry *g, bool want_cover, bool want_bg, bool want_logo, bool include_extra_wallpapers) {
    if (!g || (!want_cover && !want_bg && !want_logo)) return false;
    if (!net_is_wifi_enabled()) return false;

    char api_key[160];
    if (!sgdb_get_api_key(api_key, sizeof(api_key))) return false;

    int n = 1 + (want_cover ? 1 : 0) + (want_bg ? 1 : 0) + (want_logo ? 1 : 0), k = 0;
    stage("Searching", k++, n);
    int game_id = sgdb_find_game_id(g, api_key);
    if (game_id <= 0) return false;

    bool any = false;
    if (want_cover && !net_is_cancelled()) { stage("Cover", k++, n);      if (sgdb_download_cover_by_id(g, game_id, api_key)) any = true; }
    if (want_bg && !net_is_cancelled())    { stage("Background", k++, n); if (sgdb_download_hero_by_id(g, game_id, api_key, include_extra_wallpapers ? 5 : 1)) any = true; }
    if (want_logo && !net_is_cancelled())  { stage("Logo", k++, n);       if (sgdb_download_logo_by_id(g, game_id, api_key))  any = true; }
    if (!net_is_cancelled()) stage("Done", n, n);
    return any;
}

bool sgdb_download_all(GameEntry *g, bool want_cover, bool want_bg, bool want_logo) {
    return sgdb_download_all_ex(g, want_cover, want_bg, want_logo, want_cover && want_bg && want_logo);
}

bool sgdb_download_logo(GameEntry *g) {
    return sgdb_download_all(g, false, false, true);
}

bool sgdb_download_cover(GameEntry *g) {
    return sgdb_download_all(g, true, false, false);
}

bool sgdb_download_hero(GameEntry *g) {
    return sgdb_download_all(g, false, true, false);
}

bool sgdb_download_extra_wallpapers(GameEntry *g) {
    if (!g) return false;
    if (!net_is_wifi_enabled()) return false;

    char api_key[160];
    if (!sgdb_get_api_key(api_key, sizeof(api_key))) return false;

    stage("Searching", 0, 2);
    int game_id = sgdb_find_game_id(g, api_key);
    if (game_id <= 0 || net_is_cancelled()) return false;

    stage("Extra Wallpapers", 1, 2);
    bool ok = sgdb_download_hero_by_id(g, game_id, api_key, 5);
    if (!net_is_cancelled()) stage("Done", 2, 2);
    return ok;
}

static bool try_download_url_candidates(const char *base_url, const char *const *names, int n_names, const char *dest_png) {
    if (!base_url || !base_url[0] || !dest_png || !dest_png[0]) return false;
    for (int i = 0; i < n_names; i++) {
        if (!names[i] || !names[i][0]) continue;
        char enc[512];
        net_url_encode_segment(names[i], enc, sizeof(enc));
        if (!enc[0]) continue;
        char url[1024];
        snprintf(url, sizeof(url), "%s%s.png", base_url, enc);
        if (net_download_image(url, dest_png)) return true;
    }
    return false;
}

bool sgdb_download_fallback_cover(GameEntry *g) {
    if (!g || !g->cover_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;
    const SystemDef *sd = sys_def_by_apptype(g->app_type);
    if (!sd) return false;
    bool has_u1 = (sd->online_cover_url && sd->online_cover_url[0]);
    bool has_u2 = (sd->online_snap_url && sd->online_snap_url[0]);
    if (!has_u1 && !has_u2) return false;

    sys_create_dir_recursive(g->cover_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);

    char dst[512];
    snprintf(dst, sizeof(dst), "%s%s.png", g->cover_path_local, san);

    const char *cands_id_first[4] = { g->name, g->name_title_search, g->apptitle, san };
    const char *cands_title_first[4] = { g->name_title_search, g->apptitle, san, g->name };
    bool id_first = (g->app_type == 0 || g->app_type == 1 || g->app_type == 2 || g->app_type == 3);
    const char *const *cands = id_first ? cands_id_first : cands_title_first;

    bool ok = false;
    if (has_u1) ok = try_download_url_candidates(sd->online_cover_url, cands, 4, dst);
    if (!ok && has_u2) ok = try_download_url_candidates(sd->online_snap_url, cands_title_first, 4, dst);
    if (!ok) return false;

    snprintf(g->icon_path, sizeof(g->icon_path), "%s", dst);
    g->has_cover = true;
    async_tex_evict_path(dst);
    return true;
}

bool sgdb_download_fallback_bg(GameEntry *g) {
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

    const char *cands[4] = { g->name_title_search, g->apptitle, san, g->name };
    if (!try_download_url_candidates(sd->online_snap_url, cands, 4, dst)) return false;

    async_tex_evict_path(dst);
    return true;
}

/* ---------- LaunchBox GamesDB Cart - Front / Disc Downloader (No Key, No Login) ---------- */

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
        /* Look forward within 120 chars for the fullGameImageFileName quoted token */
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
        /* Fallback: look backward within 80 chars for the thumbnail token */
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

bool sgdb_download_cart_art(GameEntry *g) {
    if (!g || !g->cover_path_local[0]) return false;
    if (!net_is_wifi_enabled()) return false;

    const char *raw_title = g->apptitle[0] ? g->apptitle : (g->name_title_search[0] ? g->name_title_search : g->name);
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

    char links[10][192];
    int nlinks = 0;
    int scores[10];
    const char *p = search_html;
    while ((p = strstr(p, "href=\"/games/details/")) != NULL && nlinks < 10) {
        p += 6; /* point to /games/details/... */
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
                /* Extract slug after numeric id: /games/details/<id>-<slug> */
                const char *dash = strchr(cand + 15, '-');
                const char *slug = dash ? (dash + 1) : cand;
                int sc = 0;
                if (target_slug[0] && strcmp(slug, target_slug) == 0) sc += 100;
                else if (target_slug[0] && strstr(slug, target_slug) != NULL) sc += 40;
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

    /* Sort candidates by score descending */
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
    int max_check = (nlinks < 5) ? nlinks : 5;
    for (int i = 0; i < max_check; i++) {
        if (net_is_cancelled()) return false;
        stage("Cartridge Art", 1, 3);
        char det_url[320];
        snprintf(det_url, sizeof(det_url), "https://gamesdb.launchbox-app.com%s", links[i]);
        char *det_html = net_http_get_string(det_url, NULL, NULL);
        if (!det_html) continue;
        bool ok = lb_extract_media_file(det_html, m1, img_file, sizeof(img_file)) ||
                  lb_extract_media_file(det_html, m2, img_file, sizeof(img_file));
        free(det_html);
        if (ok) break;
    }
    if (!img_file[0]) return false;

    sys_create_dir_recursive(g->cover_path_local);
    char san[256];
    sanitize_filename(g->apptitle[0] ? g->apptitle : g->name, san, sizeof(san));
    if (!san[0]) snprintf(san, sizeof(san), "%s", g->name);

    const char *ext = ".png";
    size_t ilen = strlen(img_file);
    if (ilen > 4 && strncasecmp(img_file + ilen - 4, ".jpg", 4) == 0) ext = ".jpg";

    /* Remove any stale _cart.png / _cart.jpg before writing */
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
