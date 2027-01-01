#include "frame_limit.h"
#include "xbox_memory_layout.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>
#include <dwmapi.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

double gpu_frame_pace(GpuFramePace *pace, double now, double period, double refresh)
{
    if (!pace->started || pace->target - now > period) {
        pace->started = 1;
        pace->target = now;
        return now;
    }
    pace->target += period;
    if (now >= pace->target) {
        /* Late. Keep what is left of a period, so that the next frame can catch
         * up to the screen, but not more: that would let several frames through. */
        pace->target += floor((now - pace->target) / period) * period;
        return now;
    }
    if (refresh > 0.0) {
        /* Slowly, because the time of a refresh is not exact. */
        double off = remainder(pace->target - refresh, period) / 8.0;
        double most = period / 50.0;

        pace->target -= off > most ? most : off < -most ? -most : off;
    }
    return pace->target > now ? pace->target : now;
}

static volatile LONG s_limited;     /* written by any thread */

/* The renderer's thread only. */
static struct {
    GpuFramePace pace;
    HANDLE timer;
    HWND window;
    double frequency;               /* ticks a second */
    double rate;                    /* the screen's, in Hz */
    double next_look;               /* when to ask for the rate again */
    int running;
} s_limit;

static void set_limited(LONG limited)
{
    InterlockedExchange(&s_limited, limited);
    xbox_Nv2aPfbFlushWaitSelect(limited);
}

static int parse(const char *text, LONG *limited)
{
    if (!text || !*text || strcmp(text, "0") == 0)
        *limited = 0;
    else if (strcmp(text, "refresh") == 0)
        *limited = 1;
    else
        return 0;
    return 1;
}

int gpu_frame_limit_request(const char *text)
{
    LONG limited;

    if (!parse(text, &limited))
        return 0;
    set_limited(limited);
    return 1;
}

int gpu_frame_limit_parse(void)
{
    if (gpu_frame_limit_request(getenv("RECOMP_GPU_FRAME_LIMIT")))
        return 1;
    fprintf(stderr, "[GPU] RECOMP_GPU_FRAME_LIMIT must be 0 or refresh\n");
    return 0;
}

static double ticks(void)
{
    LARGE_INTEGER now;

    QueryPerformanceCounter(&now);
    return (double)now.QuadPart;
}

/* The framework's window, which its own thread creates after the renderer. */
static HWND game_window(void)
{
    HWND window = NULL;
    DWORD process;

    if (s_limit.window && IsWindow(s_limit.window))
        return s_limit.window;
    while ((window = FindWindowExA(NULL, window, "XboxRecompFramebuffer", NULL)) != NULL)
        if (GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId())
            break;
    s_limit.window = window;
    return window;
}

double gpu_frame_limit_screen_rate(void)
{
    /* As a fraction: a rate rounded to 143 Hz would show one frame twice every
     * second on a screen of 143.999 Hz. */
    DISPLAYCONFIG_PATH_INFO paths[32];
    DISPLAYCONFIG_MODE_INFO modes[96];
    UINT32 path_count = ARRAYSIZE(paths), mode_count = ARRAYSIZE(modes), i;
    HWND window = game_window();
    MONITORINFOEXW screen = { .cbSize = sizeof screen };
    HMONITOR monitor = window ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST)
                              : MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    double rate = 0.0;

    if (!GetMonitorInfoW(monitor, (MONITORINFO *)&screen) ||
        QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths, &mode_count, modes,
                           NULL) != ERROR_SUCCESS)
        return 0.0;
    for (i = 0; i < path_count; ++i) {
        const DISPLAYCONFIG_RATIONAL *refresh = &paths[i].targetInfo.refreshRate;
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {
            { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof source,
              paths[i].sourceInfo.adapterId, paths[i].sourceInfo.id }
        };

        if (refresh->Denominator == 0 || DisplayConfigGetDeviceInfo(&source.header) != 0 ||
            wcscmp(source.viewGdiDeviceName, screen.szDevice) != 0)
            continue;
        /* A picture repeated on several screens: the fastest one's. */
        if ((double)refresh->Numerator / refresh->Denominator > rate)
            rate = (double)refresh->Numerator / refresh->Denominator;
    }
    return rate >= 20.0 && rate <= 1000.0 ? rate : 0.0;
}

/* When the window took a frame for a recent refresh of the screen, in ticks, or 0.
 * It takes the newest one up to a millisecond after the refresh before. A frame
 * finished around that time would be shown twice or not at all.
 * Windows composes at the rate of one screen; the others' refreshes are not known. */
static double last_refresh(double period)
{
    DWM_TIMING_INFO timing = { sizeof timing };
    double after = 0.0015 * s_limit.frequency;

    if (FAILED(DwmGetCompositionTimingInfo(NULL, &timing)) || timing.qpcVBlank == 0 ||
        fabs((double)timing.qpcRefreshPeriod - period) > period / 200.0)
        return 0.0;
    return (double)timing.qpcVBlank + (after < period / 5.0 ? after : period / 5.0);
}

static void wait_until(double target)
{
    LARGE_INTEGER due;
    double left = target - ticks();

    due.QuadPart = -(LONGLONG)(left * 1e7 / s_limit.frequency);     /* units of 100 ns */
    if (due.QuadPart < 0 && SetWaitableTimer(s_limit.timer, &due, 0, NULL, NULL, FALSE))
        WaitForSingleObject(s_limit.timer, 100);
}

static int start(void)
{
    LARGE_INTEGER frequency;

    memset(&s_limit.pace, 0, sizeof s_limit.pace);
    s_limit.rate = s_limit.next_look = 0.0;
    s_limit.running = 1;
    if (s_limit.timer)
        return 1;
    QueryPerformanceFrequency(&frequency);
    s_limit.frequency = (double)frequency.QuadPart;
    /* An ordinary timer is up to 15 ms late. */
    s_limit.timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                           TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (!s_limit.timer)
        fprintf(stderr, "[GPU] no frame rate limit: Windows has no precise timer (error %lu)\n",
                GetLastError());
    return s_limit.timer != NULL;
}

void gpu_frame_limit_flip(void)
{
    double now, period, until;

    if (!s_limited) {
        s_limit.running = 0;
        return;
    }
    if (!s_limit.running && !start()) {
        set_limited(0);
        return;
    }
    now = ticks();
    if (now >= s_limit.next_look) {
        /* The window can move to another screen, and the screen change its rate. */
        double rate = gpu_frame_limit_screen_rate();

        if (rate != s_limit.rate) {
            if (rate > 0.0)
                fprintf(stderr, "[GPU] frame rate limited to the screen's %.3f Hz\n", rate);
            else
                fprintf(stderr, "[GPU] no frame rate limit: the screen's rate is not known\n");
        }
        s_limit.rate = rate;
        s_limit.next_look = now + s_limit.frequency;
        now = ticks();
    }
    if (s_limit.rate <= 0.0)
        return;
    period = s_limit.frequency / s_limit.rate;
    until = gpu_frame_pace(&s_limit.pace, now, period, last_refresh(period));
    if (until > now)
        wait_until(until);
}
