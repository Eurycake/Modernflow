#include "core/types.h"
#include "platform/vita_audio.h"
#include "platform/vita_sys.h"
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <mpg123.h>
#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#define AUDIO_SAMPLES 512
#define AUDIO_RATE    48000
#define SFX_VOICES    8
#define SFX_QUEUE_SZ  16
#define SFX_QUEUE_MSK (SFX_QUEUE_SZ - 1)
typedef struct {
    int16_t *pcm;
    int frames;
} SfxClip;
static SfxClip s_sfx_click = { NULL, 0 };
static SfxClip s_sfx_ps    = { NULL, 0 };
static SfxClip s_sfx_cart_insert = { NULL, 0 };
static SfxClip s_sfx_ps_move     = { NULL, 0 };
static SfxClip s_sfx_deck_move   = { NULL, 0 };
static SfxClip s_sfx_nsw_move    = { NULL, 0 };
static SfxClip s_sfx_xish_move   = { NULL, 0 };
static SfxClip s_sfx_xish_confirm = { NULL, 0 };
static SfxClip s_sfx_confirm     = { NULL, 0 };
static SfxClip s_sfx_nsw_confirm = { NULL, 0 };
static SfxClip s_sfx_nsw_tab     = { NULL, 0 };
static SfxClip s_sfx_nsw_back    = { NULL, 0 };
static volatile bool s_sfx_enabled = true;
static volatile bool s_theme_sfx_enabled = true;
static int s_sfx_vol_pct = 70;
static volatile bool s_deck_mode = false;
static volatile int s_view_style = 0;
static volatile bool s_running = false;
static volatile bool s_suspended = false;
static SceUID s_audio_mutex = -1;
static SceUID s_sfx_wake_sema = -1;
static SceUID s_bgm_wake_sema = -1;
static SceUID s_sfx_thread = -1;
static SceUID s_bgm_thread = -1;
static int s_sfx_port = -1;
static int s_bgm_port = -1;
static const int16_t s_zero_buf[AUDIO_SAMPLES * 2] __attribute__((aligned(64))) = { 0 };
static int16_t s_sfx_mix[2][AUDIO_SAMPLES * 2] __attribute__((aligned(64)));
static int16_t s_bgm_mix[2][AUDIO_SAMPLES * 2] __attribute__((aligned(64)));
typedef struct {
    const SfxClip *clip;
    int pos;
    int fade_out;
    int fade_total;
    bool active;
} ActiveSfx;
typedef struct {
    const SfxClip *clip;
    bool force;
} SfxCmd;
static ActiveSfx s_active_sfx[SFX_VOICES];
static int s_sfx_next = 0;
static uint64_t s_last_click_ms = 0;
static SfxCmd s_sfx_q[SFX_QUEUE_SZ];
static volatile uint32_t s_sfx_q_r = 0;
static volatile uint32_t s_sfx_q_w = 0;
typedef enum {
    BGM_NONE = 0,
    BGM_OGG,
    BGM_MP3
} BgmKind;
static BgmKind s_bgm_kind = BGM_NONE;
static stb_vorbis *s_bgm_ogg = NULL;
static mpg123_handle *s_bgm_mp3 = NULL;
static int s_bgm_rate = 48000;
static int s_bgm_channels = 2;
static bool ends_with_ci(const char *s, const char *suf) {
    size_t ls = strlen(s), lsf = strlen(suf);
    if (ls < lsf) return false;
    return strcasecmp(s + ls - lsf, suf) == 0;
}
static bool load_ogg_clip(const char *path, SfxClip *out) {
    memset(out, 0, sizeof(*out));
    int ch = 0, rate = 0;
    short *raw = NULL;
    int samples = stb_vorbis_decode_filename(path, &ch, &rate, &raw);
    if (samples <= 0 || !raw) return false;
    double ratio = (double)AUDIO_RATE / (double)(rate > 0 ? rate : AUDIO_RATE);
    int out_frames = (int)((double)samples * ratio);
    if (out_frames <= 0) { free(raw); return false; }
    int16_t *pcm = (int16_t *)malloc((size_t)out_frames * 2 * sizeof(int16_t));
    if (!pcm) { free(raw); return false; }
    for (int i = 0; i < out_frames; i++) {
        double src_pos = (double)i / ratio;
        int i0 = (int)src_pos;
        double frac = src_pos - (double)i0;
        if (i0 >= samples) i0 = samples - 1;
        int i1 = (i0 + 1 < samples) ? (i0 + 1) : i0;
        if (ch == 1) {
            double v = (double)raw[i0] * (1.0 - frac) + (double)raw[i1] * frac;
            int16_t s = (int16_t)(v > 32767.0 ? 32767 : (v < -32768.0 ? -32768 : v));
            pcm[i * 2 + 0] = s;
            pcm[i * 2 + 1] = s;
        } else {
            double vl = (double)raw[i0 * ch + 0] * (1.0 - frac) + (double)raw[i1 * ch + 0] * frac;
            double vr = (double)raw[i0 * ch + 1] * (1.0 - frac) + (double)raw[i1 * ch + 1] * frac;
            pcm[i * 2 + 0] = (int16_t)(vl > 32767.0 ? 32767 : (vl < -32768.0 ? -32768 : vl));
            pcm[i * 2 + 1] = (int16_t)(vr > 32767.0 ? 32767 : (vr < -32768.0 ? -32768 : vr));
        }
    }
    free(raw);
    out->pcm = pcm;
    out->frames = out_frames;
    return true;
}
static uint16_t rd_u16le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd_u32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static bool load_wav_clip(const char *path, SfxClip *out) {
    memset(out, 0, sizeof(*out));
    size_t sz = 0;
    uint8_t *buf = (uint8_t *)sys_read_file_all(path, &sz);
    if (!buf || sz < 44) { free(buf); return false; }
    if (memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) { free(buf); return false; }
    int fmt = 0, ch = 0, rate = 0, bits = 0;
    const uint8_t *data_ptr = NULL;
    uint32_t data_sz = 0;
    size_t pos = 12;
    while (pos + 8 <= sz) {
        uint32_t csz = rd_u32le(buf + pos + 4);
        if (pos + 8 + csz > sz) break;
        if (memcmp(buf + pos, "fmt ", 4) == 0 && csz >= 16) {
            fmt  = (int)rd_u16le(buf + pos + 8);
            ch   = (int)rd_u16le(buf + pos + 10);
            rate = (int)rd_u32le(buf + pos + 12);
            bits = (int)rd_u16le(buf + pos + 22);
        } else if (memcmp(buf + pos, "data", 4) == 0) {
            data_ptr = buf + pos + 8;
            data_sz  = csz;
        }
        pos += 8 + csz + (csz & 1U);
    }
    if (fmt != 1 || bits != 16 || (ch != 1 && ch != 2) || rate <= 0 || !data_ptr || data_sz < 2) {
        free(buf);
        return false;
    }
    int samples = (int)(data_sz / (uint32_t)(ch * 2));
    const int16_t *src = (const int16_t *)data_ptr;
    double ratio = (double)AUDIO_RATE / (double)rate;
    int out_frames = (int)((double)samples * ratio);
    if (out_frames <= 0) { free(buf); return false; }
    int16_t *pcm = (int16_t *)malloc((size_t)out_frames * 2 * sizeof(int16_t));
    if (!pcm) { free(buf); return false; }
    for (int i = 0; i < out_frames; i++) {
        double sp = (double)i / ratio;
        int i0 = (int)sp;
        double frac = sp - (double)i0;
        if (i0 >= samples) i0 = samples - 1;
        int i1 = (i0 + 1 < samples) ? (i0 + 1) : i0;
        if (ch == 1) {
            double v = (double)src[i0] * (1.0 - frac) + (double)src[i1] * frac;
            int16_t s = (int16_t)(v > 32767.0 ? 32767 : (v < -32768.0 ? -32768 : v));
            pcm[i * 2 + 0] = s;
            pcm[i * 2 + 1] = s;
        } else {
            double vl = (double)src[i0 * 2 + 0] * (1.0 - frac) + (double)src[i1 * 2 + 0] * frac;
            double vr = (double)src[i0 * 2 + 1] * (1.0 - frac) + (double)src[i1 * 2 + 1] * frac;
            pcm[i * 2 + 0] = (int16_t)(vl > 32767.0 ? 32767 : (vl < -32768.0 ? -32768 : vl));
            pcm[i * 2 + 1] = (int16_t)(vr > 32767.0 ? 32767 : (vr < -32768.0 ? -32768 : vr));
        }
    }
    free(buf);
    out->pcm = pcm;
    out->frames = out_frames;
    return true;
}
static void sfx_wake(void) {
    if (s_sfx_wake_sema >= 0) sceKernelSignalSema(s_sfx_wake_sema, 1);
}
static void bgm_wake(void) {
    if (s_bgm_wake_sema >= 0) sceKernelSignalSema(s_bgm_wake_sema, 1);
}
static void release_bgm_port(void) {
    if (s_bgm_port >= 0) {
        sceAudioOutOutput(s_bgm_port, s_zero_buf);
        sceAudioOutOutput(s_bgm_port, NULL);
        sceAudioOutReleasePort(s_bgm_port);
        s_bgm_port = -1;
    }
}
static int ensure_bgm_port(void) {
    if (s_bgm_port >= 0) return s_bgm_port;
    int p = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, AUDIO_SAMPLES, AUDIO_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (p >= 0) {
        int vols[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
        sceAudioOutSetVolume(p, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vols);
        s_bgm_port = p;
    }
    return s_bgm_port;
}
static void stop_bgm_locked(void) {
    if (s_bgm_ogg) {
        stb_vorbis_close(s_bgm_ogg);
        s_bgm_ogg = NULL;
    }
    if (s_bgm_mp3) {
        mpg123_close(s_bgm_mp3);
        mpg123_delete(s_bgm_mp3);
        s_bgm_mp3 = NULL;
    }
    s_bgm_kind = BGM_NONE;
}
static inline int16_t soft_limit_s16(int32_t v) {
    const int32_t knee = 24576;
    const int32_t head = 8191;
    if (v > knee) {
        int32_t ex = v - knee;
        return (int16_t)(knee + (int32_t)(((int64_t)ex * head) / (ex + head)));
    }
    if (v < -knee) {
        int32_t ex = -v - knee;
        return (int16_t)(-knee - (int32_t)(((int64_t)ex * head) / (ex + head)));
    }
    return (int16_t)v;
}
static void consume_sfx_queue(void) {
    while (s_sfx_q_r != s_sfx_q_w) {
        uint32_t r = s_sfx_q_r;
        const SfxClip *clip = s_sfx_q[r & SFX_QUEUE_MSK].clip;
        bool force = s_sfx_q[r & SFX_QUEUE_MSK].force;
        __sync_synchronize();
        s_sfx_q_r = r + 1;
        if (!clip || !clip->pcm) continue;
        int same_cnt = 0;
        int oldest_same = -1;
        int oldest_pos = -1;
        for (int i = 0; i < SFX_VOICES; i++) {
            if (s_active_sfx[i].active && s_active_sfx[i].clip == clip && s_active_sfx[i].fade_out == 0) {
                if (!force) {
                    s_active_sfx[i].fade_out = 768;
                    s_active_sfx[i].fade_total = 768;
                } else {
                    same_cnt++;
                    if (s_active_sfx[i].pos > oldest_pos) {
                        oldest_pos = s_active_sfx[i].pos;
                        oldest_same = i;
                    }
                }
            }
        }
        if (force && same_cnt >= 3 && oldest_same >= 0) {
            s_active_sfx[oldest_same].fade_out = 128;
            s_active_sfx[oldest_same].fade_total = 128;
        }
        int slot = -1;
        for (int i = 0; i < SFX_VOICES; i++) {
            int idx = (s_sfx_next + i) % SFX_VOICES;
            if (!s_active_sfx[idx].active) { slot = idx; break; }
        }
        if (slot < 0) {
            if (!force) continue;
            int best = 0, min_rem = 0x7FFFFFFF;
            for (int i = 0; i < SFX_VOICES; i++) {
                int rem = s_active_sfx[i].clip ? (s_active_sfx[i].clip->frames - s_active_sfx[i].pos) : 0;
                if (rem < min_rem) { min_rem = rem; best = i; }
            }
            slot = best;
        }
        s_active_sfx[slot].clip = clip;
        s_active_sfx[slot].pos = 0;
        s_active_sfx[slot].fade_out = 0;
        s_active_sfx[slot].fade_total = 0;
        s_active_sfx[slot].active = true;
        s_sfx_next = (slot + 1) % SFX_VOICES;
    }
}
static int sfx_thread_fn(SceSize args, void *argp) {
    (void)args; (void)argp;
    int32_t acc[AUDIO_SAMPLES * 2];
    int buf_idx = 0;
    bool was_suspended = false;
    while (s_running) {
        if (s_suspended) {
            for (int i = 0; i < SFX_VOICES; i++) s_active_sfx[i].active = false;
            s_sfx_q_r = s_sfx_q_w;
            if (!was_suspended && s_sfx_port >= 0) {
                sceAudioOutOutput(s_sfx_port, s_zero_buf);
                sceAudioOutOutput(s_sfx_port, NULL);
                was_suspended = true;
            }
            if (s_running && s_suspended && s_sfx_wake_sema >= 0) {
                sceKernelWaitSema(s_sfx_wake_sema, 1, NULL);
            }
            continue;
        }
        if (was_suspended) {
            was_suspended = false;
            if (s_sfx_port >= 0) {
                sceAudioOutOutput(s_sfx_port, s_zero_buf);
            }
        }
        consume_sfx_queue();
        bool any_sfx = false;
        for (int s = 0; s < SFX_VOICES; s++) {
            if (s_active_sfx[s].active && s_active_sfx[s].clip) { any_sfx = true; break; }
        }
        if (!any_sfx) {
            if (s_sfx_port >= 0) {
                sceAudioOutOutput(s_sfx_port, s_zero_buf);
            }
            continue;
        }
        memset(acc, 0, sizeof(acc));
        for (int s = 0; s < SFX_VOICES; s++) {
            ActiveSfx *v = &s_active_sfx[s];
            if (!v->active || !v->clip) continue;
            const SfxClip *c = v->clip;
            int rem = c->frames - v->pos;
            int n = rem < AUDIO_SAMPLES ? rem : AUDIO_SAMPLES;
            if (v->fade_out > 0 && v->fade_total > 0) {
                for (int f = 0; f < n; f++) {
                    int gain = (v->fade_out > 0) ? ((v->fade_out * 224) / v->fade_total) : 0;
                    int si = (v->pos + f) * 2;
                    acc[f * 2 + 0] += ((int32_t)c->pcm[si + 0] * gain) >> 8;
                    acc[f * 2 + 1] += ((int32_t)c->pcm[si + 1] * gain) >> 8;
                    if (v->fade_out > 0) v->fade_out--;
                    if (v->fade_out == 0) { v->active = false; break; }
                }
            } else {
                for (int f = 0; f < n; f++) {
                    int si = (v->pos + f) * 2;
                    acc[f * 2 + 0] += ((int32_t)c->pcm[si + 0] * 7) >> 3;
                    acc[f * 2 + 1] += ((int32_t)c->pcm[si + 1] * 7) >> 3;
                }
            }
            v->pos += n;
            if (v->pos >= c->frames) {
                v->active = false;
            }
        }
        int16_t *out = s_sfx_mix[buf_idx];
        for (int i = 0; i < AUDIO_SAMPLES * 2; i++) {
            out[i] = soft_limit_s16(acc[i]);
        }
        if (s_sfx_port >= 0) {
            sceAudioOutOutput(s_sfx_port, out);
            buf_idx ^= 1;
        }
    }
    if (s_sfx_port >= 0) {
        sceAudioOutOutput(s_sfx_port, s_zero_buf);
        sceAudioOutOutput(s_sfx_port, NULL);
    }
    return 0;
}
static int bgm_thread_fn(SceSize args, void *argp) {
    (void)args; (void)argp;
    int16_t bgm_tmp[AUDIO_SAMPLES * 2];
    int buf_idx = 0;
    while (s_running) {
        if (s_suspended) {
            release_bgm_port();
            if (s_running && s_suspended && s_bgm_wake_sema >= 0) {
                sceKernelWaitSema(s_bgm_wake_sema, 1, NULL);
            }
            continue;
        }
        sceKernelLockMutex(s_audio_mutex, 1, NULL);
        bool have_bgm = (s_bgm_kind != BGM_NONE);
        sceKernelUnlockMutex(s_audio_mutex, 1);
        if (!have_bgm) {
            release_bgm_port();
            if (s_running && !s_suspended && s_bgm_wake_sema >= 0) {
                sceKernelWaitSema(s_bgm_wake_sema, 1, NULL);
            }
            continue;
        }
        /* Yield when another app owns BGM. */
        if (sceAudioOutGetAdopt(SCE_AUDIO_OUT_PORT_TYPE_BGM) == 0) {
            release_bgm_port();
            for (int i = 0; i < 10 && s_running && !s_suspended; i++) {
                sceKernelDelayThread(50000);
            }
            continue;
        }
        int bp = ensure_bgm_port();
        if (bp < 0) {
            for (int i = 0; i < 10 && s_running && !s_suspended; i++) {
                sceKernelDelayThread(50000);
            }
            continue;
        }
        int16_t *out = s_bgm_mix[buf_idx];
        memset(out, 0, sizeof(s_bgm_mix[0]));
        bool wrote = false;
        sceKernelLockMutex(s_audio_mutex, 1, NULL);
        if (s_bgm_kind == BGM_OGG && s_bgm_ogg) {
            int got = stb_vorbis_get_samples_short_interleaved(s_bgm_ogg, 2, bgm_tmp, AUDIO_SAMPLES * 2);
            if (got <= 0) {
                stop_bgm_locked();
            } else {
                for (int i = 0; i < got * 2; i++) {
                    out[i] = soft_limit_s16(((int32_t)bgm_tmp[i] * 3) >> 2);
                }
                wrote = true;
            }
        } else if (s_bgm_kind == BGM_MP3 && s_bgm_mp3) {
            size_t done = 0;
            int err = mpg123_read(s_bgm_mp3, (unsigned char *)bgm_tmp, sizeof(bgm_tmp), &done);
            int frames = (int)(done / (2 * sizeof(int16_t)));
            for (int i = 0; i < frames * 2; i++) {
                out[i] = soft_limit_s16(((int32_t)bgm_tmp[i] * 3) >> 2);
            }
            if (frames > 0) wrote = true;
            if (err == MPG123_DONE || (err != MPG123_OK && frames == 0)) {
                stop_bgm_locked();
            }
        }
        sceKernelUnlockMutex(s_audio_mutex, 1);
        if (wrote) {
            sceAudioOutOutput(bp, out);
            buf_idx ^= 1;
        } else {
            release_bgm_port();
        }
    }
    release_bgm_port();
    return 0;
}
void audio_init(void) {
    if (s_running) return;
    mpg123_init();
    load_ogg_clip("app0:/DATA/click1.ogg", &s_sfx_click);
    load_ogg_clip("app0:/DATA/click_ps.ogg", &s_sfx_ps);
    load_wav_clip("app0:/DATA/cart_insert.wav", &s_sfx_cart_insert);
    load_ogg_clip("app0:/DATA/sfx_ps_move.ogg", &s_sfx_ps_move);
    load_ogg_clip("app0:/DATA/sfx_deck_move.ogg", &s_sfx_deck_move);
    load_ogg_clip("app0:/DATA/sfx_nsw_move.ogg", &s_sfx_nsw_move);
    load_ogg_clip("app0:/DATA/sfx_xish_move.ogg", &s_sfx_xish_move);
    load_ogg_clip("app0:/DATA/sfx_xish_confirm.ogg", &s_sfx_xish_confirm);
    load_ogg_clip("app0:/DATA/sfx_confirm.ogg", &s_sfx_confirm);
    load_ogg_clip("app0:/DATA/sfx_nsw_confirm.ogg", &s_sfx_nsw_confirm);
    load_ogg_clip("app0:/DATA/sfx_nsw_tab.ogg", &s_sfx_nsw_tab);
    load_ogg_clip("app0:/DATA/sfx_nsw_back.ogg", &s_sfx_nsw_back);
    /* MAIN port avoids blocking standby or Music app. */
    s_sfx_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, AUDIO_SAMPLES, AUDIO_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (s_sfx_port < 0) return;
    {
        int pv = (s_sfx_vol_pct * s_sfx_vol_pct * SCE_AUDIO_VOLUME_0DB) / 10000;
        if (pv < 0) pv = 0;
        if (pv > SCE_AUDIO_VOLUME_0DB) pv = SCE_AUDIO_VOLUME_0DB;
        int vols[2] = { pv, pv };
        sceAudioOutSetVolume(s_sfx_port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vols);
    }
    s_audio_mutex = sceKernelCreateMutex("mf_aud_mtx", 0, 0, NULL);
    s_sfx_wake_sema = sceKernelCreateSema("mf_sfx_sem", 0, 0, 1, NULL);
    s_bgm_wake_sema = sceKernelCreateSema("mf_bgm_sem", 0, 0, 1, NULL);
    s_suspended = false;
    s_running = true;
    s_sfx_thread = sceKernelCreateThread("mf_sfx", sfx_thread_fn, 0x40, 0x10000, 0, 0, NULL);
    if (s_sfx_thread >= 0) sceKernelStartThread(s_sfx_thread, 0, NULL);
    s_bgm_thread = sceKernelCreateThread("mf_bgm", bgm_thread_fn, 0x41, 0x8000, 0, 0, NULL);
    if (s_bgm_thread >= 0) sceKernelStartThread(s_bgm_thread, 0, NULL);
}
void audio_shutdown(void) {
    if (!s_running) return;
    s_running = false;
    sfx_wake();
    bgm_wake();
    if (s_sfx_thread >= 0) {
        sceKernelWaitThreadEnd(s_sfx_thread, NULL, NULL);
        sceKernelDeleteThread(s_sfx_thread);
        s_sfx_thread = -1;
    }
    if (s_bgm_thread >= 0) {
        sceKernelWaitThreadEnd(s_bgm_thread, NULL, NULL);
        sceKernelDeleteThread(s_bgm_thread);
        s_bgm_thread = -1;
    }
    sceKernelLockMutex(s_audio_mutex, 1, NULL);
    stop_bgm_locked();
    sceKernelUnlockMutex(s_audio_mutex, 1);
    release_bgm_port();
    if (s_sfx_port >= 0) {
        sceAudioOutReleasePort(s_sfx_port);
        s_sfx_port = -1;
    }
    if (s_sfx_wake_sema >= 0) {
        sceKernelDeleteSema(s_sfx_wake_sema);
        s_sfx_wake_sema = -1;
    }
    if (s_bgm_wake_sema >= 0) {
        sceKernelDeleteSema(s_bgm_wake_sema);
        s_bgm_wake_sema = -1;
    }
    if (s_audio_mutex >= 0) {
        sceKernelDeleteMutex(s_audio_mutex);
        s_audio_mutex = -1;
    }
    free(s_sfx_click.pcm); s_sfx_click.pcm = NULL;
    free(s_sfx_ps.pcm);    s_sfx_ps.pcm = NULL;
    free(s_sfx_cart_insert.pcm); s_sfx_cart_insert.pcm = NULL;
    free(s_sfx_ps_move.pcm);     s_sfx_ps_move.pcm = NULL;
    free(s_sfx_deck_move.pcm);   s_sfx_deck_move.pcm = NULL;
    free(s_sfx_nsw_move.pcm);    s_sfx_nsw_move.pcm = NULL;
    free(s_sfx_xish_move.pcm);    s_sfx_xish_move.pcm = NULL;
    free(s_sfx_xish_confirm.pcm); s_sfx_xish_confirm.pcm = NULL;
    free(s_sfx_confirm.pcm);      s_sfx_confirm.pcm = NULL;
    free(s_sfx_nsw_confirm.pcm); s_sfx_nsw_confirm.pcm = NULL;
    free(s_sfx_nsw_tab.pcm);     s_sfx_nsw_tab.pcm = NULL;
    free(s_sfx_nsw_back.pcm);    s_sfx_nsw_back.pcm = NULL;
    mpg123_exit();
}
void audio_set_sfx_enabled(bool enabled) {
    s_sfx_enabled = enabled;
}
static void apply_sfx_port_volume(void) {
    if (s_sfx_port < 0) return;
    int pct = s_sfx_vol_pct;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int v = (pct * pct * SCE_AUDIO_VOLUME_0DB) / 10000;
    if (v < 0) v = 0;
    if (v > SCE_AUDIO_VOLUME_0DB) v = SCE_AUDIO_VOLUME_0DB;
    int vols[2] = { v, v };
    sceAudioOutSetVolume(s_sfx_port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vols);
}
void audio_set_theme_sfx_enabled(bool enabled) {
    s_theme_sfx_enabled = enabled;
}
void audio_set_sfx_volume(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    s_sfx_vol_pct = percent;
    apply_sfx_port_volume();
}
void audio_set_deck_mode(bool enabled) {
    s_deck_mode = enabled;
}
void audio_set_view_style(int view_style) {
    s_view_style = view_style;
}
void audio_set_suspended(bool suspended) {
    s_suspended = suspended;
    sfx_wake();
    bgm_wake();
}
static void trigger_sfx(const SfxClip *clip, bool force) {
    if (!s_sfx_enabled || !s_running || s_suspended || !clip || !clip->pcm) return;
    uint32_t w = s_sfx_q_w;
    if ((w - s_sfx_q_r) >= SFX_QUEUE_SZ) return;
    s_sfx_q[w & SFX_QUEUE_MSK].clip = clip;
    s_sfx_q[w & SFX_QUEUE_MSK].force = force;
    __sync_synchronize();
    s_sfx_q_w = w + 1;
    sfx_wake();
}
void audio_play_click(void) {
    uint64_t now = sys_get_time_ms();
    if (now >= s_last_click_ms && (now - s_last_click_ms) < 45ULL) return;
    s_last_click_ms = now;
    const SfxClip *c = NULL;
    if (s_theme_sfx_enabled) {
        switch (s_view_style) {
            case VIEW_CARTRIDGE: c = NULL; break;
            case VIEW_DECKISH:
            case VIEW_FLIXISH:   c = s_sfx_deck_move.pcm ? &s_sfx_deck_move : NULL; break;
            case VIEW_NSWISH:    c = s_sfx_nsw_move.pcm  ? &s_sfx_nsw_move  : NULL; break;
            case VIEW_XISH:      c = s_sfx_xish_move.pcm ? &s_sfx_xish_move : NULL; break;
            case VIEW_PSISH:
            default:             c = s_sfx_ps_move.pcm   ? &s_sfx_ps_move   : NULL; break;
        }
    }
    if (!c) c = s_sfx_ps.pcm ? &s_sfx_ps : &s_sfx_click;
    trigger_sfx(c, false);
}
void audio_play_ps_click(void) {
    s_last_click_ms = sys_get_time_ms();
    const SfxClip *c = NULL;
    if (s_theme_sfx_enabled) {
        if (s_view_style == VIEW_CARTRIDGE) {
            c = NULL;
        } else if (s_view_style == VIEW_NSWISH && s_sfx_nsw_confirm.pcm) {
            c = &s_sfx_nsw_confirm;
        } else if (s_view_style == VIEW_XISH && s_sfx_xish_confirm.pcm) {
            c = &s_sfx_xish_confirm;
        } else if (s_sfx_confirm.pcm) {
            c = &s_sfx_confirm;
        }
    }
    if (!c) c = s_sfx_ps.pcm ? &s_sfx_ps : &s_sfx_click;
    trigger_sfx(c, true);
}
void audio_play_deck_tab(void) {
    if (s_theme_sfx_enabled && s_view_style == VIEW_NSWISH && s_sfx_nsw_tab.pcm) {
        trigger_sfx(&s_sfx_nsw_tab, false);
        return;
    }
    audio_play_click();
}
void audio_play_deck_modal(bool open) {
    if (s_theme_sfx_enabled && s_view_style == VIEW_NSWISH) {
        const SfxClip *c = open ? (s_sfx_nsw_tab.pcm ? &s_sfx_nsw_tab : NULL)
                                : (s_sfx_nsw_back.pcm ? &s_sfx_nsw_back : NULL);
        if (c) { trigger_sfx(c, true); return; }
    }
    audio_play_click();
}
void audio_play_deck_launch(void) {
    audio_play_ps_click();
}
void audio_wait_sfx_brief(unsigned int max_ms) {
    if (!s_sfx_enabled || !s_running || s_suspended || max_ms == 0) return;
    unsigned int elapsed = 0;
    sys_sleep_ms(20);
    elapsed += 20;
    while (elapsed < max_ms && s_running && !s_suspended) {
        bool busy = (s_sfx_q_r != s_sfx_q_w);
        if (!busy) {
            for (int i = 0; i < SFX_VOICES; i++) {
                if (s_active_sfx[i].active) { busy = true; break; }
            }
        }
        if (!busy) break;
        sys_sleep_ms(15);
        elapsed += 15;
    }
}
void audio_play_cart_insert(void) {
    if (s_sfx_cart_insert.pcm) trigger_sfx(&s_sfx_cart_insert, true);
    else audio_play_ps_click();
}
void audio_play_bgm(const char *path) {
    if (!s_running || !path || !path[0]) return;
    sceKernelLockMutex(s_audio_mutex, 1, NULL);
    stop_bgm_locked();
    if (ends_with_ci(path, ".ogg")) {
        int err = 0;
        s_bgm_ogg = stb_vorbis_open_filename(path, &err, NULL);
        if (s_bgm_ogg) {
            stb_vorbis_info info = stb_vorbis_get_info(s_bgm_ogg);
            s_bgm_rate = (int)info.sample_rate;
            s_bgm_channels = info.channels;
            s_bgm_kind = BGM_OGG;
        }
    } else if (ends_with_ci(path, ".mp3")) {
        int err = 0;
        s_bgm_mp3 = mpg123_new(NULL, &err);
        if (s_bgm_mp3) {
            mpg123_param(s_bgm_mp3, MPG123_FORCE_RATE, AUDIO_RATE, 0);
            mpg123_param(s_bgm_mp3, MPG123_FLAGS, MPG123_FORCE_STEREO, 0);
            if (mpg123_open(s_bgm_mp3, path) == MPG123_OK) {
                long rate = 0;
                int ch = 0, enc = 0;
                mpg123_getformat(s_bgm_mp3, &rate, &ch, &enc);
                s_bgm_rate = (int)rate;
                s_bgm_channels = ch;
                s_bgm_kind = BGM_MP3;
            } else {
                mpg123_delete(s_bgm_mp3);
                s_bgm_mp3 = NULL;
            }
        }
    }
    sceKernelUnlockMutex(s_audio_mutex, 1);
    if (s_bgm_kind != BGM_NONE && !s_suspended) bgm_wake();
}
void audio_stop_bgm(void) {
    if (!s_running) return;
    sceKernelLockMutex(s_audio_mutex, 1, NULL);
    stop_bgm_locked();
    sceKernelUnlockMutex(s_audio_mutex, 1);
}
bool audio_is_bgm_playing(void) {
    if (!s_running) return false;
    sceKernelLockMutex(s_audio_mutex, 1, NULL);
    bool playing = (s_bgm_kind != BGM_NONE);
    sceKernelUnlockMutex(s_audio_mutex, 1);
    return playing;
}
