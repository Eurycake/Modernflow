#ifndef MODERNFLOW_VITA_ZIP_H
#define MODERNFLOW_VITA_ZIP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

bool zip_extract_file(const char *zip_path, const char *entry_name, const char *dest_path);
bool zip_extract_all(const char *zip_path, const char *dest_dir);
extern volatile uint32_t g_zip_done, g_zip_total; /* bytes written / total by zip_extract_all */
bool zip_get_first_rom_crc32(const char *zip_path, uint32_t *out_crc, char *out_name, size_t max_name);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_VITA_ZIP_H */
