#ifndef MF_DEBUG_LOG_H
#define MF_DEBUG_LOG_H

#include <stdbool.h>

#define MF_DEBUG_LOG_DIR "ux0:/data/ModernFlow/logs"

const char *debug_log_get_path(void);
bool debug_log_enabled(void);
void debug_log_init(void);
void debug_log_set_enabled(bool on);
void debug_log_flush(const char *fmt, ...);
void debug_log_ram(const char *fmt, ...);
void debug_log_flush_ram(void);
void debug_log_shutdown(void);

#endif
