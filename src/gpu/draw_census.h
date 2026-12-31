/*
 * RECOMP_GPU_DRAW_CENSUS=<file>: can a draw be found again in the frame before
 * it? Off by default; the Vulkan renderer uses it.
 *
 * Motion vectors for temporal upscaling (NEXTSTEPS B-U, U6) need the constants a
 * draw had one frame earlier, so they need to know which draw that was. The
 * census hashes what each draw is made of and leaves out where it is: the vertex
 * program, the indices, the vertices before the program moves them, the kind and
 * the target's size. It then looks for the same hash in the previous frame, and
 * counts the pixels.
 *
 * A frame here is a flip with at least one solid draw. Other flips show a
 * picture again, and are only counted. Each row of the file is one group of
 * draws in one frame:
 *
 *   kind    solid     opaque, depth-tested, by a vertex program
 *           blended   the same, blended
 *           flat      by a vertex program without a depth test, like the HUD
 *           hidden    writes no colour, like a visibility test
 *           cpu       transformed on the CPU
 *           screen    already in screen pixels
 *   match   one       once in both frames
 *           order     as often in both frames, so the first is taken for the first
 *           count     in both frames, but not as often
 *           shape     only with other vertices, as if animated on the CPU
 *           none      not in the frame before
 *           -         not looked for: only vertex programs can be run again
 *   still   1 where the constants did not change either, so nothing moved
 *
 * pixels are those that passed the depth test, in the console's own resolution.
 * A pixel drawn over later counts twice. unknown is the number of draws without
 * a count. hash_us is the time the whole frame's hashes took.
 */
#ifndef BRUTEFORCE_DRAW_CENSUS_H
#define BRUTEFORCE_DRAW_CENSUS_H

#include <stddef.h>
#include <stdint.h>

enum DrawCensusKind {
    DRAW_CENSUS_SOLID,
    DRAW_CENSUS_BLENDED,
    DRAW_CENSUS_FLAT,
    DRAW_CENSUS_HIDDEN,
    DRAW_CENSUS_CPU,
    DRAW_CENSUS_SCREEN,
    DRAW_CENSUS_KINDS
};

typedef struct DrawCensusDraw {
    enum DrawCensusKind kind;
    uint32_t width, height;         /* the target, in the console's pixels */
    uint32_t vertices;
    /* Only for vertex programs. */
    const void *program, *constants, *inputs, *indices;
    size_t program_bytes, constant_bytes, input_bytes, index_bytes;
    uint32_t input_mask;
} DrawCensusDraw;

/* Creates the file if one is requested. Prints the reason and returns 0 when
 * it cannot. */
int draw_census_parse(void);
int draw_census_requested(void);
/* Which kind a vertex program's draw is. */
enum DrawCensusKind draw_census_kind(uint32_t color_mask, int depth_test, int blend);
/* Adds a draw to the frame being drawn and returns its number, from 1. */
uint64_t draw_census_add(const DrawCensusDraw *draw);
/* Its pixels, once the GPU has counted them; in any order, also after the flip.
 * Negative: they will not be known. */
void draw_census_pixels(uint64_t number, double pixels);
void draw_census_flip(void);
void draw_census_close(void);

#endif
