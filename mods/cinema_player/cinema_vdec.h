// SPDX-License-Identifier: AGPL-3.0-or-later
/*
 * cinema_vdec.h — Hardware VC8000D H.264/HEVC decode & zero-copy VIDEO0 scan-out
 *                 for DJI Goggles 3 (zv902, fw 01.00.1600)
 *
 * Uses the exact same verified libduml_hal.so + libduml_vcodec.so ABI and
 * core.display gui_hide lease as mods/pcdisplay/bridge/{hwdec,dispout}.c.
 * Under -DTG_HOST, compiles as a safe no-op stub for host UI & demux testing.
 */
#ifndef TG_CINEMA_VDEC_H
#define TG_CINEMA_VDEC_H

#include "mp4_demux.h"
#include "tg_contract.h"
#include <stdint.h>

#ifdef TG_HOST

typedef struct { int dummy; } cinema_vdec_t;
static inline int cinema_gui_hide_begin(void) { return 0; }
static inline void cinema_gui_hide_end(void) {}
static inline int cinema_vdec_open(cinema_vdec_t *v, int codec, int w, int h, int stereo) {
    (void)v; (void)codec; (void)w; (void)h; (void)stereo; return 0;
}
static inline int cinema_vdec_submit(cinema_vdec_t *v, const uint8_t *au, int len, uint64_t pts) {
    (void)v; (void)au; (void)len; (void)pts; return 0;
}
static inline void cinema_vdec_close(cinema_vdec_t *v) { (void)v; }

#else /* Real DJI Goggles 3 (aarch64-linux-android28) */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define CV_STRM_SZ    0x1c8
#define CV_STRM_MEM   0x20
#define CV_STRM_W     0x30
#define CV_STRM_H     0x34
#define CV_STRM_LEN   0x40
#define CV_STRM_PTS   0x1c0

#define CV_FRM_SZ     0x330
#define CV_FRM_MEM    0x20
#define CV_FRM_FMT    0x28
#define CV_FRM_W      0x38
#define CV_FRM_H      0x3c
#define CV_FRM_STRIDE 0x40
#define CV_FRM_LUMA_H 0x4c
#define CV_FRM_VAL_A  0x50
#define CV_FRM_UV_ST  0x5c
#define CV_FRM_UV_OFF 0x60
#define CV_FRM_UV_H   0x68
#define CV_FRM_VAL_B  0x6c
#define CV_FRM_PLANES 0xb0

#define CV_U32(p, o)  (*(uint32_t *)((uint8_t *)(p) + (o)))
#define CV_U64(p, o)  (*(uint64_t *)((uint8_t *)(p) + (o)))
#define CV_PTR(p, o)  (*(void **)((uint8_t *)(p) + (o)))

#define CV_NSTRM      8
#define CV_NFRAME     12
#define CV_STRM_BYTES (2u << 20)

typedef struct { const char *name; void *attach, *detach, *rsv; } cv_hal_dev_t;
typedef struct __attribute__((packed)) {
    uint32_t codec, one;
    void *strm_empty_cb, *frame_start_cb, *frame_full_cb, *error_cb;
    void *user[4];
    uint8_t pad[0x50 - 72];
} cv_vdec_open_t;
typedef struct { void **frames, **strms; uint32_t nframes, nstrm; } cv_vdec_pool_t;
typedef struct __attribute__((packed)) {
    uint64_t z0, z1;
    cv_vdec_pool_t *pool;
    uint32_t scale_w, scale_h, stride_align, flag24;
    uint8_t no_reorder, pad29[3];
    uint32_t val2c;
} cv_vdec_start_t;
typedef struct __attribute__((packed)) {
    uint8_t enable, glb_alpha_en, pre_blend, _p0;
    uint32_t glb_alpha_val;
    uint8_t alg, order, _p1[2];
    uint32_t pos;
    int32_t hoffset, voffset;
} cv_blend_t;
typedef struct __attribute__((packed)) { uint32_t res, fmt, bitdepth; } cv_timing_t;
typedef struct __attribute__((packed)) { uint8_t en, _p[3]; int32_t hoff, voff, hsize, vsize; } cv_crop_t;
typedef int (*cv_pop_cb_t)(void *inst, int8_t plane, void *fb, void *user);

static struct {
    int  (*initialize)(cv_hal_dev_t *tbl);
    int  (*device_open)(const char *name, void *cfg, void **h);
    int  (*device_start)(void *h, void *cfg);
    int  (*device_stop)(void *h, void *cfg);
    int  (*device_close)(void *h);
    int  (*mem_alloc)(void *ion, void **mem, uint32_t size, uint32_t align, uint32_t a5, uint32_t a6);
    int  (*mem_map)(void *mem, void **va);
    int  (*mem_sync)(void *mem, uint32_t dir);
    int  (*mem_free)(void *mem);
    int  (*decstrm)(void *vdec, void *req);
    int  (*display_open)(void *dev, void **disp, uint8_t vop);
    int  (*display_close)(void *dev, void **disp);
    int  (*aquire_plane)(void *disp, uint8_t mode, int8_t *plane);
    int  (*release_plane)(void *disp, int8_t plane);
    int  (*reg_cb)(void *disp, int8_t plane, cv_pop_cb_t cb, void *user);
    int  (*push_frame)(void *disp, int8_t plane, void *fb);
    int  (*blending_set)(void *disp, int8_t plane, void *cfg);
    int  (*timing_set)(void *disp, void *cfg);
    int  (*crop_set)(void *disp, int8_t plane, void *cfg);
} cv_hal;

static cv_hal_dev_t g_cv_devs[4];
static int g_cv_hide_fd = -1;

static inline int cinema_gui_hide_begin(void)
{
    char p_hide[256], p_ack[256];
    snprintf(p_hide, sizeof p_hide, "%s/%s", TG_PATH_RUN, TG_FILE_GUI_HIDE);
    snprintf(p_ack,  sizeof p_ack,  "%s/%s", TG_PATH_RUN, TG_FILE_GUI_HIDDEN);
    for (int tries = 0; tries < 10; tries++) {
        int fd = open(p_hide, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
        if (fd < 0) return -1;
        if (flock(fd, LOCK_EX) < 0) { close(fd); return -1; }
        struct stat st1, st2;
        if (fstat(fd, &st1) == 0 && stat(p_hide, &st2) == 0 &&
            st1.st_dev == st2.st_dev && st1.st_ino == st2.st_ino) {
            char line[64];
            int n = snprintf(line, sizeof line, "%d alpha=0 keys=", (int)getpid());
            memset(line + n, ' ', sizeof line - 1 - (size_t)n);
            line[sizeof line - 1] = '\n';
            (void)!ftruncate(fd, 0);
            (void)!pwrite(fd, line, sizeof line, 0);
            for (int i = 0; i < 50; i++) {
                if (access(p_ack, F_OK) == 0) { g_cv_hide_fd = fd; return 0; }
                usleep(20000);
            }
            unlink(p_hide);
            close(fd);
            return -1;
        }
        close(fd);
    }
    return -1;
}

static inline void cinema_gui_hide_end(void)
{
    if (g_cv_hide_fd < 0) return;
    char p_hide[256], p_ack[256];
    snprintf(p_hide, sizeof p_hide, "%s/%s", TG_PATH_RUN, TG_FILE_GUI_HIDE);
    snprintf(p_ack,  sizeof p_ack,  "%s/%s", TG_PATH_RUN, TG_FILE_GUI_HIDDEN);
    unlink(p_hide);
    close(g_cv_hide_fd);
    g_cv_hide_fd = -1;
    for (int i = 0; i < 25 && access(p_ack, F_OK) == 0; i++) usleep(20000);
}

static inline int cv_load_hal(void)
{
    static int done;
    if (done) return done > 0 ? 0 : -1;
    done = -1;
    void *hh = dlopen("libduml_hal.so", RTLD_NOW | RTLD_GLOBAL);
    void *vc = dlopen("libduml_vcodec.so", RTLD_NOW | RTLD_GLOBAL);
    if (!hh || !vc) return -1;
#define CVL(lib, f, n) do { *(void **)&cv_hal.f = dlsym(lib, n); if (!cv_hal.f) return -1; } while (0)
    CVL(hh, initialize, "duss_hal_initialize");
    CVL(hh, device_open, "duss_hal_device_open");
    CVL(hh, device_start, "duss_hal_device_start");
    CVL(hh, device_stop, "duss_hal_device_stop");
    CVL(hh, device_close, "duss_hal_device_close");
    CVL(hh, mem_alloc, "duss_hal_mem_alloc");
    CVL(hh, mem_map, "duss_hal_mem_map");
    CVL(hh, mem_sync, "duss_hal_mem_sync");
    CVL(hh, mem_free, "duss_hal_mem_free");
    CVL(vc, decstrm, "duss_hal_vdec_decstrm");
    CVL(hh, display_open, "duss_hal_display_open");
    CVL(hh, display_close, "duss_hal_display_close");
    CVL(hh, aquire_plane, "duss_hal_display_aquire_plane");
    CVL(hh, release_plane, "duss_hal_display_release_plane");
    CVL(hh, reg_cb, "duss_hal_display_register_frame_cycle_callback");
    CVL(hh, push_frame, "duss_hal_display_push_frame");
    CVL(hh, blending_set, "duss_hal_display_plane_blending_set");
    *(void **)&cv_hal.timing_set = dlsym(hh, "duss_hal_display_timing_set");
    *(void **)&cv_hal.crop_set   = dlsym(hh, "duss_hal_display_plane_crop_set");
#undef CVL
    void *av = dlsym(vc, "duss_hal_attach_vdec"), *dv = dlsym(vc, "duss_hal_detach_vdec");
    void *ai = dlsym(hh, "duss_hal_attach_ion_mem"), *di = dlsym(hh, "duss_hal_detach_ion_mem");
    if (!ai) ai = dlsym(RTLD_DEFAULT, "duss_hal_attach_ion_mem");
    if (!di) di = dlsym(RTLD_DEFAULT, "duss_hal_detach_ion_mem");
    void *ad = dlsym(hh, "duss_hal_attach_disp"), *dd = dlsym(hh, "duss_hal_detach_disp");
    if (!av || !dv || !ai || !di || !ad || !dd) return -1;
    g_cv_devs[0] = (cv_hal_dev_t){ "/dev/vdec0", av, dv, NULL };
    g_cv_devs[1] = (cv_hal_dev_t){ "/dev/ion0", ai, di, NULL };
    g_cv_devs[2] = (cv_hal_dev_t){ "/dev/dji_display", ad, dd, NULL };
    g_cv_devs[3] = (cv_hal_dev_t){ NULL, NULL, NULL, NULL };
    if (cv_hal.initialize(g_cv_devs) != 0) return -1;
    done = 1;
    return 0;
}

typedef struct cinema_vdec cinema_vdec_t;
typedef struct { cinema_vdec_t *v; int idx; } cv_vop_ctx_t;

struct cinema_vdec {
    void *ion, *vdec, *disp_dev;
    void *disp[2];
    int8_t plane[2];
    int nvop, stereo;
    cv_vop_ctx_t vctx[2];
    cv_vdec_pool_t pool;
    void *strm[CV_NSTRM], *strm_va[CV_NSTRM];
    int strm_busy[CV_NSTRM];
    void *frame[CV_NFRAME], *frame_va[CV_NFRAME];
    struct { void *fb; uint32_t seq; uint8_t pend; } held[32];
    uint32_t pushed;
    void *ret_q[CV_NFRAME * 2];
    int ret_n, stop, ret_started;
    pthread_mutex_t mu;
    pthread_cond_t strm_cv, ret_cv;
    pthread_t ret_thr;
};

static int cv_cb_strm_empty(void *user, void *desc)
{
    cinema_vdec_t *v = (cinema_vdec_t *)user;
    pthread_mutex_lock(&v->mu);
    for (int i = 0; i < CV_NSTRM; i++) if (v->strm[i] == desc) { v->strm_busy[i] = 0; break; }
    pthread_cond_signal(&v->strm_cv);
    pthread_mutex_unlock(&v->mu);
    return 0;
}

static void cv_queue_return(cinema_vdec_t *v, void *fb)
{
    pthread_mutex_lock(&v->mu);
    if (v->ret_n < CV_NFRAME * 2) v->ret_q[v->ret_n++] = fb;
    pthread_cond_signal(&v->ret_cv);
    pthread_mutex_unlock(&v->mu);
}

static int cv_cb_pop(void *inst, int8_t plane, void *fb, void *user)
{
    (void)inst; (void)plane;
    cv_vop_ctx_t *vc = (cv_vop_ctx_t *)user;
    cinema_vdec_t *v = vc->v;
    uint8_t bit = (uint8_t)(1u << vc->idx);
    if (!fb) return 0;
    void *rel[32]; int nrel = 0;
    pthread_mutex_lock(&v->mu);
    int me = -1;
    for (int i = 0; i < 32; i++) if (v->held[i].fb == fb && (v->held[i].pend & bit)) { me = i; break; }
    if (me >= 0) {
        uint32_t seq = v->held[me].seq;
        for (int i = 0; i < 32; i++) {
            if (!v->held[i].fb || !(v->held[i].pend & bit)) continue;
            if (i != me && (int32_t)(v->held[i].seq - seq) >= 0) continue;
            v->held[i].pend &= (uint8_t)~bit;
            if (!v->held[i].pend) { rel[nrel++] = v->held[i].fb; v->held[i].fb = NULL; }
        }
    }
    pthread_mutex_unlock(&v->mu);
    for (int i = 0; i < nrel; i++) cv_queue_return(v, rel[i]);
    return 0;
}

static int cv_cb_frame_full(void *user, void *desc)
{
    cinema_vdec_t *v = (cinema_vdec_t *)user;
    if (v->stop || CV_U32(desc, CV_FRM_VAL_A) == 0 || CV_U32(desc, CV_FRM_VAL_B) == 0) {
        cv_queue_return(v, desc);
        return 0;
    }
    pthread_mutex_lock(&v->mu);
    int slot = -1;
    for (int i = 0; i < 32; i++) if (!v->held[i].fb) { slot = i; break; }
    if (slot < 0) { pthread_mutex_unlock(&v->mu); cv_queue_return(v, desc); return 0; }
    v->held[slot].fb = desc;
    v->held[slot].seq = ++v->pushed;
    v->held[slot].pend = (uint8_t)((1u << v->nvop) - 1u);
    pthread_mutex_unlock(&v->mu);

    for (int i = 0; i < v->nvop; i++) {
        if (cv_hal.push_frame(v->disp[i], v->plane[i], desc) != 0) {
            cv_cb_pop(NULL, v->plane[i], desc, &v->vctx[i]);
        }
    }
    return 0;
}

static int cv_cb_noop(void *u, void *d) { (void)u; (void)d; return 0; }

static void *cv_return_thread(void *arg)
{
    cinema_vdec_t *v = (cinema_vdec_t *)arg;
    for (;;) {
        pthread_mutex_lock(&v->mu);
        while (!v->ret_n && !v->stop) pthread_cond_wait(&v->ret_cv, &v->mu);
        if (!v->ret_n && v->stop) { pthread_mutex_unlock(&v->mu); break; }
        void *fb = v->ret_q[0];
        memmove(v->ret_q, v->ret_q + 1, (size_t)(--v->ret_n) * sizeof(void *));
        pthread_mutex_unlock(&v->mu);
        CV_U32(fb, CV_FRM_VAL_A) = 0;
        CV_U32(fb, CV_FRM_VAL_B) = 0;
        void *req[2] = { fb, NULL };
        if (v->vdec && !v->stop) cv_hal.decstrm(v->vdec, req);
    }
    return NULL;
}

static inline void cinema_vdec_close(cinema_vdec_t *v)
{
    if (!v) return;
    pthread_mutex_lock(&v->mu);
    v->stop = 1;
    pthread_cond_broadcast(&v->strm_cv);
    pthread_cond_broadcast(&v->ret_cv);
    pthread_mutex_unlock(&v->mu);
    if (v->ret_started) pthread_join(v->ret_thr, NULL);
    if (v->vdec) { uint32_t z = 0; cv_hal.device_stop(v->vdec, &z); cv_hal.device_close(v->vdec); }
    for (int i = 0; i < v->nvop; i++) {
        if (v->disp[i]) {
            if (v->stereo && i == 0 && cv_hal.timing_set) {
                cv_timing_t t0 = { 0, 0, 0 };
                cv_hal.timing_set(v->disp[0], &t0);
            }
            if (v->plane[i] >= 0) cv_hal.release_plane(v->disp[i], v->plane[i]);
            cv_hal.display_close(v->disp_dev, &v->disp[i]);
        }
    }
    if (v->disp_dev) cv_hal.device_close(v->disp_dev);
    for (int i = 0; i < CV_NSTRM; i++) {
        if (v->strm[i]) { void *m = CV_PTR(v->strm[i], CV_STRM_MEM); if (m) cv_hal.mem_free(m); free(v->strm[i]); }
    }
    for (int i = 0; i < CV_NFRAME; i++) {
        if (v->frame[i]) { void *m = CV_PTR(v->frame[i], CV_FRM_MEM); if (m) cv_hal.mem_free(m); free(v->frame[i]); }
    }
    if (v->ion) cv_hal.device_close(v->ion);
    pthread_mutex_destroy(&v->mu);
    pthread_cond_destroy(&v->strm_cv);
    pthread_cond_destroy(&v->ret_cv);
    memset(v, 0, sizeof *v);
}

static inline int cinema_vdec_open(cinema_vdec_t *v, int codec, int w, int h, int stereo)
{
    memset(v, 0, sizeof *v);
    v->plane[0] = v->plane[1] = -1;
    pthread_mutex_init(&v->mu, NULL);
    pthread_cond_init(&v->strm_cv, NULL);
    pthread_cond_init(&v->ret_cv, NULL);
    if (cv_load_hal() != 0) goto fail;

    uint32_t zero = 0;
    if (cv_hal.device_open("/dev/ion0", &zero, &v->ion) != 0) goto fail;
    if (cv_hal.device_open("/dev/dji_display", &zero, &v->disp_dev) != 0) goto fail;

    v->stereo = stereo ? 1 : 0;
    v->nvop = v->stereo ? 2 : 1;
    for (int i = 0; i < v->nvop; i++) {
        if (cv_hal.display_open(v->disp_dev, &v->disp[i], (uint8_t)i) != 0) goto fail;
        if (v->stereo && i == 0 && cv_hal.timing_set) {
            cv_timing_t t3d = { 1901u, 0u, 0u };
            cv_hal.timing_set(v->disp[0], &t3d);
        }
        v->plane[i] = 4; /* DUSS_DISP_PLANE_VIDEO0 */
        if (cv_hal.aquire_plane(v->disp[i], 6, &v->plane[i]) != 0) goto fail;
        v->vctx[i] = (cv_vop_ctx_t){ v, i };
        cv_hal.reg_cb(v->disp[i], v->plane[i], cv_cb_pop, &v->vctx[i]);
        if (v->stereo && cv_hal.crop_set) {
            const int ew = w / 2;
            cv_crop_t c = { 1, {0}, i * ew, 0, ew, h };
            cv_hal.crop_set(v->disp[i], v->plane[i], &c);
        }
        cv_blend_t bl = { 0 };
        bl.enable = 1; bl.glb_alpha_en = 1; bl.glb_alpha_val = 255; bl.order = 0;
        const int show_w = v->stereo ? (w / 2) : w;
        const int pan_w  = v->stereo ? 1280 : 1920;
        const int pan_h  = v->stereo ? 720 : 1080;
        if (show_w < pan_w) bl.hoffset = ((pan_w - show_w) / 2) & ~1;
        if (h < pan_h) bl.voffset = ((pan_h - h) / 2) & ~1;
        cv_hal.blending_set(v->disp[i], v->plane[i], &bl);
    }

    const uint32_t stride = (uint32_t)((w + 63) & ~63);
    const uint32_t fsz = stride * (uint32_t)h * 3u / 2u + 4096u;
    for (int i = 0; i < CV_NSTRM; i++) {
        v->strm[i] = calloc(1, CV_STRM_SZ);
        void *mem = NULL;
        if (!v->strm[i] || cv_hal.mem_alloc(v->ion, &mem, CV_STRM_BYTES, 4096, 0, 0) != 0 ||
            cv_hal.mem_map(mem, &v->strm_va[i]) != 0) goto fail;
        CV_PTR(v->strm[i], CV_STRM_MEM) = mem;
        CV_U32(v->strm[i], CV_STRM_W) = (uint32_t)w;
        CV_U32(v->strm[i], CV_STRM_H) = (uint32_t)h;
    }
    for (int i = 0; i < CV_NFRAME; i++) {
        v->frame[i] = calloc(1, CV_FRM_SZ);
        void *mem = NULL;
        if (!v->frame[i] || cv_hal.mem_alloc(v->ion, &mem, fsz, 4096, 0, 0) != 0 ||
            cv_hal.mem_map(mem, &v->frame_va[i]) != 0) goto fail;
        CV_PTR(v->frame[i], CV_FRM_MEM) = mem;
        CV_U32(v->frame[i], CV_FRM_FMT) = 2u; /* NV12 */
        CV_U32(v->frame[i], CV_FRM_W) = (uint32_t)w;
        CV_U32(v->frame[i], CV_FRM_H) = (uint32_t)h;
        CV_U32(v->frame[i], CV_FRM_STRIDE) = stride;
        CV_U32(v->frame[i], CV_FRM_LUMA_H) = (uint32_t)h;
        CV_U32(v->frame[i], CV_FRM_UV_ST) = stride;
        CV_U32(v->frame[i], CV_FRM_UV_OFF) = stride * (uint32_t)h;
        CV_U32(v->frame[i], CV_FRM_UV_H) = (uint32_t)(h / 2);
        CV_U32(v->frame[i], CV_FRM_PLANES) = 2u;
    }

    cv_vdec_open_t ocfg = { 0 };
    ocfg.codec = (codec == MP4_CODEC_HEVC) ? 1u : 0u;
    ocfg.one = 1u;
    ocfg.strm_empty_cb = (void *)cv_cb_strm_empty;
    ocfg.frame_start_cb = (void *)cv_cb_noop;
    ocfg.frame_full_cb = (void *)cv_cb_frame_full;
    ocfg.error_cb = (void *)cv_cb_noop;
    for (int i = 0; i < 4; i++) ocfg.user[i] = v;
    if (cv_hal.device_open("/dev/vdec0", &ocfg, &v->vdec) != 0) goto fail;

    v->pool = (cv_vdec_pool_t){ v->frame, v->strm, CV_NFRAME, CV_NSTRM };
    cv_vdec_start_t scfg = { 0 };
    scfg.pool = &v->pool;
    scfg.stride_align = 64u;
    scfg.no_reorder = 0u; /* movies may contain B-frames; allow decoder reorder! */
    if (cv_hal.device_start(v->vdec, &scfg) != 0) goto fail;

    if (pthread_create(&v->ret_thr, NULL, cv_return_thread, v) != 0) goto fail;
    v->ret_started = 1;
    return 0;

fail:
    cinema_vdec_close(v);
    return -1;
}

static inline int cinema_vdec_submit(cinema_vdec_t *v, const uint8_t *au, int len, uint64_t pts)
{
    if (!v || !v->vdec || len <= 0 || (uint32_t)len > CV_STRM_BYTES) return -1;
    pthread_mutex_lock(&v->mu);
    int idx = -1;
    while (!v->stop) {
        for (int i = 0; i < CV_NSTRM; i++) if (!v->strm_busy[i]) { idx = i; break; }
        if (idx >= 0) break;
        pthread_cond_wait(&v->strm_cv, &v->mu);
    }
    if (idx < 0 || v->stop) { pthread_mutex_unlock(&v->mu); return -1; }
    v->strm_busy[idx] = 1;
    pthread_mutex_unlock(&v->mu);

    memcpy(v->strm_va[idx], au, (size_t)len);
    cv_hal.mem_sync(CV_PTR(v->strm[idx], CV_STRM_MEM), 0);
    CV_U32(v->strm[idx], CV_STRM_LEN) = (uint32_t)len;
    CV_U64(v->strm[idx], CV_STRM_PTS) = pts;
    void *req[2] = { NULL, v->strm[idx] };
    return cv_hal.decstrm(v->vdec, req);
}

#endif /* TG_HOST */
#endif /* TG_CINEMA_VDEC_H */
