/*
 * The frame rate limit (src/gpu/frame_limit.c) without a renderer.
 *
 *   rule           the pacing rule with a made-up clock and screen
 *   real [seconds] the limit itself: flips against the screen's refresh rate
 */
#include "gpu/frame_limit.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>
#include <dwmapi.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); \
        return 0; \
    } \
} while (0)

/* A game that starts its next frame when the rule lets it, and a screen that at
 * every refresh shows the newest finished frame. */
typedef struct Screen {
    GpuFramePace pace;
    double period, first;       /* refreshes at first + n * period */
    double noise;               /* error of the refresh times the rule is told */
    double timer_late;          /* how late a wait ends */
    int unknown;                /* the rule is not told of refreshes */
    double now;                 /* when the current frame began */
    double flip;                /* when the last one was finished */
    long long refresh;          /* the last refresh before `flip` */
    int frames, repeated, unseen;
    double longest_wait;
} Screen;

static double random_unit(void)
{
    static unsigned state = 1;

    state = state * 1103515245u + 12345u;
    return ((state >> 16) & 0x7FFF) / 32767.0;
}

static void count_from_here(Screen *s)
{
    s->frames = s->repeated = s->unseen = 0;
    s->longest_wait = 0.0;
}

static void draw(Screen *s, double work)
{
    double flip = s->now + work, until, told = 0.0;
    long long refresh = (long long)floor((flip - s->first) / s->period);

    /* Refreshes since the last flip: the first showed the last frame, and the
     * others showed it again. */
    if (refresh == s->refresh)
        ++s->unseen;
    else
        s->repeated += (int)(refresh - s->refresh - 1);
    s->refresh = refresh;
    s->flip = flip;
    ++s->frames;
    if (!s->unknown)            /* a refresh of some time ago, or the next one */
        told = s->first + (double)(refresh + 1 - s->frames % 3) * s->period +
               (random_unit() - 0.5) * 2.0 * s->noise;
    until = gpu_frame_pace(&s->pace, flip, s->period, told);
    if (until - flip > s->longest_wait)
        s->longest_wait = until - flip;
    s->now = until > flip ? until + s->timer_late * random_unit() : flip;
}

static Screen screen(double rate)
{
    Screen s;

    memset(&s, 0, sizeof s);
    s.period = 1000.0 / rate;
    s.first = 5.3e8;            /* milliseconds: the computer is on for six days */
    s.now = s.first + 0.37 * s.period;
    return s;
}

static int check_rule(void)
{
    static const double rates[] = { 40.0, 59.94, 60.0, 120.0, 143.999, 165.0 };
    double start;
    Screen s;
    int r, i, mode;

    for (r = 0; r < (int)(sizeof rates / sizeof rates[0]); ++r) {
        for (mode = 0; mode < 4; ++mode) {
            /* Whatever each frame takes, if it is less than a refresh: one new
             * frame for every refresh. From any phase, with a late timer and with
             * refresh times that are not exact. */
            s = screen(rates[r]);
            s.now += mode * 0.25 * s.period;
            s.timer_late = mode & 1 ? 0.5 : 0.0;
            s.noise = mode & 2 ? 0.1 * s.period : 0.0;
            for (i = 0; i < 100; ++i)
                draw(&s, s.period * (0.15 + 0.6 * random_unit()));
            count_from_here(&s);
            start = s.now;
            for (i = 0; i < 2000; ++i)
                draw(&s, s.period * (0.15 + 0.6 * random_unit()));
            CHECK(s.repeated == 0 && s.unseen == 0);
            CHECK(fabs((s.now - start) / 2000.0 - s.period) < 0.001 * s.period);
            CHECK(s.longest_wait <= s.period);

            /* Without refresh times, as often as the screen and evenly. */
            s.unknown = 1;
            for (i = 0; i < 2000; ++i) {
                double before = s.now;
                draw(&s, s.period * 0.5);
                CHECK(fabs(s.now - before - s.period) <= s.timer_late + 1e-6);
            }

            /* A frame that takes longer than a refresh is never held. */
            s.unknown = 0;
            for (i = 0; i < 2000; ++i) {
                double work = s.period * (1.0 + 0.0005 * i);
                start = s.now;
                draw(&s, work);
                CHECK(s.now == start + work);
            }
        }

        /* Frames that are now a little too long and now short: the short ones
         * make up for the others. */
        s = screen(rates[r]);
        for (i = 0; i < 100; ++i)
            draw(&s, 0.5 * s.period);
        start = s.now;
        for (i = 0; i < 1000; ++i)
            draw(&s, s.period * (i & 1 ? 0.7 : 1.2));
        CHECK(fabs((s.now - start) / 1000.0 - s.period) < 0.002 * s.period);

        /* One very long frame: only one frame after it goes unseen. */
        for (i = 0; i < 100; ++i)
            draw(&s, 0.5 * s.period);
        count_from_here(&s);
        draw(&s, 7.3 * s.period);
        CHECK(s.repeated == 7 && s.unseen == 0);
        for (i = 0; i < 200; ++i)
            draw(&s, 0.5 * s.period);
        CHECK(s.repeated == 7 && s.unseen <= 1);
    }

    /* Waits that end early do not add up. */
    memset(&s.pace, 0, sizeof s.pace);
    for (i = 0; i < 100; ++i)
        CHECK(gpu_frame_pace(&s.pace, s.now + i * 0.01, 7.0, 0.0) <= s.now + i * 0.01 + 14.0);

    /* The screen changes its rate, and the clock of its refreshes. */
    s = screen(143.999);
    for (i = 0; i < 300; ++i)
        draw(&s, 3.0);
    s.period = 1000.0 / 60.0;
    s.first = s.flip - 0.8 * s.period;
    for (i = 0; i < 100; ++i)
        draw(&s, 3.0);
    s.refresh = (long long)floor((s.flip - s.first) / s.period);
    count_from_here(&s);
    for (i = 0; i < 500; ++i)
        draw(&s, 3.0);
    CHECK(s.repeated == 0 && s.unseen == 0);
    s.period = 1000.0 / 143.999;
    for (i = 0; i < 100; ++i)
        draw(&s, 3.0);
    s.refresh = (long long)floor((s.flip - s.first) / s.period);
    count_from_here(&s);
    for (i = 0; i < 500; ++i)
        draw(&s, 3.0);
    CHECK(s.repeated == 0 && s.unseen == 0);
    return 1;
}

static double seconds(void)
{
    LARGE_INTEGER now, frequency;

    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return (double)now.QuadPart / frequency.QuadPart;
}

/* Stands in for the framework: whether the game's main thread sleeps. */
static int s_sleeps = -1;
void xbox_Nv2aPfbFlushWaitSelect(int wait) { s_sleeps = wait; }

/* Draws nothing for `work` seconds a frame. Returns the average frame. */
static double flips(double length, double work, double *longest)
{
    double start = seconds(), last = start, now = start;
    int count = 0;

    *longest = 0.0;
    while (now - start < length) {
        while (seconds() - now < work)
            ;
        gpu_frame_limit_flip();
        now = seconds();
        if (now - last > *longest)
            *longest = now - last;
        last = now;
        ++count;
    }
    return (now - start) / count;
}

static int check_real(double length)
{
    static const double loads[] = { 0.0, 0.3, 0.7, 1.3, 2.4 };
    double rate = gpu_frame_limit_screen_rate(), frame, longest;
    DWM_TIMING_INFO timing = { sizeof timing };
    int i;

    if (rate <= 0.0) {
        puts("The screen's refresh rate is not known.");
        return 77;
    }
    /* The exact rate, such as 143.999 or 59.94 Hz, where Windows composes for the
     * same screen. */
    if (SUCCEEDED(DwmGetCompositionTimingInfo(NULL, &timing)) && timing.rateRefresh.uiDenominator) {
        double composed = (double)timing.rateRefresh.uiNumerator / timing.rateRefresh.uiDenominator;
        CHECK(fabs(composed - rate) > 2.0 || fabs(composed - rate) < 0.02);
    }
    CHECK(!gpu_frame_limit_request("60") && !gpu_frame_limit_request("1") && s_sleeps == -1);
    /* Off until it is asked for. */
    flips(0.05, 0.0, &longest);
    frame = flips(0.1, 0.0, &longest);
    CHECK(frame < 0.1 / rate);
    /* The main thread sleeps with the limit only. */
    CHECK(gpu_frame_limit_request("") && s_sleeps == 0);
    CHECK(gpu_frame_limit_request("refresh") && s_sleeps == 1);
    printf("screen %.3f Hz\n", rate);
    for (i = 0; i < (int)(sizeof loads / sizeof loads[0]); ++i) {
        flips(0.1, loads[i] / rate, &longest);
        frame = flips(length, loads[i] / rate, &longest);
        printf("work %.1f refreshes: a frame took %.4f refreshes, at most %.4f\n", loads[i],
               frame * rate, longest * rate);
    }
    CHECK(gpu_frame_limit_request("0") && s_sleeps == 0);
    frame = flips(0.1, 0.0, &longest);
    CHECK(frame < 0.1 / rate);
    return 1;
}

int main(int argc, char **argv)
{
    int result = 0;

    if (argc == 2 && strcmp(argv[1], "rule") == 0)
        result = check_rule();
    else if (argc >= 2 && strcmp(argv[1], "real") == 0)
        result = check_real(argc > 2 ? atof(argv[2]) : 0.5);
    else
        fprintf(stderr, "usage: frame_limit_test rule | real [seconds]\n");
    return result == 1 ? 0 : result ? result : 1;
}
