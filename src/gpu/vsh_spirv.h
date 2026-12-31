#ifndef BRUTEFORCE_VSH_SPIRV_H
#define BRUTEFORCE_VSH_SPIRV_H

#include <stddef.h>
#include <stdint.h>

/* Where the shader finds the draw's uniforms (descriptor binding 8): the
 * index of each float4 in the buffer, and the size of the buffer in float4s. */
typedef struct GpuVshSpirvLayout {
    uint32_t surface;           /* width, height and their reciprocals */
    uint32_t depth;             /* z = (depth - x) * y */
    uint32_t info;              /* antialiasing x, y; near clip on, near z */
    uint32_t fog;               /* the two fog parameters */
    uint32_t verify;            /* vertex count, for the verify form */
    uint32_t size;
} GpuVshSpirvLayout;

typedef struct GpuVshSpirvProgram {
    const uint32_t (*words)[4];
    uint32_t count;             /* to the FINAL instruction, at most 136 */
    uint32_t input_mask;        /* bit i: v<i> is supplied, in ascending order */
    uint32_t fog_mode;          /* NV2A value; 0 without fog */
    int verify;                 /* a compute shader that stores Nv2aXVsOut */
    int keep_signed_zero;       /* the device can keep the sign of a zero and
                                   infinities as IEEE has them: a w of -0 is
                                   behind the eye, one of +0 is not */
} GpuVshSpirvProgram;

#define GPU_VSH_SPIRV_ENTRY "main"

/*
 * The SPIR-V 1.3 module for one NV2A vertex program. It reads the storage
 * buffer at binding 13, which holds the program (unread), the 192 constants
 * and then the inputs of each vertex, all as float4s, and passes the vertex on
 * at the locations of vsh_gs in vulkan_base.hlsl. The verify form writes to
 * binding 14 instead. The caller frees the words; NULL when the program is out
 * of range or memory runs out.
 */
uint32_t *gpu_vsh_spirv(const GpuVshSpirvProgram *program,
                        const GpuVshSpirvLayout *layout, size_t *word_count);

#endif
