/* HLSL pixel shaders from NV2A register-combiner state; see rc_hlsl.c.
 * Adapted from Blood Wake's bw_rc_hlsl.h (MIT; THIRD_PARTY_NOTICES.md). */
#ifndef GPU_RC_HLSL_H
#define GPU_RC_HLSL_H

#include <stddef.h>
#include <stdint.h>

/* Everything that changes the shader's code. Constants (c0/c1, the final
 * combiner's constants, fog colour, texture sizes, alpha test) live in the
 * constant buffer instead, so a material colour change does not compile. */
typedef struct {
    uint32_t color_icw[8], alpha_icw[8], color_ocw[8], alpha_ocw[8];
    uint32_t final0, final1, control, stage_program, clip_plane_mode;
    uint32_t shadow_func;
    uint8_t tex_valid[4], tex_normalized[4], tex_cube[4];
    uint8_t tex_depth[4];       /* a GPU_DEPTH_* value */
} GpuRcKey;

/* How a shadow map is bound: as its depth, which the sampler filters before
 * the comparison, or as the colour copy of its words (format 0x12), of which
 * four are compared and the results filtered, as the console and the CPU
 * renderer do. */
enum { GPU_DEPTH_NONE, GPU_DEPTH_FILTERED, GPU_DEPTH_WORDS };

#define GPU_WINDOW_CLIP_HLSL \
    "cbuffer WindowClip : register(b1) { uint4 clip_rect[8]; uint4 clip_info; };\n" \
    "bool window_allows(float2 pos) {\n" \
    "  if (clip_info.x == 0) return true;\n" \
    "  uint2 p = (uint2)pos; p.x >>= clip_info.z; p.y >>= clip_info.w;\n" \
    "  bool inside = false;\n" \
    "  [loop] for (uint j = 0; j < clip_info.x; ++j) {\n" \
    "    uint4 r = clip_rect[j];\n" \
    "    inside = inside || (p.x >= r.x && p.x <= r.y && p.y >= r.z && p.y <= r.w);\n" \
    "  }\n" \
    "  return clip_info.y != 0 ? !inside : inside;\n" \
    "}\n"

#define GPU_SHADOW_HLSL \
    "float shadow_compare(float depth, float ref, uint f) {\n" \
    "  bool ok = f == 7 || (f == 1 && depth < ref) || (f == 2 && depth == ref)\n" \
    "    || (f == 3 && depth <= ref) || (f == 4 && depth > ref)\n" \
    "    || (f == 5 && depth != ref) || (f == 6 && depth >= ref);\n" \
    "  return ok ? 1.0 : 0.0;\n" \
    "}\n"

/* A shadow map from the colour copy of its words, as rc_shadow of the CPU
 * renderer: `at` is in the map's texels as drawn, `info` is the map's size as
 * drawn, the border's depth (below 0: no border) and gpu_shadow_state. */
#define GPU_SHADOW_WORDS_HLSL \
    "int shadow_wrap(int c, int n, uint mode) {\n" \
    "  if (c >= 0 && c < n) return c;\n" \
    "  if (mode == 1) return ((c % n) + n) % n;\n" \
    "  if (mode == 2) { int m = ((c % (2 * n)) + 2 * n) % (2 * n);\n" \
    "    return m < n ? m : 2 * n - 1 - m; }\n" \
    "  return clamp(c, 0, n - 1);\n" \
    "}\n" \
    "float shadow_texel(Texture2D map, int2 p, float ref, float4 info, uint state) {\n" \
    "  int2 n = (int2)info.xy;\n" \
    "  uint u = (state >> 4) & 7, v = (state >> 7) & 7;\n" \
    "  float depth = info.z;\n" \
    "  if (depth < 0.0 || !((u == 4 && (p.x < 0 || p.x >= n.x)) ||\n" \
    "                       (v == 4 && (p.y < 0 || p.y >= n.y)))) {\n" \
    "    float4 w = round(map.Load(int3(shadow_wrap(p.x, n.x, u),\n" \
    "                                   shadow_wrap(p.y, n.y, v), 0)) * 255.0);\n" \
    "    depth = w.a * 65536.0 + w.r * 256.0 + w.g;\n" \
    "  }\n" \
    "  return shadow_compare(depth, ref, state & 7);\n" \
    "}\n" \
    "float shadow_words(Texture2D map, float2 at, float ref, float4 info) {\n" \
    "  uint state = (uint)info.w;\n" \
    "  ref = clamp(ref, 0.0, 16777215.0);\n" \
    "  if (state & 8) return shadow_texel(map, (int2)floor(at), ref, info, state);\n" \
    "  at -= 0.5;\n" \
    "  int2 p = (int2)floor(at); float2 f = at - floor(at);\n" \
    "  return lerp(lerp(shadow_texel(map, p, ref, info, state),\n" \
    "                   shadow_texel(map, p + int2(1, 0), ref, info, state), f.x),\n" \
    "              lerp(shadow_texel(map, p + int2(0, 1), ref, info, state),\n" \
    "                   shadow_texel(map, p + int2(1, 1), ref, info, state), f.x), f.y);\n" \
    "}\n"

/* A stage's comparison (3 bits), nearest filter (1) and addressing (3 and 3). */
static inline uint32_t gpu_shadow_state(uint32_t func, uint32_t filter,
                                        uint32_t addr_u, uint32_t addr_v)
{
    return (func & 7) | (((filter >> 24) & 0xF) == 1 ? 8u : 0u) |
           (addr_u & 7) << 4 | (addr_v & 7) << 7;
}

/* The constant buffer both shaders read (register b0):
 *   surf     surface width, height, 1/width, 1/height (real pixels)
 *   depth    z offset, z scale to 0..1, clamp (1/0), -
 *   alpha    alpha function (1 LESS .. 7 ALWAYS), reference 0..255, enabled
 *   fogc     fog colour
 *   C0, C1   per-stage combiner constants; FC0, FC1 the final combiner's
 *   texinfo  per stage: 1/width, 1/height for texel-space coordinates
 *   shadow   per stage: see GPU_SHADOW_WORDS_HLSL. Only shaders that need it
 *            declare it, so that the others in a player's shader cache stay valid */
#define GPU_RC_CBUFFER_WITH(more) \
    "cbuffer C : register(b0) {\n" \
    "  float4 surf; float4 depth; float4 alpha; float4 fogc;\n" \
    "  float4 C0[8]; float4 C1[8]; float4 FC0; float4 FC1;\n" \
    "  float4 texinfo[4];\n" \
    more \
    "};\n"
#define GPU_RC_CBUFFER GPU_RC_CBUFFER_WITH("")

typedef struct {
    float surf[4], depth[4], alpha[4], fogc[4];
    float c0[8][4], c1[8][4], fc0[4], fc1[4];
    float texinfo[4][4];
    float shadow[4][4];
} GpuRcConsts;

/* Write the pixel shader (entry point ps_main) for `k` into out. Returns the
 * length, or 0 if it did not fit. */
size_t gpu_rc_hlsl(const GpuRcKey *k, char *out, size_t cap);

#endif
