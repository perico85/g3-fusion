// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * companion.h — Wireless discovery (UDP :4176) + read-only DVR & Telemetry HTTP API (:4178)
 * for G3 Fusion Cast (Android) and G3 Fusion Desktop (Windows/Linux).
 * Started only when pcdisplay_bridge runs with -p PORT -A.
 * Never writes to /system or /vendor; DVR downloads strictly index a scanned allowlist
 * (no path traversal) and stream asynchronously so discovery/telemetry never stall.
 */
#ifndef G3_PCDISPLAY_COMPANION_H
#define G3_PCDISPLAY_COMPANION_H

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define G3_CAST_UDP_PORT       4176
#define G3_CAST_HTTP_PORT      4178
#define G3_DVR_MAX_CLIPS       64
#define G3_MAX_CONCURRENT_DL   2

#ifndef G3_BLACKBOX_LOG
#ifdef TG_PATH_BLACKBOX_LOG
#define G3_BLACKBOX_LOG TG_PATH_BLACKBOX_LOG
#else
#define G3_BLACKBOX_LOG "/blackbox/system/system.log"
#endif
#endif

#ifndef G3_SOC_MONITOR
#ifdef TG_PATH_SOC_MONITOR
#define G3_SOC_MONITOR TG_PATH_SOC_MONITOR
#else
#define G3_SOC_MONITOR "/sys/devices/platform/soc/f8100000.apb/f8046000.omc"
#endif
#endif

typedef struct {
    char path[512];
    char name[256];
    unsigned long long size;
    long long mtime;
} g3_dvr_clip_t;

typedef struct {
    int stream_port;
    int http_port;
    int udp_port;
    volatile sig_atomic_t *exit_flag;
} g3_companion_cfg_t;

typedef struct {
    int cfd;
    char path[512];
    char safe_name[256];
    volatile sig_atomic_t *exit_flag;
} g3_dl_job_t;

static pthread_mutex_t g3_clips_mu = PTHREAD_MUTEX_INITIALIZER;
static g3_dvr_clip_t g3_clips[G3_DVR_MAX_CLIPS];
static int g3_clip_count = 0;

static pthread_mutex_t g3_dl_mu = PTHREAD_MUTEX_INITIALIZER;
static int g3_dl_active = 0;

static const char *g3_root_path(char *dst, size_t cap, const char *abs_path) {
    const char *root = getenv("TG_ROOT");
    if (root && *root) {
        size_t rlen = strlen(root);
        while (rlen > 1 && root[rlen - 1] == '/') rlen--;
        snprintf(dst, cap, "%.*s%s%s", (int)rlen, root, abs_path[0] == '/' ? "" : "/", abs_path);
    } else {
        snprintf(dst, cap, "%s", abs_path);
    }
    return dst;
}

static int g3_has_video_ext(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    return !strcasecmp(dot, ".mp4") || !strcasecmp(dot, ".mov") || !strcasecmp(dot, ".m4v");
}

static int g3_cmp_clip_desc(const void *a, const void *b) {
    const g3_dvr_clip_t *ca = (const g3_dvr_clip_t *)a;
    const g3_dvr_clip_t *cb = (const g3_dvr_clip_t *)b;
    if (cb->mtime != ca->mtime) return (cb->mtime > ca->mtime) ? 1 : -1;
    return strcmp(cb->name, ca->name);
}

static int g3_clip_is_newer(long long mtime, const char *name, const g3_dvr_clip_t *other) {
    if (mtime != other->mtime) return mtime > other->mtime;
    return strcmp(name, other->name) > 0;
}

static void g3_record_clip(const char *full, const char *name, unsigned long long size, long long mtime) {
    for (int i = 0; i < g3_clip_count; i++) {
        if (!strcmp(g3_clips[i].name, name) && g3_clips[i].size == size) return;
    }
    int slot = -1;
    if (g3_clip_count < G3_DVR_MAX_CLIPS) {
        slot = g3_clip_count++;
    } else {
        int oldest = 0;
        for (int i = 1; i < g3_clip_count; i++) {
            if (g3_clip_is_newer(g3_clips[oldest].mtime, g3_clips[oldest].name, &g3_clips[i])) {
                oldest = i;
            }
        }
        if (g3_clip_is_newer(mtime, name, &g3_clips[oldest])) slot = oldest;
    }
    if (slot < 0) return;
    g3_dvr_clip_t *c = &g3_clips[slot];
    snprintf(c->path, sizeof c->path, "%s", full);
    snprintf(c->name, sizeof c->name, "%s", name);
    c->size = size;
    c->mtime = mtime;
}

static void g3_scan_dir_depth(const char *dir, int recurse_subdirs) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char full[512];
        int n = snprintf(full, sizeof full, "%s/%s", dir, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof full) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (recurse_subdirs > 0) g3_scan_dir_depth(full, recurse_subdirs - 1);
            continue;
        }
        if (!S_ISREG(st.st_mode) || st.st_size <= 0) continue;
        if (!g3_has_video_ext(de->d_name)) continue;
        g3_record_clip(full, de->d_name, (unsigned long long)st.st_size, (long long)st.st_mtime);
    }
    closedir(d);
}

/* Caller must hold g3_clips_mu. */
static void g3_scan_dvr_locked(void) {
    g3_clip_count = 0;
    const char *override = getenv("G3_DVR_DIR");
    if (override && *override) {
        g3_scan_dir_depth(override, 2);
    } else {
        char p[512];
        DIR *mr = opendir(g3_root_path(p, sizeof p, "/mnt/media_rw"));
        if (mr) {
            struct dirent *de;
            while ((de = readdir(mr)) != NULL) {
                if (de->d_name[0] == '.') continue;
                char sub[512];
                int n = snprintf(sub, sizeof sub, "%s/%s/DCIM", p, de->d_name);
                if (n > 0 && (size_t)n < sizeof sub) g3_scan_dir_depth(sub, 1);
                n = snprintf(sub, sizeof sub, "%s/%s/Movies", p, de->d_name);
                if (n > 0 && (size_t)n < sizeof sub) g3_scan_dir_depth(sub, 1);
                n = snprintf(sub, sizeof sub, "%s/%s/Cinema", p, de->d_name);
                if (n > 0 && (size_t)n < sizeof sub) g3_scan_dir_depth(sub, 1);
            }
            closedir(mr);
        }
        static const char *const dcim_dirs[] = {
            "/storage/sdcard0/DCIM",
            "/storage/sdcard0/Movies",
            "/storage/sdcard0/Cinema",
            "/sdcard/DCIM",
            "/sdcard/Movies",
        };
        for (size_t i = 0; i < sizeof(dcim_dirs) / sizeof(dcim_dirs[0]); i++) {
            g3_scan_dir_depth(g3_root_path(p, sizeof p, dcim_dirs[i]), 1);
        }
    }
    if (g3_clip_count > 1)
        qsort(g3_clips, (size_t)g3_clip_count, sizeof g3_clips[0], g3_cmp_clip_desc);
}

static int g3_read_int_file(const char *path, int fallback) {
    FILE *f = fopen(path, "r");
    if (!f) return fallback;
    int v = fallback;
    if (fscanf(f, "%d", &v) != 1) v = fallback;
    fclose(f);
    return v;
}

static int g3_cmp_int(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

/* Reads Goggles 3 real battery SoC from /blackbox/system/system.log ("real_soc:NN"),
 * falling back to standard Linux power_supply sysfs when absent. */
static int g3_read_g3_battery(void) {
    char p[512];
    FILE *f = fopen(g3_root_path(p, sizeof p, G3_BLACKBOX_LOG), "rb");
    if (f) {
        int found = -1;
        long size = (fseek(f, 0, SEEK_END) == 0) ? ftell(f) : 0;
        for (long want = 64L << 10; size > 0 && found < 0 && want <= (1L << 20); want *= 4) {
            long take = size > want ? want : size;
            char *buf = (char *)malloc((size_t)take + 1);
            if (!buf || fseek(f, size - take, SEEK_SET) != 0) { free(buf); break; }
            size_t got = fread(buf, 1, (size_t)take, f);
            for (size_t i = 0; i < got; i++) if (!buf[i]) buf[i] = ' ';
            buf[got] = '\0';
            char *last = NULL;
            for (char *q = strstr(buf, "real_soc:"); q; q = strstr(q + 1, "real_soc:")) {
                if (!strchr(q, '\n')) break;
                last = q;
            }
            if (last) {
                int soc = -1;
                if (sscanf(last, "real_soc:%d", &soc) == 1 && soc >= 0 && soc <= 100) found = soc;
            }
            free(buf);
            if (take == size) break;
        }
        fclose(f);
        if (found >= 0) return found;
    }
    return g3_read_int_file(g3_root_path(p, sizeof p, "/sys/class/power_supply/battery/capacity"), -1);
}

/* Reads Goggles 3 on-chip SoC thermal monitor median (temp0..temp7 in millidegrees),
 * falling back to thermal_zone0 when absent. */
static int g3_read_g3_cpu_c(void) {
    char base[512], p[560];
    g3_root_path(base, sizeof base, G3_SOC_MONITOR);
    snprintf(p, sizeof p, "%s/start", base);
    if (g3_read_int_file(p, 0) != 0) {
        int temps[8], n = 0;
        for (; n < 8; n++) {
            snprintf(p, sizeof p, "%s/temp%d", base, n);
            int raw = g3_read_int_file(p, -999999);
            if (raw == -999999) break;
            temps[n] = raw;
        }
        if (n > 0) {
            qsort(temps, (size_t)n, sizeof temps[0], g3_cmp_int);
            int med = (n % 2) ? temps[n / 2] : (temps[n / 2 - 1] + temps[n / 2]) / 2;
            return med > 1000 ? (med + 500) / 1000 : med;
        }
    }
    int raw = g3_read_int_file(g3_root_path(p, sizeof p, "/sys/class/thermal/thermal_zone0/temp"), -1);
    return raw > 1000 ? (raw + 500) / 1000 : raw;
}

static void g3_read_sd_stats(unsigned long long *free_mb, unsigned long long *total_mb) {
    *free_mb = 0;
    *total_mb = 0;
    struct statvfs sv;
    const char *env_sd = getenv("G3_DVR_DIR");
    if (env_sd && *env_sd && statvfs(env_sd, &sv) == 0 && sv.f_blocks > 0) {
        unsigned long long bs = sv.f_frsize ? (unsigned long long)sv.f_frsize : (unsigned long long)sv.f_bsize;
        *free_mb = ((unsigned long long)sv.f_bavail * bs) / (1024ull * 1024ull);
        *total_mb = ((unsigned long long)sv.f_blocks * bs) / (1024ull * 1024ull);
        return;
    }
    static const char *const roots[] = {
        "/mnt/media_rw/sdcard0/DCIM",
        "/mnt/media_rw/sdcard0",
        "/storage/sdcard0",
        "/sdcard",
    };
    char p[512];
    for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
        if (statvfs(g3_root_path(p, sizeof p, roots[i]), &sv) == 0 && sv.f_blocks > 0) {
            unsigned long long bs = sv.f_frsize ? (unsigned long long)sv.f_frsize : (unsigned long long)sv.f_bsize;
            *free_mb = ((unsigned long long)sv.f_bavail * bs) / (1024ull * 1024ull);
            *total_mb = ((unsigned long long)sv.f_blocks * bs) / (1024ull * 1024ull);
            return;
        }
    }
}

static int g3_send_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    while (len) {
        ssize_t w = send(fd, p, len, MSG_NOSIGNAL);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (w == 0) return -1;
        p += w;
        len -= (size_t)w;
    }
    return 0;
}

static void g3_send_json(int fd, const char *status, const char *json) {
    char hdr[320];
    size_t jlen = strlen(json);
    int n = snprintf(hdr, sizeof hdr,
        "HTTP/1.1 %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Connection: close\r\n\r\n",
        status, jlen);
    if (n > 0 && g3_send_all(fd, hdr, (size_t)n) == 0) {
        (void)g3_send_all(fd, json, jlen);
    }
}

static void g3_json_escape(char *dst, size_t cap, const char *src) {
    size_t o = 0;
    for (; *src && o + 2 < cap; src++) {
        unsigned char c = (unsigned char)*src;
        if (c == '"' || c == '\\') { dst[o++] = '\\'; dst[o++] = (char)c; }
        else if (c >= 0x20) dst[o++] = (char)c;
    }
    dst[o] = '\0';
}

static void g3_safe_filename(char *dst, size_t cap, const char *src, int fallback_id) {
    size_t o = 0;
    for (; src && *src && o + 1 < cap && o < 128; src++) {
        unsigned char c = (unsigned char)*src;
        if (isalnum(c) || c == '.' || c == '_' || c == '-') {
            if (o == 0 && c == '.') continue;
            dst[o++] = (char)c;
        }
    }
    dst[o] = '\0';
    if (o == 0) snprintf(dst, cap, "G3_DVR_%d.mp4", fallback_id);
}

static void *g3_dvr_download_thread(void *arg) {
    g3_dl_job_t *job = (g3_dl_job_t *)arg;
    struct timeval tv = { .tv_sec = 30, .tv_usec = 0 };
    setsockopt(job->cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    int ffd = open(job->path, O_RDONLY | O_CLOEXEC);
    if (ffd < 0) {
        g3_send_json(job->cfd, "404 Not Found", "{\"error\":\"cannot open clip\"}");
        goto done;
    }
    struct stat st;
    if (fstat(ffd, &st) != 0) {
        close(ffd);
        g3_send_json(job->cfd, "500 Internal Server Error", "{\"error\":\"stat failed\"}");
        goto done;
    }
    {
        const char *dot = strrchr(job->safe_name, '.');
        const char *mime = (dot && !strcasecmp(dot, ".mov")) ? "video/quicktime" : "video/mp4";
        char hdr[768];
        int hn = snprintf(hdr, sizeof hdr,
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %llu\r\n"
            "Content-Disposition: attachment; filename=\"%s\"\r\n"
            "Access-Control-Allow-Origin: *\r\n"
            "Connection: close\r\n\r\n",
            mime, (unsigned long long)st.st_size, job->safe_name);
        if (hn <= 0 || g3_send_all(job->cfd, hdr, (size_t)hn) != 0) {
            close(ffd);
            goto done;
        }
    }

    uint8_t chunk[65536];
    ssize_t n;
    while ((n = read(ffd, chunk, sizeof chunk)) > 0) {
        if (*job->exit_flag) break;
        if (g3_send_all(job->cfd, chunk, (size_t)n) != 0) break;
    }
    close(ffd);

done:
    close(job->cfd);
    free(job);
    pthread_mutex_lock(&g3_dl_mu);
    if (g3_dl_active > 0) g3_dl_active--;
    pthread_mutex_unlock(&g3_dl_mu);
    return NULL;
}

/* Returns 1 if socket fd ownership was transferred to an async worker thread (do not close). */
static int g3_handle_http(int fd, const g3_companion_cfg_t *cfg) {
    struct timeval tv = { .tv_sec = 5, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    char req[1024];
    ssize_t r = recv(fd, req, sizeof req - 1, 0);
    if (r <= 0) return 0;
    req[r] = '\0';

    char method[16] = {0}, path[256] = {0};
    if (sscanf(req, "%15s %255s", method, path) != 2) {
        g3_send_json(fd, "400 Bad Request", "{\"error\":\"bad request\"}");
        return 0;
    }
    if (strcmp(method, "GET") != 0) {
        g3_send_json(fd, "405 Method Not Allowed", "{\"error\":\"GET only\"}");
        return 0;
    }

    if (!strcmp(path, "/api/info")) {
        int batt = g3_read_g3_battery();
        int cpu_c = g3_read_g3_cpu_c();
        unsigned long long free_mb = 0, total_mb = 0;
        g3_read_sd_stats(&free_mb, &total_mb);
        char json[512];
        snprintf(json, sizeof json,
            "{\"model\":\"DJI Goggles 3\",\"suite\":\"G3 Fusion\",\"stream_port\":%d,"
            "\"http_port\":%d,\"battery\":%d,\"cpu_c\":%d,\"sd_free_mb\":%llu,\"sd_total_mb\":%llu}",
            cfg->stream_port, cfg->http_port, batt, cpu_c, free_mb, total_mb);
        g3_send_json(fd, "200 OK", json);
        return 0;
    }

    if (!strcmp(path, "/api/dvr")) {
        size_t cap = 24576;
        char *buf = (char *)malloc(cap);
        if (!buf) { g3_send_json(fd, "500 Internal Server Error", "{\"error\":\"oom\"}"); return 0; }
        pthread_mutex_lock(&g3_clips_mu);
        g3_scan_dvr_locked();
        size_t off = (size_t)snprintf(buf, cap, "{\"clips\":[");
        for (int i = 0; i < g3_clip_count && off + 640 < cap; i++) {
            char esc[512];
            g3_json_escape(esc, sizeof esc, g3_clips[i].name);
            off += (size_t)snprintf(buf + off, cap - off,
                "%s{\"id\":%d,\"name\":\"%s\",\"size\":%llu,\"mtime\":%lld}",
                i ? "," : "", i, esc, g3_clips[i].size, g3_clips[i].mtime);
        }
        pthread_mutex_unlock(&g3_clips_mu);
        snprintf(buf + off, cap - off, "]}");
        g3_send_json(fd, "200 OK", buf);
        free(buf);
        return 0;
    }

    if (!strncmp(path, "/api/dvr/", 9)) {
        const char *id_str = path + 9;
        if (!isdigit((unsigned char)id_str[0])) {
            g3_send_json(fd, "400 Bad Request", "{\"error\":\"bad clip id\"}");
            return 0;
        }
        char *endp = NULL;
        long lid = strtol(id_str, &endp, 10);
        if (!endp || *endp != '\0' || lid < 0 || lid >= G3_DVR_MAX_CLIPS) {
            g3_send_json(fd, "404 Not Found", "{\"error\":\"clip not found\"}");
            return 0;
        }
        int id = (int)lid;
        char clip_path[512] = {0}, clip_name[256] = {0};
        pthread_mutex_lock(&g3_clips_mu);
        if (g3_clip_count == 0) g3_scan_dvr_locked();
        int ok = (id >= 0 && id < g3_clip_count);
        if (ok) {
            snprintf(clip_path, sizeof clip_path, "%s", g3_clips[id].path);
            snprintf(clip_name, sizeof clip_name, "%s", g3_clips[id].name);
        }
        pthread_mutex_unlock(&g3_clips_mu);
        if (!ok) {
            g3_send_json(fd, "404 Not Found", "{\"error\":\"clip not found\"}");
            return 0;
        }

        pthread_mutex_lock(&g3_dl_mu);
        if (g3_dl_active >= G3_MAX_CONCURRENT_DL) {
            pthread_mutex_unlock(&g3_dl_mu);
            g3_send_json(fd, "503 Service Unavailable", "{\"error\":\"too many concurrent downloads\"}");
            return 0;
        }
        g3_dl_active++;
        pthread_mutex_unlock(&g3_dl_mu);

        g3_dl_job_t *job = (g3_dl_job_t *)calloc(1, sizeof *job);
        if (!job) {
            pthread_mutex_lock(&g3_dl_mu);
            g3_dl_active--;
            pthread_mutex_unlock(&g3_dl_mu);
            g3_send_json(fd, "500 Internal Server Error", "{\"error\":\"oom\"}");
            return 0;
        }
        job->cfd = fd;
        snprintf(job->path, sizeof job->path, "%s", clip_path);
        g3_safe_filename(job->safe_name, sizeof job->safe_name, clip_name, id);
        job->exit_flag = cfg->exit_flag;

        pthread_t th;
        if (pthread_create(&th, NULL, g3_dvr_download_thread, job) == 0) {
            pthread_detach(th);
            return 1;
        }
        free(job);
        pthread_mutex_lock(&g3_dl_mu);
        g3_dl_active--;
        pthread_mutex_unlock(&g3_dl_mu);
        g3_send_json(fd, "500 Internal Server Error", "{\"error\":\"download worker unavailable\"}");
        return 0;
    }

    g3_send_json(fd, "404 Not Found", "{\"error\":\"not found\"}");
    return 0;
}

static void *g3_companion_thread(void *arg) {
    g3_companion_cfg_t cfg = *(g3_companion_cfg_t *)arg;
    free(arg);

    int ufd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (ufd >= 0) {
        int one = 1;
        setsockopt(ufd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_in ua = { .sin_family = AF_INET, .sin_port = htons((uint16_t)cfg.udp_port) };
        ua.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(ufd, (struct sockaddr *)&ua, sizeof ua) < 0) { close(ufd); ufd = -1; }
    }

    int hfd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (hfd >= 0) {
        int one = 1;
        setsockopt(hfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_in ha = { .sin_family = AF_INET, .sin_port = htons((uint16_t)cfg.http_port) };
        ha.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(hfd, (struct sockaddr *)&ha, sizeof ha) < 0 || listen(hfd, 8) < 0) {
            close(hfd); hfd = -1;
        }
    }

    while (!*cfg.exit_flag && (ufd >= 0 || hfd >= 0)) {
        struct pollfd pfds[2];
        nfds_t n = 0;
        int ui = -1, hi = -1;
        if (ufd >= 0) { ui = (int)n; pfds[n++] = (struct pollfd){ .fd = ufd, .events = POLLIN }; }
        if (hfd >= 0) { hi = (int)n; pfds[n++] = (struct pollfd){ .fd = hfd, .events = POLLIN }; }
        int rc = poll(pfds, n, 400);
        if (rc <= 0) continue;

        if (ui >= 0 && (pfds[ui].revents & POLLIN)) {
            char buf[32];
            struct sockaddr_in from;
            socklen_t flen = sizeof from;
            ssize_t r = recvfrom(ufd, buf, sizeof buf - 1, MSG_DONTWAIT, (struct sockaddr *)&from, &flen);
            if (r >= 7 && !memcmp(buf, "G3CAST?", 7)) {
                char resp[96];
                int rn = snprintf(resp, sizeof resp, "G3CAST! %d %d Goggles3\n",
                                  cfg.stream_port, cfg.http_port);
                if (rn > 0) (void)sendto(ufd, resp, (size_t)rn, MSG_DONTWAIT,
                                         (struct sockaddr *)&from, flen);
            }
        }
        if (hi >= 0 && (pfds[hi].revents & POLLIN)) {
            int cfd = accept(hfd, NULL, NULL);
            if (cfd >= 0) {
                if (!g3_handle_http(cfd, &cfg)) close(cfd);
            }
        }
    }

    if (ufd >= 0) close(ufd);
    if (hfd >= 0) close(hfd);
    return NULL;
}

static int g3_env_port(const char *name, int dflt) {
    const char *v = getenv(name);
    if (!v || !*v) return dflt;
    int p = atoi(v);
    return (p >= 1024 && p <= 65535) ? p : dflt;
}

static void g3_companion_start(int stream_port, volatile sig_atomic_t *exit_flag) {
    g3_companion_cfg_t *cfg = (g3_companion_cfg_t *)malloc(sizeof *cfg);
    if (!cfg) return;
    cfg->stream_port = stream_port;
    cfg->http_port = g3_env_port("G3_COMPANION_HTTP_PORT", G3_CAST_HTTP_PORT);
    cfg->udp_port = g3_env_port("G3_COMPANION_UDP_PORT", G3_CAST_UDP_PORT);
    cfg->exit_flag = exit_flag;
    pthread_t th;
    if (pthread_create(&th, NULL, g3_companion_thread, cfg) == 0) pthread_detach(th);
    else free(cfg);
}

#endif
