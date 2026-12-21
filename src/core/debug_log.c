#include "core/debug_log.h"
#include "core/types.h"
#include "platform/vita_sys.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define DBG_RING_SIZE 16384

static char s_ring[DBG_RING_SIZE];
static size_t s_ring_len = 0;

bool debug_log_enabled(void) {
    return g_app.cfg.debugLog != 0;
}

static void write_raw_line(const char *line) {
    FILE *fp = fopen(MF_DEBUG_LOG_PATH, "a");
    if (!fp) return;
    fputs(line, fp);
    fflush(fp);
    fclose(fp);
}

static void format_line(char *out, size_t max_len, const char *fmt, va_list ap) {
    unsigned long ms = (unsigned long)(sys_get_time_ms() % 100000000ULL);
    int n = snprintf(out, max_len, "[%08lu] ", ms);
    if (n < 0 || (size_t)n >= max_len) {
        out[0] = '\0';
        return;
    }
    int m = vsnprintf(out + n, max_len - (size_t)n - 2, fmt, ap);
    if (m < 0) m = 0;
    size_t len = (size_t)n + (size_t)m;
    if (len > max_len - 2) len = max_len - 2;
    out[len++] = '\n';
    out[len] = '\0';
}

void debug_log_init(void) {
    s_ring_len = 0;
    if (debug_log_enabled()) {
        debug_log_flush("=== ModernFlow session start (view=%d cat=%d games=%d) ===",
                        g_app.cfg.ps5ViewStyle, g_app.current_category, g_app.all_games.count);
    }
}

void debug_log_set_enabled(bool on) {
    if (on) {
        g_app.cfg.debugLog = 1;
        s_ring_len = 0;
        FILE *fp = fopen(MF_DEBUG_LOG_PATH, "w");
        if (fp) {
            fprintf(fp, "=== ModernFlow debug log enabled (view=%d cat=%d games=%d) ===\n",
                    g_app.cfg.ps5ViewStyle, g_app.current_category, g_app.all_games.count);
            fflush(fp);
            fclose(fp);
        }
    } else {
        debug_log_flush_ram();
        if (g_app.cfg.debugLog) {
            write_raw_line("=== Debug log disabled ===\n");
        }
        g_app.cfg.debugLog = 0;
    }
}

void debug_log_flush(const char *fmt, ...) {
    if (!debug_log_enabled()) return;
    char buf[384];
    va_list ap;
    va_start(ap, fmt);
    format_line(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (buf[0]) write_raw_line(buf);
}

void debug_log_ram(const char *fmt, ...) {
    if (!debug_log_enabled()) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    format_line(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    size_t len = strlen(buf);
    if (len == 0) return;
    if (s_ring_len + len >= DBG_RING_SIZE) {
        size_t drop = (s_ring_len + len) - (DBG_RING_SIZE - 1);
        if (drop >= s_ring_len) {
            s_ring_len = 0;
        } else {
            memmove(s_ring, s_ring + drop, s_ring_len - drop);
            s_ring_len -= drop;
        }
    }
    memcpy(s_ring + s_ring_len, buf, len);
    s_ring_len += len;
    s_ring[s_ring_len] = '\0';
}

void debug_log_flush_ram(void) {
    if (s_ring_len == 0) return;
    FILE *fp = fopen(MF_DEBUG_LOG_PATH, "a");
    if (fp) {
        fwrite(s_ring, 1, s_ring_len, fp);
        fflush(fp);
        fclose(fp);
    }
    s_ring_len = 0;
}

void debug_log_shutdown(void) {
    if (!debug_log_enabled()) return;
    debug_log_flush_ram();
    write_raw_line("=== ModernFlow clean exit ===\n");
}
