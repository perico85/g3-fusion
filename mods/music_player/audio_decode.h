// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * audio_decode.h — Unified audio decoder (WAV, MP3 via minimp3, M4A/AAC via DJI libAACdec.so)
 *                  + linear stereo resampler + software volume + SELinux-safe USB-C ALSA playback.
 *
 * Designed for DJI Goggles 3 (zv902, Linux 5.4.123-rt59):
 *   - Outputs 44.1 kHz stereo 16-bit LE PCM (or USB-C DAC native 44.1/48 kHz)
 *   - Closes open SD-card file descriptors cleanly on pause/stop so plugging USB-C never triggers
 *     DJI's MTP killer.
 *   - USB-C ALSA playback uses HW_PARAMS + PREPARE + plain write() (matching dji_services SELinux).
 */
#ifndef MP_AUDIO_DECODE_H
#define MP_AUDIO_DECODE_H

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __linux__
#include <sound/asound.h>
#endif

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"
#include "mp4_muxer.h"
#include "music_logic.h"

/* ---- DJI libAACdec.so (Fraunhofer FDK-AAC already installed on Goggles 3) -- */

typedef struct { int rate, frame, channels; } mp_aac_info;

typedef struct {
    int loaded;
    void *(*open)(int transport, unsigned layers);
    int   (*config)(void *, uint8_t **, const unsigned *);
    int   (*fill)(void *, uint8_t **, const unsigned *, unsigned *left);
    int   (*decode)(void *, int16_t *, int size, unsigned flags);
    const mp_aac_info *(*stream)(void *);
    void  (*close)(void *);
    int   (*param)(void *, int param, int value);
} mp_aac_api;

static mp_aac_api g_aac_api;

static inline int mp_aac_load_api(void)
{
    if (g_aac_api.loaded > 0) return 0;
    if (g_aac_api.loaded < 0) return -1;
    void *lib = dlopen("libAACdec.so", RTLD_NOW);
    if (!lib) lib = dlopen("/system/lib64/libAACdec.so", RTLD_NOW);
    if (!lib) { g_aac_api.loaded = -1; return -1; }
    *(void **)&g_aac_api.open   = dlsym(lib, "aacDecoder_Open");
    *(void **)&g_aac_api.config = dlsym(lib, "aacDecoder_ConfigRaw");
    *(void **)&g_aac_api.fill   = dlsym(lib, "aacDecoder_Fill");
    *(void **)&g_aac_api.decode = dlsym(lib, "aacDecoder_DecodeFrame");
    *(void **)&g_aac_api.stream = dlsym(lib, "aacDecoder_GetStreamInfo");
    *(void **)&g_aac_api.close  = dlsym(lib, "aacDecoder_Close");
    *(void **)&g_aac_api.param  = dlsym(lib, "aacDecoder_SetParam");
    if (g_aac_api.open && g_aac_api.config && g_aac_api.fill &&
        g_aac_api.decode && g_aac_api.stream && g_aac_api.close) {
        g_aac_api.loaded = 1;
        return 0;
    }
    g_aac_api.loaded = -1;
    return -1;
}

/* ---- Unified Track Decoder ------------------------------------------------ */

#define MP_DEC_FIFO_FRAMES 8192

typedef struct {
    int       fmt;
    char      path[MP_PATH_MAX];
    int       src_rate;
    int       src_channels;
    int       dur_ms;
    int64_t   pos_src_frames;
    int       eof;

    /* WAV state */
    int       wav_fd;
    uint16_t  wav_bps;
    uint64_t  wav_data_off;
    uint64_t  wav_data_sz;
    uint64_t  wav_pos;

    /* MP3 state (minimp3) */
    int       mp3_fd;
    uint64_t  mp3_file_sz;
    uint64_t  mp3_file_pos;
    mp3dec_t  mp3;
    uint8_t   mp3_buf[16384];
    int       mp3_buf_used;
    int       mp3_buf_off;

    /* M4A / AAC state (mx_audio_src + libAACdec.so) */
    mx_audio_src aac_src;
    void     *aac_dec;
    uint32_t  aac_frame_idx;

    /* Decoded stereo PCM FIFO at src_rate */
    int16_t   fifo[MP_DEC_FIFO_FRAMES * 2];
    int       fifo_head;
    int       fifo_count;

    /* Resampler fractional accumulator (Q16 fixed-point) */
    uint64_t  resamp_phase_q16;
    int16_t   prev_l, prev_r;
} mp_decoder;

static inline void mp_dec_close(mp_decoder *d)
{
    if (!d) return;
    if (d->wav_fd >= 0) close(d->wav_fd);
    if (d->mp3_fd >= 0) close(d->mp3_fd);
    if (d->aac_dec && g_aac_api.close) g_aac_api.close(d->aac_dec);
    mx_audio_close(&d->aac_src);
    memset(d, 0, sizeof *d);
    d->wav_fd = -1;
    d->mp3_fd = -1;
    d->aac_src.fd = -1;
}

static inline void mp_dec_init(mp_decoder *d)
{
    memset(d, 0, sizeof *d);
    d->wav_fd = -1;
    d->mp3_fd = -1;
    d->aac_src.fd = -1;
}

static inline int mp_dec_open_wav(mp_decoder *d, const char *path)
{
    d->wav_fd = open(path, O_RDONLY | O_CLOEXEC);
    if (d->wav_fd < 0) return -1;
    struct stat st;
    if (fstat(d->wav_fd, &st) < 0 || st.st_size < 44) return -1;
    uint8_t rh[12];
    if (pread(d->wav_fd, rh, 12, 0) != 12 || memcmp(rh, "RIFF", 4) || memcmp(rh + 8, "WAVE", 4))
        return -1;
    uint64_t pos = 12, fsz = (uint64_t)st.st_size;
    while (pos + 8 <= fsz) {
        uint8_t ch[8];
        if (pread(d->wav_fd, ch, 8, (off_t)pos) != 8) break;
        uint32_t csz = (uint32_t)ch[4] | ((uint32_t)ch[5] << 8) | ((uint32_t)ch[6] << 16) | ((uint32_t)ch[7] << 24);
        if (!memcmp(ch, "fmt ", 4) && csz >= 16) {
            uint8_t fb[16];
            if (pread(d->wav_fd, fb, 16, (off_t)(pos + 8)) == 16) {
                uint16_t af = (uint16_t)(fb[0] | (fb[1] << 8));
                if (af != 1) return -1; /* PCM only */
                d->src_channels = (int)(fb[2] | (fb[3] << 8));
                d->src_rate = (int)((uint32_t)fb[4] | ((uint32_t)fb[5] << 8) | ((uint32_t)fb[6] << 16) | ((uint32_t)fb[7] << 24));
                d->wav_bps = (uint16_t)(fb[14] | (fb[15] << 8));
            }
        } else if (!memcmp(ch, "data", 4)) {
            d->wav_data_off = pos + 8;
            d->wav_data_sz = csz;
            if (d->wav_data_off + d->wav_data_sz > fsz) d->wav_data_sz = fsz - d->wav_data_off;
            break;
        }
        pos += 8ULL + csz + (csz & 1u);
    }
    if (d->src_rate < 8000 || d->src_channels < 1 || d->src_channels > 2 ||
        (d->wav_bps != 16 && d->wav_bps != 24 && d->wav_bps != 8) || !d->wav_data_sz)
        return -1;
    uint64_t ba = (uint64_t)d->src_channels * (uint64_t)(d->wav_bps / 8);
    d->dur_ms = (int)(((d->wav_data_sz / ba) * 1000ULL) / (uint64_t)d->src_rate);
    return 0;
}

static inline int mp_dec_refill_mp3_buf(mp_decoder *d)
{
    if (d->mp3_buf_off > 0) {
        int rem = d->mp3_buf_used - d->mp3_buf_off;
        if (rem > 0) memmove(d->mp3_buf, d->mp3_buf + d->mp3_buf_off, (size_t)rem);
        d->mp3_buf_used = rem > 0 ? rem : 0;
        d->mp3_buf_off = 0;
    }
    int space = (int)sizeof d->mp3_buf - d->mp3_buf_used;
    if (space <= 0 || d->mp3_file_pos >= d->mp3_file_sz) return 0;
    ssize_t r = pread(d->mp3_fd, d->mp3_buf + d->mp3_buf_used, (size_t)space, (off_t)d->mp3_file_pos);
    if (r > 0) {
        d->mp3_buf_used += (int)r;
        d->mp3_file_pos += (uint64_t)r;
        return (int)r;
    }
    return 0;
}

static inline int mp_dec_open_mp3(mp_decoder *d, const char *path)
{
    d->mp3_fd = open(path, O_RDONLY | O_CLOEXEC);
    if (d->mp3_fd < 0) return -1;
    struct stat st;
    if (fstat(d->mp3_fd, &st) < 0 || st.st_size < 128) return -1;
    d->mp3_file_sz = (uint64_t)st.st_size;
    d->mp3_file_pos = 0;

    /* Skip ID3v2 header */
    uint8_t id3[10];
    if (pread(d->mp3_fd, id3, 10, 0) == 10 && !memcmp(id3, "ID3", 3)) {
        d->mp3_file_pos = 10u + (((uint64_t)(id3[6] & 0x7fu) << 21) | ((uint64_t)(id3[7] & 0x7fu) << 14) |
                                 ((uint64_t)(id3[8] & 0x7fu) << 7) | (uint64_t)(id3[9] & 0x7fu));
        if (id3[5] & 0x10u) d->mp3_file_pos += 10u;
    }
    mp3dec_init(&d->mp3);
    mp_dec_refill_mp3_buf(d);

    /* Probe first frame to learn rate/channels/bitrate */
    mp3dec_frame_info_t info;
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    int samples = 0;
    for (int tries = 0; tries < 16 && samples == 0; tries++) {
        if (d->mp3_buf_used - d->mp3_buf_off < 2048) mp_dec_refill_mp3_buf(d);
        int avail = d->mp3_buf_used - d->mp3_buf_off;
        if (avail <= 0) break;
        samples = mp3dec_decode_frame(&d->mp3, d->mp3_buf + d->mp3_buf_off, avail, pcm, &info);
        if (info.frame_bytes == 0) break;
        d->mp3_buf_off += info.frame_bytes;
    }
    if (samples <= 0 || info.hz < 8000 || info.channels < 1) return -1;
    d->src_rate = info.hz;
    d->src_channels = info.channels;
    uint64_t audio_bytes = d->mp3_file_sz > d->mp3_file_pos ? d->mp3_file_sz - d->mp3_file_pos : d->mp3_file_sz;
    if (info.bitrate_kbps > 0)
        d->dur_ms = (int)((audio_bytes * 8ULL) / (uint64_t)info.bitrate_kbps);
    /* Push initial decoded samples into FIFO */
    for (int i = 0; i < samples && d->fifo_count < MP_DEC_FIFO_FRAMES; i++) {
        int idx = (d->fifo_head + d->fifo_count) % MP_DEC_FIFO_FRAMES;
        d->fifo[idx * 2]     = pcm[i * info.channels];
        d->fifo[idx * 2 + 1] = pcm[i * info.channels + (info.channels > 1 ? 1 : 0)];
        d->fifo_count++;
    }
    return 0;
}

static inline int mp_dec_open_aac(mp_decoder *d, const char *path, int fmt)
{
    int r = (fmt == MP_FMT_AAC) ? mx_open_adts_aac(&d->aac_src, path) : mx_open_m4a(&d->aac_src, path);
    if (r < 0 || d->aac_src.nframes == 0) return -1;
    d->src_rate = (int)d->aac_src.sample_rate;
    d->src_channels = (int)d->aac_src.channels;
    d->dur_ms = (int)(((uint64_t)d->aac_src.nframes * (uint64_t)d->aac_src.samples_per_frame * 1000ULL) /
                      (uint64_t)d->aac_src.sample_rate);
    if (mp_aac_load_api() == 0 && d->aac_src.asc_len > 0) {
        d->aac_dec = g_aac_api.open(0, 1); /* TT_MP4_RAW */
        if (d->aac_dec) {
            if (g_aac_api.param) {
                g_aac_api.param(d->aac_dec, 0x0004, 0);
                g_aac_api.param(d->aac_dec, 0x0100, 1);
            }
            uint8_t *asc = d->aac_src.asc;
            unsigned asc_len = d->aac_src.asc_len;
            if (g_aac_api.config(d->aac_dec, &asc, &asc_len) != 0) {
                g_aac_api.close(d->aac_dec);
                d->aac_dec = NULL;
            }
        }
    }
    return 0; /* Even without libAACdec.so on host, metadata/duration/clock works cleanly */
}

static inline int mp_dec_open(mp_decoder *d, const char *path, int fmt)
{
    mp_dec_close(d);
    if (!path || !*path) return -1;
    d->fmt = fmt;
    snprintf(d->path, sizeof d->path, "%s", path);
    int r = -1;
    if (fmt == MP_FMT_WAV) r = mp_dec_open_wav(d, path);
    else if (fmt == MP_FMT_MP3) r = mp_dec_open_mp3(d, path);
    else if (fmt == MP_FMT_M4A || fmt == MP_FMT_AAC) r = mp_dec_open_aac(d, path, fmt);
    if (r < 0) { mp_dec_close(d); return -1; }
    return 0;
}

static inline int mp_dec_fill_fifo(mp_decoder *d)
{
    if (d->eof) return 0;
    if (d->fmt == MP_FMT_WAV) {
        uint32_t ba = (uint32_t)d->src_channels * (uint32_t)(d->wav_bps / 8);
        int want = MP_DEC_FIFO_FRAMES - d->fifo_count;
        if (want > 1024) want = 1024;
        uint64_t avail_bytes = d->wav_data_sz - d->wav_pos;
        if (avail_bytes < ba) { d->eof = 1; return 0; }
        size_t to_read = (size_t)want * ba;
        if (to_read > avail_bytes) to_read = (size_t)(avail_bytes / ba) * ba;
        uint8_t raw[1024 * 6];
        if (to_read > sizeof raw) to_read = (sizeof raw / ba) * ba;
        ssize_t r = pread(d->wav_fd, raw, to_read, (off_t)(d->wav_data_off + d->wav_pos));
        if (r < (ssize_t)ba) { d->eof = 1; return 0; }
        d->wav_pos += (uint64_t)r;
        int frames = (int)((size_t)r / ba);
        for (int i = 0; i < frames; i++) {
            int16_t L = 0, R = 0;
            const uint8_t *p = raw + (size_t)i * ba;
            if (d->wav_bps == 16) {
                L = (int16_t)(p[0] | (p[1] << 8));
                R = d->src_channels > 1 ? (int16_t)(p[2] | (p[3] << 8)) : L;
            } else if (d->wav_bps == 24) {
                L = (int16_t)(p[1] | (p[2] << 8));
                R = d->src_channels > 1 ? (int16_t)(p[4] | (p[5] << 8)) : L;
            } else {
                L = (int16_t)(((int)p[0] - 128) << 8);
                R = d->src_channels > 1 ? (int16_t)(((int)p[1] - 128) << 8) : L;
            }
            int idx = (d->fifo_head + d->fifo_count) % MP_DEC_FIFO_FRAMES;
            d->fifo[idx * 2] = L;
            d->fifo[idx * 2 + 1] = R;
            d->fifo_count++;
        }
        return frames;
    }

    if (d->fmt == MP_FMT_MP3) {
        if (d->mp3_buf_used - d->mp3_buf_off < 4096) mp_dec_refill_mp3_buf(d);
        int avail = d->mp3_buf_used - d->mp3_buf_off;
        if (avail <= 0) { d->eof = 1; return 0; }
        mp3dec_frame_info_t info;
        int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
        int samples = mp3dec_decode_frame(&d->mp3, d->mp3_buf + d->mp3_buf_off, avail, pcm, &info);
        if (info.frame_bytes <= 0) { d->eof = 1; return 0; }
        d->mp3_buf_off += info.frame_bytes;
        if (samples > 0 && info.channels >= 1) {
            for (int i = 0; i < samples && d->fifo_count < MP_DEC_FIFO_FRAMES; i++) {
                int idx = (d->fifo_head + d->fifo_count) % MP_DEC_FIFO_FRAMES;
                d->fifo[idx * 2]     = pcm[i * info.channels];
                d->fifo[idx * 2 + 1] = pcm[i * info.channels + (info.channels > 1 ? 1 : 0)];
                d->fifo_count++;
            }
            return samples;
        }
        return 1; /* skipped metadata frame, caller can loop */
    }

    if (d->fmt == MP_FMT_M4A || d->fmt == MP_FMT_AAC) {
        if (d->aac_frame_idx >= d->aac_src.nframes) { d->eof = 1; return 0; }
        uint32_t fi = d->aac_frame_idx++;
        int spf = (int)d->aac_src.samples_per_frame;
        if (!d->aac_dec) {
            /* Graceful silence fallback if libAACdec.so unavailable (e.g. host test) */
            for (int i = 0; i < spf && d->fifo_count < MP_DEC_FIFO_FRAMES; i++) {
                int idx = (d->fifo_head + d->fifo_count) % MP_DEC_FIFO_FRAMES;
                d->fifo[idx * 2] = 0; d->fifo[idx * 2 + 1] = 0;
                d->fifo_count++;
            }
            return spf;
        }
        uint32_t sz = d->aac_src.sizes[fi];
        if (sz == 0 || sz > 8192) return 1;
        uint8_t raw[8192], *bp = raw;
        if (pread(d->aac_src.fd, raw, sz, (off_t)d->aac_src.offsets[fi]) != (ssize_t)sz) {
            d->eof = 1; return 0;
        }
        unsigned size = sz, left = sz;
        int16_t pcm[2048 * 8];
        if (g_aac_api.fill(d->aac_dec, &bp, &size, &left) == 0 &&
            g_aac_api.decode(d->aac_dec, pcm, (int)(sizeof pcm / sizeof pcm[0]), 0) == 0) {
            const mp_aac_info *inf = g_aac_api.stream(d->aac_dec);
            if (inf && inf->rate >= 8000 && inf->frame > 0 && inf->frame <= 2048 && inf->channels >= 1 && inf->channels <= 8) {
                d->src_rate = inf->rate;
                for (int i = 0; i < inf->frame && d->fifo_count < MP_DEC_FIFO_FRAMES; i++) {
                    int idx = (d->fifo_head + d->fifo_count) % MP_DEC_FIFO_FRAMES;
                    d->fifo[idx * 2]     = pcm[i * inf->channels];
                    d->fifo[idx * 2 + 1] = pcm[i * inf->channels + (inf->channels > 1 ? 1 : 0)];
                    d->fifo_count++;
                }
                return inf->frame;
            }
        }
        return 1;
    }
    return 0;
}

/* Render `out_frames` stereo 16-bit PCM frames at `out_rate` with `vol_pct` (0..100).
 * Returns number of frames rendered (short count or 0 means EOF). */
static inline int mp_dec_read_pcm(mp_decoder *d, int16_t *out, int out_frames, int out_rate, int vol_pct)
{
    if (!d || d->src_rate <= 0 || out_rate <= 0) return 0;
    uint64_t step_q16 = ((uint64_t)d->src_rate << 16) / (uint64_t)out_rate;
    int32_t gain_q12 = (vol_pct <= 0) ? 0 : (vol_pct >= 100) ? 4096 : (vol_pct * vol_pct * 4096) / 10000;
    int rendered = 0;

    while (rendered < out_frames) {
        while (d->fifo_count < 2 && !d->eof) {
            if (mp_dec_fill_fifo(d) == 0 && d->eof) break;
        }
        if (d->fifo_count == 0) break;

        uint32_t frac = (uint32_t)(d->resamp_phase_q16 & 0xFFFFu);
        int idx0 = d->fifo_head;
        int16_t l0 = d->prev_l, r0 = d->prev_r;
        int16_t l1 = d->fifo[idx0 * 2], r1 = d->fifo[idx0 * 2 + 1];

        int32_t sl = l0 + (int32_t)(((int64_t)(l1 - l0) * (int64_t)frac) >> 16);
        int32_t sr = r0 + (int32_t)(((int64_t)(r1 - r0) * (int64_t)frac) >> 16);
        sl = (sl * gain_q12) >> 12;
        sr = (sr * gain_q12) >> 12;
        if (sl > 32767) sl = 32767; else if (sl < -32768) sl = -32768;
        if (sr > 32767) sr = 32767; else if (sr < -32768) sr = -32768;
        out[rendered * 2]     = (int16_t)sl;
        out[rendered * 2 + 1] = (int16_t)sr;
        rendered++;

        d->resamp_phase_q16 += step_q16;
        while (d->resamp_phase_q16 >= 0x10000ULL && d->fifo_count > 0) {
            d->resamp_phase_q16 -= 0x10000ULL;
            d->prev_l = d->fifo[d->fifo_head * 2];
            d->prev_r = d->fifo[d->fifo_head * 2 + 1];
            d->fifo_head = (d->fifo_head + 1) % MP_DEC_FIFO_FRAMES;
            d->fifo_count--;
            d->pos_src_frames++;
        }
    }
    return rendered;
}

static inline int mp_dec_pos_ms(const mp_decoder *d)
{
    if (!d || d->src_rate <= 0) return 0;
    return (int)((d->pos_src_frames * 1000LL) / d->src_rate);
}

/* Best-effort fast seek to target_ms right after reopening a paused track. */
static inline void mp_dec_seek_ms(mp_decoder *d, int target_ms)
{
    if (!d || target_ms <= 0 || d->src_rate <= 0) return;
    d->fifo_head = d->fifo_count = 0;
    d->resamp_phase_q16 = 0;
    d->prev_l = d->prev_r = 0;
    d->eof = 0;
    if (d->fmt == MP_FMT_WAV) {
        uint64_t ba = (uint64_t)d->src_channels * (uint64_t)(d->wav_bps / 8);
        uint64_t frame = ((uint64_t)target_ms * (uint64_t)d->src_rate) / 1000ULL;
        uint64_t byte_off = frame * ba;
        if (byte_off >= d->wav_data_sz) byte_off = 0;
        d->wav_pos = byte_off;
        d->pos_src_frames = (int64_t)(byte_off / ba);
    } else if (d->fmt == MP_FMT_M4A || d->fmt == MP_FMT_AAC) {
        if (d->aac_src.samples_per_frame > 0 && d->aac_src.nframes > 0) {
            uint64_t sample = ((uint64_t)target_ms * (uint64_t)d->src_rate) / 1000ULL;
            uint32_t fi = (uint32_t)(sample / d->aac_src.samples_per_frame);
            if (fi >= d->aac_src.nframes) fi = 0;
            d->aac_frame_idx = fi;
            d->pos_src_frames = (int64_t)fi * (int64_t)d->aac_src.samples_per_frame;
        }
    } else if (d->fmt == MP_FMT_MP3 && d->dur_ms > 0) {
        uint64_t approx = ((uint64_t)target_ms * d->mp3_file_sz) / (uint64_t)d->dur_ms;
        if (approx < d->mp3_file_sz) {
            d->mp3_file_pos = approx;
            d->mp3_buf_used = d->mp3_buf_off = 0;
            mp3dec_init(&d->mp3);
            d->pos_src_frames = ((int64_t)target_ms * (int64_t)d->src_rate) / 1000LL;
        }
    }
}

/* ---- SELinux-Safe USB-C ALSA Playback (/dev/snd/pcmC*D0p) ----------------- */

typedef struct {
    int fd;
    int card;
    int rate;
} mp_usbc_alsa;

static inline void mp_usbc_close(mp_usbc_alsa *a)
{
    if (a && a->fd >= 0) close(a->fd);
    if (a) { a->fd = -1; a->card = -1; a->rate = 0; }
}

#ifdef __linux__
static inline void mp_alsa_set_mask(struct snd_pcm_hw_params *h, int param, unsigned v)
{
    struct snd_mask *m = &h->masks[param - SNDRV_PCM_HW_PARAM_FIRST_MASK];
    memset(m, 0, sizeof *m);
    m->bits[v / 32] = 1u << (v % 32);
}

static inline void mp_alsa_set_range(struct snd_pcm_hw_params *h, int param, unsigned mn, unsigned mx)
{
    struct snd_interval *i = &h->intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
    i->min = mn; i->max = mx; i->integer = 1;
}

static inline int mp_alsa_cfg(int fd, unsigned rate)
{
    struct snd_pcm_hw_params h;
    memset(&h, 0, sizeof h);
    for (size_t i = 0; i < sizeof h.masks / sizeof h.masks[0]; i++) memset(&h.masks[i], 0xff, sizeof h.masks[i]);
    for (size_t i = 0; i < sizeof h.intervals / sizeof h.intervals[0]; i++) h.intervals[i].max = ~0u;
    h.rmask = ~0u;
    h.info = ~0u;
    mp_alsa_set_mask(&h, SNDRV_PCM_HW_PARAM_ACCESS, (unsigned)SNDRV_PCM_ACCESS_RW_INTERLEAVED);
    mp_alsa_set_mask(&h, SNDRV_PCM_HW_PARAM_FORMAT, (unsigned)SNDRV_PCM_FORMAT_S16_LE);
    mp_alsa_set_range(&h, SNDRV_PCM_HW_PARAM_CHANNELS, 2u, 2u);
    mp_alsa_set_range(&h, SNDRV_PCM_HW_PARAM_RATE, rate, rate);
    mp_alsa_set_range(&h, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, rate / 50u, rate / 10u);
    mp_alsa_set_range(&h, SNDRV_PCM_HW_PARAM_BUFFER_SIZE, rate / 10u, rate / 2u);
    return ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &h);
}

static inline int mp_usbc_open(mp_usbc_alsa *a)
{
    a->fd = -1; a->card = -1; a->rate = 0;
    for (int c = 0; c < 8; c++) {
        char p[96];
        snprintf(p, sizeof p, "/proc/asound/card%d/usbid", c);
        if (access(p, F_OK) != 0) continue;
        snprintf(p, sizeof p, "/dev/snd/pcmC%dD0p", c);
        if (access(p, F_OK) != 0) continue;
        int fd = open(p, O_RDWR | O_CLOEXEC);
        if (fd < 0) continue;
        static const unsigned RATES[2] = { 44100u, 48000u };
        for (int ri = 0; ri < 2; ri++) {
            if (mp_alsa_cfg(fd, RATES[ri]) == 0 && ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) == 0) {
                a->fd = fd; a->card = c; a->rate = (int)RATES[ri];
                return 0;
            }
        }
        close(fd);
    }
    return -1;
}

static inline int mp_usbc_write(mp_usbc_alsa *a, const int16_t *pcm, int frames)
{
    if (!a || a->fd < 0 || frames <= 0) return -1;
    size_t bytes = (size_t)frames * 4u;
    ssize_t w = write(a->fd, pcm, bytes);
    if (w < 0 && errno == EPIPE) {
        if (ioctl(a->fd, SNDRV_PCM_IOCTL_PREPARE) == 0)
            w = write(a->fd, pcm, bytes);
    }
    return (w == (ssize_t)bytes) ? 0 : -1;
}
#else
static inline int mp_usbc_open(mp_usbc_alsa *a) { a->fd = -1; a->card = -1; a->rate = 0; return -1; }
static inline int mp_usbc_write(mp_usbc_alsa *a, const int16_t *pcm, int frames) { (void)a; (void)pcm; (void)frames; return -1; }
#endif

#endif /* MP_AUDIO_DECODE_H */
