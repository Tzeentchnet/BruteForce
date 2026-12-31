/* Matching draws between frames; see draw_census.h. */
#include "draw_census.h"

#include <intrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/host_time.h"

/* Frames whose pixels may still be counted. The renderer has eight submissions
 * under way at most, each less than a frame. */
#define MAX_FRAMES 16u

enum Match { MATCH_ONE, MATCH_ORDER, MATCH_COUNT, MATCH_SHAPE, MATCH_NONE, MATCH_UNSOUGHT, MATCHES };

static const char *const s_kinds[DRAW_CENSUS_KINDS] = {
    "solid", "blended", "flat", "hidden", "cpu", "screen"
};
static const char *const s_matches[MATCHES] = { "one", "order", "count", "shape", "none", "-" };

typedef struct Draw {
    uint64_t key, shape, constants;
    double pixels;
    uint32_t width, height, vertices;
    uint8_t kind, match, still, counted;
} Draw;

typedef struct Frame {
    Draw *draws;
    unsigned count, capacity, waiting, solid, flips;
    uint64_t first;                 /* the first draw's number */
    uint64_t flip, time_us, hash_ns;
} Frame;

typedef struct Order { uint64_t key; unsigned index; } Order;

static FILE *s_file;
static Frame s_frames[MAX_FRAMES];
static uint64_t s_oldest, s_current;        /* frame numbers; s_current is being drawn */
static int s_have_previous;
static uint64_t s_next = 1, s_flips;
static unsigned s_flips_since;
static uint64_t s_summary_draws[MATCHES], s_summary_frames;
static double s_summary_pixels[MATCHES];

static Frame *frame(uint64_t number) { return &s_frames[number % MAX_FRAMES]; }

int draw_census_parse(void)
{
    const char *path = getenv("RECOMP_GPU_DRAW_CENSUS");
    unsigned i;

    if (!path || !*path || s_file)
        return 1;
    s_file = fopen(path, "w");
    if (!s_file) {
        fprintf(stderr, "[GPU-CENSUS] cannot create the RECOMP_GPU_DRAW_CENSUS file %s\n", path);
        return 0;
    }
    fputs("flip,t_us,flips,hash_us,target,kind,match,still,draws,vertices,pixels,unknown\n",
          s_file);
    for (i = 0; i < MAX_FRAMES; ++i)
        s_frames[i].count = 0;
    s_oldest = s_current = 0;
    s_have_previous = 0;
    s_flips = s_flips_since = 0;
    s_summary_frames = 0;
    memset(s_summary_draws, 0, sizeof s_summary_draws);
    memset(s_summary_pixels, 0, sizeof s_summary_pixels);
    s_frames[0].first = s_next;
    s_frames[0].waiting = s_frames[0].solid = 0;
    s_frames[0].hash_ns = 0;
    fprintf(stderr, "[GPU-CENSUS] matching draws between frames; this slows the game\n");
    return 1;
}

int draw_census_requested(void) { return s_file != NULL; }

enum DrawCensusKind draw_census_kind(uint32_t color_mask, int depth_test, int blend)
{
    return !color_mask ? DRAW_CENSUS_HIDDEN
         : !depth_test ? DRAW_CENSUS_FLAT
         : blend ? DRAW_CENSUS_BLENDED : DRAW_CENSUS_SOLID;
}

static uint64_t mix(uint64_t a, uint64_t b)
{
    uint64_t high, low = _umul128(a, b, &high);
    return low ^ high;
}

static uint64_t hash(uint64_t seed, const void *data, size_t size)
{
    const unsigned char *bytes = data;
    uint64_t word[2], state = mix(seed ^ 0x9E3779B97F4A7C15ull, size ^ 0xD6E8FEB86659FD93ull);
    for (; size >= 16; size -= 16, bytes += 16) {
        memcpy(word, bytes, 16);
        state = mix(word[0] ^ 0xA0761D6478BD642Full, word[1] ^ state);
    }
    if (size) {
        word[0] = word[1] = 0;
        memcpy(word, bytes, size);
        state = mix(word[0] ^ 0xE7037ED1A0B428DBull, word[1] ^ state);
    }
    return state;
}

uint64_t draw_census_add(const DrawCensusDraw *draw)
{
    Frame *now = frame(s_current);
    uint64_t start;
    Draw *added;

    if (!s_file)
        return 0;
    if (now->count == now->capacity) {
        unsigned capacity = now->capacity ? now->capacity * 2 : 1024;
        Draw *draws = realloc(now->draws, capacity * sizeof *draws);
        if (!draws)
            return 0;
        now->draws = draws;
        now->capacity = capacity;
    }
    added = &now->draws[now->count++];
    memset(added, 0, sizeof *added);
    added->kind = (uint8_t)draw->kind;
    added->width = draw->width;
    added->height = draw->height;
    added->vertices = draw->vertices;
    added->match = MATCH_UNSOUGHT;
    if (draw->program) {
        /* The same mesh in another pass or target is another draw. */
        const uint32_t numbers[5] = {
            draw->input_mask, draw->vertices, draw->kind, draw->width, draw->height
        };
        start = xbox_HostNowNs();
        added->shape = hash(hash(hash(0, numbers, sizeof numbers), draw->program,
                                 draw->program_bytes), draw->indices, draw->index_bytes);
        added->key = hash(added->shape, draw->inputs, draw->input_bytes);
        added->constants = hash(0, draw->constants, draw->constant_bytes);
        added->match = MATCH_NONE;
        now->hash_ns += xbox_HostNowNs() - start;
    }
    now->solid += draw->kind == DRAW_CENSUS_SOLID;
    ++now->waiting;
    ++s_next;
    return now->first + now->count - 1;
}

static int compare_order(const void *a, const void *b)
{
    const Order *x = a, *y = b;
    return x->key != y->key ? (x->key < y->key ? -1 : 1)
         : x->index < y->index ? -1 : x->index > y->index;
}

/* The draws that can be matched, by key and then in the order drawn. */
static Order *sorted(const Frame *of, int by_shape, unsigned *count)
{
    Order *order = malloc((of->count ? of->count : 1) * sizeof *order);
    unsigned i;
    *count = 0;
    if (!order)
        return NULL;
    for (i = 0; i < of->count; ++i)
        if (of->draws[i].match != MATCH_UNSOUGHT) {
            order[*count].key = by_shape ? of->draws[i].shape : of->draws[i].key;
            order[(*count)++].index = i;
        }
    qsort(order, *count, sizeof *order, compare_order);
    return order;
}

static unsigned run_length(const Order *order, unsigned at, unsigned count)
{
    unsigned end = at;
    while (end < count && order[end].key == order[at].key)
        ++end;
    return end - at;
}

static void match_frames(Frame *now, const Frame *before)
{
    int by_shape;
    for (by_shape = 0; by_shape < 2; ++by_shape) {
        unsigned counts[2], a = 0, b = 0, i;
        Order *new_order = sorted(now, by_shape, &counts[0]);
        Order *old_order = sorted(before, by_shape, &counts[1]);
        while (new_order && old_order && a < counts[0] && b < counts[1]) {
            unsigned news, olds;
            if (new_order[a].key != old_order[b].key) {
                if (new_order[a].key < old_order[b].key) ++a;
                else ++b;
                continue;
            }
            news = run_length(new_order, a, counts[0]);
            olds = run_length(old_order, b, counts[1]);
            for (i = 0; i < news; ++i) {
                Draw *draw = &now->draws[new_order[a + i].index];
                if (by_shape) {
                    if (draw->match == MATCH_NONE)
                        draw->match = MATCH_SHAPE;
                } else if (news != olds) {
                    draw->match = MATCH_COUNT;
                } else {
                    draw->match = news == 1 ? MATCH_ONE : MATCH_ORDER;
                    draw->still = draw->constants ==
                                  before->draws[old_order[b + i].index].constants;
                }
            }
            a += news;
            b += olds;
        }
        free(new_order);
        free(old_order);
    }
}

static int same_group(const Draw *a, const Draw *b)
{
    return a->width == b->width && a->height == b->height && a->kind == b->kind &&
           a->match == b->match && a->still == b->still;
}

static void write_frame(Frame *of)
{
    unsigned i, j;
    for (i = 0; i < of->count; ++i) {
        const Draw *first = &of->draws[i];
        unsigned draws = 0, unknown = 0;
        uint64_t vertices = 0;
        double pixels = 0;
        for (j = 0; j < i && !same_group(first, &of->draws[j]); ++j)
            ;
        if (j < i)
            continue;
        for (j = i; j < of->count; ++j)
            if (same_group(first, &of->draws[j])) {
                ++draws;
                vertices += of->draws[j].vertices;
                if (of->draws[j].counted) pixels += of->draws[j].pixels;
                else ++unknown;
            }
        fprintf(s_file, "%llu,%llu,%u,%llu,%ux%u,%s,%s,%u,%u,%llu,%.0f,%u\n", of->flip,
                of->time_us, of->flips, of->hash_ns / 1000, first->width, first->height,
                s_kinds[first->kind], s_matches[first->match], first->still, draws, vertices,
                pixels, unknown);
        if (first->kind == DRAW_CENSUS_SOLID) {
            s_summary_draws[first->match] += draws;
            s_summary_pixels[first->match] += pixels;
        }
    }
    fflush(s_file);
    ++s_summary_frames;
}

/* Writes the frames whose pixels are all counted, oldest first. Their draws stay
 * until the slot is used again, since the next frame is matched against them. */
static void write_finished(int all)
{
    while (s_oldest < s_current && (all || !frame(s_oldest)->waiting ||
                                    s_current - s_oldest >= MAX_FRAMES - 1)) {
        write_frame(frame(s_oldest));
        ++s_oldest;
    }
}

void draw_census_pixels(uint64_t number, double pixels)
{
    uint64_t at;
    if (!s_file || !number)
        return;
    for (at = s_oldest; at <= s_current; ++at) {
        Frame *of = frame(at);
        if (number >= of->first && number < of->first + of->count) {
            Draw *draw = &of->draws[number - of->first];
            if (draw->counted || !of->waiting)
                return;
            draw->counted = pixels >= 0;
            draw->pixels = pixels >= 0 ? pixels : 0;
            --of->waiting;
            return;
        }
    }
}

void draw_census_flip(void)
{
    Frame *now = frame(s_current), *next;
    if (!s_file)
        return;
    ++s_flips;
    ++s_flips_since;
    if (!now->solid) {
        now->count = now->waiting = 0;
        now->hash_ns = 0;
        now->first = s_next;
        return;
    }
    now->flip = s_flips;
    now->time_us = xbox_HostNowNs() / 1000;
    now->flips = s_flips_since;
    s_flips_since = 0;
    if (s_have_previous)
        match_frames(now, frame(s_current - 1));
    s_have_previous = 1;
    ++s_current;
    write_finished(0);
    next = frame(s_current);
    next->count = next->waiting = next->solid = 0;
    next->hash_ns = 0;
    next->first = s_next;
}

void draw_census_close(void)
{
    double pixels = 0;
    uint64_t draws = 0;
    unsigned i;
    if (!s_file)
        return;
    write_finished(1);
    for (i = 0; i < MATCHES; ++i) {
        draws += s_summary_draws[i];
        pixels += s_summary_pixels[i];
    }
    fprintf(stderr, "[GPU-CENSUS] %llu frames, %llu solid draws:", s_summary_frames, draws);
    for (i = 0; i < MATCH_UNSOUGHT; ++i)
        fprintf(stderr, " %s %.1f%% (%.1f%% of the pixels)%s", s_matches[i],
                draws ? 100.0 * s_summary_draws[i] / draws : 0.0,
                pixels > 0 ? 100.0 * s_summary_pixels[i] / pixels : 0.0,
                i + 1 < MATCH_UNSOUGHT ? "," : "\n");
    fclose(s_file);
    s_file = NULL;
    for (i = 0; i < MAX_FRAMES; ++i) {
        free(s_frames[i].draws);
        memset(&s_frames[i], 0, sizeof s_frames[i]);
    }
}
