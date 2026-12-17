#ifndef MODERNFLOW_SCANNER_CRC_H
#define MODERNFLOW_SCANNER_CRC_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void crc_db_clear_cache(void);

/* Computes CRC32 (or N64 header CRC) of rom_path and searches compiled .mfc database.
   Returns true if a clean title match was found and written to out_title. */
bool crc_lookup_rom(int app_type, const char *rom_path, char *out_title, int max_title, uint32_t *out_crc);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_SCANNER_CRC_H */
