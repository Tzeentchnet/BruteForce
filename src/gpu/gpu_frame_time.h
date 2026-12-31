/*
 * RECOMP_GPU_FRAME_TIME=<file>: how long the GPU works on the frames. Off by
 * default; both GPU renderers use it.
 *
 * Windows keeps, per process and GPU engine, the time spent running that
 * process's work. Reading it at a flip needs no GPU query and no wait, and
 * unlike a pair of timestamps around the frame it leaves out the gaps in which
 * the GPU sat idle waiting for the CPU. It covers everything the process
 * submits, including the presenter's scaling, but not the desktop compositor.
 *
 * Reading it still takes about a millisecond, on the renderer's thread. So the
 * file has a row for the first flip after every 100 ms, and for the last flip at
 * a render scale. RECOMP_GPU_FRAME_TIME_MS sets another interval, up to 1000; 0
 * writes a row for every flip. "flip" counts the flips so far, so a row covers
 * those since the row before. Flips after the last row are not in the file.
 *
 * A row holds the time since the previous row that the process spent on the
 * graphics (3D) engines and on all others, the time other programs spent on the
 * graphics engines, how long the renderer waited for the GPU, the GPU clock when
 * the row was written, and the render scale at which the frames were drawn. An
 * adapter without whole-GPU counters, such as WARP, leaves the other programs'
 * time empty and the clock 0. When other programs are busy, this one waits longer
 * than its own work takes. t_us is the clock of RECOMP_FRAME_STATS. The counters
 * trail the work by up to about a frame, so compare averages over many rows, and
 * only at similar GPU clocks: an idle GPU lowers its clock, and the same work then
 * takes longer.
 */
#ifndef BRUTEFORCE_GPU_FRAME_TIME_H
#define BRUTEFORCE_GPU_FRAME_TIME_H

#include <stdint.h>

/* Creates the file if one is requested. Prints the reason and returns 0 when
 * it cannot. */
int gpu_frame_time_parse(void);
int gpu_frame_time_requested(void);
/* Starts measuring on the renderer's adapter, given its LUID. */
void gpu_frame_time_open(uint32_t luid_low, int32_t luid_high);
/* Brackets a wait for the GPU: finish() adds the time since begin(). */
uint64_t gpu_frame_time_wait_begin(void);
void gpu_frame_time_wait_finish(uint64_t begin);
/* Ends a frame: writes a row when one is due, and a summary every 10 s. */
void gpu_frame_time_flip(void);
void gpu_frame_time_close(void);

#endif
