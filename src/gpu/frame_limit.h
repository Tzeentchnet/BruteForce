/*
 * RECOMP_GPU_FRAME_LIMIT=refresh: draw no more frames than the screen shows.
 * 0, the default, draws them as fast as the computer can. Both GPU renderers
 * use it.
 *
 * VSync does not do this. It keeps the window from tearing, while the renderer
 * goes on drawing frames that nobody sees.
 *
 * The renderer waits at the end of a flip, when the frame is already on its way
 * to the window. It holds no lock there, and neither graphics queue is waiting
 * for it. The wait only adds time, as a slower frame would: the guest's flip,
 * semaphore and flush handshakes are not touched.
 *
 * With the limit, the game's main thread also sleeps while it waits for the
 * renderer to take its work. Without it, it asks again and again as on the
 * console, about 30 times a frame: a little faster where the renderer is the
 * slower one, but that keeps a whole core busy.
 */
#ifndef BRUTEFORCE_GPU_FRAME_LIMIT_H
#define BRUTEFORCE_GPU_FRAME_LIMIT_H

/* When the next frame may begin. All times are in the same unit. */
typedef struct GpuFramePace {
    double target;      /* when the last one was due */
    int started;
} GpuFramePace;

/* A frame was finished at `now`, on a screen that refreshes every `period`.
 * `refresh` is the time of any of its refreshes, or 0 if that is not known.
 * Returns the time until which to wait, or `now` for no wait.
 *
 * The times due are one period apart and move toward just after a refresh, so
 * that each refresh has one new frame. A frame that took longer than a period
 * is never held, and a frame that was a little late does not delay the next. */
double gpu_frame_pace(GpuFramePace *pace, double now, double period, double refresh);

/* Reads the variable when the renderer starts. Prints the reason and returns 0
 * if it is invalid. */
int gpu_frame_limit_parse(void);
/* Changes the limit in play, from any thread, from the next flip on. Returns 0
 * for an invalid value. The first call must come before the game runs, or the
 * main thread never sleeps (xbox_Nv2aPfbFlushWaitSelect). */
int gpu_frame_limit_request(const char *text);
/* Ends a flip, on the renderer's thread: waits if there is a limit. */
void gpu_frame_limit_flip(void);
/* The refresh rate in Hz of the screen that shows the game's window, or of the
 * main screen without a window. 0 if Windows does not tell. */
double gpu_frame_limit_screen_rate(void);

#endif
