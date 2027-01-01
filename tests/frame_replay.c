/* Replays a recorded frame (nv2a_frame_record.h) on the renderer that
 * RECOMP_GPU names and writes its picture, so that the CPU, Direct3D 11 and
 * Vulkan renderers can be compared on exactly the same input. tools/
 * frame_replay.py runs it; see docs/DEVELOPMENT.md. */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kernel.h"
#include "nv2a_backend.h"
#include "nv2a_backend_ext.h"
#include "nv2a_frame_record.h"
#include "xbox_memory_layout.h"
#include "gpu/d3d11_backend.h"
#include "gpu/render_scale.h"
#include "gpu/renderer_startup.h"
#include "gpu/vulkan_backend.h"

typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t va) { (void)va; return NULL; }
recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }

enum Renderer { RENDERER_CPU, RENDERER_D3D11, RENDERER_VULKAN };
#define MAX_TRACES 8

typedef struct Target {
    uint32_t va, x, y, width, height, pitch, bytes_per_pixel;
} Target;

static struct {
    enum Renderer renderer;
    const char *prefix;
    Target target;              /* the largest drawn to since the last flip */
    uint32_t draws, pass;       /* draws and clears */
    uint32_t primitives;        /* draws alone */
    uint32_t dump_draw;         /* write the picture after this draw, and stop */
    int pending;                /* a draw has been handed to the executor */
    int failed;
    struct { uint32_t x, y, last; int seen; } traces[MAX_TRACES];
    unsigned trace_count;
} s;

static int initialize_memory(const char *path)
{
    FILE *file = fopen(path, "rb");
    unsigned char *image = NULL;
    long length = 0;
    int ok = file && fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 &&
             fseek(file, 0, SEEK_SET) == 0 && (image = malloc((size_t)length)) != NULL &&
             fread(image, 1, (size_t)length, file) == (size_t)length &&
             xbox_MemoryLayoutInit(image, (size_t)length);
    if (file)
        fclose(file);
    free(image);
    if (!ok)
        fprintf(stderr, "cannot set up guest memory from %s\n", path);
    return ok;
}

static int install_renderer(void)
{
    const char *gpu = getenv("RECOMP_GPU");

    if (!gpu || !*gpu || strcmp(gpu, "cpu") == 0)
        return 1;
    if (strcmp(gpu, "d3d11") == 0) {
        s.renderer = RENDERER_D3D11;
        return bruteforce_d3d11_install();
    }
    if (strcmp(gpu, "vulkan") == 0) {
        BruteforceRendererStartupResult result = bruteforce_vulkan_install(NULL);
        s.renderer = RENDERER_VULKAN;
        if (result.status == BRUTEFORCE_RENDERER_STARTUP_SUCCESS)
            return 1;
        fprintf(stderr, "Vulkan startup failed at %s: %s\n", result.stage, result.reason);
        return 0;
    }
    fprintf(stderr, "RECOMP_GPU must be cpu, d3d11 or vulkan\n");
    return 0;
}

/* The color surface the registers describe now. */
static Target current_target(void)
{
    uint32_t format = nv2a_backend_reg(0x0208), h = nv2a_backend_reg(0x0200);
    uint32_t v = nv2a_backend_reg(0x0204), samples = (format >> 12) & 0xFu;
    Target target;

    target.va = nv2a_backend_reg(0x0210);
    if (target.va)
        target.va += XBOX_CONTIG_BASE;
    target.x = h & 0xFFFFu;
    target.y = v & 0xFFFFu;
    target.width = (h >> 16) * (samples ? 2u : 1u);
    target.height = (v >> 16) * (samples == 2u ? 2u : 1u);
    target.pitch = nv2a_backend_reg(0x020C) & 0xFFFFu;
    target.bytes_per_pixel = (format & 0xFu) >= 4u ? 4u : 2u;
    return target;
}

static int read_back(const Target *target)
{
    if (s.renderer == RENDERER_D3D11)
        return bruteforce_d3d11_test_readback(target->va);
    if (s.renderer == RENDERER_VULKAN)
        return bruteforce_vulkan_test_readback(target->va);
    return 1;
}

static uint32_t guest_pixel(const Target *target, uint32_t x, uint32_t y)
{
    const uint8_t *at = (const uint8_t *)((uintptr_t)target->va + xbox_GetMemoryOffset()) +
                        (size_t)(target->y + y) * target->pitch +
                        (size_t)(target->x + x) * target->bytes_per_pixel;
    uint32_t pixel = 0;

    memcpy(&pixel, at, target->bytes_per_pixel);
    if (target->bytes_per_pixel == 2) {
        uint32_t r = pixel >> 11, g = (pixel >> 5) & 63u, b = pixel & 31u;
        pixel = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
    }
    return pixel & 0xFFFFFFu;
}

static int write_bmp(const char *path, const uint32_t *pixels, uint32_t width, uint32_t height)
{
    BITMAPFILEHEADER file_header = {0};
    BITMAPINFOHEADER info = {0};
    FILE *file = fopen(path, "wb");
    size_t bytes = (size_t)width * height * 4u;
    int ok;

    if (!file) {
        fprintf(stderr, "cannot create %s\n", path);
        return 0;
    }
    file_header.bfType = 0x4D42;
    file_header.bfOffBits = sizeof file_header + sizeof info;
    file_header.bfSize = (DWORD)(file_header.bfOffBits + bytes);
    info.biSize = sizeof info;
    info.biWidth = (LONG)width;
    info.biHeight = -(LONG)height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    ok = fwrite(&file_header, sizeof file_header, 1, file) == 1 &&
         fwrite(&info, sizeof info, 1, file) == 1 &&
         fwrite(pixels, 1, bytes, file) == bytes;
    return fclose(file) == 0 && ok;
}

static int write_guest_picture(const Target *target, const char *path)
{
    uint32_t *pixels = malloc((size_t)target->width * target->height * 4u);
    uint32_t x, y;
    int ok;

    if (!pixels)
        return 0;
    for (y = 0; y < target->height; ++y)
        for (x = 0; x < target->width; ++x)
            pixels[(size_t)y * target->width + x] = guest_pixel(target, x, y);
    ok = write_bmp(path, pixels, target->width, target->height);
    free(pixels);
    return ok;
}

static uint32_t *d3d11_pixels(uint32_t va, uint32_t *width, uint32_t *height)
{
    BruteforceD3D11TestSnapshot snapshot;
    ID3D11DeviceContext *context = bruteforce_d3d11_test_context();
    ID3D11Texture2D *texture, *staging = NULL;
    D3D11_TEXTURE2D_DESC desc;
    D3D11_MAPPED_SUBRESOURCE map;
    uint32_t *pixels, y;

    if (!bruteforce_d3d11_test_snapshot(va, 0, &snapshot))
        return NULL;
    texture = (ID3D11Texture2D *)snapshot.color;
    ID3D11Texture2D_GetDesc(texture, &desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.MiscFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(ID3D11Device_CreateTexture2D(bruteforce_d3d11_test_device(), &desc, NULL, &staging)))
        return NULL;
    ID3D11DeviceContext_CopyResource(context, (ID3D11Resource *)staging,
                                     (ID3D11Resource *)texture);
    *width = snapshot.color_width;
    *height = snapshot.color_height;
    pixels = malloc((size_t)*width * *height * 4u);
    if (pixels && SUCCEEDED(ID3D11DeviceContext_Map(context, (ID3D11Resource *)staging, 0,
                                                    D3D11_MAP_READ, 0, &map))) {
        for (y = 0; y < *height; ++y)
            memcpy(pixels + (size_t)y * *width,
                   (const uint8_t *)map.pData + (size_t)y * map.RowPitch, (size_t)*width * 4u);
        ID3D11DeviceContext_Unmap(context, (ID3D11Resource *)staging, 0);
    } else {
        free(pixels);
        pixels = NULL;
    }
    ID3D11Texture2D_Release(staging);
    return pixels;
}

static uint32_t *vulkan_pixels(uint32_t va, uint32_t *width, uint32_t *height)
{
    uint32_t *pixels;

    if (!bruteforce_vulkan_test_surface_size(va, width, height))
        return NULL;
    pixels = malloc((size_t)*width * *height * 4u);
    if (pixels && !bruteforce_vulkan_test_surface_pixels(va, pixels)) {
        free(pixels);
        pixels = NULL;
    }
    return pixels;
}

/* The picture as the GPU holds it, at its full size. */
static int write_full_picture(const Target *target, const char *path)
{
    uint32_t width = 0, height = 0;
    uint32_t *pixels = s.renderer == RENDERER_D3D11 ? d3d11_pixels(target->va, &width, &height)
                                                    : vulkan_pixels(target->va, &width, &height);
    int ok = pixels && write_bmp(path, pixels, width, height);

    if (!ok)
        fprintf(stderr, "cannot write the full picture %s\n", path);
    free(pixels);
    return ok;
}

static int write_pictures(const char *name)
{
    char path[1024];

    if (!s.target.va || !s.target.width || !s.target.height || !s.target.pitch) {
        fprintf(stderr, "nothing was drawn\n");
        return 0;
    }
    snprintf(path, sizeof path, "%s-%s.bmp", s.prefix, name);
    if (!read_back(&s.target) || !write_guest_picture(&s.target, path))
        return 0;
    /* With nothing drawn the picture is the title's own pixels in guest memory,
     * as a movie's is. The GPU may not have them, and there is no larger one. */
    if (s.renderer == RENDERER_CPU || gpu_scale_value() == 1.0f || !s.primitives)
        return 1;
    snprintf(path, sizeof path, "%s-%s-full.bmp", s.prefix, name);
    return write_full_picture(&s.target, path);
}

/* Before each word: what the draw before it left. */
static void before_word(void *context, uint32_t method, uint32_t param)
{
    unsigned i;

    (void)context;
    if (s.pending) {
        Target target = current_target();

        s.pending = 0;
        if (target.va && target.width * target.height >= s.target.width * s.target.height)
            s.target = target;
        if (s.dump_draw && s.draws == s.dump_draw && !s.pass) {
            s.failed |= !write_pictures("draw");
            exit(s.failed);
        }
        if (s.trace_count && target.va && target.va == s.target.va && read_back(&target))
            for (i = 0; i < s.trace_count; ++i) {
                uint32_t pixel;
                if (s.traces[i].x >= target.width || s.traces[i].y >= target.height)
                    continue;
                pixel = guest_pixel(&target, s.traces[i].x, s.traces[i].y);
                if (!s.traces[i].seen || pixel != s.traces[i].last)
                    printf("trace %u,%u draw %u %06X\n", s.traces[i].x, s.traces[i].y,
                           s.draws, pixel);
                s.traces[i].seen = 1;
                s.traces[i].last = pixel;
            }
    }
    if (method == 0x1D94 || (method == 0x17FC && !param)) {     /* a clear, a draw */
        s.draws++;
        s.primitives += method == 0x17FC;
        s.pending = 1;
    }
}

static int after_flip(void *context, uint32_t frame)
{
    char name[32];

    (void)context;
    /* A movie's frame is the title's own pixels, with nothing drawn. */
    if (!s.target.va)
        s.target = current_target();
    if (s.pass)
        snprintf(name, sizeof name, "%u-pass%u", frame, s.pass);
    else
        snprintf(name, sizeof name, "%u", frame);
    s.failed |= !write_pictures(name);
    printf("frame %u pass %u: %u draws and clears, %ux%u\n", frame, s.pass, s.draws,
           s.target.width, s.target.height);
    memset(&s.target, 0, sizeof s.target);
    s.draws = s.primitives = 0;
    return !s.failed;
}

int main(int argc, char **argv)
{
    Nv2aFrameRecording info;
    unsigned passes = 1;
    long startup_errors;
    int i;

    setvbuf(stdout, NULL, _IONBF, 0);
    SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
    if (argc < 4) {
        fprintf(stderr, "usage: frame_replay <executable> <recording> <output prefix>"
                        " [--passes N] [--draw N] [--trace X,Y]...\n");
        return 2;
    }
    s.prefix = argv[3];
    for (i = 4; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--passes") == 0)
            passes = (unsigned)strtoul(argv[i + 1], NULL, 10);
        else if (strcmp(argv[i], "--draw") == 0)
            s.dump_draw = (uint32_t)strtoul(argv[i + 1], NULL, 10);
        else if (strcmp(argv[i], "--trace") == 0 && s.trace_count < MAX_TRACES &&
                 sscanf(argv[i + 1], "%u,%u", &s.traces[s.trace_count].x,
                        &s.traces[s.trace_count].y) == 2)
            s.trace_count++;
        else
            return 2;
    }
    if (!nv2a_frame_recording_info(argv[2], &info) || !initialize_memory(argv[1]))
        return 1;
    /* The executor takes offsets below the last contiguous allocation. */
    xbox_ContiguousClaim(XBOX_CONTIG_BASE, info.memory_bytes);
    if (xbox_ContiguousAllocatedBytes() < info.memory_bytes) {
        fprintf(stderr, "cannot provide %u bytes of contiguous memory\n", info.memory_bytes);
        return 1;
    }
    if (!install_renderer())
        return 1;
    /* The loader reports other programs' broken layers as errors, too. */
    startup_errors = bruteforce_vulkan_test_validation_errors();
    printf("recording: %u frame(s) from flip %u, %u draws, %u offsets outside\n",
           info.frames, info.first_flip, info.draws, info.outside);
    for (s.pass = 0; s.pass < passes; ++s.pass)
        if (!nv2a_frame_replay(argv[2], before_word, after_flip, NULL))
            return 1;
    if (s.renderer == RENDERER_VULKAN &&
        bruteforce_vulkan_test_validation_errors() != startup_errors) {
        fprintf(stderr, "%ld Vulkan validation errors\n",
                bruteforce_vulkan_test_validation_errors() - startup_errors);
        return 1;
    }
    fflush(stdout);
    fflush(stderr);
    ExitProcess(0);             /* as the game does; the renderers go with it */
}
