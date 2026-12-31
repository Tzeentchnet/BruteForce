/* Blood Wake-derived renderer-neutral render-scale authority. */
#ifndef BRUTEFORCE_RENDER_SCALE_H
#define BRUTEFORCE_RENDER_SCALE_H

#include <stdint.h>

enum GpuScaleBlitMode {
    GPU_SCALE_BLIT_BILINEAR,
    GPU_SCALE_BLIT_BOX,
    GPU_SCALE_BLIT_CATMULL_ROM,
    GPU_SCALE_BLIT_FSR1
};

/* The filter for presented frames rendered below the output size. */
enum GpuUpscaleFilter {
    GPU_UPSCALE_CATMULL_ROM,
    GPU_UPSCALE_FSR1
};

#define GPU_UPSCALE_FSR1_DEFAULT_SHARPNESS 0.2f
#define GPU_UPSCALE_FSR1_MAX_SHARPNESS 2.0f

typedef struct GpuUpscaleConfig {
    enum GpuUpscaleFilter filter;
    float sharpness;            /* RCAS stops: 0 sharpest, each stop halves */
} GpuUpscaleConfig;

/* Texture LOD bias while the picture is enlarged; none otherwise. */
#define GPU_UPSCALE_MIP_BIAS_MIN (-4.0f)

typedef struct GpuUpscaleMipBias {
    int automatic;              /* log2(rendered lines / output lines) */
    float bias;                 /* otherwise this value; 0 is off */
} GpuUpscaleMipBias;

/* AMD specifies FSR 1 for enlargements of up to this much per axis. */
#define GPU_UPSCALE_FSR1_MAX_RATIO 2.0f

/* RECOMP_GPU_SCALE_STEPS: ratios that a measurement cycles through. */
#define GPU_SCALE_MAX_STEPS 8u
#define GPU_SCALE_GATE_CHARS 512u

typedef struct GpuScaleConfig {
    float scale;
    float ratio;                /* native only: output lines per rendered line */
    uint32_t width, height;
    int requested, native, fixed_output, valid;
    float steps[GPU_SCALE_MAX_STEPS];
    unsigned step_count;        /* 0: no steps */
    unsigned step_flips;        /* how long each step lasts */
    char step_gate[GPU_SCALE_GATE_CHARS];
} GpuScaleConfig;

typedef struct GpuScaleUpdate {
    float scale, ratio;
    int native;
    uint32_t width, height;
    unsigned epoch;
    uint64_t revision;
    int changed, scale_changed;
} GpuScaleUpdate;

int gpu_scale_parse_upscale(const char *filter, const char *sharpness,
                            GpuUpscaleConfig *config);
int gpu_scale_parse_mip_bias(const char *text, GpuUpscaleMipBias *config);
int gpu_scale_prepare_config(GpuScaleConfig *config);
int gpu_scale_commit_config(const GpuScaleConfig *config);
int gpu_scale_configured(void);
int gpu_scale_requested(void);
int gpu_scale_native(void);
float gpu_scale_ratio(void);
float gpu_scale_value(void);
unsigned gpu_scale_epoch(void);
int gpu_scale_fixed_output(uint32_t *width, uint32_t *height);
int gpu_scale_output_size(uint32_t *width, uint32_t *height);
/* Call once per flip before the output update. While the step gate exists, the
 * next update takes the current step's ratio; otherwise, the configured one. */
void gpu_scale_step(void);
/* Another render size while the game runs, for the options menu, from any
 * thread: the values of RECOMP_GPU_SCALE and RECOMP_GPU_SCALE_RATIO. The
 * renderer takes it at the next flip. Returns 0 where it needs a restart: from
 * or to the console's own 480p, which renders and presents another way, or
 * with a fixed output or measuring steps. */
int gpu_scale_request(const char *scale, const char *ratio);
/* The same for RECOMP_GPU_UPSCALE and RECOMP_GPU_FSR_SHARPNESS. The renderer
 * thread takes the new values once. */
int gpu_scale_request_upscale(const char *filter, const char *sharpness);
int gpu_scale_take_upscale(GpuUpscaleConfig *config);
/* The same for RECOMP_GPU_UPSCALE_MIP_BIAS. */
int gpu_scale_request_mip_bias(const char *text);
int gpu_scale_take_mip_bias(GpuUpscaleMipBias *config);
/* Whether the next output update can change the render size. */
int gpu_scale_update_due(void);
int gpu_scale_prepare_output(uint32_t width, uint32_t height, GpuScaleUpdate *update);
int gpu_scale_commit_output(const GpuScaleUpdate *update);
/* The bias to add to mipped samplers for a picture of this many lines. */
float gpu_scale_mip_bias(const GpuUpscaleMipBias *config, uint32_t output_height);
/* Whether FSR 1 enlarges by more than AMD specifies, one rendered pixel of
 * rounding allowed. Logs once each time that starts. */
int gpu_scale_check_fsr1_range(uint32_t source_width, uint32_t source_height,
                               uint32_t width, uint32_t height);
int gpu_scale_surface_size_for(float scale, uint32_t width, uint32_t height,
                               uint32_t aa_sx, uint32_t aa_sy,
                               uint32_t *physical_width, uint32_t *physical_height);
int gpu_scale_surface_size(uint32_t width, uint32_t height,
                           uint32_t aa_sx, uint32_t aa_sy,
                           uint32_t *physical_width, uint32_t *physical_height);

#endif
