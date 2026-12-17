#ifndef MODERNFLOW_CORE_LANG_H
#define MODERNFLOW_CORE_LANG_H

#include "core/lang_keys.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MF_LANG_COUNT 22

typedef struct {
    int id;
    const char *code;
    const char *display_name;
} LangMeta;

void lang_init(void);
void lang_shutdown(void);
bool lang_load(int lang_id);
bool lang_is_available(int lang_id);
const char *lang_get(LangKey key);
void lang_set_swap_xo(bool on);
const char *lang_xo(const char *s);
const char *lang_get_code(int lang_id);
const char *lang_get_display_name(int lang_id);
int lang_default_from_vita_system(int vita_lang_id);

bool lang_is_wide_info_screen(int lang_id);
int  lang_setting_x_offset(int lang_id);

const char *lang_guide_heading(int guide_idx_1_to_7);
const char *lang_guide_content(int guide_idx_1_to_7);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_CORE_LANG_H */
