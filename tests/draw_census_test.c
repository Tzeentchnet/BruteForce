/* Feeds the draw census made-up frames; tests/test_draw_census.py reads the file
 * that RECOMP_GPU_DRAW_CENSUS names. */
#include "gpu/draw_census.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; } } while (0)

static uint32_t s_program[2][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
static uint32_t s_indices[6] = { 0, 1, 2, 2, 1, 3 };

/* mesh and place stand for what is drawn and where; shape for the program. */
static uint64_t add(enum DrawCensusKind kind, int shape, float mesh, float place)
{
    float inputs[4][4] = { { mesh, 1, 2, 3 } }, constants[4] = { place };
    DrawCensusDraw draw = { kind, 640, 480, 6 };
    s_program[0][0] = (uint32_t)shape;
    if (kind < DRAW_CENSUS_CPU) {
        draw.program = s_program;
        draw.program_bytes = sizeof s_program;
        draw.inputs = inputs;
        draw.input_bytes = sizeof inputs;
        draw.constants = constants;
        draw.constant_bytes = sizeof constants;
        draw.indices = s_indices;
        draw.index_bytes = sizeof s_indices;
        draw.input_mask = 1;
    }
    return draw_census_add(&draw);
}

static void drawn(enum DrawCensusKind kind, int shape, float mesh, float place, double pixels)
{
    draw_census_pixels(add(kind, shape, mesh, place), pixels);
}

int main(void)
{
    uint64_t late, never;
    int i;

    CHECK(draw_census_kind(0, 1, 0) == DRAW_CENSUS_HIDDEN);
    CHECK(draw_census_kind(0x01010101, 0, 1) == DRAW_CENSUS_FLAT);
    CHECK(draw_census_kind(0x01010101, 1, 1) == DRAW_CENSUS_BLENDED);
    CHECK(draw_census_kind(0x01010101, 1, 0) == DRAW_CENSUS_SOLID);
    CHECK(draw_census_add(&(DrawCensusDraw){ 0 }) == 0);     /* off */
    CHECK(draw_census_parse() && draw_census_requested());

    /* Frame 1: a wall, two equal crates, a guard, a sprite and the HUD. */
    drawn(DRAW_CENSUS_SOLID, 1, 10, 0, 1000);
    drawn(DRAW_CENSUS_SOLID, 1, 20, 1, 100);
    drawn(DRAW_CENSUS_SOLID, 1, 20, 2, 200);
    drawn(DRAW_CENSUS_SOLID, 2, 30, 0, 50);
    drawn(DRAW_CENSUS_BLENDED, 3, 40, 0, 7);
    drawn(DRAW_CENSUS_SCREEN, 0, 0, 0, 9);
    draw_census_flip();
    /* The same picture again is not a frame. */
    drawn(DRAW_CENSUS_SCREEN, 0, 0, 0, 9);
    draw_census_flip();
    draw_census_flip();
    /* Frame 2: the wall stays, one crate moves, the guard is animated on the CPU
     * and something new appears. The wall is counted after the next flip. */
    late = add(DRAW_CENSUS_SOLID, 1, 10, 0);
    drawn(DRAW_CENSUS_SOLID, 1, 20, 1, 100);
    drawn(DRAW_CENSUS_SOLID, 1, 20, 3, 200);
    drawn(DRAW_CENSUS_SOLID, 2, 31, 0, 50);
    drawn(DRAW_CENSUS_SOLID, 4, 50, 0, 5);
    drawn(DRAW_CENSUS_BLENDED, 3, 40, 1, 7);
    drawn(DRAW_CENSUS_CPU, 0, 0, 0, 11);
    draw_census_flip();
    /* Frame 3: a crate is gone, so which one is left is not known. */
    drawn(DRAW_CENSUS_SOLID, 1, 10, 5, 900);
    drawn(DRAW_CENSUS_SOLID, 1, 20, 3, 200);
    never = add(DRAW_CENSUS_HIDDEN, 1, 60, 0);
    draw_census_pixels(late, 1000);
    draw_census_pixels(late, 5);                             /* only once */
    draw_census_pixels(never, -1);
    draw_census_pixels(never + 100, 1);
    draw_census_flip();
    /* More frames than are kept, with a draw that is never counted. */
    for (i = 0; i < 40; ++i) {
        if (i == 0)
            add(DRAW_CENSUS_SOLID, 9, 90, 0);
        drawn(DRAW_CENSUS_SOLID, 1, 10, (float)i, 1);
        draw_census_flip();
    }
    draw_census_close();
    CHECK(!draw_census_requested());
    puts("draw census: ok");
    return 0;
}
