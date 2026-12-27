/* SPDX-License-Identifier: AGPL-3.0-or-later
 * Goggles 3 (zv902, fw 01.00.1600) 2.4 GHz GFSK radio silencing during analog sessions.
 *
 * Adapted from Tinkerglass mods/analog/view/gfsk.c (AGPL-3.0-or-later):
 * DJI's 2.4 GHz remote transceiver (nRF52810, managed by dji_gfsk_agent) hops continuously
 * even without a paired remote, adding heat and near-field 2.4 GHz RF noise next to ELRS.
 * Stopping dji_gfsk_agent and holding the chip in reset while analog runs avoids this.
 * Scoped strictly to Goggles 3 (#if defined(__ANDROID__) && !defined(RK_N3)) and skipped
 * during the first 60 s after boot so DJI's updater version check completes undisturbed. */
#ifndef RK_GFSK_QUIET_H
#define RK_GFSK_QUIET_H

#if defined(__ANDROID__) && !defined(RK_N3)
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>

#define RK_GFSK_PROP     "dji.gfsk_agent_service"
#define RK_GFSK_SVC      "init.svc.dji_gfsk_agent"
#define RK_GFSK_RESET    "/sys/class/gpio/gpio56/value"
#define RK_GFSK_AMP      "/sys/class/gpio/gpio91/value"
#define RK_GFSK_SYNC     "/sys/class/gpio/gpio83/value"
#define RK_GFSK_UP_MS    60000LL
#define RK_GFSK_WAIT_MS  500

static int g_rk_gfsk_silenced;

static inline int rk_gfsk_pin(const char *path, const char *v)
{
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    int ok = fd >= 0 && write(fd, v, 1) == 1;
    if (fd >= 0) close(fd);
    return ok ? 0 : -1;
}

static inline int rk_gfsk_uptime_ready(void)
{
    struct timespec ts = {0};
#ifdef CLOCK_BOOTTIME
    if (clock_gettime(CLOCK_BOOTTIME, &ts) == 0)
        return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL >= RK_GFSK_UP_MS;
#endif
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
        return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL >= RK_GFSK_UP_MS;
    return 0;
}

static inline void rk_gfsk_restore(void)
{
    if (!g_rk_gfsk_silenced) return;
    __system_property_set(RK_GFSK_PROP, "1");
    g_rk_gfsk_silenced = 0;
}

static inline int rk_gfsk_quiet(void)
{
    if (g_rk_gfsk_silenced) return 0;
    if (!rk_gfsk_uptime_ready()) return 0;
    if (__system_property_set(RK_GFSK_PROP, "0") != 0) return -1;
    char v[PROP_VALUE_MAX];
    int stopped = 0;
    for (int t = 0; t <= RK_GFSK_WAIT_MS; t += 20) {
        if (__system_property_get(RK_GFSK_SVC, v) > 0 && strcmp(v, "stopped") == 0) {
            stopped = 1;
            break;
        }
        usleep(20000);
    }
    if (!stopped || rk_gfsk_pin(RK_GFSK_RESET, "0") != 0 ||
        rk_gfsk_pin(RK_GFSK_AMP, "1") != 0 || rk_gfsk_pin(RK_GFSK_SYNC, "0") != 0) {
        __system_property_set(RK_GFSK_PROP, "1");
        return -1;
    }
    g_rk_gfsk_silenced = 1;
    return 0;
}
#else
static inline int rk_gfsk_quiet(void) { return 0; }
static inline void rk_gfsk_restore(void) {}
#endif

#endif /* RK_GFSK_QUIET_H */
