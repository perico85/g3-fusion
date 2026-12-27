// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * cinema_scan.h — MicroSD movie library scanner & metadata prober
 */
#ifndef TG_CINEMA_SCAN_H
#define TG_CINEMA_SCAN_H

#include "mp4_demux.h"
#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CINEMA_MAX_MOVIES 48

typedef struct {
    char     name[96];
    char     folder[32];
    char     path[384];
    int      codec;        /* MP4_CODEC_H264 or MP4_CODEC_HEVC */
    uint32_t width, height;
    uint64_t duration_us;
    uint64_t size_bytes;
    float    fps;
} cinema_movie_t;

typedef struct {
    cinema_movie_t items[CINEMA_MAX_MOVIES];
    int count;
    int total_found;
} cinema_library_t;

static inline int cinema_ext_mp4(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot || name[0] == '.') return 0;
    char ext[8];
    size_t i = 0;
    for (; dot[i + 1] && i < sizeof(ext) - 1; i++) ext[i] = (char)tolower((unsigned char)dot[i + 1]);
    ext[i] = 0;
    return !strcmp(ext, "mp4") || !strcmp(ext, "mov") || !strcmp(ext, "m4v");
}

static inline int cinema_cmp_movie(const void *a, const void *b)
{
    const cinema_movie_t *ma = (const cinema_movie_t *)a;
    const cinema_movie_t *mb = (const cinema_movie_t *)b;
    return strcmp(ma->name, mb->name);
}

static inline void cinema_scan_dir(const char *dir_path, const char *folder_tag, cinema_library_t *lib)
{
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!cinema_ext_mp4(e->d_name)) continue;
        char full[384];
        snprintf(full, sizeof full, "%s/%s", dir_path, e->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 1024) continue;
        lib->total_found++;
        if (lib->count >= CINEMA_MAX_MOVIES) continue;

        mp4_demux_t probe;
        if (mp4_open(&probe, full) != 0) continue;
        cinema_movie_t *m = &lib->items[lib->count++];
        snprintf(m->name, sizeof m->name, "%s", e->d_name);
        snprintf(m->folder, sizeof m->folder, "%s", folder_tag);
        snprintf(m->path, sizeof m->path, "%s", full);
        m->codec = probe.codec;
        m->width = probe.width;
        m->height = probe.height;
        m->duration_us = probe.duration_us;
        m->size_bytes = (uint64_t)st.st_size;
        m->fps = probe.fps;
        mp4_close(&probe);
    }
    closedir(d);
}

/* Scan standard microSD movie locations under `sd_root` (e.g. "/mnt/media_rw/sdcard0"). */
static inline void cinema_scan_library(const char *sd_root, cinema_library_t *lib)
{
    memset(lib, 0, sizeof *lib);
    if (!sd_root || !*sd_root) return;
    static const struct { const char *sub; const char *tag; } DIRS[] = {
        { "Movies",        "Movies" },
        { "Cinema",        "Cinema" },
        { "DCIM/100MEDIA", "DCIM" },
        { "",              "SD root" },
    };
    for (size_t i = 0; i < sizeof(DIRS) / sizeof(DIRS[0]); i++) {
        char p[384];
        if (DIRS[i].sub[0]) snprintf(p, sizeof p, "%s/%s", sd_root, DIRS[i].sub);
        else snprintf(p, sizeof p, "%s", sd_root);
        cinema_scan_dir(p, DIRS[i].tag, lib);
    }
    if (lib->count > 1) qsort(lib->items, (size_t)lib->count, sizeof(lib->items[0]), cinema_cmp_movie);
}

static inline void cinema_fmt_dur(char *out, size_t n, uint64_t us)
{
    uint64_t s = us / 1000000ULL;
    uint64_t h = s / 3600ULL;
    uint64_t m = (s % 3600ULL) / 60ULL;
    uint64_t r = s % 60ULL;
    if (h > 0) snprintf(out, n, "%llu:%02llu:%02llu", (unsigned long long)h, (unsigned long long)m, (unsigned long long)r);
    else snprintf(out, n, "%llu:%02llu", (unsigned long long)m, (unsigned long long)r);
}

static inline void cinema_fmt_size(char *out, size_t n, uint64_t bytes)
{
    if (bytes >= (1ULL << 30)) snprintf(out, n, "%.1f GB", (double)bytes / (double)(1ULL << 30));
    else snprintf(out, n, "%.0f MB", (double)bytes / (double)(1ULL << 20));
}

#endif /* TG_CINEMA_SCAN_H */
