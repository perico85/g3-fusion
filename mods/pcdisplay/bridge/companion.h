// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * companion.h — Wireless discovery (UDP :4176) + read-only DVR & Telemetry HTTP API (:4178)
 * for G3 Fusion Cast (Android companion app). Started only when pcdisplay_bridge runs with -p PORT -A.
 * Never writes to /system or /vendor; DVR downloads strictly index a scanned allowlist (no path traversal).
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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define G3_CAST_UDP_PORT  4176
#define G3_CAST_HTTP_PORT 4178
#define G3_DVR_MAX_CLIPS  64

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

static g3_dvr_clip_t g3_clips[G3_DVR_MAX_CLIPS];
static int g3_clip_count = 0;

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

static void g3_scan_dir(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && g3_clip_count < G3_DVR_MAX_CLIPS) {
        if (de->d_name[0] == '.') continue;
        if (!g3_has_video_ext(de->d_name)) continue;
        char full[512];
        int n = snprintf(full, sizeof full, "%s/%s", dir, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof full) continue;
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) continue;
        int dup = 0;
        for (int i = 0; i < g3_clip_count; i++) {
            if (!strcmp(g3_clips[i].name, de->d_name) &&
                g3_clips[i].size == (unsigned long long)st.st_size) { dup = 1; break; }
        }
        if (dup) continue;
        g3_dvr_clip_t *c = &g3_clips[g3_clip_count++];
        snprintf(c->path, sizeof c->path, "%s", full);
        snprintf(c->name, sizeof c->name, "%s", de->d_name);
        c->size = (unsigned long long)st.st_size;
        c->mtime = (long long)st.st_mtime;
    }
    closedir(d);
}

static void g3_scan_dvr(void) {
    g3_clip_count = 0;
    const char *override = getenv("G3_DVR_DIR");
    if (override && *override) {
        g3_scan_dir(override);
    } else {
        static const char *const dirs[] = {
            "/storage/sdcard0/DCIM/100MEDIA",
            "/storage/sdcard0/DCIM",
            "/storage/sdcard0/Movies",
            "/sdcard/DCIM/100MEDIA",
            "/sdcard/DCIM",
            "/sdcard/Movies",
        };
        for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) g3_scan_dir(dirs[i]);
        DIR *mr = opendir("/mnt/media_rw");
        if (mr) {
            struct dirent *de;
            while ((de = readdir(mr)) != NULL && g3_clip_count < G3_DVR_MAX_CLIPS) {
                if (de->d_name[0] == '.') continue;
                char p[320];
                snprintf(p, sizeof p, "/mnt/media_rw/%s/DCIM/100MEDIA", de->d_name);
                g3_scan_dir(p);
                snprintf(p, sizeof p, "/mnt/media_rw/%s/DCIM", de->d_name);
                g3_scan_dir(p);
            }
            closedir(mr);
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

static void g3_send_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    while (len) {
        ssize_t w = send(fd, p, len, MSG_NOSIGNAL);
        if (w < 0) { if (errno == EINTR) continue; return; }
        if (w == 0) return;
        p += w;
        len -= (size_t)w;
    }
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
    if (n > 0) g3_send_all(fd, hdr, (size_t)n);
    g3_send_all(fd, json, jlen);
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

static void g3_handle_http(int fd, const g3_companion_cfg_t *cfg) {
    struct timeval tv = { .tv_sec = 5, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    char req[1024];
    ssize_t r = recv(fd, req, sizeof req - 1, 0);
    if (r <= 0) return;
    req[r] = '\0';

    char method[16] = {0}, path[256] = {0};
    if (sscanf(req, "%15s %255s", method, path) != 2) {
        g3_send_json(fd, "400 Bad Request", "{\"error\":\"bad request\"}");
        return;
    }
    if (strcmp(method, "GET") != 0) {
        g3_send_json(fd, "405 Method Not Allowed", "{\"error\":\"GET only\"}");
        return;
    }

    if (!strcmp(path, "/api/info")) {
        int batt = g3_read_int_file("/sys/class/power_supply/battery/capacity", -1);
        int cpu_m = g3_read_int_file("/sys/class/thermal/thermal_zone0/temp", -1);
        int cpu_c = cpu_m > 1000 ? (cpu_m + 500) / 1000 : cpu_m;
        unsigned long long free_mb = 0, total_mb = 0;
        struct statvfs sv;
        const char *sd = getenv("G3_DVR_DIR");
        if (!sd || !*sd) sd = "/storage/sdcard0";
        if (statvfs(sd, &sv) == 0 || statvfs("/sdcard", &sv) == 0) {
            free_mb = ((unsigned long long)sv.f_bavail * sv.f_frsize) / (1024ull * 1024ull);
            total_mb = ((unsigned long long)sv.f_blocks * sv.f_frsize) / (1024ull * 1024ull);
        }
        char json[512];
        snprintf(json, sizeof json,
            "{\"model\":\"DJI Goggles 3\",\"suite\":\"G3 Fusion\",\"stream_port\":%d,"
            "\"http_port\":%d,\"battery\":%d,\"cpu_c\":%d,\"sd_free_mb\":%llu,\"sd_total_mb\":%llu}",
            cfg->stream_port, cfg->http_port, batt, cpu_c, free_mb, total_mb);
        g3_send_json(fd, "200 OK", json);
        return;
    }

    if (!strcmp(path, "/api/dvr")) {
        g3_scan_dvr();
        size_t cap = 16384;
        char *buf = (char *)malloc(cap);
        if (!buf) { g3_send_json(fd, "500 Internal Server Error", "{\"error\":\"oom\"}"); return; }
        size_t off = (size_t)snprintf(buf, cap, "{\"clips\":[");
        for (int i = 0; i < g3_clip_count && off + 640 < cap; i++) {
            char esc[512];
            g3_json_escape(esc, sizeof esc, g3_clips[i].name);
            off += (size_t)snprintf(buf + off, cap - off,
                "%s{\"id\":%d,\"name\":\"%s\",\"size\":%llu,\"mtime\":%lld}",
                i ? "," : "", i, esc, g3_clips[i].size, g3_clips[i].mtime);
        }
        snprintf(buf + off, cap - off, "]}");
        g3_send_json(fd, "200 OK", buf);
        free(buf);
        return;
    }

    if (!strncmp(path, "/api/dvr/", 9)) {
        const char *id_str = path + 9;
        if (!isdigit((unsigned char)id_str[0])) {
            g3_send_json(fd, "400 Bad Request", "{\"error\":\"bad clip id\"}");
            return;
        }
        int id = atoi(id_str);
        if (g3_clip_count == 0) g3_scan_dvr();
        if (id < 0 || id >= g3_clip_count) {
            g3_send_json(fd, "404 Not Found", "{\"error\":\"clip not found\"}");
            return;
        }
        int ffd = open(g3_clips[id].path, O_RDONLY | O_CLOEXEC);
        if (ffd < 0) {
            g3_send_json(fd, "404 Not Found", "{\"error\":\"cannot open clip\"}");
            return;
        }
        struct stat st;
        if (fstat(ffd, &st) != 0) { close(ffd); return; }
        char hdr[768];
        int hn = snprintf(hdr, sizeof hdr,
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: video/mp4\r\n"
            "Content-Length: %llu\r\n"
            "Content-Disposition: attachment; filename=\"%s\"\r\n"
            "Access-Control-Allow-Origin: *\r\n"
            "Connection: close\r\n\r\n",
            (unsigned long long)st.st_size, g3_clips[id].name);
        if (hn > 0) g3_send_all(fd, hdr, (size_t)hn);

        uint8_t chunk[65536];
        ssize_t n;
        while ((n = read(ffd, chunk, sizeof chunk)) > 0) {
            if (*cfg->exit_flag) break;
            g3_send_all(fd, chunk, (size_t)n);
        }
        close(ffd);
        return;
    }

    g3_send_json(fd, "404 Not Found", "{\"error\":\"not found\"}");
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
        if (bind(hfd, (struct sockaddr *)&ha, sizeof ha) < 0 || listen(hfd, 4) < 0) {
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
                g3_handle_http(cfd, &cfg);
                close(cfd);
            }
        }
    }

    if (ufd >= 0) close(ufd);
    if (hfd >= 0) close(hfd);
    return NULL;
}

static void g3_companion_start(int stream_port, volatile sig_atomic_t *exit_flag) {
    g3_companion_cfg_t *cfg = (g3_companion_cfg_t *)malloc(sizeof *cfg);
    if (!cfg) return;
    cfg->stream_port = stream_port;
    cfg->http_port = G3_CAST_HTTP_PORT;
    cfg->udp_port = G3_CAST_UDP_PORT;
    cfg->exit_flag = exit_flag;
    pthread_t th;
    if (pthread_create(&th, NULL, g3_companion_thread, cfg) == 0) pthread_detach(th);
    else free(cfg);
}

#endif
