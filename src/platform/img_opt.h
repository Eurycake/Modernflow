#ifndef MODERNFLOW_IMG_OPT_H
#define MODERNFLOW_IMG_OPT_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
bool img_optimize_for_path(const char *path, int64_t *out_saved_bytes);
#ifdef __cplusplus
}
#endif
#endif
