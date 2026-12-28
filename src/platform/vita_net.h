#ifndef MODERNFLOW_VITA_NET_H
#define MODERNFLOW_VITA_NET_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void net_init(void);
void net_shutdown(void);
void net_close_idle_connections(void);
typedef void (*NetProgressCb)(size_t got, int64_t total);
void net_set_progress_cb(NetProgressCb cb);
void net_clear_cancel(void);
void net_request_cancel(void);
bool net_is_cancelled(void);
bool net_is_wifi_enabled(void);
bool net_download_image(const char *url, const char *dest_path);
uint8_t *net_download_image_mem(const char *url, size_t *out_len);
char *net_http_get_string(const char *url, const char *auth_bearer, size_t *out_len);
char *net_http_get_tree_paths(const char *url, size_t *out_len);
char *net_http_post_ocr_jpeg(const char *url, const char *ocr_apikey,
                             const uint8_t *jpeg_buf, size_t jpeg_len, size_t *out_len);
void net_clear_last_error(void);
const char *net_get_last_error(void);
const char *net_get_last_host(void);
int net_get_last_http_status(void);
bool net_was_rate_limited(void);
void net_format_user_error(char *out, size_t max_len);
bool net_get_local_ip(char *out, size_t max_len);
void net_url_encode_segment(const char *src, char *dst, size_t max_len);
#ifdef __cplusplus
}
#endif
#endif
