/*
 * record.c — the goggles' recorder during a session (Goggles 3, fw 01.00.1600; Goggles N3, fw 01.00.0900).
 *
 * DJI's media service encodes what the display shows and writes the usual DJI_nnnn.MOV; only the ways to it ask for an
 * aircraft: the shortcut bar's Record and the handler of the buttons. During a session both lead here. The recording ends
 * with the session. From OpenOFDM (record.c), which has the way to the recorder from the Analog mod.
 *
 * DJI's setting to record from motors on to motors off counts here too: fpvos_view says whether the aircraft is armed.
 * The frame times in its files are put right afterwards (rec_times.c).
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <time.h>

#include "fpvos_beep.h"
#include "fpvos_rec.h"
#include "fpvos_sym.h"
#include "osd.h"
#include "rec_times.h"

enum { BY_QUICK_BAR = 1, BY_MOTOR_UP = 5, BY_MOTOR_OFF = 6, BY_SESSION_END = 100, BY_LINK_LOST }; /* DJI's: TRIGGER_BY_*, 4 is the RC */
enum { SET_MOTOR_UP = 5 };              /* enum_us_type_kv_t: wm169_record_on_motor_up and the like, one for each kind of aircraft */
#define START_MS 5000                   /* one that was started and does not run by then has failed */
#define TRIES 20                        /* rounds, 5 s: one that is still being closed comes first */
enum { IDLE = 1, STARTING, RECORDING, STOPPING };       /* media_rec_record_status_e */

static const tg_host *H;
static struct { void *(*get)(void); int (*start)(void *), (*stop)(void *), (*state)(void *); } R;
static int (*g_setting)(int item, int *value); /* bit 0: there is one */
static int (*g_source)(int *type);             /* what the recorder takes: 0 the O4 video, 1 what the panel shows */
static volatile int g_ours;     /* started during the session */
static int g_armed = FPVOS_ARMED_LOST;  /* atomic, and */
static int64_t g_armed_ms;              /* when that came */
static int g_ending;                    /* atomic: we asked for its end */
static int64_t g_due_ms;                /* atomic: it has to run by then, 0: it does, or none was started */

static int state(void) { return R.get ? R.state(R.get()) : IDLE; }
int record_runs(void) { const int s = state(); return s == STARTING || s == RECORDING; }

static int64_t mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int go(int want, int by)
{
    const int s = state();
    if (s == STOPPING) return -1;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    __atomic_store_n(&g_ending, !want, __ATOMIC_RELEASE);  /* before the stop: tone_step() may see its end at once */
    const int r = want ? R.start(R.get()) : R.stop(R.get());
    if (r) __atomic_store_n(&g_ending, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_due_ms, r == 0 && want ? mono_ms() + START_MS : 0, __ATOMIC_RELEASE);
    if (r == 0) g_ours = want;
    if (r == 0 && want) rec_times_began((int64_t)t.tv_sec * 1000000000 + t.tv_nsec);
    else if (r == 0) rec_times_stopped();
    TG_LOG(H, r ? TG_WARN : TG_INFO, "recording: %s (by %d, was %d): %d", want ? "start" : "stop", by, s, r);
    return r;
}

static int record_press(int trigger, int long_press)
{
    if (!R.get || !stock_osd_in_session()) return 0;
    if (!long_press && trigger != BY_MOTOR_UP && trigger != BY_MOTOR_OFF && go(!record_runs(), trigger) != 0) beep_play(FPVOS_TONE_REC_FAIL);
    return 1;
}

/* GlassCoolie::handleRecordCaptureKeyEvent(bool, unsigned char) */
__attribute__((visibility("default")))
void _ZN11GlassCoolie27handleRecordCaptureKeyEventEbh(void *self, _Bool long_press, unsigned char trigger)
{
    static void (*real)(void *, _Bool, unsigned char);
    if (!real) real = (void (*)(void *, _Bool, unsigned char))tg_sym_next("_ZN11GlassCoolie27handleRecordCaptureKeyEventEbh", NULL);
    if (!record_press(trigger, long_press) && real) real(self, long_press, trigger);
}

/* Record in the shortcut bar: grey and dead without an aircraft */
__attribute__((visibility("default"))) int DuQuickBarRecordCaptureItem_configFrameNumber(void *self)
{
    static int (*real)(void *);
    if (!real) *(void **)&real = tg_sym_next("DuQuickBarRecordCaptureItem_configFrameNumber", NULL);
    return (R.get && stock_osd_in_session()) || !real ? 0 : real(self);    /* 0: white */
}

__attribute__((visibility("default"))) void DuQuickBarRecordCaptureItem_OnSetActive(void *self, unsigned char active)
{
    static void (*real)(void *, unsigned char);
    if (!real) *(void **)&real = tg_sym_next("DuQuickBarRecordCaptureItem_OnSetActive", NULL);
    if (real) real(self, R.get && stock_osd_in_session() ? (unsigned char)record_runs() : active);
}

__attribute__((visibility("default"))) void DuQuickBarRecordCaptureItem_onTap(void *self, void *sender)
{
    static void (*real)(void *, void *);
    if (!real) *(void **)&real = tg_sym_next("DuQuickBarRecordCaptureItem_onTap", NULL);
    if (record_press(BY_QUICK_BAR, 0)) DuQuickBarRecordCaptureItem_OnSetActive(self, 0);
    else if (real) real(self, sender);
}

void record_armed(int armed)
{
    __atomic_store_n(&g_armed_ms, mono_ms(), __ATOMIC_RELAXED);
    __atomic_store_n(&g_armed, armed, __ATOMIC_RELEASE);
}

static int by_itself(void)
{
    int v = 0;
    return g_setting && (g_setting(SET_MOTOR_UP, &v) & 1) && v == 1;
}

static void armed_step(int on)
{
    static int was = FPVOS_ARMED_LOST, want = -1, by, tries;
    int is = __atomic_load_n(&g_armed, __ATOMIC_ACQUIRE);
    if (!on || mono_ms() - __atomic_load_n(&g_armed_ms, __ATOMIC_RELAXED) > FPVOS_ARMED_QUIET_MS) is = FPVOS_ARMED_LOST;
    if (is != was) {
        const int set = is == FPVOS_ARMED_LOST || by_itself();
        const int what = on ? fpvos_rec_change(was, is, set) : -1;     /* the end of the session: below */
        TG_LOG(H, TG_INFO, "recording: armed %d, was %d, by itself %s", is, was, is == FPVOS_ARMED_LOST ? "-" : set ? "on" : "off");
        was = is;
        want = what;
        by = is == FPVOS_ARMED_YES ? BY_MOTOR_UP : is == FPVOS_ARMED_NO ? BY_MOTOR_OFF : BY_LINK_LOST;
        tries = 0;
    }
    if (want < 0) return;
    if (want == record_runs() || (!want && state() == STOPPING) || go(want, by) == 0) want = -1;
    else if (++tries >= TRIES) {
        want = -1;
        beep_play(FPVOS_TONE_REC_FAIL);
    }
}

/* By what the recorder does, not by what it was asked: the pilot hears that it runs, that it ended, and if that was not our doing */
static void tone_step(int on)
{
    static int was, told;
    const int s = state(), is = s == RECORDING;
    const int64_t due = __atomic_load_n(&g_due_ms, __ATOMIC_ACQUIRE);
    if (is && !was && on) {
        told = 1;
        beep_play(FPVOS_TONE_REC_START);
    } else if (!is && told) {
        told = 0;
        beep_play(__atomic_load_n(&g_ending, __ATOMIC_ACQUIRE) ? FPVOS_TONE_REC_STOP : FPVOS_TONE_REC_FAIL);
    } else if (!is && due && mono_ms() > due) {
        beep_play(FPVOS_TONE_REC_FAIL);
    }
    if (due && (is || mono_ms() > due)) __atomic_store_n(&g_due_ms, 0, __ATOMIC_RELEASE);
    was = is;
}

/* DJI's "Camera View Recording" decides it. Off, there is no O4 video to record during a session, and no file (seen with the
 * Analog mod) */
static void source_step(void)
{
    static int told;
    int type = -1;
    if (!g_ours) { told = 0; return; }
    if (told || !g_source) return;
    told = 1;
    if (g_source(&type) == 0 && type != 1) TG_LOG(H, TG_WARN, "recording: takes source %d, not the panel: is Camera View Recording on?", type);
}

void record_step(int on)
{
    source_step();
    if (R.get) {
        armed_step(on);
        tone_step(on);
    }
    if (on || !R.get || !g_ours) return;
    if (!record_runs() || go(0, BY_SESSION_END) == 0) g_ours = 0;     /* else again next round */
}

void record_start(const tg_host *host)
{
    H = host;
    void *get = tg_sym("_ZN13RecordManager11getInstanceEv");
    *(void **)&R.start = tg_sym("_ZN13RecordManager11startRecordEv");
    *(void **)&R.stop = tg_sym("_ZN13RecordManager10stopRecordEv");
    *(void **)&R.state = tg_sym("_ZN13RecordManager11getRecStateEv");
    *(void **)&g_setting = tg_sym("user_settings_wrapper_get_item");
    if (!g_setting) TG_LOG(H, TG_WARN, "no recording by itself: this UI does not tell its setting");
    *(void **)&g_source = tg_sym("media_service_get_stream_type");
    if (get && R.start && R.stop && R.state) *(void **)&R.get = get;
    else TG_LOG(H, TG_WARN, "no recording during a session: missing symbols");
    if (!TG_S2DSP_BOARD_N3) rec_times_start(H, state); /* its limits are for a panel at 100 Hz; the N3's has 60 */
}
