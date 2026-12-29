/*
 * clip.h — the sound of an MP4 clip: finds the AAC track and gives its samples by position.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef CLIP_H
#define CLIP_H
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { CLIP_MOOV_MAX = 64 << 20, CLIP_FRAMES_MAX = 4 << 20, CLIP_FRAME_BYTES = 8192 };

typedef struct {
    int fd, n;                  /* n AAC frames */
    uint64_t *at;
    uint32_t *len;
    uint8_t asc[64];            /* AudioSpecificConfig, for the decoder */
    int asc_len;
} clip;

static inline uint32_t clip_u32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline uint64_t clip_u64(const uint8_t *p) { return (uint64_t)clip_u32(p) << 32 | clip_u32(p + 4); }

/* The payload of the k-th box `type` in p..p+n, and its length in *len. NULL: not there, or damaged. */
static inline const uint8_t *clip_box(const uint8_t *p, size_t n, const char *type, int k, size_t *len)
{
    while (n >= 8) {
        const uint32_t s = clip_u32(p);
        if (s < 8 || s > n) return NULL;
        if (!memcmp(p + 4, type, 4) && k-- == 0) { *len = s - 8; return p + 8; }
        p += s;
        n -= s;
    }
    return NULL;
}

/* The decoder's configuration in an esds box: descriptors 3 > 4 > 5 */
static inline int clip_asc(const uint8_t *p, size_t n, uint8_t *asc, int max)
{
    size_t i = 4;
    while (i < n) {
        const int tag = p[i++];
        size_t len = 0;
        for (int k = 0; k < 4 && i < n; k++) { const uint8_t b = p[i++]; len = len << 7 | (b & 0x7f); if (!(b & 0x80)) break; }
        if (tag == 3) i += 3;               /* shortcut: no optional ES fields; add them if a camera writes some */
        else if (tag == 4) i += 13;
        else if (tag == 5) {
            if (!len || len > (size_t)max || i > n || len > n - i) return 0;
            memcpy(asc, p + i, len);
            return (int)len;
        } else return 0;
    }
    return 0;
}

static inline int clip_tables(clip *c, const uint8_t *stbl, size_t n)
{
    size_t ld, lz, lc, lo;
    const uint8_t *sd = clip_box(stbl, n, "stsd", 0, &ld), *sz = clip_box(stbl, n, "stsz", 0, &lz), *sc = clip_box(stbl, n, "stsc", 0, &lc);
    const uint8_t *co = clip_box(stbl, n, "stco", 0, &lo), *c64 = co ? NULL : clip_box(stbl, n, "co64", 0, &lo);
    if (c64) co = c64;
    if (!sd || !sz || !sc || !co || ld < 16 || lz < 12 || lc < 8 || lo < 8 || memcmp(sd + 12, "mp4a", 4)) return -1;
    for (size_t i = 16; i + 8 < ld && !c->asc_len; i++)
        if (!memcmp(sd + i, "esds", 4)) c->asc_len = clip_asc(sd + i + 4, ld - i - 4, c->asc, sizeof c->asc);
    const uint32_t same = clip_u32(sz + 4), frames = clip_u32(sz + 8), runs = clip_u32(sc + 4), chunks = clip_u32(co + 4);
    const size_t w = c64 ? 8 : 4;
    if (!c->asc_len || !frames || frames > CLIP_FRAMES_MAX || (!same && frames > (lz - 12) / 4) || !runs || runs > (lc - 8) / 12 || chunks > (lo - 8) / w) return -1;
    c->at = malloc(frames * sizeof *c->at);
    c->len = malloc(frames * sizeof *c->len);
    if (!c->at || !c->len) return -1;
    uint32_t f = 0, r = 0;
    for (uint32_t k = 0; k < chunks && f < frames; k++) {
        while (r + 1 < runs && clip_u32(sc + 8 + 12 * (r + 1)) <= k + 1) r++;
        uint64_t at = c64 ? clip_u64(co + 8 + 8 * (size_t)k) : clip_u32(co + 8 + 4 * (size_t)k);
        for (uint32_t i = clip_u32(sc + 8 + 12 * r + 4); i && f < frames; i--, f++) {
            c->at[f] = at;
            c->len[f] = same ? same : clip_u32(sz + 12 + 4 * (size_t)f);
            at += c->len[f];
        }
    }
    c->n = (int)f;
    return f ? 0 : -1;
}

static inline void clip_close(clip *c)
{
    if (c->fd >= 0) close(c->fd);
    free(c->at);
    free(c->len);
    *c = (clip){ .fd = -1 };
}

/* 0, or -1: no sound in it (or not a clip); c is closed then */
static inline int clip_open(clip *c, const char *path)
{
    struct stat st;
    uint8_t h[16], *moov = NULL;
    uint64_t pos = 0, size = 0;
    size_t n = 0, lt, lm, lh, li, ls;
    int rc = -1;
    *c = (clip){ .fd = open(path, O_RDONLY | O_CLOEXEC) };
    if (c->fd < 0 || fstat(c->fd, &st) || !S_ISREG(st.st_mode)) goto out;
    for (;; pos += size) {
        if (pos >= (uint64_t)st.st_size || pread(c->fd, h, 16, (off_t)pos) != 16) goto out;
        const uint32_t s = clip_u32(h);
        const int big = s == 1;
        size = big ? clip_u64(h + 8) : s;
        if (size < (big ? 16u : 8u) || size > (uint64_t)st.st_size - pos) goto out;
        if (memcmp(h + 4, "moov", 4)) continue;
        if (big || size > CLIP_MOOV_MAX) goto out;
        n = (size_t)size - 8;
        break;
    }
    if (!(moov = malloc(n + 1)) || pread(c->fd, moov, n, (off_t)pos + 8) != (ssize_t)n) goto out;
    for (int k = 0; rc; k++) {
        const uint8_t *t = clip_box(moov, n, "trak", k, &lt);
        if (!t) break;
        const uint8_t *m = clip_box(t, lt, "mdia", 0, &lm), *hd = m ? clip_box(m, lm, "hdlr", 0, &lh) : NULL;
        if (!hd || lh < 12 || memcmp(hd + 8, "soun", 4)) continue;
        const uint8_t *i = clip_box(m, lm, "minf", 0, &li), *s = i ? clip_box(i, li, "stbl", 0, &ls) : NULL;
        if (s) rc = clip_tables(c, s, ls);
        break;
    }
out:
    free(moov);
    if (rc) clip_close(c);
    return rc;
}

static inline int clip_frame(const clip *c, int k, uint8_t *b)      /* its length, or -1 */
{
    if (k < 0 || k >= c->n || c->len[k] > CLIP_FRAME_BYTES) return -1;
    return pread(c->fd, b, c->len[k], (off_t)c->at[k]) == (ssize_t)c->len[k] ? (int)c->len[k] : -1;
}
#endif
