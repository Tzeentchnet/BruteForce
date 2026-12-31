/*
 * Renderer-neutral render-scale authority adapted from Blood Wake's bw_vfx.c
 * (MIT; THIRD_PARTY_NOTICES.md). D3D11 resolves are in render_scale_d3d11.c.
 */
#include <windows.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "render_scale.h"

static int s_configured;
static int s_requested;
static int s_native;
static int s_fixed_output;
static float s_ratio = 1.0f;            /* in use */
static float s_base_ratio = 1.0f;       /* configured */
static float s_next_ratio = 1.0f;       /* for the next output update */
static int s_next_native;
static float s_next_scale = 1.0f;       /* without s_next_native */
static float s_scale = 1.0f;
static unsigned s_epoch;
static uint64_t s_revision;
static uint32_t s_output_width, s_output_height;

/* RECOMP_GPU_SCALE_STEPS changes the render size within one launch, so that
 * several sizes can be measured on the same scene. */
static float s_steps[GPU_SCALE_MAX_STEPS];
static unsigned s_step_count, s_step_flips;
static char s_step_gate[GPU_SCALE_GATE_CHARS];
static uint64_t s_stepped_flips;        /* since the gate appeared */
static int s_stepping;

/* What the options menu asked for, until the renderer takes it. */
static SRWLOCK s_wanted_lock = SRWLOCK_INIT;
static struct {
    int size, native, upscale, mip_bias;
    float scale, ratio;
    GpuUpscaleConfig config;
    GpuUpscaleMipBias bias;
} s_wanted;
/* Flips a changed size may be refused, as while the shared frame is in use. */
#define MAX_REFUSED_FLIPS 120u
static unsigned s_refused_flips;

#define DEFAULT_STEP_FLIPS 30u
#define MAX_STEP_FLIPS 100000u
/* Below 1, more lines are rendered than the picture shows. */
#define MIN_STEP_RATIO 0.5f
#define MAX_STEP_RATIO 4.0f

/* Until the window's picture is known, native mode assumes this many lines. */
#define INITIAL_OUTPUT_LINES 960u

/* AMD's Ultra Quality (FSR 1 only), Quality, Balanced and Performance ratios,
 * and 1 for the full output. */
static const struct { const char *text; float value; } s_ratios[] = {
    {"1", 1.0f}, {"1.3", 1.3f}, {"1.5", 1.5f}, {"1.7", 1.7f}, {"2", 2.0f}
};

static int valid_ratio(float ratio)
{
    unsigned i;
    for (i = 0; i < sizeof s_ratios / sizeof s_ratios[0]; ++i)
        if (ratio == s_ratios[i].value)
            return 1;
    return 0;
}

static int parse_ratio(const char *text, float *ratio)
{
    unsigned i;
    for (i = 0; i < sizeof s_ratios / sizeof s_ratios[0]; ++i)
        if (strcmp(text, s_ratios[i].text) == 0) {
            *ratio = s_ratios[i].value;
            return 1;
        }
    return 0;
}

/* The native render scale for a picture of this many lines. A ratio lowers
 * it, but not below the console's own 480 lines; a picture shorter than that
 * is rendered at its own size, as without a ratio. */
static float native_scale(uint32_t height, float ratio)
{
    float full = (float)height / 480.0f;
    float lowest = full < 1.0f ? full : 1.0f;
    float scale = full / ratio;
    return scale < lowest ? lowest : scale;
}

static int valid_step(float ratio)
{
    return ratio >= MIN_STEP_RATIO && ratio <= MAX_STEP_RATIO;
}

static int parse_steps(const char *text, GpuScaleConfig *config)
{
    unsigned count = 0;

    do {
        char *end;
        float ratio;
        if (count == GPU_SCALE_MAX_STEPS || *text < '0' || *text > '9')
            return 0;
        errno = 0;
        ratio = strtof(text, &end);
        if (errno == ERANGE || !valid_step(ratio) || (*end && *end != ','))
            return 0;
        config->steps[count++] = ratio;
        text = end;
    } while (*text++);
    config->step_count = count;
    return count > 1;
}

static int prepare_steps(GpuScaleConfig *config)
{
    const char *steps = getenv("RECOMP_GPU_SCALE_STEPS");
    const char *flips = getenv("RECOMP_GPU_SCALE_STEP_FLIPS");
    const char *gate = getenv("RECOMP_GPU_SCALE_STEP_GATE");
    const char *p;
    unsigned count = 0;

    if (!steps || !*steps) {
        if ((flips && *flips) || (gate && *gate)) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE_STEP_FLIPS and"
                            " RECOMP_GPU_SCALE_STEP_GATE are only valid with"
                            " RECOMP_GPU_SCALE_STEPS\n");
            return 0;
        }
        return 1;
    }
    if (!config->native || config->fixed_output) {
        fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE_STEPS is only valid with"
                        " RECOMP_GPU_SCALE=native and without RECOMP_GPU_OUTPUT\n");
        return 0;
    }
    if (!parse_steps(steps, config)) {
        fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE_STEPS must be 2 to %u ratios from"
                        " %g to %g, separated by commas\n",
                GPU_SCALE_MAX_STEPS, MIN_STEP_RATIO, MAX_STEP_RATIO);
        return 0;
    }
    config->step_flips = DEFAULT_STEP_FLIPS;
    if (flips && *flips) {
        for (p = flips; *p >= '0' && *p <= '9' && count <= MAX_STEP_FLIPS; ++p)
            count = count * 10u + (unsigned)(*p - '0');
        if (*p || !count || count > MAX_STEP_FLIPS) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE_STEP_FLIPS must be a number"
                            " of flips from 1 to %u\n", MAX_STEP_FLIPS);
            return 0;
        }
        config->step_flips = count;
    }
    if (!gate || !*gate || strlen(gate) >= sizeof config->step_gate) {
        fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE_STEPS needs a file name of at most"
                        " %u characters in RECOMP_GPU_SCALE_STEP_GATE; the steps run"
                        " while that file exists\n", GPU_SCALE_GATE_CHARS - 1);
        return 0;
    }
    strcpy(config->step_gate, gate);
    return 1;
}

static int valid_steps(const GpuScaleConfig *config)
{
    unsigned i;

    if (!config->step_count)
        return 1;
    if (!config->native || config->fixed_output || config->step_count < 2 ||
        config->step_count > GPU_SCALE_MAX_STEPS || !config->step_flips ||
        config->step_flips > MAX_STEP_FLIPS || !config->step_gate[0] ||
        !memchr(config->step_gate, 0, sizeof config->step_gate))
        return 0;
    for (i = 0; i < config->step_count; ++i)
        if (!valid_step(config->steps[i]))
            return 0;
    return 1;
}

static int picture_size(uint32_t width, uint32_t height, uint32_t *pw, uint32_t *ph)
{
    if (!width || !height || width > 16384 || height > 16384)
        return 0;
    if ((uint64_t)width * 3 <= (uint64_t)height * 4) {
        *pw = width;
        *ph = (uint32_t)((uint64_t)width * 3 / 4);
    } else {
        *pw = (uint32_t)((uint64_t)height * 4 / 3);
        *ph = height;
    }
    return *pw && *ph;
}

static int parse_scale(const char *text, float *value)
{
    char *end;
    float parsed;

    errno = 0;
    parsed = strtof(text, &end);
    if (end == text || *end || errno == ERANGE || !isfinite(parsed) ||
        parsed < 0.5f || parsed > 10.0f)
        return 0;
    *value = parsed;
    return 1;
}

static int parse_output(const char *text, uint32_t *width, uint32_t *height)
{
    uint32_t dimensions[2] = {0, 0};
    int i;

    for (i = 0; i < 2; ++i) {
        if (*text < '0' || *text > '9')
            return 0;
        do {
            unsigned digit = (unsigned)(*text++ - '0');
            if (dimensions[i] > (16384u - digit) / 10u)
                return 0;
            dimensions[i] = dimensions[i] * 10u + digit;
        } while (*text >= '0' && *text <= '9');
        if (!dimensions[i] || (i == 0 ? *text++ != 'x' : *text != '\0'))
            return 0;
    }
    return picture_size(dimensions[0], dimensions[1], width, height);
}

int gpu_scale_parse_upscale(const char *filter, const char *sharpness,
                            GpuUpscaleConfig *config)
{
    char *end;
    float parsed;

    if (!config)
        return 0;
    config->filter = GPU_UPSCALE_CATMULL_ROM;
    config->sharpness = GPU_UPSCALE_FSR1_DEFAULT_SHARPNESS;
    if (filter && *filter) {
        if (_stricmp(filter, "fsr1") == 0) {
            config->filter = GPU_UPSCALE_FSR1;
        } else if (_stricmp(filter, "catmull") != 0) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_UPSCALE must be catmull or fsr1\n");
            return 0;
        }
    }
    if (sharpness && *sharpness) {
        errno = 0;
        parsed = strtof(sharpness, &end);
        if (end == sharpness || *end || errno == ERANGE || !isfinite(parsed) ||
            parsed < 0.0f || parsed > GPU_UPSCALE_FSR1_MAX_SHARPNESS) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_FSR_SHARPNESS must be a number of"
                            " stops from 0 (sharpest) to 2\n");
            return 0;
        }
        config->sharpness = parsed;
    }
    return 1;
}

int gpu_scale_parse_mip_bias(const char *text, GpuUpscaleMipBias *config)
{
    char *end;
    float parsed;

    if (!config)
        return 0;
    config->automatic = 0;
    config->bias = 0.0f;
    if (!text || !*text)
        return 1;
    if (_stricmp(text, "auto") == 0) {
        config->automatic = 1;
        return 1;
    }
    errno = 0;
    parsed = strtof(text, &end);
    if (end == text || *end || errno == ERANGE || !isfinite(parsed) ||
        parsed < GPU_UPSCALE_MIP_BIAS_MIN || parsed > 0.0f) {
        fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_UPSCALE_MIP_BIAS must be auto or a"
                        " number from -4 to 0\n");
        return 0;
    }
    config->bias = parsed;
    return 1;
}

int gpu_scale_prepare_config(GpuScaleConfig *config)
{
    const char *scale = getenv("RECOMP_GPU_SCALE");
    const char *output = getenv("RECOMP_GPU_OUTPUT");
    const char *ratio = getenv("RECOMP_GPU_SCALE_RATIO");
    int native = scale && _stricmp(scale, "native") == 0;

    if (!config)
        return 0;
    memset(config, 0, sizeof *config);
    if (s_configured) {
        config->requested = s_requested;
        config->native = s_native;
        config->fixed_output = s_fixed_output;
        config->ratio = s_ratio;
        config->scale = s_scale;
        config->width = s_output_width;
        config->height = s_output_height;
        memcpy(config->steps, s_steps, sizeof config->steps);
        config->step_count = s_step_count;
        config->step_flips = s_step_flips;
        memcpy(config->step_gate, s_step_gate, sizeof config->step_gate);
        config->valid = 1;
        return 1;
    }
    config->scale = 1.0f;
    config->ratio = 1.0f;
    if (ratio && *ratio) {
        if (!native) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE_RATIO is only valid with"
                            " RECOMP_GPU_SCALE=native\n");
            return 0;
        }
        if (!parse_ratio(ratio, &config->ratio)) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE_RATIO must be 1, 1.3, 1.5, 1.7"
                            " or 2\n");
            return 0;
        }
    }
    if (!scale || !*scale) {
        if (output && *output) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_OUTPUT is only valid with"
                            " RECOMP_GPU_SCALE=native\n");
            return 0;
        }
    } else if (native) {
        config->native = 1;
        config->requested = 1;
        config->scale = native_scale(INITIAL_OUTPUT_LINES, config->ratio);
        if (output && *output) {
            if (!parse_output(output, &config->width, &config->height)) {
                fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_OUTPUT must be WxH with dimensions"
                                " from 1 to 16384\n");
                return 0;
            }
            config->scale = native_scale(config->height, config->ratio);
            if (config->scale < 0.5f || config->scale > 10.0f) {
                fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_OUTPUT produces a native scale"
                                " outside the supported 0.5 to 10 range\n");
                return 0;
            }
            config->fixed_output = 1;
        }
    } else {
        if (output && *output) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_OUTPUT is only valid with"
                            " RECOMP_GPU_SCALE=native\n");
            return 0;
        }
        if (!parse_scale(scale, &config->scale)) {
            fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_SCALE must be native or a number"
                            " from 0.5 to 10\n");
            return 0;
        }
        config->requested = fabsf(config->scale - 1.0f) > 0.001f;
        if (!config->requested)
            config->scale = 1.0f;
    }
    if (!prepare_steps(config))
        return 0;
    config->valid = 1;
    return 1;
}

int gpu_scale_commit_config(const GpuScaleConfig *config)
{
    if (!config || s_configured || config->valid != 1 ||
        (config->requested != 0 && config->requested != 1) ||
        (config->native != 0 && config->native != 1) ||
        (config->fixed_output != 0 && config->fixed_output != 1) ||
        !isfinite(config->scale) || config->scale < 0.5f || config->scale > 10.0f ||
        !valid_ratio(config->ratio) || (!config->native && config->ratio != 1.0f) ||
        (config->native && !config->requested) ||
        (!config->native && (config->fixed_output || config->width || config->height ||
                             config->requested != (fabsf(config->scale - 1.0f) > 0.001f))) ||
        (config->native && !config->fixed_output &&
         (config->width || config->height ||
          config->scale != native_scale(INITIAL_OUTPUT_LINES, config->ratio))) ||
        (config->fixed_output &&
         (!config->width || !config->height || config->width > 16384 ||
          config->height > 16384 ||
          config->scale != native_scale(config->height, config->ratio))) ||
        !valid_steps(config)) {
        fprintf(stderr, "[GPU-SCALE] invalid configuration; no scale change committed\n");
        return 0;
    }
    s_native = config->native;
    s_requested = config->requested;
    s_fixed_output = config->fixed_output;
    s_ratio = s_base_ratio = s_next_ratio = config->ratio;
    s_scale = s_next_scale = config->scale;
    s_next_native = config->native;
    s_output_width = config->width;
    s_output_height = config->height;
    memcpy(s_steps, config->steps, sizeof s_steps);
    s_step_count = config->step_count;
    s_step_flips = config->step_flips;
    memcpy(s_step_gate, config->step_gate, sizeof s_step_gate);
    s_configured = 1;
    ++s_revision;
    if (s_native)
        fprintf(stderr, "[GPU-SCALE] native resolution enabled: initial picture %ux%u%s,"
                        " render scale %.3f (%0.fx%0.f for the 640x480 screen)\n",
                s_output_width, s_output_height, s_fixed_output ? " (fixed)" : "",
                s_scale, 640.0f * s_scale, 480.0f * s_scale);
    if (s_native && s_ratio > 1.0f)
        fprintf(stderr, "[GPU-SCALE] rendering at 1/%g of the output picture per axis,"
                        " but not below 640x480\n", s_ratio);
    if (s_step_count)
        fprintf(stderr, "[GPU-SCALE] measuring aid: the render size changes every %u"
                        " flips, through %u ratios, while %s exists\n",
                s_step_flips, s_step_count, s_step_gate);
    if (!s_native && s_requested)
        fprintf(stderr, "[GPU-SCALE] fixed render scale %.3f"
                        " (%0.fx%0.f for the 640x480 screen)\n",
                s_scale, 640.0f * s_scale, 480.0f * s_scale);
    return 1;
}

int gpu_scale_configured(void)
{
    return s_configured;
}

int gpu_scale_requested(void)
{
    return s_requested;
}

int gpu_scale_native(void)
{
    return s_native;
}

float gpu_scale_ratio(void)
{
    return s_ratio;
}

float gpu_scale_value(void)
{
    return s_requested ? s_scale : 1.0f;
}

unsigned gpu_scale_epoch(void)
{
    return s_epoch;
}

int gpu_scale_fixed_output(uint32_t *width, uint32_t *height)
{
    if (!s_fixed_output)
        return 0;
    if (width) *width = s_output_width;
    if (height) *height = s_output_height;
    return 1;
}

int gpu_scale_output_size(uint32_t *width, uint32_t *height)
{
    if (!s_output_width || !s_output_height)
        return 0;
    if (width) *width = s_output_width;
    if (height) *height = s_output_height;
    return 1;
}

int gpu_scale_request(const char *scale, const char *ratio)
{
    int native = scale && _stricmp(scale, "native") == 0;
    float parsed_scale = 1.0f, parsed_ratio = 1.0f;

    if (!s_configured || !s_requested || s_fixed_output || s_step_count || !scale)
        return 0;
    if (native ? ratio && *ratio && !parse_ratio(ratio, &parsed_ratio)
               : !parse_scale(scale, &parsed_scale) || fabsf(parsed_scale - 1.0f) <= 0.001f)
        return 0;
    AcquireSRWLockExclusive(&s_wanted_lock);
    s_wanted.size = 1;
    s_wanted.native = native;
    s_wanted.scale = parsed_scale;
    s_wanted.ratio = parsed_ratio;
    ReleaseSRWLockExclusive(&s_wanted_lock);
    return 1;
}

int gpu_scale_request_upscale(const char *filter, const char *sharpness)
{
    GpuUpscaleConfig config;

    if (!gpu_scale_parse_upscale(filter, sharpness, &config))
        return 0;
    AcquireSRWLockExclusive(&s_wanted_lock);
    s_wanted.upscale = 1;
    s_wanted.config = config;
    ReleaseSRWLockExclusive(&s_wanted_lock);
    return 1;
}

int gpu_scale_take_upscale(GpuUpscaleConfig *config)
{
    int taken;

    AcquireSRWLockExclusive(&s_wanted_lock);
    taken = s_wanted.upscale;
    s_wanted.upscale = 0;
    *config = s_wanted.config;
    ReleaseSRWLockExclusive(&s_wanted_lock);
    return taken;
}

int gpu_scale_request_mip_bias(const char *text)
{
    GpuUpscaleMipBias config;

    if (!gpu_scale_parse_mip_bias(text, &config))
        return 0;
    AcquireSRWLockExclusive(&s_wanted_lock);
    s_wanted.mip_bias = 1;
    s_wanted.bias = config;
    ReleaseSRWLockExclusive(&s_wanted_lock);
    return 1;
}

int gpu_scale_take_mip_bias(GpuUpscaleMipBias *config)
{
    int taken;

    AcquireSRWLockExclusive(&s_wanted_lock);
    taken = s_wanted.mip_bias;
    s_wanted.mip_bias = 0;
    if (taken)
        *config = s_wanted.bias;
    ReleaseSRWLockExclusive(&s_wanted_lock);
    return taken;
}

static int size_change_wanted(void)
{
    return s_native != s_next_native ||
           (s_next_native ? s_next_ratio != s_ratio : s_next_scale != s_scale);
}

int gpu_scale_update_due(void)
{
    return s_requested && !s_fixed_output && (s_native || size_change_wanted());
}

static void take_wanted_size(void)
{
    AcquireSRWLockExclusive(&s_wanted_lock);
    if (s_wanted.size) {
        s_wanted.size = 0;
        s_next_native = s_wanted.native;
        s_next_scale = s_wanted.scale;
        s_next_ratio = s_wanted.ratio;
        s_refused_flips = 0;
    } else if (!size_change_wanted()) {
        s_refused_flips = 0;
    } else if (++s_refused_flips > MAX_REFUSED_FLIPS) {
        fprintf(stderr, "[GPU-SCALE] the new render size could not be used;"
                        " staying at scale %.3f\n", s_scale);
        s_next_native = s_native;
        s_next_scale = s_scale;
        s_next_ratio = s_ratio;
        s_refused_flips = 0;
    }
    ReleaseSRWLockExclusive(&s_wanted_lock);
}

void gpu_scale_step(void)
{
    if (!s_step_count) {
        take_wanted_size();
        return;
    }
    if (GetFileAttributesA(s_step_gate) == INVALID_FILE_ATTRIBUTES) {
        if (s_stepping)
            fprintf(stderr, "[GPU-SCALE] steps ended after %llu flips; back to 1/%g\n",
                    (unsigned long long)s_stepped_flips, s_base_ratio);
        s_stepping = 0;
        s_next_ratio = s_base_ratio;
        return;
    }
    if (!s_stepping) {
        fprintf(stderr, "[GPU-SCALE] steps started\n");
        s_stepping = 1;
        s_stepped_flips = 0;
    }
    s_next_ratio = s_steps[s_stepped_flips++ / s_step_flips % s_step_count];
}

/* The output update for a picture of this size, from the committed state and
 * the size wanted next. A fixed scale does not depend on the picture. */
static int plan_output(uint32_t width, uint32_t height, GpuScaleUpdate *update)
{
    float scale;

    update->scale = s_scale;
    update->ratio = s_ratio;
    update->native = s_native;
    update->width = s_output_width;
    update->height = s_output_height;
    update->epoch = s_epoch;
    update->revision = s_revision;
    update->changed = update->scale_changed = 0;
    if (!gpu_scale_update_due())
        return 1;
    if (s_next_native) {
        scale = native_scale(height, s_next_ratio);
        if (!width || !height || width > 16384 || height > 16384 ||
            scale < 0.5f || scale > 10.0f) {
            fprintf(stderr, "[GPU-SCALE] output picture %ux%u produces unsupported"
                            " native scale %.3f; no scale change committed\n",
                    width, height, scale);
            return 0;
        }
    } else {
        scale = s_next_scale;
        width = height = 0;
    }
    if (width == s_output_width && height == s_output_height && !size_change_wanted())
        return 1;
    update->native = s_next_native;
    update->ratio = s_next_native ? s_next_ratio : 1.0f;
    update->width = width;
    update->height = height;
    update->changed = 1;
    if (fabsf(scale - s_scale) > 0.001f) {
        if (s_epoch == UINT_MAX) {
            fprintf(stderr, "[GPU-SCALE] scale epoch exhausted; no scale change committed\n");
            return 0;
        }
        update->scale = scale;
        update->epoch = s_epoch + 1;
        update->scale_changed = 1;
    }
    return 1;
}

int gpu_scale_prepare_output(uint32_t width, uint32_t height, GpuScaleUpdate *update)
{
    return update && s_configured && plan_output(width, height, update);
}

int gpu_scale_commit_output(const GpuScaleUpdate *update)
{
    GpuScaleUpdate plan;
    if (!update || !s_configured || update->revision != s_revision) {
        fprintf(stderr, "[GPU-SCALE] stale output update; no scale change committed\n");
        return 0;
    }
    if (!plan_output(update->width, update->height, &plan) ||
        update->changed != plan.changed || update->scale_changed != plan.scale_changed ||
        update->native != plan.native || update->width != plan.width ||
        update->height != plan.height || update->scale != plan.scale ||
        update->ratio != plan.ratio || update->epoch != plan.epoch) {
        fprintf(stderr, "[GPU-SCALE] invalid output update; no scale change committed\n");
        return 0;
    }
    if (!plan.changed)
        return 1;
    s_output_width = plan.width;
    s_output_height = plan.height;
    s_native = plan.native;
    s_ratio = plan.ratio;
    s_scale = plan.scale;
    /* Within rounding of the scale in use, which stays. */
    if (!plan.native)
        s_next_scale = plan.scale;
    s_next_ratio = plan.ratio;
    s_epoch = plan.epoch;
    ++s_revision;
    if (s_native)
        fprintf(stderr, "[GPU-SCALE] output picture %ux%u: render scale %.3f"
                        " (%0.fx%0.f for the 640x480 screen), epoch %u\n",
                s_output_width, s_output_height, s_scale, 640.0f * s_scale,
                480.0f * s_scale, s_epoch);
    else
        fprintf(stderr, "[GPU-SCALE] fixed render scale %.3f"
                        " (%0.fx%0.f for the 640x480 screen), epoch %u\n",
                s_scale, 640.0f * s_scale, 480.0f * s_scale, s_epoch);
    return 1;
}

float gpu_scale_mip_bias(const GpuUpscaleMipBias *config, uint32_t output_height)
{
    float lines = s_scale * 480.0f;
    float bias;

    /* Rounding of the native scale is not an enlargement. */
    if (!config || !s_requested || (float)output_height < lines + 0.5f)
        return 0.0f;
    if (!config->automatic)
        return config->bias;
    /* The guest's own bias and both APIs' samplers have 8 fractional bits. */
    bias = floorf(log2f(lines / (float)output_height) * 256.0f + 0.5f) / 256.0f;
    return bias < GPU_UPSCALE_MIP_BIAS_MIN ? GPU_UPSCALE_MIP_BIAS_MIN
         : bias < 0.0f ? bias : 0.0f;
}

int gpu_scale_check_fsr1_range(uint32_t source_width, uint32_t source_height,
                               uint32_t width, uint32_t height)
{
    static int reported;
    int outside = source_width && source_height &&
        ((float)width > GPU_UPSCALE_FSR1_MAX_RATIO * (float)(source_width + 1) ||
         (float)height > GPU_UPSCALE_FSR1_MAX_RATIO * (float)(source_height + 1));

    if (outside && !reported)
        fprintf(stderr, "[GPU-SCALE] FSR 1 is enlarging %ux%u to %ux%u, %.2fx per axis;"
                        " AMD specifies it for up to %.0fx. A higher render resolution"
                        " or RECOMP_GPU_SCALE_RATIO stays within that\n",
                source_width, source_height, width, height,
                (float)height / (float)source_height, GPU_UPSCALE_FSR1_MAX_RATIO);
    reported = outside;
    return outside;
}

int gpu_scale_surface_size_for(float scale, uint32_t width, uint32_t height,
                               uint32_t aa_sx, uint32_t aa_sy,
                               uint32_t *physical_width, uint32_t *physical_height)
{
    double sx = scale, sy = sx;
    double pw, ph;

    if (!physical_width || !physical_height || !width || !height ||
        !isfinite(scale) || scale < 0.5f || scale > 10.0f)
        return 0;
    if (fabsf(scale - 1.0f) > 0.001f) {
        if (aa_sx > 1)
            sx /= aa_sx;
        if (aa_sy > 1)
            sy /= aa_sy;
    }
    pw = floor(width * sx + 0.5);
    ph = floor(height * sy + 0.5);
    if (pw < 1.0 || ph < 1.0 || pw > 16384.0 || ph > 16384.0) {
        fprintf(stderr, "[GPU-SCALE] logical surface %ux%u at scale %.3f"
                        " exceeds the 1..16384 texture limit\n",
                width, height, scale);
        return 0;
    }
    *physical_width = (uint32_t)pw;
    *physical_height = (uint32_t)ph;
    return 1;
}

int gpu_scale_surface_size(uint32_t width, uint32_t height,
                           uint32_t aa_sx, uint32_t aa_sy,
                           uint32_t *physical_width, uint32_t *physical_height)
{
    return gpu_scale_surface_size_for(gpu_scale_value(), width, height, aa_sx, aa_sy,
                                      physical_width, physical_height);
}
