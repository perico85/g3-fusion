// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * mp4_demux.h — Zero-dependency C ISO-BMFF (.mp4/.mov/.m4v) & Annex-B video demuxer
 *
 * Extracts H.264 (avc1/avc3 + avcC) and HEVC (hvc1/hev1 + hvcC) access units in
 * Annex-B byte-stream format (00 00 00 01 start codes) with SPS/PPS/VPS prepended
 * on keyframes, exact PTS in microseconds (from mdhd + stts), and binary-searched
 * IDR keyframe seeking (from stss). Supports >4 GB files via co64 / fseeko.
 */
#ifndef TG_CINEMA_MP4_DEMUX_H
#define TG_CINEMA_MP4_DEMUX_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    MP4_CODEC_NONE = 0,
    MP4_CODEC_H264 = 1,
    MP4_CODEC_HEVC = 2
};

typedef struct {
    uint32_t first_chunk;
    uint32_t samples_per_chunk;
} mp4_stsc_t;

typedef struct {
    uint32_t count;
    uint32_t delta;
} mp4_stts_t;

typedef struct {
    FILE     *fp;
    int       codec;            /* MP4_CODEC_H264 or MP4_CODEC_HEVC */
    uint32_t  width, height;
    uint32_t  timescale;
    uint64_t  duration_us;
    float     fps;
    uint8_t   nal_len_size;     /* 1, 2, or 4 bytes per AVCC/HVCC NAL length prefix */

    uint8_t  *extradata;        /* Annex-B SPS/PPS (or VPS/SPS/PPS) prepended on keyframes */
    uint32_t  extradata_len;

    uint32_t  nsamples;
    uint32_t  sample_size_const;
    uint32_t *sample_sizes;     /* NULL if sample_size_const != 0 */
    uint64_t *sample_offsets;   /* file offset for each sample [0..nsamples-1] */
    uint64_t *sample_pts_us;    /* presentation timestamp in us [0..nsamples-1] */

    uint32_t *sync_samples;     /* 0-based keyframe sample indices (sorted) */
    uint32_t  nsync;
} mp4_demux_t;

static inline uint32_t mp4_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static inline uint64_t mp4_be64(const uint8_t *p)
{
    return ((uint64_t)mp4_be32(p) << 32) | mp4_be32(p + 4);
}

static inline uint16_t mp4_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static inline uint32_t mp4_fourcc(char a, char b, char c, char d)
{
    return ((uint32_t)(uint8_t)a << 24) | ((uint32_t)(uint8_t)b << 16) |
           ((uint32_t)(uint8_t)c << 8) | (uint32_t)(uint8_t)d;
}

static inline void mp4_close(mp4_demux_t *m)
{
    if (!m) return;
    if (m->fp) fclose(m->fp);
    free(m->extradata);
    free(m->sample_sizes);
    free(m->sample_offsets);
    free(m->sample_pts_us);
    free(m->sync_samples);
    memset(m, 0, sizeof *m);
}

/* Internal parsing accumulator for the current trak */
typedef struct {
    int       is_video;
    int       codec;
    uint32_t  width, height;
    uint32_t  timescale;
    uint8_t   nal_len_size;
    uint8_t  *extra;
    uint32_t  extra_len;
    uint32_t  nsamples, const_sz;
    uint32_t *sizes;
    mp4_stsc_t *stsc;
    uint32_t  nstsc;
    uint64_t *chunks;
    uint32_t  nchunks;
    mp4_stts_t *stts;
    uint32_t  nstts;
    uint32_t *stss;
    uint32_t  nstss;
} mp4_trak_tmp_t;

static inline void mp4_trak_free(mp4_trak_tmp_t *t)
{
    free(t->extra);
    free(t->sizes);
    free(t->stsc);
    free(t->chunks);
    free(t->stts);
    free(t->stss);
    memset(t, 0, sizeof *t);
}

static inline int mp4_append_nal(uint8_t **dst, uint32_t *len, uint32_t *cap, const uint8_t *nal, uint32_t nlen)
{
    if (*len + 4u + nlen > *cap) {
        uint32_t ncap = (*cap ? *cap * 2u : 256u);
        while (ncap < *len + 4u + nlen) ncap *= 2u;
        uint8_t *nb = (uint8_t *)realloc(*dst, ncap);
        if (!nb) return -1;
        *dst = nb;
        *cap = ncap;
    }
    uint8_t *p = *dst + *len;
    p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 1;
    memcpy(p + 4, nal, nlen);
    *len += 4u + nlen;
    return 0;
}

static inline void mp4_parse_avcc(const uint8_t *b, uint32_t len, mp4_trak_tmp_t *t)
{
    if (len < 7u) return;
    t->nal_len_size = (uint8_t)((b[4] & 3u) + 1u);
    uint32_t pos = 5u, cap = 0u, out_len = 0u;
    uint8_t *out = NULL;
    uint32_t nsps = b[pos++] & 0x1fu;
    for (uint32_t i = 0; i < nsps && pos + 2u <= len; i++) {
        uint32_t sl = mp4_be16(b + pos); pos += 2u;
        if (pos + sl > len) break;
        if (mp4_append_nal(&out, &out_len, &cap, b + pos, sl) < 0) { free(out); return; }
        pos += sl;
    }
    if (pos < len) {
        uint32_t npps = b[pos++];
        for (uint32_t i = 0; i < npps && pos + 2u <= len; i++) {
            uint32_t pl = mp4_be16(b + pos); pos += 2u;
            if (pos + pl > len) break;
            if (mp4_append_nal(&out, &out_len, &cap, b + pos, pl) < 0) { free(out); return; }
            pos += pl;
        }
    }
    free(t->extra);
    t->extra = out;
    t->extra_len = out_len;
}

static inline void mp4_parse_hvcc(const uint8_t *b, uint32_t len, mp4_trak_tmp_t *t)
{
    if (len < 23u) return;
    t->nal_len_size = (uint8_t)((b[21] & 3u) + 1u);
    uint32_t narr = b[22];
    uint32_t pos = 23u, cap = 0u, out_len = 0u;
    uint8_t *out = NULL;
    for (uint32_t a = 0; a < narr && pos + 3u <= len; a++) {
        pos++; /* array_completeness + nal_unit_type */
        uint32_t nnals = mp4_be16(b + pos); pos += 2u;
        for (uint32_t i = 0; i < nnals && pos + 2u <= len; i++) {
            uint32_t nl = mp4_be16(b + pos); pos += 2u;
            if (pos + nl > len) break;
            if (mp4_append_nal(&out, &out_len, &cap, b + pos, nl) < 0) { free(out); return; }
            pos += nl;
        }
    }
    free(t->extra);
    t->extra = out;
    t->extra_len = out_len;
}

static inline int mp4_read_box_hdr(FILE *fp, uint64_t limit, uint64_t *box_end, uint32_t *type)
{
    uint8_t h[8];
    const int64_t start = (int64_t)ftello(fp);
    if (start < 0 || (uint64_t)start + 8u > limit) return 0;
    if (fread(h, 1, 8, fp) != 8) return 0;
    uint64_t sz = mp4_be32(h);
    *type = mp4_be32(h + 4);
    if (sz == 1u) {
        uint8_t ext[8];
        if ((uint64_t)start + 16u > limit || fread(ext, 1, 8, fp) != 8) return 0;
        sz = mp4_be64(ext);
        if (sz < 16u) return 0;
    } else if (sz == 0u) {
        sz = limit - (uint64_t)start;
    } else if (sz < 8u) {
        return 0;
    }
    *box_end = (uint64_t)start + sz;
    if (*box_end > limit) *box_end = limit;
    return 1;
}

static inline void mp4_parse_stsd(FILE *fp, uint64_t end, mp4_trak_tmp_t *t)
{
    uint8_t hdr[8];
    if (fread(hdr, 1, 8, fp) != 8) return;
    uint32_t nent = mp4_be32(hdr + 4);
    if (nent == 0u) return;
    uint64_t eend = 0; uint32_t etype = 0;
    if (!mp4_read_box_hdr(fp, end, &eend, &etype)) return;
    if (etype == mp4_fourcc('a','v','c','1') || etype == mp4_fourcc('a','v','c','3')) t->codec = MP4_CODEC_H264;
    else if (etype == mp4_fourcc('h','v','c','1') || etype == mp4_fourcc('h','e','v','1')) t->codec = MP4_CODEC_HEVC;
    else return;

    /* VisualSampleEntry: 78 bytes after 8-byte box header (width @ 24, height @ 26) */
    uint8_t ve[78];
    if (fread(ve, 1, sizeof ve, fp) != sizeof ve) return;
    t->width = mp4_be16(ve + 24);
    t->height = mp4_be16(ve + 26);

    while ((uint64_t)ftello(fp) + 8u <= eend) {
        uint64_t cend = 0; uint32_t ctype = 0;
        if (!mp4_read_box_hdr(fp, eend, &cend, &ctype)) break;
        const uint64_t cur = (uint64_t)ftello(fp);
        const uint64_t clen = cend > cur ? cend - cur : 0u;
        if ((ctype == mp4_fourcc('a','v','c','C') || ctype == mp4_fourcc('h','v','c','C')) && clen > 0u && clen < 65536u) {
            uint8_t *cb = (uint8_t *)malloc((size_t)clen);
            if (cb && fread(cb, 1, (size_t)clen, fp) == (size_t)clen) {
                if (ctype == mp4_fourcc('a','v','c','C')) mp4_parse_avcc(cb, (uint32_t)clen, t);
                else mp4_parse_hvcc(cb, (uint32_t)clen, t);
            }
            free(cb);
        }
        fseeko(fp, (off_t)cend, SEEK_SET);
    }
}

static inline void mp4_walk_trak(FILE *fp, uint64_t end, mp4_trak_tmp_t *t)
{
    while ((uint64_t)ftello(fp) + 8u <= end) {
        uint64_t bend = 0; uint32_t type = 0;
        if (!mp4_read_box_hdr(fp, end, &bend, &type)) break;
        if (type == mp4_fourcc('m','d','i','a') || type == mp4_fourcc('m','i','n','f') ||
            type == mp4_fourcc('s','t','b','l')) {
            mp4_walk_trak(fp, bend, t);
        } else if (type == mp4_fourcc('m','d','h','d')) {
            uint8_t b[24];
            if (fread(b, 1, 24, fp) == 24) {
                t->timescale = b[0] == 1 ? mp4_be32(b + 20) : mp4_be32(b + 12);
            }
        } else if (type == mp4_fourcc('h','d','l','r')) {
            uint8_t b[12];
            if (fread(b, 1, 12, fp) == 12 && mp4_be32(b + 8) == mp4_fourcc('v','i','d','e'))
                t->is_video = 1;
        } else if (type == mp4_fourcc('s','t','s','d')) {
            mp4_parse_stsd(fp, bend, t);
        } else if (type == mp4_fourcc('s','t','s','z')) {
            uint8_t b[12];
            if (fread(b, 1, 12, fp) == 12) {
                t->const_sz = mp4_be32(b + 4);
                t->nsamples = mp4_be32(b + 8);
                if (t->nsamples >= 5000000u) {
                    t->nsamples = 0u;
                } else if (t->const_sz == 0u && t->nsamples > 0u) {
                    t->sizes = (uint32_t *)malloc(t->nsamples * sizeof(uint32_t));
                    uint8_t *raw = (uint8_t *)malloc(t->nsamples * 4u);
                    if (t->sizes && raw && fread(raw, 4, t->nsamples, fp) == t->nsamples) {
                        for (uint32_t i = 0; i < t->nsamples; i++) t->sizes[i] = mp4_be32(raw + 4u * i);
                    } else { free(t->sizes); t->sizes = NULL; t->nsamples = 0u; }
                    free(raw);
                }
            }
        } else if (type == mp4_fourcc('s','t','s','c')) {
            uint8_t b[8];
            if (fread(b, 1, 8, fp) == 8) {
                uint32_t n = mp4_be32(b + 4);
                if (n > 0u && n < 2000000u) {
                    t->stsc = (mp4_stsc_t *)malloc(n * sizeof(mp4_stsc_t));
                    uint8_t *raw = (uint8_t *)malloc(n * 12u);
                    if (t->stsc && raw && fread(raw, 12, n, fp) == n) {
                        for (uint32_t i = 0; i < n; i++) {
                            t->stsc[i].first_chunk = mp4_be32(raw + 12u * i);
                            t->stsc[i].samples_per_chunk = mp4_be32(raw + 12u * i + 4u);
                        }
                        t->nstsc = n;
                    } else { free(t->stsc); t->stsc = NULL; }
                    free(raw);
                }
            }
        } else if (type == mp4_fourcc('s','t','c','o') || type == mp4_fourcc('c','o','6','4')) {
            uint8_t b[8];
            const int is64 = (type == mp4_fourcc('c','o','6','4'));
            if (fread(b, 1, 8, fp) == 8) {
                uint32_t n = mp4_be32(b + 4);
                if (n > 0u && n < 5000000u) {
                    t->chunks = (uint64_t *)malloc(n * sizeof(uint64_t));
                    const size_t esz = is64 ? 8u : 4u;
                    uint8_t *raw = (uint8_t *)malloc(n * esz);
                    if (t->chunks && raw && fread(raw, esz, n, fp) == n) {
                        for (uint32_t i = 0; i < n; i++)
                            t->chunks[i] = is64 ? mp4_be64(raw + 8u * i) : mp4_be32(raw + 4u * i);
                        t->nchunks = n;
                    } else { free(t->chunks); t->chunks = NULL; }
                    free(raw);
                }
            }
        } else if (type == mp4_fourcc('s','t','t','s')) {
            uint8_t b[8];
            if (fread(b, 1, 8, fp) == 8) {
                uint32_t n = mp4_be32(b + 4);
                if (n > 0u && n < 2000000u) {
                    t->stts = (mp4_stts_t *)malloc(n * sizeof(mp4_stts_t));
                    uint8_t *raw = (uint8_t *)malloc(n * 8u);
                    if (t->stts && raw && fread(raw, 8, n, fp) == n) {
                        for (uint32_t i = 0; i < n; i++) {
                            t->stts[i].count = mp4_be32(raw + 8u * i);
                            t->stts[i].delta = mp4_be32(raw + 8u * i + 4u);
                        }
                        t->nstts = n;
                    } else { free(t->stts); t->stts = NULL; }
                    free(raw);
                }
            }
        } else if (type == mp4_fourcc('s','t','s','s')) {
            uint8_t b[8];
            if (fread(b, 1, 8, fp) == 8) {
                uint32_t n = mp4_be32(b + 4);
                if (n > 0u && n < 2000000u) {
                    t->stss = (uint32_t *)malloc(n * sizeof(uint32_t));
                    uint8_t *raw = (uint8_t *)malloc(n * 4u);
                    if (t->stss && raw && fread(raw, 4, n, fp) == n) {
                        for (uint32_t i = 0; i < n; i++) {
                            uint32_t v = mp4_be32(raw + 4u * i);
                            t->stss[i] = v > 0u ? v - 1u : 0u; /* convert 1-based -> 0-based */
                        }
                        t->nstss = n;
                    } else { free(t->stss); t->stss = NULL; }
                    free(raw);
                }
            }
        }
        fseeko(fp, (off_t)bend, SEEK_SET);
    }
}

static inline int mp4_commit_trak(mp4_demux_t *m, mp4_trak_tmp_t *t)
{
    if (!t->is_video || !t->codec || t->nsamples == 0u || !t->stsc || t->nstsc == 0u ||
        !t->chunks || !t->timescale || (t->const_sz == 0u && !t->sizes))
        return -1;
    uint64_t *offs = (uint64_t *)malloc(t->nsamples * sizeof(uint64_t));
    uint64_t *pts  = (uint64_t *)malloc(t->nsamples * sizeof(uint64_t));
    if (!offs || !pts) { free(offs); free(pts); return -1; }

    /* Expand stsc + stco/co64 + stsz into per-sample file offsets in O(nchunks + nstsc) */
    uint32_t s = 0u, ri = 0u;
    for (uint32_t ci = 0; ci < t->nchunks && s < t->nsamples; ci++) {
        const uint32_t chunk_num = ci + 1u;
        while (ri + 1u < t->nstsc && t->stsc[ri + 1u].first_chunk <= chunk_num) ri++;
        const uint32_t spc = (t->stsc[ri].first_chunk <= chunk_num && t->stsc[ri].samples_per_chunk > 0u)
            ? t->stsc[ri].samples_per_chunk : 1u;
        uint64_t pos = t->chunks[ci];
        for (uint32_t k = 0; k < spc && s < t->nsamples; k++, s++) {
            offs[s] = pos;
            pos += t->const_sz ? t->const_sz : t->sizes[s];
        }
    }
    if (s < t->nsamples) { free(offs); free(pts); return -1; }

    /* Expand stts into microsecond PTS */
    uint64_t ticks = 0u;
    uint32_t pi = 0u;
    for (uint32_t i = 0; i < t->nstts && pi < t->nsamples; i++) {
        for (uint32_t k = 0; k < t->stts[i].count && pi < t->nsamples; k++, pi++) {
            pts[pi] = (ticks * 1000000ULL) / t->timescale;
            ticks += t->stts[i].delta;
        }
    }
    while (pi < t->nsamples) { pts[pi] = (ticks * 1000000ULL) / t->timescale; pi++; }

    m->codec = t->codec;
    m->width = t->width;
    m->height = t->height;
    m->timescale = t->timescale;
    m->duration_us = (ticks * 1000000ULL) / t->timescale;
    m->fps = m->duration_us > 0u ? (float)((double)t->nsamples * 1e6 / (double)m->duration_us) : 30.0f;
    m->nal_len_size = t->nal_len_size ? t->nal_len_size : 4u;
    m->extradata = t->extra;         t->extra = NULL;
    m->extradata_len = t->extra_len;
    m->nsamples = t->nsamples;
    m->sample_size_const = t->const_sz;
    m->sample_sizes = t->sizes;      t->sizes = NULL;
    m->sample_offsets = offs;
    m->sample_pts_us = pts;
    m->sync_samples = t->stss;       t->stss = NULL;
    m->nsync = t->nstss;
    return 0;
}

/* Open an MP4/MOV/M4V file and index its primary H.264/HEVC video track. Returns 0 on success. */
static inline int mp4_open(mp4_demux_t *m, const char *path)
{
    memset(m, 0, sizeof *m);
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    if (fseeko(fp, 0, SEEK_END) != 0) { fclose(fp); return -1; }
    const int64_t fsz = (int64_t)ftello(fp);
    if (fsz < 16) { fclose(fp); return -1; }
    fseeko(fp, 0, SEEK_SET);
    m->fp = fp;

    const uint64_t file_end = (uint64_t)fsz;
    int found = 0;
    while ((uint64_t)ftello(fp) + 8u <= file_end && !found) {
        uint64_t bend = 0; uint32_t type = 0;
        if (!mp4_read_box_hdr(fp, file_end, &bend, &type)) break;
        if (type == mp4_fourcc('m','o','o','v')) {
            while ((uint64_t)ftello(fp) + 8u <= bend && !found) {
                uint64_t tend = 0; uint32_t ttype = 0;
                if (!mp4_read_box_hdr(fp, bend, &tend, &ttype)) break;
                if (ttype == mp4_fourcc('t','r','a','k')) {
                    mp4_trak_tmp_t tmp;
                    memset(&tmp, 0, sizeof tmp);
                    mp4_walk_trak(fp, tend, &tmp);
                    if (mp4_commit_trak(m, &tmp) == 0) found = 1;
                    mp4_trak_free(&tmp);
                }
                fseeko(fp, (off_t)tend, SEEK_SET);
            }
        }
        fseeko(fp, (off_t)bend, SEEK_SET);
    }
    if (!found) { mp4_close(m); return -1; }
    return 0;
}

static inline int mp4_is_keyframe(const mp4_demux_t *m, uint32_t idx)
{
    if (!m->sync_samples || m->nsync == 0u) return 1; /* absent stss means all samples are sync */
    uint32_t lo = 0u, hi = m->nsync;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (m->sync_samples[mid] < idx) lo = mid + 1u;
        else hi = mid;
    }
    return lo < m->nsync && m->sync_samples[lo] == idx;
}

/* Seek to the nearest IDR keyframe at or before target_us. */
static inline uint32_t mp4_seek_us(const mp4_demux_t *m, uint64_t target_us)
{
    if (!m || m->nsamples == 0u) return 0u;
    uint32_t lo = 0u, hi = m->nsamples;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (m->sample_pts_us[mid] <= target_us) lo = mid + 1u;
        else hi = mid;
    }
    uint32_t s = lo > 0u ? lo - 1u : 0u;
    if (!m->sync_samples || m->nsync == 0u) return s;
    /* Snap backward to the closest IDR keyframe <= s */
    uint32_t klo = 0u, khi = m->nsync;
    while (klo < khi) {
        const uint32_t mid = klo + (khi - klo) / 2u;
        if (m->sync_samples[mid] <= s) klo = mid + 1u;
        else khi = mid;
    }
    return klo > 0u ? m->sync_samples[klo - 1u] : m->sync_samples[0];
}

/* Read sample `idx` into `out` as Annex-B (prepends SPS/PPS/VPS on keyframes).
 * Returns byte count written, or -1 on error / buffer too small. */
static inline int mp4_read_au(mp4_demux_t *m, uint32_t idx, uint8_t *out, uint32_t cap,
                              int *out_key, uint64_t *out_pts_us)
{
    if (!m || !m->fp || idx >= m->nsamples) return -1;
    const uint32_t raw_sz = m->sample_size_const ? m->sample_size_const : m->sample_sizes[idx];
    const int key = mp4_is_keyframe(m, idx);
    if (out_key) *out_key = key;
    if (out_pts_us) *out_pts_us = m->sample_pts_us[idx];

    uint32_t w = 0u;
    if (key && m->extradata && m->extradata_len > 0u) {
        if (m->extradata_len > cap) return -1;
        memcpy(out, m->extradata, m->extradata_len);
        w += m->extradata_len;
    }
    uint8_t *raw = (uint8_t *)malloc(raw_sz);
    if (!raw) return -1;
    if (fseeko(m->fp, (off_t)m->sample_offsets[idx], SEEK_SET) != 0 ||
        fread(raw, 1, raw_sz, m->fp) != raw_sz) {
        free(raw);
        return -1;
    }

    const uint32_t ls = m->nal_len_size;
    uint32_t pos = 0u;
    while (pos + ls <= raw_sz) {
        uint32_t nlen = 0u;
        for (uint32_t i = 0; i < ls; i++) nlen = (nlen << 8) | raw[pos + i];
        pos += ls;
        if (nlen == 0u || pos + nlen > raw_sz) break;
        if (w + 4u + nlen > cap) { free(raw); return -1; }
        out[w++] = 0; out[w++] = 0; out[w++] = 0; out[w++] = 1;
        memcpy(out + w, raw + pos, nlen);
        w += nlen;
        pos += nlen;
    }
    free(raw);
    return (int)w;
}

#endif /* TG_CINEMA_MP4_DEMUX_H */
