#ifndef MODERNFLOW_VITA_AUDIO_H
#define MODERNFLOW_VITA_AUDIO_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void audio_init(void);
void audio_shutdown(void);

void audio_set_sfx_enabled(bool enabled);
void audio_set_deck_mode(bool enabled);
void audio_play_click(void);
void audio_play_ps_click(void);
void audio_play_land_click(void);
void audio_play_deck_tab(void);
void audio_play_deck_modal(bool open);
void audio_play_deck_launch(void);
void audio_play_cart_insert(void);

void audio_play_bgm(const char *path);
void audio_stop_bgm(void);
bool audio_is_bgm_playing(void);

#ifdef __cplusplus
}
#endif

#endif /* MODERNFLOW_VITA_AUDIO_H */
