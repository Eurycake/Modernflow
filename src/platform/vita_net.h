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
/* Body progress of the current download (total < 0 = unknown). Only the thread that set it is reported. */
typedef void (*NetProgressCb)(size_t got, int64_t total);
void net_set_progress_cb(NetProgressCb cb);
void net_clear_cancel(void);
void net_request_cancel(void);
bool net_is_cancelled(void);
bool net_is_wifi_enabled(void);

/* Downloads url to dest_path atomically via a temp file; returns true on HTTP 2xx */
bool net_download_file(const char *url, const char *dest_path);

/* Downloads an image (verifying PNG/JPEG/BMP magic header) atomically to dest_path */
bool net_download_image(const char *url, const char *dest_path);

/* Performs an HTTP(S) GET and returns a heap-allocated NUL-terminated response body
   (caller must free), or NULL on error / non-2xx. Optional auth_bearer adds
   "Authorization: Bearer <token>". */
char *net_http_get_string(const char *url, const char *auth_bearer, size_t *out_len);

/* Performs an HTTPS multipart/form-data POST of an in-memory JPEG buffer to OCR.space
   and returns the NUL-terminated JSON response body (caller must free), or NULL on error. */
char *net_http_post_ocr_jpeg(const char *url, const char *ocr_apikey,
                             const uint8_t *jpeg_buf, size_t jpeg_len, size_t *out_len);

/* Diagnostic info for the last failed HTTP/HTTPS call */
void net_clear_last_error(void);
const char *net_get_last_error(void);

/* URL-encodes spaces and special characters (preserving - _ . ~) for path segments */
void net_url_encode_segment(const char *src, char *dst, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_VITA_NET_H */
