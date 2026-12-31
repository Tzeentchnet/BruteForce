/* AMD's FSR library, loaded from a file the player names (NEXTSTEPS B-U, U9).
 *
 * The library is AMD's signed amd_fidelityfx_upscaler_vk.dll. It is not part of
 * this project: nothing here contains it, downloads it or links to it. Only a
 * file whose SHA-256 is known is loaded.
 *
 * The declarations below are the part of AMD's C interface that the project
 * uses, rewritten from ffx_api.h, ffx_api_types.h, ffx_api_vk.h and
 * ffx_upscale.h of FidelityFX SDK 2.4.0. Those headers are MIT-licensed; see
 * THIRD_PARTY_NOTICES.md. */
#ifndef BRUTEFORCE_FSR_API_H
#define BRUTEFORCE_FSR_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <windows.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>

#define FSR_LIBRARY_NAME L"amd_fidelityfx_upscaler_vk.dll"

/* --- AMD's interface --- */

typedef void *FfxContext;
typedef void (*FfxMessage)(uint32_t type, const wchar_t *message);

typedef struct FfxHeader {
    uint64_t type;
    struct FfxHeader *next;
} FfxHeader;

enum {
    FFX_OK = 0,
    FFX_ERROR = 1,
    FFX_ERROR_UNKNOWN_DESCRIPTION = 2,
    FFX_ERROR_RUNTIME = 3,
    FFX_NO_PROVIDER = 4,
    FFX_ERROR_MEMORY = 5,
    FFX_ERROR_PARAMETER = 6,
    FFX_PROVIDER_TOO_OLD = 7,
};

enum {
    FFX_TYPE_VERSIONS = 4,
    FFX_TYPE_USE_VERSION = 5,
    FFX_TYPE_ACTIVE_VERSION = 6,
    FFX_TYPE_UPSCALE_CREATE = 0x00010000,
    FFX_TYPE_UPSCALE_DISPATCH = 0x00010001,
    FFX_TYPE_UPSCALE_JITTER_COUNT = 0x00010004,
    FFX_TYPE_UPSCALE_JITTER_OFFSET = 0x00010005,
    FFX_TYPE_UPSCALE_MEMORY = 0x00010008,
    FFX_TYPE_UPSCALE_API_VERSION = 0x0001000b,
    FFX_TYPE_VULKAN_BACKEND = 0x01000003,
};

/* FfxUpscaleCreate.flags */
enum {
    FFX_CREATE_AUTO_EXPOSURE = 1 << 5,
    FFX_CREATE_DEBUG_CHECKING = 1 << 7,
    FFX_CREATE_NON_LINEAR_COLOR = 1 << 8,
};
/* FfxUpscaleDispatch.flags */
enum { FFX_DISPATCH_COLOR_IS_SRGB = 1 << 1 };

enum { FFX_RESOURCE_TEXTURE_2D = 2 };
enum { FFX_USAGE_READ_ONLY = 0, FFX_USAGE_STORAGE = 1 << 1 };
enum { FFX_STATE_STORAGE = 1 << 1, FFX_STATE_COMPUTE_READ = 1 << 2 };
enum {
    FFX_FORMAT_R8G8B8A8_UNORM = 10,
    FFX_FORMAT_B8G8R8A8_UNORM = 14,
    FFX_FORMAT_R16G16_FLOAT = 18,
    FFX_FORMAT_R32_FLOAT = 28,
};

typedef struct FfxSize { uint32_t width, height; } FfxSize;
typedef struct FfxFloat2 { float x, y; } FfxFloat2;

typedef struct FfxResource {
    void *image;             /* a VkImage */
    uint32_t type, format, width, height, depth, mips, flags, usage;
    uint32_t state;
} FfxResource;

typedef struct FfxVulkanDevice {
    VkDevice device;
    VkPhysicalDevice physical_device;
    PFN_vkGetDeviceProcAddr get_device_proc_addr;
} FfxVulkanDevice;

typedef struct FfxVulkanBackend {
    FfxHeader header;
    FfxVulkanDevice device;
} FfxVulkanBackend;

typedef struct FfxVersions {
    FfxHeader header;
    uint64_t create_type;
    void *device;            /* an FfxVulkanDevice */
    uint64_t *count;
    uint64_t *ids;
    const char **names;
} FfxVersions;

typedef struct FfxUseVersion {
    FfxHeader header;
    uint64_t id;
} FfxUseVersion;

typedef struct FfxActiveVersion {
    FfxHeader header;
    uint64_t id;
    const char *name;
} FfxActiveVersion;

typedef struct FfxUpscaleApiVersion {
    FfxHeader header;
    uint32_t version;
} FfxUpscaleApiVersion;
/* The interface version these declarations were written from, 4.1.2. */
#define FFX_UPSCALE_API_VERSION ((4u << 22) | (1u << 12) | 2u)

typedef struct FfxUpscaleCreate {
    FfxHeader header;
    uint32_t flags;
    FfxSize max_render_size, max_output_size;
    FfxMessage message;
} FfxUpscaleCreate;

typedef struct FfxUpscaleDispatch {
    FfxHeader header;
    void *command_buffer;    /* a VkCommandBuffer */
    FfxResource color, depth, motion, exposure, reactive, transparency, output;
    FfxFloat2 jitter;        /* render pixels; the picture is moved by this much */
    FfxFloat2 motion_scale;  /* times the motion image, gives render pixels */
    FfxSize render_size, output_size;
    bool sharpen;
    float sharpness;
    float frame_ms;
    float pre_exposure;
    bool reset;
    float camera_near, camera_far, camera_fov_vertical;
    float view_to_meters;
    uint32_t flags;
} FfxUpscaleDispatch;

typedef struct FfxUpscaleJitterCount {
    FfxHeader header;
    uint32_t render_width, output_width;
    int32_t *count;
} FfxUpscaleJitterCount;

typedef struct FfxUpscaleJitterOffset {
    FfxHeader header;
    int32_t index, count;
    float *x, *y;
} FfxUpscaleJitterOffset;

typedef struct FfxMemory { uint64_t total, shareable; } FfxMemory;
typedef struct FfxUpscaleMemory {
    FfxHeader header;
    FfxMemory *memory;
} FfxUpscaleMemory;

/* --- Loading it --- */

typedef struct FsrLibrary {
    HMODULE module;
    const char *name;        /* which known file it is, or "an unknown file" */
    uint32_t (*create)(FfxContext *context, FfxHeader *description, const void *memory);
    uint32_t (*destroy)(FfxContext *context, const void *memory);
    uint32_t (*configure)(FfxContext *context, const FfxHeader *description);
    uint32_t (*query)(FfxContext *context, FfxHeader *description);
    uint32_t (*dispatch)(FfxContext *context, const FfxHeader *description);
} FsrLibrary;

/* Load the library from a file, or from a folder that holds it under its own
 * name. A file with an unknown SHA-256 is refused, unless accept_unknown is set
 * (tests only). On failure the reason is one sentence for the player. */
int fsr_library_open(FsrLibrary *library, const wchar_t *path, int accept_unknown,
                     char *reason, size_t reason_size);
void fsr_library_close(FsrLibrary *library);

const char *fsr_result_name(uint32_t result);

/* --- The Vulkan device it needs --- */

/* The library reads what the GPU supports and then uses it, without asking what
 * the application turned on. So a device for it must be created with everything
 * below that the GPU has. */
typedef struct FsrDevice {
    VkPhysicalDeviceFeatures2 features;      /* the head of the feature chain */
    VkPhysicalDeviceVulkan11Features vulkan11;
    VkPhysicalDeviceVulkan12Features vulkan12;
    VkPhysicalDeviceVulkan13Features vulkan13;
    VkPhysicalDeviceCooperativeMatrixFeaturesKHR cooperative_matrix;
    VkPhysicalDeviceShaderFloat8FeaturesEXT float8;
    VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR derivatives;
    VkPhysicalDeviceCoherentMemoryFeaturesAMD coherent_memory;
    const char *extensions[8];
    uint32_t extension_count;
} FsrDevice;

/* Fill in the features and extensions for one GPU. The structures point at each
 * other, so the result must not be copied. Returns 0 if Vulkan 1.3 is missing. */
int fsr_device_describe(FsrDevice *device, VkInstance instance,
                        VkPhysicalDevice physical_device,
                        PFN_vkGetInstanceProcAddr get_instance_proc_addr);

#endif
