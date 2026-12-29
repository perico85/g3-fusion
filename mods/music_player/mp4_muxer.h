// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * mp4_muxer.h — Pure C99 lossless ISO-BMFF / MP4 audio-track muxer for DJI O4 DVR videos.
 *
 * Copies the original DJI Goggles 3 / O4 Air Unit video stream bit-for-bit (zero H.264/HEVC
 * re-encoding, preserves HDR colr/avcC/hvcC/ctts/stss/djmd tracks and supports >4 GB files
 * via 64-bit mdat + co64), and injects a synchronized audio track from:
 *   - .m4a / .mp4 (AAC-LC frames + AudioSpecificConfig copied losslessly)
 *   - .aac (ADTS frames stripped cleanly to raw AAC-LC + synthesized AudioSpecificConfig)
 *   - .mp3 (MPEG-1/2 Layer III frames packaged as ISO/IEC 14496-14 mp4a esds OTI 0x6B/0x69)
 *
 * Audio starts at `start_offset_ms` (matching the exact song position when DVR started) and
 * seamlessly loops from the beginning if the flight recording is longer than the remaining track,
 * stopping cleanly at the exact video duration.
 *
 * For .wav sources, provides `mp4_write_synced_wav()` to emit a frame-accurate DJI_nnnn.WAV
 * sidecar without touching the video.
 *
 * Atomic output: writes to a temporary file beside the destination and renames only on success.
 */
#ifndef MP_MP4_MUXER_H
#define MP_MP4_MUXER_H

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---- Big-Endian / Buffer Helpers ------------------------------------------ */

static inline uint16_t mx_u16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static inline uint32_t mx_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static inline uint64_t mx_u64(const uint8_t *p)
{
    return ((uint64_t)mx_u32(p) << 32) | mx_u32(p + 4);
}

static inline void mx_put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v;
}

static inline void mx_put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

static inline void mx_put64(uint8_t *p, uint64_t v)
{
    mx_put32(p, (uint32_t)(v >> 32));
    mx_put32(p + 4, (uint32_t)v);
}

typedef struct {
    uint8_t *data;
    size_t   len;
    size_t   cap;
    int      err;
} mx_buf;

static inline void mx_buf_free(mx_buf *b)
{
    free(b->data);
    b->data = NULL; b->len = b->cap = 0; b->err = 0;
}

static inline int mx_buf_reserve(mx_buf *b, size_t extra)
{
    if (b->err) return -1;
    if (b->len + extra <= b->cap) return 0;
    size_t ncap = b->cap ? b->cap * 2 : 1024;
    while (ncap < b->len + extra) {
        if (ncap > (size_t)128 << 20) { b->err = 1; return -1; }
        ncap *= 2;
    }
    uint8_t *nd = (uint8_t *)realloc(b->data, ncap);
    if (!nd) { b->err = 1; return -1; }
    b->data = nd;
    b->cap = ncap;
    return 0;
}

static inline void mx_wbytes(mx_buf *b, const void *src, size_t n)
{
    if (n == 0 || mx_buf_reserve(b, n) < 0) return;
    memcpy(b->data + b->len, src, n);
    b->len += n;
}

static inline void mx_w8(mx_buf *b, uint8_t v) { mx_wbytes(b, &v, 1); }

static inline void mx_w16(mx_buf *b, uint16_t v)
{
    uint8_t t[2]; mx_put16(t, v); mx_wbytes(b, t, 2);
}

static inline void mx_w32(mx_buf *b, uint32_t v)
{
    uint8_t t[4]; mx_put32(t, v); mx_wbytes(b, t, 4);
}

static inline void mx_w64(mx_buf *b, uint64_t v)
{
    uint8_t t[8]; mx_put64(t, v); mx_wbytes(b, t, 8);
}

static inline void mx_wzeros(mx_buf *b, size_t n)
{
    if (n == 0 || mx_buf_reserve(b, n) < 0) return;
    memset(b->data + b->len, 0, n);
    b->len += n;
}

static inline size_t mx_box_begin(mx_buf *b, const char type[4])
{
    size_t pos = b->len;
    mx_w32(b, 0);
    mx_wbytes(b, type, 4);
    return pos;
}

static inline void mx_box_end(mx_buf *b, size_t pos)
{
    if (b->err || pos + 8 > b->len) return;
    mx_put32(b->data + pos, (uint32_t)(b->len - pos));
}

/* ---- Box Navigation in Memory --------------------------------------------- */

/* Iterates child boxes inside [base, base+len). Returns offset after header, sets *body_len. */
static inline int mx_next_box(const uint8_t *base, size_t len, size_t *cursor,
                              char type[4], size_t *box_start, size_t *body_off, size_t *body_len)
{
    if (*cursor + 8 > len) return 0;
    size_t pos = *cursor;
    uint64_t sz = mx_u32(base + pos);
    size_t hdr = 8;
    memcpy(type, base + pos + 4, 4);
    if (sz == 1) {
        if (pos + 16 > len) return 0;
        sz = mx_u64(base + pos + 8);
        hdr = 16;
    } else if (sz == 0) {
        sz = len - pos;
    }
    if (sz < hdr || pos + sz > len) return 0;
    *box_start = pos;
    *body_off = pos + hdr;
    *body_len = (size_t)(sz - hdr);
    *cursor = pos + (size_t)sz;
    return 1;
}

static inline const uint8_t *mx_find_box(const uint8_t *p, size_t len, const char type[4], int index, size_t *out_len)
{
    size_t cur = 0, bs, bo, bl;
    char t[4];
    while (mx_next_box(p, len, &cur, t, &bs, &bo, &bl)) {
        if (!memcmp(t, type, 4) && index-- == 0) {
            if (out_len) *out_len = bl;
            return p + bo;
        }
    }
    return NULL;
}

/* ---- Audio Source Frame Index (M4A / ADTS AAC / MP3) ---------------------- */

typedef struct {
    int       fd;
    uint8_t   oti;               /* 0x40 AAC-LC, 0x6B MPEG-1 MP3, 0x69 MPEG-2 MP3 */
    uint32_t  sample_rate;
    uint16_t  channels;
    uint32_t  samples_per_frame; /* 1024 for AAC-LC, 1152 or 576 for MP3 */
    uint8_t   asc[32];           /* AudioSpecificConfig (for AAC) */
    uint8_t   asc_len;
    uint32_t  avg_bitrate;
    uint32_t  max_bitrate;
    uint32_t  nframes;
    uint64_t *offsets;
    uint32_t *sizes;
} mx_audio_src;

static inline void mx_audio_close(mx_audio_src *s)
{
    if (!s) return;
    if (s->fd >= 0) close(s->fd);
    free(s->offsets);
    free(s->sizes);
    memset(s, 0, sizeof *s);
    s->fd = -1;
}

/* Parse esds descriptors (tags 3 -> 4 -> 5) to extract AudioSpecificConfig & OTI. */
static inline int mx_parse_esds(const uint8_t *p, size_t n, uint8_t *oti, uint8_t *asc, uint8_t *asc_len)
{
    if (n < 6) return -1;
    size_t i = 4; /* skip version + flags */
    *oti = 0x40;
    *asc_len = 0;
    while (i < n) {
        uint8_t tag = p[i++];
        size_t dlen = 0;
        for (int k = 0; k < 4 && i < n; k++) {
            uint8_t b = p[i++];
            dlen = (dlen << 7) | (b & 0x7fu);
            if (!(b & 0x80u)) break;
        }
        if (i + dlen > n) break;
        if (tag == 0x03) { /* ES_DescrTag */
            if (dlen < 3) return -1;
            uint8_t flags = p[i + 2];
            i += 3;
            if (flags & 0x80u) i += 2;
            if (flags & 0x40u) { if (i < n) i += 1u + p[i]; }
            if (flags & 0x20u) i += 2;
        } else if (tag == 0x04) { /* DecoderConfigDescrTag */
            if (dlen < 13) return -1;
            *oti = p[i];
            i += 13;
        } else if (tag == 0x05) { /* DecSpecificInfoTag */
            if (dlen > 0 && dlen <= 32) {
                memcpy(asc, p + i, dlen);
                *asc_len = (uint8_t)dlen;
            }
            return 0;
        } else {
            i += dlen;
        }
    }
    return (*oti == 0x6B || *oti == 0x69 || *asc_len > 0) ? 0 : -1;
}

static inline int mx_open_m4a(mx_audio_src *s, const char *path)
{
    memset(s, 0, sizeof *s);
    s->fd = open(path, O_RDONLY | O_CLOEXEC);
    if (s->fd < 0) return -1;
    struct stat st;
    if (fstat(s->fd, &st) < 0 || !S_ISREG(st.st_mode)) goto fail;
    uint64_t fsz = (uint64_t)st.st_size;

    uint64_t pos = 0;
    uint8_t *moov = NULL;
    size_t moov_len = 0;
    while (pos + 8 <= fsz) {
        uint8_t h[16];
        ssize_t r = pread(s->fd, h, (pos + 16 <= fsz) ? 16 : 8, (off_t)pos);
        if (r < 8) break;
        uint64_t sz = mx_u32(h);
        uint64_t hdr = 8;
        if (sz == 1) {
            if (r < 16) break;
            sz = mx_u64(h + 8);
            hdr = 16;
        } else if (sz == 0) {
            sz = fsz - pos;
        }
        if (sz < hdr || pos + sz > fsz) break;
        if (!memcmp(h + 4, "moov", 4)) {
            if (sz - hdr > (64u << 20)) goto fail;
            moov_len = (size_t)(sz - hdr);
            moov = (uint8_t *)malloc(moov_len);
            if (!moov || pread(s->fd, moov, moov_len, (off_t)(pos + hdr)) != (ssize_t)moov_len) {
                free(moov); goto fail;
            }
            break;
        }
        pos += sz;
    }
    if (!moov) goto fail;

    int ok = 0;
    for (int k = 0; !ok; k++) {
        size_t lt, lm, lh, lmd, li, ls;
        const uint8_t *trak = mx_find_box(moov, moov_len, "trak", k, &lt);
        if (!trak) break;
        const uint8_t *mdia = mx_find_box(trak, lt, "mdia", 0, &lm);
        const uint8_t *hdlr = mdia ? mx_find_box(mdia, lm, "hdlr", 0, &lh) : NULL;
        if (!hdlr || lh < 12 || memcmp(hdlr + 8, "soun", 4) != 0) continue;

        const uint8_t *mdhd = mx_find_box(mdia, lm, "mdhd", 0, &lmd);
        if (mdhd && lmd >= 24) {
            if (mdhd[0] == 1 && lmd >= 32) s->sample_rate = mx_u32(mdhd + 20);
            else s->sample_rate = mx_u32(mdhd + 12);
        }

        const uint8_t *minf = mx_find_box(mdia, lm, "minf", 0, &li);
        const uint8_t *stbl = minf ? mx_find_box(minf, li, "stbl", 0, &ls) : NULL;
        if (!stbl) continue;

        size_t lsd, lsz, lsc, lco, lts;
        const uint8_t *stsd = mx_find_box(stbl, ls, "stsd", 0, &lsd);
        const uint8_t *stsz = mx_find_box(stbl, ls, "stsz", 0, &lsz);
        const uint8_t *stsc = mx_find_box(stbl, ls, "stsc", 0, &lsc);
        const uint8_t *stts = mx_find_box(stbl, ls, "stts", 0, &lts);
        const uint8_t *co = mx_find_box(stbl, ls, "stco", 0, &lco);
        int is64 = 0;
        if (!co) { co = mx_find_box(stbl, ls, "co64", 0, &lco); is64 = 1; }
        if (!stsd || !stsz || !stsc || !co || lsd < 44 || lsz < 12 || lsc < 8 || lco < 8) continue;

        /* Sample entry inside stsd starts at offset 8 */
        if (memcmp(stsd + 12, "mp4a", 4) != 0) continue;
        s->channels = mx_u16(stsd + 8 + 24);
        if (s->channels < 1 || s->channels > 8) s->channels = 2;
        uint32_t sd_sr = mx_u32(stsd + 8 + 32) >> 16;
        if (s->sample_rate == 0 && sd_sr > 0) s->sample_rate = sd_sr;
        if (s->sample_rate == 0) s->sample_rate = 44100;

        /* Locate esds inside mp4a entry (offset 8 + 36) */
        size_t lesds = 0;
        const uint8_t *esds = NULL;
        if (lsd > 44) esds = mx_find_box(stsd + 44, lsd - 44, "esds", 0, &lesds);
        if (!esds) {
            for (size_t i = 16; i + 8 < lsd; i++) {
                if (!memcmp(stsd + i, "esds", 4)) {
                    esds = stsd + i + 4;
                    lesds = lsd - i - 4;
                    break;
                }
            }
        }
        if (!esds || mx_parse_esds(esds, lesds, &s->oti, s->asc, &s->asc_len) < 0) continue;

        s->samples_per_frame = 1024;
        if (stts && lts >= 16) {
            uint32_t delta = mx_u32(stts + 12);
            if (delta >= 256 && delta <= 4096) s->samples_per_frame = delta;
        }

        uint32_t same = mx_u32(stsz + 4);
        uint32_t frames = mx_u32(stsz + 8);
        uint32_t runs = mx_u32(stsc + 4);
        uint32_t chunks = mx_u32(co + 4);
        size_t cw = is64 ? 8 : 4;
        if (!frames || frames > (4u << 20) || (!same && frames > (lsz - 12) / 4) ||
            !runs || runs > (lsc - 8) / 12 || chunks > (lco - 8) / cw) continue;

        s->offsets = (uint64_t *)malloc((size_t)frames * sizeof(uint64_t));
        s->sizes   = (uint32_t *)malloc((size_t)frames * sizeof(uint32_t));
        if (!s->offsets || !s->sizes) continue;

        uint32_t f = 0, r = 0;
        uint64_t total_bytes = 0;
        for (uint32_t c = 0; c < chunks && f < frames; c++) {
            while (r + 1 < runs && mx_u32(stsc + 8 + 12 * (size_t)(r + 1)) <= c + 1) r++;
            uint64_t at = is64 ? mx_u64(co + 8 + 8 * (size_t)c) : mx_u32(co + 8 + 4 * (size_t)c);
            uint32_t spc = mx_u32(stsc + 8 + 12 * (size_t)r + 4);
            for (uint32_t j = 0; j < spc && f < frames; j++, f++) {
                uint32_t sz = same ? same : mx_u32(stsz + 12 + 4 * (size_t)f);
                s->offsets[f] = at;
                s->sizes[f] = sz;
                at += sz;
                total_bytes += sz;
            }
        }
        s->nframes = f;
        if (f > 0) {
            double dur_s = (double)f * (double)s->samples_per_frame / (double)s->sample_rate;
            s->avg_bitrate = dur_s > 0.1 ? (uint32_t)((double)total_bytes * 8.0 / dur_s) : 128000;
            s->max_bitrate = s->avg_bitrate + s->avg_bitrate / 2;
            ok = 1;
        }
    }
    free(moov);
    if (ok) return 0;
fail:
    mx_audio_close(s);
    return -1;
}

static inline int mx_open_adts_aac(mx_audio_src *s, const char *path)
{
    static const uint32_t SR_TAB[16] = {
        96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050,
        16000, 12000, 11025, 8000, 7350, 0, 0, 0
    };
    memset(s, 0, sizeof *s);
    s->fd = open(path, O_RDONLY | O_CLOEXEC);
    if (s->fd < 0) return -1;
    struct stat st;
    if (fstat(s->fd, &st) < 0 || !S_ISREG(st.st_mode)) goto fail;
    uint64_t fsz = (uint64_t)st.st_size;

    uint32_t cap = 1024;
    s->offsets = (uint64_t *)malloc(cap * sizeof(uint64_t));
    s->sizes   = (uint32_t *)malloc(cap * sizeof(uint32_t));
    if (!s->offsets || !s->sizes) goto fail;

    uint64_t pos = 0, total_bytes = 0;
    /* Skip ID3v2 tag if present */
    uint8_t id3[10];
    if (pread(s->fd, id3, 10, 0) == 10 && !memcmp(id3, "ID3", 3)) {
        pos = 10u + (((uint64_t)(id3[6] & 0x7fu) << 21) | ((uint64_t)(id3[7] & 0x7fu) << 14) |
                     ((uint64_t)(id3[8] & 0x7fu) << 7) | (uint64_t)(id3[9] & 0x7fu));
    }

    while (pos + 7 <= fsz) {
        uint8_t h[7];
        if (pread(s->fd, h, 7, (off_t)pos) != 7) break;
        if (h[0] != 0xFF || (h[1] & 0xF6) != 0xF0) { pos++; continue; }
        uint32_t flen = ((uint32_t)(h[3] & 0x03) << 11) | ((uint32_t)h[4] << 3) | ((uint32_t)h[5] >> 5);
        uint32_t hlen = (h[1] & 0x01) ? 7u : 9u;
        if (flen <= hlen || pos + flen > fsz) break;
        if (s->nframes == 0) {
            uint8_t profile = (uint8_t)((h[2] >> 6) + 1);
            uint8_t sr_idx  = (uint8_t)((h[2] >> 2) & 0x0F);
            uint8_t ch      = (uint8_t)(((h[2] & 0x01) << 2) | (h[3] >> 6));
            if (!SR_TAB[sr_idx] || ch == 0) goto fail;
            s->oti = 0x40;
            s->sample_rate = SR_TAB[sr_idx];
            s->channels = ch;
            s->samples_per_frame = 1024;
            uint16_t asc16 = (uint16_t)(((uint16_t)profile << 11) | ((uint16_t)sr_idx << 7) | ((uint16_t)ch << 3));
            s->asc[0] = (uint8_t)(asc16 >> 8);
            s->asc[1] = (uint8_t)(asc16 & 0xFF);
            s->asc_len = 2;
        }
        if (s->nframes >= cap) {
            cap *= 2;
            uint64_t *no = (uint64_t *)realloc(s->offsets, cap * sizeof(uint64_t));
            uint32_t *ns = (uint32_t *)realloc(s->sizes, cap * sizeof(uint32_t));
            if (!no || !ns) { free(no ? no : s->offsets); free(ns ? ns : s->sizes); s->offsets = NULL; s->sizes = NULL; goto fail; }
            s->offsets = no; s->sizes = ns;
        }
        s->offsets[s->nframes] = pos + hlen;
        s->sizes[s->nframes]   = flen - hlen;
        s->nframes++;
        total_bytes += (flen - hlen);
        pos += flen;
    }
    if (s->nframes > 0) {
        double dur_s = (double)s->nframes * 1024.0 / (double)s->sample_rate;
        s->avg_bitrate = dur_s > 0.1 ? (uint32_t)((double)total_bytes * 8.0 / dur_s) : 128000;
        s->max_bitrate = s->avg_bitrate + s->avg_bitrate / 2;
        return 0;
    }
fail:
    mx_audio_close(s);
    return -1;
}

/* Parse MPEG-1 / MPEG-2 Layer III frame index for lossless MP3-in-MP4 muxing (OTI 0x6B / 0x69). */
static inline int mx_open_mp3(mx_audio_src *s, const char *path)
{
    static const uint16_t BR_V1_L3[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
    static const uint16_t BR_V2_L3[16] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 };
    static const uint32_t SR_V1[4]     = { 44100, 48000, 32000, 0 };
    static const uint32_t SR_V2[4]     = { 22050, 24000, 16000, 0 };
    static const uint32_t SR_V25[4]    = { 11025, 12000, 8000, 0 };

    memset(s, 0, sizeof *s);
    s->fd = open(path, O_RDONLY | O_CLOEXEC);
    if (s->fd < 0) return -1;
    struct stat st;
    if (fstat(s->fd, &st) < 0 || !S_ISREG(st.st_mode)) goto fail;
    uint64_t fsz = (uint64_t)st.st_size;

    uint64_t pos = 0, end = fsz;
    uint8_t hdr[10];
    if (pread(s->fd, hdr, 10, 0) == 10 && !memcmp(hdr, "ID3", 3)) {
        uint64_t tag_sz = (((uint64_t)(hdr[6] & 0x7fu) << 21) | ((uint64_t)(hdr[7] & 0x7fu) << 14) |
                           ((uint64_t)(hdr[8] & 0x7fu) << 7) | (uint64_t)(hdr[9] & 0x7fu));
        pos = 10u + tag_sz + ((hdr[5] & 0x10u) ? 10u : 0u);
    }
    /* Ignore trailing ID3v1 tag if present */
    if (end > 128) {
        uint8_t tag[3];
        if (pread(s->fd, tag, 3, (off_t)(end - 128)) == 3 && !memcmp(tag, "TAG", 3))
            end -= 128;
    }

    uint32_t cap = 2048;
    s->offsets = (uint64_t *)malloc(cap * sizeof(uint64_t));
    s->sizes   = (uint32_t *)malloc(cap * sizeof(uint32_t));
    if (!s->offsets || !s->sizes) goto fail;

    uint8_t buf[65536];
    uint64_t buf_off = 0, total_bytes = 0;
    size_t buf_len = 0;
    int first_frame_skipped_xing = 0;

    while (pos + 4 <= end) {
        if (pos < buf_off || pos + 4 > buf_off + buf_len) {
            size_t to_read = sizeof buf;
            if (pos + to_read > end) to_read = (size_t)(end - pos);
            ssize_t r = pread(s->fd, buf, to_read, (off_t)pos);
            if (r < 4) break;
            buf_off = pos;
            buf_len = (size_t)r;
        }
        const uint8_t *h = buf + (pos - buf_off);
        if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) { pos++; continue; }
        uint8_t ver_id = (uint8_t)((h[1] >> 3) & 0x03);
        uint8_t layer  = (uint8_t)((h[1] >> 1) & 0x03);
        uint8_t br_idx = (uint8_t)(h[2] >> 4);
        uint8_t sr_idx = (uint8_t)((h[2] >> 2) & 0x03);
        uint8_t pad    = (uint8_t)((h[2] >> 1) & 0x01);
        uint8_t chmode = (uint8_t)((h[3] >> 6) & 0x03);
        if (ver_id == 1 || layer != 1 || br_idx == 0 || br_idx == 15 || sr_idx == 3) { pos++; continue; }

        uint32_t br = (ver_id == 3 ? BR_V1_L3[br_idx] : BR_V2_L3[br_idx]) * 1000u;
        uint32_t sr = (ver_id == 3) ? SR_V1[sr_idx] : (ver_id == 2 ? SR_V2[sr_idx] : SR_V25[sr_idx]);
        uint32_t spf = (ver_id == 3) ? 1152u : 576u;
        uint32_t flen = (spf / 8u) * br / sr + pad;
        if (flen < 24 || pos + flen > end) { pos++; continue; }

        /* Verify sync on next frame when we haven't locked yet */
        if (s->nframes == 0 && pos + flen + 2 <= end) {
            uint8_t nx[2];
            if (pread(s->fd, nx, 2, (off_t)(pos + flen)) == 2 && (nx[0] != 0xFF || (nx[1] & 0xE0) != 0xE0)) {
                pos++; continue;
            }
            /* Skip Xing/Info VBR metadata frame so players don't hear a click */
            if (!first_frame_skipped_xing) {
                uint8_t probe[48];
                size_t pn = flen < sizeof probe ? flen : sizeof probe;
                if (pread(s->fd, probe, pn, (off_t)pos) == (ssize_t)pn) {
                    int is_xing = 0;
                    for (size_t i = 4; i + 4 <= pn; i++) {
                        if (!memcmp(probe + i, "Xing", 4) || !memcmp(probe + i, "Info", 4)) { is_xing = 1; break; }
                    }
                    if (is_xing) { first_frame_skipped_xing = 1; pos += flen; continue; }
                }
            }
            s->oti = (ver_id == 3) ? 0x6B : 0x69;
            s->sample_rate = sr;
            s->channels = (chmode == 3) ? 1 : 2;
            s->samples_per_frame = spf;
            s->asc_len = 0;
        } else if (s->nframes > 0 && sr != s->sample_rate) {
            pos++; continue;
        }

        if (s->nframes >= cap) {
            cap *= 2;
            uint64_t *no = (uint64_t *)realloc(s->offsets, cap * sizeof(uint64_t));
            uint32_t *ns = (uint32_t *)realloc(s->sizes, cap * sizeof(uint32_t));
            if (!no || !ns) { free(no ? no : s->offsets); free(ns ? ns : s->sizes); s->offsets = NULL; s->sizes = NULL; goto fail; }
            s->offsets = no; s->sizes = ns;
        }
        s->offsets[s->nframes] = pos;
        s->sizes[s->nframes]   = flen;
        s->nframes++;
        total_bytes += flen;
        pos += flen;
    }

    if (s->nframes > 0) {
        double dur_s = (double)s->nframes * (double)s->samples_per_frame / (double)s->sample_rate;
        s->avg_bitrate = dur_s > 0.1 ? (uint32_t)((double)total_bytes * 8.0 / dur_s) : 128000;
        s->max_bitrate = s->avg_bitrate + s->avg_bitrate / 2;
        return 0;
    }
fail:
    mx_audio_close(s);
    return -1;
}

/* ---- Patch Preserved Video Trak Chunk Offsets (stco / co64) --------------- */

/* Rewrites a box tree recursively, shifting every stco/co64 chunk offset by `delta`.
 * Automatically upgrades stco -> co64 if any shifted offset exceeds UINT32_MAX! */
static inline void mx_rewrite_box_shifted(mx_buf *out, const uint8_t *box_body, size_t body_len,
                                          const char type[4], int64_t delta)
{
    static const char *const CONTAINERS[] = { "trak", "mdia", "minf", "stbl", "edts", "dinf" };
    int is_container = 0;
    for (size_t i = 0; i < sizeof CONTAINERS / sizeof CONTAINERS[0]; i++) {
        if (!memcmp(type, CONTAINERS[i], 4)) { is_container = 1; break; }
    }

    if (is_container) {
        size_t pos = mx_box_begin(out, type);
        size_t cur = 0, bs, bo, bl;
        char ct[4];
        while (mx_next_box(box_body, body_len, &cur, ct, &bs, &bo, &bl))
            mx_rewrite_box_shifted(out, box_body + bo, bl, ct, delta);
        mx_box_end(out, pos);
        return;
    }

    if (!memcmp(type, "stco", 4) && body_len >= 8) {
        uint32_t count = mx_u32(box_body + 4);
        if (8u + (size_t)count * 4u <= body_len) {
            int need64 = 0;
            for (uint32_t i = 0; i < count; i++) {
                int64_t v = (int64_t)mx_u32(box_body + 8 + (size_t)i * 4u) + delta;
                if (v < 0 || (uint64_t)v > 0xFFFFFFFFULL) { need64 = 1; break; }
            }
            size_t pos = mx_box_begin(out, need64 ? "co64" : "stco");
            mx_wbytes(out, box_body, 4); /* version + flags */
            mx_w32(out, count);
            for (uint32_t i = 0; i < count; i++) {
                uint64_t v = (uint64_t)((int64_t)mx_u32(box_body + 8 + (size_t)i * 4u) + delta);
                if (need64) mx_w64(out, v);
                else mx_w32(out, (uint32_t)v);
            }
            mx_box_end(out, pos);
            return;
        }
    }

    if (!memcmp(type, "co64", 4) && body_len >= 8) {
        uint32_t count = mx_u32(box_body + 4);
        if (8u + (size_t)count * 8u <= body_len) {
            size_t pos = mx_box_begin(out, "co64");
            mx_wbytes(out, box_body, 4);
            mx_w32(out, count);
            for (uint32_t i = 0; i < count; i++) {
                uint64_t v = (uint64_t)((int64_t)mx_u64(box_body + 8 + (size_t)i * 8u) + delta);
                mx_w64(out, v);
            }
            mx_box_end(out, pos);
            return;
        }
    }

    /* Any other box: copy verbatim */
    size_t pos = mx_box_begin(out, type);
    mx_wbytes(out, box_body, body_len);
    mx_box_end(out, pos);
}

/* ---- Build Standards-Compliant ISO-BMFF Audio Trak ------------------------ */

static inline void mx_write_esds(mx_buf *out, const mx_audio_src *src)
{
    size_t pos = mx_box_begin(out, "esds");
    mx_w32(out, 0); /* version + flags */

    size_t dsi_total = src->asc_len ? (2u + (size_t)src->asc_len) : 0u;
    size_t dcd_body  = 13u + dsi_total;
    size_t esd_body  = 3u + (2u + dcd_body) + 3u;

    /* ES_Descriptor (tag 0x03) */
    mx_w8(out, 0x03);
    mx_w8(out, (uint8_t)esd_body);
    mx_w16(out, 0x0002); /* ES_ID */
    mx_w8(out, 0x00);    /* flags */

    /* DecoderConfigDescriptor (tag 0x04) */
    mx_w8(out, 0x04);
    mx_w8(out, (uint8_t)dcd_body);
    mx_w8(out, src->oti);         /* 0x40 AAC-LC, 0x6B MP3 (MPEG-1), 0x69 MP3 (MPEG-2) */
    mx_w8(out, 0x15);             /* streamType=5 (Audio) << 2 | 1 */
    mx_w8(out, 0x00); mx_w16(out, 0x1800); /* bufferSizeDB = 6144 */
    mx_w32(out, src->max_bitrate ? src->max_bitrate : 192000u);
    mx_w32(out, src->avg_bitrate ? src->avg_bitrate : 128000u);

    if (src->asc_len > 0) {
        /* DecoderSpecificInfo (tag 0x05) */
        mx_w8(out, 0x05);
        mx_w8(out, src->asc_len);
        mx_wbytes(out, src->asc, src->asc_len);
    }

    /* SLConfigDescriptor (tag 0x06) */
    mx_w8(out, 0x06);
    mx_w8(out, 0x01);
    mx_w8(out, 0x02);
    mx_box_end(out, pos);
}

static inline void mx_write_audio_trak(mx_buf *out, uint32_t track_id,
                                       uint32_t mvhd_timescale, uint64_t mvhd_duration,
                                       const mx_audio_src *src,
                                       const uint32_t *frame_sizes, uint32_t nframes,
                                       uint64_t audio_mdat_offset)
{
    uint64_t total_samples = (uint64_t)nframes * (uint64_t)src->samples_per_frame;
    uint64_t tk_dur = mvhd_timescale ? (total_samples * (uint64_t)mvhd_timescale) / src->sample_rate : mvhd_duration;
    if (mvhd_duration > 0 && tk_dur > mvhd_duration) tk_dur = mvhd_duration;

    size_t trak = mx_box_begin(out, "trak");

    /* tkhd (version 0, flags = 3: enabled | in_movie) */
    size_t tkhd = mx_box_begin(out, "tkhd");
    mx_w32(out, 0x00000003u);
    mx_w32(out, 0); mx_w32(out, 0); /* creation, modification */
    mx_w32(out, track_id);
    mx_w32(out, 0);                 /* reserved */
    mx_w32(out, (uint32_t)(tk_dur > 0xFFFFFFFFULL ? 0xFFFFFFFFu : tk_dur));
    mx_wzeros(out, 8);              /* reserved */
    mx_w16(out, 0); mx_w16(out, 1); /* layer, alternate_group=1 */
    mx_w16(out, 0x0100);            /* volume = 1.0 (8.8 fixed) */
    mx_w16(out, 0);
    /* Unity matrix */
    mx_w32(out, 0x00010000u); mx_w32(out, 0); mx_w32(out, 0);
    mx_w32(out, 0); mx_w32(out, 0x00010000u); mx_w32(out, 0);
    mx_w32(out, 0); mx_w32(out, 0); mx_w32(out, 0x40000000u);
    mx_w32(out, 0); mx_w32(out, 0); /* width, height = 0 for audio */
    mx_box_end(out, tkhd);

    /* mdia */
    size_t mdia = mx_box_begin(out, "mdia");

    /* mdhd (v0 or v1 if duration > 32-bit) */
    size_t mdhd = mx_box_begin(out, "mdhd");
    if (total_samples > 0xFFFFFFFFULL) {
        mx_w32(out, 0x01000000u);
        mx_w64(out, 0); mx_w64(out, 0);
        mx_w32(out, src->sample_rate);
        mx_w64(out, total_samples);
    } else {
        mx_w32(out, 0);
        mx_w32(out, 0); mx_w32(out, 0);
        mx_w32(out, src->sample_rate);
        mx_w32(out, (uint32_t)total_samples);
    }
    mx_w16(out, 0x55C4); /* language = "und" */
    mx_w16(out, 0);
    mx_box_end(out, mdhd);

    /* hdlr */
    size_t hdlr = mx_box_begin(out, "hdlr");
    mx_w32(out, 0);
    mx_w32(out, 0);
    mx_wbytes(out, "soun", 4);
    mx_wzeros(out, 12);
    static const char hname[] = "G3 Fusion Soundtrack";
    mx_wbytes(out, hname, sizeof hname);
    mx_box_end(out, hdlr);

    /* minf */
    size_t minf = mx_box_begin(out, "minf");

    size_t smhd = mx_box_begin(out, "smhd");
    mx_w32(out, 0); mx_w32(out, 0);
    mx_box_end(out, smhd);

    size_t dinf = mx_box_begin(out, "dinf");
    size_t dref = mx_box_begin(out, "dref");
    mx_w32(out, 0); mx_w32(out, 1);
    size_t url  = mx_box_begin(out, "url ");
    mx_w32(out, 0x00000001u); /* self-contained */
    mx_box_end(out, url);
    mx_box_end(out, dref);
    mx_box_end(out, dinf);

    /* stbl */
    size_t stbl = mx_box_begin(out, "stbl");

    /* stsd -> mp4a -> esds */
    size_t stsd = mx_box_begin(out, "stsd");
    mx_w32(out, 0); mx_w32(out, 1);
    size_t mp4a = mx_box_begin(out, "mp4a");
    mx_wzeros(out, 6);
    mx_w16(out, 1); /* data_reference_index */
    mx_wzeros(out, 8);
    mx_w16(out, src->channels ? src->channels : 2);
    mx_w16(out, 16); /* sample_size */
    mx_w32(out, 0);
    mx_w32(out, (src->sample_rate & 0xFFFFu) << 16);
    mx_write_esds(out, src);
    mx_box_end(out, mp4a);
    mx_box_end(out, stsd);

    /* stts (1 run: nframes x samples_per_frame) */
    size_t stts = mx_box_begin(out, "stts");
    mx_w32(out, 0);
    mx_w32(out, 1);
    mx_w32(out, nframes);
    mx_w32(out, src->samples_per_frame);
    mx_box_end(out, stts);

    /* stsc (1 chunk holding all contiguous audio frames -> compact & fast seek) */
    size_t stsc = mx_box_begin(out, "stsc");
    mx_w32(out, 0);
    mx_w32(out, 1);
    mx_w32(out, 1);       /* first_chunk */
    mx_w32(out, nframes); /* samples_per_chunk */
    mx_w32(out, 1);       /* sample_description_index */
    mx_box_end(out, stsc);

    /* stsz */
    size_t stsz = mx_box_begin(out, "stsz");
    mx_w32(out, 0);
    mx_w32(out, 0); /* variable sample size */
    mx_w32(out, nframes);
    for (uint32_t i = 0; i < nframes; i++) mx_w32(out, frame_sizes[i]);
    mx_box_end(out, stsz);

    /* co64 (64-bit safe even for >4 GB O4 4K DVR files) */
    size_t co64 = mx_box_begin(out, "co64");
    mx_w32(out, 0);
    mx_w32(out, 1);
    mx_w64(out, audio_mdat_offset);
    mx_box_end(out, co64);

    mx_box_end(out, stbl);
    mx_box_end(out, minf);
    mx_box_end(out, mdia);
    mx_box_end(out, trak);
}

/* ---- Main Lossless MP4 Muxer Entrypoint ----------------------------------- */

static inline int mx_write_all(int fd, const void *buf, size_t n)
{
    const uint8_t *p = (const uint8_t *)buf;
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += (size_t)w;
        n -= (size_t)w;
    }
    return 0;
}

/*
 * Losslessly mux `audio_path` (.m4a/.mp4/.aac/.mp3) starting at `start_offset_ms`
 * into DJI DVR `video_path` (.mp4/.mov), writing atomically to `out_path`
 * (which may equal `video_path` for atomic in-place replacement!).
 *
 * Returns 0 on success, negative error code on failure.
 */
static inline int mp4_mux_audio(const char *video_path, const char *audio_path,
                                const char *out_path, uint64_t start_offset_ms)
{
    if (!video_path || !audio_path || !out_path) return -1;

    /* 1. Open and index audio source */
    mx_audio_src asrc;
    memset(&asrc, 0, sizeof asrc);
    asrc.fd = -1;
    const char *dot = strrchr(audio_path, '.');
    int aok = -1;
    if (dot && (!strcasecmp(dot, ".m4a") || !strcasecmp(dot, ".mp4")))
        aok = mx_open_m4a(&asrc, audio_path);
    else if (dot && !strcasecmp(dot, ".aac"))
        aok = mx_open_adts_aac(&asrc, audio_path);
    else if (dot && !strcasecmp(dot, ".mp3"))
        aok = mx_open_mp3(&asrc, audio_path);
    if (aok < 0 || asrc.nframes == 0 || asrc.sample_rate == 0) return -2;

    /* 2. Scan DJI video top-level boxes: ftyp, mdat, moov */
    int vfd = open(video_path, O_RDONLY | O_CLOEXEC);
    if (vfd < 0) { mx_audio_close(&asrc); return -3; }
    struct stat vst;
    if (fstat(vfd, &vst) < 0 || !S_ISREG(vst.st_mode)) {
        close(vfd); mx_audio_close(&asrc); return -3;
    }
    uint64_t vfsz = (uint64_t)vst.st_size;

    uint64_t ftyp_off = 0, ftyp_sz = 0;
    uint64_t mdat_pay_off = 0, mdat_pay_sz = 0;
    uint64_t moov_pay_off = 0, moov_pay_sz = 0;
    int has_ftyp = 0, has_mdat = 0, has_moov = 0;

    for (uint64_t pos = 0; pos + 8 <= vfsz; ) {
        uint8_t h[16];
        ssize_t r = pread(vfd, h, (pos + 16 <= vfsz) ? 16 : 8, (off_t)pos);
        if (r < 8) break;
        uint64_t sz = mx_u32(h);
        uint64_t hdr = 8;
        if (sz == 1) {
            if (r < 16) break;
            sz = mx_u64(h + 8);
            hdr = 16;
        } else if (sz == 0) {
            sz = vfsz - pos;
        }
        if (sz < hdr || pos + sz > vfsz) break;
        if (!memcmp(h + 4, "ftyp", 4) && !has_ftyp) {
            ftyp_off = pos; ftyp_sz = sz; has_ftyp = 1;
        } else if (!memcmp(h + 4, "mdat", 4) && !has_mdat) {
            mdat_pay_off = pos + hdr; mdat_pay_sz = sz - hdr; has_mdat = 1;
        } else if (!memcmp(h + 4, "moov", 4) && !has_moov) {
            moov_pay_off = pos + hdr; moov_pay_sz = sz - hdr; has_moov = 1;
        }
        pos += sz;
    }
    if (!has_mdat || !has_moov || moov_pay_sz == 0 || moov_pay_sz > (64u << 20)) {
        close(vfd); mx_audio_close(&asrc); return -4;
    }

    uint8_t *moov_in = (uint8_t *)malloc((size_t)moov_pay_sz);
    if (!moov_in || pread(vfd, moov_in, (size_t)moov_pay_sz, (off_t)moov_pay_off) != (ssize_t)moov_pay_sz) {
        free(moov_in); close(vfd); mx_audio_close(&asrc); return -5;
    }

    /* Extract mvhd timescale, duration, and max track_id */
    size_t lmvhd = 0;
    const uint8_t *mvhd = mx_find_box(moov_in, (size_t)moov_pay_sz, "mvhd", 0, &lmvhd);
    if (!mvhd || lmvhd < 24) {
        free(moov_in); close(vfd); mx_audio_close(&asrc); return -6;
    }
    uint32_t mvhd_ts = 1000;
    uint64_t mvhd_dur = 0;
    if (mvhd[0] == 1 && lmvhd >= 36) {
        mvhd_ts  = mx_u32(mvhd + 20);
        mvhd_dur = mx_u64(mvhd + 24);
    } else {
        mvhd_ts  = mx_u32(mvhd + 12);
        mvhd_dur = mx_u32(mvhd + 16);
    }
    if (mvhd_ts == 0) mvhd_ts = 1000;
    double vid_dur_s = (double)mvhd_dur / (double)mvhd_ts;
    if (vid_dur_s < 0.05) vid_dur_s = 1.0;

    uint32_t max_tid = 0;
    for (int k = 0; ; k++) {
        size_t lt, ltk;
        const uint8_t *trak = mx_find_box(moov_in, (size_t)moov_pay_sz, "trak", k, &lt);
        if (!trak) break;
        const uint8_t *tkhd = mx_find_box(trak, lt, "tkhd", 0, &ltk);
        if (tkhd && ltk >= 24) {
            uint32_t tid = (tkhd[0] == 1 && ltk >= 28) ? mx_u32(tkhd + 20) : mx_u32(tkhd + 12);
            if (tid > max_tid) max_tid = tid;
        }
    }
    uint32_t audio_tid = max_tid + 1;

    /* 3. Compute exact slice of audio frames covering video duration (looping if shorter) */
    uint64_t start_sample = (start_offset_ms * (uint64_t)asrc.sample_rate) / 1000ULL;
    uint32_t start_frame  = (uint32_t)((start_sample / asrc.samples_per_frame) % asrc.nframes);
    uint64_t need_samples = (uint64_t)(vid_dur_s * (double)asrc.sample_rate + 0.5);
    uint32_t out_nframes  = (uint32_t)((need_samples + asrc.samples_per_frame - 1u) / asrc.samples_per_frame);
    if (out_nframes == 0) out_nframes = 1;
    if (out_nframes > (2u << 20)) out_nframes = (2u << 20);

    uint32_t *out_sizes = (uint32_t *)malloc((size_t)out_nframes * sizeof(uint32_t));
    if (!out_sizes) { free(moov_in); close(vfd); mx_audio_close(&asrc); return -7; }

    uint64_t audio_bytes_total = 0;
    for (uint32_t i = 0; i < out_nframes; i++) {
        uint32_t si = (start_frame + i) % asrc.nframes;
        out_sizes[i] = asrc.sizes[si];
        audio_bytes_total += asrc.sizes[si];
    }

    /* 4. Open temporary output file beside out_path */
    char tmp_path[384];
    if (snprintf(tmp_path, sizeof tmp_path, "%s.%d.tmp", out_path, (int)getpid()) >= (int)sizeof tmp_path) {
        free(out_sizes); free(moov_in); close(vfd); mx_audio_close(&asrc); return -8;
    }
    int ofd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (ofd < 0) {
        free(out_sizes); free(moov_in); close(vfd); mx_audio_close(&asrc); return -9;
    }

    int rc = 0;
    uint8_t *copy_buf = (uint8_t *)malloc(65536);
    if (!copy_buf) { rc = -10; goto done; }

    /* 5. Write ftyp */
    uint64_t out_pos = 0;
    if (has_ftyp && ftyp_sz <= 4096) {
        if (pread(vfd, copy_buf, (size_t)ftyp_sz, (off_t)ftyp_off) != (ssize_t)ftyp_sz ||
            mx_write_all(ofd, copy_buf, (size_t)ftyp_sz) < 0) { rc = -11; goto done; }
        out_pos += ftyp_sz;
    } else {
        static const uint8_t default_ftyp[24] = {
            0,0,0,24, 'f','t','y','p', 'i','s','o','m', 0,0,2,0, 'i','s','o','m', 'm','p','4','1'
        };
        if (mx_write_all(ofd, default_ftyp, sizeof default_ftyp) < 0) { rc = -11; goto done; }
        out_pos += sizeof default_ftyp;
    }

    /* 6. Write 64-bit mdat header: original video payload + appended audio frames */
    uint64_t new_mdat_total = 16ULL + mdat_pay_sz + audio_bytes_total;
    uint8_t mdat_hdr[16];
    mx_put32(mdat_hdr, 1u);
    memcpy(mdat_hdr + 4, "mdat", 4);
    mx_put64(mdat_hdr + 8, new_mdat_total);
    if (mx_write_all(ofd, mdat_hdr, 16) < 0) { rc = -12; goto done; }

    uint64_t new_vid_pay_off = out_pos + 16ULL;
    int64_t  vid_delta       = (int64_t)new_vid_pay_off - (int64_t)mdat_pay_off;

    /* Stream-copy original video mdat payload in 64 KB chunks */
    uint64_t rem = mdat_pay_sz, vread_pos = mdat_pay_off;
    while (rem > 0) {
        size_t chunk = rem > 65536 ? 65536 : (size_t)rem;
        if (pread(vfd, copy_buf, chunk, (off_t)vread_pos) != (ssize_t)chunk ||
            mx_write_all(ofd, copy_buf, chunk) < 0) { rc = -13; goto done; }
        vread_pos += chunk;
        rem -= chunk;
    }

    uint64_t audio_mdat_off = new_vid_pay_off + mdat_pay_sz;

    /* Copy audio frames (looping cleanly from start_frame) */
    for (uint32_t i = 0; i < out_nframes; i++) {
        uint32_t si = (start_frame + i) % asrc.nframes;
        uint32_t fsz_i = asrc.sizes[si];
        uint64_t foff_i = asrc.offsets[si];
        while (fsz_i > 0) {
            size_t chunk = fsz_i > 65536 ? 65536 : (size_t)fsz_i;
            if (pread(asrc.fd, copy_buf, chunk, (off_t)foff_i) != (ssize_t)chunk ||
                mx_write_all(ofd, copy_buf, chunk) < 0) { rc = -14; goto done; }
            foff_i += chunk;
            fsz_i -= (uint32_t)chunk;
        }
    }

    /* 7. Build updated moov box (preserved original tracks with shifted stco/co64 + new audio trak) */
    mx_buf moov_out = { 0 };
    size_t moov_pos = mx_box_begin(&moov_out, "moov");
    size_t cur = 0, bs, bo, bl;
    char ct[4];
    while (mx_next_box(moov_in, (size_t)moov_pay_sz, &cur, ct, &bs, &bo, &bl)) {
        if (!memcmp(ct, "mvhd", 4) && bl >= 100) {
            /* Update next_track_ID (last 4 bytes of mvhd) */
            size_t mp = mx_box_begin(&moov_out, "mvhd");
            mx_wbytes(&moov_out, moov_in + bo, bl);
            uint32_t old_next = mx_u32(moov_in + bo + bl - 4);
            if (old_next <= audio_tid)
                mx_put32(moov_out.data + moov_out.len - 4, audio_tid + 1);
            mx_box_end(&moov_out, mp);
        } else if (!memcmp(ct, "trak", 4)) {
            /* Skip any existing audio track ONLY if we want to replace it?
             * No: DJI O4 goggles DVR has no audio track (video + optional djmd); keep all original tracks! */
            mx_rewrite_box_shifted(&moov_out, moov_in + bo, bl, "trak", vid_delta);
        } else {
            size_t cp = mx_box_begin(&moov_out, ct);
            mx_wbytes(&moov_out, moov_in + bo, bl);
            mx_box_end(&moov_out, cp);
        }
    }

    mx_write_audio_trak(&moov_out, audio_tid, mvhd_ts, mvhd_dur, &asrc,
                        out_sizes, out_nframes, audio_mdat_off);
    mx_box_end(&moov_out, moov_pos);

    if (moov_out.err || mx_write_all(ofd, moov_out.data, moov_out.len) < 0)
        rc = -15;
    mx_buf_free(&moov_out);

    if (rc == 0) {
        fsync(ofd);
        if (close(ofd) < 0) rc = -16;
        ofd = -1;
        if (rc == 0 && rename(tmp_path, out_path) < 0) rc = -17;
    }

done:
    free(copy_buf);
    if (ofd >= 0) close(ofd);
    if (rc != 0) unlink(tmp_path);
    free(out_sizes);
    free(moov_in);
    close(vfd);
    mx_audio_close(&asrc);
    return rc;
}

/* ---- Synced WAV Sidecar Fallback (for .wav music sources) ----------------- */

static inline int mp4_write_synced_wav(const char *wav_in, const char *wav_out,
                                       uint64_t start_offset_ms, uint64_t duration_ms)
{
    int ifd = open(wav_in, O_RDONLY | O_CLOEXEC);
    if (ifd < 0) return -1;
    uint8_t h[64];
    if (pread(ifd, h, 44, 0) != 44 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
        close(ifd); return -2;
    }
    struct stat st;
    if (fstat(ifd, &st) < 0) { close(ifd); return -2; }
    uint64_t fsz = (uint64_t)st.st_size;

    uint16_t channels = 0, bps = 0;
    uint32_t sr = 0;
    uint64_t data_off = 0, data_sz = 0;
    for (uint64_t pos = 12; pos + 8 <= fsz; ) {
        uint8_t ch[8];
        if (pread(ifd, ch, 8, (off_t)pos) != 8) break;
        uint32_t csz = (uint32_t)ch[4] | ((uint32_t)ch[5] << 8) | ((uint32_t)ch[6] << 16) | ((uint32_t)ch[7] << 24);
        if (!memcmp(ch, "fmt ", 4) && csz >= 16) {
            uint8_t fb[16];
            if (pread(ifd, fb, 16, (off_t)(pos + 8)) == 16) {
                channels = (uint16_t)(fb[2] | (fb[3] << 8));
                sr = (uint32_t)fb[4] | ((uint32_t)fb[5] << 8) | ((uint32_t)fb[6] << 16) | ((uint32_t)fb[7] << 24);
                bps = (uint16_t)(fb[14] | (fb[15] << 8));
            }
        } else if (!memcmp(ch, "data", 4)) {
            data_off = pos + 8;
            data_sz = csz;
            if (data_off + data_sz > fsz) data_sz = fsz - data_off;
            break;
        }
        pos += 8ULL + csz + (csz & 1u);
    }
    if (!channels || !sr || !bps || !data_sz) { close(ifd); return -3; }

    uint32_t block_align = (uint32_t)channels * (uint32_t)(bps / 8);
    if (block_align == 0) { close(ifd); return -3; }
    uint64_t total_frames = data_sz / block_align;
    uint64_t need_frames  = (duration_ms * (uint64_t)sr) / 1000ULL;
    if (need_frames == 0) need_frames = sr;
    uint64_t start_frame  = ((start_offset_ms * (uint64_t)sr) / 1000ULL) % total_frames;
    uint64_t out_bytes    = need_frames * block_align;
    if (out_bytes > 0x7FFFFFF0ULL) out_bytes = (0x7FFFFFF0ULL / block_align) * block_align;

    char tmp[384];
    snprintf(tmp, sizeof tmp, "%s.%d.tmp", wav_out, (int)getpid());
    int ofd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (ofd < 0) { close(ifd); return -4; }

    uint32_t byte_rate = sr * block_align;
    uint32_t riff_sz = (uint32_t)(36u + out_bytes);
    uint32_t data_u32 = (uint32_t)out_bytes;
    uint8_t wh[44];
    memcpy(wh, "RIFF", 4);
    wh[4] = (uint8_t)riff_sz; wh[5] = (uint8_t)(riff_sz >> 8); wh[6] = (uint8_t)(riff_sz >> 16); wh[7] = (uint8_t)(riff_sz >> 24);
    memcpy(wh + 8, "WAVEfmt ", 8);
    wh[16] = 16; wh[17] = 0; wh[18] = 0; wh[19] = 0;
    wh[20] = 1; wh[21] = 0; /* PCM */
    wh[22] = (uint8_t)channels; wh[23] = (uint8_t)(channels >> 8);
    wh[24] = (uint8_t)sr; wh[25] = (uint8_t)(sr >> 8); wh[26] = (uint8_t)(sr >> 16); wh[27] = (uint8_t)(sr >> 24);
    wh[28] = (uint8_t)byte_rate; wh[29] = (uint8_t)(byte_rate >> 8); wh[30] = (uint8_t)(byte_rate >> 16); wh[31] = (uint8_t)(byte_rate >> 24);
    wh[32] = (uint8_t)block_align; wh[33] = (uint8_t)(block_align >> 8);
    wh[34] = (uint8_t)bps; wh[35] = (uint8_t)(bps >> 8);
    memcpy(wh + 36, "data", 4);
    wh[40] = (uint8_t)data_u32; wh[41] = (uint8_t)(data_u32 >> 8); wh[42] = (uint8_t)(data_u32 >> 16); wh[43] = (uint8_t)(data_u32 >> 24);

    int rc = mx_write_all(ofd, wh, 44);
    uint8_t buf[32768];
    uint64_t cur_byte = start_frame * block_align;
    uint64_t rem = out_bytes;
    while (rc == 0 && rem > 0) {
        uint64_t avail = data_sz - cur_byte;
        size_t chunk = sizeof buf;
        if (chunk > rem) chunk = (size_t)rem;
        if (chunk > avail) chunk = (size_t)avail;
        if (pread(ifd, buf, chunk, (off_t)(data_off + cur_byte)) != (ssize_t)chunk ||
            mx_write_all(ofd, buf, chunk) < 0) { rc = -5; break; }
        cur_byte = (cur_byte + chunk) % data_sz;
        rem -= chunk;
    }
    close(ifd);
    if (rc == 0) {
        fsync(ofd);
        if (close(ofd) < 0 || rename(tmp, wav_out) < 0) rc = -6;
    } else {
        close(ofd);
        unlink(tmp);
    }
    return rc;
}

#endif /* MP_MP4_MUXER_H */
