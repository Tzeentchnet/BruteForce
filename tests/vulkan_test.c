#include <windows.h>
#include <math.h>
#include <process.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kernel.h"
#include "nv2a_backend.h"
#include "nv2a_vsh_interp.h"
#include "xbox_memory_layout.h"
#include "gpu/frame_limit.h"
#include "gpu/vulkan_backend.h"
#include "gpu/vulkan_present.h"
#include "video/gpu_present.h"
#include "video/present_provider.h"
#include "gpu/render_scale.h"
#include "vulkan_filter_reference.h"

typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t va) { (void)va; return NULL; }
recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }
extern void nv2a_pb_exec_method(uint32_t subch, uint32_t method, uint32_t param);
extern void nv2a_pb_exec_poll(void);

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s\n", message); \
        return 0; \
    } \
} while (0)

static int initialize_memory(const char *path)
{
    FILE *file = fopen(path, "rb");
    unsigned char *image;
    long length;
    int result;
    CHECK(file != NULL, "open synthetic XBE");
    CHECK(fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 &&
          fseek(file, 0, SEEK_SET) == 0, "size synthetic XBE");
    image = malloc((size_t)length);
    CHECK(image != NULL, "allocate synthetic XBE");
    CHECK(fread(image, 1, (size_t)length, file) == (size_t)length,
          "read synthetic XBE");
    CHECK(fclose(file) == 0, "close synthetic XBE");
    result = xbox_MemoryLayoutInit(image, (size_t)length);
    free(image);
    CHECK(result, "initialize guest memory");
    return 1;
}

static Nv2aRenderState default_state(void)
{
    Nv2aRenderState state;
    memset(&state, 0, sizeof state);
    state.blend_src = 1;
    state.blend_dst = 0;
    state.blend_eq = 0x8006;
    state.alpha_func = 0x207;
    state.depth_func = 0x207;
    state.color_mask = 0x01010101;
    state.cull_face = 0x405;
    state.front_face = 0x900;
    state.stencil_func = 0x207;
    state.stencil_func_mask = 0xFF;
    state.stencil_write_mask = 0xFF;
    state.stencil_fail = 0x1E00;
    state.stencil_zfail = 0x1E00;
    state.stencil_zpass = 0x1E00;
    return state;
}

static int run_render_test(void)
{
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x20000;
    const uint32_t color16_va = XBOX_CONTIG_BASE + 0x21000;
    const uint32_t depth_va = XBOX_CONTIG_BASE + 0x22000;
    const uint32_t texture_va = XBOX_CONTIG_BASE + 0x23000;
    const uint32_t texture1_va = XBOX_CONTIG_BASE + 0x24000;
    const uint32_t alias_target_va = XBOX_CONTIG_BASE + 0x25000;
    const uint32_t cube_va = XBOX_CONTIG_BASE + 0x26000;
    const uint32_t mip_va = XBOX_CONTIG_BASE + 0x27000;
    Nv2aSurface surface;
    Nv2aSurface surface16;
    Nv2aSurface alias_target;
    Nv2aRenderState state = default_state();
    Nv2aVertex vertices[3];
    Nv2aVertex quad[6];
    Nv2aTexture texture;
    Nv2aTexture mip_texture;
    Nv2aTexture cube_mip_texture;
    Nv2aTexture alias_texture;
    Nv2aBatch batch;
    Nv2aXVertex xquad[6];
    Nv2aXBatch xbatch;
    Nv2aXVsBatch vsh_batch;
    Nv2aXVsOut vsh_output[3];
    Nv2aCombiner combiner;
    uint32_t vsh_program[2][4] = {
        { 0, (1u << 21) | 0x1Bu | (3u << 9), 2u << 26,
          (0xFu << 12) | (1u << 11) | (3u << 3) },
        { 0, (1u << 21) | 0x1Bu, 2u << 26,
          (0xFu << 12) | (1u << 11) | 1u },
    };
    float vsh_constants[192][4];
    float vsh_inputs[3 * 2 * 4];
    uint32_t vsh_indices[3] = { 0, 1, 2 };
    union { uint32_t bits; float value; } nonfinite = { 0x7FC00000u };
    uint32_t *pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint16_t *pixels16 = (uint16_t *)((uintptr_t)color16_va + xbox_GetMemoryOffset());
    uint32_t *texture_pixel = (uint32_t *)((uintptr_t)texture_va + xbox_GetMemoryOffset());
    uint32_t *texture1_pixel =
        (uint32_t *)((uintptr_t)texture1_va + xbox_GetMemoryOffset());
    uint8_t *cube_bytes =
        (uint8_t *)((uintptr_t)cube_va + xbox_GetMemoryOffset());
    uint32_t *mip_pixels =
        (uint32_t *)((uintptr_t)mip_va + xbox_GetMemoryOffset());
    uint32_t *alias_pixels =
        (uint32_t *)((uintptr_t)alias_target_va + xbox_GetMemoryOffset());
    uint8_t *texture_index = (uint8_t *)texture_pixel;
    uint32_t *palette =
        (uint32_t *)((uintptr_t)(texture_va + 0x1000) + xbox_GetMemoryOffset());
    uint64_t texture_hits;
    uint64_t texture_uploads;
    uint64_t texture_rewrites;
    uint64_t draws_before;
    uint64_t draws_after;
    uint64_t submissions_before;
    uint64_t submissions_after;
    uint64_t max_batch_operations;
    unsigned pipelines_before;
    unsigned pipelines_after;
    double pipeline_ms;
    double pipeline_max_ms;
    uint64_t conflicts;
    unsigned step;
    unsigned i;

    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = 4;
    surface.height = 4;
    surface.pitch = 16;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(pixels, 0, 64);
    bruteforce_vulkan_test_submission_stats(
        NULL, &submissions_before, NULL);
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF336699, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back clear");
    bruteforce_vulkan_test_submission_stats(
        NULL, &submissions_after, NULL);
    CHECK(submissions_after - submissions_before == 1,
          "mirrored full-clear readback still waits for submitted GPU work");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFF336699, "full color clear matches");

    for (i = 0; i < 16; ++i)
        pixels[i] = 0xFF112233;
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "preserve a CPU-written tracked color surface");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFF112233,
              "CPU-written tracked color surface remains guest-visible");

    bruteforce_vulkan_test_clear(&surface, &state, 0x40, 0xFF0000CC, 0);
    for (i = 0; i < 16; ++i)
        pixels[i] = 0xFF445566;
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back partial clear");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFF1122CC,
              "GPU frame wins a conflicting guest surface write");
    /* The game does this once per flip, long after the reports have stopped. */
    conflicts = bruteforce_vulkan_test_guest_conflicts();
    CHECK(conflicts, "a conflicting guest write is counted");
    for (step = 0; step < 24; ++step) {
        bruteforce_vulkan_test_clear(&surface, &state, 0x40, 0xFF000000 | (step + 1), 0);
        pixels[step % 16] ^= 0x00800000u;
        CHECK(bruteforce_vulkan_test_readback(color_va), "read back a repeated conflict");
        for (i = 0; i < 16; ++i)
            CHECK(pixels[i] == (0xFF112200 | (step + 1)),
                  "GPU frame wins every conflicting guest write");
        CHECK(bruteforce_vulkan_test_guest_conflicts() == ++conflicts,
              "each conflicting guest write is counted once");
    }
    bruteforce_vulkan_test_clear(&surface, &state, 0x40, 0xFF0000CC, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va) && pixels[5] == 0xFF1122CC &&
          bruteforce_vulkan_test_guest_conflicts() == conflicts,
          "a frame without guest writes is no conflict");
    memset(&alias_texture, 0, sizeof alias_texture);
    alias_texture.offset = color_va;
    alias_texture.width = alias_texture.height = 4;
    alias_texture.pitch = 16;
    alias_texture.color = 0x12;
    alias_texture.addr_u = alias_texture.addr_v = 3;
    alias_texture.levels = 2;
    alias_texture.filter = (3u << 16) | (1u << 24);
    CHECK(bruteforce_vulkan_test_texture_aliases_surface(&alias_texture),
          "tracked render-target texture alias is detected");

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    memset(vertices, 0, sizeof vertices);
    vertices[0].x = 0.0f; vertices[0].y = 0.0f;
    vertices[1].x = 4.0f; vertices[1].y = 0.0f;
    vertices[2].x = 0.0f; vertices[2].y = 4.0f;
    for (i = 0; i < 3; ++i) {
        vertices[i].rhw = 1.0f;
        vertices[i].diffuse = 0xFFFF0000;
    }
    memset(&batch, 0, sizeof batch);
    batch.vertices = vertices;
    batch.count = 3;
    batch.state = &state;

    memset(&alias_target, 0, sizeof alias_target);
    alias_target.color_va = alias_target_va;
    alias_target.width = 4;
    alias_target.height = 4;
    alias_target.pitch = 16;
    alias_target.bytes_per_pixel = 4;
    alias_target.aa_sx = alias_target.aa_sy = 1;
    memset(alias_pixels, 0, 64);
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF00FF00, 0);
    batch.texture = &alias_texture;
    for (i = 0; i < 3; ++i)
        vertices[i].diffuse = 0xFFFFFFFF;
    bruteforce_vulkan_test_draw(&alias_target, &batch);
    CHECK(bruteforce_vulkan_test_readback(alias_target_va),
          "read back render-to-texture alias");
    CHECK(alias_pixels[0] == 0xFF00FF00,
          "tracked color surface samples level zero without guest readback");
    alias_texture.offset = color_va + surface.pitch;
    alias_texture.width = alias_texture.height = 2;
    CHECK(bruteforce_vulkan_test_texture_aliases_surface(&alias_texture),
          "tracked render-target subregion alias is detected");
    bruteforce_vulkan_test_clear(&alias_target, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&alias_target, &batch);
    CHECK(bruteforce_vulkan_test_readback(alias_target_va),
          "read back render-to-texture subregion");
    CHECK(alias_pixels[0] == 0xFF00FF00,
          "tracked color subregion samples through an ordered copy");
    alias_texture.offset = color_va;
    alias_texture.width = alias_texture.height = 4;
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back self-sampled render target");
    CHECK(pixels[0] == 0xFF00FF00,
          "bound render target samples through an ordered copy");

    batch.texture = NULL;
    for (i = 0; i < 3; ++i)
        vertices[i].diffuse = 0xFFFF0000;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back triangle");
    CHECK(pixels[0] == 0xFFFF0000, "triangle reaches the top-left pixel");
    CHECK(pixels[15] == 0xFF000000, "triangle preserves the opposite corner");

    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    nv2a_window_clip_write(&surface.window_clip, 0, 0, 0);
    nv2a_window_clip_write(&surface.window_clip, 1, 0, 0);
    nv2a_window_clip_write(&surface.window_clip, 0, 1, 0x00010001);
    nv2a_window_clip_write(&surface.window_clip, 1, 1, 0);
    surface.window_clip_enabled = 1;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF112233, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back clear while window clipping is enabled");
    CHECK(pixels[15] == 0xFF112233,
          "window clipping does not affect color clears");
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back inclusive base window clip");
    CHECK(pixels[0] == 0xFFFF0000 && pixels[1] == 0xFFFF0000 &&
          pixels[2] == 0xFF000000,
          "inclusive base window clip unions all programmed rectangles");

    surface.window_clip.exclusive = 1;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back exclusive base window clip");
    CHECK(pixels[0] == 0xFF000000 && pixels[1] == 0xFF000000 &&
          pixels[2] == 0xFFFF0000,
          "exclusive base window clip inverts the rectangle union");

    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    nv2a_window_clip_write(&surface.window_clip, 0, 0, 0);
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back incomplete-axis base window clip");
    CHECK(pixels[0] == 0xFFFF0000 && pixels[2] == 0xFFFF0000,
          "incomplete-axis window clip allows the ordinary draw");

    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    nv2a_window_clip_write(&surface.window_clip, 0, 0, 0);
    nv2a_window_clip_write(&surface.window_clip, 1, 0, 0);
    surface.aa_sx = surface.aa_sy = 2;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back antialiased base window clip");
    CHECK(pixels[0] == 0xFFFF0000 && pixels[1] == 0xFFFF0000 &&
          pixels[5] == 0xFFFF0000 && pixels[2] == 0xFF000000,
          "window clip expands inclusive bounds for antialiased pixels");
    surface.aa_sx = surface.aa_sy = 1;
    surface.window_clip_enabled = 0;
    memset(&surface.window_clip, 0, sizeof surface.window_clip);

    memset(&vsh_batch, 0, sizeof vsh_batch);
    memset(vsh_constants, 0, sizeof vsh_constants);
    memset(vsh_inputs, 0, sizeof vsh_inputs);
    for (i = 0; i < 3; ++i) {
        static const float positions[3][4] = {
            { 0.0f, 0.0f, 0.0f, 1.0f },
            { 4.0f, 0.0f, 0.0f, 1.0f },
            { 0.0f, 4.0f, 0.0f, 1.0f },
        };
        memcpy(&vsh_inputs[i * 8], positions[i], sizeof positions[i]);
        vsh_inputs[i * 8 + 4] = 1.0f;
        vsh_inputs[i * 8 + 6] = 1.0f;
        vsh_inputs[i * 8 + 7] = 1.0f;
    }
    vsh_batch.xb.state = &state;
    vsh_batch.program = vsh_program;
    vsh_batch.ninstr = 2;
    vsh_batch.consts = vsh_constants;
    vsh_batch.inputs = vsh_inputs;
    vsh_batch.input_mask = (1u << 0) | (1u << 3);
    vsh_batch.ninputs = 2;
    vsh_batch.nverts = 3;
    vsh_batch.indices = vsh_indices;
    vsh_batch.nindices = 3;
    vsh_batch.aa[0] = vsh_batch.aa[1] = 1.0f;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh_batch),
          "accept gathered-input vertex program");
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back vertex-program triangle");
    CHECK(pixels[0] == 0xFFFF00FF,
          "vertex program transforms position and diffuse color");
    CHECK(pixels[15] == 0xFF000000,
          "vertex-program triangle preserves the opposite corner");
    CHECK(bruteforce_vulkan_test_vsh_readback(vsh_output, 3),
          "read back vertex-program outputs");
    for (i = 0; i < 3; ++i) {
        CHECK(vsh_output[i].pos[0] == vsh_inputs[i * 8] &&
              vsh_output[i].pos[1] == vsh_inputs[i * 8 + 1] &&
              vsh_output[i].pos[2] == 0.0f &&
              vsh_output[i].pos[3] == 1.0f,
              "vertex-program readback preserves surface position");
        CHECK(vsh_output[i].d0[0] == 1.0f &&
              vsh_output[i].d0[1] == 0.0f &&
              vsh_output[i].d0[2] == 1.0f &&
              vsh_output[i].d0[3] == 1.0f,
              "vertex-program readback preserves diffuse color");
    }

    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    nv2a_window_clip_write(&surface.window_clip, 0, 0, 0);
    nv2a_window_clip_write(&surface.window_clip, 1, 0, 0);
    surface.window_clip_enabled = 1;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh_batch),
          "accept window-clipped vertex-program triangle");
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back window-clipped vertex-program triangle");
    CHECK(pixels[0] == 0xFFFF00FF && pixels[1] == 0xFF000000,
          "GPU vertex-program draws honor the Vulkan window clip");
    surface.window_clip_enabled = 0;
    memset(&surface.window_clip, 0, sizeof surface.window_clip);

    state.cull_enable = 1;
    state.cull_face = 0x408;
    vsh_batch.xb.cull = 1;
    CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh_batch),
          "accept fully culled vertex-program batch");
    CHECK(!bruteforce_vulkan_test_vsh_readback(vsh_output, 3),
          "fully culled batch has no stale verification output");
    state.cull_enable = 0;
    state.cull_face = 0x405;
    vsh_batch.xb.cull = 0;

    vsh_inputs[0] = nonfinite.value;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh_batch),
          "accept non-finite vertex-program triangle");
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back rejected non-finite triangle");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFF000000,
              "non-finite vertex rejects its whole primitive");
    vsh_inputs[0] = 0.0f;

    /* A triangle reaching behind the eye (d3d11_test's w-plane scene at a
     * sixteenth of the size): corners in front at w = 4 with red 0.6, one
     * behind at w = -1 with red 1.0. Clipped in clip space the visible rows
     * stay at 0.6; the hardware clipper's screen-space extrapolation from
     * the corner behind the eye fell to about 0.39 on the bottom row. */
    {
        static const float wplane[3][4] = {
            { 1.0f, 1.6f, 0.0f, 4.0f },
            { 3.0f, 1.6f, 0.0f, 4.0f },
            { 2.0f, -2.0f, 0.0f, -1.0f },
        };
        for (i = 0; i < 3; ++i) {
            memcpy(&vsh_inputs[i * 8], wplane[i], sizeof wplane[i]);
            vsh_inputs[i * 8 + 4] = i < 2 ? 0.6f : 1.0f;
            vsh_inputs[i * 8 + 6] = 0.0f;
        }
        bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
        CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh_batch),
              "accept a vertex-program triangle crossing w = 0");
        CHECK(bruteforce_vulkan_test_readback(color_va),
              "read back the triangle crossing w = 0");
        CHECK(pixels[0] == 0xFF000000 && pixels[4 + 2] == 0xFF000000,
              "the triangle crossing w = 0 stays below its front edge");
        for (i = 2; i < 4; ++i) {
            uint32_t red = (pixels[i * 4 + 2] >> 16) & 0xFFu;
            CHECK(red >= 151 && red <= 155,
                  "clipping at w = 0 keeps noperspective colours in clip space");
        }
        for (i = 0; i < 3; ++i) {
            static const float front[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
            static const float corners[3][2] = { { 0, 0 }, { 4, 0 }, { 0, 4 } };
            memcpy(&vsh_inputs[i * 8], front, sizeof front);
            vsh_inputs[i * 8] = corners[i][0];
            vsh_inputs[i * 8 + 1] = corners[i][1];
            vsh_inputs[i * 8 + 4] = 1.0f;
            vsh_inputs[i * 8 + 6] = 1.0f;
        }
    }

    *texture_pixel = 0xFF00FF00;
    memset(&texture, 0, sizeof texture);
    texture.offset = texture_va;
    texture.width = texture.height = 1;
    texture.pitch = 4;
    texture.color = 0x12;
    texture.addr_u = texture.addr_v = 3;
    texture.levels = 1;
    texture.filter = (1u << 16) | (1u << 24);
    batch.texture = &texture;
    for (i = 0; i < 3; ++i)
        vertices[i].diffuse = 0xFFFFFFFF;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back textured triangle");
    CHECK(pixels[0] == 0xFF00FF00, "decoded texture modulates diffuse color");
    bruteforce_vulkan_test_texture_cache_stats(
        &texture_hits, &texture_uploads, &texture_rewrites);
    CHECK(texture_hits == 0 && texture_uploads == 1 && texture_rewrites == 0,
          "first texture use uploads one exact snapshot");

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back cached texture");
    bruteforce_vulkan_test_texture_cache_stats(
        &texture_hits, &texture_uploads, &texture_rewrites);
    CHECK(texture_hits == 1 && texture_uploads == 1 && texture_rewrites == 0,
          "unchanged texture reuses the cached Vulkan image");

    *texture_pixel = 0xFF0000FF;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back rewritten texture");
    CHECK(pixels[0] == 0xFF0000FF, "texture rewrite invalidates the cached image");
    bruteforce_vulkan_test_texture_cache_stats(
        &texture_hits, &texture_uploads, &texture_rewrites);
    CHECK(texture_hits == 1 && texture_uploads == 2 && texture_rewrites == 1,
          "texture rewrite replaces one cached upload");

    memset(palette, 0, 32 * sizeof *palette);
    *texture_index = 0;
    palette[0] = 0xFFFFFF00;
    texture.color = 0x0B;
    texture.pitch = 0;
    texture.palette = texture_va + 0x1000;
    texture.palette_entries = 32;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back P8 texture");
    CHECK(pixels[0] == 0xFFFFFF00, "P8 texture uses its checked palette snapshot");
    palette[0] = 0xFF00FFFF;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back rewritten P8 palette");
    CHECK(pixels[0] == 0xFF00FFFF, "palette rewrite invalidates the cached image");
    bruteforce_vulkan_test_texture_cache_stats(
        &texture_hits, &texture_uploads, &texture_rewrites);
    CHECK(texture_hits == 1 && texture_uploads == 4 && texture_rewrites == 2,
          "P8 palette rewrite replaces one cached upload");

    for (i = 0; i < 4; ++i)
        mip_pixels[i] = 0xFFFF0000;
    mip_pixels[4] = 0xFF00FF00;
    memset(&mip_texture, 0, sizeof mip_texture);
    mip_texture.offset = mip_va;
    mip_texture.width = mip_texture.height = 2;
    mip_texture.color = 0x06;
    mip_texture.addr_u = mip_texture.addr_v = 3;
    mip_texture.levels = 2;
    mip_texture.filter = (3u << 16) | (1u << 24);
    nv2a_pb_exec_method(0, 0x1B0C,
                        (0x100u << 18) | (0x100u << 6));
    batch.texture = &mip_texture;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back forced lower mip");
    CHECK(pixels[0] == 0xFF00FF00,
          "programmed LOD clamps select the supplied lower mip");
    mip_pixels[4] = 0xFF0000FF;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back rewritten lower mip");
    CHECK(pixels[0] == 0xFF0000FF,
          "lower-mip rewrites invalidate the exact texture snapshot");
    nv2a_pb_exec_method(0, 0x1B0C, 0);

    memset(xquad, 0, sizeof xquad);
    xquad[0].x = 0.0f; xquad[0].y = 0.0f;
    xquad[1].x = 4.0f; xquad[1].y = 0.0f;
    xquad[2].x = 0.0f; xquad[2].y = 4.0f;
    xquad[3].x = 4.0f; xquad[3].y = 0.0f;
    xquad[4].x = 4.0f; xquad[4].y = 4.0f;
    xquad[5].x = 0.0f; xquad[5].y = 4.0f;
    for (i = 0; i < 6; ++i) {
        unsigned stage;
        xquad[i].rhw = 1.0f;
        xquad[i].d0[0] = xquad[i].d0[1] =
            xquad[i].d0[2] = xquad[i].d0[3] = 1.0f;
        for (stage = 0; stage < 4; ++stage)
            xquad[i].tc[stage][3] = 1.0f;
    }
    memset(&xbatch, 0, sizeof xbatch);
    xbatch.vertices = xquad;
    xbatch.count = 6;
    xbatch.state = &state;
    xbatch.tex_valid[0] = xbatch.tex_valid[1] = 1;
    xbatch.tex_normalized[0] = xbatch.tex_normalized[1] = 1;
    xbatch.tex[0] = texture;
    xbatch.tex[0].color = 0x12;
    xbatch.tex[0].pitch = 4;
    xbatch.tex[0].palette = 0;
    xbatch.tex[0].palette_entries = 0;
    xbatch.tex[1] = xbatch.tex[0];
    xbatch.tex[1].offset = texture1_va;
    *texture_pixel = 0xFFFF00FF;
    *texture1_pixel = 0xFFFFFF00;
    memset(&combiner, 0, sizeof combiner);
    combiner.control = 1;
    combiner.stage_program = 1u | (1u << 5);
    combiner.color_icw[0] = 0x08u << 24 | 0x09u << 16;
    combiner.alpha_icw[0] = 0x18u << 24 | 0x19u << 16;
    combiner.color_ocw[0] = 0x0Cu << 4;
    combiner.alpha_ocw[0] = 0x0Cu << 4;
    xbatch.rc = &combiner;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_xdraw(&surface, &xbatch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back extended two-stage combiner");
    CHECK(pixels[0] == 0xFFFF0000,
          "extended combiner multiplies texture stages zero and one");

    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    nv2a_window_clip_write(&surface.window_clip, 0, 0, 0);
    nv2a_window_clip_write(&surface.window_clip, 1, 0, 0);
    surface.window_clip_enabled = 1;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_xdraw(&surface, &xbatch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back window-clipped extended draw");
    CHECK(pixels[0] == 0xFFFF0000 && pixels[1] == 0xFF000000,
          "CPU-transformed extended draws honor the Vulkan window clip");
    surface.window_clip_enabled = 0;
    memset(&surface.window_clip, 0, sizeof surface.window_clip);

    memset(cube_bytes, 0, 6 * 128);
    for (i = 0; i < 6; ++i)
        *(uint32_t *)(cube_bytes + i * 128) = 0xFF000000u | (i + 1);
    *(uint32_t *)cube_bytes = 0xFF0000FF;
    memset(&combiner, 0, sizeof combiner);
    combiner.control = 1;
    combiner.stage_program = 3;
    combiner.color_icw[0] = 0x08u << 24 | 0x04u << 16;
    combiner.alpha_icw[0] = 0x18u << 24 | 0x14u << 16;
    combiner.color_ocw[0] = 0x0Cu << 4;
    combiner.alpha_ocw[0] = 0x0Cu << 4;
    xbatch.rc = &combiner;
    xbatch.tex_valid[1] = 0;
    xbatch.tex_cube[0] = 1;
    xbatch.tex[0].offset = cube_va;
    for (i = 0; i < 6; ++i)
        xquad[i].tc[0][0] = 1.0f;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_xdraw(&surface, &xbatch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back extended cube-map sample");
    CHECK(pixels[0] == 0xFF0000FF,
          "extended cube-map stage selects the positive-X face");

    memset(cube_bytes, 0, 6 * 128);
    for (i = 0; i < 6; ++i) {
        uint32_t *face = (uint32_t *)(cube_bytes + i * 128);
        unsigned j;
        for (j = 0; j < 4; ++j)
            face[j] = 0xFFFF0000;
        face[4] = i == 0 ? 0xFF00FF00 : 0xFF000000u | (i + 1);
    }
    cube_mip_texture = xbatch.tex[0];
    cube_mip_texture.width = cube_mip_texture.height = 2;
    cube_mip_texture.pitch = 0;
    cube_mip_texture.color = 0x06;
    cube_mip_texture.levels = 2;
    cube_mip_texture.filter = (3u << 16) | (1u << 24);
    xbatch.tex[0] = cube_mip_texture;
    nv2a_pb_exec_method(0, 0x1B0C,
                        (0x100u << 18) | (0x100u << 6));
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_xdraw(&surface, &xbatch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back forced lower cube mip");
    CHECK(pixels[0] == 0xFF00FF00,
          "cube face stride and programmed LOD select the positive-X lower mip");
    nv2a_pb_exec_method(0, 0x1B0C, 0);

    xbatch.rc = NULL;
    xbatch.tex_cube[0] = 0;
    xbatch.tex[0] = texture;
    xbatch.tex[0].color = 0x12;
    xbatch.tex[0].pitch = 4;
    xbatch.tex[0].palette = 0;
    xbatch.tex[0].palette_entries = 0;
    xbatch.tex[0].color = 0x2E;
    xbatch.tex[0].offset = cube_va;
    for (i = 0; i < 6; ++i)
        xquad[i].tc[0][0] = 0.0f;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_xdraw(&surface, &xbatch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back unsupported packed-depth texture fallback");
    CHECK(pixels[0] == 0xFFFFFFFF,
          "non-aliased packed-depth texture samples white like the CPU path");

    *texture_pixel = 0xFF00FFFF;
    xbatch.tex[0].color = 0x12;
    xbatch.tex[0].offset = texture_va;
    for (i = 0; i < 6; ++i) {
        xquad[i].d0[0] = 1.0f;
        xquad[i].d0[1] = 1.0f;
        xquad[i].d0[2] = 0.0f;
        xquad[i].d0[3] = 1.0f;
        xquad[i].tc[0][0] = 0.0f;
    }
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
    bruteforce_vulkan_test_xdraw(&surface, &xbatch);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back extended default combiner");
    CHECK(pixels[0] == 0xFF00FF00,
          "extended null combiner falls back to texture zero times diffuse");
    CHECK(bruteforce_vulkan_test_zpass_count() == 16,
          "visibility query counts extended-draw surface samples");
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);

    batch.texture = NULL;
    state.zeta_va = depth_va;
    state.depth_test_enable = 1;
    state.depth_write = 1;
    state.depth_func = 0x201;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF1, 0xFF000000, 0xFFFFFF00);
    bruteforce_vulkan_test_clear(&surface, &state, 0x40, 0xFF0000CC, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back partial color clear with depth attached");
    CHECK(pixels[0] == 0xFF0000CC,
          "partial color clear uses a depth-compatible pipeline");
    bruteforce_vulkan_test_clear(&surface, &state, 0xF1, 0xFF000000, 0xFFFFFF00);
    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    nv2a_window_clip_write(&surface.window_clip, 0, 0, 0);
    nv2a_window_clip_write(&surface.window_clip, 1, 0, 0);
    surface.window_clip_enabled = 1;
    for (i = 0; i < 3; ++i) {
        vertices[i].z = 16777215.0f * 0.25f;
        vertices[i].diffuse = 0xFFFF0000;
    }
    bruteforce_vulkan_test_draw(&surface, &batch);
    surface.window_clip_enabled = 0;
    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    for (i = 0; i < 3; ++i) {
        vertices[i].z = 16777215.0f * 0.75f;
        vertices[i].diffuse = 0xFF00FF00;
    }
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back depth-tested triangle");
    CHECK(pixels[0] == 0xFFFF0000, "near triangle rejects the later far triangle");
    CHECK(pixels[1] == 0xFF00FF00,
          "window-clipped fragment does not write depth");

    state = default_state();
    memset(quad, 0, sizeof quad);
    quad[0].x = 0.0f; quad[0].y = 0.0f;
    quad[1].x = 4.0f; quad[1].y = 0.0f;
    quad[2].x = 0.0f; quad[2].y = 4.0f;
    quad[3].x = 4.0f; quad[3].y = 0.0f;
    quad[4].x = 4.0f; quad[4].y = 4.0f;
    quad[5].x = 0.0f; quad[5].y = 4.0f;
    for (i = 0; i < 6; ++i) {
        quad[i].rhw = 1.0f;
        quad[i].diffuse = 0xFFFFFFFF;
    }
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    batch.texture = NULL;
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
    CHECK(bruteforce_vulkan_test_zpass_count() == 16,
          "visibility query counts passed surface samples");
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    CHECK(bruteforce_vulkan_test_zpass_count() == 0,
          "visibility clear discards prior samples");
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
    CHECK(bruteforce_vulkan_test_zpass_count() == 48,
          "batched visibility queries retain each draw result");
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    surface.aa_sx = surface.aa_sy = 2;
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
    CHECK(bruteforce_vulkan_test_zpass_count() == 4,
          "visibility count is normalized to logical guest pixels");
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    surface.aa_sx = surface.aa_sy = 1;

    memset(&surface16, 0, sizeof surface16);
    surface16.color_va = color16_va;
    surface16.width = 4;
    surface16.height = 4;
    surface16.pitch = 8;
    surface16.bytes_per_pixel = 2;
    surface16.aa_sx = surface16.aa_sy = 1;
    memset(pixels16, 0, 32);
    state = default_state();
    bruteforce_vulkan_test_clear(&surface16, &state, 0xF0, 0xFFFF0000, 0);
    CHECK(bruteforce_vulkan_test_readback(color16_va), "read back RGB565 clear");
    for (i = 0; i < 16; ++i)
        CHECK(pixels16[i] == 0xF800, "BGRA8 render target converts to RGB565");

    state = default_state();
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    batch.texture = NULL;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "establish batching stress-test surface");
    bruteforce_vulkan_test_submission_stats(
        &draws_before, &submissions_before, NULL);
    bruteforce_vulkan_test_pipeline_stats(
        &pipelines_before, &pipeline_ms, &pipeline_max_ms);
    CHECK(pipelines_before > 0 && pipeline_ms > 0.0 &&
          pipeline_max_ms > 0.0 && pipeline_max_ms <= pipeline_ms,
          "pipeline creation is timed for the first-use trace");
    for (i = 0; i < 300; ++i)
        bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_pipeline_stats(&pipelines_after, NULL, NULL);
    CHECK(pipelines_after == pipelines_before,
          "repeated draws reuse their pipeline without creating another");
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back batched draw stress test");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFFFFFFFF,
              "batched draw rollover preserves rendered output");
    bruteforce_vulkan_test_submission_stats(
        &draws_after, &submissions_after, &max_batch_operations);
    CHECK(draws_after - draws_before == 300,
          "batching stress test submitted every draw");
    CHECK(submissions_after - submissions_before == 3,
          "300 draws use two full batches and one readback batch");
    CHECK(max_batch_operations == 128,
          "bounded command batch reaches but does not exceed 128 operations");
    return 1;
}

/*
 * F-V3: anisotropic filtering. A 32x32 mip chain whose level 0 is red, level
 * 1 green and the rest blue is drawn onto an 8x32 surface, so one pixel
 * covers four texels across and one down. Isotropic trilinear filtering
 * selects LOD 2 (blue); 8x anisotropy samples along the long axis at about
 * LOD 0 (red). Drivers approximate the footprint, so only the dominant
 * channel at the centre is checked.
 */
static int run_aniso_probe_test(int expect_aniso)
{
    enum { SIZE = 32, LEVELS = 6, TARGET_W = 8, TARGET_H = 32 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x78000;
    const uint32_t texture_va = XBOX_CONTIG_BASE + 0x79000;
    Nv2aSurface surface;
    Nv2aRenderState state = default_state();
    Nv2aVertex quad[6];
    Nv2aTexture texture;
    Nv2aBatch batch;
    uint32_t *pixels =
        (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint32_t *texels =
        (uint32_t *)((uintptr_t)texture_va + xbox_GetMemoryOffset());
    uint32_t centre, red, blue;
    unsigned level, size, i, offset = 0;

    for (level = 0, size = SIZE; level < LEVELS; ++level, size /= 2) {
        uint32_t color = level == 0 ? 0xFFFF0000u
                       : level == 1 ? 0xFF00FF00u : 0xFF0000FFu;
        for (i = 0; i < size * size; ++i)
            texels[offset + i] = color;
        offset += size * size;
    }
    memset(&texture, 0, sizeof texture);
    texture.offset = texture_va;
    texture.width = texture.height = SIZE;
    texture.color = 0x06;
    texture.addr_u = texture.addr_v = 3;
    texture.levels = LEVELS;
    /* Linear magnification, linear minification with linear mip filtering. */
    texture.filter = (6u << 16) | (2u << 24);
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = TARGET_W;
    surface.height = TARGET_H;
    surface.pitch = TARGET_W * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(quad, 0, sizeof quad);
    quad[0].x = 0.0f;      quad[0].y = 0.0f;      quad[0].u = 0.0f;  quad[0].v = 0.0f;
    quad[1].x = TARGET_W;  quad[1].y = 0.0f;      quad[1].u = SIZE;  quad[1].v = 0.0f;
    quad[2].x = 0.0f;      quad[2].y = TARGET_H;  quad[2].u = 0.0f;  quad[2].v = SIZE;
    quad[3] = quad[1];
    quad[4].x = TARGET_W;  quad[4].y = TARGET_H;  quad[4].u = SIZE;  quad[4].v = SIZE;
    quad[5] = quad[2];
    for (i = 0; i < 6; ++i) {
        quad[i].rhw = 1.0f;
        quad[i].diffuse = 0xFFFFFFFF;
    }
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    batch.texture = &texture;
    /* CONTROL0: LOD clamps 0.0 to 5.0 in 4.8 fixed point. */
    nv2a_pb_exec_method(0, 0x1B0C, (0u << 18) | (0x500u << 6));
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    nv2a_pb_exec_method(0, 0x1B0C, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back the anisotropy probe");
    centre = pixels[(TARGET_H / 2) * TARGET_W + TARGET_W / 2];
    red = (centre >> 16) & 0xFFu;
    blue = centre & 0xFFu;
    printf("Vulkan anisotropy probe (%s): centre 0x%08X\n",
           expect_aniso ? "8x" : "off", centre);
    if (expect_aniso)
        CHECK(red > blue,
              "8x anisotropy samples the oblique footprint near level 0");
    else
        CHECK(blue > red,
              "isotropic trilinear filtering samples the oblique footprint at level 2");
    return 1;
}

/* A 32x32 texture over 8x8 logical pixels samples level 2 at scale 1; each
 * level has its own colour. */
static int probe_mip_level(uint32_t expected, const char *what)
{
    enum { SIZE = 32, LEVELS = 6, TARGET = 8 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x78000;
    const uint32_t texture_va = XBOX_CONTIG_BASE + 0x79000;
    static const uint32_t colors[LEVELS] = {
        0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0xFFFFFF00u, 0xFFFF00FFu, 0xFF00FFFFu
    };
    Nv2aSurface surface;
    Nv2aRenderState state = default_state();
    Nv2aVertex quad[6];
    Nv2aTexture texture;
    Nv2aBatch batch;
    uint32_t *pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint32_t *texels = (uint32_t *)((uintptr_t)texture_va + xbox_GetMemoryOffset());
    uint32_t centre;
    unsigned level, size, i, offset = 0;

    for (level = 0, size = SIZE; level < LEVELS; ++level, size /= 2) {
        for (i = 0; i < size * size; ++i)
            texels[offset + i] = colors[level];
        offset += size * size;
    }
    memset(&texture, 0, sizeof texture);
    texture.offset = texture_va;
    texture.width = texture.height = SIZE;
    texture.color = 0x06;
    texture.addr_u = texture.addr_v = 3;
    texture.levels = LEVELS;
    texture.filter = (3u << 16) | (1u << 24);   /* point texels, nearest level */
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = TARGET;
    surface.pitch = TARGET * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(quad, 0, sizeof quad);
    for (i = 0; i < 6; ++i) {
        static const uint8_t corner[6][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 0}, {1, 1}, {0, 1}};
        quad[i].x = (float)(corner[i][0] * TARGET);
        quad[i].y = (float)(corner[i][1] * TARGET);
        quad[i].u = (float)(corner[i][0] * SIZE);
        quad[i].v = (float)(corner[i][1] * SIZE);
        quad[i].rhw = 1.0f;
        quad[i].diffuse = 0xFFFFFFFF;
    }
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    batch.texture = &texture;
    nv2a_pb_exec_method(0, 0x1B0C, 0x500u << 6);
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    nv2a_pb_exec_method(0, 0x1B0C, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back the mip level probe");
    centre = pixels[(TARGET / 2) * TARGET + TARGET / 2];
    if (what)
        printf("Vulkan mip level probe, %s: 0x%08X\n", what, centre);
    CHECK(centre == expected, "the probe samples the expected mip level");
    return 1;
}

typedef struct TestVisibilityReport {
    uint64_t stamp;
    uint32_t count;
    uint32_t status;
} TestVisibilityReport;

static int run_async_visibility_test(void)
{
    enum { REPORT_COUNT = 300, REPORT_RESET = 150 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x20000;
    const uint32_t report_va = XBOX_CONTIG_BASE + 0x29000;
    Nv2aSurface surface;
    Nv2aRenderState state = default_state();
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    TestVisibilityReport *reports =
        (TestVisibilityReport *)((uintptr_t)report_va + xbox_GetMemoryOffset());
    uint32_t *pixels =
        (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint64_t submissions_before;
    uint64_t submissions_after;
    uint64_t deferred_before;
    uint64_t deferred_after;
    unsigned i;

    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = 4;
    surface.height = 4;
    surface.pitch = 16;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(quad, 0, sizeof quad);
    quad[0].x = 0.0f; quad[0].y = 0.0f;
    quad[1].x = 4.0f; quad[1].y = 0.0f;
    quad[2].x = 0.0f; quad[2].y = 4.0f;
    quad[3].x = 4.0f; quad[3].y = 0.0f;
    quad[4].x = 4.0f; quad[4].y = 4.0f;
    quad[5].x = 0.0f; quad[5].y = 4.0f;
    for (i = 0; i < 6; ++i) {
        quad[i].rhw = 1.0f;
        quad[i].diffuse = 0xFFFFFFFF;
    }
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    memset(reports, 0, (REPORT_COUNT + 1) * sizeof *reports);
    for (i = 0; i <= REPORT_COUNT; ++i)
        reports[i].status = UINT32_MAX;

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
    CHECK(bruteforce_vulkan_test_zpass_report(
              report_va + REPORT_COUNT * sizeof *reports, 10),
          "queue deferred visibility report");
    bruteforce_vulkan_test_set_oldest_zpass_age(-1000.0);
    bruteforce_vulkan_test_submission_stats(
        NULL, &submissions_before, NULL);
    bruteforce_vulkan_test_zpass_poll_stats(&deferred_before);
    nv2a_pb_exec_poll();
    bruteforce_vulkan_test_submission_stats(
        NULL, &submissions_after, NULL);
    bruteforce_vulkan_test_zpass_poll_stats(&deferred_after);
    CHECK(submissions_after == submissions_before,
          "unactionable visibility poll does not flush");
    CHECK(deferred_after == deferred_before + 1,
          "unactionable visibility poll is deferred");
    CHECK(reports[REPORT_COUNT].status == UINT32_MAX,
          "deferred visibility report remains pending");
    bruteforce_vulkan_test_set_oldest_zpass_age(1.0);
    for (i = 0;
         i < 100000 && reports[REPORT_COUNT].status == UINT32_MAX;
         ++i) {
        nv2a_pb_exec_poll();
        SwitchToThread();
    }
    CHECK(reports[REPORT_COUNT].status == 0,
          "aged visibility report completes");
    CHECK(reports[REPORT_COUNT].stamp == 10,
          "aged visibility report preserves its stamp");
    CHECK(reports[REPORT_COUNT].count == 16,
          "aged visibility report preserves its exact count");

    bruteforce_vulkan_test_submission_stats(
        NULL, &submissions_before, NULL);
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    for (i = 0; i < REPORT_COUNT; ++i) {
        if (i == REPORT_RESET)
            bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
        bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
        bruteforce_vulkan_test_draw(&surface, &batch);
        bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
        CHECK(bruteforce_vulkan_test_zpass_report(
                  report_va + i * sizeof *reports, i + 11),
              "queue asynchronous visibility report");
    }

    for (i = 0;
         i < 100000 && reports[REPORT_COUNT - 1].status == UINT32_MAX;
         ++i) {
        nv2a_pb_exec_poll();
        SwitchToThread();
    }
    for (i = 0; i < REPORT_COUNT; ++i) {
        uint32_t expected = (i < REPORT_RESET
                           ? i + 1 : i - REPORT_RESET + 1) * 16;
        CHECK(reports[i].status == 0,
              "asynchronous visibility report completes");
        CHECK(reports[i].stamp == i + 11,
              "asynchronous visibility report preserves its stamp");
        CHECK(reports[i].count == expected,
              "asynchronous visibility report has an ordered exact count");
    }
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back asynchronous visibility draws");
    bruteforce_vulkan_test_submission_stats(
        NULL, &submissions_after, NULL);
    CHECK(submissions_after - submissions_before == 4,
          "300 asynchronous reports share bounded draw and readback batches");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFFFFFFFF,
              "asynchronous visibility preserves rendered output");
    return 1;
}

static LRESULT CALLBACK vulkan_present_window_proc(
    HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    return DefWindowProcA(window, message, wparam, lparam);
}

static int resize_client(HWND window, uint32_t width, uint32_t height)
{
    RECT rect = { 0, 0, (LONG)width, (LONG)height };
    DWORD style = (DWORD)GetWindowLongPtrA(window, GWL_STYLE);
    DWORD ex_style = (DWORD)GetWindowLongPtrA(window, GWL_EXSTYLE);
    if (!AdjustWindowRectEx(&rect, style, FALSE, ex_style))
        return 0;
    return SetWindowPos(
        window, NULL, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void pump_window_messages(void)
{
    MSG message;
    while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
}

static int check_presented_output(uint32_t expected)
{
    const uint32_t *pixels;
    uint32_t width;
    uint32_t height;
    CHECK(bruteforce_vulkan_present_test_output(
              &pixels, &width, &height),
          "read the composed Vulkan swap-chain output");
    CHECK(pixels[(size_t)(height / 2) * width + width / 2] == expected,
          "preserve the source color at the fitted output center");
    CHECK(pixels[0] == 0xFF000000 &&
          pixels[(size_t)(height - 1) * width + width - 1] == 0xFF000000,
          "clear the fitted output bars to opaque black");
    return 1;
}

/* The upscaled picture's centre, within one 8-bit step per channel: the AMD
 * driver's filter weights do not add up to exactly one. */
static int shows_color(uint32_t expected)
{
    const uint32_t *pixels;
    uint32_t width, height, pixel;
    int shift;
    CHECK(bruteforce_vulkan_present_test_output(&pixels, &width, &height),
          "read the repeated Vulkan output");
    pixel = pixels[(size_t)(height / 2) * width + width / 2];
    for (shift = 0; shift < 32; shift += 8)
        if (abs((int)(pixel >> shift & 0xFF) - (int)(expected >> shift & 0xFF)) > 1) {
            fprintf(stderr, "repeated output 0x%08X, expected 0x%08X\n", pixel, expected);
            return 0;
        }
    return 1;
}

/*
 * The window presents on every refresh, so one frame ID is normally shown
 * several times. The renderer's picture stays until a newer frame, or until a
 * present that requires the CPU pixels, and its upscale is not made again.
 */
static uint32_t s_overlay_pixels[400 * 280];
static RecompOverlayImage s_overlay;

static int overlay_message(void *context, void *window, unsigned message,
                           uintptr_t wparam, intptr_t lparam)
{
    (void)context; (void)window; (void)message; (void)wparam; (void)lparam;
    return 0;
}

static int overlay_frame(void *context, void *window, uint32_t width,
                         uint32_t height, RecompOverlayImage *image)
{
    (void)context; (void)window; (void)width; (void)height;
    *image = s_overlay;
    return image->pixels != NULL;
}

/* The composed pixel at a quarter of the width, on the window's middle row. */
static int left_shows(uint32_t expected)
{
    const uint32_t *pixels;
    uint32_t width, height, pixel;
    int shift;
    CHECK(bruteforce_vulkan_present_test_output(&pixels, &width, &height),
          "read the overlaid Vulkan output");
    pixel = pixels[(size_t)(height / 2) * width + width / 4];
    for (shift = 0; shift < 24; shift += 8)
        if (abs((int)(pixel >> shift & 0xFF) - (int)(expected >> shift & 0xFF)) > 2) {
            fprintf(stderr, "overlaid output 0x%08X, expected 0x%08X\n", pixel, expected);
            return 0;
        }
    return 1;
}

/* A window overlay: half red over the picture's left half, then opaque green
 * once its revision changes, then away again. */
static int check_overlay(HWND window, const uint32_t *cpu, uint32_t side, uint64_t frame_id,
                         uint32_t color, uint32_t width, uint32_t height)
{
    uint32_t mixed = ((color >> 1) & 0x007F7F7F) + 0x00800000;
    uint64_t repeated, passes, passes_before;
    uint32_t i;

    bruteforce_vulkan_present_test_repeats(&repeated, &passes_before);
    for (i = 0; i < width * height; ++i)
        s_overlay_pixels[i] = i % width < width / 2 ? 0x80800000 : 0;
    s_overlay.pixels = s_overlay_pixels;
    s_overlay.width = width;
    s_overlay.height = height;
    s_overlay.revision++;
    recomp_window_overlay_update(window, width, height);
    for (i = 0; i < 2; ++i)
        CHECK(recomp_present_provider_present(cpu, side, side, 1, frame_id) >= 0 &&
              left_shows(mixed) && shows_color(color), "blend the overlay over the frame");
    for (i = 0; i < width * height; ++i)
        s_overlay_pixels[i] = 0xFF00FF00;
    recomp_window_overlay_update(window, width, height);
    CHECK(recomp_present_provider_present(cpu, side, side, 1, frame_id) >= 0 &&
          left_shows(mixed), "pixels are read again only with a new revision");
    s_overlay.revision++;
    recomp_window_overlay_update(window, width, height);
    CHECK(recomp_present_provider_present(cpu, side, side, 1, frame_id) >= 0 &&
          left_shows(0xFF00FF00) && shows_color(0xFF00FF00), "show the new overlay");
    s_overlay.pixels = NULL;
    recomp_window_overlay_update(window, width, height);
    CHECK(recomp_present_provider_present(cpu, side, side, 1, frame_id) >= 0 &&
          left_shows(color) && shows_color(color), "the frame returns without the overlay");
    bruteforce_vulkan_present_test_repeats(&repeated, &passes);
    CHECK(passes == passes_before, "an overlay does not upscale the frame again");
    return 1;
}

static int run_repeated_present_test(void)
{
    enum { SIDE = 4 };
    static const char class_name[] = "BruteForceVulkanRepeatFixture";
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x88000;
    const uint32_t first = 0xFF336699, second = 0xFF884422, cpu_color = 0xFF10C010;
    WNDCLASSA window_class;
    HWND window;
    Nv2aSurface surface;
    Nv2aRenderState state = default_state();
    uint32_t cpu[SIDE * SIDE];
    static const char *const options[3] = {
        "RECOMP_PRESENT_VSYNC", "RECOMP_PRESENT_FILTER", "RECOMP_GPU_UPSCALE"
    };
    char *saved[3];
    uint64_t frame_id, repeated, passes, swapchains, swapchains_after;
    const RecompWindowOverlay overlay = {
        RECOMP_WINDOW_OVERLAY_VERSION, sizeof overlay, NULL, overlay_message, overlay_frame
    };
    BruteforceVulkanPresentSource *held[2];
    unsigned i;

    memset(&window_class, 0, sizeof window_class);
    window_class.lpfnWndProc = vulkan_present_window_proc;
    window_class.hInstance = GetModuleHandleA(NULL);
    window_class.lpszClassName = class_name;
    /* No window thread runs here, so the overlay can be registered. */
    CHECK(xbox_FramebufferWindowSetOverlay(&overlay), "register the overlay");
    CHECK(RegisterClassA(&window_class) != 0, "register the repeat window");
    window = CreateWindowExA(WS_EX_TOOLWINDOW, class_name, "Vulkan repeat fixture",
                             WS_POPUP, 0, 0, 320, 200, NULL, NULL,
                             window_class.hInstance, NULL);
    CHECK(window != NULL, "create the repeat window");
    CHECK(recomp_present_provider_initialize(window, SIDE, SIDE) == 1,
          "initialize the presenter for the repeat fixture");
    /* Upscaled, as a frame below the window's size is. */
    bruteforce_vulkan_present_test_force_scaled(1);
    for (i = 0; i < SIDE * SIDE; ++i)
        cpu[i] = cpu_color;
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIDE;
    surface.pitch = SIDE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;

    frame_id = xbox_FramebufferWindowNextFrameId();
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, first, 0);
    CHECK(bruteforce_vulkan_test_flip_readback(color_va), "publish the first frame");
    for (i = 0; i < 4; ++i)
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id) >= 0 &&
              shows_color(first),
              "a repeated refresh shows the renderer's picture");
    bruteforce_vulkan_present_test_repeats(&repeated, &passes);
    CHECK(repeated == 3 && passes == 1, "three repeats reuse one upscale");
    CHECK(check_overlay(window, cpu, SIDE, frame_id, first, 320, 200),
          "draw an overlay");

    /* A renderer working on later frames never gets the slot on screen. */
    held[0] = bruteforce_vulkan_present_begin_source(SIDE, SIDE, frame_id + 1);
    held[1] = bruteforce_vulkan_present_begin_source(SIDE, SIDE, frame_id + 2);
    CHECK(held[0] && held[1] && held[0] != held[1], "two slots are free for the renderer");
    CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id) >= 0 &&
          shows_color(first), "the frame on screen is not disturbed");
    bruteforce_vulkan_present_cancel_source(held[0]);
    bruteforce_vulkan_present_cancel_source(held[1]);

    CHECK(resize_client(window, 400, 280), "resize the repeat window");
    pump_window_messages();
    CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id) >= 0 &&
          shows_color(first), "a repeat after a resize keeps the picture");
    bruteforce_vulkan_present_test_repeats(&repeated, &passes);
    CHECK(repeated == 10 && passes == 2, "a new picture size is upscaled again");
    CHECK(check_overlay(window, cpu, SIDE, frame_id, first, 400, 280),
          "draw an overlay of another size");

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, second, 0);
    CHECK(bruteforce_vulkan_test_flip_readback(color_va), "publish the second frame");
    for (i = 0; i < 2; ++i)
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id) >= 0 &&
              shows_color(second), "a newer picture replaces the one on screen");
    bruteforce_vulkan_present_test_repeats(&repeated, &passes);
    CHECK(repeated == 16 && passes == 3, "a new picture is upscaled once");

    /* The options menu's choices, which the presenter reads again. */
    for (i = 0; i < 3; ++i)
        saved[i] = getenv(options[i]) ? _strdup(getenv(options[i])) : NULL;
    CHECK(_putenv_s(options[0], saved[0] && !strcmp(saved[0], "0") ? "1" : "0") == 0 &&
          _putenv_s(options[2], saved[2] && !strcmp(saved[2], "fsr1") ? "catmull" : "fsr1") == 0 &&
          bruteforce_vulkan_present_reload_options(), "change VSync and the upscaling");
    bruteforce_vulkan_present_test_stats(NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                                         NULL, &swapchains);
    for (i = 0; i < 2; ++i)
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id) >= 0 &&
              shows_color(second), "present with the new options");
    bruteforce_vulkan_present_test_stats(NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                                         NULL, &swapchains_after);
    bruteforce_vulkan_present_test_repeats(&repeated, &passes);
    CHECK(swapchains_after == swapchains + 1 && passes == 4,
          "VSync makes one new swap chain and the filter one new picture");
    CHECK(_putenv_s(options[1], "blurry") == 0 &&
          !bruteforce_vulkan_present_reload_options(), "an unknown filter changes nothing");
    for (i = 0; i < 3; ++i) {
        CHECK(_putenv_s(options[i], saved[i] ? saved[i] : "") == 0, "restore an option");
        free(saved[i]);
    }
    CHECK(bruteforce_vulkan_present_reload_options(), "return to the first options");

    /* An overlay or a pinned framebuffer. */
    CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 0, frame_id) >= 0 &&
          shows_color(cpu_color), "a forced CPU frame wins");
    CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id) >= 0 &&
          shows_color(cpu_color), "the old picture does not come back");

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, first, 0);
    CHECK(bruteforce_vulkan_test_flip_readback(color_va), "publish the third frame");
    CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id) >= 0 &&
          shows_color(first), "show the third frame");
    /* The next flip has no picture from the renderer. */
    for (i = 0; i < 2; ++i)
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, frame_id + 1) >= 0 &&
              shows_color(cpu_color), "a newer CPU frame wins");

    /*
     * The window copied frame `base`, and the renderer went on: base + 1 is
     * published and base + 2, still waiting for its flip, took base's source.
     */
    {
        const uint64_t base = frame_id + 10;
        const uint32_t pictures[4] = { 0xFF102030, 0xFF405060, 0xFF708090, 0xFFA0B0C0 };

        for (i = 0; i < 4; ++i) {
            bruteforce_vulkan_present_test_next_frame(base - 1 + i);
            bruteforce_vulkan_test_clear(&surface, &state, 0xF0, pictures[i], 0);
            CHECK(bruteforce_vulkan_test_flip_readback(color_va), "publish a run of frames");
            if (!i)
                CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, base - 1) >= 0 &&
                      shows_color(pictures[0]), "show the frame before the run");
        }
        CHECK(bruteforce_vulkan_present_test_advanced() == 0, "nothing was dropped so far");
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, base) >= 0 &&
              shows_color(pictures[2]),
              "a dropped frame gives way to the newest published one");
        CHECK(bruteforce_vulkan_present_test_advanced() == 1, "count the dropped frame");
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, base + 1) >= 0 &&
              shows_color(pictures[2]), "the later frame stays for its own number");
        bruteforce_vulkan_present_test_next_frame(base + 3);
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, base + 2) >= 0 &&
              shows_color(pictures[3]), "the last frame shows after its flip");

        /* base + 3 never had a picture from the renderer, as a movie's frame. */
        bruteforce_vulkan_present_test_next_frame(base + 4);
        bruteforce_vulkan_test_clear(&surface, &state, 0xF0, first, 0);
        CHECK(bruteforce_vulkan_test_flip_readback(color_va), "publish the frame after it");
        bruteforce_vulkan_present_test_next_frame(base + 5);
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, base + 3) >= 0 &&
              shows_color(cpu_color), "a CPU frame is not passed over");
        CHECK(recomp_present_provider_present(cpu, SIDE, SIDE, 1, base + 4) >= 0 &&
              shows_color(first), "the next frame is still there");
        CHECK(bruteforce_vulkan_present_test_advanced() == 1, "only one frame was dropped");
        bruteforce_vulkan_present_test_next_frame(0);
    }
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "repeated presents reported no validation errors");
    bruteforce_vulkan_present_test_force_scaled(0);
    recomp_present_provider_shutdown();
    CHECK(!recomp_present_provider_active(), "shut down the repeat fixture");
    DestroyWindow(window);
    UnregisterClassA(class_name, window_class.hInstance);
    puts("Vulkan repeated presents: ok");
    return 1;
}

/* The presenter starts once per backend, so this window needs its own. */
static int run_repeated_present_fixture(void)
{
    BruteforceRendererStartupResult result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(run_repeated_present_test(), "run Vulkan repeated presentation fixture");
    bruteforce_vulkan_shutdown();
    return 1;
}

static int run_presentation_test(void)
{
    static const char class_name[] = "BruteForceVulkanPresentFixture";
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x68000;
    WNDCLASSA window_class;
    HWND window;
    Nv2aSurface surface;
    Nv2aRenderState state = default_state();
    uint32_t *pixels =
        (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint32_t output_width_before;
    uint32_t output_height_before;
    uint32_t output_width_after;
    uint32_t output_height_after;
    uint32_t output_width_fullscreen;
    uint32_t output_height_fullscreen;
    uint64_t frame_id;
    uint64_t native_frames;
    uint64_t cpu_frames;
    uint64_t cpu_forced_frames;
    uint64_t cpu_missing_frames;
    uint64_t dropped_sources;
    uint64_t coalesced_sources;
    uint64_t forced_sources;
    uint64_t stale_sources;
    uint64_t last_frame_id;
    uint64_t swapchain_generations;
    RECT windowed_rect;
    MONITORINFO monitor;
    LONG_PTR windowed_style;
    unsigned i;

    memset(&window_class, 0, sizeof window_class);
    window_class.lpfnWndProc = vulkan_present_window_proc;
    window_class.hInstance = GetModuleHandleA(NULL);
    window_class.lpszClassName = class_name;
    CHECK(RegisterClassA(&window_class) != 0,
          "register Vulkan presentation fixture window");
    window = CreateWindowExA(
        0, class_name, "Vulkan presentation fixture", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 320, 240,
        NULL, NULL, window_class.hInstance, NULL);
    CHECK(window != NULL, "create Vulkan presentation fixture window");
    CHECK(resize_client(window, 320, 240),
          "size Vulkan presentation fixture client");
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    pump_window_messages();

    CHECK(recomp_present_provider_initialize(window, 4, 4) == 1,
          "initialize Vulkan presentation provider");
    CHECK(recomp_present_provider_active(),
          "Vulkan presentation provider is active");

    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = 4;
    surface.height = 4;
    surface.pitch = 16;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    frame_id = xbox_FramebufferWindowNextFrameId();
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF336699, 0);
    CHECK(bruteforce_vulkan_test_flip_readback(color_va),
          "publish a completed Vulkan presentation source");
    for (i = 0; i < 3; ++i)
        CHECK(bruteforce_vulkan_test_flip_readback(color_va),
              "coalesce a bounded ready Vulkan presentation source");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFF336699,
              "native source publication preserves mandatory readback");
    CHECK(recomp_present_provider_present(
              pixels, 4, 4, 1, frame_id) == 1,
          "present an exact-frame native Vulkan source");
    CHECK(check_presented_output(0xFF336699),
          "verify the composed native Vulkan output");
    bruteforce_vulkan_present_test_stats(
        &native_frames, &cpu_frames, &cpu_forced_frames, &cpu_missing_frames,
        &dropped_sources, &coalesced_sources, &forced_sources, &stale_sources,
        &last_frame_id,
        &swapchain_generations);
    CHECK(native_frames == 1 && cpu_frames == 0 &&
          cpu_forced_frames == 0 && cpu_missing_frames == 0 &&
          dropped_sources == 1 && coalesced_sources == 1 &&
          forced_sources == 0 && stale_sources == 0 &&
          last_frame_id == frame_id && swapchain_generations == 1,
          "record exact native routing and bounded ready-source coalescing");
    CHECK(recomp_present_provider_output_size(
              &output_width_before, &output_height_before) == 1,
          "query the fitted Vulkan presentation size");

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF112233, 0);
    CHECK(bruteforce_vulkan_test_flip_readback(color_va),
          "queue a Vulkan source for forced CPU presentation"
          " (the frame on screen keeps its slot, so an older one is dropped)");
    CHECK(resize_client(window, 480, 320),
          "resize Vulkan presentation fixture client");
    pump_window_messages();
    CHECK(recomp_present_provider_output_size(
              &output_width_after, &output_height_after) == 1 &&
          output_width_after > output_width_before &&
          output_height_after > output_height_before,
          "update fitted output size after window resize");
    CHECK(recomp_present_provider_present(
              pixels, 4, 4, 0, frame_id) == 1,
          "force CPU presentation while discarding a queued native source");
    CHECK(check_presented_output(0xFF112233),
          "verify the composed forced-CPU Vulkan output");
    bruteforce_vulkan_present_test_stats(
        &native_frames, &cpu_frames, &cpu_forced_frames, &cpu_missing_frames,
        &dropped_sources, &coalesced_sources, &forced_sources, &stale_sources,
        &last_frame_id,
        &swapchain_generations);
    CHECK(native_frames == 1 && cpu_frames == 1 &&
          cpu_forced_frames == 1 && cpu_missing_frames == 0 &&
          dropped_sources >= 3 && coalesced_sources == 2 &&
          forced_sources >= 1 && stale_sources == 0 &&
          last_frame_id == frame_id &&
          swapchain_generations >= 2,
          "record CPU fallback, source discard, and swap-chain recreation");

    for (i = 0; i < 16; ++i)
        pixels[i] = 0xFF445566;
    CHECK(bruteforce_vulkan_test_flip_readback(color_va),
          "preserve a clean CPU-written presentation frame");
    for (i = 0; i < 16; ++i)
        CHECK(pixels[i] == 0xFF445566,
              "CPU-owned presentation frame remains guest-visible");
    CHECK(recomp_present_provider_present(
              pixels, 4, 4, 1, frame_id) == 1,
          "use CPU fallback when no current native source is eligible");
    CHECK(check_presented_output(0xFF445566),
          "verify the composed source-allowed CPU output");
    bruteforce_vulkan_present_test_stats(
        &native_frames, &cpu_frames, &cpu_forced_frames, &cpu_missing_frames,
        &dropped_sources, &coalesced_sources, &forced_sources, &stale_sources,
        &last_frame_id,
        &swapchain_generations);
    CHECK(native_frames == 1 && cpu_frames == 2 &&
          cpu_forced_frames == 1 && cpu_missing_frames == 1 &&
          coalesced_sources == 2 && forced_sources >= 1 &&
          stale_sources == 0 &&
          last_frame_id == frame_id,
          "keep clean CPU-written frames off the stale native source route");

    monitor.cbSize = sizeof monitor;
    CHECK(GetWindowRect(window, &windowed_rect) &&
          GetMonitorInfoA(
              MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor),
          "read window and monitor bounds before fullscreen");
    windowed_style = GetWindowLongPtrA(window, GWL_STYLE);
    SetWindowLongPtrA(
        window, GWL_STYLE,
        (windowed_style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
    CHECK(SetWindowPos(
              window, HWND_TOP, monitor.rcMonitor.left, monitor.rcMonitor.top,
              monitor.rcMonitor.right - monitor.rcMonitor.left,
              monitor.rcMonitor.bottom - monitor.rcMonitor.top,
              SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE),
          "enter borderless fullscreen for Vulkan presentation");
    pump_window_messages();
    CHECK(recomp_present_provider_output_size(
              &output_width_fullscreen, &output_height_fullscreen) == 1 &&
          output_width_fullscreen > output_width_after &&
          output_height_fullscreen > output_height_after,
          "fit Vulkan output to the fullscreen client");
    CHECK(recomp_present_provider_present(
              pixels, 4, 4, 1, frame_id) == 1,
          "recreate and present after entering borderless fullscreen");
    CHECK(check_presented_output(0xFF445566),
          "verify the composed fullscreen Vulkan output");
    bruteforce_vulkan_present_test_stats(
        &native_frames, &cpu_frames, &cpu_forced_frames, &cpu_missing_frames,
        &dropped_sources, &coalesced_sources, &forced_sources, &stale_sources,
        &last_frame_id, &swapchain_generations);
    CHECK(native_frames == 1 && cpu_frames == 3 &&
          cpu_forced_frames == 1 && cpu_missing_frames == 2 &&
          swapchain_generations >= 3,
          "record CPU fallback and swap-chain recreation in fullscreen");
    SetWindowLongPtrA(window, GWL_STYLE, windowed_style);
    CHECK(SetWindowPos(
              window, NULL, windowed_rect.left, windowed_rect.top,
              windowed_rect.right - windowed_rect.left,
              windowed_rect.bottom - windowed_rect.top,
              SWP_FRAMECHANGED | SWP_NOZORDER | SWP_SHOWWINDOW |
              SWP_NOACTIVATE),
          "restore the Vulkan presentation fixture window");
    pump_window_messages();

    bruteforce_vulkan_present_test_fail("acquire-surface-lost");
    CHECK(recomp_present_provider_present(
              pixels, 4, 4, 1, frame_id) == -1,
          "surface loss stops native presentation explicitly");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "Vulkan presentation reported no validation errors");

    recomp_present_provider_shutdown();
    CHECK(!recomp_present_provider_active(),
          "shut down Vulkan presentation before backend destruction");
    DestroyWindow(window);
    UnregisterClassA(class_name, window_class.hInstance);
    return 1;
}

#define SCALED_SIZE 8
#define SCALED_RED 0xFFFF0000u
#define SCALED_GREEN 0xFF00FF00u
#define SCALED_BLUE 0xFF0000FFu
#define SCALED_BLACK 0xFF000000u

static void make_quad(Nv2aVertex quad[6], float x0, float y0,
                      float x1, float y1, float z, uint32_t color)
{
    static const int corners[6][2] = {
        { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 },
    };
    unsigned i;
    memset(quad, 0, 6 * sizeof *quad);
    for (i = 0; i < 6; ++i) {
        quad[i].x = corners[i][0] ? x1 : x0;
        quad[i].y = corners[i][1] ? y1 : y0;
        quad[i].z = z;
        quad[i].rhw = 1.0f;
        quad[i].diffuse = color;
        quad[i].u = quad[i].x;
        quad[i].v = quad[i].y;
    }
}

static int scaled_pixels_match(const uint32_t *pixels, uint32_t left,
                               uint32_t inside, uint32_t outside)
{
    unsigned x;
    unsigned y;
    for (y = 0; y < SCALED_SIZE; ++y)
        for (x = 0; x < SCALED_SIZE; ++x)
            if (pixels[y * SCALED_SIZE + x] != (x < left ? inside : outside))
                return 0;
    return 1;
}

static void set_clear_rect(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
    nv2a_pb_exec_method(0, 0x1D98, ((x1 - 1) << 16) | x0);
    nv2a_pb_exec_method(0, 0x1D9C, ((y1 - 1) << 16) | y0);
}

/*
 * Runs in a child process with RECOMP_GPU_SCALE=2: an 8x8 guest surface
 * renders into a 16x16 physical image. Edges chosen on even physical pixels
 * make every checked guest pixel exact after the box downsample.
 */
/*
 * A clear of depth alone, as a shadow map's: the colour stays, and what is
 * drawn next is compared with the cleared depth and not with the nearest
 * surface of the pass before.
 */
static int run_depth_only_clear_test(void)
{
    enum { SIZE = 16 };
    static const float corners[4][2] = { { 0, 0 }, { SIZE, 0 }, { SIZE, SIZE }, { 0, SIZE } };
    static const uint32_t order[6] = { 0, 1, 2, 0, 2, 3 };
    static const float depths[2] = { 2000000.0f, 8000000.0f };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x3A0000;
    const uint32_t *pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    Nv2aRenderState state = default_state();
    Nv2aSurface surface;
    Nv2aXVertex quad[6];
    Nv2aXBatch batch;
    unsigned cleared, pass, i;

    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIZE;
    surface.pitch = SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    set_clear_rect(0, 0, SIZE, SIZE);
    nv2a_pb_exec_method(0, 0x0208, 0x128);
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    state.zeta_va = XBOX_CONTIG_BASE + 0x3A1000;
    state.depth_test_enable = 1;
    state.depth_write = 1;
    state.depth_func = 0x203;
    for (cleared = 0; cleared < 2; ++cleared) {
        const uint32_t color_mask = state.color_mask;

        bruteforce_vulkan_test_clear(&surface, &state, 0xF3, 0xFF00FF00, 0xFFFFFF00);
        for (pass = 0; pass < 2; ++pass) {
            memset(quad, 0, sizeof quad);
            for (i = 0; i < 6; ++i) {
                quad[i].x = corners[order[i]][0];
                quad[i].y = corners[order[i]][1];
                quad[i].z = depths[pass];
                quad[i].rhw = 1.0f;
                quad[i].d0[0] = quad[i].d0[1] = quad[i].d0[2] = quad[i].d0[3] = 1.0f;
            }
            state.color_mask = pass ? color_mask : 0;       /* the first is depth alone */
            bruteforce_vulkan_test_xdraw(&surface, &batch);
            if (!pass && cleared)
                bruteforce_vulkan_test_clear(&surface, &state, 0x03, 0xFFFF0000, 0xFFFFFF00);
            CHECK(bruteforce_vulkan_test_readback(color_va), "read back a depth-only clear");
            for (i = 0; i < SIZE * SIZE; ++i)
                if (pixels[i] != (pass && cleared ? 0xFFFFFFFFu : 0xFF00FF00u)) {
                    fprintf(stderr, "depth-only clear %u, pass %u: pixel %u is %08X\n",
                            cleared, pass, i, pixels[i]);
                    CHECK(0, "a clear of depth alone clears depth alone");
                }
        }
        state.color_mask = color_mask;
    }
    return 1;
}

/* A vertex program that passes on the position (v0) and the color (v3). */
static const uint32_t position_and_color[2][4] = {
    { 0, (1u << 21) | 0x1Bu, 2u << 26, (0xFu << 12) | (1u << 11) },
    { 0, (1u << 21) | 0x1Bu | (3u << 9), 2u << 26,
      (0xFu << 12) | (1u << 11) | (3u << 3) | 1u },
};

/* The words in the left and in the right half of a square picture. The upper 24
 * bits may be one more or less: the renderer rounds depth to a fraction. */
static int halves_are(const uint32_t *pixels, unsigned size, uint32_t left, uint32_t right,
                      const char *what)
{
    unsigned i;
    for (i = 0; i < size * size; ++i) {
        const uint32_t expected = i % size < size / 2 ? left : right;
        const uint32_t steps = (pixels[i] >> 8) - (expected >> 8) + 1;

        if (steps > 2 || (pixels[i] & 0xFF) != (expected & 0xFF)) {
            fprintf(stderr, "%s: pixel (%u, %u) is %08X, not %08X\n", what, i % size,
                    i / size, pixels[i], expected);
            return 0;
        }
    }
    return 1;
}

/*
 * The depth buffer read as a color texture, as Brute Force's depth of field
 * reads it: format 0x12 at the buffer's address, with the buffer still bound
 * and guest memory holding something else. The CPU renderer answers with the
 * word the console keeps there, depth in the top 24 bits, and leaves the
 * stencil byte 0; it filters that word byte by byte. The size, the clears and
 * the depths are whole physical pixels at any render scale.
 */
static int run_depth_as_color_test(int scaled)
{
    enum { SIZE = 16 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x3B0000;
    const uint32_t copy_va = XBOX_CONTIG_BASE + 0x3B1000;
    const uint32_t depth_va = xbox_ContiguousAlloc(SIZE * SIZE * 4, 4096);
    const uint32_t stale = 0x5A6B7C8Du;
    uint32_t *pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint32_t *memory = (uint32_t *)((uintptr_t)depth_va + xbox_GetMemoryOffset());
    Nv2aRenderState scene = default_state(), pass = default_state();
    Nv2aRenderState flat = default_state();
    Nv2aSurface surface, copy, reused;
    Nv2aTexture texture;
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    Nv2aXVertex corners[6];
    Nv2aXBatch extended;
    static float constants[192][4];
    static const uint32_t order[6] = { 0, 1, 2, 3, 4, 5 };
    float inputs[6 * 8];
    Nv2aXVsBatch vsh;
    uint64_t made, before;
    unsigned i, x, y, path;

    CHECK(depth_va, "allocate a depth buffer");
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIZE;
    surface.pitch = SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    copy = reused = surface;
    copy.color_va = copy_va;
    copy.width = copy.height = SIZE / 2;
    copy.pitch = SIZE * 2;
    reused.color_va = depth_va;
    memset(&texture, 0, sizeof texture);
    texture.offset = depth_va;
    texture.width = texture.height = SIZE;
    texture.pitch = SIZE * 4;
    texture.color = 0x12;
    texture.addr_u = texture.addr_v = 3;
    texture.levels = 1;
    texture.filter = (1u << 16) | (1u << 24);
    for (i = 0; i < SIZE * SIZE; ++i)
        memory[i] = stale;
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    set_clear_rect(0, 0, 0x1000, 0x1000);
    nv2a_pb_exec_method(0, 0x0208, 0x128);
    nv2a_pb_exec_method(0, 0x020C, (SIZE * 4) << 16 | SIZE * 4);
    scene.zeta_va = pass.zeta_va = depth_va;
    scene.depth_test_enable = 1;
    scene.depth_write = pass.depth_write = 1;   /* the game leaves the mask on */
    scene.depth_func = 0x207;

    /* A wall in the left half, the copy into a smaller surface, the read. */
    bruteforce_vulkan_test_clear(&surface, &scene, 0xF3, SCALED_BLACK, 0xC040807Bu);
    batch.state = &scene;
    make_quad(quad, 0, 0, SIZE / 2, SIZE, (float)0x123456, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&surface, &batch);
    batch.state = &pass;
    make_quad(quad, 0, 0, SIZE / 2, SIZE / 2, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&copy, &batch);
    bruteforce_vulkan_test_depth_color_stats(&before);
    batch.texture = &texture;
    make_quad(quad, 0, 0, SIZE, SIZE, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, 0x12345600u, 0xC0408000u, "depth as color"),
          "a color texture at the depth buffer reads the drawn depth");

    /* Again, transformed by the CPU: nothing was drawn, so nothing is converted. */
    memset(corners, 0, sizeof corners);
    for (i = 0; i < 6; ++i) {
        corners[i].x = quad[i].x;
        corners[i].y = quad[i].y;
        corners[i].rhw = 1.0f;
        corners[i].d0[0] = corners[i].d0[1] = corners[i].d0[2] = corners[i].d0[3] = 1.0f;
        corners[i].tc[0][0] = quad[i].x;
        corners[i].tc[0][1] = quad[i].y;
        corners[i].tc[0][3] = 1.0f;
    }
    memset(&extended, 0, sizeof extended);
    extended.vertices = corners;
    extended.count = 6;
    extended.state = &pass;
    extended.tex[0] = texture;
    extended.tex_valid[0] = 1;
    bruteforce_vulkan_test_clear(&surface, &pass, 0xF0, SCALED_BLACK, 0);
    bruteforce_vulkan_test_xdraw(&surface, &extended);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, 0x12345600u, 0xC0408000u, "extended draw"),
          "an extended draw reads the drawn depth");
    bruteforce_vulkan_test_depth_color_stats(&made);
    CHECK(made - before == 1, "unchanged depth is converted once");

    /* Depth written by each kind of draw is seen by the next read. */
    memset(&vsh, 0, sizeof vsh);
    vsh.xb.state = &scene;
    vsh.program = position_and_color;
    vsh.ninstr = 2;
    vsh.consts = constants;
    vsh.inputs = inputs;
    vsh.input_mask = (1u << 0) | (1u << 3);
    vsh.ninputs = 2;
    vsh.nverts = vsh.nindices = 6;
    vsh.indices = order;
    vsh.aa[0] = vsh.aa[1] = 1.0f;
    for (path = 0; path < 3; ++path) {
        static const uint32_t written[3] = { 0x5566AA, 0x778899, 0xFFFFFF };

        make_quad(quad, SIZE / 2, 0, SIZE, SIZE, (float)written[path], 0xFFFFFFFFu);
        for (i = 0; i < 6; ++i) {
            corners[i].x = inputs[i * 8] = quad[i].x;
            corners[i].y = inputs[i * 8 + 1] = quad[i].y;
            corners[i].z = inputs[i * 8 + 2] = quad[i].z;
            inputs[i * 8 + 3] = 1.0f;
            inputs[i * 8 + 4] = inputs[i * 8 + 5] = 1.0f;
            inputs[i * 8 + 6] = inputs[i * 8 + 7] = 1.0f;
        }
        batch.state = extended.state = &scene;
        batch.texture = NULL;
        extended.tex_valid[0] = 0;
        if (path == 0)
            bruteforce_vulkan_test_draw(&surface, &batch);
        else if (path == 1)
            bruteforce_vulkan_test_xdraw(&surface, &extended);
        else
            CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh),
                  "write depth from a vertex program");
        batch.state = &pass;
        batch.texture = &texture;
        make_quad(quad, 0, 0, SIZE, SIZE, 0, 0xFFFFFFFFu);
        bruteforce_vulkan_test_draw(&surface, &batch);
        CHECK(bruteforce_vulkan_test_readback(color_va) &&
              halves_are(pixels, SIZE, 0x12345600u, written[path] << 8, "new depth"),
              "a new depth is read, however it was drawn");
    }

    /* X8R8G8B8 forces the alpha. */
    texture.color = 0x1E;
    make_quad(quad, 0, 0, SIZE, SIZE, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, 0xFF345600u, 0xFFFFFF00u, "X8R8G8B8"),
          "format 0x1E reads the depth with full alpha");
    texture.color = 0x12;

    /* The upper left quarter, by a texture smaller than the buffer. */
    bruteforce_vulkan_test_clear(&surface, &scene, 0x03, 0, 0xABCDEF00u);
    batch.state = &scene;
    batch.texture = NULL;
    make_quad(quad, 0, 0, SIZE / 4, SIZE, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&surface, &batch);
    batch.state = &pass;
    batch.texture = &texture;
    texture.width = texture.height = SIZE / 2;
    make_quad(quad, 0, 0, SIZE / 2, SIZE / 2, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va), "read back a partial depth texture");
    for (y = 0; y < SIZE / 2; ++y)
        for (x = 0; x < SIZE / 2; ++x)
            CHECK(pixels[y * SIZE + x] == (x < SIZE / 4 ? 0u : 0xABCDEF00u),
                  "a smaller texture reads the corner of the depth buffer");
    texture.width = texture.height = SIZE;

    /* Between two texels each byte is averaged by itself, not the depth. */
    if (!scaled) {
        bruteforce_vulkan_test_clear(&surface, &scene, 0x03, 0, 0x13FE0000u);
        batch.state = &scene;
        batch.texture = NULL;
        make_quad(quad, 0, 0, SIZE / 2, SIZE, (float)0x12FE00, 0xFFFFFFFFu);
        bruteforce_vulkan_test_draw(&surface, &batch);
        batch.state = &pass;
        batch.texture = &texture;
        texture.filter = (2u << 16) | (2u << 24);
        make_quad(quad, 0, 0, SIZE, SIZE, 0, 0xFFFFFFFFu);
        for (i = 0; i < 6; ++i)
            quad[i].u -= 0.5f;
        bruteforce_vulkan_test_draw(&surface, &batch);
        CHECK(bruteforce_vulkan_test_readback(color_va), "read back filtered depth");
        /* Halfway between the depths themselves would be 0x137E00. */
        CHECK(pixels[SIZE / 2 - 1] == 0x12FE0000u && pixels[SIZE / 2 + 1] == 0x13FE0000u &&
              (pixels[SIZE / 2] == 0x12FE0000u || pixels[SIZE / 2] == 0x13FE0000u),
              "depth read as color is filtered by byte");
        texture.filter = (1u << 16) | (1u << 24);
        make_quad(quad, 0, 0, SIZE, SIZE, 0, 0xFFFFFFFFu);
    }

    /* Another pitch makes other words, so guest memory is read as before. */
    texture.pitch = SIZE * 2;
    texture.width = texture.height = SIZE / 2;
    bruteforce_vulkan_test_clear(&surface, &scene, 0x03, 0, 0xABCDEF00u);
    make_quad(quad, 0, 0, SIZE, SIZE, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, stale, stale, "another pitch"),
          "a texture with another pitch reads guest memory");
    texture.pitch = SIZE * 4;
    texture.width = texture.height = SIZE;

    /* The same memory as a color surface, and as depth again: the last drawn. */
    bruteforce_vulkan_test_clear(&reused, &flat, 0xF0, 0xFF102030u, 0);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, 0xFF102030u, 0xFF102030u, "a newer color surface"),
          "a color surface drawn after the depth is read instead");
    bruteforce_vulkan_test_clear(&surface, &scene, 0x03, 0, 0x01020300u);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, 0x01020300u, 0x01020300u, "a newer depth"),
          "depth drawn after the color surface is read again");

    /* Z16 has no such words: what guest memory holds, the color of that clear. */
    nv2a_pb_exec_method(0, 0x0208, 0x118);
    bruteforce_vulkan_test_clear(&surface, &scene, 0x01, 0, 0x4000u);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, 0xFF102030u, 0xFF102030u, "Z16"),
          "a 16-bit depth buffer has no 32-bit words to read");
    nv2a_pb_exec_method(0, 0x0208, 0x128);
    bruteforce_vulkan_test_clear(&surface, &scene, 0x03, 0, 0x01020300u);

    CHECK(xbox_ContiguousFree(depth_va), "free the depth buffer");
    CHECK(xbox_ContiguousAlloc(SIZE * SIZE * 4, 4096) == depth_va,
          "its address is given out again");
    /* Neither the depth nor the color surface is in this memory any more. */
    for (i = 0; i < SIZE * SIZE; ++i)
        memory[i] = stale;
    batch.state = &flat;
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va) &&
          halves_are(pixels, SIZE, stale, stale, "reused memory"),
          "memory given out again is read as it is");

    CHECK(xbox_ContiguousFree(depth_va), "free the reused depth buffer");
    nv2a_pb_exec_method(0, 0x0208, 0);
    nv2a_pb_exec_method(0, 0x020C, 0);
    return 1;
}

/* What a round of run_shadow_map_test draws. */
typedef struct {
    float left, top, right, bottom;     /* the caster in the map */
    unsigned func, stage;       /* SET_SHADOW_COMPARE_FUNC, texture stage */
    unsigned nearest, addr_u, addr_v;
    float move, step, q;        /* texels added, texels per pixel, divisor */
    int border;                 /* the border's depth, or -1: no border color */
} ShadowCase;

/* The depths would compare the other way round if their bytes were mixed up. */
enum { SHADOW_SIZE = 16, SHADOW_FAR = 0x400201, SHADOW_NEAR = 0x4001F0 };

/* The texel of the map at `c` as addressed, or -1 for the border. */
static int shadow_case_address(int c, int size, unsigned mode, int border)
{
    if (c >= 0 && c < size)
        return c;
    if (mode == 1)
        return (c + 8 * size) % size;
    if (mode == 2) {
        c = (c + 8 * size) % (2 * size);
        return c < size ? c : 2 * size - 1 - c;
    }
    return mode == 4 && border >= 0 ? -1 : c < 0 ? 0 : size - 1;
}

static int shadow_case_lit(const ShadowCase *c, int scale, int x, int y)
{
    const int size = SHADOW_SIZE * scale;
    int depth;
    x = shadow_case_address(x, size, c->addr_u, c->border);
    y = shadow_case_address(y, size, c->addr_v, c->border);
    if (x < 0 || y < 0)
        depth = c->border;
    else if (x < c->left * scale || x >= c->right * scale ||
             y < c->top * scale || y >= c->bottom * scale)
        depth = 0xFFFFFF;
    else        /* The upper half of the caster is as far as what it shades. */
        depth = y < (c->top + c->bottom) / 2 * scale ? SHADOW_FAR : SHADOW_NEAR;
    switch (c->func) {
    case 0: return 0;
    case 1: return depth < SHADOW_FAR;
    case 2: return depth == SHADOW_FAR;
    case 3: return depth <= SHADOW_FAR;
    case 4: return depth > SHADOW_FAR;
    case 5: return depth != SHADOW_FAR;
    case 6: return depth >= SHADOW_FAR;
    default: return 1;
    }
}

/* How lit a guest pixel is: the mean of its physical pixels, each of them four
 * comparisons that are then filtered, or one. */
static float shadow_case_pixel(const ShadowCase *c, int scale, int x, int y)
{
    float sum = 0;
    int i;
    for (i = 0; i < scale * scale; ++i) {
        float u = ((x * scale + i % scale + 0.5f) / scale * c->step + c->move) * scale;
        float v = ((y * scale + i / scale + 0.5f) / scale * c->step + c->move / 2) * scale;
        int s, t;
        if (c->nearest) {
            sum += shadow_case_lit(c, scale, (int)floorf(u), (int)floorf(v));
            continue;
        }
        s = (int)floorf(u -= 0.5f);
        t = (int)floorf(v -= 0.5f);
        u -= s;
        v -= t;
        sum += (shadow_case_lit(c, scale, s, t) * (1 - u) +
                shadow_case_lit(c, scale, s + 1, t) * u) * (1 - v) +
               (shadow_case_lit(c, scale, s, t + 1) * (1 - u) +
                shadow_case_lit(c, scale, s + 1, t + 1) * u) * v;
    }
    return sum / (scale * scale);
}

/*
 * A shadow map as the game reads one with default options: a caster drawn into
 * a depth buffer without color, then LIN_D24S8 at that address with PROJECT3D,
 * while guest memory there would leave everything lit. Every comparison, stage
 * and kind of addressing, from the CPU's vertices and from a vertex program.
 */
static int run_shadow_map_test(int scale)
{
    static const ShadowCase cases[] = {
        {4, 4, 10, 12, 6, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 6, 0, 0, 4, 4, 0.3125f, 1.0f, 1.0f, 0xFFFFFF},
        {2, 2, 8, 10, 6, 0, 1, 4, 4, 0.3125f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 6, 0, 0, 4, 4, 0.0f, 0.75f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 6, 0, 0, 4, 4, 0.0f, 1.0f, 2.0f, 0xFFFFFF},
        {0, 0, 6, 6, 6, 0, 0, 4, 4, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 0, 6, 6, 6, 0, 0, 4, 4, -2.25f, 1.25f, 1.0f, 0},
        {0, 0, 6, 6, 6, 0, 0, 4, 4, -2.25f, 1.25f, 1.0f, -1},
        {0, 0, 6, 6, 6, 0, 0, 3, 3, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 0, 6, 6, 6, 0, 0, 1, 1, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 0, 6, 10, 6, 0, 0, 2, 2, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 0, 6, 6, 6, 0, 1, 3, 1, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 10, 6, 16, 6, 0, 0, 1, 4, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 10, 6, 16, 6, 0, 0, 4, 1, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 0, 6, 6, 6, 1, 0, 4, 4, -2.25f, 1.25f, 1.0f, 0xFFFFFF},
        {0, 0, 6, 6, 6, 2, 0, 4, 4, -2.25f, 1.25f, 1.0f, 0},
        {0, 0, 6, 6, 6, 3, 0, 4, 4, -2.25f, 1.25f, 1.0f, -1},
        {4, 4, 10, 12, 0, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 1, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 2, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 3, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 4, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 5, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
        {4, 4, 10, 12, 7, 0, 0, 4, 4, 0.0f, 1.0f, 1.0f, 0xFFFFFF},
    };
    static const uint32_t order[6] = { 0, 1, 2, 3, 4, 5 };
    static float constants[192][4];
    enum { SIZE = SHADOW_SIZE };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x3B0000;
    const uint32_t map_va = xbox_ContiguousAlloc(SIZE * SIZE * 4, 4096);
    uint32_t *pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    Nv2aRenderState caster = default_state(), pass = default_state();
    Nv2aSurface surface;
    Nv2aCombiner combiner;
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    Nv2aXVertex corners[6];
    Nv2aXBatch extended;
    float inputs[6 * 8];
    uint32_t program[2][4];
    Nv2aXVsBatch vsh;
    unsigned round, i, k, path;

    CHECK(map_va, "allocate a shadow map");
    memset((void *)((uintptr_t)map_va + xbox_GetMemoryOffset()), 0xFF, SIZE * SIZE * 4);
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIZE;
    surface.pitch = SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    set_clear_rect(0, 0, 0x1000, 0x1000);
    nv2a_pb_exec_method(0, 0x0208, 0x128);
    nv2a_pb_exec_method(0, 0x020C, (SIZE * 4) << 16 | SIZE * 4);
    caster.zeta_va = map_va;
    caster.depth_test_enable = caster.depth_write = 1;
    caster.color_mask = 0;
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &caster;
    memcpy(program, position_and_color, sizeof program);
    for (round = 0; round < sizeof cases / sizeof cases[0]; ++round) {
        const ShadowCase *c = &cases[round];
        Nv2aTexture *texture;

        bruteforce_vulkan_test_clear(&surface, &caster, 0x03, 0, 0xFFFFFF00u);
        for (i = 0; i < 2; ++i) {
            const float middle = (c->top + c->bottom) / 2;
            make_quad(quad, c->left, i ? middle : c->top, c->right, i ? c->bottom : middle,
                      i ? (float)SHADOW_NEAR : (float)SHADOW_FAR, 0xFFFFFFFFu);
            bruteforce_vulkan_test_draw(&surface, &batch);
        }

        memset(&combiner, 0, sizeof combiner);
        combiner.control = 1;
        combiner.stage_program = 2u << (c->stage * 5);          /* PROJECT3D */
        combiner.color_icw[0] = (0x08u + c->stage) << 24 | 0x20u << 16;
        combiner.alpha_icw[0] = (0x18u + c->stage) << 24 | 0x30u << 16;
        combiner.color_ocw[0] = combiner.alpha_ocw[0] = 0xCu << 4;
        nv2a_pb_exec_method(0, 0x1E6C, c->func);
        for (k = 0; k < 4; ++k) {       /* the other stages have the opposite border */
            const int own = k == c->stage;
            nv2a_pb_exec_method(0, 0x1B04 + k * 0x40,
                                0x00012E22u | ((c->border >= 0) == own ? 8 : 0));
            nv2a_pb_exec_method(0, 0x1B24 + k * 0x40, own ? (uint32_t)c->border << 8
                                                          : ~((uint32_t)c->border << 8));
        }
        memset(&extended, 0, sizeof extended);
        extended.vertices = corners;
        extended.count = 6;
        extended.state = &pass;
        extended.rc = &combiner;
        extended.tex_valid[c->stage] = 1;
        texture = &extended.tex[c->stage];
        texture->offset = map_va;
        texture->width = texture->height = SIZE;
        texture->pitch = SIZE * 4;
        texture->color = 0x2E;
        texture->addr_u = c->addr_u;
        texture->addr_v = c->addr_v;
        texture->levels = 1;
        texture->filter = (4u << 16) | ((c->nearest ? 1u : 2u) << 24);
        make_quad(quad, 0, 0, SIZE, SIZE, 0, 0xFFFFFFFFu);
        memset(corners, 0, sizeof corners);
        for (i = 0; i < 6; ++i) {
            float *tc = corners[i].tc[c->stage];
            tc[0] = (quad[i].x * c->step + c->move) * c->q;
            tc[1] = (quad[i].y * c->step + c->move / 2) * c->q;
            tc[2] = SHADOW_FAR * c->q;
            tc[3] = c->q;
            corners[i].x = inputs[i * 8] = quad[i].x;
            corners[i].y = inputs[i * 8 + 1] = quad[i].y;
            corners[i].rhw = inputs[i * 8 + 3] = 1.0f;
            inputs[i * 8 + 2] = 0.0f;
            for (k = 0; k < 4; ++k)
                inputs[i * 8 + 4 + k] = tc[k];
        }
        program[1][3] = (0xFu << 12) | (1u << 11) | ((9u + c->stage) << 3) | 1u;   /* oT0.. */
        memset(&vsh, 0, sizeof vsh);
        vsh.xb = extended;
        vsh.program = program;
        vsh.ninstr = 2;
        vsh.consts = constants;
        vsh.inputs = inputs;
        vsh.input_mask = (1u << 0) | (1u << 3);
        vsh.ninputs = 2;
        vsh.nverts = vsh.nindices = 6;
        vsh.indices = order;
        vsh.aa[0] = vsh.aa[1] = 1.0f;
        for (path = 0; path < 2; ++path) {
            bruteforce_vulkan_test_clear(&surface, &pass, 0xF0, 0xFF204060u, 0);
            if (path)
                CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh),
                      "read a shadow map from a vertex program");
            else
                bruteforce_vulkan_test_xdraw(&surface, &extended);
            CHECK(bruteforce_vulkan_test_readback(color_va), "read back a shadow");
            for (i = 0; i < SIZE * SIZE; ++i) {
                const float lit = 255 * shadow_case_pixel(c, scale, (int)(i % SIZE),
                                                          (int)(i / SIZE));
                for (k = 0; k < 32; k += 8)
                    if (fabsf((float)((pixels[i] >> k) & 255) - lit) > 2.0f) {
                        fprintf(stderr, "shadow map round %u path %u pixel %u,%u:"
                                        " %08X, expected %.1f\n", round, path,
                                i % SIZE, i / SIZE, pixels[i], lit);
                        CHECK(0, "a shadow map darkens what the drawn caster hides");
                    }
            }
        }
    }
    for (i = 0; i < 4; ++i)
        nv2a_pb_exec_method(0, 0x1B04 + i * 0x40, 0);
    nv2a_pb_exec_method(0, 0x1E6C, 0);
    nv2a_pb_exec_method(0, 0x0208, 0);
    nv2a_pb_exec_method(0, 0x020C, 0);
    CHECK(xbox_ContiguousFree(map_va), "free the shadow map");
    return 1;
}

/*
 * Polygon offset on a wall that slopes 1000 depth steps per pixel in x and 300
 * in y (10 and 3 in Z16). Either the mark drawn on it is moved nearer, or the
 * wall itself is moved back, as a shadow map's caster. `past` is how far the
 * mark is behind the wall: a little less than the offset shows, a little more
 * does not. For batches transformed on the CPU and by a vertex program.
 */
static int run_polygon_offset_test(void)
{
    enum { SIZE = 16 };
    static const struct {
        int z16, wall, mark;
        float factor, bias, past;
        int shows;
    } cases[] = {
        { 0, 0, 1, -1.0f, -20.0f, 1012.0f, 1 }, { 0, 0, 1, -1.0f, -20.0f, 1028.0f, 0 },
        { 0, 1, 0, 2.0f, 20.0f, 2012.0f, 1 },   { 0, 1, 0, 2.0f, 20.0f, 2028.0f, 0 },
        { 0, 0, 0, -1.0f, -20.0f, 8.0f, 0 },    { 0, 0, 0, -1.0f, -20.0f, -8.0f, 1 },
        { 1, 0, 1, -1.0f, -20.0f, 27.0f, 1 },   { 1, 0, 1, -1.0f, -20.0f, 33.0f, 0 },
    };
    static const float corners[4][2] = { { 0, 0 }, { SIZE, 0 }, { SIZE, SIZE }, { 0, SIZE } };
    static const uint32_t order[6] = { 0, 1, 2, 0, 2, 3 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x3A0000;
    const uint32_t depth_va = XBOX_CONTIG_BASE + 0x3A1000;
    uint32_t *pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    static float constants[192][4];
    Nv2aRenderState state = default_state();
    Nv2aSurface surface;
    Nv2aXVertex quad[6];
    Nv2aXBatch batch;
    Nv2aXVsBatch vsh;
    float inputs[4 * 8];
    unsigned c, form, pass, i;

    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIZE;
    surface.pitch = SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    set_clear_rect(0, 0, SIZE, SIZE);
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    memset(&vsh, 0, sizeof vsh);
    vsh.xb.state = &state;
    vsh.program = position_and_color;
    vsh.ninstr = 2;
    vsh.consts = constants;
    vsh.inputs = inputs;
    vsh.input_mask = (1u << 0) | (1u << 3);
    vsh.ninputs = 2;
    vsh.nverts = 4;
    vsh.indices = order;
    vsh.nindices = 6;
    vsh.aa[0] = vsh.aa[1] = 1.0f;
    state.zeta_va = depth_va;
    state.depth_test_enable = 1;
    state.depth_write = 1;
    nv2a_pb_exec_method(0, 0x0330, 1);       /* points and lines: not these */
    nv2a_pb_exec_method(0, 0x0334, 1);
    for (c = 0; c < sizeof cases / sizeof cases[0]; ++c)
        for (form = 0; form < 2; ++form) {
            const float dx = cases[c].z16 ? 10.0f : 1000.0f, dy = dx * 0.3f;
            union { float value; uint32_t bits; } factor, bias;

            factor.value = cases[c].factor;
            bias.value = cases[c].bias;
            nv2a_pb_exec_method(0, 0x0208, cases[c].z16 ? 0x118 : 0x128);
            nv2a_pb_exec_method(0, 0x0384, factor.bits);
            nv2a_pb_exec_method(0, 0x0388, bias.bits);
            state.depth_func = 0x201;
            bruteforce_vulkan_test_clear(&surface, &state, 0xF3, 0xFF000000,
                                         cases[c].z16 ? 0xFFFF : 0xFFFFFF00);
            for (pass = 0; pass < 2; ++pass) {
                float corner[4][4], shade = pass ? 1.0f : 0.0f;

                for (i = 0; i < 4; ++i) {
                    corner[i][0] = corners[i][0];
                    corner[i][1] = corners[i][1];
                    corner[i][2] = (cases[c].z16 ? 20000.0f : 4000000.0f)
                                 + dx * corners[i][0] + dy * corners[i][1]
                                 + (pass ? cases[c].past : 0.0f);
                    corner[i][3] = 1.0f;
                    memcpy(&inputs[i * 8], corner[i], sizeof corner[i]);
                    inputs[i * 8 + 4] = inputs[i * 8 + 5] = shade;
                    inputs[i * 8 + 6] = inputs[i * 8 + 7] = 1.0f;
                }
                memset(quad, 0, sizeof quad);
                for (i = 0; i < 6; ++i) {
                    memcpy(&quad[i], corner[order[i]], sizeof corner[0]);
                    quad[i].d0[0] = quad[i].d0[1] = shade;
                    quad[i].d0[2] = quad[i].d0[3] = 1.0f;
                }
                nv2a_pb_exec_method(0, 0x0338, pass ? cases[c].mark : cases[c].wall);
                if (form)
                    CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh),
                          "draw an offset vertex-program quad");
                else
                    bruteforce_vulkan_test_xdraw(&surface, &batch);
            }
            CHECK(bruteforce_vulkan_test_readback(color_va), "read back a polygon offset");
            for (i = 0; i < SIZE * SIZE; ++i)
                if (pixels[i] != (cases[c].shows ? 0xFFFFFFFFu : 0xFF0000FFu)) {
                    fprintf(stderr, "polygon offset case %u, form %u: pixel %u is %08X\n",
                            c, form, i, pixels[i]);
                    CHECK(0, "polygon offset moves filled triangles as the CPU renderer does");
                }
        }
    nv2a_pb_exec_method(0, 0x0330, 0);
    nv2a_pb_exec_method(0, 0x0334, 0);
    nv2a_pb_exec_method(0, 0x0338, 0);
    nv2a_pb_exec_method(0, 0x0208, 0);
    return 1;
}

static int run_scaled_render_test(void)
{
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x70000;
    const uint32_t target_va = XBOX_CONTIG_BASE + 0x71000;
    const uint32_t depth_va = XBOX_CONTIG_BASE + 0x72000;
    Nv2aSurface surface;
    Nv2aSurface target;
    Nv2aRenderState state = default_state();
    Nv2aVertex quad[6];
    Nv2aTexture texture;
    Nv2aBatch batch;
    uint32_t *pixels =
        (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint32_t *target_pixels =
        (uint32_t *)((uintptr_t)target_va + xbox_GetMemoryOffset());
    uint32_t red;
    uint64_t draws_before, draws_after, max_batch_operations;
    unsigned i;
    unsigned x;
    unsigned y;

    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = SCALED_SIZE;
    surface.height = SCALED_SIZE;
    surface.pitch = SCALED_SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    target = surface;
    target.color_va = target_va;
    memset(pixels, 0, SCALED_SIZE * SCALED_SIZE * 4);
    memset(target_pixels, 0, SCALED_SIZE * SCALED_SIZE * 4);
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    set_clear_rect(0, 0, 0x1000, 0x1000);

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF336699, 0);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back scaled full clear");
    for (i = 0; i < SCALED_SIZE * SCALED_SIZE; ++i)
        CHECK(pixels[i] == 0xFF336699, "scaled full clear is exact");

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0.0f, 0.0f, 4.0f, 8.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back scaled half-surface quad");
    CHECK(scaled_pixels_match(pixels, 4, SCALED_RED, SCALED_BLACK),
          "scaled draw resolves to the exact logical picture");

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0.0f, 0.0f, 0.5f, 8.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back a half-guest-pixel quad");
    red = (pixels[0] >> 16) & 0xFFu;
    CHECK(red >= 0x70u && red <= 0x90u && (pixels[0] & 0xFFFFu) == 0 &&
          pixels[1] == SCALED_BLACK,
          "half-guest-pixel coverage proves physical-resolution rendering");

    for (y = 0; y < SCALED_SIZE; ++y)
        for (x = 0; x < SCALED_SIZE; ++x)
            pixels[y * SCALED_SIZE + x] = x < 4 ? SCALED_BLUE : SCALED_GREEN;
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "detect a CPU-written scaled surface");
    make_quad(quad, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back a draw over a seeded scaled surface");
    CHECK(pixels[0] == SCALED_RED, "draw over the seeded surface is kept");
    CHECK(pixels[1] == SCALED_BLUE && pixels[4 * SCALED_SIZE + 2] == SCALED_BLUE &&
          pixels[6 * SCALED_SIZE + 1] == SCALED_BLUE,
          "guest pixels seed the physical image away from color edges");
    CHECK(pixels[4 * SCALED_SIZE + 6] == SCALED_GREEN &&
          pixels[7 * SCALED_SIZE + 7] == SCALED_GREEN,
          "guest pixels seed the second color region");

    /* Seeding takes a descriptor set besides the draws' own, so this batch
     * needs more sets than it has operations. The title does this in the first
     * frame it draws after a movie. */
    for (i = 0; i < SCALED_SIZE * SCALED_SIZE; ++i)
        pixels[i] = SCALED_BLUE;
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "detect a second CPU-written scaled surface");
    bruteforce_vulkan_test_submission_stats(&draws_before, NULL, NULL);
    for (i = 0; i < 300; ++i)
        bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back full batches over a seeded scaled surface");
    bruteforce_vulkan_test_submission_stats(&draws_after, NULL,
                                            &max_batch_operations);
    CHECK(draws_after - draws_before == 300 && max_batch_operations <= 128,
          "full batches over a seeded surface submit every draw");
    CHECK(pixels[0] == SCALED_RED && pixels[2 * SCALED_SIZE + 2] == SCALED_BLUE,
          "full batches keep the seeded picture and the draws");

    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    nv2a_window_clip_write(&surface.window_clip, 0, 0, 0x00010000);
    nv2a_window_clip_write(&surface.window_clip, 1, 0, 0x00010000);
    surface.window_clip_enabled = 1;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0.0f, 0.0f, 8.0f, 8.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back scaled window clip");
    surface.window_clip_enabled = 0;
    memset(&surface.window_clip, 0, sizeof surface.window_clip);
    for (y = 0; y < SCALED_SIZE; ++y)
        for (x = 0; x < SCALED_SIZE; ++x)
            CHECK(pixels[y * SCALED_SIZE + x] ==
                      (x < 2 && y < 2 ? SCALED_RED : SCALED_BLACK),
                  "window clip bounds scale to whole physical pixels");

    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
    make_quad(quad, 0.0f, 0.0f, 8.0f, 8.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
    CHECK(bruteforce_vulkan_test_zpass_count() == 64,
          "scaled visibility counts guest pixels, not physical pixels");
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
    make_quad(quad, 0.0f, 0.0f, 4.0f, 8.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
    CHECK(bruteforce_vulkan_test_zpass_count() == 32,
          "scaled visibility normalizes partial coverage");
    bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);

    state.zeta_va = depth_va;
    state.depth_test_enable = 1;
    state.depth_write = 1;
    state.depth_func = 0x201;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF1, SCALED_BLACK,
                                 0xFFFFFF00);
    make_quad(quad, 0.0f, 0.0f, 8.0f, 8.0f, 16777215.0f * 0.25f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    make_quad(quad, 0.0f, 0.0f, 8.0f, 8.0f, 16777215.0f * 0.75f, SCALED_GREEN);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back scaled depth test");
    for (i = 0; i < SCALED_SIZE * SCALED_SIZE; ++i)
        CHECK(pixels[i] == SCALED_RED,
              "physical depth buffer rejects the far quad");
    state = default_state();

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0.0f, 0.0f, 4.0f, 8.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    memset(&texture, 0, sizeof texture);
    texture.offset = color_va;
    texture.width = texture.height = SCALED_SIZE;
    texture.pitch = SCALED_SIZE * 4;
    texture.color = 0x12;
    texture.addr_u = texture.addr_v = 3;
    texture.levels = 1;
    texture.filter = (1u << 16) | (1u << 24);
    CHECK(bruteforce_vulkan_test_texture_aliases_surface(&texture),
          "scaled render-target texture alias is detected");
    batch.texture = &texture;
    bruteforce_vulkan_test_clear(&target, &state, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0.0f, 0.0f, 8.0f, 8.0f, 0.0f, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&target, &batch);
    CHECK(bruteforce_vulkan_test_readback(target_va),
          "read back scaled full-surface alias");
    CHECK(scaled_pixels_match(target_pixels, 4, SCALED_RED, SCALED_BLACK),
          "full-surface alias samples the physical image in guest texels");

    texture.offset = color_va + 2 * 4;
    texture.width = texture.height = 4;
    bruteforce_vulkan_test_clear(&target, &state, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&target, &batch);
    CHECK(bruteforce_vulkan_test_readback(target_va),
          "read back scaled subregion alias");
    for (y = 0; y < 4; ++y)
        for (x = 0; x < 4; ++x)
            CHECK(target_pixels[y * SCALED_SIZE + x] ==
                      (x < 2 ? SCALED_RED : SCALED_BLACK),
                  "subregion alias copies the matching physical region");
    CHECK(target_pixels[5 * SCALED_SIZE + 5] == SCALED_BLACK,
          "subregion alias leaves the uncovered target unchanged");
    batch.texture = NULL;

    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, SCALED_BLACK, 0);
    set_clear_rect(2, 2, 6, 6);
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, SCALED_GREEN, 0);
    set_clear_rect(0, 0, 0x1000, 0x1000);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back scaled clear rectangle");
    for (y = 0; y < SCALED_SIZE; ++y)
        for (x = 0; x < SCALED_SIZE; ++x)
            CHECK(pixels[y * SCALED_SIZE + x] ==
                      (x >= 2 && x < 6 && y >= 2 && y < 6
                           ? SCALED_GREEN : SCALED_BLACK),
                  "clear rectangle scales to whole physical pixels");
    return 1;
}

static int block_is(const uint32_t *pixels, unsigned stride, unsigned x0, unsigned y0,
                    unsigned x1, unsigned y1, uint32_t expected)
{
    unsigned x, y;
    for (y = y0; y < y1; ++y)
        for (x = x0; x < x1; ++x)
            if (pixels[y * stride + x] != expected) {
                fprintf(stderr, "pixel %u,%u is %08X, not %08X\n", x, y,
                        pixels[y * stride + x], expected);
                return 0;
            }
    return 1;
}

/*
 * The title binds one address with several sizes and formats: zooming draws a
 * smaller picture with the scene's depth buffer. None of these may stop the
 * game. `scaled` leaves out the pixels a resampled seed blends at an edge.
 */
static int run_layout_change_test(int scaled)
{
    const uint32_t scene_va = XBOX_CONTIG_BASE + 0x80000;
    const uint32_t small_va = XBOX_CONTIG_BASE + 0x81000;
    const uint32_t large_va = XBOX_CONTIG_BASE + 0x82000;
    const uint32_t depth_va = XBOX_CONTIG_BASE + 0x83000;
    const uint32_t grown_va = XBOX_CONTIG_BASE + 0x84000;
    const uint32_t shared_va = XBOX_CONTIG_BASE + 0x85000;
    const uint32_t target_va = XBOX_CONTIG_BASE + 0x86000;
    const uint32_t scale = scaled ? 2 : 1;
    const uint32_t edge = scaled ? 1 : 0;
    const float near_z = 16777215.0f * 0.25f, far_z = 16777215.0f * 0.75f;
    Nv2aSurface scene, small, large, grown, shared, target;
    Nv2aRenderState flat = default_state(), state = default_state();
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    Nv2aXVertex xquad[6];
    Nv2aXBatch xbatch;
    Nv2aCombiner combiner;
    Nv2aTexture texture;
    uint32_t width, height, freed_va, x, y;
    uint32_t *pixels;
    uint16_t *halves;

#define PIXELS(va) ((uint32_t *)((uintptr_t)(va) + xbox_GetMemoryOffset()))
    memset(PIXELS(scene_va), 0, 0x7000);
    memset(&scene, 0, sizeof scene);
    scene.color_va = scene_va;
    scene.width = scene.height = 8;
    scene.pitch = 32;
    scene.bytes_per_pixel = 4;
    scene.aa_sx = scene.aa_sy = 1;
    small = large = grown = shared = target = scene;
    small.color_va = small_va;
    small.width = small.height = 4;
    small.pitch = 16;
    large.color_va = large_va;
    large.width = 4;
    large.height = 12;
    large.pitch = 16;
    grown.color_va = grown_va;
    grown.height = 4;
    shared.color_va = shared_va;
    target.color_va = target_va;
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    state.zeta_va = depth_va;
    state.depth_test_enable = state.depth_write = 1;
    state.depth_func = 0x201;
    set_clear_rect(0, 0, 0x1000, 0x1000);

    /* A smaller picture uses the corner of the scene's depth buffer. */
    bruteforce_vulkan_test_clear(&scene, &state, 0xF1, SCALED_BLACK, 0xFFFFFF00);
    make_quad(quad, 0, 0, 8, 8, near_z, SCALED_RED);
    bruteforce_vulkan_test_draw(&scene, &batch);
    bruteforce_vulkan_test_clear(&small, &state, 0xF1, SCALED_BLACK, 0xFFFFFF00);
    make_quad(quad, 0, 0, 4, 4, far_z, SCALED_BLUE);
    bruteforce_vulkan_test_draw(&small, &batch);
    CHECK(bruteforce_vulkan_test_readback(small_va) &&
          block_is(PIXELS(small_va), 4, 0, 0, 4, 4, SCALED_BLUE),
          "a smaller picture draws with the scene's depth buffer");
    CHECK(bruteforce_vulkan_test_depth_size(depth_va, &width, &height) &&
          width == 8 * scale && height == 8 * scale,
          "the smaller picture leaves the depth buffer's size alone");
    make_quad(quad, 0, 0, 8, 8, far_z, SCALED_GREEN);
    bruteforce_vulkan_test_draw(&scene, &batch);
    CHECK(bruteforce_vulkan_test_readback(scene_va) &&
          block_is(PIXELS(scene_va), 8, 4, 0, 8, 8, SCALED_RED) &&
          block_is(PIXELS(scene_va), 8, 0, 4, 4, 8, SCALED_RED) &&
          block_is(PIXELS(scene_va), 8, 0, 0, 4, 4, SCALED_RED),
          "the scene's depth stays outside the corner the smaller picture used");

    /* A taller picture enlarges it in the one direction it needs. */
    make_quad(quad, 0, 0, 4, 12, far_z, SCALED_BLUE);
    bruteforce_vulkan_test_clear(&large, &state, 0xF1, SCALED_BLACK, 0xFFFFFF00);
    bruteforce_vulkan_test_draw(&large, &batch);
    CHECK(bruteforce_vulkan_test_readback(large_va) &&
          block_is(PIXELS(large_va), 4, 0, 0, 4, 12, SCALED_BLUE) &&
          bruteforce_vulkan_test_depth_size(depth_va, &width, &height) &&
          width == 8 * scale && height == 12 * scale,
          "a taller picture enlarges the shared depth buffer");
    bruteforce_vulkan_test_clear(&scene, &state, 0xF1, SCALED_BLACK, 0xFFFFFF00);
    make_quad(quad, 0, 0, 8, 8, near_z, SCALED_RED);
    bruteforce_vulkan_test_draw(&scene, &batch);

    /* 16-bit depth at the same address does not disturb the 24-bit buffer. */
    nv2a_pb_exec_method(0, 0x0208, 0x118);
    bruteforce_vulkan_test_clear(&small, &state, 0xF1, SCALED_BLACK, 0xFFFF);
    make_quad(quad, 0, 0, 4, 4, 65535.0f * 0.5f, SCALED_GREEN);
    bruteforce_vulkan_test_draw(&small, &batch);
    make_quad(quad, 0, 0, 4, 4, 65535.0f * 0.75f, SCALED_BLUE);
    bruteforce_vulkan_test_draw(&small, &batch);
    nv2a_pb_exec_method(0, 0x0208, 0x128);
    CHECK(bruteforce_vulkan_test_readback(small_va) &&
          block_is(PIXELS(small_va), 4, 0, 0, 4, 4, SCALED_GREEN),
          "16-bit depth works at the address of a 24-bit depth buffer");
    make_quad(quad, 0, 0, 8, 8, far_z, SCALED_GREEN);
    bruteforce_vulkan_test_draw(&scene, &batch);
    CHECK(bruteforce_vulkan_test_readback(scene_va) &&
          block_is(PIXELS(scene_va), 8, 0, 0, 8, 8, SCALED_RED),
          "the 24-bit depth is still there");

    /* A color buffer that becomes taller keeps its picture at full resolution. */
    batch.state = &flat;
    for (x = 0; x < 64; ++x)
        PIXELS(grown_va)[x] = SCALED_BLUE;
    bruteforce_vulkan_test_clear(&grown, &flat, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0, 0, 0.5f, 4, 0, SCALED_RED);
    bruteforce_vulkan_test_draw(&grown, &batch);
    make_quad(quad, 4, 0, 8, 4, 0, SCALED_GREEN);
    bruteforce_vulkan_test_draw(&grown, &batch);
    grown.height = 8;
    make_quad(quad, 0, 7, 4, 8, 0, SCALED_RED);
    bruteforce_vulkan_test_draw(&grown, &batch);
    pixels = PIXELS(grown_va);
    CHECK(bruteforce_vulkan_test_readback(grown_va) &&
          bruteforce_vulkan_test_surface_size(grown_va, &width, &height) &&
          width == 8 * scale && height == 8 * scale &&
          block_is(pixels, 8, 4, 0, 8, 4, SCALED_GREEN) &&
          block_is(pixels, 8, 1, 0, 4, 4, SCALED_BLACK) &&
          block_is(pixels, 8, 0, 4 + edge, 8, 7, SCALED_BLUE) &&
          block_is(pixels, 8, 0, 7, 4, 8, SCALED_RED),
          "a taller use keeps the picture and takes the new rows from guest memory");
    if (scaled)
        CHECK(((pixels[0] >> 16) & 0xFF) >= 0x70 && ((pixels[0] >> 16) & 0xFF) <= 0x90,
              "the kept picture keeps its half guest pixel");
    grown.height = 4;
    bruteforce_vulkan_test_clear(&grown, &flat, 0xF0, SCALED_RED, 0);
    CHECK(bruteforce_vulkan_test_readback(grown_va) &&
          bruteforce_vulkan_test_surface_size(grown_va, &width, &height) &&
          height == 8 * scale && block_is(pixels, 8, 0, 0, 8, 4, SCALED_RED) &&
          block_is(pixels, 8, 0, 4 + edge, 8, 7, SCALED_BLUE),
          "a shorter use clears its own rows only");

    /* Another pitch reads the same bytes: rows 0 and 1 of the old picture are
     * columns of the new one, as on the console. */
    pixels = PIXELS(shared_va);
    bruteforce_vulkan_test_clear(&shared, &flat, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0, 0, 4, 8, 0, SCALED_GREEN);
    bruteforce_vulkan_test_draw(&shared, &batch);
    shared.width = 16;
    shared.height = 4;
    shared.pitch = 64;
    make_quad(quad, 0, 2, 16, 4, 0, SCALED_RED);
    bruteforce_vulkan_test_draw(&shared, &batch);
    CHECK(block_is(pixels, 16, 0, 0, 16, 4, SCALED_BLACK),
          "a layout change does not write guest memory");
    CHECK(bruteforce_vulkan_test_readback(shared_va) &&
          block_is(pixels, 16, 0, 0, 4 - edge, 2 - edge, SCALED_GREEN) &&
          block_is(pixels, 16, 4 + edge, 0, 8 - edge, 2 - edge, SCALED_BLACK) &&
          block_is(pixels, 16, 8 + edge, 0, 12 - edge, 2 - edge, SCALED_GREEN) &&
          block_is(pixels, 16, 0, 2, 16, 4, SCALED_RED),
          "another pitch reads the drawn picture's bytes");

    /* What the CPU writes after the last draw wins over the drawn picture. */
    for (x = 0; x < 64; ++x)
        pixels[x] = x < 32 ? 0x07E0F800u : 0x001F001Fu;
    shared.width = 32;
    shared.height = 4;
    shared.bytes_per_pixel = 2;
    make_quad(quad, 0, 3, 32, 4, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&shared, &batch);
    halves = (uint16_t *)pixels;
    CHECK(bruteforce_vulkan_test_readback(shared_va), "read back a 16-bit use");
    for (x = 0; !scaled && x < 128; ++x)
        CHECK(halves[x] == (x >= 96 ? 0xFFFF : x >= 64 ? 0x001F : x & 1 ? 0x07E0 : 0xF800),
              "a 16-bit use starts from what the CPU wrote");
    CHECK(halves[96] == 0xFFFF, "a 16-bit use is drawn on");

    /* A texture that covers a drawn picture in a layout no view can show. */
    memset(&texture, 0, sizeof texture);
    texture.offset = scene_va;
    texture.width = 4;
    texture.height = 3;                             /* rows 0, 2 and 4 of the picture */
    texture.pitch = 64;
    texture.color = 0x12;
    texture.addr_u = texture.addr_v = 3;
    texture.levels = 1;
    texture.filter = (1u << 16) | (1u << 24);
    bruteforce_vulkan_test_clear(&scene, &flat, 0xF0, SCALED_BLACK, 0);
    for (y = 0; y < 8; y += 2) {
        make_quad(quad, 0, (float)y, 8, (float)y + 1, 0, SCALED_GREEN);
        bruteforce_vulkan_test_draw(&scene, &batch);
    }
    CHECK(!bruteforce_vulkan_test_texture_aliases_surface(&texture),
          "every second row is not a view of the picture");
    bruteforce_vulkan_test_clear(&target, &flat, 0xF0, SCALED_BLACK, 0);
    batch.texture = &texture;
    make_quad(quad, 0, 0, 4, 4, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&target, &batch);
    CHECK(bruteforce_vulkan_test_readback(target_va) &&
          block_is(PIXELS(target_va), 8, 0, 0, 4, 4, SCALED_GREEN) &&
          block_is(PIXELS(scene_va), 8, 0, 1, 8, 2, SCALED_BLACK),
          "the texture shows the drawn picture's bytes");
    CHECK(block_is(PIXELS(scene_va), 8, 0, 4, 8, 5, SCALED_GREEN) &&
          block_is(PIXELS(scene_va), 8, 0, 6, 8, 7, SCALED_BLACK),
          "only the bytes the texture covers are stored");
    bruteforce_vulkan_test_clear(&target, &flat, 0xF0, SCALED_BLACK, 0);
    bruteforce_vulkan_test_draw(&target, &batch);
    CHECK(bruteforce_vulkan_test_readback(target_va) &&
          block_is(PIXELS(target_va), 8, 0, 0, 4, 4, SCALED_GREEN),
          "the stored picture is read again");
    batch.texture = NULL;
    CHECK(bruteforce_vulkan_test_readback(scene_va) &&
          block_is(PIXELS(scene_va), 8, 0, 6, 8, 7, SCALED_GREEN),
          "the drawn picture is still whole");

    /* Two textures of one draw over different parts of one picture. */
    make_quad(quad, 0, 0, 8, 2, 0, 0xFFFF00FFu);
    bruteforce_vulkan_test_draw(&scene, &batch);
    make_quad(quad, 0, 4, 8, 6, 0, 0xFFFFFF00u);
    bruteforce_vulkan_test_draw(&scene, &batch);
    memset(xquad, 0, sizeof xquad);
    for (x = 0; x < 6; ++x) {
        xquad[x].x = x == 1 || x == 3 || x == 4 ? 4.0f : 0.0f;
        xquad[x].y = x == 2 || x == 4 || x == 5 ? 4.0f : 0.0f;
        xquad[x].rhw = 1.0f;
        for (y = 0; y < 4; ++y)
            xquad[x].d0[y] = xquad[x].tc[y][3] = 1.0f;
    }
    memset(&combiner, 0, sizeof combiner);
    combiner.control = 1;
    combiner.stage_program = 1u | (1u << 5);
    combiner.color_icw[0] = 0x08u << 24 | 0x09u << 16;
    combiner.alpha_icw[0] = 0x18u << 24 | 0x19u << 16;
    combiner.color_ocw[0] = combiner.alpha_ocw[0] = 0x0Cu << 4;
    memset(&xbatch, 0, sizeof xbatch);
    xbatch.vertices = xquad;
    xbatch.count = 6;
    xbatch.state = &flat;
    xbatch.rc = &combiner;
    xbatch.tex_valid[0] = xbatch.tex_valid[1] = 1;
    xbatch.tex_normalized[0] = xbatch.tex_normalized[1] = 1;
    xbatch.tex[0] = texture;
    xbatch.tex[0].height = 1;
    xbatch.tex[1] = xbatch.tex[0];
    xbatch.tex[1].offset += 4 * 32;
    bruteforce_vulkan_test_clear(&target, &flat, 0xF0, SCALED_BLACK, 0);
    bruteforce_vulkan_test_xdraw(&target, &xbatch);
    CHECK(bruteforce_vulkan_test_readback(target_va) &&
          block_is(PIXELS(target_va), 8, 0, 0, 4, 4, SCALED_RED),
          "two textures over one picture each show their part");
    make_quad(quad, 0, 0, 8, 8, 0, SCALED_RED);
    bruteforce_vulkan_test_draw(&scene, &batch);
    for (x = 0; x < 64; ++x)
        PIXELS(scene_va)[x] = SCALED_BLUE;
    batch.texture = &texture;
    make_quad(quad, 0, 0, 4, 4, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&target, &batch);
    CHECK(bruteforce_vulkan_test_readback(target_va) &&
          block_is(PIXELS(target_va), 8, 0, 0, 4, 4, SCALED_BLUE) &&
          block_is(PIXELS(scene_va), 8, 0, 0, 8, 8, SCALED_BLUE),
          "a texture the CPU wrote over a drawn picture is read, not overwritten");
    batch.texture = NULL;

    /* Freed memory comes back as something else: the old picture is gone. */
    freed_va = xbox_ContiguousAlloc(4096, 4096);
    CHECK(freed_va != 0, "allocate a color buffer to free");
    scene.color_va = freed_va;
    bruteforce_vulkan_test_clear(&scene, &flat, 0x70, SCALED_RED, 0);
    make_quad(quad, 0, 0, 8, 8, 0, SCALED_RED);
    bruteforce_vulkan_test_draw(&scene, &batch);
    CHECK(xbox_ContiguousFree(freed_va), "free a drawn color buffer");
    CHECK(xbox_ContiguousAlloc(4096, 4096) == freed_va, "its address is given out again");
    for (x = 0; x < 64; ++x)
        PIXELS(freed_va)[x] = SCALED_GREEN;
    texture.offset = freed_va;
    batch.texture = &texture;
    make_quad(quad, 0, 0, 4, 4, 0, 0xFFFFFFFFu);
    bruteforce_vulkan_test_draw(&target, &batch);
    CHECK(bruteforce_vulkan_test_readback(target_va) &&
          block_is(PIXELS(target_va), 8, 0, 0, 4, 4, SCALED_GREEN),
          "a texture in freed and reused memory is not the old picture");
    batch.texture = NULL;
    bruteforce_vulkan_test_flip();
    make_quad(quad, 0, 6, 8, 8, 0, SCALED_BLUE);
    bruteforce_vulkan_test_draw(&scene, &batch);
    CHECK(bruteforce_vulkan_test_readback(freed_va) &&
          block_is(PIXELS(freed_va), 8, 0, 0, 8, 6 - edge, SCALED_GREEN) &&
          block_is(PIXELS(freed_va), 8, 0, 6, 8, 8, SCALED_BLUE),
          "a color buffer in reused memory starts from what is there");
    CHECK(xbox_ContiguousFree(freed_va), "free the reused color buffer");
    nv2a_pb_exec_method(0, 0x0208, 0);
#undef PIXELS
    return 1;
}

static int run_scaled_tests(const char *xbe_path)
{
    BruteforceRendererStartupResult result;
    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "1") == 0 &&
          _putenv_s("RECOMP_PRESENT_VSYNC", "1") == 0 &&
          _putenv_s("RECOMP_PRESENT_FILTER", "point") == 0,
          "enable native presentation for the scaled fixture");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE) {
        fprintf(stderr, "SKIP: Vulkan unavailable at %s: %s\n",
                result.stage, result.reason);
        xbox_MemoryLayoutShutdown();
        return 77;
    }
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(run_scaled_render_test(), "run scaled Vulkan rendering fixture");
    CHECK(run_polygon_offset_test(), "offset scaled polygons");
    CHECK(run_depth_only_clear_test(), "clear depth alone");
    CHECK(run_depth_as_color_test(1), "read scaled depth as color");
    CHECK(run_shadow_map_test(2), "read a scaled shadow map");
    CHECK(run_layout_change_test(1), "run scaled surface layout changes");
    CHECK(run_presentation_test(),
          "run Vulkan presentation fixture with physical sources");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "scaled Vulkan rendering reported no validation errors");
    bruteforce_vulkan_shutdown();
    CHECK(run_repeated_present_fixture(), "repeat scaled Vulkan frames");
    xbox_MemoryLayoutShutdown();
    puts("Vulkan scaled clear/draw/readback/presentation: ok");
    return 1;
}

/*
 * With a 960-line window, RECOMP_GPU_SCALE_RATIO=2, RECOMP_GPU_SCALE_STEPS=1,1.5
 * and two flips a step: the sizes change only while the gate file exists, and
 * the GPU's picture survives each change.
 */
static int run_scale_steps_test(uint32_t color_va)
{
    static const float expected[] = {2.0f, 2.0f, 4.0f / 3.0f, 4.0f / 3.0f, 2.0f};
    const uint32_t *pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    const char *gate = getenv("RECOMP_GPU_SCALE_STEP_GATE");
    uint32_t width, height;
    unsigned i, epoch;
    FILE *f;

    CHECK(gate && *gate, "the parent names the step gate");
    CHECK(probe_mip_level(0xFF00FF00u, "before the steps"), "draw a picture for the steps");
    epoch = gpu_scale_epoch();
    CHECK(bruteforce_vulkan_test_flip_readback(color_va) && gpu_scale_value() == 1.0f &&
          gpu_scale_epoch() == epoch, "nothing changes before the gate appears");
    f = fopen(gate, "w");
    CHECK(f && fclose(f) == 0, "create the step gate");
    for (i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        CHECK(bruteforce_vulkan_test_flip_readback(color_va) &&
              fabsf(gpu_scale_value() - expected[i]) < 0.001f, "each step has its scale");
        CHECK(pixels[0] == 0xFF00FF00u && pixels[63] == 0xFF00FF00u,
              "the picture survives the step");
    }
    CHECK(bruteforce_vulkan_test_surface_size(color_va, &width, &height) &&
          width == 16 && height == 16, "a step resizes the surface");
    CHECK(remove(gate) == 0 && bruteforce_vulkan_test_flip_readback(color_va) &&
          gpu_scale_value() == 1.0f && gpu_scale_ratio() == 2.0f &&
          gpu_scale_epoch() == epoch + 4, "the configured ratio returns with the gate gone");
    CHECK(probe_mip_level(0xFF00FF00u, "after the steps"), "rendering continues");
    return 1;
}

/* A flip takes the scale and the bias from the presenter's window. */
static int run_ratio_window_test(void)
{
    static const char class_name[] = "BruteForceVulkanRatioFixture";
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x78000;
    WNDCLASSA window_class;
    HWND window;
    memset(&window_class, 0, sizeof window_class);
    window_class.lpfnWndProc = vulkan_present_window_proc;
    window_class.hInstance = GetModuleHandleA(NULL);
    window_class.lpszClassName = class_name;
    CHECK(RegisterClassA(&window_class) != 0, "register the ratio window");
    window = CreateWindowExA(WS_EX_TOOLWINDOW, class_name, "Vulkan ratio fixture",
                             WS_POPUP, 0, 0, 1600, 960, NULL, NULL,
                             window_class.hInstance, NULL);
    CHECK(window != NULL, "create the ratio window");
    CHECK(recomp_present_provider_initialize(window, 640, 480) == 1,
          "initialize the presenter for the ratio fixture");
    CHECK(bruteforce_vulkan_test_flip_readback(color_va) && gpu_scale_value() == 1.0f,
          "a 960-line window is rendered at 480 lines");
    CHECK(probe_mip_level(0xFF00FF00u, "960-line window at ratio 2"),
          "the live window sets the bias");
    CHECK(SetWindowPos(window, NULL, 0, 0, 800, 480,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) &&
          bruteforce_vulkan_test_flip_readback(color_va) && gpu_scale_value() == 1.0f,
          "a 480-line window is still rendered at 480 lines");
    CHECK(probe_mip_level(0xFF0000FFu, "480-line window at ratio 2"),
          "the bias goes when the picture is no longer enlarged");
    CHECK(SetWindowPos(window, NULL, 0, 0, 1600, 960,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) &&
          bruteforce_vulkan_test_flip_readback(color_va) &&
          run_scale_steps_test(color_va), "step through render sizes at one window size");
    recomp_present_provider_shutdown();
    CHECK(!recomp_present_provider_active(), "shut down the ratio fixture");
    DestroyWindow(window);
    UnregisterClassA(class_name, window_class.hInstance);
    return 1;
}

/*
 * Runs in a child process with RECOMP_GPU_SCALE=native, RECOMP_GPU_SCALE_RATIO=2,
 * mipmaps and RECOMP_GPU_UPSCALE_MIP_BIAS=auto: the picture is rendered at half
 * the output size per axis, and its textures are chosen for the full size.
 */
static int run_ratio_tests(const char *xbe_path)
{
    const uint32_t level1 = 0xFF00FF00u, level2 = 0xFF0000FFu;
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x78000;
    BruteforceRendererStartupResult result;
    uint32_t width, height;
    unsigned epoch, i;
    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "1") == 0 &&
          _putenv_s("RECOMP_PRESENT_VSYNC", "1") == 0 &&
          _putenv_s("RECOMP_PRESENT_FILTER", "point") == 0,
          "enable native presentation for the ratio fixture");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE) {
        fprintf(stderr, "SKIP: Vulkan unavailable at %s: %s\n",
                result.stage, result.reason);
        xbox_MemoryLayoutShutdown();
        return 77;
    }
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(gpu_scale_native() && gpu_scale_ratio() == 2.0f && gpu_scale_value() == 1.0f,
          "ratio 2 halves the initial native scale");
    CHECK(probe_mip_level(level2, "before the picture is known"), "probe without a bias");
    bruteforce_vulkan_test_mip_bias(960);
    CHECK(probe_mip_level(level1, "480 lines for 960"), "probe a 2x enlargement");
    bruteforce_vulkan_test_mip_bias(480);
    CHECK(probe_mip_level(level2, "480 lines for 480"), "probe without an enlargement");

    CHECK(bruteforce_vulkan_test_native_output(2560, 1920) &&
          gpu_scale_value() == 2.0f && gpu_scale_epoch() == 1,
          "a 1920-line picture is rendered at 960 lines");
    CHECK(bruteforce_vulkan_test_surface_size(color_va, &width, &height) &&
          width == 16 && height == 16, "the surface has half the output's size");
    CHECK(probe_mip_level(level1, "960 lines without the bias"),
          "a larger render scale already samples one level lower");
    bruteforce_vulkan_test_mip_bias(1920);
    CHECK(probe_mip_level(0xFFFF0000u, "960 lines for 1920"),
          "the bias samples the level a full-size render would");
    CHECK(gpu_scale_request_mip_bias("0"), "turn the bias off from the menu");
    bruteforce_vulkan_test_mip_bias(1920);
    CHECK(probe_mip_level(level1, "960 lines for 1920, bias off"),
          "a bias turned off is gone at the next flip");
    CHECK(gpu_scale_request_mip_bias("auto"), "turn the bias on again");
    CHECK(bruteforce_vulkan_test_native_output(640, 480) && gpu_scale_value() == 1.0f,
          "a 480-line picture is not rendered below 480 lines");
    /* Each bias needs its own sampler. The cache holds 512 and stops when it is
     * full, so these sizes pass only if a changed bias empties it, as a window
     * being dragged needs. The nearest level changes at 679 and 1358 lines;
     * sizes within 8 of those are left out. */
    for (i = 0; i < 600; ++i) {
        const uint32_t lines = 484 + i * 4;
        if ((lines > 671 && lines < 687) || (lines > 1350 && lines < 1366))
            continue;
        bruteforce_vulkan_test_mip_bias(lines);
        CHECK(probe_mip_level(lines < 679 ? level2 : lines < 1358 ? level1 : 0xFFFF0000u, NULL),
              "probe while resizing");
    }
    bruteforce_vulkan_test_mip_bias(480);

    epoch = gpu_scale_epoch();
    CHECK(run_ratio_window_test(), "follow a live window at a ratio");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "ratio rendering reported no validation errors");
    /* The presenter starts once per backend, so the next window needs another. */
    bruteforce_vulkan_shutdown();
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(run_presentation_test(), "run Vulkan presentation fixture with a ratio");
    printf("Vulkan ratio presentation: scale %.3f, epoch %u to %u\n",
           gpu_scale_value(), epoch, gpu_scale_epoch());
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "ratio presentation reported no validation errors");
    bruteforce_vulkan_shutdown();
    xbox_MemoryLayoutShutdown();
    puts("Vulkan scale ratio and upscaling mip bias: ok");
    return 1;
}

/* RECOMP_GPU_FRAME_TIME, set by the parent, at render scale 4: 30 flips of 120
 * full-surface quads and then 30 of one, each followed by an idle gap. The GPU
 * time follows the work and leaves out the gaps. */
static int run_frame_time_tests(const char *xbe_path)
{
    enum { SIDE = 256, HALF = 30, FIRST = 5 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x80000;
    const char *path = getenv("RECOMP_GPU_FRAME_TIME");
    BruteforceRendererStartupResult result;
    Nv2aRenderState state = default_state();
    Nv2aSurface surface;
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    uint32_t *pixels;
    double busy = 0.0, light = 0.0, waited = 0.0;
    unsigned long long flip, t_us, first_us = 0, last_us = 0;
    double gpu_us, engines_us, programs_us, wait_us, scale;
    unsigned i, frame, clock_mhz, rows = 0;
    char line[256];
    FILE *f;

    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(path && *path, "the parent names the frame-time file");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE) {
        fprintf(stderr, "SKIP: Vulkan unavailable at %s: %s\n",
                result.stage, result.reason);
        xbox_MemoryLayoutShutdown();
        return 77;
    }
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIDE;
    surface.pitch = SIDE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(quad, 0, sizeof quad);
    for (i = 0; i < 6; ++i) {
        quad[i].x = i == 1 || i == 2 || i == 4 ? (float)SIDE : 0.0f;
        quad[i].y = i == 2 || i == 4 || i == 5 ? (float)SIDE : 0.0f;
        quad[i].rhw = 1.0f;
        quad[i].diffuse = 0xFFFF0000u;
    }
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    for (frame = 0; frame < 2 * HALF; ++frame) {
        bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000u, 0);
        for (i = 0; i < (frame < HALF ? 120u : 1u); ++i)
            bruteforce_vulkan_test_draw(&surface, &batch);
        CHECK(bruteforce_vulkan_test_flip_readback(color_va) &&
              pixels[SIDE * SIDE / 2 + SIDE / 2] == 0xFFFF0000u,
              "the measured frame is drawn");
        bruteforce_vulkan_test_flip();
        Sleep(8);
    }
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "the frame-time fixture reported no validation errors");
    bruteforce_vulkan_shutdown();
    xbox_MemoryLayoutShutdown();

    f = fopen(path, "r");
    CHECK(f != NULL, "open the frame-time file");
    CHECK(fgets(line, sizeof line, f) &&
          strcmp(line, "flip,t_us,gpu_us,other_engines_us,other_programs_us,"
                       "wait_us,clock_mhz,scale\n") == 0,
          "the frame-time file has its header");
    while (fgets(line, sizeof line, f)) {
        CHECK(sscanf(line, "%llu,%llu,%lf,%lf,%lf,%lf,%u,%lf", &flip, &t_us, &gpu_us,
                     &engines_us, &programs_us, &wait_us, &clock_mhz, &scale) == 8 &&
              flip == ++rows && scale == 4.0,
              "each flip has a numbered frame-time row with its render scale");
        if (rows == FIRST)
            first_us = t_us;
        if (rows == HALF)
            last_us = t_us;
        if (rows > FIRST && rows <= HALF) {
            busy += gpu_us;
            waited += wait_us;
        } else if (rows > HALF + FIRST) {
            light += gpu_us;
        }
    }
    CHECK(fclose(f) == 0, "close the frame-time file");
    printf("Vulkan GPU time per flip: %.0f us with 120 quads, %.0f us with one;"
           " waited %.0f of %.0f us\n", busy / (HALF - FIRST), light / (HALF - FIRST),
           waited / (HALF - FIRST), (double)(last_us - first_us) / (HALF - FIRST));
    CHECK(rows == 2 * HALF, "every flip has a frame-time row");
    CHECK(light > 0.0 && busy > 3.0 * light, "the GPU time follows the work");
    CHECK(busy < (double)(last_us - first_us) - 8000.0 * (HALF - FIRST),
          "the GPU time leaves out the idle gaps");
    CHECK(waited > 0.0, "the wait for the GPU is recorded");
    puts("Vulkan GPU time per flip: ok");
    return 1;
}

/* RECOMP_GPU_DRAW_CENSUS, set by the parent, at render scale 2: three frames with
 * a solid, a blended and a screen draw of known sizes and a visibility test. Their
 * pixels are the console's, and the title's own count is unchanged. */
static int run_census_tests(const char *xbe_path)
{
    enum { SIDE = 64 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x80000;
    const uint32_t depth_va = XBOX_CONTIG_BASE + 0xA0000;
    const uint32_t report_va = XBOX_CONTIG_BASE + 0xC0000;
    const char *visibility = getenv("RECOMP_GPU_ZPASS");
    const int async = visibility && strcmp(visibility, "async") == 0;
    volatile uint32_t *report;          /* stamp, count and status */
    static const struct { const char *rest; unsigned flip; } expected[] = {
        {"solid,none,0,1,6,2048,0", 1}, {"hidden,none,0,1,6,2048,0", 1},
        {"blended,none,0,1,6,2048,0", 1}, {"screen,-,0,1,6,4096,0", 1},
        {"solid,one,1,1,6,2048,0", 2}, {"hidden,one,1,1,6,2048,0", 2},
        {"blended,one,1,1,6,2048,0", 2}, {"screen,-,0,1,6,4096,0", 2},
        {"solid,one,0,1,6,2048,0", 4}, {"hidden,one,0,1,6,2048,0", 4},
        {"blended,one,0,1,6,2048,0", 4}, {"screen,-,0,1,6,4096,0", 4},
    };
    uint32_t program[2][4] = {
        { 0, (1u << 21) | 0x1Bu | (3u << 9), 2u << 26, (0xFu << 12) | (1u << 11) | (3u << 3) },
        { 0, (1u << 21) | 0x1Bu, 2u << 26, (0xFu << 12) | (1u << 11) | 1u },
    };
    static float constants[192][4];
    float inputs[4 * 2 * 4];
    const uint32_t indices[6] = { 0, 1, 2, 2, 1, 3 };
    const char *path = getenv("RECOMP_GPU_DRAW_CENSUS");
    BruteforceRendererStartupResult result;
    Nv2aRenderState state = default_state();
    Nv2aSurface surface;
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    Nv2aXVsBatch vsh;
    char line[256], target[256];
    unsigned i, frame;
    FILE *f;

    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(path && *path, "the parent names the census file");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE) {
        fprintf(stderr, "SKIP: Vulkan unavailable at %s: %s\n", result.stage, result.reason);
        xbox_MemoryLayoutShutdown();
        return 77;
    }
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIDE;
    surface.pitch = SIDE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(quad, 0, sizeof quad);
    for (i = 0; i < 6; ++i) {
        quad[i].x = i == 1 || i == 2 || i == 4 ? (float)SIDE : 0.0f;
        quad[i].y = i == 2 || i == 4 || i == 5 ? (float)SIDE : 0.0f;
        quad[i].rhw = 1.0f;
    }
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    memset(inputs, 0, sizeof inputs);
    for (i = 0; i < 4; ++i) {           /* the left half */
        inputs[i * 8] = i & 1 ? SIDE / 2.0f : 0.0f;
        inputs[i * 8 + 1] = i & 2 ? (float)SIDE : 0.0f;
        inputs[i * 8 + 3] = inputs[i * 8 + 4] = inputs[i * 8 + 7] = 1.0f;
    }
    memset(&vsh, 0, sizeof vsh);
    vsh.xb.state = &state;
    vsh.program = program;
    vsh.ninstr = 2;
    vsh.consts = constants;
    vsh.inputs = inputs;
    vsh.input_mask = (1u << 0) | (1u << 3);
    vsh.ninputs = 2;
    vsh.nverts = 4;
    vsh.indices = indices;
    vsh.nindices = 6;
    vsh.aa[0] = vsh.aa[1] = 1.0f;
    state.zeta_va = depth_va;
    state.depth_func = 0x207;           /* GL_ALWAYS */
    report = (volatile uint32_t *)((uintptr_t)report_va + xbox_GetMemoryOffset());
    for (frame = 0; frame < 3; ++frame) {
        const uint32_t mask = state.color_mask;
        constants[0][0] = frame == 2 ? 1.0f : 0.0f;
        state.depth_test_enable = 1;
        CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh), "a solid draw");
        bruteforce_vulkan_test_zpass(NV2A_ZPASS_CLEAR);
        bruteforce_vulkan_test_zpass(NV2A_ZPASS_BEGIN);
        state.color_mask = 0;
        CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh), "a visibility test");
        bruteforce_vulkan_test_zpass(NV2A_ZPASS_END);
        if (async) {
            report[2] = report[3] = UINT32_MAX;
            CHECK(bruteforce_vulkan_test_zpass_report(report_va, frame + 1), "queue the report");
        } else {
            CHECK(bruteforce_vulkan_test_zpass_count() == SIDE * SIDE / 2,
                  "the census leaves the title's count as it was");
        }
        state.color_mask = mask;
        state.blend_enable = 1;
        state.blend_src = state.blend_dst = 1;
        state.blend_eq = 0x8006;
        CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &vsh), "a blended draw");
        state.blend_enable = 0;
        state.depth_test_enable = 0;
        bruteforce_vulkan_test_draw(&surface, &batch);
        CHECK(bruteforce_vulkan_test_flip_readback(color_va), "read the frame back");
        for (i = 0; async && i < 100000 && report[3] == UINT32_MAX; ++i) {
            nv2a_pb_exec_poll();
            SwitchToThread();
        }
        CHECK(!async || (report[3] == 0 && report[2] == SIDE * SIDE / 2),
              "the census leaves the title's report as it was");
        bruteforce_vulkan_test_flip();
        if (frame == 1)
            bruteforce_vulkan_test_flip();      /* the same picture again */
    }
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "the census fixture reported no validation errors");
    bruteforce_vulkan_shutdown();
    xbox_MemoryLayoutShutdown();

    f = fopen(path, "r");
    CHECK(f && fgets(line, sizeof line, f) && strncmp(line, "flip,t_us,", 10) == 0,
          "the census file has its header");
    for (i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        unsigned flip, flips;
        CHECK(fgets(line, sizeof line, f) &&
              sscanf(line, "%u,%*u,%u,%*u,64x64,%s", &flip, &flips, target) == 3 &&
              flip == expected[i].flip && flips == (flip == 4 ? 2u : 1u) &&
              strcmp(target, expected[i].rest) == 0, line);
    }
    CHECK(!fgets(line, sizeof line, f) && fclose(f) == 0, "the census file ends there");
    puts("Vulkan draw census: ok");
    return 1;
}

static int run_child(const char *xbe_path, const char *scale,
                     const char *flag, const char *name)
{
    char executable[MAX_PATH];
    char quoted_executable[MAX_PATH + 2];
    char quoted_xbe[MAX_PATH + 2];
    intptr_t code;
    DWORD length = GetModuleFileNameA(NULL, executable, sizeof executable);
    CHECK(length > 0 && length < sizeof executable,
          "locate the Vulkan fixture executable");
    CHECK(strlen(xbe_path) < MAX_PATH, "synthetic XBE path fits");
    snprintf(quoted_executable, sizeof quoted_executable, "\"%s\"", executable);
    snprintf(quoted_xbe, sizeof quoted_xbe, "\"%s\"", xbe_path);
    CHECK(_putenv_s("RECOMP_GPU_SCALE", scale) == 0, "select the child render scale");
    code = _spawnl(_P_WAIT, executable, quoted_executable, quoted_xbe,
                   flag, NULL);
    CHECK(_putenv_s("RECOMP_GPU_SCALE", "") == 0, "clear render scale");
    if (code == 77) {
        fprintf(stderr, "SKIP: %s Vulkan fixture found no device\n", name);
        return 1;
    }
    if (code != 0)
        fprintf(stderr, "FAIL: %s Vulkan fixture exited with %d\n", name, (int)code);
    CHECK(code == 0, "Vulkan child fixture passes in its own process");
    return 1;
}

static int red_dominant(uint32_t pixel)
{
    return ((pixel >> 16) & 0xFFu) >= 0x80u && ((pixel >> 8) & 0xFFu) < 0x80u;
}

static int half_red_picture(const uint32_t *pixels)
{
    unsigned x;
    unsigned y;
    for (y = 0; y < SCALED_SIZE; ++y)
        for (x = 0; x < SCALED_SIZE; ++x) {
            uint32_t pixel = pixels[y * SCALED_SIZE + x];
            if (x < 3 && pixel != SCALED_RED)
                return 0;
            if (x > 4 && pixel != SCALED_BLACK)
                return 0;
            if ((x == 3) != red_dominant(pixel) && x >= 3 && x <= 4)
                return 0;
        }
    return 1;
}

/*
 * Runs in a child process with RECOMP_GPU_SCALE=native. Output changes are
 * driven directly and through the presentation provider. A scale epoch must
 * resample GPU-authoritative color without reseeding from guest memory, clear
 * resized depth, and leave everything unchanged when allocation fails.
 */
static int run_native_render_test(void)
{
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x74000;
    const uint32_t depth_va = XBOX_CONTIG_BASE + 0x75000;
    Nv2aSurface surface;
    Nv2aRenderState state = default_state();
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    uint32_t *pixels =
        (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    uint32_t width;
    uint32_t height;
    unsigned epoch;
    unsigned i;

    CHECK(gpu_scale_native() && fabsf(gpu_scale_value() - 2.0f) < 0.001f &&
          gpu_scale_epoch() == 0,
          "native mode starts at scale 2 in epoch 0");
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = SCALED_SIZE;
    surface.height = SCALED_SIZE;
    surface.pitch = SCALED_SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(pixels, 0, SCALED_SIZE * SCALED_SIZE * 4);
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    set_clear_rect(0, 0, 0x1000, 0x1000);

    state.zeta_va = depth_va;
    state.depth_test_enable = 1;
    state.depth_write = 1;
    state.depth_func = 0x201;
    bruteforce_vulkan_test_clear(&surface, &state, 0xF1, SCALED_BLACK,
                                 0xFFFFFF00);
    make_quad(quad, 0.0f, 0.0f, 4.0f, 8.0f, 16777215.0f * 0.25f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back the initial native-scale picture");
    CHECK(scaled_pixels_match(pixels, 4, SCALED_RED, SCALED_BLACK),
          "initial native scale renders the exact logical picture");
    CHECK(bruteforce_vulkan_test_surface_size(color_va, &width, &height) &&
          width == 16 && height == 16, "initial color surface is 2x physical");
    CHECK(bruteforce_vulkan_test_depth_size(depth_va, &width, &height) &&
          width == 16 && height == 16, "initial depth surface is 2x physical");

    /* Same scale, different width: committed without a new epoch. */
    CHECK(bruteforce_vulkan_test_native_output(1280, 960),
          "commit a same-scale native output");
    CHECK(gpu_scale_epoch() == 0 && fabsf(gpu_scale_value() - 2.0f) < 0.001f,
          "same-scale output keeps the epoch");

    /*
     * Make guest memory stale: migration must resample the GPU picture, not
     * reseed it from guest bytes. Guest memory holds black; only the GPU
     * image holds the red half.
     */
    bruteforce_vulkan_test_clear(&surface, &state, 0xF1, SCALED_BLACK,
                                 0xFFFFFF00);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back a black picture before the GPU-only draw");
    for (i = 0; i < SCALED_SIZE * SCALED_SIZE; ++i)
        CHECK(pixels[i] == SCALED_BLACK, "guest memory holds black");
    make_quad(quad, 0.0f, 0.0f, 4.0f, 8.0f, 16777215.0f * 0.25f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);

    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "native-color") == 0,
          "inject a native color allocation failure");
    CHECK(!bruteforce_vulkan_test_native_output(1920, 1440),
          "failed color allocation rejects the output change");
    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "native-depth") == 0,
          "inject a native depth allocation failure");
    CHECK(!bruteforce_vulkan_test_native_output(1920, 1440),
          "failed depth allocation rejects the output change");
    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "") == 0,
          "clear native failure injection");
    CHECK(gpu_scale_epoch() == 0 && fabsf(gpu_scale_value() - 2.0f) < 0.001f,
          "failed output changes keep the scale and epoch");
    CHECK(bruteforce_vulkan_test_surface_size(color_va, &width, &height) &&
          width == 16 && height == 16,
          "failed output changes keep the color surface");
    CHECK(!bruteforce_vulkan_test_native_output(100, 100),
          "reject an output below the supported native scale");
    CHECK(gpu_scale_epoch() == 0, "rejected output keeps the epoch");

    CHECK(bruteforce_vulkan_test_native_output(1920, 1440),
          "migrate to native scale 3");
    CHECK(gpu_scale_epoch() == 1 && fabsf(gpu_scale_value() - 3.0f) < 0.001f,
          "scale 3 starts epoch 1");
    CHECK(bruteforce_vulkan_test_surface_size(color_va, &width, &height) &&
          width == 24 && height == 24, "color surface migrated to 3x");
    CHECK(bruteforce_vulkan_test_depth_size(depth_va, &width, &height) &&
          width == 24 && height == 24, "depth surface recreated at 3x");
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back the migrated color surface");
    CHECK(half_red_picture(pixels),
          "migration resamples the GPU picture instead of guest memory");

    /* Resized depth is cleared to the far plane; drawing resumes at 3x. */
    make_quad(quad, 0.0f, 0.0f, 8.0f, 8.0f, 16777215.0f * 0.75f, SCALED_GREEN);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back a depth-tested draw after migration");
    for (i = 0; i < SCALED_SIZE * SCALED_SIZE; ++i)
        CHECK(pixels[i] == SCALED_GREEN,
              "recreated depth passes a draw nearer than the far plane");
    make_quad(quad, 0.0f, 0.0f, 4.0f, 8.0f, 16777215.0f * 0.9f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back a rejected draw after migration");
    for (i = 0; i < SCALED_SIZE * SCALED_SIZE; ++i)
        CHECK(pixels[i] == SCALED_GREEN,
              "recreated depth keeps writing and rejecting at 3x");

    state = default_state();
    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, SCALED_BLACK, 0);
    make_quad(quad, 0.0f, 0.0f, 4.0f, 8.0f, 0.0f, SCALED_RED);
    bruteforce_vulkan_test_draw(&surface, &batch);
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back a 3x half-surface quad");
    CHECK(scaled_pixels_match(pixels, 4, SCALED_RED, SCALED_BLACK),
          "3x draw resolves to the exact logical picture");

    CHECK(bruteforce_vulkan_test_native_output(640, 480),
          "migrate to native scale 1");
    CHECK(gpu_scale_epoch() == 2 && fabsf(gpu_scale_value() - 1.0f) < 0.001f,
          "scale 1 starts epoch 2");
    CHECK(bruteforce_vulkan_test_surface_size(color_va, &width, &height) &&
          width == 8 && height == 8, "color surface migrated to logical size");
    CHECK(bruteforce_vulkan_test_readback(color_va),
          "read back the unscaled migrated surface");
    CHECK(half_red_picture(pixels),
          "box-downsampled migration keeps the picture");

    /* The options menu's request, taken at a flip. */
    CHECK(gpu_scale_request("3", NULL), "ask for a fixed scale");
    gpu_scale_step();
    CHECK(bruteforce_vulkan_test_native_output(640, 480) && !gpu_scale_native() &&
          gpu_scale_value() == 3.0f && gpu_scale_epoch() == 3 &&
          bruteforce_vulkan_test_surface_size(color_va, &width, &height) &&
          width == 24 && height == 24, "migrate to the fixed scale");
    CHECK(bruteforce_vulkan_test_native_output(1280, 960) && gpu_scale_epoch() == 3,
          "a fixed scale does not follow the output");
    CHECK(gpu_scale_request("native", NULL), "ask for the window's size again");
    gpu_scale_step();
    CHECK(bruteforce_vulkan_test_native_output(640, 480) && gpu_scale_native() &&
          gpu_scale_value() == 1.0f && gpu_scale_epoch() == 4 &&
          bruteforce_vulkan_test_readback(color_va) && half_red_picture(pixels),
          "the picture survives both changes");

    /* The live path: the provider's fitted 4:3 picture drives the epoch. */
    epoch = gpu_scale_epoch();
    CHECK(run_presentation_test(),
          "run Vulkan presentation fixture with native output");
    CHECK(gpu_scale_epoch() > epoch,
          "provider output changes advance the native scale epoch");
    return 1;
}

static int run_native_tests(const char *xbe_path)
{
    BruteforceRendererStartupResult result;
    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "1") == 0 &&
          _putenv_s("RECOMP_PRESENT_VSYNC", "1") == 0 &&
          _putenv_s("RECOMP_PRESENT_FILTER", "point") == 0,
          "enable native presentation for the native-scale fixture");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE) {
        fprintf(stderr, "SKIP: Vulkan unavailable at %s: %s\n",
                result.stage, result.reason);
        xbox_MemoryLayoutShutdown();
        return 77;
    }
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(run_native_render_test(), "run native-scale Vulkan fixture");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "native-scale Vulkan rendering reported no validation errors");
    bruteforce_vulkan_shutdown();
    xbox_MemoryLayoutShutdown();
    puts("Vulkan native-scale migration/presentation: ok");
    return 1;
}

/* F-V1: each option the Direct3D 11 backend reads either works on Vulkan,
 * fails startup when requested, or is validated and ignored with a log
 * line. These probes stop before the loader, so they need no device. The
 * option gets back the value this run was started with. */
static int expect_invalid_option(const char *name, const char *value)
{
    BruteforceRendererStartupResult result;
    const char *current = getenv(name);
    char previous[64] = "";
    int ok;
    if (current && strcpy_s(previous, sizeof previous, current) != 0) {
        fprintf(stderr, "FAIL: %s is too long to keep\n", name);
        return 0;
    }
    if (_putenv_s(name, value) != 0) {
        fprintf(stderr, "FAIL: set %s=%s\n", name, value);
        return 0;
    }
    result = bruteforce_vulkan_install(NULL);
    ok = result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
         strcmp(result.stage, "options") == 0 &&
         strstr(result.reason, name) != NULL &&
         !bruteforce_vulkan_test_installed();
    if (!ok)
        fprintf(stderr, "FAIL: %s=%s should stop Vulkan startup at options;"
                        " got status %d at %s: %s\n",
                name, value, (int)result.status, result.stage, result.reason);
    _putenv_s(name, previous);
    return ok;
}

static int run_option_matrix_tests(void)
{
    static const char *const unsupported[] = {
        "RECOMP_GPU_TEX_DECODE",
        "RECOMP_GPU_DEPTH_TEXTURE", "RECOMP_GPU_STENCIL_ALIAS",
    };
    static const char *const inapplicable[] = {
        "RECOMP_GPU_PSCACHE", "RECOMP_GPU_DIRECT_PRESENT",
    };
    size_t i;
    for (i = 0; i < sizeof unsupported / sizeof unsupported[0]; i++) {
        CHECK(expect_invalid_option(unsupported[i], "1"),
              "an unsupported Vulkan option fails closed when requested");
        CHECK(expect_invalid_option(unsupported[i], "invalid"),
              "an unsupported Vulkan option still rejects invalid values");
    }
    for (i = 0; i < sizeof inapplicable / sizeof inapplicable[0]; i++)
        CHECK(expect_invalid_option(inapplicable[i], "invalid"),
              "an inapplicable Vulkan option rejects invalid values");
    CHECK(expect_invalid_option("RECOMP_GPU_ANISO", "invalid"),
          "an invalid anisotropy value fails before Vulkan startup");
    CHECK(expect_invalid_option("RECOMP_VULKAN_FIXED_SHADERS", "invalid"),
          "an invalid shader option fails before startup");
    CHECK(expect_invalid_option("RECOMP_GPU_ZPASS", "fast"),
          "an unknown visibility mode fails before Vulkan startup");
    return 1;
}

/* With set, the values a launcher sends for options that are off or do not
 * apply on Vulkan, which the successful startup must accept; otherwise
 * clear them. */
static int set_launcher_option_values(int set)
{
    const char *off = set ? "0" : "";
    const char *on = set ? "1" : "";
    /* fsr1 is accepted and drawn with the existing filter until F-V3. */
    return _putenv_s("RECOMP_GPU_UPSCALE", set ? "fsr1" : "") == 0 &&
           _putenv_s("RECOMP_GPU_TEX_DECODE", off) == 0 &&
           _putenv_s("RECOMP_GPU_ANISO", off) == 0 &&
           _putenv_s("RECOMP_GPU_DEPTH_TEXTURE", off) == 0 &&
           _putenv_s("RECOMP_GPU_STENCIL_ALIAS", off) == 0 &&
           _putenv_s("RECOMP_GPU_PSCACHE", on) == 0 &&
           _putenv_s("RECOMP_GPU_DIRECT_PRESENT", on) == 0;
}

/*
 * F-V3: the presenter's filter choice, and its box, Catmull-Rom and FSR 1
 * passes against the D3D11 resolve's passes on WARP, on one synthetic image
 * with ramps, hard diagonal edges, a one-pixel checkerboard and a line.
 */
#define FILTER_SOURCE_WIDTH 64
#define FILTER_SOURCE_HEIGHT 48
/*
 * Accepted difference against WARP, in 8-bit steps. EASU's edge direction
 * and RCAS's limits compare floats, and WARP rounds differently from GPUs,
 * so a few edge channels may flip: at most 1 in FILTER_OUTLIER_RATIO
 * channels may exceed FILTER_TOLERANCE, and none FILTER_OUTLIER_LIMIT.
 * Against D3D11 on the same NVIDIA GPU every channel was within 1.
 */
#define FILTER_TOLERANCE 2
#define FILTER_OUTLIER_LIMIT 8
#define FILTER_OUTLIER_RATIO 2000

static uint32_t filter_pattern(uint32_t x, uint32_t y)
{
    uint32_t r = x * 255 / (FILTER_SOURCE_WIDTH - 1);
    uint32_t g = y * 255 / (FILTER_SOURCE_HEIGHT - 1);
    uint32_t b = (x + 2 * y) % 23 < 11 ? 0xE0 : 0x20;
    if (x >= 40 && x < 56 && y >= 8 && y < 24)
        r = g = b = ((x ^ y) & 1) ? 0xFF : 0x00;
    if (y == 36)
        r = g = b = 0xFF;
    return 0xFF000000u | r << 16 | g << 8 | b;
}

static int check_filter_choices(void)
{
    float sharpness;
    CHECK(_putenv_s("RECOMP_PRESENT_FILTER", "fsr1") == 0 &&
          _putenv_s("RECOMP_PRESENT_FSR_SHARPNESS", "1.5") == 0 &&
          _putenv_s("RECOMP_GPU_UPSCALE", "fsr1") == 0 &&
          _putenv_s("RECOMP_GPU_FSR_SHARPNESS", "0.5") == 0 &&
          bruteforce_vulkan_present_test_parse_options(),
          "select FSR 1 for both presentation filters");
    CHECK(bruteforce_vulkan_present_test_choose_filter(1, 64, 48, 64, 48, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_COPY,
          "an equal-size scaled source is copied");
    CHECK(bruteforce_vulkan_present_test_choose_filter(1, 64, 48, 63, 96, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_BOX &&
          bruteforce_vulkan_present_test_choose_filter(1, 64, 48, 128, 47, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_BOX,
          "a scaled source larger on either axis is box-filtered");
    CHECK(bruteforce_vulkan_present_test_choose_filter(
              1, 64, 48, 64, 49, &sharpness) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_FSR1 && sharpness == 0.5f,
          "an enlarged scaled source takes RECOMP_GPU_UPSCALE and its sharpness");
    CHECK(bruteforce_vulkan_present_test_choose_filter(
              0, 64, 48, 65, 48, &sharpness) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_FSR1 && sharpness == 1.5f,
          "an enlarged presenter frame takes RECOMP_PRESENT_FILTER's sharpness");
    CHECK(bruteforce_vulkan_present_test_choose_filter(0, 64, 48, 64, 48, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_LINEAR &&
          bruteforce_vulkan_present_test_choose_filter(0, 64, 48, 32, 24, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_LINEAR &&
          bruteforce_vulkan_present_test_choose_filter(0, 64, 48, 128, 47, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_LINEAR,
          "presenter FSR 1 draws 1:1 and reduced frames linear");
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "catmull") == 0 &&
          _putenv_s("RECOMP_PRESENT_FILTER", "point") == 0 &&
          bruteforce_vulkan_present_test_parse_options(),
          "select Catmull-Rom and point presentation");
    CHECK(bruteforce_vulkan_present_test_choose_filter(1, 64, 48, 128, 96, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_CATMULL,
          "an enlarged scaled source takes Catmull-Rom by default");
    CHECK(bruteforce_vulkan_present_test_choose_filter(0, 64, 48, 128, 96, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_POINT &&
          bruteforce_vulkan_present_test_choose_filter(0, 64, 48, 32, 24, NULL) ==
              BRUTEFORCE_VULKAN_PRESENT_FILTER_POINT,
          "point presentation applies to every presenter frame");
    CHECK(_putenv_s("RECOMP_PRESENT_FSR_SHARPNESS", "2.5") == 0 &&
          !bruteforce_vulkan_present_test_parse_options() &&
          _putenv_s("RECOMP_PRESENT_FSR_SHARPNESS", "sharp") == 0 &&
          !bruteforce_vulkan_present_test_parse_options() &&
          _putenv_s("RECOMP_PRESENT_FSR_SHARPNESS", "") == 0 &&
          _putenv_s("RECOMP_GPU_UPSCALE", "lanczos") == 0 &&
          !bruteforce_vulkan_present_test_parse_options(),
          "invalid presenter sharpness and upscale filters are rejected");
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "") == 0 &&
          _putenv_s("RECOMP_GPU_FSR_SHARPNESS", "") == 0, "clear upscale options");
    return 1;
}

/* Set BRUTEFORCE_VULKAN_FILTER_DUMP to a folder to keep both pictures. */
static void dump_filter_picture(const char *name, const char *backend,
                                const uint32_t *pixels, uint32_t width,
                                uint32_t height)
{
    const char *folder = getenv("BRUTEFORCE_VULKAN_FILTER_DUMP");
    char path[MAX_PATH];
    char file[96];
    FILE *output;
    uint32_t i;
    size_t j;
    if (!folder || !*folder)
        return;
    snprintf(file, sizeof file, "%s-%ux%u-%s.ppm", name, width, height, backend);
    for (j = 0; file[j]; ++j)
        if (file[j] == ' ')
            file[j] = '_';
    snprintf(path, sizeof path, "%s\\%s", folder, file);
    output = fopen(path, "wb");
    if (!output)
        return;
    fprintf(output, "P6\n%u %u\n255\n", width, height);
    for (i = 0; i < width * height; ++i) {
        unsigned char rgb[3];
        rgb[0] = (unsigned char)(pixels[i] >> 16);
        rgb[1] = (unsigned char)(pixels[i] >> 8);
        rgb[2] = (unsigned char)pixels[i];
        fwrite(rgb, 1, 3, output);
    }
    fclose(output);
}

/* Sizes the popup's client to exactly width x height. */
static int size_popup(HWND window, uint32_t width, uint32_t height)
{
    RECT client;
    if (!SetWindowPos(window, NULL, 0, 0, (int)width, (int)height,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE))
        return 0;
    pump_window_messages();
    return GetClientRect(window, &client) &&
           (uint32_t)client.right == width && (uint32_t)client.bottom == height;
}

/*
 * Presents the pattern into a width x height client, which the picture fills,
 * and compares the swap chain with the D3D11 reference within the tolerance.
 */
static int compare_filter(HWND window, const uint32_t *pattern,
                          uint32_t width, uint32_t height,
                          BruteforceVulkanPresentFilter expected,
                          enum GpuScaleBlitMode mode, float sharpness,
                          const char *name)
{
    static uint32_t reference[400 * 300];
    uint64_t before[BRUTEFORCE_VULKAN_PRESENT_FILTER_COUNT];
    uint64_t after[BRUTEFORCE_VULKAN_PRESENT_FILTER_COUNT];
    const uint32_t *pixels;
    uint32_t output_width;
    uint32_t output_height;
    uint32_t i;
    unsigned worst = 0;
    unsigned differing = 0;
    unsigned outliers = 0;

    CHECK(width * height <= sizeof reference / sizeof reference[0],
          "the reference picture fits");
    CHECK(size_popup(window, width, height), "size the filter fixture client");
    bruteforce_vulkan_present_test_filter_frames(before);
    CHECK(recomp_present_provider_present(
              pattern, FILTER_SOURCE_WIDTH, FILTER_SOURCE_HEIGHT, 0, 0) == 1,
          "present the filter pattern");
    bruteforce_vulkan_present_test_filter_frames(after);
    CHECK(after[expected] == before[expected] + 1,
          "the presenter chose the expected filter");
    CHECK(bruteforce_vulkan_present_test_output(&pixels, &output_width,
                                                &output_height) &&
          output_width == width && output_height == height,
          "read the filtered swap chain");
    if (expected == BRUTEFORCE_VULKAN_PRESENT_FILTER_COPY) {
        for (i = 0; i < width * height; ++i)
            CHECK(pixels[i] == pattern[i], "a copied picture is exact");
        printf("Vulkan presenter %s: exact\n", name);
        return 1;
    }
    CHECK(vulkan_filter_reference(pattern, FILTER_SOURCE_WIDTH,
                                  FILTER_SOURCE_HEIGHT, width, height, mode,
                                  sharpness, reference),
          "render the D3D11 WARP reference");
    for (i = 0; i < width * height; ++i) {
        unsigned shift;
        for (shift = 0; shift < 24; shift += 8) {
            int a = (int)((pixels[i] >> shift) & 0xFFu);
            int b = (int)((reference[i] >> shift) & 0xFFu);
            unsigned diff = (unsigned)(a > b ? a - b : b - a);
            if (diff > worst)
                worst = diff;
            if (diff)
                differing++;
            if (diff > FILTER_TOLERANCE)
                outliers++;
        }
    }
    dump_filter_picture(name, "vulkan", pixels, width, height);
    dump_filter_picture(name, "d3d11-warp", reference, width, height);
    printf("Vulkan presenter %s %ux%u against D3D11: max %u/255,"
           " %u of %u channels differ, %u over %u/255\n",
           name, width, height, worst, differing, width * height * 3,
           outliers, FILTER_TOLERANCE);
    CHECK(worst <= FILTER_OUTLIER_LIMIT &&
          (uint64_t)outliers * FILTER_OUTLIER_RATIO <= (uint64_t)width * height * 3,
          "the Vulkan filter matches the D3D11 filter within tolerance");
    return 1;
}

static int run_present_filter_test(void)
{
    static const char class_name[] = "BruteForceVulkanFilterFixture";
    static uint32_t pattern[FILTER_SOURCE_WIDTH * FILTER_SOURCE_HEIGHT];
    WNDCLASSA window_class;
    HWND window;
    uint32_t x;
    uint32_t y;

    for (y = 0; y < FILTER_SOURCE_HEIGHT; ++y)
        for (x = 0; x < FILTER_SOURCE_WIDTH; ++x)
            pattern[y * FILTER_SOURCE_WIDTH + x] = filter_pattern(x, y);
    CHECK(check_filter_choices(), "choose presentation filters");
    memset(&window_class, 0, sizeof window_class);
    window_class.lpfnWndProc = vulkan_present_window_proc;
    window_class.hInstance = GetModuleHandleA(NULL);
    window_class.lpszClassName = class_name;
    CHECK(RegisterClassA(&window_class) != 0, "register the filter fixture window");
    /* Topmost: the swap chain is clipped, so pixels another window covers
     * may be undefined when read back. */
    window = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                             class_name, "Vulkan filter fixture",
                             WS_POPUP, 0, 0, 160, 120, NULL, NULL,
                             window_class.hInstance, NULL);
    CHECK(window != NULL, "create the filter fixture window");
    ShowWindow(window, SW_SHOWNOACTIVATE);
    pump_window_messages();
    CHECK(recomp_present_provider_initialize(
              window, FILTER_SOURCE_WIDTH, FILTER_SOURCE_HEIGHT) == 1,
          "initialize the presenter for the filter fixture");

    /* The presenter's own stretch: RECOMP_PRESENT_FILTER=fsr1. */
    CHECK(_putenv_s("RECOMP_PRESENT_FILTER", "fsr1") == 0 &&
          bruteforce_vulkan_present_test_parse_options(),
          "select presenter FSR 1 at the default sharpness");
    CHECK(compare_filter(window, pattern, 160, 120,
                         BRUTEFORCE_VULKAN_PRESENT_FILTER_FSR1,
                         GPU_SCALE_BLIT_FSR1,
                         GPU_UPSCALE_FSR1_DEFAULT_SHARPNESS, "FSR 1 2.5x"),
          "compare presenter FSR 1");
    CHECK(size_popup(window, 40, 30) &&
          recomp_present_provider_present(
              pattern, FILTER_SOURCE_WIDTH, FILTER_SOURCE_HEIGHT, 0, 0) == 1,
          "present a reduced frame with presenter FSR 1 selected");

    /* The resolve's choice, as for a native frame at a render scale. */
    bruteforce_vulkan_present_test_force_scaled(1);
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "") == 0 &&
          bruteforce_vulkan_present_test_parse_options(),
          "select the default Catmull-Rom upscale");
    CHECK(compare_filter(window, pattern, 160, 120,
                         BRUTEFORCE_VULKAN_PRESENT_FILTER_CATMULL,
                         GPU_SCALE_BLIT_CATMULL_ROM, 0.0f, "Catmull-Rom 2.5x"),
          "compare Catmull-Rom");
    CHECK(compare_filter(window, pattern, 40, 30,
                         BRUTEFORCE_VULKAN_PRESENT_FILTER_BOX,
                         GPU_SCALE_BLIT_BOX, 0.0f, "box 0.625x"),
          "compare box downsampling");
    CHECK(compare_filter(window, pattern, 64, 48,
                         BRUTEFORCE_VULKAN_PRESENT_FILTER_COPY,
                         GPU_SCALE_BLIT_BILINEAR, 0.0f, "copy 1x"),
          "compare an exact copy");
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "fsr1") == 0 &&
          _putenv_s("RECOMP_GPU_FSR_SHARPNESS", "1") == 0 &&
          bruteforce_vulkan_present_test_parse_options(),
          "select the FSR 1 upscale at one stop");
    CHECK(compare_filter(window, pattern, 200, 150,
                         BRUTEFORCE_VULKAN_PRESENT_FILTER_FSR1,
                         GPU_SCALE_BLIT_FSR1, 1.0f, "FSR 1 3.125x"),
          "compare resolve FSR 1 at a fractional scale");
    CHECK(compare_filter(window, pattern, 400, 300,
                         BRUTEFORCE_VULKAN_PRESENT_FILTER_FSR1,
                         GPU_SCALE_BLIT_FSR1, 1.0f, "FSR 1 6.25x"),
          "compare resolve FSR 1 at a large scale");

    /* A filter image that cannot be made stops presentation, as other
     * presentation allocations do; nothing falls back silently. */
    CHECK(size_popup(window, 160, 120), "resize for the failure case");
    bruteforce_vulkan_present_test_fail("filter-image");
    CHECK(recomp_present_provider_present(
              pattern, FILTER_SOURCE_WIDTH, FILTER_SOURCE_HEIGHT, 0, 0) == -1,
          "a missing filter image stops presentation");
    bruteforce_vulkan_present_test_force_scaled(0);
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "") == 0 &&
          _putenv_s("RECOMP_GPU_FSR_SHARPNESS", "") == 0 &&
          _putenv_s("RECOMP_PRESENT_FILTER", "") == 0,
          "clear the filter options");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "presentation filters reported no validation errors");
    recomp_present_provider_shutdown();
    CHECK(!recomp_present_provider_active(), "shut down the filter fixture");
    vulkan_filter_reference_release();
    DestroyWindow(window);
    UnregisterClassA(class_name, window_class.hInstance);
    return 1;
}

/* Filter resources are made with the presenter; a failure is fatal there. */
static int run_present_filter_failure_test(void)
{
    static const char class_name[] = "BruteForceVulkanFilterFailure";
    WNDCLASSA window_class;
    HWND window;
    memset(&window_class, 0, sizeof window_class);
    window_class.lpfnWndProc = vulkan_present_window_proc;
    window_class.hInstance = GetModuleHandleA(NULL);
    window_class.lpszClassName = class_name;
    CHECK(RegisterClassA(&window_class) != 0, "register the failure window");
    window = CreateWindowExA(WS_EX_TOOLWINDOW, class_name, "Vulkan filter failure",
                             WS_POPUP, 0, 0, 64, 48, NULL, NULL,
                             window_class.hInstance, NULL);
    CHECK(window != NULL, "create the failure window");
    ShowWindow(window, SW_SHOWNOACTIVATE);
    pump_window_messages();
    bruteforce_vulkan_present_test_fail("filter-resources");
    CHECK(recomp_present_provider_initialize(window, 64, 48) == -1,
          "a filter resource failure fails presenter initialization");
    CHECK(!recomp_present_provider_active(),
          "a failed presenter is not left active");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "the failed presenter reported no validation errors");
    DestroyWindow(window);
    UnregisterClassA(class_name, window_class.hInstance);
    return 1;
}

static double cost_ms(void)
{
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return (double)now.QuadPart * 1000.0 / (double)frequency.QuadPart;
}

static uint32_t s_random = 0x2545F491u;

static uint32_t random_bits(void)
{
    s_random ^= s_random << 13;
    s_random ^= s_random >> 17;
    s_random ^= s_random << 5;
    return s_random;
}

static float random_unit(void)
{
    return (float)(random_bits() >> 8) / 16777216.0f;
}

/* A state of the register combiners with every input, mapping, output scale
 * and destination that the hardware has. */
static void random_combiner(Nv2aCombiner *combiner)
{
    static const uint8_t destinations[] = { 0, 4, 5, 8, 9, 10, 11, 12, 12, 13 };
    static const uint8_t scales[] = { 0x00, 0x08, 0x10, 0x18, 0x20, 0x30 };
    unsigned stage, i;

    memset(combiner, 0, sizeof *combiner);
    combiner->control = 1u + random_bits() % 8u;
    combiner->control |= (random_bits() % 4u ? 1u << 8 : 0) | (random_bits() & 0x11000u);
    for (stage = 0; stage < 8; ++stage) {
        uint32_t words[2];
        combiner->color_icw[stage] = random_bits();
        combiner->alpha_icw[stage] = random_bits();
        for (i = 0; i < 2; ++i) {
            words[i] = (uint32_t)destinations[random_bits() % sizeof destinations] |
                       (uint32_t)destinations[random_bits() % sizeof destinations] << 4 |
                       (uint32_t)destinations[random_bits() % sizeof destinations] << 8 |
                       (uint32_t)scales[random_bits() % sizeof scales] << 12 |
                       (random_bits() & (i ? 0x4000u : 0xC7000u));
        }
        combiner->color_ocw[stage] = words[0];
        combiner->alpha_ocw[stage] = words[1];
        combiner->factor0[stage] = random_bits();
        combiner->factor1[stage] = random_bits();
    }
    if (random_bits() & 3u) {
        combiner->final0 = random_bits();
        combiner->final1 = random_bits();
    }
    combiner->final_c0 = random_bits();
    combiner->final_c1 = random_bits();
}

/*
 * Draws random states with the pixel shader made for each state, then with the
 * one that interprets them all, and evaluates the same pixels with the CPU's
 * combiners. Each state fills one cell of a grid; colours run across the cell
 * and each texel covers one pixel.
 */
static int run_pixel_state_test(void)
{
    enum { CELL = 16, SIDE = 8, STATES = SIDE * SIDE, ROUNDS = 3, SIZE = CELL * SIDE };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x100000;
    const uint32_t texture_va = XBOX_CONTIG_BASE + 0x200000;
    static uint32_t drawn[2][SIZE * SIZE];
    static struct {
        Nv2aCombiner combiner;
        float d0[3][4], d1[3][4], tc[3][4], fogc[4], fog[3];
        uint32_t clip_modes, alpha_func, alpha_ref;
        int alpha_test, window;
    } cells[STATES], *cell;
    const uint32_t background = 0xFF204060u;
    unsigned worst[2] = { 0, 0 }, off_by_one[2] = { 0, 0 }, wrong[2] = { 0, 0 };
    unsigned round, i, k, form, x, y, total = 0, kept = 0, pipelines[2];
    uint32_t *texels, *pixels;
    Nv2aRenderState state = default_state();
    Nv2aSurface surface;
    Nv2aXVertex quad[6];
    Nv2aXBatch batch;

    texels = (uint32_t *)((uintptr_t)texture_va + xbox_GetMemoryOffset());
    pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    for (i = 0; i < 4 * CELL * CELL; ++i)
        texels[i] = random_bits();
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIZE;
    surface.pitch = SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    set_clear_rect(0, 0, SIZE, SIZE);
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    for (k = 0; k < 4; ++k) {
        Nv2aTexture *texture = &batch.tex[k];
        texture->offset = texture_va + k * CELL * CELL * 4;
        texture->width = texture->height = CELL;
        texture->pitch = CELL * 4;
        texture->color = 0x12;
        texture->addr_u = texture->addr_v = 1;
        texture->levels = 1;
        texture->filter = (1u << 16) | (1u << 24);
    }
    bruteforce_vulkan_test_pipeline_stats(&pipelines[0], NULL, NULL);
    for (round = 0; round < ROUNDS; ++round) {
        memset(cells, 0, sizeof cells);
        for (i = 0; i < STATES; ++i) {
            cell = &cells[i];
            random_combiner(&cell->combiner);
            for (k = 0; k < 4; ++k) {
                static const uint8_t modes[] = { 1, 1, 3, 4, 5, 0 };
                uint32_t mode = modes[random_bits() % sizeof modes];
                cell->combiner.stage_program |= mode << (k * 5);
            }
            for (k = 0; k < 3; ++k) {
                unsigned c;
                for (c = 0; c < 4; ++c) {
                    cell->d0[k][c] = random_unit();
                    cell->d1[k][c] = random_unit();
                    cell->tc[k][c] = random_unit() * 1.5f - 0.25f;
                }
                cell->fog[k] = random_unit();
                cell->fogc[k] = random_unit();
            }
            cell->clip_modes = random_bits() & 0xFFFFu;
            cell->alpha_test = random_bits() % 3u == 0;
            cell->alpha_func = 0x200u + random_bits() % 8u;
            cell->alpha_ref = random_bits() & 0xFFu;
            cell->window = random_bits() % 4u == 0;
        }
        for (form = 0; form < 2; ++form) {
            bruteforce_vulkan_test_fixed_shaders(form == 0);
            surface.window_clip_enabled = 0;
            bruteforce_vulkan_test_clear(&surface, &state, 0xF0, background, 0);
            for (i = 0; i < STATES; ++i) {
                const float left = (float)(i % SIDE * CELL);
                const float top = (float)(i / SIDE * CELL);
                cell = &cells[i];
                memset(quad, 0, sizeof quad);
                for (k = 0; k < 6; ++k) {
                    unsigned corner = "012213"[k] - '0', c, t;
                    Nv2aXVertex *vertex = &quad[k];
                    const float u = corner & 1 ? 1.0f : 0.0f;
                    const float v = corner & 2 ? 1.0f : 0.0f;
                    vertex->x = left + u * CELL;
                    vertex->y = top + v * CELL;
                    vertex->rhw = 1.0f;
                    for (c = 0; c < 4; ++c) {
                        vertex->d0[c] = cell->d0[0][c] + u * (cell->d0[1][c] - cell->d0[0][c]) +
                                        v * (cell->d0[2][c] - cell->d0[0][c]);
                        vertex->d1[c] = cell->d1[0][c] + u * (cell->d1[1][c] - cell->d1[0][c]) +
                                        v * (cell->d1[2][c] - cell->d1[0][c]);
                    }
                    vertex->fog = cell->fog[0] + u * (cell->fog[1] - cell->fog[0]) +
                                  v * (cell->fog[2] - cell->fog[0]);
                    for (t = 0; t < 4; ++t) {
                        uint32_t mode = (cell->combiner.stage_program >> (t * 5)) & 0x1Fu;
                        for (c = 0; c < 4; ++c)
                            vertex->tc[t][c] =
                                cell->tc[0][c] + u * (cell->tc[1][c] - cell->tc[0][c]) +
                                v * (cell->tc[2][c] - cell->tc[0][c]);
                        if (mode == 1 || mode == 3) {
                            vertex->tc[t][0] = u * CELL;
                            vertex->tc[t][1] = v * CELL;
                            vertex->tc[t][2] = 0.0f;
                            vertex->tc[t][3] = 1.0f;
                        }
                    }
                }
                for (k = 0; k < 4; ++k) {
                    uint32_t mode = (cell->combiner.stage_program >> (k * 5)) & 0x1Fu;
                    batch.tex_valid[k] = mode == 1 || mode == 3;
                }
                memcpy(batch.fogc, cell->fogc, sizeof batch.fogc);
                batch.rc = &cell->combiner;
                batch.clip_plane_mode = cell->clip_modes;
                state.alpha_test_enable = cell->alpha_test;
                state.alpha_func = cell->alpha_func;
                state.alpha_ref = cell->alpha_ref;
                surface.window_clip_enabled = cell->window;
                memset(&surface.window_clip, 0, sizeof surface.window_clip);
                if (cell->window) {     /* all but the cell's left quarter */
                    uint32_t x0 = (uint32_t)left + CELL / 4;
                    uint32_t x1 = (uint32_t)left + CELL - 1;
                    for (k = 0; k < NV2A_WINDOW_CLIP_COUNT; ++k) {
                        nv2a_window_clip_write(&surface.window_clip, 0, k, x0 | x1 << 16);
                        nv2a_window_clip_write(&surface.window_clip, 1, k, (SIZE - 1) << 16);
                    }
                }
                bruteforce_vulkan_test_xdraw(&surface, &batch);
            }
            CHECK(bruteforce_vulkan_test_readback(color_va), "read back random states");
            memcpy(drawn[form], pixels, sizeof drawn[form]);
        }
        for (y = 0; y < SIZE; ++y)
            for (x = 0; x < SIZE; ++x) {
                const unsigned cx = x % CELL, cy = y % CELL;
                const float u = (cx + 0.5f) / CELL, v = (cy + 0.5f) / CELL;
                float v0[4], v1[4], fog[4], t[4][4], out[4];
                uint32_t expected = 0;
                int visible = 1, value;
                unsigned c;
                cell = &cells[y / CELL * SIDE + x / CELL];
                for (c = 0; c < 4; ++c) {
                    v0[c] = cell->d0[0][c] + u * (cell->d0[1][c] - cell->d0[0][c]) +
                            v * (cell->d0[2][c] - cell->d0[0][c]);
                    v1[c] = cell->d1[0][c] + u * (cell->d1[1][c] - cell->d1[0][c]) +
                            v * (cell->d1[2][c] - cell->d1[0][c]);
                    fog[c] = cell->fogc[c];
                }
                fog[3] = cell->fog[0] + u * (cell->fog[1] - cell->fog[0]) +
                         v * (cell->fog[2] - cell->fog[0]);
                for (k = 0; k < 4; ++k) {
                    uint32_t mode = (cell->combiner.stage_program >> (k * 5)) & 0x1Fu;
                    for (c = 0; c < 4; ++c) {
                        float tc = cell->tc[0][c] + u * (cell->tc[1][c] - cell->tc[0][c]) +
                                   v * (cell->tc[2][c] - cell->tc[0][c]);
                        t[k][c] = mode == 0 && c == 3 ? 1.0f : 0.0f;
                        if (mode == 4)
                            t[k][c] = tc < 0.0f ? 0.0f : tc > 1.0f ? 1.0f : tc;
                        if (mode == 5 &&
                            ((cell->clip_modes >> (k * 4 + c)) & 1u ? tc >= 0.0f : tc < 0.0f))
                            visible = 0;
                    }
                    if (mode == 1 || mode == 3)
                        nv2a_rc_unpack(texels[k * CELL * CELL + cy * CELL + cx], t[k]);
                }
                nv2a_rc_eval(&cell->combiner, v0, v1, fog, t, out);
                value = (int)(out[3] * 255.0f + 0.5f);
                if (cell->alpha_test) {
                    int reference = (int)cell->alpha_ref;
                    uint32_t function = cell->alpha_func - 0x200u;
                    int sign = value < reference ? 1 : value == reference ? 2 : 4;
                    if (!(function & (uint32_t)sign))
                        visible = 0;
                }
                if (cell->window && cx < CELL / 4)
                    visible = 0;
                for (c = 0; c < 3; ++c)
                    expected |= (uint32_t)(out[c] * 255.0f + 0.5f) << (16 - c * 8);
                expected |= (uint32_t)value << 24;
                if (!visible)
                    expected = background;
                kept += visible != 0;
                ++total;
                for (form = 0; form < 2; ++form) {
                    unsigned difference = 0;
                    /* This mux mode tests the lowest bit of an 8-bit value,
                     * which the CPU may round the other way. */
                    if (form == 0 && !(cell->combiner.control & 0x100u))
                        continue;
                    for (c = 0; c < 4; ++c) {
                        int a = (drawn[form][y * SIZE + x] >> (c * 8)) & 0xFF;
                        int b = ((form ? drawn[0][y * SIZE + x] : expected) >> (c * 8)) & 0xFF;
                        unsigned d = (unsigned)abs(a - b);
                        if (d > difference)
                            difference = d;
                    }
                    if (difference > worst[form])
                        worst[form] = difference;
                    off_by_one[form] += difference == 1;
                    wrong[form] += difference > 1;
                }
            }
    }
    bruteforce_vulkan_test_fixed_shaders(1);
    bruteforce_vulkan_test_pipeline_stats(&pipelines[1], NULL, NULL);
    printf("%u pixel states, %u of %u pixels visible, %u pipelines\n",
           (unsigned)(STATES * ROUNDS), kept, total, pipelines[1] - pipelines[0]);
    for (form = 0; form < 2; ++form)
        printf("  %-42s %u pixels off by one, %u by more, at most %u\n",
               form ? "interpreter against fixed shaders:" : "fixed shaders against the CPU:",
               off_by_one[form], wrong[form], worst[form]);
    fflush(stdout);
    CHECK(kept > total / 4, "random states leave pixels to compare");
    /* A value on the edge of an alpha test or a mux may fall either way. */
    CHECK(wrong[0] <= total / 1000u, "fixed shaders draw what the CPU's combiners give");
    CHECK(wrong[1] <= total / 1000u, "fixed shaders draw what the interpreter does");
    CHECK(pipelines[1] - pipelines[0] > STATES * ROUNDS * 3 / 4,
          "each state gets a pixel shader of its own");
    return 1;
}

/* An instruction with random operands. With `exact`, only operations that every
 * IEEE machine rounds alike; otherwise the reciprocals, powers and logarithms
 * too, on operands read straight from an input. */
static void random_instruction(uint32_t words[4], int exact)
{
    static const uint8_t outputs[] = { 3, 4, 5, 9, 10, 11, 12 };
    uint32_t mac = random_bits() % 14u;
    uint32_t ilu = exact ? random_bits() % 2u : 1u + random_bits() % 7u;
    uint32_t kinds[3], i;

    for (i = 0; i < 3; ++i)             /* temporary, input, constant */
        kinds[i] = 1u + random_bits() % 3u;
    if (!exact) {
        mac = 0;
        kinds[2] = 2;
    }
    words[0] = 0;
    words[1] = ilu << 25 | mac << 21 | (random_bits() % 192u) << 13 |
               (random_bits() % 6u) << 9 | (random_bits() & 0x1FFu);
    words[2] = (random_bits() % 13u) << 28 | kinds[0] << 26 |
               (random_bits() & 0x1FFu) << 17 | (random_bits() % 13u) << 13 |
               kinds[1] << 11 | (random_bits() & 0x7FFu);
    words[3] = (random_bits() & 3u) << 30 | kinds[2] << 28 |
               (random_bits() & 0xFu) << 24 | (random_bits() % 13u) << 20 |
               (random_bits() & 0xFu) << 16 | (random_bits() & 0xFu) << 12 |
               1u << 11 | (uint32_t)outputs[random_bits() % sizeof outputs] << 3 |
               (random_bits() & 6u);
}

static float cpu_fog_factor(uint32_t mode, const float parameters[2], float depth)
{
    const float x = parameters[0], y = parameters[1];
    float value;
    if (mode == 0x800 || mode == 0x802)
        value = x + exp2f(depth * y * 16.0f) - 1.5f;
    else if (mode == 0x801 || mode == 0x803)
        value = x + exp2f(-depth * depth * y * y * 32.0f) - 1.5f;
    else
        value = x + depth * y - 1.0f;
    if (mode >= 0x802 && mode <= 0x804)
        value = fabsf(value);
    if (isnan(value))
        value = 1.0f;
    return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

/* How far apart two results are, relative to their size; 0 for two that are
 * both infinite or both not a number. */
static float result_error(float expected, float actual)
{
    float size = fabsf(expected) > 1.0f ? fabsf(expected) : 1.0f;
    if (isnan(expected) || isnan(actual))
        return isnan(expected) && isnan(actual) ? 0.0f : INFINITY;
    if (expected == actual)
        return 0.0f;
    return isinf(expected) || isinf(actual) ? INFINITY
                                            : fabsf(expected - actual) / size;
}

/*
 * Runs random vertex programs as shaders of their own and through the shader
 * that interprets them. Their outputs are compared with the CPU's interpreter,
 * and their pictures with each other.
 */
static int run_vertex_program_test(void)
{
    enum { PROGRAMS = 72, VERTICES = 36, INPUTS = 6, SIZE = 128 };
    static const uint32_t fog_modes[] = { 0, 0x2601, 0x800, 0x801, 0x802, 0x803, 0x804 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x100000;
    static float constants[192][4], inputs[VERTICES][INPUTS][4];
    static uint32_t drawn[2][SIZE * SIZE];
    static const uint32_t place[4] = {      /* oPos = v0 */
        0, (1u << 21) | 0x1Bu, 2u << 26, (0xFu << 12) | (1u << 11)
    };
    uint32_t program[40][4], indices[VERTICES], *pixels;
    Nv2aXVsOut out[2][VERTICES];
    Nv2aRenderState state = default_state();
    Nv2aSurface surface;
    Nv2aXVsBatch batch;
    float worst[2] = { 0.0f, 0.0f }, worst_other[2] = { 0.0f, 0.0f };
    unsigned values = 0, different = 0, covered = 0, changed = 0;
    unsigned pipelines[2], i, j, k, c, form;

    pixels = (uint32_t *)((uintptr_t)color_va + xbox_GetMemoryOffset());
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIZE;
    surface.pitch = SIZE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    set_clear_rect(0, 0, SIZE, SIZE);
    memset(&batch, 0, sizeof batch);
    batch.xb.state = &state;
    batch.xb.near_clip = 1;
    batch.xb.near_z = 0.0f;
    batch.program = program;
    batch.consts = constants;
    batch.inputs = inputs[0][0];
    batch.input_mask = (1u << INPUTS) - 1u;
    batch.ninputs = INPUTS;
    batch.nverts = VERTICES;
    batch.indices = indices;
    batch.nindices = VERTICES;
    batch.aa[0] = batch.aa[1] = 1.0f;
    for (i = 0; i < VERTICES; ++i)
        indices[i] = VERTICES - 1 - i;
    bruteforce_vulkan_test_pipeline_stats(&pipelines[0], NULL, NULL);
    nv2a_vsh_set_start_slot(0);
    for (i = 0; i < PROGRAMS; ++i) {
        const int exact = i % 3u != 0;
        const unsigned length = exact ? 2u + random_bits() % 38u : 2u + random_bits() % 6u;
        for (j = 0; j < 192; ++j) {
            for (c = 0; c < 4; ++c)
                constants[j][c] = random_unit() * 3.0f - 1.5f;
            nv2a_vsh_set_constant(j, constants[j]);
        }
        for (j = 0; j < VERTICES; ++j) {
            for (k = 0; k < INPUTS; ++k)
                for (c = 0; c < 4; ++c)
                    inputs[j][k][c] = random_bits() % 16u ? random_unit() * 4.0f - 2.0f : 0.0f;
            inputs[j][0][0] = random_unit() * SIZE;
            inputs[j][0][1] = random_unit() * SIZE;
            inputs[j][0][2] = random_unit() * 1000.0f - 100.0f;
            inputs[j][0][3] = random_bits() % 8u ? 0.5f + random_unit() : 0.0f;
        }
        for (j = 0; j < length; ++j)
            random_instruction(program[j], exact);
        /* The random part may read oPos but not move it. */
        memcpy(program[0], place, sizeof place);
        program[length - 1][3] |= 1u;                           /* FINAL */
        for (j = 0; j < length; ++j)
            nv2a_vsh_set_instruction(j, program[j]);
        batch.ninstr = length;
        batch.fog_mode = fog_modes[i % 7u];
        batch.fog_enable = batch.fog_mode != 0;
        batch.fog_param[0] = 1.0f + random_unit();
        batch.fog_param[1] = random_unit() * 0.25f - 0.125f;
        for (form = 0; form < 2; ++form) {
            bruteforce_vulkan_test_fixed_shaders(form == 0);
            bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
            CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &batch), "draw a random program");
            CHECK(bruteforce_vulkan_test_vsh_readback(out[form], VERTICES),
                  "read back a random program's outputs");
            CHECK(bruteforce_vulkan_test_readback(color_va), "read back its picture");
            memcpy(drawn[form], pixels, sizeof drawn[form]);
        }
        for (j = 0; j < SIZE * SIZE; ++j) {
            unsigned difference = 0;
            for (c = 0; c < 4; ++c) {
                int a = (drawn[0][j] >> (c * 8)) & 0xFF, b = (drawn[1][j] >> (c * 8)) & 0xFF;
                if ((unsigned)abs(a - b) > difference)
                    difference = (unsigned)abs(a - b);
            }
            covered += drawn[0][j] != 0xFF000000u;
            changed += difference > 1;
        }
        for (j = 0; j < VERTICES; ++j) {
            Nv2aVshOutput expected;
            float reference[8][4], fog;
            CHECK(nv2a_vsh_run((const float (*)[4])inputs[j], &expected), "run it on the CPU");
            fog = batch.fog_enable
                ? cpu_fog_factor(batch.fog_mode, batch.fog_param, expected.fog[0]) : 1.0f;
            memcpy(reference[0], expected.pos, sizeof reference[0]);
            if (reference[0][3] == 0.0f && !signbit(reference[0][3]))
                reference[0][3] = 1.0f;
            memcpy(reference[1], expected.d0, sizeof reference[1]);
            memcpy(reference[2], expected.d1, sizeof reference[2]);
            memcpy(reference[4], expected.tex, 4 * sizeof reference[4]);
            reference[3][0] = fog;
            for (form = 0; form < 2; ++form) {
                const float (*row)[4] = (const float (*)[4])&out[form][j];
                /* Without a w there is no way back from clip space. */
                for (k = reference[0][3] != 0.0f ? 0 : 1; k < 8; ++k)
                    for (c = 0; c < (k == 3 ? 1u : 4u); ++c) {
                        float error = result_error(reference[k][c], row[k][c]);
                        /* oPos passes through the screen and back; the fog
                         * unit has an exponential of its own. */
                        float *most = exact && k != 0 && k != 3 ? &worst[form]
                                                                : &worst_other[form];
                        if (error > *most)
                            *most = error;
                        values += form == 0;
                        different += form == 0 && error > 0.0f;
                    }
            }
        }
    }
    bruteforce_vulkan_test_fixed_shaders(1);
    bruteforce_vulkan_test_pipeline_stats(&pipelines[1], NULL, NULL);
    /* The last program again, as a new one that the driver refuses. */
    batch.fog_mode = 0x802;
    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "fixed-pipeline") == 0,
          "refuse shaders made for one state");
    for (form = 0; form < 2; ++form) {
        bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF000000, 0);
        CHECK(bruteforce_vulkan_test_draw_vsh(&surface, &batch), "draw it all the same");
        CHECK(bruteforce_vulkan_test_readback(color_va), "read back its picture");
        CHECK(memcmp(drawn[1], pixels, sizeof drawn[1]) == 0,
              "a refused shader leaves the picture to the interpreters");
        CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "") == 0, "stop refusing shaders");
    }
    bruteforce_vulkan_test_fixed_shaders(1);
    printf("%u vertex programs, %u outputs, %u unlike the CPU's; %u pipelines\n",
           (unsigned)PROGRAMS, values, different, pipelines[1] - pipelines[0]);
    for (form = 0; form < 2; ++form)
        printf("  %-28s largest error %.3g with exact operations, %.3g with the others\n",
               form ? "interpreted:" : "translated:", worst[form], worst_other[form]);
    printf("  %u pixels drawn, %u unlike the interpreter's by more than one\n",
           covered, changed);
    fflush(stdout);
    CHECK(pipelines[1] - pipelines[0] >= PROGRAMS, "each program gets a shader of its own");
    CHECK(worst[0] == 0.0f, "translated programs round as the CPU does");
    CHECK(worst_other[0] < 1e-3f, "translated programs approximate as the CPU does");
    CHECK(covered > PROGRAMS * 1000u && changed < covered / 1000u,
          "translated and interpreted programs draw the same pictures");
    return 1;
}

/* The shaders made for one draw state at a time, against the ones that
 * interpret any state and against the CPU. */
static int run_shader_tests(const char *xbe_path)
{
    BruteforceRendererStartupResult result;
    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(_putenv_s("RECOMP_GPU_VSH_VERIFY", "1") == 0,
          "keep each batch for its vertex outputs");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE)
        return 77;
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(run_vertex_program_test(), "run random vertex programs");
    CHECK(run_pixel_state_test(), "draw random pixel states");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "fixed shaders pass Vulkan validation");
    bruteforce_vulkan_shutdown();
    xbox_MemoryLayoutShutdown();
    puts("Vulkan shaders per draw state and vertex program: ok");
    return 1;
}

/* Milliseconds per draw: the fastest of three rounds with the wait for the GPU,
 * less the same readback after a single draw. A round is kept well below the two
 * seconds after which Windows resets a GPU. */
static double cost_of_draws(const Nv2aSurface *surface, const Nv2aXBatch *batch,
                            const Nv2aBatch *base, const Nv2aXVsBatch *program,
                            unsigned count)
{
    double best[2] = { 1e9, 1e9 };
    unsigned round, i, pass;
    for (round = 0; round < 4; ++round)
        for (pass = 0; pass < 2; ++pass) {
            unsigned draws = round && pass ? count : 1;
            double started = cost_ms(), elapsed;
            for (i = 0; i < draws; ++i) {
                if (program) {
                    if (!bruteforce_vulkan_test_draw_vsh(surface, program))
                        return -1.0;
                } else if (batch)
                    bruteforce_vulkan_test_xdraw(surface, batch);
                else
                    bruteforce_vulkan_test_draw(surface, base);
            }
            if (!bruteforce_vulkan_test_readback(surface->color_va))
                return -1.0;
            elapsed = cost_ms() - started;
            if (round == 1 && !pass && elapsed * count > 400.0)
                count = elapsed > 200.0 ? 2 : (unsigned)(400.0 / elapsed);
            if (round && elapsed < best[pass])      /* the first one warms up */
                best[pass] = elapsed;
        }
    return (best[1] - best[0]) / (count - 1);
}

/*
 * --cost: what a draw costs the GPU, apart from any title. Small quads show the
 * fixed cost of a draw, and quads that fill the picture the cost of its pixels.
 * It prints times and checks nothing about them.
 */
/* A grid of vertices that each run a vertex program of the given length, all
 * of them inside a few pixels. */
static int measure_vertex_programs(const Nv2aSurface *surface,
                                   const Nv2aRenderState *state,
                                   const Nv2aCombiner *combiner)
{
    enum { SIDE = 100, VERTICES = SIDE * SIDE };
    static const unsigned lengths[] = { 4, 16, 48, 128 };
    static uint32_t program[136][4];
    static float constants[192][4];
    static float inputs[VERTICES][2][4];
    static uint32_t indices[(SIDE - 1) * (SIDE - 1) * 6];
    static const uint32_t moves[2][4] = {
        { 0, (1u << 21) | 0x1Bu | (3u << 9), 2u << 26,
          (0xFu << 12) | (1u << 11) | (3u << 3) },
        { 0, (1u << 21) | 0x1Bu, 2u << 26,
          (0xFu << 12) | (1u << 11) | 1u },
    };
    Nv2aXVsBatch batch;
    unsigned i, x, y, count = 0;

    for (y = 0; y < SIDE; ++y)
        for (x = 0; x < SIDE; ++x) {
            float *input = inputs[y * SIDE + x][0];
            input[0] = 8.0f + 8.0f * x / SIDE;
            input[1] = 8.0f + 8.0f * y / SIDE;
            input[2] = 1000.0f;
            input[3] = 1.0f;
            input[4] = input[5] = input[6] = input[7] = 0.5f;
            if (x + 1 < SIDE && y + 1 < SIDE) {
                static const unsigned corners[6] = { 0, 1, SIDE, SIDE, 1, SIDE + 1 };
                for (i = 0; i < 6; ++i)
                    indices[count++] = y * SIDE + x + corners[i];
            }
        }
    memset(&batch, 0, sizeof batch);
    batch.xb.state = state;
    batch.xb.rc = combiner;
    batch.program = program;
    batch.consts = constants;
    batch.inputs = inputs[0][0];
    batch.input_mask = (1u << 0) | (1u << 3);
    batch.ninputs = 2;
    batch.nverts = VERTICES;
    batch.indices = indices;
    batch.nindices = count;
    batch.aa[0] = batch.aa[1] = 1.0f;
    printf("meshes of %u vertices and %u triangles in a few pixels\n",
           (unsigned)VERTICES, count / 3);
    for (i = 0; i < sizeof lengths / sizeof lengths[0]; ++i) {
        char name[40];
        double ms;
        for (x = 0; x + 2 < lengths[i]; ++x) {      /* r1 = r1 * c[x] + r1 */
            program[x][0] = 0;
            program[x][1] = 4u << 21 | (x % 96) << 13 | 0x1Bu;
            program[x][2] = 1u << 28 | 1u << 26 | 0x1Bu << 17 | 3u << 11 | 0x1Bu << 2;
            program[x][3] = 1u << 30 | 1u << 28 | 0xFu << 24 | 1u << 20;
        }
        memcpy(program[lengths[i] - 2], moves, sizeof moves);
        batch.ninstr = lengths[i];
        ms = cost_of_draws(surface, NULL, NULL, &batch, 20);
        CHECK(ms > -1.0, "measure vertex programs");
        snprintf(name, sizeof name, "%u instructions", lengths[i]);
        printf("  %-32s %9.2f us per draw, %8.3f ns per vertex\n", name,
               ms * 1e3, ms * 1e6 / VERTICES);
    }
    return 1;
}

/*
 * What a frame costs the renderer's own thread, apart from any title: draws that
 * each check one of many textures for changes, and the picture written back to
 * guest memory. The sizes follow scripted play on 2026-12-30: about 53 KB per
 * check, a few hundred textures, all inside one allocation of tens of megabytes.
 */
static int measure_frame_work(const Nv2aRenderState *state)
{
    enum { WIDTH = 640, HEIGHT = 480, TEXTURES = 160, SPACING = 0x10000,
           TEX_W = 128, TEX_H = 104, DRAWS = 800, ROUNDS = 8 };
    const uint32_t arena = XBOX_CONTIG_BASE + 0x800000;
    const uint32_t texture_va = arena + 0x1800000;
    Nv2aRenderState own = *state;
    Nv2aSurface surface;
    Nv2aXVertex quad[6];
    Nv2aXBatch batch;
    Nv2aCombiner combiner;
    double best[2] = { 1e9, 1e9 }, readback = 1e9, started, elapsed;
    unsigned i, round, textured;

    xbox_ContiguousClaim(arena, 40u << 20);
    for (i = 0; i < TEXTURES; ++i) {
        uint32_t *texels = (uint32_t *)((uintptr_t)texture_va + i * SPACING +
                                        xbox_GetMemoryOffset());
        unsigned texel;
        for (texel = 0; texel < TEX_W * TEX_H; ++texel)
            texels[texel] = 0xFF000000u | ((texel + i) * 2654435761u >> 8);
    }
    memset(&surface, 0, sizeof surface);
    surface.color_va = arena;
    surface.width = WIDTH;
    surface.height = HEIGHT;
    surface.pitch = WIDTH * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    own.zeta_va = arena + 0x200000;
    memset(quad, 0, sizeof quad);
    for (i = 0; i < 6; ++i) {
        unsigned corner = "012213"[i] - '0';
        quad[i].x = corner & 1 ? 2.0f : 0.0f;
        quad[i].y = corner & 2 ? 2.0f : 0.0f;
        quad[i].z = 1000.0f;
        quad[i].rhw = quad[i].fog = quad[i].tc[0][3] = 1.0f;
        quad[i].tc[0][0] = corner & 1 ? 1.0f : 0.0f;
        quad[i].tc[0][1] = corner & 2 ? 1.0f : 0.0f;
    }
    memset(&combiner, 0, sizeof combiner);
    combiner.control = 1;
    combiner.stage_program = 1;
    combiner.color_icw[0] = 8u << 24 | 0x20u << 16;
    combiner.color_ocw[0] = 0xCu << 8;
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &own;
    batch.rc = &combiner;
    batch.tex_normalized[0] = 1;
    batch.tex[0].width = TEX_W;
    batch.tex[0].height = TEX_H;
    batch.tex[0].pitch = TEX_W * 4;
    batch.tex[0].color = 0x12;
    batch.tex[0].addr_u = batch.tex[0].addr_v = 1;
    batch.tex[0].levels = 1;
    batch.tex[0].filter = (2u << 16) | (2u << 24);
    set_clear_rect(0, 0, 0x1000, 0x1000);
    bruteforce_vulkan_test_clear(&surface, &own, 0xF3, 0xFF000000, 0xFFFFFF00);
    for (round = 0; round < ROUNDS; ++round) {
        for (textured = 0; textured < 2; ++textured) {
            batch.tex_valid[0] = textured;
            started = cost_ms();
            for (i = 0; i < DRAWS; ++i) {
                batch.tex[0].offset = texture_va + i % TEXTURES * SPACING;
                bruteforce_vulkan_test_xdraw(&surface, &batch);
            }
            elapsed = cost_ms() - started;
            if (round && elapsed < best[textured])  /* the first one uploads */
                best[textured] = elapsed;
            CHECK(bruteforce_vulkan_test_readback(surface.color_va),
                  "read the measured picture back");
        }
        /* The GPU has nothing left to do here but this draw and the copy. */
        bruteforce_vulkan_test_xdraw(&surface, &batch);
        started = cost_ms();
        CHECK(bruteforce_vulkan_test_readback(surface.color_va),
              "read a finished picture back");
        elapsed = cost_ms() - started;
        if (round && elapsed < readback)
            readback = elapsed;
    }
    puts("work on the renderer's own thread, best of 7");
    printf("  %-32s %9.2f us per draw\n", "draw, no texture", best[0] * 1e3 / DRAWS);
    printf("  %-32s %9.2f us per draw\n", "draw, one texture of 53 KB",
           best[1] * 1e3 / DRAWS);
    printf("  %-32s %9.2f us\n", "one check for changes",
           (best[1] - best[0]) * 1e3 / DRAWS);
    printf("  %-32s %9.2f us\n", "one 640x480 picture read back", readback * 1e3);
    return 1;
}

static int run_cost_measurement(const char *xbe_path)
{
    enum { WIDTH = 640, HEIGHT = 480, TEXELS = 256 };
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x100000;
    const uint32_t depth_va = XBOX_CONTIG_BASE + 0x300000;
    const uint32_t texture_va = XBOX_CONTIG_BASE + 0x500000;
    static const struct { const char *name; unsigned stages, textures; } setups[] = {
        { "default combiner, no texture", 0, 0 },
        { "1 combiner stage, 1 texture", 1, 1 },
        { "2 combiner stages, 2 textures", 2, 2 },
        { "4 combiner stages, 3 textures", 4, 3 },
        { "8 combiner stages, 4 textures", 8, 4 },
    };
    BruteforceRendererStartupResult result;
    Nv2aRenderState state = default_state();
    Nv2aSurface surface;
    Nv2aXVertex quad[6];
    Nv2aVertex base_quad[6];
    Nv2aXBatch batch;
    Nv2aBatch base;
    Nv2aCombiner combiner;
    uint32_t *texels, pw = 0, ph = 0;
    double pixels;
    unsigned i, stage, size;

    if (!initialize_memory(xbe_path))
        return 0;
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE)
        return 77;
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    texels = (uint32_t *)((uintptr_t)texture_va + xbox_GetMemoryOffset());
    for (i = 0; i < TEXELS * TEXELS; ++i)
        texels[i] = 0xFF000000u | (i * 2654435761u >> 8);
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = WIDTH;
    surface.height = HEIGHT;
    surface.pitch = WIDTH * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    state.zeta_va = depth_va;
    state.depth_test_enable = 1;
    state.depth_write = 1;
    state.depth_func = 0x203;                       /* less or equal */
    set_clear_rect(0, 0, 0x1000, 0x1000);
    bruteforce_vulkan_test_clear(&surface, &state, 0xF3, 0xFF000000, 0xFFFFFF00);
    CHECK(bruteforce_vulkan_test_surface_size(color_va, &pw, &ph), "find the drawn size");
    pixels = (double)pw * ph;
    printf("cost of draws into %ux%u pixels with depth\n", pw, ph);
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    batch.rc = &combiner;
    for (stage = 0; stage < 4; ++stage) {
        Nv2aTexture *texture = &batch.tex[stage];
        texture->offset = texture_va;
        texture->width = texture->height = TEXELS;
        texture->pitch = TEXELS * 4;
        texture->color = 0x12;
        texture->addr_u = texture->addr_v = 1;
        texture->levels = 1;
        texture->filter = (2u << 16) | (2u << 24);
        batch.tex_normalized[stage] = 1;
    }
    memset(&base, 0, sizeof base);
    base.vertices = base_quad;
    base.count = 6;
    base.state = &state;
    for (size = 0; size < 2; ++size) {
        const float right = size ? (float)WIDTH : 2.0f;
        const float bottom = size ? (float)HEIGHT : 2.0f;
        const unsigned count = size ? 50 : 1000;
        double ms;
        make_quad(base_quad, 0.0f, 0.0f, right, bottom, 1000.0f, 0xFF808080u);
        memset(quad, 0, sizeof quad);
        for (i = 0; i < 6; ++i) {
            unsigned corner = "012213"[i] - '0';
            quad[i].x = corner & 1 ? right : 0.0f;
            quad[i].y = corner & 2 ? bottom : 0.0f;
            quad[i].z = 1000.0f;
            quad[i].rhw = 1.0f;
            quad[i].fog = 1.0f;
            quad[i].d0[0] = quad[i].d0[1] = quad[i].d0[2] = quad[i].d0[3] = 0.5f;
            for (stage = 0; stage < 4; ++stage) {
                quad[i].tc[stage][0] = corner & 1 ? 4.0f : 0.0f;
                quad[i].tc[stage][1] = corner & 2 ? 3.0f : 0.0f;
                quad[i].tc[stage][3] = 1.0f;
            }
        }
        puts(size ? "quads over the whole picture" : "quads of 2x2 guest pixels");
        ms = cost_of_draws(&surface, NULL, &base, NULL, count);
        CHECK(ms > -1.0, "measure plain draws");
        printf("  %-32s %9.2f us per draw", "plain shader", ms * 1e3);
        printf(size ? ", %8.3f ns per pixel\n" : "\n", ms * 1e6 / pixels);
        for (i = 0; i < sizeof setups / sizeof setups[0]; ++i) {
            memset(&combiner, 0, sizeof combiner);
            combiner.control = setups[i].stages ? setups[i].stages : 1;
            for (stage = 0; stage < 4; ++stage) {
                batch.tex_valid[stage] = stage < setups[i].textures;
                if (stage < setups[i].textures)
                    combiner.stage_program |= 1u << (stage * 5);
            }
            for (stage = 0; stage < combiner.control; ++stage) {
                /* r0 = previous * texture (or diffuse) + diffuse * half */
                uint32_t texture = setups[i].textures
                                 ? 8u + stage % setups[i].textures : 4u;
                uint32_t previous = stage ? 0xCu : 4u;
                combiner.color_icw[stage] = previous << 24 | texture << 16 | 0x0400u | 0x24u;
                combiner.alpha_icw[stage] = (0x10u | previous) << 24 | (0x10u | texture) << 16;
                combiner.color_ocw[stage] = 0xCu << 8;
                combiner.alpha_ocw[stage] = 0xCu << 8;
            }
            ms = cost_of_draws(&surface, &batch, NULL, NULL, count);
            CHECK(ms > -1.0, "measure combiner draws");
            printf("  %-32s %9.2f us per draw", setups[i].name, ms * 1e3);
            printf(size ? ", %8.3f ns per pixel\n" : "\n", ms * 1e6 / pixels);
        }
    }
    if (!measure_vertex_programs(&surface, &state, NULL))
        return 0;
    if (!measure_frame_work(&state))
        return 0;
    fflush(stdout);
    bruteforce_vulkan_shutdown();
    xbox_MemoryLayoutShutdown();
    return 1;
}

/* The window's side of run_present_pace: shows the newest flip again and again,
 * as the framework's window thread does while the game draws. */
static struct {
    HANDLE ready;
    volatile LONG64 flipped;            /* the newest published frame */
    volatile LONG64 presents, longest;  /* calls; ticks of the longest one */
    volatile LONG64 repeated, unseen;   /* refreshes without a new frame; frames not shown */
    volatile LONG stop, failed;
} s_pace;

static DWORD WINAPI pace_window_thread(LPVOID unused)
{
    enum { SIDE = 4 };
    static const char class_name[] = "BruteForceVulkanPaceFixture";
    static uint32_t cpu[SIDE * SIDE];
    WNDCLASSA window_class;
    LONG64 shown = 0;
    HWND window;
    (void)unused;
    memset(&window_class, 0, sizeof window_class);
    window_class.lpfnWndProc = vulkan_present_window_proc;
    window_class.hInstance = GetModuleHandleA(NULL);
    window_class.lpszClassName = class_name;
    RegisterClassA(&window_class);
    window = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, class_name,
                             "Vulkan pace fixture", WS_POPUP | WS_VISIBLE, 0, 0, 320, 240,
                             NULL, NULL, window_class.hInstance, NULL);
    if (!window || recomp_present_provider_initialize(window, SIDE, SIDE) != 1)
        InterlockedExchange(&s_pace.failed, 1);
    SetEvent(s_pace.ready);
    while (!s_pace.failed && !s_pace.stop) {
        LARGE_INTEGER start, end;
        LONG64 flipped = s_pace.flipped;
        pump_window_messages();
        if (flipped == shown)
            InterlockedIncrement64(&s_pace.repeated);
        else
            InterlockedAdd64(&s_pace.unseen, flipped - shown - 1);
        shown = flipped;
        QueryPerformanceCounter(&start);
        if (recomp_present_provider_present(cpu, SIDE, SIDE, 1, (uint64_t)flipped) < 0)
            InterlockedExchange(&s_pace.failed, 1);
        QueryPerformanceCounter(&end);
        if (end.QuadPart - start.QuadPart > s_pace.longest)
            s_pace.longest = end.QuadPart - start.QuadPart;
        InterlockedIncrement64(&s_pace.presents);
    }
    recomp_present_provider_shutdown();
    if (window)
        DestroyWindow(window);
    UnregisterClassA(class_name, window_class.hInstance);
    return 0;
}

/*
 * How many frames a second the renderer finishes while another thread shows
 * them in a window. The renderer must not wait for the display: what it finishes
 * before the next refresh is the game's time. With the frame rate limit, each
 * refresh should show one new frame, whatever a frame takes up to a refresh.
 * As a test, VSync on and nothing to draw; to measure (--pace), also VSync off
 * and more and more to draw.
 */
static int run_present_pace(const char *xbe_path, int measure)
{
    enum { SIDE = 640 };
    static const unsigned layers[] = { 0, 40, 160, 320 };
    const double length = measure ? 1.5 : 0.4;
    const unsigned loads = measure ? sizeof layers / sizeof layers[0] : 5;   /* or tries */
    const uint32_t color_va = XBOX_CONTIG_BASE + 0x100000;
    Nv2aRenderState state = default_state();
    BruteforceRendererStartupResult result;
    Nv2aSurface surface;
    Nv2aVertex quad[6];
    Nv2aBatch batch;
    LARGE_INTEGER frequency;
    enum { NO_VSYNC, VSYNC, LIMITED };
    const double rate = gpu_frame_limit_screen_rate();
    unsigned mode, load;

    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "1") == 0, "present with Vulkan");
    QueryPerformanceFrequency(&frequency);
    memset(&surface, 0, sizeof surface);
    surface.color_va = color_va;
    surface.width = surface.height = SIDE;
    surface.pitch = SIDE * 4;
    surface.bytes_per_pixel = 4;
    surface.aa_sx = surface.aa_sy = 1;
    memset(&batch, 0, sizeof batch);
    batch.vertices = quad;
    batch.count = 6;
    batch.state = &state;
    state.blend_enable = 1;
    state.blend_src = 0x302;
    state.blend_dst = 0x303;
    make_quad(quad, 0, 0, SIDE, SIDE, 0, 0x10FFFFFFu);
    for (mode = measure ? NO_VSYNC : VSYNC; mode <= (rate > 0 ? LIMITED : VSYNC); ++mode) {
        HANDLE thread;
        uint64_t frame = 1;
        double flips = 0, shown = 0, uneven = 0;

        CHECK(_putenv_s("RECOMP_PRESENT_VSYNC", mode ? "1" : "0") == 0, "set VSync");
        CHECK(_putenv_s("RECOMP_GPU_FRAME_LIMIT", mode == LIMITED ? "refresh" : "") == 0,
              "set the frame rate limit");
        result = bruteforce_vulkan_install(NULL);
        if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE)
            return 77;
        CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
        memset(&s_pace, 0, sizeof s_pace);
        s_pace.ready = CreateEventA(NULL, TRUE, FALSE, NULL);
        bruteforce_vulkan_present_test_next_frame(frame);
        thread = CreateThread(NULL, 0, pace_window_thread, NULL, 0, NULL);
        CHECK(s_pace.ready && thread, "start the window's thread");
        WaitForSingleObject(s_pace.ready, INFINITE);
        for (load = 0; load < loads && !s_pace.failed; ++load) {
            LARGE_INTEGER start, now, before;
            LONG64 presents, repeated, unseen;
            uint64_t first;
            double seconds, longest = 0;
            unsigned i, warm;

            for (warm = 0; warm < 2; ++warm) {
                s_pace.longest = 0;
                presents = s_pace.presents;
                repeated = s_pace.repeated;
                unseen = s_pace.unseen;
                first = frame;
                longest = 0;
                QueryPerformanceCounter(&start);
                do {
                    QueryPerformanceCounter(&before);
                    bruteforce_vulkan_test_clear(&surface, &state, 0xF0, 0xFF204060u, 0);
                    for (i = 0; i < (measure ? layers[load] : 0); ++i)
                        bruteforce_vulkan_test_draw(&surface, &batch);
                    CHECK(bruteforce_vulkan_test_flip_readback(color_va), "publish a frame");
                    bruteforce_vulkan_present_test_next_frame(frame + 1);
                    if (mode == LIMITED)        /* the game's own work, 0 to 0.6 refreshes */
                        do
                            QueryPerformanceCounter(&now);
                        while ((double)(now.QuadPart - before.QuadPart) * rate <
                               0.1 * (frame * 5 % 7) * frequency.QuadPart);
                    InterlockedExchange64(&s_pace.flipped, (LONG64)frame++);
                    bruteforce_vulkan_test_flip();
                    QueryPerformanceCounter(&now);
                    seconds = (double)(now.QuadPart - before.QuadPart) / frequency.QuadPart;
                    if (seconds > longest)
                        longest = seconds;
                    seconds = (double)(now.QuadPart - start.QuadPart) / frequency.QuadPart;
                } while (seconds < (warm ? length : 0.2));
            }
            flips = (frame - first) / seconds;
            shown = (s_pace.presents - presents) / seconds;
            repeated = s_pace.repeated - repeated;
            unseen = s_pace.unseen - unseen;
            uneven = (double)(repeated + unseen) / (s_pace.presents - presents);
            printf("%s, %3u layers: %7.1f flips/s (longest %6.2f ms), %7.1f presents/s"
                   " (longest %6.2f ms), %lld repeated, %lld frames unseen\n",
                   mode == LIMITED ? "limited " : mode ? "VSync   " : "no VSync",
                   measure ? layers[load] : 0, flips, longest * 1000, shown,
                   1000.0 * s_pace.longest / frequency.QuadPart, repeated, unseen);
            /* Another program can take the CPU for a moment: only the limit's
             * check is tried again. */
            if (!measure && (mode != LIMITED || (flips > rate * 0.97 && uneven < 0.1)))
                break;
        }
        InterlockedExchange(&s_pace.stop, 1);
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
        CloseHandle(s_pace.ready);
        CHECK(!s_pace.failed, "the window's thread presented");
        /* Where no refresh holds the window back, there is nothing to compare. */
        if (!measure && shown < 600 && mode == VSYNC)
            CHECK(flips > shown * 2, "VSync does not make the renderer wait for the display");
        if (!measure && mode == LIMITED)
            CHECK(load < loads && flips < rate * 1.05,
                  "with the frame rate limit, every refresh shows one new frame");
        bruteforce_vulkan_present_test_next_frame(0);
        CHECK(bruteforce_vulkan_test_validation_errors() == 0, "no validation errors");
        bruteforce_vulkan_shutdown();
    }
    xbox_MemoryLayoutShutdown();
    return 1;
}

static int run_tests(const char *xbe_path)
{
    BruteforceRendererStartupResult result;
    char frame_time[MAX_PATH];
    char step_gate[MAX_PATH];
    char in_place[8] = "";
    int stepped, timed;
    if (getenv("RECOMP_GPU_COMPARE_IN_PLACE"))      /* kept for the whole fixture */
        snprintf(in_place, sizeof in_place, "%s", getenv("RECOMP_GPU_COMPARE_IN_PLACE"));
    if (!initialize_memory(xbe_path))
        return 0;
    CHECK(_putenv_s("RECOMP_PRESENT_VSYNC", "invalid") == 0,
          "set invalid Vulkan presentation pacing option");
    CHECK(!bruteforce_vulkan_present_test_parse_options(),
          "reject invalid Vulkan presentation pacing option");
    CHECK(_putenv_s("RECOMP_PRESENT_VSYNC", "") == 0,
          "clear invalid Vulkan presentation pacing option");
    CHECK(_putenv_s("RECOMP_PRESENT_FILTER", "invalid") == 0,
          "set invalid Vulkan presentation filter option");
    CHECK(!bruteforce_vulkan_present_test_parse_options(),
          "reject invalid Vulkan presentation filter option");
    CHECK(_putenv_s("RECOMP_PRESENT_FILTER", "fsr1") == 0,
          "set the D3D11 presenter's FSR 1 filter option");
    CHECK(bruteforce_vulkan_present_test_parse_options(),
          "accept the D3D11 presenter's FSR 1 filter option and keep linear");
    CHECK(_putenv_s("RECOMP_PRESENT_FILTER", "") == 0,
          "clear invalid Vulkan presentation filter option");
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "invalid") == 0,
          "set invalid Vulkan presentation option");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
          "invalid Vulkan presentation option fails before startup");
    CHECK(!bruteforce_vulkan_test_installed(),
          "invalid Vulkan presentation option does not register");
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "0") == 0,
          "replace the invalid Vulkan presentation option");
    CHECK(_putenv_s("RECOMP_GPU_SCALE", "native") == 0 &&
          _putenv_s("RECOMP_GPU_OUTPUT", "100x100") == 0,
          "request a native output below the supported scale");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
          "unsupported native output fails before Vulkan startup");
    CHECK(!bruteforce_vulkan_test_installed(),
          "unsupported native output does not register");
    CHECK(_putenv_s("RECOMP_GPU_OUTPUT", "") == 0 &&
          _putenv_s("RECOMP_GPU_SCALE_RATIO", "3") == 0, "request an unknown scale ratio");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
          !bruteforce_vulkan_test_installed(),
          "an unknown scale ratio fails before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_SCALE_RATIO", "") == 0 &&
          _putenv_s("RECOMP_GPU_SCALE_STEPS", "1,2") == 0, "request steps without a gate");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
          !bruteforce_vulkan_test_installed(),
          "steps without a gate fail before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_SCALE_STEPS", "") == 0 &&
          _putenv_s("RECOMP_GPU_UPSCALE_MIP_BIAS", "1") == 0, "request a positive bias");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
          !bruteforce_vulkan_test_installed(),
          "a positive upscaling bias fails before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_COMPARE_IN_PLACE", "yes") == 0, "request an unknown comparison");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
          !bruteforce_vulkan_test_installed(),
          "an unknown comparison option fails before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_COMPARE_IN_PLACE", in_place) == 0, "restore the comparison");
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE_MIP_BIAS", "") == 0, "clear the upscaling bias");
    CHECK(_putenv_s("RECOMP_GPU_FRAME_LIMIT", "60") == 0, "request an unknown frame rate limit");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
          !bruteforce_vulkan_test_installed(),
          "an unknown frame rate limit fails before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_FRAME_LIMIT", "") == 0, "clear the frame rate limit");
    CHECK(_putenv_s("RECOMP_GPU_SCALE", "11") == 0,
          "request an out-of-range render scale");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
          "invalid render scale fails before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_SCALE", "") == 0, "clear render scale");
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "bicubic") == 0, "request an unknown upscale filter");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
          !bruteforce_vulkan_test_installed(),
          "invalid upscale filter fails before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "fsr1") == 0 &&
          _putenv_s("RECOMP_GPU_FSR_SHARPNESS", "3") == 0,
          "request an out-of-range FSR 1 sharpness");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION &&
          !bruteforce_vulkan_test_installed(),
          "invalid FSR 1 sharpness fails before Vulkan startup");
    CHECK(_putenv_s("RECOMP_GPU_UPSCALE", "") == 0 &&
          _putenv_s("RECOMP_GPU_FSR_SHARPNESS", "") == 0, "clear upscale options");
    CHECK(_putenv_s("RECOMP_GPU_MIPS", "invalid") == 0,
          "set invalid mip option");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
          "invalid mip option fails before Vulkan startup");
    CHECK(!bruteforce_vulkan_test_installed(),
          "invalid mip option does not register");
    CHECK(_putenv_s("RECOMP_GPU_MIPS", "0") == 0,
          "disable mip sampling for startup failure tests");
    CHECK(run_option_matrix_tests(), "pin the Vulkan option matrix");
    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "loader") == 0,
          "set failure injection");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE,
          "injected loader failure is unavailable");
    CHECK(!bruteforce_vulkan_test_installed(), "failed startup does not register");
    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "probe-pipeline") == 0,
          "set probe failure injection");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
          "injected probe failure is an initialization failure");
    CHECK(!bruteforce_vulkan_test_installed(),
          "probe failure leaves no partial registration");
    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "graphics-pipeline") == 0,
          "set graphics pipeline failure injection");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
          "graphics pipeline failure is an initialization failure");
    CHECK(!bruteforce_vulkan_test_installed(),
          "graphics pipeline failure rolls startup back");
    CHECK(_putenv_s("BRUTEFORCE_VULKAN_TEST_FAIL", "") == 0,
          "clear failure injection");
    CHECK(_putenv_s("RECOMP_GPU_MIPS", "1") == 0,
          "enable Vulkan mip sampling");
    CHECK(_putenv_s("RECOMP_GPU_VSH_VERIFY", "1") == 0,
          "enable Vulkan vertex-program verification");
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "") == 0,
          "leave Vulkan presentation at its default");
    CHECK(_putenv_s("RECOMP_PRESENT_VSYNC", "1") == 0,
          "enable FIFO Vulkan presentation");
    CHECK(_putenv_s("RECOMP_PRESENT_FILTER", "point") == 0,
          "enable point-filtered Vulkan presentation");
    CHECK(set_launcher_option_values(1),
          "send the launcher values for options Vulkan leaves off or ignores");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE) {
        fprintf(stderr, "SKIP: Vulkan unavailable at %s: %s\n",
                result.stage, result.reason);
        xbox_MemoryLayoutShutdown();
        return 77;
    }
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(bruteforce_vulkan_test_installed(), "successful startup registers");
    CHECK(bruteforce_vulkan_test_native_present(), "Vulkan presents by default");
    CHECK(run_render_test(), "run Vulkan rendering fixture");
    CHECK(run_layout_change_test(0), "run surface layout changes");
    CHECK(run_polygon_offset_test(), "offset polygons");
    CHECK(run_depth_only_clear_test(), "clear depth alone");
    CHECK(run_depth_as_color_test(0), "read depth as color");
    CHECK(run_shadow_map_test(1), "read a shadow map");
    CHECK(!bruteforce_vulkan_test_texture_aniso(),
          "RECOMP_GPU_ANISO=0 leaves anisotropy off");
    CHECK(run_aniso_probe_test(0), "run the isotropic mip probe");
    CHECK(run_presentation_test(), "run Vulkan presentation fixture");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "Vulkan validation reported no errors");
    bruteforce_vulkan_shutdown();
    CHECK(!bruteforce_vulkan_test_installed(), "shutdown removes registration");
    CHECK(run_repeated_present_fixture(), "repeat Vulkan frames");
    CHECK(set_launcher_option_values(0),
          "clear the launcher values for options Vulkan leaves off or ignores");
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "0") == 0,
          "disable Vulkan presentation provider");
    CHECK(_putenv_s("RECOMP_PRESENT_VSYNC", "") == 0,
          "clear Vulkan presentation pacing option");
    CHECK(_putenv_s("RECOMP_PRESENT_FILTER", "") == 0,
          "clear Vulkan presentation filter option");
    CHECK(_putenv_s("RECOMP_GPU_VSH_VERIFY", "") == 0,
          "clear Vulkan vertex-program verification");
    CHECK(_putenv_s("RECOMP_GPU_ZPASS", "async") == 0,
          "enable asynchronous Vulkan visibility reports");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(!bruteforce_vulkan_test_native_present(),
          "RECOMP_VULKAN_PRESENT=0 keeps the CPU-presented diagnostic");
    CHECK(run_async_visibility_test(),
          "run asynchronous Vulkan visibility fixture");
    CHECK(bruteforce_vulkan_test_validation_errors() == 0,
          "asynchronous Vulkan visibility reported no validation errors");
    bruteforce_vulkan_shutdown();
    CHECK(_putenv_s("RECOMP_GPU_ZPASS", "") == 0,
          "clear asynchronous Vulkan visibility reports");
    CHECK(_putenv_s("RECOMP_GPU_ANISO", "1") == 0 &&
          _putenv_s("RECOMP_GPU_MIPS", "0") == 0,
          "request anisotropy without mip sampling");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(!bruteforce_vulkan_test_texture_aniso(),
          "anisotropy is inactive without mip sampling, as on D3D11");
    bruteforce_vulkan_shutdown();
    CHECK(_putenv_s("RECOMP_GPU_MIPS", "1") == 0, "enable mip sampling for anisotropy");
    result = bruteforce_vulkan_install(NULL);
    if (result.status == BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE &&
        strstr(result.reason, "samplerAnisotropy")) {
        printf("SKIP: anisotropy probe: %s\n", result.reason);
    } else {
        CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
        CHECK(bruteforce_vulkan_test_texture_aniso(),
              "RECOMP_GPU_ANISO=1 with mips enables anisotropy");
        CHECK(run_aniso_probe_test(1), "run the anisotropic mip probe");
        CHECK(bruteforce_vulkan_test_validation_errors() == 0,
              "anisotropic sampling reported no validation errors");
        bruteforce_vulkan_shutdown();
    }
    CHECK(_putenv_s("RECOMP_GPU_ANISO", "") == 0, "clear the anisotropy option");
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "1") == 0,
          "enable the presenter for the filter fixture");
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(run_present_filter_test(), "run the Vulkan presentation filter fixture");
    bruteforce_vulkan_shutdown();
    result = bruteforce_vulkan_install(NULL);
    CHECK(result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS, result.reason);
    CHECK(run_present_filter_failure_test(),
          "run the Vulkan presentation filter failure fixture");
    bruteforce_vulkan_shutdown();
    CHECK(_putenv_s("RECOMP_VULKAN_PRESENT", "0") == 0,
          "disable the presenter after the filter fixture");
    xbox_MemoryLayoutShutdown();
    CHECK(_putenv_s("RECOMP_GPU_MIPS", "") == 0,
          "clear Vulkan mip sampling");
    puts("Vulkan clear/draw/readback: ok");
    CHECK(run_child(xbe_path, "2", "--scaled", "scaled"),
          "run scaled Vulkan fixture");
    CHECK(run_child(xbe_path, "native", "--native", "native-scale"),
          "run native-scale Vulkan fixture");
    CHECK(run_child(xbe_path, "", "--shaders", "shader"), "run Vulkan shader fixture");
    CHECK(run_child(xbe_path, "", "--present-wait", "present-wait"),
          "draw while the window waits for the display");
    CHECK(_putenv_s("RECOMP_GPU_SCALE_RATIO", "2") == 0 &&
          _putenv_s("RECOMP_GPU_MIPS", "1") == 0 &&
          _putenv_s("RECOMP_GPU_UPSCALE_MIP_BIAS", "auto") == 0,
          "select the ratio and the upscaling bias");
    CHECK(GetTempPathA(sizeof step_gate, step_gate) < sizeof step_gate - 64,
          "locate the temporary directory");
    snprintf(step_gate + strlen(step_gate), 64, "bruteforce-vulkan-steps-%lu.gate",
             (unsigned long)GetCurrentProcessId());
    CHECK(_putenv_s("RECOMP_GPU_SCALE_STEPS", "1,1.5") == 0 &&
          _putenv_s("RECOMP_GPU_SCALE_STEP_FLIPS", "2") == 0 &&
          _putenv_s("RECOMP_GPU_SCALE_STEP_GATE", step_gate) == 0, "select the steps");
    stepped = run_child(xbe_path, "native", "--ratio", "scale-ratio");
    remove(step_gate);
    CHECK(stepped, "run scale-ratio Vulkan fixture");
    CHECK(_putenv_s("RECOMP_GPU_SCALE_STEPS", "") == 0 &&
          _putenv_s("RECOMP_GPU_SCALE_STEP_FLIPS", "") == 0 &&
          _putenv_s("RECOMP_GPU_SCALE_STEP_GATE", "") == 0, "clear the steps");
    CHECK(_putenv_s("RECOMP_GPU_SCALE_RATIO", "") == 0 &&
          _putenv_s("RECOMP_GPU_MIPS", "") == 0 &&
          _putenv_s("RECOMP_GPU_UPSCALE_MIP_BIAS", "") == 0,
          "clear the ratio and the upscaling bias");
    CHECK(GetTempPathA(sizeof frame_time, frame_time) < sizeof frame_time - 64,
          "locate the temporary directory");
    snprintf(frame_time + strlen(frame_time), 64, "bruteforce-vulkan-frame-time-%lu.csv",
             (unsigned long)GetCurrentProcessId());
    CHECK(_putenv_s("RECOMP_GPU_FRAME_TIME", frame_time) == 0 &&
          _putenv_s("RECOMP_GPU_FRAME_TIME_MS", "0") == 0,
          "request GPU frame times for each flip");
    timed = run_child(xbe_path, "4", "--time", "frame-time");
    remove(frame_time);
    CHECK(timed, "run frame-time Vulkan fixture");
    CHECK(_putenv_s("RECOMP_GPU_FRAME_TIME", "") == 0 &&
          _putenv_s("RECOMP_GPU_FRAME_TIME_MS", "") == 0, "clear GPU frame times");
    CHECK(_putenv_s("RECOMP_GPU_DRAW_CENSUS", frame_time) == 0, "request the draw census");
    timed = run_child(xbe_path, "2", "--census", "draw-census");
    remove(frame_time);
    CHECK(timed, "run draw-census Vulkan fixture");
    CHECK(_putenv_s("RECOMP_GPU_ZPASS", "async") == 0, "select asynchronous visibility");
    timed = run_child(xbe_path, "2", "--census", "asynchronous draw-census");
    remove(frame_time);
    CHECK(timed, "run asynchronous draw-census Vulkan fixture");
    CHECK(_putenv_s("RECOMP_GPU_ZPASS", "") == 0 &&
          _putenv_s("RECOMP_GPU_DRAW_CENSUS", "") == 0, "clear the draw census");
    return 1;
}

int main(int argc, char **argv)
{
    int result;
    /* Fixtures that need the presenter turn it on themselves. */
    if (!getenv("RECOMP_VULKAN_PRESENT"))
        (void)_putenv_s("RECOMP_VULKAN_PRESENT", "0");
    /* run_layout_change_test frees guest memory and gets its address again. */
    (void)_putenv_s("RECOMP_HEAP_RECLAIM", "1");
    if (argc == 3 && strcmp(argv[2], "--scaled") == 0)
        result = run_scaled_tests(argv[1]);
    else if (argc == 3 && strcmp(argv[2], "--native") == 0)
        result = run_native_tests(argv[1]);
    else if (argc == 3 && strcmp(argv[2], "--ratio") == 0)
        result = run_ratio_tests(argv[1]);
    else if (argc == 3 && strcmp(argv[2], "--time") == 0)
        result = run_frame_time_tests(argv[1]);
    else if (argc == 3 && strcmp(argv[2], "--census") == 0)
        result = run_census_tests(argv[1]);
    else if (argc == 3 && strcmp(argv[2], "--shaders") == 0)
        result = run_shader_tests(argv[1]);
    else if (argc == 3 && strcmp(argv[2], "--cost") == 0)
        result = run_cost_measurement(argv[1]);
    else if (argc == 3 && strcmp(argv[2], "--pace") == 0)
        result = run_present_pace(argv[1], 1);
    else if (argc == 3 && strcmp(argv[2], "--present-wait") == 0)
        result = run_present_pace(argv[1], 0);
    else if (argc != 2) {
        fprintf(stderr, "usage: vulkan_test <synthetic.xbe>"
                        " [--scaled|--native|--ratio|--time|--census|--shaders|--present-wait|--cost|--pace]\n");
        return 2;
    } else
        result = run_tests(argv[1]);
    if (result == 77)
        return 77;
    if (!result)
        return 1;
    return 0;
}
