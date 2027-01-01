/*
 * Vulkan 1.3 backend (RECOMP_GPU=vulkan).
 *
 * This implements the official Nv2aBackend contract, CPU-transformed
 * Nv2aBackendExt batches, gathered-input GPU vertex-program batches, and
 * mandatory readback. A host provider presents the completed Vulkan images;
 * RECOMP_VULKAN_PRESENT=0 leaves it out, and xboxrecomp then presents the
 * guest memory that readback publishes.
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define VK_USE_PLATFORM_WIN32_KHR
#define VK_NO_PROTOTYPES
#include <windows.h>
#include <vulkan/vulkan.h>

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../perf_counters.h"
#include "nv2a_backend.h"
#include "nv2a_backend_ext.h"
#include "xbox_memory_layout.h"
#include "combiner_state.h"
#include "draw_census.h"
#include "frame_limit.h"
#include "gpu_frame_time.h"
#include "guest_snapshot.h"
#include "polygon_offset.h"
#include "rc_hlsl.h"
#include "render_scale.h"
#include "renderer_startup.h"
#include "surface_layout.h"
#include "texture_filter.h"
#include "texture_layout.h"
#include "vsh_spirv.h"
#include "vulkan_backend.h"
#include "vulkan_present.h"
#include "vulkan_shaders.h"
#include "video/gpu_present.h"
#include "video/present_provider.h"

#define VULKAN_COMMAND_SLOTS 8
#define VULKAN_MAX_SURFACES 64
#define VULKAN_MAX_DEPTHS 64
#define VULKAN_MAX_PIPELINES 1024
#define VULKAN_MAX_FIXED_PIPELINES 768
#define VULKAN_PIPELINE_BUCKETS 4096
#define VULKAN_MAX_VERTEX_PROGRAMS 1024
#define VULKAN_VERTEX_PROGRAM_BUCKETS 4096
#define VULKAN_MAX_PROGRAM_LENGTH 136
#define VULKAN_MAX_TEXTURES 2048
#define VULKAN_TEXTURE_BUCKETS 4096
#define VULKAN_MAX_TEXTURE_SNAPSHOT_BYTES (128u << 20)
#define VULKAN_BATCH_OPERATIONS 128
/*
 * A draw uses one descriptor set, one more when it first seeds a scaled surface
 * from guest memory, and one for each depth buffer that it reads as color. A
 * batch is submitted once it has used one set per operation; the rest is for
 * its last operation, or for a scale change, which resamples every surface at
 * once.
 */
#define VULKAN_BATCH_DESCRIPTOR_SETS (VULKAN_BATCH_OPERATIONS + VULKAN_MAX_SURFACES)
#define VULKAN_UPLOAD_CHUNK_MIN (1u << 20)
#define VULKAN_MAX_SAMPLERS 512
#define VULKAN_MAX_VISIBILITY_REPORTS 1024
#define VULKAN_ZPASS_FLUSH_DELAY_MS 0.25

#define GUEST(va) ((uint8_t *)((uintptr_t)(va) + xbox_GetMemoryOffset()))

typedef struct VulkanFunctions {
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
    PFN_vkEnumerateInstanceVersion EnumerateInstanceVersion;
    PFN_vkEnumerateInstanceLayerProperties EnumerateInstanceLayerProperties;
    PFN_vkEnumerateInstanceExtensionProperties EnumerateInstanceExtensionProperties;
    PFN_vkCreateInstance CreateInstance;
    PFN_vkDestroyInstance DestroyInstance;
    PFN_vkCreateDebugUtilsMessengerEXT CreateDebugUtilsMessengerEXT;
    PFN_vkDestroyDebugUtilsMessengerEXT DestroyDebugUtilsMessengerEXT;
    PFN_vkEnumeratePhysicalDevices EnumeratePhysicalDevices;
    PFN_vkGetPhysicalDeviceProperties GetPhysicalDeviceProperties;
    PFN_vkGetPhysicalDeviceProperties2 GetPhysicalDeviceProperties2;
    PFN_vkGetPhysicalDeviceFeatures2 GetPhysicalDeviceFeatures2;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties GetPhysicalDeviceQueueFamilyProperties;
    PFN_vkGetPhysicalDeviceMemoryProperties GetPhysicalDeviceMemoryProperties;
    PFN_vkGetPhysicalDeviceFormatProperties GetPhysicalDeviceFormatProperties;
    PFN_vkEnumerateDeviceExtensionProperties EnumerateDeviceExtensionProperties;
    PFN_vkCreateDevice CreateDevice;
    PFN_vkGetDeviceProcAddr GetDeviceProcAddr;
    PFN_vkDestroyDevice DestroyDevice;
    PFN_vkGetDeviceQueue GetDeviceQueue;
    PFN_vkDeviceWaitIdle DeviceWaitIdle;
    PFN_vkQueueSubmit QueueSubmit;
    PFN_vkCreateCommandPool CreateCommandPool;
    PFN_vkDestroyCommandPool DestroyCommandPool;
    PFN_vkAllocateCommandBuffers AllocateCommandBuffers;
    PFN_vkResetCommandBuffer ResetCommandBuffer;
    PFN_vkBeginCommandBuffer BeginCommandBuffer;
    PFN_vkEndCommandBuffer EndCommandBuffer;
    PFN_vkCreateFence CreateFence;
    PFN_vkDestroyFence DestroyFence;
    PFN_vkGetFenceStatus GetFenceStatus;
    PFN_vkWaitForFences WaitForFences;
    PFN_vkResetFences ResetFences;
    PFN_vkCreateQueryPool CreateQueryPool;
    PFN_vkDestroyQueryPool DestroyQueryPool;
    PFN_vkGetQueryPoolResults GetQueryPoolResults;
    PFN_vkCreateBuffer CreateBuffer;
    PFN_vkDestroyBuffer DestroyBuffer;
    PFN_vkGetBufferMemoryRequirements GetBufferMemoryRequirements;
    PFN_vkAllocateMemory AllocateMemory;
    PFN_vkFreeMemory FreeMemory;
    PFN_vkBindBufferMemory BindBufferMemory;
    PFN_vkMapMemory MapMemory;
    PFN_vkUnmapMemory UnmapMemory;
    PFN_vkCreateImage CreateImage;
    PFN_vkDestroyImage DestroyImage;
    PFN_vkGetImageMemoryRequirements GetImageMemoryRequirements;
    PFN_vkBindImageMemory BindImageMemory;
    PFN_vkCreateImageView CreateImageView;
    PFN_vkDestroyImageView DestroyImageView;
    PFN_vkCreateSampler CreateSampler;
    PFN_vkDestroySampler DestroySampler;
    PFN_vkCreateShaderModule CreateShaderModule;
    PFN_vkDestroyShaderModule DestroyShaderModule;
    PFN_vkCreateDescriptorSetLayout CreateDescriptorSetLayout;
    PFN_vkDestroyDescriptorSetLayout DestroyDescriptorSetLayout;
    PFN_vkCreatePipelineLayout CreatePipelineLayout;
    PFN_vkDestroyPipelineLayout DestroyPipelineLayout;
    PFN_vkCreateGraphicsPipelines CreateGraphicsPipelines;
    PFN_vkCreateComputePipelines CreateComputePipelines;
    PFN_vkDestroyPipeline DestroyPipeline;
    PFN_vkCreateDescriptorPool CreateDescriptorPool;
    PFN_vkDestroyDescriptorPool DestroyDescriptorPool;
    PFN_vkResetDescriptorPool ResetDescriptorPool;
    PFN_vkAllocateDescriptorSets AllocateDescriptorSets;
    PFN_vkUpdateDescriptorSets UpdateDescriptorSets;
    PFN_vkCmdPipelineBarrier CmdPipelineBarrier;
    PFN_vkCmdCopyBufferToImage CmdCopyBufferToImage;
    PFN_vkCmdCopyImage CmdCopyImage;
    PFN_vkCmdCopyImageToBuffer CmdCopyImageToBuffer;
    PFN_vkCmdClearDepthStencilImage CmdClearDepthStencilImage;
    PFN_vkCmdBeginRendering CmdBeginRendering;
    PFN_vkCmdEndRendering CmdEndRendering;
    PFN_vkCmdClearAttachments CmdClearAttachments;
    PFN_vkCmdBindPipeline CmdBindPipeline;
    PFN_vkCmdBindIndexBuffer CmdBindIndexBuffer;
    PFN_vkCmdBindVertexBuffers CmdBindVertexBuffers;
    PFN_vkCmdBindDescriptorSets CmdBindDescriptorSets;
    PFN_vkCmdSetViewport CmdSetViewport;
    PFN_vkCmdSetScissor CmdSetScissor;
    PFN_vkCmdSetBlendConstants CmdSetBlendConstants;
    PFN_vkCmdSetDepthBias CmdSetDepthBias;
    PFN_vkCmdPushConstants CmdPushConstants;
    PFN_vkCmdResetQueryPool CmdResetQueryPool;
    PFN_vkCmdBeginQuery CmdBeginQuery;
    PFN_vkCmdEndQuery CmdEndQuery;
    PFN_vkCmdDraw CmdDraw;
    PFN_vkCmdDrawIndexed CmdDrawIndexed;
    PFN_vkCmdDispatch CmdDispatch;
} VulkanFunctions;

typedef struct VulkanBuffer {
    VkBuffer buffer;
    VkDeviceMemory memory;
    VkDeviceSize size;
    void *mapped;
} VulkanBuffer;

typedef struct VulkanImage {
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkImageView depth_view;         /* the depth alone, if it can be sampled */
    VkFormat format;
    VkImageLayout layout;
    uint32_t width;
    uint32_t height;
    uint32_t levels;
    uint32_t layers;
    VkImageAspectFlags aspect;
} VulkanImage;

typedef struct VulkanUploadChunk {
    VulkanBuffer buffer;
    VkDeviceSize used;
} VulkanUploadChunk;

typedef struct VulkanUpload {
    VkBuffer buffer;
    VkDeviceSize offset;
    void *mapped;
} VulkanUpload;

typedef struct VulkanCommandSlot {
    VkCommandBuffer command;
    VkFence fence;
    uint64_t submission_serial;
    int submitted;
    int recording;
    unsigned operation_count;
    VulkanUploadChunk *uploads;
    unsigned upload_count;
    unsigned upload_capacity;
    VulkanBuffer readback;
    VulkanImage *textures;
    unsigned texture_count;
    unsigned texture_capacity;
    VkDescriptorPool descriptor_pool;
    unsigned descriptor_count;
    double zpass_divisors[VULKAN_BATCH_OPERATIONS];
    uint64_t zpass_sequences[VULKAN_BATCH_OPERATIONS];
    unsigned zpass_count;
    /* RECOMP_GPU_DRAW_CENSUS: the draws counted by each query. */
    uint64_t zpass_census[VULKAN_BATCH_OPERATIONS];
    uint64_t census_draws[VULKAN_BATCH_OPERATIONS];
    double census_divisors[VULKAN_BATCH_OPERATIONS];
    unsigned census_count;
} VulkanCommandSlot;

typedef struct VulkanVisibilityReport {
    uint32_t va;
    uint64_t stamp;
    uint64_t first_query;
    uint64_t query_target;
    uint64_t submission_target;
    double queued_ms;
    int reset;
    int submission_assigned;
} VulkanVisibilityReport;

typedef struct VulkanPerfStats {
    uint64_t draw_calls;
    uint64_t draw_ticks;
    uint64_t setup_ticks;
    uint64_t vertex_bytes;
    uint64_t vertex_ticks;
    uint64_t texture_calls;
    uint64_t texture_ticks;
    uint64_t snapshot_calls;
    uint64_t snapshot_bytes;
    uint64_t snapshot_ticks;
    uint64_t lookup_calls;
    uint64_t lookup_ticks;
    uint64_t exact_checks;
    uint64_t exact_bytes;
    uint64_t exact_ticks;
    uint64_t upload_calls;
    uint64_t upload_ticks;
    uint64_t descriptor_calls;
    uint64_t descriptor_ticks;
    uint64_t command_ticks;
    uint64_t readback_calls;
    uint64_t readback_bytes;
    uint64_t readback_ticks;
    uint64_t wait_calls;
    uint64_t wait_ticks;
    uint64_t report_calls;
    uint64_t report_ticks;
    uint64_t report_poll_calls;
    uint64_t report_poll_ticks;
    uint64_t report_deferred_calls;
    uint64_t report_complete_calls;
    uint64_t report_complete_ticks;
    uint64_t fence_poll_calls;
    uint64_t fence_poll_ticks;
} VulkanPerfStats;

typedef struct VulkanSurface {
    uint32_t va;
    GpuSurfaceLayout layout;
    uint32_t aa_sx;
    uint32_t aa_sy;
    uint32_t pw;
    uint32_t ph;
    VulkanImage image;
    VulkanImage logical;
    VulkanImage sample_copy;
    uint8_t *guest_shadow;
    size_t guest_shadow_bytes;
    GuestSpanIdentity guest_identity;
    uint64_t guest_epoch;           /* when guest_identity was last looked up */
    uint64_t guest_check_flip;
    int gpu_dirty;
    uint64_t drawn_serial;
    int guest_pending_upload;
    /* The parts of the drawn picture that store_overlapped_surface put in guest
     * memory since the last draw. A draw samples four textures, so with four
     * ranges it never has to store one again. */
    struct { uint64_t start, end; } stored[4];
    unsigned stored_count;
} VulkanSurface;

typedef struct VulkanDepth {
    uint32_t va;
    uint32_t width;
    uint32_t height;
    /* Logical color layout the physical size was derived from. */
    uint32_t logical_width;
    uint32_t logical_height;
    uint32_t aa_sx;
    uint32_t aa_sy;
    uint32_t pitch;                 /* of the guest buffer, when last written */
    uint64_t drawn_serial;          /* when depth was last written; 0 for never */
    GuestSpanIdentity guest_identity;
    VulkanImage image;
    /* The depth as the color texture prepare_depth_texture makes of it. */
    VulkanImage packed;
    uint64_t packed_serial;
    int packed_opaque;
} VulkanDepth;

typedef struct VulkanTexture {
    Nv2aTexture key;
    uint32_t faces;
    GuestSpanIdentity source_identity;
    GuestSpanIdentity palette_identity;
    uint64_t identity_epoch;        /* when both were last looked up */
    uint8_t *snapshot;
    size_t source_bytes;
    size_t palette_bytes;
    size_t snapshot_bytes;
    uint64_t last_use;
    int index_next;
    VulkanImage image;
} VulkanTexture;

typedef struct VulkanSamplerKey {
    uint32_t filter;
    uint32_t control0;
    uint32_t levels;
    uint32_t addr_u;
    uint32_t addr_v;
    uint32_t border;        /* 0 unless an axis reads it */
} VulkanSamplerKey;

typedef struct VulkanSampler {
    VulkanSamplerKey key;
    VkSampler sampler;
} VulkanSampler;

/*
 * What a draw decides about the paths through the extended pixel shader. The
 * words are the shader's specialization constants, in the order of their ids
 * (vulkan_base.hlsl), and the same words go to its uniforms for the form that
 * interprets them.
 */
typedef struct VulkanFixedState {
    uint32_t final0;
    uint32_t final1;
    uint32_t control;
    uint32_t stage_program;
    uint32_t textures;          /* 3 bits a stage: bound, normalized, cube; then
                                 * a bit a stage: a shadow map */
    uint32_t clip_planes;
    uint32_t alpha_function;    /* 0 to 7; 7, always, without an alpha test */
    uint32_t window_clip;
    uint32_t color_icw[8];
    uint32_t alpha_icw[8];
    uint32_t color_ocw[8];
    uint32_t alpha_ocw[8];
} VulkanFixedState;

#define VULKAN_FIXED_STATE_WORDS (sizeof(VulkanFixedState) / sizeof(uint32_t))

enum { VULKAN_EXTENDED_INTERPRETED = 1, VULKAN_EXTENDED_FIXED = 2 };

typedef struct VulkanPipelineKey {
    VkFormat color_format;
    VkFormat depth_format;
    VkFormat stencil_format;
    VkBlendFactor src_color;
    VkBlendFactor dst_color;
    VkBlendOp color_op;
    VkBlendFactor src_alpha;
    VkBlendFactor dst_alpha;
    VkBlendOp alpha_op;
    VkCompareOp depth_compare;
    VkCompareOp stencil_compare;
    VkStencilOp stencil_fail;
    VkStencilOp stencil_depth_fail;
    VkStencilOp stencil_pass;
    uint32_t stencil_compare_mask;
    uint32_t stencil_write_mask;
    uint32_t stencil_reference;
    VkColorComponentFlags color_mask;
    VkCullModeFlags cull_mode;
    VkFrontFace front_face;
    uint8_t blend_enable;
    uint8_t depth_test;
    uint8_t depth_write;
    uint8_t stencil_enable;
    uint8_t clear_shader;
    uint8_t extended_shader;
    uint8_t vsh_shader;
    uint8_t resolve_shader;
    uint32_t vertex_program;    /* index + 1; 0 interprets the program */
    VulkanFixedState state;     /* zero unless VULKAN_EXTENDED_FIXED */
} VulkanPipelineKey;

typedef struct VulkanPipeline {
    VulkanPipelineKey key;
    VkPipeline pipeline;
} VulkanPipeline;

/* An NV2A vertex program translated to SPIR-V. Without a module the driver, or
 * the translation, refused it, and vsh_vs interprets it. */
typedef struct VulkanVertexProgram {
    uint32_t words[VULKAN_MAX_PROGRAM_LENGTH][4];
    uint32_t count;
    uint32_t input_mask;
    uint32_t fog_mode;
    VkShaderModule module;
    VkPipeline verify_pipeline;
} VulkanVertexProgram;

typedef struct VulkanPushConstants {
    float geometry[4];
    float texture_info[4];
    uint32_t alpha[4];
    float clear_color[4];
} VulkanPushConstants;

typedef struct VulkanVertex {
    float position[4];
    float color[4];
    float uv[2];
} VulkanVertex;

typedef struct VulkanExtendedConstants {
    float surface[4];
    float depth[4];
    float alpha[4];
    float fog_color[4];
    float c0[8][4];
    float c1[8][4];
    float final_c0[4];
    float final_c1[4];
    float texture_info[4][4];
    uint32_t color_icw[8];
    uint32_t alpha_icw[8];
    uint32_t color_ocw[8];
    uint32_t alpha_ocw[8];
    uint32_t final_control[4];
    uint32_t draw_state[4];     /* clip planes, textures, alpha function */
    uint32_t vsh_data[4];
    uint32_t vsh_state[4];
    float vsh_info[4];
    float vsh_fog[4];
    uint32_t vsh_verify[4];
    float shadow[4][4];         /* map size as drawn, border depth, state */
} VulkanExtendedConstants;

typedef struct VulkanWindowClipConstants {
    uint32_t rect[NV2A_WINDOW_CLIP_COUNT][4];
    uint32_t info[4];
} VulkanWindowClipConstants;

typedef struct VulkanVshVerification {
    uint8_t *data;
    size_t data_size;
    size_t data_capacity;
    VulkanExtendedConstants constants;
    uint32_t nverts;
    uint32_t vertex_program;
    int enabled;
    int valid;
} VulkanVshVerification;

typedef struct VulkanState {
    HMODULE loader;
    VulkanFunctions fn;
    VkInstance instance;
    VkDebugUtilsMessengerEXT debug_messenger;
    VkPhysicalDevice physical_device;
    VkPhysicalDeviceProperties properties;
    VkPhysicalDeviceMemoryProperties memory;
    VkFormat depth16_format;
    VkFormat depth_stencil_format;
    VkDevice device;
    VkQueue queue;
    uint32_t queue_family;
    VkCommandPool command_pool;
    VkQueryPool zpass_query_pool;
    VkQueryPool census_query_pool;      /* only while the draw census runs */
    uint64_t census_draw;               /* the draw being recorded, or 0 */
    VulkanCommandSlot slots[VULKAN_COMMAND_SLOTS];
    VulkanCommandSlot *recording_slot;
    unsigned next_slot;
    VkDescriptorSetLayout descriptor_layout;
    VkPipelineLayout pipeline_layout;
    VkShaderModule base_vs;
    VkShaderModule base_ps;
    VkShaderModule clear_vs;
    VkShaderModule clear_ps;
    VkShaderModule extended_vs;
    VkShaderModule extended_ps;
    VkShaderModule extended_fixed_ps;
    VkShaderModule vsh_vs;
    VkShaderModule vsh_gs;
    VkShaderModule vsh_verify_cs;
    VkShaderModule resolve_vs;
    VkShaderModule resolve_bilinear_ps;
    VkShaderModule resolve_box_ps;
    VkShaderModule depth_color_ps;
    VkPipeline vsh_verify_pipeline;
    VulkanVshVerification vsh_verify;
    VulkanImage white;
    VulkanImage white_cube;
    VkSampler white_sampler;
    VkSampler resolve_sampler;
    uint64_t scale_resolves;
    uint64_t depth_conversions;
    uint64_t scale_migrations;
    VulkanSurface surfaces[VULKAN_MAX_SURFACES];
    unsigned surface_count;
    VulkanDepth depths[VULKAN_MAX_DEPTHS];
    unsigned depth_count;
    VulkanSurface *overlapped;      /* see texture_source_surface */
    uint64_t overlap_start;
    uint64_t overlap_end;
    VulkanTexture textures[VULKAN_MAX_TEXTURES];
    unsigned texture_count;
    int texture_index[VULKAN_TEXTURE_BUCKETS];
    VulkanSampler samplers[VULKAN_MAX_SAMPLERS];
    unsigned sampler_count;
    /* Added to mipped samplers while the picture is enlarged. */
    GpuUpscaleMipBias mip_bias_config;
    float mip_bias;
    uint8_t *surface_probe;
    size_t surface_probe_capacity;
    uint32_t *surface_decode;
    size_t surface_decode_capacity;
    uint8_t *texture_probe;
    size_t texture_probe_capacity;
    size_t texture_snapshot_bytes;
    uint32_t *texture_decode;
    size_t texture_decode_capacity;
    uint64_t texture_serial;
    uint64_t drawn_serial;          /* orders draws into color and into depth */
    uint64_t texture_hits;
    uint64_t texture_uploads;
    uint64_t texture_mip_uploads;
    uint64_t texture_rewrites;
    uint64_t texture_evictions;
    uint64_t texture_lookup_probes;
    uint64_t guest_surface_uploads;
    uint64_t guest_surface_preserves;
    uint64_t guest_surface_conflicts;
    uint64_t present_sources_suppressed;
    VulkanPipeline pipelines[VULKAN_MAX_PIPELINES];
    uint16_t pipeline_buckets[VULKAN_PIPELINE_BUCKETS];     /* index + 1 */
    unsigned pipeline_count;
    unsigned fixed_pipeline_count;
    int fixed_shaders;
    int keep_signed_zero;
    VulkanVertexProgram *vertex_programs[VULKAN_MAX_VERTEX_PROGRAMS];
    uint16_t vertex_program_buckets[VULKAN_VERTEX_PROGRAM_BUCKETS];
    unsigned vertex_program_count;
    double pipeline_create_ms;
    double pipeline_create_max_ms;
    uint64_t clears;
    uint64_t draws;
    uint64_t readbacks;
    uint64_t flips;
    uint64_t zpass_total;
    uint64_t zpass_queries;
    uint64_t zpass_reads;
    uint64_t *zpass_results;
    size_t zpass_result_count;
    size_t zpass_result_capacity;
    uint64_t zpass_result_base;
    VulkanVisibilityReport zpass_reports[VULKAN_MAX_VISIBILITY_REPORTS];
    uint64_t zpass_report_head;
    uint64_t zpass_report_tail;
    uint64_t zpass_report_query_start;
    uint64_t zpass_report_running;
    uint64_t zpass_reports_completed;
    uint64_t zpass_report_polls_deferred;
    int zpass_report_reset_next;
    uint64_t last_submission_serial;
    uint64_t completed_submission_serial;
    uint64_t submissions;
    uint64_t submission_waits;
    uint64_t upload_buffer_creates;
    uint64_t descriptor_pool_creates;
    uint64_t max_batch_operations;
    VulkanPerfStats perf;
    double diagnostic_last_ms;
    uint64_t diagnostic_last_flip;
    int zpass_enabled;
    int zpass_async;
    int texture_mips;
    int compare_in_place;
    int texture_aniso;
    int native_present;
    int present_registered;
    int installed;
    int validation;
    volatile LONG device_thread;
    volatile LONG validation_errors;
} VulkanState;

static VulkanState s_vk;

static VKAPI_ATTR VkBool32 VKAPI_CALL validation_message(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT type,
    const VkDebugUtilsMessengerCallbackDataEXT *data,
    void *context)
{
    const char *level = severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT ? "error"
                      : severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT ? "warning"
                      : "info";
    (void)type;
    (void)context;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        InterlockedIncrement(&s_vk.validation_errors);
    fprintf(stderr, "[GPU-Vulkan validation:%s] %s\n", level,
            data && data->pMessage ? data->pMessage : "<no message>");
    return VK_FALSE;
}

static int test_failure(const char *stage)
{
#ifdef BRUTEFORCE_VULKAN_TESTING
    const char *requested = getenv("BRUTEFORCE_VULKAN_TEST_FAIL");
    return requested && strcmp(requested, stage) == 0;
#else
    (void)stage;
    return 0;
#endif
}

static BruteforceRendererStartupResult startup_result(
    BruteforceRendererStartupStatus status, const char *stage,
    VkResult result, const char *reason)
{
    if (result == VK_SUCCESS)
        return bruteforce_renderer_startup_result(status, stage, "%s", reason);
    return bruteforce_renderer_startup_result(
        status, stage, "%s (VkResult %d)", reason, (int)result);
}

static void runtime_failure(const char *operation, VkResult result)
{
    fprintf(stderr, "[GPU-Vulkan] %s failed (VkResult %d); recovery is not implemented,"
                    " stopping without completing outstanding GPU work\n",
            operation, (int)result);
    fflush(stderr);
    abort();
}

static void vk_require(VkResult result, const char *operation)
{
    if (result != VK_SUCCESS)
        runtime_failure(operation, result);
}

static double monotonic_ms(void)
{
    static LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    if (!frequency.QuadPart)
        QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);
    return counter.QuadPart * 1000.0 / frequency.QuadPart;
}

static uint64_t vulkan_perf_begin(void)
{
    return g_bruteforce_perf_counters_enabled
         ? bruteforce_perf_clock() : 0;
}

static void vulkan_perf_finish(uint64_t start, uint64_t *ticks)
{
    if (start)
        *ticks += bruteforce_perf_clock() - start;
}

static void vulkan_perf_finish_call(uint64_t start, uint64_t *ticks,
                                    uint64_t *calls)
{
    if (start) {
        *ticks += bruteforce_perf_clock() - start;
        (*calls)++;
    }
}

static int parse_bool_option(const char *name, int default_value, int *value,
                             BruteforceRendererStartupResult *error)
{
    const char *text = getenv(name);
    if (!text || !*text) {
        *value = default_value;
        return 1;
    }
    if (strcmp(text, "0") == 0 || _stricmp(text, "off") == 0 ||
        _stricmp(text, "false") == 0) {
        *value = 0;
        return 1;
    }
    if (strcmp(text, "1") == 0 || _stricmp(text, "on") == 0 ||
        _stricmp(text, "true") == 0) {
        *value = 1;
        return 1;
    }
    *error = bruteforce_renderer_startup_result(
        BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION, "options",
        "%s must be 0/off/false or 1/on/true, not \"%s\"", name, text);
    return 0;
}

static int parse_device_option(uint32_t *index, int *specified,
                               BruteforceRendererStartupResult *error)
{
    const char *text = getenv("RECOMP_VULKAN_DEVICE");
    char *end;
    unsigned long value;

    *specified = 0;
    *index = 0;
    if (!text || !*text)
        return 1;
    errno = 0;
    value = strtoul(text, &end, 10);
    if (errno || *end || value > UINT32_MAX) {
        *error = bruteforce_renderer_startup_result(
            BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION, "options",
            "RECOMP_VULKAN_DEVICE must be a decimal physical-device index, not \"%s\"",
            text);
        return 0;
    }
    *specified = 1;
    *index = (uint32_t)value;
    return 1;
}

/* Renderer options that the Direct3D 11 backend reads and this one does not
 * implement (F-V1). Setting one of them to 1 fails startup instead of being
 * ignored; 0, or leaving it unset, matches what Vulkan does. */
static const struct {
    const char *name;
    const char *reason;
} s_unsupported_options[] = {
    { "RECOMP_GPU_TEX_DECODE",
      "Vulkan decodes guest textures on the CPU" },
    { "RECOMP_GPU_DEPTH_TEXTURE",
      "the experimental depth-texture alias is implemented only for Direct3D 11" },
    { "RECOMP_GPU_STENCIL_ALIAS",
      "the experimental packed-stencil alias is implemented only for Direct3D 11" },
};

/* Options that have no Vulkan meaning: they are validated and then ignored,
 * with one log line when set to 1, so a shared launcher environment works. */
static const struct {
    const char *name;
    const char *reason;
} s_inapplicable_options[] = {
    { "RECOMP_GPU_PSCACHE",
      "Vulkan compiles no HLSL while the game runs, so there is nothing to"
      " cache" },
    { "RECOMP_GPU_DIRECT_PRESENT",
      "shared Direct3D 11 presentation does not apply; RECOMP_VULKAN_PRESENT"
      " selects Vulkan presentation" },
};

static int check_option_support(BruteforceRendererStartupResult *error)
{
    const char *zpass = getenv("RECOMP_GPU_ZPASS");
    int value;
    size_t i;

    for (i = 0; i < sizeof s_unsupported_options / sizeof s_unsupported_options[0]; i++) {
        if (!parse_bool_option(s_unsupported_options[i].name, 0, &value, error))
            return 0;
        if (value) {
            *error = bruteforce_renderer_startup_result(
                BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION, "options",
                "%s=1 is not supported by the Vulkan renderer: %s; set it to 0 or"
                " leave it unset", s_unsupported_options[i].name,
                s_unsupported_options[i].reason);
            return 0;
        }
    }
    for (i = 0; i < sizeof s_inapplicable_options / sizeof s_inapplicable_options[0]; i++) {
        if (!parse_bool_option(s_inapplicable_options[i].name, 0, &value, error))
            return 0;
        if (value)
            fprintf(stderr, "[GPU-Vulkan] %s=1 is ignored: %s\n",
                    s_inapplicable_options[i].name, s_inapplicable_options[i].reason);
    }
    if (zpass && *zpass && strcmp(zpass, "sync") != 0 && strcmp(zpass, "async") != 0) {
        *error = bruteforce_renderer_startup_result(
            BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION, "options",
            "RECOMP_GPU_ZPASS must be sync or async, not \"%s\"", zpass);
        return 0;
    }
    return 1;
}

#define LOAD_GLOBAL(member, symbol) do { \
    s_vk.fn.member = (PFN_vk##symbol)s_vk.fn.GetInstanceProcAddr(NULL, "vk" #symbol); \
    if (!s_vk.fn.member) \
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE, "loader", \
                              VK_SUCCESS, "Vulkan loader is missing vk" #symbol); \
} while (0)

#define LOAD_INSTANCE(member, symbol) do { \
    s_vk.fn.member = (PFN_vk##symbol)s_vk.fn.GetInstanceProcAddr(s_vk.instance, "vk" #symbol); \
    if (!s_vk.fn.member) \
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED, \
                              "instance-functions", VK_SUCCESS, \
                              "Vulkan instance is missing vk" #symbol); \
} while (0)

#define LOAD_DEVICE(member, symbol) do { \
    s_vk.fn.member = (PFN_vk##symbol)s_vk.fn.GetDeviceProcAddr(s_vk.device, "vk" #symbol); \
    if (!s_vk.fn.member) \
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED, \
                              "device-functions", VK_SUCCESS, \
                              "Vulkan device is missing vk" #symbol); \
} while (0)

static BruteforceRendererStartupResult load_global_functions(void)
{
    s_vk.fn.GetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)
        GetProcAddress(s_vk.loader, "vkGetInstanceProcAddr");
    if (!s_vk.fn.GetInstanceProcAddr)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE, "loader",
                              VK_SUCCESS, "vulkan-1.dll has no vkGetInstanceProcAddr");
    s_vk.fn.EnumerateInstanceVersion = (PFN_vkEnumerateInstanceVersion)
        s_vk.fn.GetInstanceProcAddr(NULL, "vkEnumerateInstanceVersion");
    LOAD_GLOBAL(EnumerateInstanceLayerProperties, EnumerateInstanceLayerProperties);
    LOAD_GLOBAL(EnumerateInstanceExtensionProperties, EnumerateInstanceExtensionProperties);
    LOAD_GLOBAL(CreateInstance, CreateInstance);
    return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "loader",
                          VK_SUCCESS, "Vulkan loader functions are available");
}

static BruteforceRendererStartupResult load_instance_functions(void)
{
    LOAD_INSTANCE(DestroyInstance, DestroyInstance);
    LOAD_INSTANCE(EnumeratePhysicalDevices, EnumeratePhysicalDevices);
    LOAD_INSTANCE(GetPhysicalDeviceProperties, GetPhysicalDeviceProperties);
    LOAD_INSTANCE(GetPhysicalDeviceProperties2, GetPhysicalDeviceProperties2);
    LOAD_INSTANCE(GetPhysicalDeviceFeatures2, GetPhysicalDeviceFeatures2);
    LOAD_INSTANCE(GetPhysicalDeviceQueueFamilyProperties, GetPhysicalDeviceQueueFamilyProperties);
    LOAD_INSTANCE(GetPhysicalDeviceMemoryProperties, GetPhysicalDeviceMemoryProperties);
    LOAD_INSTANCE(GetPhysicalDeviceFormatProperties, GetPhysicalDeviceFormatProperties);
    LOAD_INSTANCE(EnumerateDeviceExtensionProperties,
                  EnumerateDeviceExtensionProperties);
    LOAD_INSTANCE(CreateDevice, CreateDevice);
    LOAD_INSTANCE(GetDeviceProcAddr, GetDeviceProcAddr);
    if (s_vk.validation) {
        LOAD_INSTANCE(CreateDebugUtilsMessengerEXT, CreateDebugUtilsMessengerEXT);
        LOAD_INSTANCE(DestroyDebugUtilsMessengerEXT, DestroyDebugUtilsMessengerEXT);
    }
    return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "instance-functions",
                          VK_SUCCESS, "Vulkan instance functions are available");
}

static BruteforceRendererStartupResult load_device_functions(void)
{
    LOAD_DEVICE(DestroyDevice, DestroyDevice);
    LOAD_DEVICE(GetDeviceQueue, GetDeviceQueue);
    LOAD_DEVICE(DeviceWaitIdle, DeviceWaitIdle);
    LOAD_DEVICE(QueueSubmit, QueueSubmit);
    LOAD_DEVICE(CreateCommandPool, CreateCommandPool);
    LOAD_DEVICE(DestroyCommandPool, DestroyCommandPool);
    LOAD_DEVICE(AllocateCommandBuffers, AllocateCommandBuffers);
    LOAD_DEVICE(ResetCommandBuffer, ResetCommandBuffer);
    LOAD_DEVICE(BeginCommandBuffer, BeginCommandBuffer);
    LOAD_DEVICE(EndCommandBuffer, EndCommandBuffer);
    LOAD_DEVICE(CreateFence, CreateFence);
    LOAD_DEVICE(DestroyFence, DestroyFence);
    LOAD_DEVICE(GetFenceStatus, GetFenceStatus);
    LOAD_DEVICE(WaitForFences, WaitForFences);
    LOAD_DEVICE(ResetFences, ResetFences);
    LOAD_DEVICE(CreateQueryPool, CreateQueryPool);
    LOAD_DEVICE(DestroyQueryPool, DestroyQueryPool);
    LOAD_DEVICE(GetQueryPoolResults, GetQueryPoolResults);
    LOAD_DEVICE(CreateBuffer, CreateBuffer);
    LOAD_DEVICE(DestroyBuffer, DestroyBuffer);
    LOAD_DEVICE(GetBufferMemoryRequirements, GetBufferMemoryRequirements);
    LOAD_DEVICE(AllocateMemory, AllocateMemory);
    LOAD_DEVICE(FreeMemory, FreeMemory);
    LOAD_DEVICE(BindBufferMemory, BindBufferMemory);
    LOAD_DEVICE(MapMemory, MapMemory);
    LOAD_DEVICE(UnmapMemory, UnmapMemory);
    LOAD_DEVICE(CreateImage, CreateImage);
    LOAD_DEVICE(DestroyImage, DestroyImage);
    LOAD_DEVICE(GetImageMemoryRequirements, GetImageMemoryRequirements);
    LOAD_DEVICE(BindImageMemory, BindImageMemory);
    LOAD_DEVICE(CreateImageView, CreateImageView);
    LOAD_DEVICE(DestroyImageView, DestroyImageView);
    LOAD_DEVICE(CreateSampler, CreateSampler);
    LOAD_DEVICE(DestroySampler, DestroySampler);
    LOAD_DEVICE(CreateShaderModule, CreateShaderModule);
    LOAD_DEVICE(DestroyShaderModule, DestroyShaderModule);
    LOAD_DEVICE(CreateDescriptorSetLayout, CreateDescriptorSetLayout);
    LOAD_DEVICE(DestroyDescriptorSetLayout, DestroyDescriptorSetLayout);
    LOAD_DEVICE(CreatePipelineLayout, CreatePipelineLayout);
    LOAD_DEVICE(DestroyPipelineLayout, DestroyPipelineLayout);
    LOAD_DEVICE(CreateGraphicsPipelines, CreateGraphicsPipelines);
    LOAD_DEVICE(CreateComputePipelines, CreateComputePipelines);
    LOAD_DEVICE(DestroyPipeline, DestroyPipeline);
    LOAD_DEVICE(CreateDescriptorPool, CreateDescriptorPool);
    LOAD_DEVICE(DestroyDescriptorPool, DestroyDescriptorPool);
    LOAD_DEVICE(ResetDescriptorPool, ResetDescriptorPool);
    LOAD_DEVICE(AllocateDescriptorSets, AllocateDescriptorSets);
    LOAD_DEVICE(UpdateDescriptorSets, UpdateDescriptorSets);
    LOAD_DEVICE(CmdPipelineBarrier, CmdPipelineBarrier);
    LOAD_DEVICE(CmdCopyBufferToImage, CmdCopyBufferToImage);
    LOAD_DEVICE(CmdCopyImage, CmdCopyImage);
    LOAD_DEVICE(CmdCopyImageToBuffer, CmdCopyImageToBuffer);
    LOAD_DEVICE(CmdClearDepthStencilImage, CmdClearDepthStencilImage);
    LOAD_DEVICE(CmdBeginRendering, CmdBeginRendering);
    LOAD_DEVICE(CmdEndRendering, CmdEndRendering);
    LOAD_DEVICE(CmdClearAttachments, CmdClearAttachments);
    LOAD_DEVICE(CmdBindPipeline, CmdBindPipeline);
    LOAD_DEVICE(CmdBindIndexBuffer, CmdBindIndexBuffer);
    LOAD_DEVICE(CmdBindVertexBuffers, CmdBindVertexBuffers);
    LOAD_DEVICE(CmdBindDescriptorSets, CmdBindDescriptorSets);
    LOAD_DEVICE(CmdSetViewport, CmdSetViewport);
    LOAD_DEVICE(CmdSetScissor, CmdSetScissor);
    LOAD_DEVICE(CmdSetBlendConstants, CmdSetBlendConstants);
    LOAD_DEVICE(CmdSetDepthBias, CmdSetDepthBias);
    LOAD_DEVICE(CmdPushConstants, CmdPushConstants);
    LOAD_DEVICE(CmdResetQueryPool, CmdResetQueryPool);
    LOAD_DEVICE(CmdBeginQuery, CmdBeginQuery);
    LOAD_DEVICE(CmdEndQuery, CmdEndQuery);
    LOAD_DEVICE(CmdDraw, CmdDraw);
    LOAD_DEVICE(CmdDrawIndexed, CmdDrawIndexed);
    LOAD_DEVICE(CmdDispatch, CmdDispatch);
    return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "device-functions",
                          VK_SUCCESS, "Vulkan device functions are available");
}

static uint32_t find_memory_type(uint32_t bits, VkMemoryPropertyFlags required,
                                 VkMemoryPropertyFlags preferred)
{
    uint32_t fallback = UINT32_MAX;
    uint32_t i;

    for (i = 0; i < s_vk.memory.memoryTypeCount; ++i) {
        VkMemoryPropertyFlags flags = s_vk.memory.memoryTypes[i].propertyFlags;
        if (!(bits & (1u << i)) || (flags & required) != required)
            continue;
        if ((flags & preferred) == preferred)
            return i;
        if (fallback == UINT32_MAX)
            fallback = i;
    }
    return fallback;
}

static int create_buffer(VkDeviceSize size, VkBufferUsageFlags usage,
                         VkMemoryPropertyFlags properties,
                         VkMemoryPropertyFlags preferred, VulkanBuffer *buffer)
{
    VkBufferCreateInfo info = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    VkMemoryRequirements requirements;
    VkMemoryAllocateInfo allocation = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    uint32_t type;
    VkResult result;

    memset(buffer, 0, sizeof *buffer);
    info.size = size;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    result = s_vk.fn.CreateBuffer(s_vk.device, &info, NULL, &buffer->buffer);
    if (result != VK_SUCCESS)
        return 0;
    s_vk.fn.GetBufferMemoryRequirements(s_vk.device, buffer->buffer, &requirements);
    type = find_memory_type(requirements.memoryTypeBits, properties,
                            properties | preferred);
    if (type == UINT32_MAX)
        return 0;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = type;
    result = s_vk.fn.AllocateMemory(s_vk.device, &allocation, NULL, &buffer->memory);
    if (result != VK_SUCCESS ||
        s_vk.fn.BindBufferMemory(s_vk.device, buffer->buffer, buffer->memory, 0) != VK_SUCCESS)
        return 0;
    buffer->size = size;
    if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        result = s_vk.fn.MapMemory(s_vk.device, buffer->memory, 0, size, 0, &buffer->mapped);
        if (result != VK_SUCCESS)
            return 0;
    }
    return 1;
}

static void destroy_buffer(VulkanBuffer *buffer)
{
    if (buffer->mapped)
        s_vk.fn.UnmapMemory(s_vk.device, buffer->memory);
    if (buffer->buffer)
        s_vk.fn.DestroyBuffer(s_vk.device, buffer->buffer, NULL);
    if (buffer->memory)
        s_vk.fn.FreeMemory(s_vk.device, buffer->memory, NULL);
    memset(buffer, 0, sizeof *buffer);
}

static int create_mip_image(uint32_t width, uint32_t height, uint32_t levels,
                            uint32_t layers, int cube, VkFormat format,
                            VkImageUsageFlags usage,
                            VkImageAspectFlags aspect, VulkanImage *image)
{
    VkImageCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    VkMemoryRequirements requirements;
    VkMemoryAllocateInfo allocation = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    VkImageViewCreateInfo view = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    uint32_t type;
    VkResult result;

    memset(image, 0, sizeof *image);
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent.width = width;
    info.extent.height = height;
    info.extent.depth = 1;
    info.mipLevels = levels;
    info.arrayLayers = layers;
    info.flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    result = s_vk.fn.CreateImage(s_vk.device, &info, NULL, &image->image);
    if (result != VK_SUCCESS)
        return 0;
    s_vk.fn.GetImageMemoryRequirements(s_vk.device, image->image, &requirements);
    type = find_memory_type(requirements.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (type == UINT32_MAX)
        return 0;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = type;
    result = s_vk.fn.AllocateMemory(s_vk.device, &allocation, NULL, &image->memory);
    if (result != VK_SUCCESS ||
        s_vk.fn.BindImageMemory(s_vk.device, image->image, image->memory, 0) != VK_SUCCESS)
        return 0;
    view.image = image->image;
    view.viewType = cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange.aspectMask = aspect;
    view.subresourceRange.levelCount = levels;
    view.subresourceRange.layerCount = layers;
    result = s_vk.fn.CreateImageView(s_vk.device, &view, NULL, &image->view);
    if (result != VK_SUCCESS)
        return 0;
    if ((aspect & VK_IMAGE_ASPECT_DEPTH_BIT) && (usage & VK_IMAGE_USAGE_SAMPLED_BIT)) {
        view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        if (s_vk.fn.CreateImageView(s_vk.device, &view, NULL,
                                    &image->depth_view) != VK_SUCCESS)
            return 0;
    }
    image->format = format;
    image->layout = VK_IMAGE_LAYOUT_UNDEFINED;
    image->width = width;
    image->height = height;
    image->levels = levels;
    image->layers = layers;
    image->aspect = aspect;
    return 1;
}

static int create_layered_image(uint32_t width, uint32_t height,
                                uint32_t layers, int cube, VkFormat format,
                                VkImageUsageFlags usage,
                                VkImageAspectFlags aspect, VulkanImage *image)
{
    return create_mip_image(width, height, 1, layers, cube, format, usage,
                            aspect, image);
}

static int create_image(uint32_t width, uint32_t height, VkFormat format,
                        VkImageUsageFlags usage, VkImageAspectFlags aspect,
                        VulkanImage *image)
{
    return create_layered_image(width, height, 1, 0, format, usage,
                                aspect, image);
}

/* 24-bit depth can be read as color (prepare_depth_texture), 16-bit cannot. */
static int create_depth_image(uint32_t width, uint32_t height, VkFormat format,
                              VkImageAspectFlags aspect, VulkanImage *image)
{
    VkImageUsageFlags usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (aspect & VK_IMAGE_ASPECT_STENCIL_BIT)
        usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
    return create_image(width, height, format, usage, aspect, image);
}

static void destroy_image(VulkanImage *image)
{
    if (image->depth_view)
        s_vk.fn.DestroyImageView(s_vk.device, image->depth_view, NULL);
    if (image->view)
        s_vk.fn.DestroyImageView(s_vk.device, image->view, NULL);
    if (image->image)
        s_vk.fn.DestroyImage(s_vk.device, image->image, NULL);
    if (image->memory)
        s_vk.fn.FreeMemory(s_vk.device, image->memory, NULL);
    memset(image, 0, sizeof *image);
}

static void image_barrier(VkCommandBuffer command, VulkanImage *image,
                          VkImageLayout new_layout,
                          VkPipelineStageFlags source_stage,
                          VkPipelineStageFlags destination_stage,
                          VkAccessFlags source_access,
                          VkAccessFlags destination_access)
{
    VkImageMemoryBarrier barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    barrier.srcAccessMask = source_access;
    barrier.dstAccessMask = destination_access;
    barrier.oldLayout = image->layout;
    barrier.newLayout = new_layout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image->image;
    barrier.subresourceRange.aspectMask = image->aspect;
    barrier.subresourceRange.levelCount = image->levels;
    barrier.subresourceRange.layerCount = image->layers;
    s_vk.fn.CmdPipelineBarrier(command, source_stage, destination_stage, 0,
                               0, NULL, 0, NULL, 1, &barrier);
    image->layout = new_layout;
}

/* Waiting for the fence does not by itself let the CPU see the copied bytes. */
static void make_readback_visible(VkCommandBuffer command,
                                  const VulkanBuffer *readback)
{
    VkBufferMemoryBarrier barrier = { VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER };
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = readback->buffer;
    barrier.size = VK_WHOLE_SIZE;
    s_vk.fn.CmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                               VK_PIPELINE_STAGE_HOST_BIT, 0,
                               0, NULL, 1, &barrier, 0, NULL);
}

/* Round a logical edge to physical pixels exactly as the D3D11 backend does. */
static uint32_t scale_edge(uint32_t value, uint32_t logical, uint32_t physical)
{
    return logical
        ? (uint32_t)(((uint64_t)value * physical + logical / 2) / logical)
        : 0;
}

static int surface_scaled(const VulkanSurface *surface)
{
    return surface->pw != surface->layout.width ||
           surface->ph != surface->layout.height;
}

static void surface_drawn(VulkanSurface *surface)
{
    surface->gpu_dirty = 1;
    surface->drawn_serial = ++s_vk.drawn_serial;
    surface->stored_count = 0;
}

static void record_scale_blit(VulkanCommandSlot *slot, VulkanImage *source,
                              uint32_t source_width, uint32_t source_height,
                              VulkanImage *target,
                              uint32_t target_width, uint32_t target_height);
static void record_fullscreen_pass(VulkanCommandSlot *slot, uint8_t shader,
                                   VkImageView source, VulkanImage *target,
                                   uint32_t width, uint32_t height,
                                   const VulkanPushConstants *constants);

static void resolve_zpass_query(VulkanCommandSlot *slot)
{
    uint64_t counts[VULKAN_BATCH_OPERATIONS];
    uint32_t first_query;
    unsigned i;
    VkResult result;

    if (!slot->zpass_count)
        return;
    first_query = (uint32_t)(slot - s_vk.slots) * VULKAN_BATCH_OPERATIONS;
    result = s_vk.fn.GetQueryPoolResults(
        s_vk.device, s_vk.zpass_query_pool, first_query, slot->zpass_count,
        sizeof counts, counts, sizeof counts[0], VK_QUERY_RESULT_64_BIT);
    if (result != VK_SUCCESS)
        runtime_failure("reading a visibility query", result);
    for (i = 0; i < slot->zpass_count; ++i) {
        double divisor = slot->zpass_divisors[i] > 0.0
                       ? slot->zpass_divisors[i] : 1.0;
        uint64_t count = divisor == 1.0 ? counts[i]
                       : (uint64_t)((double)counts[i] / divisor + 0.5);
        if (s_vk.zpass_async) {
            uint64_t expected =
                s_vk.zpass_result_base + s_vk.zpass_result_count;
            if (slot->zpass_sequences[i] != expected) {
                fprintf(stderr, "[GPU-Vulkan] visibility query result order"
                                " mismatch: expected %llu, received %llu\n",
                        (unsigned long long)expected,
                        (unsigned long long)slot->zpass_sequences[i]);
                abort();
            }
            if (s_vk.zpass_result_count == s_vk.zpass_result_capacity) {
                size_t capacity = s_vk.zpass_result_capacity
                                ? s_vk.zpass_result_capacity * 2 : 256;
                uint64_t *results;
                if (capacity < s_vk.zpass_result_capacity ||
                    capacity > SIZE_MAX / sizeof *results)
                    runtime_failure("growing visibility query results",
                                    VK_ERROR_OUT_OF_HOST_MEMORY);
                results = realloc(s_vk.zpass_results,
                                  capacity * sizeof *results);
                if (!results)
                    runtime_failure("growing visibility query results",
                                    VK_ERROR_OUT_OF_HOST_MEMORY);
                s_vk.zpass_results = results;
                s_vk.zpass_result_capacity = capacity;
            }
            s_vk.zpass_results[s_vk.zpass_result_count++] = count;
        } else if (count > UINT64_MAX - s_vk.zpass_total) {
            s_vk.zpass_total = UINT64_MAX;
        } else {
            s_vk.zpass_total += count;
        }
        draw_census_pixels(slot->zpass_census[i], (double)count);
    }
    slot->zpass_count = 0;
}

static void resolve_census_queries(VulkanCommandSlot *slot)
{
    uint64_t counts[VULKAN_BATCH_OPERATIONS];
    unsigned i;
    VkResult result;

    if (!slot->census_count)
        return;
    result = s_vk.fn.GetQueryPoolResults(
        s_vk.device, s_vk.census_query_pool,
        (uint32_t)(slot - s_vk.slots) * VULKAN_BATCH_OPERATIONS, slot->census_count,
        sizeof counts, counts, sizeof counts[0], VK_QUERY_RESULT_64_BIT);
    for (i = 0; i < slot->census_count; ++i)
        draw_census_pixels(slot->census_draws[i], result == VK_SUCCESS
                           ? (double)counts[i] / slot->census_divisors[i] : -1.0);
    slot->census_count = 0;
}

static VulkanCommandSlot *find_submission(uint64_t serial)
{
    unsigned i;
    for (i = 0; i < VULKAN_COMMAND_SLOTS; ++i)
        if (s_vk.slots[i].submitted &&
            s_vk.slots[i].submission_serial == serial)
            return &s_vk.slots[i];
    return NULL;
}

static void retire_submission(VulkanCommandSlot *slot)
{
    uint64_t expected = s_vk.completed_submission_serial + 1;
    if (!slot || slot->submission_serial != expected) {
        fprintf(stderr, "[GPU-Vulkan] submission retirement order mismatch:"
                        " expected %llu, received %llu\n",
                (unsigned long long)expected,
                (unsigned long long)(slot ? slot->submission_serial : 0));
        abort();
    }
    slot->submitted = 0;
    resolve_zpass_query(slot);
    resolve_census_queries(slot);
    s_vk.completed_submission_serial = slot->submission_serial;
    slot->submission_serial = 0;
}

static void retire_through(uint64_t serial)
{
    while (s_vk.completed_submission_serial < serial) {
        VulkanCommandSlot *slot =
            find_submission(s_vk.completed_submission_serial + 1);
        if (!slot) {
            fprintf(stderr, "[GPU-Vulkan] cannot find submission %llu"
                            " while retiring through %llu\n",
                    (unsigned long long)(s_vk.completed_submission_serial + 1),
                    (unsigned long long)serial);
            abort();
        }
        retire_submission(slot);
    }
}

static void wait_for_submission(uint64_t serial)
{
    VulkanCommandSlot *slot;
    uint64_t perf_start, wait_start;
    if (serial <= s_vk.completed_submission_serial)
        return;
    slot = find_submission(serial);
    if (!slot) {
        fprintf(stderr, "[GPU-Vulkan] cannot find submission %llu to wait for\n",
                (unsigned long long)serial);
        abort();
    }
    s_vk.submission_waits++;
    perf_start = vulkan_perf_begin();
    wait_start = gpu_frame_time_wait_begin();
    vk_require(s_vk.fn.WaitForFences(
                   s_vk.device, 1, &slot->fence, VK_TRUE, UINT64_MAX),
               "waiting for submitted work");
    gpu_frame_time_wait_finish(wait_start);
    retire_through(serial);
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.wait_ticks, &s_vk.perf.wait_calls);
}

static void wait_slot(VulkanCommandSlot *slot)
{
    if (slot->submitted)
        wait_for_submission(slot->submission_serial);
}

static void poll_submissions(void)
{
    for (;;) {
        VulkanCommandSlot *slot =
            find_submission(s_vk.completed_submission_serial + 1);
        VkResult result;
        uint64_t perf_start;
        if (!slot)
            return;
        perf_start = vulkan_perf_begin();
        result = s_vk.fn.GetFenceStatus(s_vk.device, slot->fence);
        vulkan_perf_finish_call(
            perf_start, &s_vk.perf.fence_poll_ticks,
            &s_vk.perf.fence_poll_calls);
        if (result == VK_NOT_READY)
            return;
        vk_require(result, "polling submitted work");
        retire_submission(slot);
    }
}

static void reset_slot(VulkanCommandSlot *slot)
{
    unsigned i;
    if (slot->descriptor_pool)
        vk_require(s_vk.fn.ResetDescriptorPool(
                       s_vk.device, slot->descriptor_pool, 0),
                   "resetting a descriptor pool");
    for (i = 0; i < slot->texture_count; ++i)
        destroy_image(&slot->textures[i]);
    for (i = 0; i < slot->upload_count; ++i)
        slot->uploads[i].used = 0;
    slot->texture_count = 0;
    slot->descriptor_count = 0;
    slot->operation_count = 0;
    slot->zpass_count = 0;
}

static void destroy_slot(VulkanCommandSlot *slot)
{
    unsigned i;
    if (slot->descriptor_pool)
        s_vk.fn.DestroyDescriptorPool(s_vk.device, slot->descriptor_pool, NULL);
    for (i = 0; i < slot->texture_count; ++i)
        destroy_image(&slot->textures[i]);
    for (i = 0; i < slot->upload_count; ++i)
        destroy_buffer(&slot->uploads[i].buffer);
    destroy_buffer(&slot->readback);
    free(slot->textures);
    free(slot->uploads);
    slot->textures = NULL;
    slot->uploads = NULL;
    slot->descriptor_pool = VK_NULL_HANDLE;
    slot->texture_count = slot->texture_capacity = 0;
    slot->upload_count = slot->upload_capacity = 0;
}

static void claim_device_thread(void)
{
    LONG current = (LONG)GetCurrentThreadId();
    LONG owner = InterlockedCompareExchange(&s_vk.device_thread, current, 0);
    if (owner && owner != current) {
        fprintf(stderr, "[GPU-Vulkan] device work moved from thread %ld"
                        " to thread %ld; Vulkan object access is not"
                        " externally synchronized\n",
                (long)owner, (long)current);
        abort();
    }
}

static VulkanCommandSlot *begin_commands(void)
{
    VulkanCommandSlot *slot;
    VkCommandBufferBeginInfo begin = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };

    claim_device_thread();
    if (s_vk.recording_slot)
        return s_vk.recording_slot;
    slot = &s_vk.slots[s_vk.next_slot++ % VULKAN_COMMAND_SLOTS];
    wait_slot(slot);
    reset_slot(slot);
    vk_require(s_vk.fn.ResetCommandBuffer(slot->command, 0), "resetting a command buffer");
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vk_require(s_vk.fn.BeginCommandBuffer(slot->command, &begin),
               "beginning a command buffer");
    slot->recording = 1;
    s_vk.recording_slot = slot;
    return slot;
}

static void assign_recorded_reports(uint64_t submission_serial)
{
    uint64_t index;
    if (!s_vk.zpass_async)
        return;
    for (index = s_vk.zpass_report_head;
         index != s_vk.zpass_report_tail; ++index) {
        VulkanVisibilityReport *report =
            &s_vk.zpass_reports[index % VULKAN_MAX_VISIBILITY_REPORTS];
        if (!report->submission_assigned) {
            report->submission_target = submission_serial;
            report->submission_assigned = 1;
        }
    }
}

static void submit_commands(VulkanCommandSlot *slot, int wait)
{
    VkSubmitInfo submit = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    VkResult result;
    if (!slot || !slot->recording)
        return;
    vk_require(s_vk.fn.EndCommandBuffer(slot->command), "ending a command buffer");
    vk_require(s_vk.fn.ResetFences(s_vk.device, 1, &slot->fence),
               "resetting a submission fence");
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &slot->command;
    bruteforce_vulkan_present_queue_lock();
    result = s_vk.fn.QueueSubmit(s_vk.queue, 1, &submit, slot->fence);
    bruteforce_vulkan_present_queue_unlock();
    vk_require(result, "submitting GPU work");
    s_vk.submissions++;
    if (slot->operation_count > s_vk.max_batch_operations)
        s_vk.max_batch_operations = slot->operation_count;
    slot->recording = 0;
    if (s_vk.recording_slot == slot)
        s_vk.recording_slot = NULL;
    slot->submission_serial = ++s_vk.last_submission_serial;
    assign_recorded_reports(slot->submission_serial);
    slot->submitted = 1;
    if (wait)
        wait_slot(slot);
}

static void finish_commands(VulkanCommandSlot *slot)
{
    slot->operation_count++;
    if (slot->operation_count >= VULKAN_BATCH_OPERATIONS ||
        slot->descriptor_count >= VULKAN_BATCH_OPERATIONS)
        submit_commands(slot, 0);
}

static void flush_recording(void)
{
    if (s_vk.recording_slot)
        submit_commands(s_vk.recording_slot, 0);
}

static VkDeviceSize aligned_offset(VkDeviceSize value, VkDeviceSize alignment)
{
    VkDeviceSize mask;
    if (!alignment)
        alignment = 1;
    mask = alignment - 1;
    if (value > UINT64_MAX - mask)
        runtime_failure("aligning an upload allocation", VK_ERROR_OUT_OF_HOST_MEMORY);
    return (value + mask) & ~mask;
}

static VkDeviceSize upload_chunk_size(VkDeviceSize required)
{
    VkDeviceSize size = VULKAN_UPLOAD_CHUNK_MIN;
    while (size < required) {
        if (size > UINT64_MAX / 2)
            return required;
        size *= 2;
    }
    return size;
}

static VulkanUpload slot_upload(VulkanCommandSlot *slot, VkDeviceSize size,
                                VkDeviceSize alignment)
{
    static const VkBufferUsageFlags usage =
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VulkanUpload result;
    VulkanUploadChunk *chunk = NULL;
    VkDeviceSize offset;
    unsigned i;

    memset(&result, 0, sizeof result);
    for (i = 0; i < slot->upload_count; ++i) {
        offset = aligned_offset(slot->uploads[i].used, alignment);
        if (offset <= slot->uploads[i].buffer.size &&
            size <= slot->uploads[i].buffer.size - offset) {
            chunk = &slot->uploads[i];
            break;
        }
    }
    if (!chunk) {
        if (slot->upload_count == slot->upload_capacity) {
            unsigned capacity = slot->upload_capacity ? slot->upload_capacity * 2 : 2;
            VulkanUploadChunk *uploads;
            if (capacity < slot->upload_capacity)
                runtime_failure("growing upload chunks", VK_ERROR_OUT_OF_HOST_MEMORY);
            uploads = realloc(slot->uploads, capacity * sizeof *uploads);
            if (!uploads)
                runtime_failure("growing upload chunks", VK_ERROR_OUT_OF_HOST_MEMORY);
            memset(uploads + slot->upload_capacity, 0,
                   (capacity - slot->upload_capacity) * sizeof *uploads);
            slot->uploads = uploads;
            slot->upload_capacity = capacity;
        }
        chunk = &slot->uploads[slot->upload_count++];
        if (!create_buffer(upload_chunk_size(size), usage,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                           VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           0, &chunk->buffer))
            runtime_failure("creating an upload buffer", VK_ERROR_OUT_OF_DEVICE_MEMORY);
        s_vk.upload_buffer_creates++;
        offset = 0;
    } else {
        offset = aligned_offset(chunk->used, alignment);
    }
    chunk->used = offset + size;
    result.buffer = chunk->buffer.buffer;
    result.offset = offset;
    result.mapped = (uint8_t *)chunk->buffer.mapped + offset;
    return result;
}

static VulkanBuffer *slot_readback(VulkanCommandSlot *slot, VkDeviceSize size)
{
    if (slot->readback.buffer && slot->readback.size < size)
        destroy_buffer(&slot->readback);
    /* The CPU reads this buffer. Memory that is visible but not cached reads at
     * a few hundred MB/s, and drivers list that type first. */
    if (!slot->readback.buffer &&
        !create_buffer(upload_chunk_size(size), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                       VK_MEMORY_PROPERTY_HOST_CACHED_BIT, &slot->readback))
        runtime_failure("creating a readback buffer", VK_ERROR_OUT_OF_DEVICE_MEMORY);
    return &slot->readback;
}

static VulkanImage *slot_texture(VulkanCommandSlot *slot)
{
    if (slot->texture_count == slot->texture_capacity) {
        unsigned capacity = slot->texture_capacity ? slot->texture_capacity * 2 : 4;
        VulkanImage *textures;
        if (capacity < slot->texture_capacity)
            runtime_failure("growing transient texture images",
                            VK_ERROR_OUT_OF_HOST_MEMORY);
        textures = realloc(slot->textures, capacity * sizeof *textures);
        if (!textures)
            runtime_failure("growing transient texture images",
                            VK_ERROR_OUT_OF_HOST_MEMORY);
        memset(textures + slot->texture_capacity, 0,
               (capacity - slot->texture_capacity) * sizeof *textures);
        slot->textures = textures;
        slot->texture_capacity = capacity;
    }
    return &slot->textures[slot->texture_count++];
}

static int readable_guest_range(uint32_t va, size_t bytes, int write)
{
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                           PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                           PAGE_EXECUTE_WRITECOPY;
    const DWORD writable = PAGE_READWRITE | PAGE_WRITECOPY |
                           PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    uintptr_t offset = (uintptr_t)xbox_GetMemoryOffset();
    uintptr_t current, end;
    uint64_t guest_end = (uint64_t)va + bytes;

    if (!va || !bytes || guest_end > UINT32_MAX || offset > UINTPTR_MAX - va)
        return 0;
    current = offset + va;
    if (bytes > UINTPTR_MAX - current)
        return 0;
    end = current + bytes;
    while (current < end) {
        MEMORY_BASIC_INFORMATION info;
        uintptr_t base;
        uintptr_t available;
        DWORD accepted = write ? writable : readable;
        if (VirtualQuery((const void *)current, &info, sizeof info) != sizeof info ||
            info.State != MEM_COMMIT || (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
            !(info.Protect & accepted))
            return 0;
        base = (uintptr_t)info.BaseAddress;
        if (current < base || current - base >= info.RegionSize)
            return 0;
        available = info.RegionSize - (current - base);
        current += available < end - current ? available : end - current;
    }
    return 1;
}

static int guarded_guest_write(void *destination, const void *source, size_t bytes)
{
    __try {
        memcpy(destination, source, bytes);
        return 1;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ||
                GetExceptionCode() == EXCEPTION_GUARD_PAGE
                    ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return 0;
    }
}

static void upload_regions_to_image(VulkanCommandSlot *slot,
                                    VulkanImage *image,
                                    const void *pixels, size_t bytes,
                                    VkBufferImageCopy *regions,
                                    uint32_t region_count)
{
    VulkanUpload staging = slot_upload(slot, bytes, 4);
    uint32_t i;
    memcpy(staging.mapped, pixels, bytes);
    for (i = 0; i < region_count; ++i)
        regions[i].bufferOffset += staging.offset;
    image_barrier(slot->command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  0, VK_ACCESS_TRANSFER_WRITE_BIT);
    s_vk.fn.CmdCopyBufferToImage(slot->command, staging.buffer, image->image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                 region_count, regions);
}

static void upload_to_image(VulkanCommandSlot *slot, VulkanImage *image,
                            const void *pixels, size_t bytes)
{
    VkBufferImageCopy copy;
    memset(&copy, 0, sizeof copy);
    copy.imageSubresource.aspectMask = image->aspect;
    copy.imageSubresource.layerCount = image->layers;
    copy.imageExtent.width = image->width;
    copy.imageExtent.height = image->height;
    copy.imageExtent.depth = 1;
    upload_regions_to_image(slot, image, pixels, bytes, &copy, 1);
}

static VulkanSurface *find_surface(uint32_t va)
{
    unsigned i;
    for (i = 0; i < s_vk.surface_count; ++i)
        if (s_vk.surfaces[i].va == va)
            return &s_vk.surfaces[i];
    return NULL;
}

static VkPipelineStageFlags image_layout_stage(VkImageLayout layout);
static VkAccessFlags image_layout_access(VkImageLayout layout);

static int ensure_surface_probe(size_t bytes)
{
    uint8_t *probe;

    if (bytes <= s_vk.surface_probe_capacity)
        return 1;
    probe = realloc(s_vk.surface_probe, bytes);
    if (!probe)
        return 0;
    s_vk.surface_probe = probe;
    s_vk.surface_probe_capacity = bytes;
    return 1;
}

static int ensure_surface_decode(size_t texels)
{
    uint32_t *decoded;

    if (texels <= s_vk.surface_decode_capacity)
        return 1;
    if (texels > SIZE_MAX / sizeof *decoded)
        return 0;
    decoded = realloc(s_vk.surface_decode, texels * sizeof *decoded);
    if (!decoded)
        return 0;
    s_vk.surface_decode = decoded;
    s_vk.surface_decode_capacity = texels;
    return 1;
}

static int same_surface_guest_identity(const GuestSpanIdentity *a,
                                       const GuestSpanIdentity *b)
{
    return a->layout == b->layout &&
           a->allocation == b->allocation &&
           a->bounds == b->bounds;
}

static int snapshot_surface_guest(VulkanSurface *surface,
                                  GuestSpanIdentity *identity)
{
    GuestCopyResult result;

    if (!ensure_surface_probe(surface->layout.span_bytes))
        return 0;
    result = gpu_guest_copy(surface->va, surface->layout.span_bytes,
                            s_vk.surface_probe,
                            GUEST_BOUNDS_TRACK_IF_REGISTERED, identity);
    if (result != GUEST_COPY_OK) {
        fprintf(stderr, "[GPU-Vulkan] cannot snapshot guest color surface"
                        " %08X (result %d)\n", surface->va, (int)result);
        return 0;
    }
    return 1;
}

static void remember_surface_guest(VulkanSurface *surface,
                                   const GuestSpanIdentity *identity)
{
    memcpy(surface->guest_shadow, s_vk.surface_probe,
           surface->guest_shadow_bytes);
    surface->guest_identity = *identity;
    surface->guest_epoch = 0;
    surface->guest_check_flip = s_vk.flips;
}

static int decode_surface_guest(VulkanSurface *surface)
{
    size_t texels = (size_t)surface->layout.width * surface->layout.height;
    uint32_t y;

    if (!ensure_surface_decode(texels))
        return 0;
    for (y = 0; y < surface->layout.height; ++y) {
        const uint8_t *source =
            surface->guest_shadow + (size_t)y * surface->layout.pitch;
        uint32_t *destination =
            s_vk.surface_decode + (size_t)y * surface->layout.width;
        uint32_t x;
        if (surface->layout.bytes_per_pixel == 4) {
            memcpy(destination, source,
                   (size_t)surface->layout.width * sizeof *destination);
            continue;
        }
        for (x = 0; x < surface->layout.width; ++x) {
            uint16_t pixel;
            uint32_t r, g, b;
            memcpy(&pixel, source + (size_t)x * 2, sizeof pixel);
            r = (pixel >> 11) & 0x1Fu;
            g = (pixel >> 5) & 0x3Fu;
            b = pixel & 0x1Fu;
            r = (r << 3) | (r >> 2);
            g = (g << 2) | (g >> 4);
            b = (b << 3) | (b >> 2);
            destination[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
    return 1;
}

static void ensure_surface_logical(VulkanSurface *surface)
{
    if (surface->logical.image)
        return;
    if (!create_image(surface->layout.width, surface->layout.height,
                      VK_FORMAT_B8G8R8A8_UNORM,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, &surface->logical))
        runtime_failure("creating a logical color resolve surface",
                        VK_ERROR_OUT_OF_DEVICE_MEMORY);
}

static int upload_surface_guest(VulkanSurface *surface,
                                VulkanCommandSlot *slot)
{
    size_t texels = (size_t)surface->layout.width * surface->layout.height;
    VkImageLayout old_layout = surface->image.layout;

    if (!decode_surface_guest(surface))
        return 0;
    if (surface_scaled(surface)) {
        /*
         * Guest memory holds the logical picture. Upload it at guest size and
         * resample it into the physical target, as the D3D11 seed does.
         */
        ensure_surface_logical(surface);
        old_layout = surface->logical.layout;
        if (old_layout != VK_IMAGE_LAYOUT_UNDEFINED)
            image_barrier(slot->command, &surface->logical,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          image_layout_stage(old_layout),
                          VK_PIPELINE_STAGE_TRANSFER_BIT,
                          image_layout_access(old_layout),
                          VK_ACCESS_TRANSFER_WRITE_BIT);
        upload_to_image(slot, &surface->logical, s_vk.surface_decode,
                        texels * sizeof *s_vk.surface_decode);
        image_barrier(slot->command, &surface->logical,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_ACCESS_SHADER_READ_BIT);
        record_scale_blit(slot, &surface->logical,
                          surface->layout.width, surface->layout.height,
                          &surface->image, surface->pw, surface->ph);
        surface->guest_pending_upload = 0;
        s_vk.guest_surface_uploads++;
        return 1;
    }
    if (old_layout != VK_IMAGE_LAYOUT_UNDEFINED)
        image_barrier(slot->command, &surface->image,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      image_layout_stage(old_layout),
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      image_layout_access(old_layout),
                      VK_ACCESS_TRANSFER_WRITE_BIT);
    upload_to_image(slot, &surface->image, s_vk.surface_decode,
                    texels * sizeof *s_vk.surface_decode);
    image_barrier(slot->command, &surface->image,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    surface->guest_pending_upload = 0;
    s_vk.guest_surface_uploads++;
    return 1;
}

enum { VULKAN_CONFLICT_REPORTS = 16, VULKAN_CHANGE_REPORTS = 32 };

static void report_surface_change(const VulkanSurface *surface,
                                  const GpuSurfaceLayout *layout,
                                  const char *what)
{
    static unsigned reports;
    if (reports == VULKAN_CHANGE_REPORTS)
        return;
    reports++;
    fprintf(stderr, "[GPU-Vulkan] color surface %08X (%ux%u pitch %u bpp %u)",
            surface->va, surface->layout.width, surface->layout.height,
            surface->layout.pitch, surface->layout.bytes_per_pixel);
    if (layout)
        fprintf(stderr, " is now %ux%u pitch %u bpp %u", layout->width,
                layout->height, layout->pitch, layout->bytes_per_pixel);
    fprintf(stderr, ": %s%s\n", what, reports == VULKAN_CHANGE_REPORTS
                                       ? " (further reports suppressed)" : "");
}

/* Whether the memory a surface was made for is still that allocation. */
static int surface_memory_current(const VulkanSurface *surface)
{
    return gpu_guest_identity_still_valid(
        surface->va, surface->guest_shadow_bytes,
        GUEST_BOUNDS_TRACK_IF_REGISTERED, &surface->guest_identity);
}

static int sync_surface_guest(VulkanSurface *surface,
                              VulkanCommandSlot *slot, int force,
                              int upload)
{
    static unsigned reports;
    GuestSpanIdentity identity;
    int identity_changed;
    int bytes_changed;
    int changed;

    if (!force && surface->guest_check_flip == s_vk.flips) {
        if (upload && surface->guest_pending_upload &&
            !upload_surface_guest(surface, slot))
            return 0;
        return 1;
    }
    if (s_vk.compare_in_place) {
        GuestKeptSpan kept;
        GuestMatch match;
        kept.va = surface->va;
        kept.bytes = surface->guest_shadow_bytes;
        kept.kept = surface->guest_shadow;
        kept.identity = &surface->guest_identity;
        match = gpu_guest_compare(&kept, 1, GUEST_BOUNDS_TRACK_IF_REGISTERED,
                                  &surface->guest_epoch);
        if (match == GUEST_MATCH_SAME) {
            surface->guest_check_flip = s_vk.flips;
            return !(upload && surface->guest_pending_upload) ||
                   upload_surface_guest(surface, slot);
        }
        /* The GPU's picture wins, so the new bytes only matter for a report. */
        if (match == GUEST_MATCH_DIFFERENT && surface->gpu_dirty &&
            reports >= VULKAN_CONFLICT_REPORTS) {
            surface->guest_check_flip = s_vk.flips;
            s_vk.guest_surface_conflicts++;
            return 2;
        }
    }
    if (!snapshot_surface_guest(surface, &identity))
        return 0;
    identity_changed =
        !same_surface_guest_identity(&surface->guest_identity, &identity);
    bytes_changed =
        memcmp(surface->guest_shadow, s_vk.surface_probe,
               surface->guest_shadow_bytes) != 0;
    changed = identity_changed || bytes_changed;
    surface->guest_check_flip = s_vk.flips;
    if (changed) {
        if (surface->gpu_dirty && identity_changed) {
            report_surface_change(surface, NULL, "its memory was freed; the"
                                                 " drawn picture is dropped");
            surface->gpu_dirty = 0;
        }
        if (surface->gpu_dirty) {
            s_vk.guest_surface_conflicts++;
            if (reports < VULKAN_CONFLICT_REPORTS) {
                size_t first = SIZE_MAX;
                size_t last = 0;
                size_t count = 0;
                size_t i;
                for (i = 0; i < surface->guest_shadow_bytes; ++i) {
                    if (surface->guest_shadow[i] == s_vk.surface_probe[i])
                        continue;
                    if (first == SIZE_MAX)
                        first = i;
                    last = i;
                    count++;
                }
                reports++;
                fprintf(stderr, "[GPU-Vulkan] guest writes raced GPU color work"
                                " on surface %08X at flip %llu; changed %zu bytes"
                                " in [%zu,%zu] of %zu (%ux%u pitch %u bpp %u);"
                                " preserving the GPU frame%s\n",
                        surface->va, (unsigned long long)s_vk.flips, count,
                        first == SIZE_MAX ? 0 : first,
                        first == SIZE_MAX ? 0 : last,
                        surface->guest_shadow_bytes,
                        surface->layout.width, surface->layout.height,
                        surface->layout.pitch, surface->layout.bytes_per_pixel,
                        reports == VULKAN_CONFLICT_REPORTS
                            ? " (further reports suppressed)" : "");
            }
            return 2;
        }
        remember_surface_guest(surface, &identity);
        surface->guest_pending_upload = 1;
        s_vk.guest_surface_preserves++;
    }
    if (upload && surface->guest_pending_upload &&
        !upload_surface_guest(surface, slot))
        return 0;
    return 1;
}

/* The checked layout of a color target and its physical size when it is
 * `height` lines tall, or as tall as the target for 0. */
static GpuSurfaceLayout target_layout(const Nv2aSurface *input, uint32_t height,
                                      uint32_t *pw, uint32_t *ph)
{
    GpuSurfaceLayout layout;
    Nv2aSurface target;
    uint32_t aa_sx;
    uint32_t aa_sy;

    if (input) {
        target = *input;
        if (height > target.height)
            target.height = height;
    }
    if (!input || !input->color_va || !gpu_surface_layout(&target, &layout) ||
        input->pitch % layout.bytes_per_pixel != 0 ||
        layout.width > 16384 || layout.height > 16384) {
        fprintf(stderr, "[GPU-Vulkan] invalid color surface layout\n");
        abort();
    }
    aa_sx = input->aa_sx > 1 ? input->aa_sx : 1;
    aa_sy = input->aa_sy > 1 ? input->aa_sy : 1;
    if (!gpu_scale_surface_size(layout.width, layout.height, aa_sx, aa_sy,
                                pw, ph) ||
        *pw > s_vk.properties.limits.maxImageDimension2D ||
        *ph > s_vk.properties.limits.maxImageDimension2D) {
        fprintf(stderr, "[GPU-Vulkan] color surface %08X (%ux%u, AA %ux%u)"
                        " has no supported physical size at render scale"
                        " %.3f\n", input->color_va, layout.width,
                layout.height, aa_sx, aa_sy, gpu_scale_value());
        abort();
    }
    return layout;
}

/* Give a surface this layout and fill its new image from guest memory, with
 * `drawn` over it: the bytes of a picture that guest memory does not hold. */
static void create_surface(VulkanSurface *surface, const Nv2aSurface *input,
                           const GpuSurfaceLayout *layout,
                           uint32_t pw, uint32_t ph, const uint8_t *drawn,
                           size_t drawn_bytes, VulkanCommandSlot *slot)
{
    GuestSpanIdentity identity;
    uint8_t *shadow;

    surface->va = input->color_va;
    surface->layout = *layout;
    surface->aa_sx = input->aa_sx > 1 ? input->aa_sx : 1;
    surface->aa_sy = input->aa_sy > 1 ? input->aa_sy : 1;
    surface->pw = pw;
    surface->ph = ph;
    shadow = realloc(surface->guest_shadow, layout->span_bytes);
    if (shadow) {
        surface->guest_shadow = shadow;
        surface->guest_shadow_bytes = layout->span_bytes;
    }
    if (!shadow || !snapshot_surface_guest(surface, &identity)) {
        fprintf(stderr, "[GPU-Vulkan] cannot allocate or initialize color"
                        " surface snapshot\n");
        abort();
    }
    remember_surface_guest(surface, &identity);
    if (!create_image(pw, ph, VK_FORMAT_B8G8R8A8_UNORM,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, &surface->image)) {
        runtime_failure("creating a color surface", VK_ERROR_OUT_OF_DEVICE_MEMORY);
    }
    if (drawn_bytes > layout->span_bytes)
        drawn_bytes = layout->span_bytes;
    if (drawn_bytes)
        memcpy(surface->guest_shadow, drawn, drawn_bytes);
    if (!upload_surface_guest(surface, slot))
        runtime_failure("uploading a guest color surface",
                        VK_ERROR_OUT_OF_HOST_MEMORY);
    if (drawn_bytes)                /* the shadow is what guest memory holds */
        memcpy(surface->guest_shadow, s_vk.surface_probe, drawn_bytes);
}

static int vulkan_readback_internal(uint32_t color_va, int publish_source,
                                    uint8_t *store);

/* The drawn picture as guest memory would hold it, without writing it there. */
static uint8_t *copy_drawn_bytes(VulkanSurface *surface)
{
    uint8_t *bytes = malloc(surface->layout.span_bytes);
    if (!bytes || !vulkan_readback_internal(surface->va, 0, bytes))
        runtime_failure("copying a drawn color surface",
                        VK_ERROR_OUT_OF_HOST_MEMORY);
    return bytes;
}

/* Whether guest memory in [start, end) still holds what the surface last saw
 * there. If not, the CPU has written it since, and its bytes are the newer. */
static int surface_guest_untouched(VulkanSurface *surface, uint64_t start,
                                   uint64_t end)
{
    uint64_t last = (uint64_t)surface->va + surface->guest_shadow_bytes;
    GuestSpanIdentity identity;
    size_t bytes;

    if (start < surface->va)
        start = surface->va;
    if (end > last)
        end = last;
    if (start >= end)
        return 1;
    bytes = (size_t)(end - start);
    return ensure_surface_probe(bytes) &&
           gpu_guest_copy((uint32_t)start, bytes, s_vk.surface_probe,
                          GUEST_BOUNDS_TRACK_IF_REGISTERED,
                          &identity) == GUEST_COPY_OK &&
           memcmp(surface->guest_shadow + (size_t)(start - surface->va),
                  s_vk.surface_probe, bytes) == 0;
}

/*
 * The title may bind one color address with different layouts. This runs
 * before a draw or a clear starts recording, because it may have to submit.
 *
 * With the same rows only the height differs: a shorter use stays inside the
 * taller image, as in D3D11, and a taller one enlarges it and keeps the picture
 * at its full resolution. Any other change reads the same bytes in another way:
 * the new image starts from guest memory with the drawn picture's bytes over it.
 * Guest memory is not written. The title's shadow maps are drawn at an address
 * the pushbuffer ring also uses (docs/RENDERING.md), where that would destroy
 * commands that have not run yet.
 */
static void adapt_surface(const Nv2aSurface *input)
{
    VulkanSurface *surface = find_surface(input ? input->color_va : 0);
    GpuSurfaceLayout layout;
    VulkanCommandSlot *slot;
    VkImageCopy copy;
    uint32_t pw;
    uint32_t ph;
    uint32_t old_pw;
    uint32_t old_ph;
    uint8_t *drawn = NULL;
    size_t drawn_bytes = 0;
    unsigned retired;
    int dirty;
    int same_rows;

    if (!surface)
        return;
    if (surface->guest_check_flip != s_vk.flips &&
        !surface_memory_current(surface)) {
        layout = target_layout(input, 0, &pw, &ph);
        report_surface_change(surface, &layout, "its memory was freed; the"
                                                " drawn picture is dropped");
        same_rows = 0;
        surface->gpu_dirty = 0;
    } else {
        layout = target_layout(input, surface->layout.height, &pw, &ph);
        old_pw = pw;
        old_ph = ph;
        /* Another anti-aliasing mode gives the same rows another size. */
        same_rows = surface->layout.pitch == layout.pitch &&
                    surface->layout.bytes_per_pixel == layout.bytes_per_pixel &&
                    (layout.height == surface->layout.height ||
                     gpu_scale_surface_size(surface->layout.width,
                                            surface->layout.height,
                                            input->aa_sx > 1 ? input->aa_sx : 1,
                                            input->aa_sy > 1 ? input->aa_sy : 1,
                                            &old_pw, &old_ph)) &&
                    old_pw == surface->pw && old_ph == surface->ph;
        if (same_rows && layout.height == surface->layout.height)
            return;
        if (!same_rows) {
            layout = target_layout(input, 0, &pw, &ph);
            report_surface_change(surface, &layout,
                                  surface->gpu_dirty
                                      ? "it starts from the drawn picture's bytes"
                                      : "it starts from guest memory");
            if (surface->gpu_dirty) {
                drawn = copy_drawn_bytes(surface);
                drawn_bytes = surface->layout.span_bytes;
            }
        }
    }

    slot = begin_commands();
    if (same_rows) {
        report_surface_change(surface, &layout, "the picture is kept");
        if (!sync_surface_guest(surface, slot, 1, 1)) {
            fprintf(stderr, "[GPU-Vulkan] cannot synchronize guest color"
                            " surface %08X\n", surface->va);
            abort();
        }
    }
    dirty = surface->gpu_dirty;
    old_ph = surface->ph;
    retired = slot->texture_count;
    /* Earlier work may still use these: they go when this batch has finished. */
    *slot_texture(slot) = surface->image;
    *slot_texture(slot) = surface->logical;
    *slot_texture(slot) = surface->sample_copy;
    memset(&surface->image, 0, sizeof surface->image);
    memset(&surface->logical, 0, sizeof surface->logical);
    memset(&surface->sample_copy, 0, sizeof surface->sample_copy);
    surface->guest_pending_upload = 0;
    create_surface(surface, input, &layout, pw, ph, drawn, drawn_bytes, slot);
    free(drawn);
    surface->gpu_dirty = dirty;
    surface->stored_count = 0;
    if (same_rows) {
        VulkanImage *source = &slot->textures[retired];
        VkImageLayout old_layout = source->layout;
        image_barrier(slot->command, source,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      image_layout_stage(old_layout),
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      image_layout_access(old_layout),
                      VK_ACCESS_TRANSFER_READ_BIT);
        image_barrier(slot->command, &surface->image,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT);
        memset(&copy, 0, sizeof copy);
        copy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy.srcSubresource.layerCount = 1;
        copy.dstSubresource = copy.srcSubresource;
        copy.extent.width = pw;
        copy.extent.height = old_ph;
        copy.extent.depth = 1;
        s_vk.fn.CmdCopyImage(slot->command, source->image,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             surface->image.image,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        image_barrier(slot->command, &surface->image,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    }
    finish_commands(slot);
}

/* adapt_surface has run: an existing surface holds the target's layout. */
static VulkanSurface *get_surface(const Nv2aSurface *input, VulkanCommandSlot *slot)
{
    VulkanSurface *surface = find_surface(input ? input->color_va : 0);
    GpuSurfaceLayout layout;
    uint32_t pw;
    uint32_t ph;

    if (surface) {
        if (!sync_surface_guest(surface, slot, 0, 1)) {
            fprintf(stderr, "[GPU-Vulkan] cannot synchronize guest color"
                            " surface %08X\n", input->color_va);
            abort();
        }
        return surface;
    }
    layout = target_layout(input, 0, &pw, &ph);
    if (s_vk.surface_count == VULKAN_MAX_SURFACES) {
        fprintf(stderr, "[GPU-Vulkan] color surface limit reached\n");
        abort();
    }
    surface = &s_vk.surfaces[s_vk.surface_count++];
    memset(surface, 0, sizeof *surface);
    create_surface(surface, input, &layout, pw, ph, NULL, 0, slot);
    return surface;
}

static VkFormat current_depth_format(void)
{
    uint32_t format = (nv2a_backend_reg(0x0208) >> 4) & 0xFu;
    return format == 1 ? s_vk.depth16_format : s_vk.depth_stencil_format;
}

static VulkanDepth *get_depth(const Nv2aRenderState *state,
                              const VulkanSurface *surface,
                              VulkanCommandSlot *slot)
{
    VulkanDepth *depth = NULL;
    VkClearDepthStencilValue clear = { 1.0f, 0 };
    VkImageSubresourceRange range;
    VkFormat format;
    VkImageAspectFlags aspect;
    uint32_t width;
    uint32_t height;
    unsigned i;

    if (!state || !state->zeta_va)
        return NULL;
    /* Z16 and Z24S8 use of one address keep an image each: the bits of one
     * mean nothing in the other, so the title must clear between them. */
    format = current_depth_format();
    for (i = 0; i < s_vk.depth_count; ++i)
        if (s_vk.depths[i].va == state->zeta_va &&
            s_vk.depths[i].image.format == format) {
            depth = &s_vk.depths[i];
            break;
        }
    aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (format == VK_FORMAT_D24_UNORM_S8_UINT ||
        format == VK_FORMAT_D32_SFLOAT_S8_UINT)
        aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    width = surface->pw;
    height = surface->ph;
    if (depth) {
        static unsigned reports;
        /* Targets of several sizes share one depth buffer, as in D3D11: a
         * smaller one uses its corner, and a larger one enlarges it, cleared. */
        if (depth->width >= width && depth->height >= height)
            return depth;
        if (width < depth->width)
            width = depth->width;
        if (height < depth->height)
            height = depth->height;
        if (reports < VULKAN_CHANGE_REPORTS) {
            reports++;
            fprintf(stderr, "[GPU-Vulkan] depth surface %08X grows from %ux%u to"
                            " %ux%u for color surface %08X and is cleared%s\n",
                    depth->va, depth->width, depth->height, width, height,
                    surface->va, reports == VULKAN_CHANGE_REPORTS
                                     ? " (further reports suppressed)" : "");
        }
        *slot_texture(slot) = depth->image;
        *slot_texture(slot) = depth->packed;
    } else {
        if (s_vk.depth_count == VULKAN_MAX_DEPTHS) {
            fprintf(stderr, "[GPU-Vulkan] depth surface limit reached\n");
            abort();
        }
        depth = &s_vk.depths[s_vk.depth_count++];
    }
    memset(depth, 0, sizeof *depth);
    depth->va = state->zeta_va;
    depth->width = width;
    depth->height = height;
    depth->logical_width = surface->layout.width;
    depth->logical_height = surface->layout.height;
    depth->aa_sx = surface->aa_sx;
    depth->aa_sy = surface->aa_sy;
    if (!create_depth_image(depth->width, depth->height, format, aspect,
                            &depth->image))
        runtime_failure("creating a depth surface", VK_ERROR_OUT_OF_DEVICE_MEMORY);
    image_barrier(slot->command, &depth->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  0, VK_ACCESS_TRANSFER_WRITE_BIT);
    memset(&range, 0, sizeof range);
    range.aspectMask = aspect;
    range.levelCount = 1;
    range.layerCount = 1;
    s_vk.fn.CmdClearDepthStencilImage(slot->command, depth->image.image,
                                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                      &clear, 1, &range);
    image_barrier(slot->command, &depth->image,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                  VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                  VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    return depth;
}

/* A clear starts a new picture, so it also tells which memory this is now. */
static void depth_drawn(VulkanDepth *depth, int cleared)
{
    uint32_t word;

    if ((cleared || !depth->drawn_serial) &&
        gpu_guest_copy(depth->va, sizeof word, &word,
                       GUEST_BOUNDS_TRACK_IF_REGISTERED,
                       &depth->guest_identity) != GUEST_COPY_OK)
        memset(&depth->guest_identity, 0, sizeof depth->guest_identity);
    depth->pitch = nv2a_backend_reg(0x020C) >> 16;
    depth->drawn_serial = ++s_vk.drawn_serial;
}

static int map_compare(uint32_t value, VkCompareOp *operation)
{
    if (value < 0x200u || value > 0x207u)
        return 0;
    *operation = (VkCompareOp)(VK_COMPARE_OP_NEVER + (value - 0x200u));
    return 1;
}

static int map_stencil(uint32_t value, VkStencilOp *operation)
{
    switch (value) {
    case 0: *operation = VK_STENCIL_OP_ZERO; return 1;
    case 0x1E00: *operation = VK_STENCIL_OP_KEEP; return 1;
    case 0x1E01: *operation = VK_STENCIL_OP_REPLACE; return 1;
    case 0x1E02: *operation = VK_STENCIL_OP_INCREMENT_AND_CLAMP; return 1;
    case 0x1E03: *operation = VK_STENCIL_OP_DECREMENT_AND_CLAMP; return 1;
    case 0x150A: *operation = VK_STENCIL_OP_INVERT; return 1;
    case 0x8507: *operation = VK_STENCIL_OP_INCREMENT_AND_WRAP; return 1;
    case 0x8508: *operation = VK_STENCIL_OP_DECREMENT_AND_WRAP; return 1;
    default: return 0;
    }
}

static int map_blend_factor(uint32_t value, VkBlendFactor *factor)
{
    switch (value) {
    case 0: *factor = VK_BLEND_FACTOR_ZERO; return 1;
    case 1: *factor = VK_BLEND_FACTOR_ONE; return 1;
    case 0x300: *factor = VK_BLEND_FACTOR_SRC_COLOR; return 1;
    case 0x301: *factor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR; return 1;
    case 0x302: *factor = VK_BLEND_FACTOR_SRC_ALPHA; return 1;
    case 0x303: *factor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; return 1;
    case 0x304: *factor = VK_BLEND_FACTOR_DST_ALPHA; return 1;
    case 0x305: *factor = VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA; return 1;
    case 0x306: *factor = VK_BLEND_FACTOR_DST_COLOR; return 1;
    case 0x307: *factor = VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR; return 1;
    case 0x308: *factor = VK_BLEND_FACTOR_SRC_ALPHA_SATURATE; return 1;
    case 0x8001: *factor = VK_BLEND_FACTOR_CONSTANT_COLOR; return 1;
    case 0x8002: *factor = VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR; return 1;
    case 0x8003: *factor = VK_BLEND_FACTOR_CONSTANT_ALPHA; return 1;
    case 0x8004: *factor = VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA; return 1;
    default: return 0;
    }
}

static int map_blend_op(uint32_t value, VkBlendOp *operation)
{
    switch (value) {
    case 0x8006: *operation = VK_BLEND_OP_ADD; return 1;
    case 0x800A: *operation = VK_BLEND_OP_SUBTRACT; return 1;
    case 0x800B: *operation = VK_BLEND_OP_REVERSE_SUBTRACT; return 1;
    case 0x8007: *operation = VK_BLEND_OP_MIN; return 1;
    case 0x8008: *operation = VK_BLEND_OP_MAX; return 1;
    default: return 0;
    }
}

static VkColorComponentFlags color_mask(uint32_t mask)
{
    VkColorComponentFlags result = 0;
    if (mask & 0x00010000u) result |= VK_COLOR_COMPONENT_R_BIT;
    if (mask & 0x00000100u) result |= VK_COLOR_COMPONENT_G_BIT;
    if (mask & 0x00000001u) result |= VK_COLOR_COMPONENT_B_BIT;
    if (mask & 0x01000000u) result |= VK_COLOR_COMPONENT_A_BIT;
    return result;
}

static int pipeline_key(const Nv2aRenderState *state, VkFormat color,
                        VkFormat depth, int clear_shader,
                        VkColorComponentFlags clear_mask,
                        VulkanPipelineKey *key)
{
    memset(key, 0, sizeof *key);
    key->color_format = color;
    key->depth_format = depth;
    key->stencil_format =
        depth == VK_FORMAT_D24_UNORM_S8_UINT ||
        depth == VK_FORMAT_D32_SFLOAT_S8_UINT ? depth : VK_FORMAT_UNDEFINED;
    key->src_color = key->src_alpha = VK_BLEND_FACTOR_ONE;
    key->dst_color = key->dst_alpha = VK_BLEND_FACTOR_ZERO;
    key->color_op = key->alpha_op = VK_BLEND_OP_ADD;
    key->depth_compare = VK_COMPARE_OP_ALWAYS;
    key->stencil_compare = VK_COMPARE_OP_ALWAYS;
    key->stencil_fail = key->stencil_depth_fail = key->stencil_pass = VK_STENCIL_OP_KEEP;
    key->stencil_compare_mask = key->stencil_write_mask = 0xFF;
    key->color_mask = clear_shader ? clear_mask :
                      state ? color_mask(state->color_mask) :
                      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                      VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    key->front_face = VK_FRONT_FACE_CLOCKWISE;
    key->clear_shader = (uint8_t)clear_shader;
    if (clear_shader || !state)
        return 1;
    if (state->blend_enable) {
        if (!map_blend_factor(state->blend_src, &key->src_color) ||
            !map_blend_factor(state->blend_dst, &key->dst_color) ||
            !map_blend_op(state->blend_eq, &key->color_op))
            return 0;
        key->src_alpha = key->src_color;
        key->dst_alpha = key->dst_color;
        key->alpha_op = key->color_op;
        key->blend_enable = 1;
    }
    if (depth != VK_FORMAT_UNDEFINED) {
        if (!map_compare(state->depth_func, &key->depth_compare))
            return 0;
        key->depth_test = state->depth_test_enable != 0;
        key->depth_write = state->depth_write != 0;
        if (state->stencil_enable && key->stencil_format != VK_FORMAT_UNDEFINED) {
            if (!map_compare(state->stencil_func, &key->stencil_compare) ||
                !map_stencil(state->stencil_fail, &key->stencil_fail) ||
                !map_stencil(state->stencil_zfail, &key->stencil_depth_fail) ||
                !map_stencil(state->stencil_zpass, &key->stencil_pass))
                return 0;
            key->stencil_compare_mask = state->stencil_func_mask;
            key->stencil_write_mask = state->stencil_write_mask;
            key->stencil_reference = state->stencil_ref & 0xFFu;
            key->stencil_enable = 1;
        }
    }
    if (state->cull_enable) {
        if (state->cull_face == 0x404)
            key->cull_mode = VK_CULL_MODE_FRONT_BIT;
        else if (state->cull_face == 0x405)
            key->cull_mode = VK_CULL_MODE_BACK_BIT;
        else if (state->cull_face == 0x408)
            key->cull_mode = VK_CULL_MODE_FRONT_AND_BACK;
        else
            return 0;
    }
    if (state->front_face == 0x900)
        key->front_face = VK_FRONT_FACE_CLOCKWISE;
    else if (state->front_face == 0x901)
        key->front_face = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    else
        return 0;
    return 1;
}

static VkPipeline create_pipeline(const VulkanPipelineKey *key, VkResult *creation_result)
{
    VkPipelineShaderStageCreateInfo stages[3];
    VkVertexInputBindingDescription binding;
    VkVertexInputAttributeDescription attributes[8];
    VkPipelineVertexInputStateCreateInfo vertices = {
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO
    };
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO
    };
    VkPipelineViewportStateCreateInfo viewport = {
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO
    };
    VkPipelineRasterizationStateCreateInfo raster = {
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO
    };
    VkPipelineMultisampleStateCreateInfo multisample = {
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO
    };
    VkPipelineDepthStencilStateCreateInfo depth = {
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO
    };
    VkPipelineColorBlendAttachmentState attachment;
    VkPipelineColorBlendStateCreateInfo blend = {
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO
    };
    VkDynamicState dynamic_states[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_BLEND_CONSTANTS,
        VK_DYNAMIC_STATE_DEPTH_BIAS,        /* last: transformed batches only */
    };
    VkPipelineDynamicStateCreateInfo dynamic = {
        VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO
    };
    VkPipelineRenderingCreateInfo rendering = {
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO
    };
    VkGraphicsPipelineCreateInfo info = {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO
    };
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkStencilOpState stencil;
    VkSpecializationMapEntry fixed_entries[VULKAN_FIXED_STATE_WORDS];
    VkSpecializationInfo fixed;
    VkResult result;
    unsigned fragment_stage = key->vsh_shader ? 2 : 1;
    unsigned i;

    memset(stages, 0, sizeof stages);
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = key->vertex_program
                       ? s_vk.vertex_programs[key->vertex_program - 1]->module :
                       key->resolve_shader ? s_vk.resolve_vs :
                       key->vsh_shader ? s_vk.vsh_vs :
                       key->clear_shader ? s_vk.clear_vs :
                       key->extended_shader ? s_vk.extended_vs : s_vk.base_vs;
    stages[0].pName = key->vertex_program ? GPU_VSH_SPIRV_ENTRY :
                      key->resolve_shader ? "resolve_vs" :
                      key->vsh_shader ? "vsh_vs" :
                      key->clear_shader ? "clear_vs" :
                      key->extended_shader ? "extended_vs" : "base_vs";
    if (key->vsh_shader) {
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_GEOMETRY_BIT;
        stages[1].module = s_vk.vsh_gs;
        stages[1].pName = "vsh_gs";
    }
    stages[fragment_stage].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[fragment_stage].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[fragment_stage].module =
        key->resolve_shader == 3 ? s_vk.depth_color_ps :
        key->resolve_shader == 2 ? s_vk.resolve_box_ps :
        key->resolve_shader ? s_vk.resolve_bilinear_ps :
        key->clear_shader ? s_vk.clear_ps :
        key->extended_shader == VULKAN_EXTENDED_FIXED ? s_vk.extended_fixed_ps :
        key->extended_shader ? s_vk.extended_ps : s_vk.base_ps;
    stages[fragment_stage].pName =
        key->resolve_shader == 3 ? "depth_color_ps" :
        key->resolve_shader == 2 ? "resolve_box_ps" :
        key->resolve_shader ? "resolve_bilinear_ps" :
        key->clear_shader ? "clear_ps" :
        key->extended_shader ? "extended_ps" : "base_ps";
    if (key->extended_shader == VULKAN_EXTENDED_FIXED) {
        for (i = 0; i < VULKAN_FIXED_STATE_WORDS; ++i) {
            fixed_entries[i].constantID = i;
            fixed_entries[i].offset = i * sizeof(uint32_t);
            fixed_entries[i].size = sizeof(uint32_t);
        }
        fixed.mapEntryCount = VULKAN_FIXED_STATE_WORDS;
        fixed.pMapEntries = fixed_entries;
        fixed.dataSize = sizeof key->state;
        fixed.pData = &key->state;
        stages[fragment_stage].pSpecializationInfo = &fixed;
    }

    memset(&binding, 0, sizeof binding);
    binding.binding = 0;
    binding.stride = key->extended_shader ? sizeof(Nv2aXVertex)
                                          : sizeof(VulkanVertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    memset(attributes, 0, sizeof attributes);
    attributes[0].location = 0;
    attributes[0].binding = 0;
    attributes[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributes[0].offset = offsetof(VulkanVertex, position);
    attributes[1].location = 1;
    attributes[1].binding = 0;
    attributes[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributes[1].offset = offsetof(VulkanVertex, color);
    attributes[2].location = 2;
    attributes[2].binding = 0;
    if (key->extended_shader) {
        attributes[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributes[2].offset = offsetof(Nv2aXVertex, d1);
        attributes[3].location = 3;
        attributes[3].binding = 0;
        attributes[3].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributes[3].offset = offsetof(Nv2aXVertex, fog);
        attributes[4].location = 4;
        attributes[4].binding = 0;
        attributes[4].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributes[4].offset = offsetof(Nv2aXVertex, tc[0]);
        attributes[5].location = 5;
        attributes[5].binding = 0;
        attributes[5].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributes[5].offset = offsetof(Nv2aXVertex, tc[1]);
        attributes[6].location = 6;
        attributes[6].binding = 0;
        attributes[6].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributes[6].offset = offsetof(Nv2aXVertex, tc[2]);
        attributes[7].location = 7;
        attributes[7].binding = 0;
        attributes[7].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributes[7].offset = offsetof(Nv2aXVertex, tc[3]);
    } else {
        attributes[2].format = VK_FORMAT_R32G32_SFLOAT;
        attributes[2].offset = offsetof(VulkanVertex, uv);
    }
    if (!key->clear_shader && !key->vsh_shader && !key->resolve_shader) {
        vertices.vertexBindingDescriptionCount = 1;
        vertices.pVertexBindingDescriptions = &binding;
        vertices.vertexAttributeDescriptionCount = key->extended_shader ? 8 : 3;
        vertices.pVertexAttributeDescriptions = attributes;
    }
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = key->cull_mode;
    raster.frontFace = key->front_face;
    raster.lineWidth = 1.0f;
    raster.depthBiasEnable = key->extended_shader || key->vsh_shader;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    depth.depthTestEnable = key->depth_test;
    depth.depthWriteEnable = key->depth_write;
    depth.depthCompareOp = key->depth_compare;
    depth.stencilTestEnable = key->stencil_enable;
    memset(&stencil, 0, sizeof stencil);
    stencil.failOp = key->stencil_fail;
    stencil.passOp = key->stencil_pass;
    stencil.depthFailOp = key->stencil_depth_fail;
    stencil.compareOp = key->stencil_compare;
    stencil.compareMask = key->stencil_compare_mask;
    stencil.writeMask = key->stencil_write_mask;
    stencil.reference = key->stencil_reference;
    depth.front = depth.back = stencil;
    memset(&attachment, 0, sizeof attachment);
    attachment.blendEnable = key->blend_enable;
    attachment.srcColorBlendFactor = key->src_color;
    attachment.dstColorBlendFactor = key->dst_color;
    attachment.colorBlendOp = key->color_op;
    attachment.srcAlphaBlendFactor = key->src_alpha;
    attachment.dstAlphaBlendFactor = key->dst_alpha;
    attachment.alphaBlendOp = key->alpha_op;
    attachment.colorWriteMask = key->color_mask;
    blend.attachmentCount = 1;
    blend.pAttachments = &attachment;
    dynamic.dynamicStateCount = sizeof dynamic_states / sizeof dynamic_states[0]
                              - (raster.depthBiasEnable ? 0u : 1u);
    dynamic.pDynamicStates = dynamic_states;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &key->color_format;
    rendering.depthAttachmentFormat = key->depth_format;
    rendering.stencilAttachmentFormat = key->stencil_format;
    info.pNext = &rendering;
    info.stageCount = key->vsh_shader ? 3 : 2;
    info.pStages = stages;
    info.pVertexInputState = &vertices;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = s_vk.pipeline_layout;
    result = test_failure("graphics-pipeline") ||
             (key->extended_shader == VULKAN_EXTENDED_FIXED &&
              test_failure("fixed-pipeline"))
           ? VK_ERROR_INITIALIZATION_FAILED
           : s_vk.fn.CreateGraphicsPipelines(s_vk.device, VK_NULL_HANDLE, 1,
                                             &info, NULL, &pipeline);
    if (creation_result)
        *creation_result = result;
    if (result != VK_SUCCESS)
        return VK_NULL_HANDLE;
    return pipeline;
}

static unsigned hash_words(const uint32_t *words, size_t count)
{
    uint64_t hash = 0xCBF29CE484222325ull;
    size_t i;
    for (i = 0; i < count; ++i)
        hash = (hash ^ words[i]) * 0x100000001B3ull;
    return (unsigned)(hash ^ (hash >> 32));
}

/* The bucket that holds the key's pipeline, or the empty one where it goes.
 * There are four buckets for each pipeline, so there is always an empty one. */
static uint16_t *find_pipeline_bucket(const VulkanPipelineKey *key)
{
    unsigned bucket = hash_words((const uint32_t *)key,
                                 sizeof *key / sizeof(uint32_t)) %
                      VULKAN_PIPELINE_BUCKETS;
    while (s_vk.pipeline_buckets[bucket] &&
           memcmp(&s_vk.pipelines[s_vk.pipeline_buckets[bucket] - 1].key,
                  key, sizeof *key) != 0)
        bucket = (bucket + 1) % VULKAN_PIPELINE_BUCKETS;
    return &s_vk.pipeline_buckets[bucket];
}

static VkPipeline cache_pipeline(const VulkanPipelineKey *key, VkResult *creation_result)
{
    uint16_t *bucket = find_pipeline_bucket(key);
    VkPipeline pipeline;
    double started;
    double elapsed;
    if (creation_result)
        *creation_result = VK_SUCCESS;
    if (*bucket)
        return s_vk.pipelines[*bucket - 1].pipeline;
    if (s_vk.pipeline_count == VULKAN_MAX_PIPELINES) {
        if (creation_result)
            *creation_result = VK_ERROR_TOO_MANY_OBJECTS;
        return VK_NULL_HANDLE;
    }
    started = monotonic_ms();
    pipeline = create_pipeline(key, creation_result);
    if (!pipeline)
        return VK_NULL_HANDLE;
    /* One line per pipeline, at most VULKAN_MAX_PIPELINES in a run: the flip
     * says whether creation happened at load or as a first-use hitch in play
     * (docs/NEXTSTEPS.md, F-V3 step 3). */
    elapsed = monotonic_ms() - started;
    s_vk.pipeline_create_ms += elapsed;
    if (elapsed > s_vk.pipeline_create_max_ms)
        s_vk.pipeline_create_max_ms = elapsed;
    fprintf(stderr, "[GPU-Vulkan-PIPELINE] created %u at flip %llu in %.3f ms\n",
            s_vk.pipeline_count + 1, (unsigned long long)s_vk.flips, elapsed);
    s_vk.pipelines[s_vk.pipeline_count].key = *key;
    s_vk.pipelines[s_vk.pipeline_count].pipeline = pipeline;
    s_vk.pipeline_count++;
    *bucket = (uint16_t)s_vk.pipeline_count;
    return pipeline;
}

static VkPipeline get_pipeline(const VulkanPipelineKey *key)
{
    VkResult result;
    VkPipeline pipeline = cache_pipeline(key, &result);
    if (!pipeline)
        runtime_failure("creating a graphics pipeline", result);
    return pipeline;
}

static uint32_t *vertex_program_spirv(const VulkanVertexProgram *program,
                                      int verify, size_t *count)
{
    static const GpuVshSpirvLayout layout = {
        offsetof(VulkanExtendedConstants, surface) / 16,
        offsetof(VulkanExtendedConstants, depth) / 16,
        offsetof(VulkanExtendedConstants, vsh_info) / 16,
        offsetof(VulkanExtendedConstants, vsh_fog) / 16,
        offsetof(VulkanExtendedConstants, vsh_verify) / 16,
        sizeof(VulkanExtendedConstants) / 16,
    };
    GpuVshSpirvProgram source;
    source.words = program->words;
    source.count = program->count;
    source.input_mask = program->input_mask;
    source.fog_mode = program->fog_mode;
    source.verify = verify;
    source.keep_signed_zero = s_vk.keep_signed_zero;
    return gpu_vsh_spirv(&source, &layout, count);
}

static VkResult create_program_module(const VulkanVertexProgram *program,
                                      int verify, VkShaderModule *module)
{
    VkShaderModuleCreateInfo info = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    size_t count = 0;
    uint32_t *words = vertex_program_spirv(program, verify, &count);
    VkResult result;
    if (!words)
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    info.codeSize = count * sizeof *words;
    info.pCode = words;
    result = s_vk.fn.CreateShaderModule(s_vk.device, &info, NULL, module);
    if (result != VK_SUCCESS)
        *module = VK_NULL_HANDLE;
    free(words);
    return result;
}

/* The batch's program among the translated ones, as an index + 1; 0 when it
 * must be interpreted. */
static uint32_t find_vertex_program(const Nv2aXVsBatch *batch)
{
    const size_t bytes = (size_t)batch->ninstr * sizeof batch->program[0];
    const uint32_t fog_mode = batch->fog_enable ? batch->fog_mode : 0;
    VulkanVertexProgram *program;
    unsigned bucket;
    VkResult result;

    if (!s_vk.fixed_shaders || batch->ninstr > VULKAN_MAX_PROGRAM_LENGTH)
        return 0;
    bucket = hash_words(batch->program[0], bytes / sizeof(uint32_t));
    bucket = (bucket ^ batch->input_mask * 0x9E3779B1u ^ fog_mode) %
             VULKAN_VERTEX_PROGRAM_BUCKETS;
    for (; s_vk.vertex_program_buckets[bucket];
         bucket = (bucket + 1) % VULKAN_VERTEX_PROGRAM_BUCKETS) {
        program = s_vk.vertex_programs[s_vk.vertex_program_buckets[bucket] - 1];
        if (program->count == batch->ninstr &&
            program->input_mask == batch->input_mask &&
            program->fog_mode == fog_mode &&
            memcmp(program->words, batch->program, bytes) == 0)
            return program->module ? s_vk.vertex_program_buckets[bucket] : 0;
    }
    if (s_vk.vertex_program_count == VULKAN_MAX_VERTEX_PROGRAMS)
        return 0;
    program = calloc(1, sizeof *program);
    if (!program)
        return 0;
    memcpy(program->words, batch->program, bytes);
    program->count = batch->ninstr;
    program->input_mask = batch->input_mask;
    program->fog_mode = fog_mode;
    result = create_program_module(program, 0, &program->module);
    if (result != VK_SUCCESS)
        fprintf(stderr, "[GPU-Vulkan] a vertex program of %u instructions stays"
                        " interpreted (VkResult %d)\n", batch->ninstr, result);
    s_vk.vertex_programs[s_vk.vertex_program_count++] = program;
    s_vk.vertex_program_buckets[bucket] = (uint16_t)s_vk.vertex_program_count;
    return program->module ? s_vk.vertex_program_count : 0;
}

/* Translated programs read their data as float4s. */
static VkDeviceSize program_data_alignment(void)
{
    VkDeviceSize alignment =
        s_vk.properties.limits.minStorageBufferOffsetAlignment;
    return alignment > 16 ? alignment : 16;
}

/* The compute pipeline that runs the program the last batch was drawn with. */
static VkPipeline get_verify_pipeline(uint32_t vertex_program)
{
    VkComputePipelineCreateInfo info = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
    VulkanVertexProgram *program;
    VkShaderModule module;
    VkResult result;

    if (!vertex_program)
        return s_vk.vsh_verify_pipeline;
    program = s_vk.vertex_programs[vertex_program - 1];
    if (program->verify_pipeline)
        return program->verify_pipeline;
    result = create_program_module(program, 1, &module);
    if (result != VK_SUCCESS)
        runtime_failure("creating a vertex-program verifier", result);
    info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = module;
    info.stage.pName = GPU_VSH_SPIRV_ENTRY;
    info.layout = s_vk.pipeline_layout;
    result = s_vk.fn.CreateComputePipelines(s_vk.device, VK_NULL_HANDLE, 1, &info,
                                            NULL, &program->verify_pipeline);
    s_vk.fn.DestroyShaderModule(s_vk.device, module, NULL);
    if (result != VK_SUCCESS)
        runtime_failure("creating a vertex-program verifier", result);
    return program->verify_pipeline;
}

/* The pipeline of an extended draw, with shaders for its state and program
 * alone. The shaders that interpret any state and program take over when there
 * are too many of those, or for good when the driver refuses one. */
static VkPipeline get_draw_pipeline(VulkanPipelineKey *key,
                                    const VulkanFixedState *state)
{
    if (s_vk.fixed_shaders &&
        s_vk.fixed_pipeline_count < VULKAN_MAX_FIXED_PIPELINES) {
        unsigned count = s_vk.pipeline_count;
        VkResult result;
        VkPipeline pipeline;
        key->extended_shader = VULKAN_EXTENDED_FIXED;
        key->state = *state;
        pipeline = cache_pipeline(key, &result);
        s_vk.fixed_pipeline_count += s_vk.pipeline_count - count;
        if (pipeline)
            return pipeline;
        fprintf(stderr, "[GPU-Vulkan] the driver refused a shader made for one"
                        " draw state (VkResult %d); interpreting them all from"
                        " here on, which is much slower\n", result);
        s_vk.fixed_shaders = 0;
    }
    key->extended_shader = VULKAN_EXTENDED_INTERPRETED;
    key->vertex_program = 0;
    memset(&key->state, 0, sizeof key->state);
    return get_pipeline(key);
}

static void set_viewport_scissor(VkCommandBuffer command,
                                 const VulkanSurface *surface,
                                 const Nv2aSurface *input,
                                 const VkRect2D *override)
{
    VkViewport viewport;
    VkRect2D scissor;
    memset(&viewport, 0, sizeof viewport);
    viewport.width = (float)surface->pw;
    viewport.height = -(float)surface->ph;
    viewport.y = (float)surface->ph;
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    if (override) {
        scissor = *override;
    } else {
        scissor.offset.x = 0;
        scissor.offset.y = 0;
        scissor.extent.width = scale_edge(
            input->width < surface->layout.width
                ? input->width : surface->layout.width,
            surface->layout.width, surface->pw);
        scissor.extent.height = scale_edge(
            input->height < surface->layout.height
                ? input->height : surface->layout.height,
            surface->layout.height, surface->ph);
    }
    s_vk.fn.CmdSetViewport(command, 0, 1, &viewport);
    s_vk.fn.CmdSetScissor(command, 0, 1, &scissor);
}

static void begin_rendering_image(VkCommandBuffer command,
                                  VulkanImage *image,
                                  uint32_t width, uint32_t height,
                                  const VulkanDepth *depth)
{
    VkRenderingAttachmentInfo color = {
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO
    };
    VkRenderingAttachmentInfo depth_attachment = {
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO
    };
    VkRenderingInfo info = { VK_STRUCTURE_TYPE_RENDERING_INFO };

    if (image->layout != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
        VkPipelineStageFlags source_stage =
            image->layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
            : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkAccessFlags source_access =
            image->layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            ? VK_ACCESS_SHADER_READ_BIT
            : VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        image_barrier(command, image,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      source_stage,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      source_access,
                      VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    }
    color.imageView = image->view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    info.renderArea.extent.width = width;
    info.renderArea.extent.height = height;
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    if (depth) {
        depth_attachment.imageView = depth->image.view;
        depth_attachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        info.pDepthAttachment = &depth_attachment;
        if (depth->image.aspect & VK_IMAGE_ASPECT_STENCIL_BIT)
            info.pStencilAttachment = &depth_attachment;
    }
    s_vk.fn.CmdBeginRendering(command, &info);
}

static void begin_rendering(VkCommandBuffer command,
                            VulkanSurface *surface,
                            const VulkanDepth *depth)
{
    begin_rendering_image(command, &surface->image, surface->pw, surface->ph,
                          depth);
}

static VkRect2D clear_rectangle(const Nv2aSurface *input,
                                const VulkanSurface *surface)
{
    VkRect2D result;
    uint32_t bounds[4];
    uint32_t sx = input->aa_sx > 1 ? 2 : 1;
    uint32_t sy = input->aa_sy > 1 ? 2 : 1;
    /* The image may be taller than this use of its address. */
    uint32_t lines = input->height < surface->layout.height
                   ? input->height : surface->layout.height;

    result.offset.x = result.offset.y = 0;
    result.extent.width = surface->pw;
    result.extent.height = scale_edge(lines, surface->layout.height, surface->ph);
    if (nv2a_backend_clear_rect(bounds)) {
        uint32_t x0 = bounds[0] * sx;
        uint32_t y0 = bounds[1] * sy;
        uint32_t x1 = bounds[2] * sx;
        uint32_t y1 = bounds[3] * sy;
        if (x0 > surface->layout.width) x0 = surface->layout.width;
        if (y0 > lines) y0 = lines;
        if (x1 > surface->layout.width) x1 = surface->layout.width;
        if (y1 > lines) y1 = lines;
        x0 = scale_edge(x0, surface->layout.width, surface->pw);
        y0 = scale_edge(y0, surface->layout.height, surface->ph);
        x1 = scale_edge(x1, surface->layout.width, surface->pw);
        y1 = scale_edge(y1, surface->layout.height, surface->ph);
        result.offset.x = (int32_t)x0;
        result.offset.y = (int32_t)y0;
        result.extent.width = x1 > x0 ? x1 - x0 : 0;
        result.extent.height = y1 > y0 ? y1 - y0 : 0;
    }
    return result;
}

static void unpack_color(uint32_t argb, float color[4])
{
    color[0] = ((argb >> 16) & 0xFFu) / 255.0f;
    color[1] = ((argb >> 8) & 0xFFu) / 255.0f;
    color[2] = (argb & 0xFFu) / 255.0f;
    color[3] = ((argb >> 24) & 0xFFu) / 255.0f;
}

static int mirror_full_surface_clear(VulkanSurface *surface, uint32_t argb)
{
    GuestSpanIdentity identity;
    size_t row = (size_t)surface->layout.width *
                 surface->layout.bytes_per_pixel;
    uint32_t y;

    if (!readable_guest_range(surface->va, surface->layout.span_bytes, 1))
        return 0;
    for (y = 0; y < surface->layout.height; ++y) {
        uint8_t *shadow =
            surface->guest_shadow + (size_t)y * surface->layout.pitch;
        uint32_t x;
        if (surface->layout.bytes_per_pixel == 4) {
            uint32_t *pixels = (uint32_t *)shadow;
            for (x = 0; x < surface->layout.width; ++x)
                pixels[x] = argb;
        } else {
            uint16_t *pixels = (uint16_t *)shadow;
            uint16_t color = (uint16_t)(((argb >> 8) & 0xF800u) |
                                        ((argb >> 5) & 0x07E0u) |
                                        ((argb >> 3) & 0x001Fu));
            for (x = 0; x < surface->layout.width; ++x)
                pixels[x] = color;
        }
        if (!guarded_guest_write(
                GUEST(surface->va) + (size_t)y * surface->layout.pitch,
                shadow, row))
            return 0;
    }
    if (!snapshot_surface_guest(surface, &identity) ||
        memcmp(surface->guest_shadow, s_vk.surface_probe,
               surface->guest_shadow_bytes) != 0)
        return 0;
    remember_surface_guest(surface, &identity);
    surface->guest_pending_upload = 0;
    surface->gpu_dirty = 0;
    return 1;
}

static void vulkan_clear(const Nv2aSurface *input, const Nv2aRenderState *state,
                         uint32_t flags, uint32_t argb, uint32_t zstencil)
{
    VulkanCommandSlot *slot;
    VulkanSurface *surface;
    VulkanDepth *depth;
    VkRect2D rectangle;
    VkClearAttachment attachments[2];
    VkClearRect clear_rect;
    uint32_t attachment_count = 0;
    VkColorComponentFlags mask = 0;
    int full_color_clear;

    adapt_surface(input);
    slot = begin_commands();
    surface = get_surface(input, slot);
    depth = get_depth(state, surface, slot);
    rectangle = clear_rectangle(input, surface);
    if (!rectangle.extent.width || !rectangle.extent.height) {
        finish_commands(slot);
        return;
    }
    full_color_clear =
        (flags & 0xF0u) == 0xF0u &&
        rectangle.offset.x == 0 && rectangle.offset.y == 0 &&
        rectangle.extent.width == surface->pw &&
        rectangle.extent.height == surface->ph;
    begin_rendering(slot->command, surface, depth);
    memset(attachments, 0, sizeof attachments);
    memset(&clear_rect, 0, sizeof clear_rect);
    clear_rect.rect = rectangle;
    clear_rect.layerCount = 1;
    if ((flags & 0xF0u) == 0xF0u) {
        attachments[attachment_count].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        unpack_color(argb, attachments[attachment_count].clearValue.color.float32);
        attachment_count++;
    } else if (flags & 0xF0u) {
        VulkanPipelineKey key;
        VulkanPushConstants constants;
        VkPipeline pipeline;
        memset(&constants, 0, sizeof constants);
        if (flags & 0x10u) mask |= VK_COLOR_COMPONENT_R_BIT;
        if (flags & 0x20u) mask |= VK_COLOR_COMPONENT_G_BIT;
        if (flags & 0x40u) mask |= VK_COLOR_COMPONENT_B_BIT;
        if (flags & 0x80u) mask |= VK_COLOR_COMPONENT_A_BIT;
        if (!pipeline_key(NULL, surface->image.format,
                          depth ? depth->image.format : VK_FORMAT_UNDEFINED,
                          1, mask, &key))
            runtime_failure("mapping clear state", VK_ERROR_FORMAT_NOT_SUPPORTED);
        pipeline = get_pipeline(&key);
        unpack_color(argb, constants.clear_color);
        set_viewport_scissor(slot->command, surface, input, &rectangle);
        s_vk.fn.CmdBindPipeline(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        s_vk.fn.CmdPushConstants(slot->command, s_vk.pipeline_layout,
                                 VK_SHADER_STAGE_VERTEX_BIT |
                                 VK_SHADER_STAGE_FRAGMENT_BIT,
                                 0, sizeof constants, &constants);
        s_vk.fn.CmdDraw(slot->command, 3, 1, 0, 0);
    }
    if ((flags & 3u) && depth) {
        attachments[attachment_count].aspectMask = 0;
        if (flags & 1u)
            attachments[attachment_count].aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
        if ((flags & 2u) && (depth->image.aspect & VK_IMAGE_ASPECT_STENCIL_BIT))
            attachments[attachment_count].aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
        attachments[attachment_count].clearValue.depthStencil.depth =
            ((nv2a_backend_reg(0x0208) >> 4) & 0xFu) == 1
                ? (zstencil & 0xFFFFu) / 65535.0f
                : (zstencil >> 8) / 16777215.0f;
        attachments[attachment_count].clearValue.depthStencil.stencil =
            zstencil & 0xFFu;
        if (attachments[attachment_count].aspectMask)
            attachment_count++;
    } else if ((flags & 3u) && state && state->zeta_va) {
        fprintf(stderr, "[GPU-Vulkan] cannot clear unavailable depth surface %08X\n",
                state->zeta_va);
        abort();
    }
    if (attachment_count)
        s_vk.fn.CmdClearAttachments(slot->command, attachment_count,
                                    attachments, 1, &clear_rect);
    s_vk.fn.CmdEndRendering(slot->command);
    if ((flags & 1u) && depth)
        depth_drawn(depth, 1);
    if (flags & 0xF0u) {
        surface->drawn_serial = ++s_vk.drawn_serial;
        if (full_color_clear) {
            if (!mirror_full_surface_clear(surface, argb)) {
                fprintf(stderr, "[GPU-Vulkan] cannot mirror full color clear"
                                " for surface %08X\n", surface->va);
                abort();
            }
        } else {
            surface_drawn(surface);
        }
    }
    finish_commands(slot);
    s_vk.clears++;
}

static VkSamplerAddressMode address_mode(uint32_t value)
{
    switch (value) {
    case 1: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    case 2: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case 3: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    case 4: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    default:
        fprintf(stderr, "[GPU-Vulkan] unsupported texture address mode 0x%X\n", value);
        abort();
    }
}

static VkFilter vulkan_filter(GpuTextureFilterMode mode)
{
    return mode == GPU_TEXTURE_FILTER_LINEAR ? VK_FILTER_LINEAR
                                              : VK_FILTER_NEAREST;
}

/* Vulkan has these three without an extension. Another color gets the nearest
 * of them, and a report. */
static VkBorderColor border_color(uint32_t argb)
{
    const unsigned light = ((argb >> 16) & 0xFFu) + ((argb >> 8) & 0xFFu) + (argb & 0xFFu);

    if (argb && argb != 0xFF000000u && argb != 0xFFFFFFFFu) {
        static unsigned reports;
        if (reports++ < 16)
            fprintf(stderr, "[GPU-Vulkan] texture border color %08X is approximated\n", argb);
    }
    if (argb >> 24 < 0x80u)
        return VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    return light < 3u * 0x80u ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK
                              : VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
}

static VkSampler create_sampler(const VulkanSamplerKey *key)
{
    VkSamplerCreateInfo info = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    GpuTextureFilterState state;
    VkSampler sampler = VK_NULL_HANDLE;
    unsigned warnings = gpu_texture_filter_state(
        &state, key->filter, key->control0, key->levels, s_vk.texture_mips,
        s_vk.texture_aniso, s_vk.mip_bias);
    float bias_limit = s_vk.properties.limits.maxSamplerLodBias;
    float aniso_limit = s_vk.properties.limits.maxSamplerAnisotropy;

    if (state.lod_bias > bias_limit) {
        state.lod_bias = bias_limit;
        warnings |= GPU_SAMPLER_BIAS_CLAMPED;
    } else if (state.lod_bias < -bias_limit) {
        state.lod_bias = -bias_limit;
        warnings |= GPU_SAMPLER_BIAS_CLAMPED;
    }
    if (warnings) {
        static unsigned reports;
        if (reports++ < 16) {
            fprintf(stderr, "[GPU-MIPS] Vulkan sampler filter 0x%08X:",
                    key->filter);
            if (warnings & GPU_SAMPLER_UNKNOWN_MIN)
                fprintf(stderr, " unknown minification filter, using point;");
            if (warnings & GPU_SAMPLER_UNKNOWN_MAG)
                fprintf(stderr, " unknown magnification filter, using point;");
            if (warnings & GPU_SAMPLER_CONVOLUTION)
                fprintf(stderr, " convolution approximated by linear filtering;");
            if (warnings & GPU_SAMPLER_BIAS_CLAMPED)
                fprintf(stderr, " LOD bias clamped to the device limit;");
            if (warnings & GPU_SAMPLER_LOD_RANGE)
                fprintf(stderr, " inverted LOD clamps collapsed to the maximum;");
            fprintf(stderr, "%s\n",
                    reports == 16 ? " further reports suppressed" : "");
        }
    }
    info.magFilter = vulkan_filter(state.mag_filter);
    info.minFilter = vulkan_filter(state.min_filter);
    info.mipmapMode = state.mip_filter == GPU_TEXTURE_FILTER_LINEAR
                    ? VK_SAMPLER_MIPMAP_MODE_LINEAR
                    : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = address_mode(key->addr_u);
    info.addressModeV = address_mode(key->addr_v);
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.mipLodBias = state.lod_bias;
    info.minLod = state.min_lod;
    info.maxLod = state.max_lod;
    if (state.max_anisotropy > 1) {
        /* Startup required samplerAnisotropy, whose limit is at least 16. */
        info.anisotropyEnable = VK_TRUE;
        info.maxAnisotropy = (float)state.max_anisotropy < aniso_limit
                           ? (float)state.max_anisotropy : aniso_limit;
    }
    info.borderColor = border_color(key->border);
    if (s_vk.fn.CreateSampler(s_vk.device, &info, NULL, &sampler) != VK_SUCCESS)
        runtime_failure("creating a texture sampler", VK_ERROR_OUT_OF_DEVICE_MEMORY);
    return sampler;
}

static VkSampler get_sampler(const Nv2aTexture *texture, uint32_t stage, uint32_t levels)
{
    const uint32_t format = nv2a_backend_reg(0x1B04 + stage * 0x40);
    VulkanSamplerKey key;
    unsigned i;

    key.filter = texture->filter;
    key.control0 = nv2a_backend_reg(0x1B0C + stage * 0x40);
    key.levels = levels;
    key.addr_u = gpu_texture_address(texture->addr_u, format);
    key.addr_v = gpu_texture_address(texture->addr_v, format);
    key.border = key.addr_u == GPU_TEXTURE_ADDRESS_BORDER ||
                 key.addr_v == GPU_TEXTURE_ADDRESS_BORDER
               ? nv2a_backend_reg(0x1B24 + stage * 0x40) : 0;
    for (i = 0; i < s_vk.sampler_count; ++i)
        if (!memcmp(&s_vk.samplers[i].key, &key, sizeof key))
            return s_vk.samplers[i].sampler;
    if (s_vk.sampler_count == VULKAN_MAX_SAMPLERS)
        runtime_failure("caching texture samplers", VK_ERROR_OUT_OF_HOST_MEMORY);
    s_vk.samplers[s_vk.sampler_count].key = key;
    s_vk.samplers[s_vk.sampler_count].sampler =
        create_sampler(&key);
    return s_vk.samplers[s_vk.sampler_count++].sampler;
}

/* The cached samplers all carry the old bias: drop them, so that resizing the
 * window cannot fill the cache. Submitted work may still use them, so this
 * waits; it runs between frames, and only when the bias changes. */
static void update_mip_bias(uint32_t output_height)
{
    float bias;
    unsigned i;

    gpu_scale_take_mip_bias(&s_vk.mip_bias_config);
    bias = s_vk.texture_mips
         ? gpu_scale_mip_bias(&s_vk.mip_bias_config, output_height) : 0.0f;
    if (bias == s_vk.mip_bias)
        return;
    if (s_vk.sampler_count) {
        flush_recording();
        wait_for_submission(s_vk.last_submission_serial);
    }
    for (i = 0; i < s_vk.sampler_count; ++i)
        s_vk.fn.DestroySampler(s_vk.device, s_vk.samplers[i].sampler, NULL);
    s_vk.sampler_count = 0;
    s_vk.mip_bias = bias;
    fprintf(stderr, "[GPU-MIPS] Vulkan upscaling LOD bias %.3f: render scale %.3f"
                    " for a %u-line picture\n",
            bias, gpu_scale_value(), output_height);
}

static int mip_filter_requested(uint32_t filter)
{
    uint32_t min_filter = (filter >> 16) & 0xFFu;
    return min_filter >= 3 && min_filter <= 6;
}

static void mip_fallback(const char *reason, const Nv2aTexture *texture,
                         unsigned stage)
{
    static unsigned reports;
    if (reports++ < 32)
        fprintf(stderr, "[GPU-MIPS] Vulkan stage %u texture 0x%08X"
                        " format 0x%02X: %s%s\n",
                stage, texture->offset, texture->color, reason,
                reports == 32 ? " (further mip fallback reports suppressed)" : "");
}

static int same_guest_identity(const GuestSpanIdentity *left,
                               const GuestSpanIdentity *right)
{
    return left->layout && left->layout == right->layout &&
           left->allocation == right->allocation &&
           left->bounds == right->bounds;
}

static const char *guest_copy_result_name(GuestCopyResult result)
{
    switch (result) {
    case GUEST_COPY_INVALID: return "invalid guest range";
    case GUEST_COPY_SHORT: return "tracked allocation is too short";
    case GUEST_COPY_UNREGISTERED: return "guest range lacks registered bounds";
    case GUEST_COPY_CHANGED: return "allocation or mapping changed during the read";
    case GUEST_COPY_UNREADABLE: return "guest range is not readable";
    default: return "unknown checked-copy failure";
    }
}

static int ensure_texture_probe(size_t bytes)
{
    uint8_t *probe;

    if (bytes <= s_vk.texture_probe_capacity)
        return 1;
    probe = realloc(s_vk.texture_probe, bytes);
    if (!probe)
        return 0;
    s_vk.texture_probe = probe;
    s_vk.texture_probe_capacity = bytes;
    return 1;
}

static int ensure_texture_decode(size_t texels)
{
    uint32_t *decoded;

    if (texels <= s_vk.texture_decode_capacity)
        return 1;
    if (texels > SIZE_MAX / sizeof *decoded)
        return 0;
    decoded = realloc(s_vk.texture_decode, texels * sizeof *decoded);
    if (!decoded)
        return 0;
    s_vk.texture_decode = decoded;
    s_vk.texture_decode_capacity = texels;
    return 1;
}

static int texture_key_matches(const VulkanTexture *entry,
                               const Nv2aTexture *texture,
                               uint32_t palette_entries, uint32_t faces)
{
    return entry->faces == faces &&
           entry->key.offset == texture->offset &&
           entry->key.width == texture->width &&
           entry->key.height == texture->height &&
           entry->key.pitch == texture->pitch &&
           entry->key.color == texture->color &&
           entry->key.levels == texture->levels &&
           entry->key.palette == texture->palette &&
           entry->key.palette_entries == palette_entries;
}

static unsigned texture_key_bucket_values(
    const Nv2aTexture *texture, uint32_t palette_entries, uint32_t faces)
{
    uint32_t values[] = {
        texture->offset, texture->width, texture->height, texture->pitch,
        texture->color, texture->levels, texture->palette, palette_entries,
        faces,
    };
    uint64_t hash = 1469598103934665603ull;
    size_t i;
    for (i = 0; i < sizeof values / sizeof values[0]; ++i) {
        hash = (hash ^ values[i]) * 0x100000001B3ull;
        hash ^= hash >> 29;
    }
    return (unsigned)((hash ^ (hash >> 32)) &
                      (VULKAN_TEXTURE_BUCKETS - 1));
}

static void texture_index_corrupt(const char *operation, int index)
{
    fprintf(stderr, "[GPU-Vulkan] texture descriptor index corrupt during"
                    " %s at slot %d\n", operation, index);
    abort();
}

static void texture_index_insert(VulkanTexture *entry)
{
    int index = (int)(entry - s_vk.textures);
    unsigned bucket;
    if (index < 0 || (unsigned)index >= s_vk.texture_count)
        texture_index_corrupt("insert", index);
    bucket = texture_key_bucket_values(
        &entry->key, entry->key.palette_entries, entry->faces);
    entry->index_next = s_vk.texture_index[bucket];
    s_vk.texture_index[bucket] = index + 1;
}

static void texture_index_remove(VulkanTexture *entry)
{
    int index = (int)(entry - s_vk.textures);
    int *link;
    if (index < 0 || (unsigned)index >= s_vk.texture_count)
        texture_index_corrupt("remove", index);
    link = &s_vk.texture_index[texture_key_bucket_values(
        &entry->key, entry->key.palette_entries, entry->faces)];
    while (*link) {
        VulkanTexture *candidate;
        if (*link < 1 || (unsigned)*link > s_vk.texture_count)
            texture_index_corrupt("remove traversal", *link - 1);
        if (*link == index + 1) {
            *link = entry->index_next;
            entry->index_next = 0;
            return;
        }
        candidate = &s_vk.textures[*link - 1];
        link = &candidate->index_next;
    }
    texture_index_corrupt("remove missing", index);
}

static VulkanTexture *find_cached_texture(const Nv2aTexture *texture,
                                          uint32_t palette_entries,
                                          uint32_t faces)
{
    int link = s_vk.texture_index[texture_key_bucket_values(
        texture, palette_entries, faces)];
    while (link) {
        VulkanTexture *entry;
        if (link < 1 || (unsigned)link > s_vk.texture_count)
            texture_index_corrupt("lookup", link - 1);
        entry = &s_vk.textures[link - 1];
        s_vk.texture_lookup_probes++;
        if (texture_key_matches(entry, texture, palette_entries, faces))
            return entry;
        link = entry->index_next;
    }
    return NULL;
}

static void release_cached_texture(VulkanTexture *entry)
{
    if (!entry->image.image)
        return;
    destroy_image(&entry->image);
    free(entry->snapshot);
    if (entry->snapshot_bytes <= s_vk.texture_snapshot_bytes)
        s_vk.texture_snapshot_bytes -= entry->snapshot_bytes;
    memset(entry, 0, sizeof *entry);
}

static void retire_cached_texture(VulkanCommandSlot *slot,
                                  VulkanTexture *entry)
{
    VulkanImage *retired;
    if (!entry->image.image)
        return;
    texture_index_remove(entry);
    retired = slot_texture(slot);
    *retired = entry->image;
    memset(&entry->image, 0, sizeof entry->image);
    free(entry->snapshot);
    if (entry->snapshot_bytes <= s_vk.texture_snapshot_bytes)
        s_vk.texture_snapshot_bytes -= entry->snapshot_bytes;
    memset(entry, 0, sizeof *entry);
}

static VulkanTexture *least_recent_texture(const VulkanTexture *exclude)
{
    VulkanTexture *oldest = NULL;
    unsigned i;

    for (i = 0; i < s_vk.texture_count; ++i) {
        VulkanTexture *entry = &s_vk.textures[i];
        if (!entry->image.image || entry == exclude)
            continue;
        if (!oldest || entry->last_use < oldest->last_use)
            oldest = entry;
    }
    return oldest;
}

static VulkanTexture *texture_cache_slot(VulkanCommandSlot *slot,
                                         VulkanTexture *entry,
                                         size_t snapshot_bytes)
{
    unsigned i;

    if (entry)
        retire_cached_texture(slot, entry);
    while (snapshot_bytes > VULKAN_MAX_TEXTURE_SNAPSHOT_BYTES -
                            s_vk.texture_snapshot_bytes) {
        VulkanTexture *oldest = least_recent_texture(entry);
        if (!oldest)
            return NULL;
        retire_cached_texture(slot, oldest);
        s_vk.texture_evictions++;
    }
    if (entry)
        return entry;
    for (i = 0; i < s_vk.texture_count; ++i)
        if (!s_vk.textures[i].image.image)
            return &s_vk.textures[i];
    if (s_vk.texture_count < VULKAN_MAX_TEXTURES)
        return &s_vk.textures[s_vk.texture_count++];
    entry = least_recent_texture(NULL);
    if (!entry)
        return NULL;
    retire_cached_texture(slot, entry);
    s_vk.texture_evictions++;
    return entry;
}

static int snapshot_texture(const Nv2aTexture *texture,
                            uint32_t faces,
                            unsigned stage,
                            GpuTextureLayout *layout,
                            uint32_t *palette_entries,
                            size_t *source_bytes,
                            size_t *palette_bytes,
                            GuestSpanIdentity *source_identity,
                            GuestSpanIdentity *palette_identity)
{
    GpuTextureLayout base;
    GuestCopyResult result;
    size_t total;

    if (!gpu_texture_layout(texture, (int)faces, s_vk.texture_mips, layout))
        return 0;
    *source_bytes = layout->span;
    *palette_entries = texture->color == 0x0B
                     ? nv2a_p8_palette_entries(texture->palette_entries) : 0;
    if (texture->color == 0x0B && (!*palette_entries || !texture->palette))
        return 0;
    *palette_bytes = (size_t)*palette_entries * 4;
    if (*palette_bytes > SIZE_MAX - *source_bytes)
        return 0;
    total = *source_bytes + *palette_bytes;
    if (!ensure_texture_probe(total))
        return 0;
    result = gpu_guest_copy(texture->offset, *source_bytes, s_vk.texture_probe,
                            GUEST_BOUNDS_TRACK_IF_REGISTERED, source_identity);
    if (result != GUEST_COPY_OK && s_vk.texture_mips && layout->levels > 1 &&
        gpu_texture_layout(texture, (int)faces, 0, &base) &&
        (faces != 6 || base.face_stride == layout->face_stride)) {
        *source_bytes = base.span;
        if (*palette_bytes > SIZE_MAX - *source_bytes)
            return 0;
        total = *source_bytes + *palette_bytes;
        if (!ensure_texture_probe(total))
            return 0;
        result = gpu_guest_copy(texture->offset, *source_bytes, s_vk.texture_probe,
                                GUEST_BOUNDS_TRACK_IF_REGISTERED, source_identity);
        if (result == GUEST_COPY_OK) {
            *layout = base;
            mip_fallback("mip chain is unreadable or shorter than its tracked"
                         " allocation; falling back to level 0",
                         texture, stage);
        }
    }
    if (result != GUEST_COPY_OK) {
        fprintf(stderr, "[GPU-Vulkan] texture snapshot at %08X failed: %s\n",
                texture->offset, guest_copy_result_name(result));
        return 0;
    }
    if (*palette_bytes) {
        result = gpu_guest_copy(texture->palette, *palette_bytes,
                                s_vk.texture_probe + *source_bytes,
                                GUEST_BOUNDS_TRACK_IF_REGISTERED, palette_identity);
        if (result != GUEST_COPY_OK) {
            fprintf(stderr, "[GPU-Vulkan] palette snapshot at %08X failed: %s\n",
                    texture->palette, guest_copy_result_name(result));
            return 0;
        }
    } else {
        memset(palette_identity, 0, sizeof *palette_identity);
    }
    if (!gpu_guest_identity_still_valid(
            texture->offset, *source_bytes, GUEST_BOUNDS_TRACK_IF_REGISTERED,
            source_identity) ||
        (*palette_bytes &&
         !gpu_guest_identity_still_valid(
             texture->palette, *palette_bytes, GUEST_BOUNDS_TRACK_IF_REGISTERED,
             palette_identity))) {
        fprintf(stderr, "[GPU-Vulkan] texture allocation changed after snapshot at %08X\n",
                texture->offset);
        return 0;
    }
    return 1;
}

static int surface_texture_format_compatible(const VulkanSurface *surface,
                                             const Nv2aTexture *texture)
{
    return (surface->layout.bytes_per_pixel == 4 &&
            (texture->color == 0x12 || texture->color == 0x06 ||
             texture->color == 0x2E)) ||
           (surface->layout.bytes_per_pixel == 2 && texture->color == 0x11);
}

static int surface_texture_region(const VulkanSurface *surface,
                                  const Nv2aTexture *texture,
                                  uint32_t *x, uint32_t *y)
{
    uint64_t delta;
    uint64_t x_bytes;

    if (!surface || texture->offset < surface->va ||
        !surface_texture_format_compatible(surface, texture))
        return 0;
    if (texture->pitch != surface->layout.pitch &&
        !(texture->offset == surface->va &&
          texture->color == 0x06 && !texture->pitch &&
          surface->layout.pitch == surface->layout.width * 4))
        return 0;
    delta = (uint64_t)texture->offset - surface->va;
    *y = (uint32_t)(delta / surface->layout.pitch);
    x_bytes = delta % surface->layout.pitch;
    if (x_bytes % surface->layout.bytes_per_pixel)
        return 0;
    *x = (uint32_t)(x_bytes / surface->layout.bytes_per_pixel);
    return *x <= surface->layout.width &&
           texture->width <= surface->layout.width - *x &&
           *y <= surface->layout.height &&
           texture->height <= surface->layout.height - *y;
}

static VkPipelineStageFlags image_layout_stage(VkImageLayout layout)
{
    switch (layout) {
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
        return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
        return VK_PIPELINE_STAGE_TRANSFER_BIT;
    default:
        return VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    }
}

static VkAccessFlags image_layout_access(VkImageLayout layout)
{
    switch (layout) {
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        return VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
               VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
        return VK_ACCESS_SHADER_READ_BIT;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
        return VK_ACCESS_TRANSFER_READ_BIT;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
        return VK_ACCESS_TRANSFER_WRITE_BIT;
    default:
        return VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    }
}

static VkImageView copy_surface_texture_region(VulkanCommandSlot *slot,
                                               VulkanSurface *alias,
                                               const Nv2aTexture *texture,
                                               uint32_t x, uint32_t y)
{
    VkImageCopy copy;
    VkImageLayout old_layout = alias->image.layout;
    VulkanImage *copy_image = slot_texture(slot);
    uint32_t px0 = scale_edge(x, alias->layout.width, alias->pw);
    uint32_t py0 = scale_edge(y, alias->layout.height, alias->ph);
    uint32_t px1 = scale_edge(x + texture->width, alias->layout.width,
                              alias->pw);
    uint32_t py1 = scale_edge(y + texture->height, alias->layout.height,
                              alias->ph);

    /* A downscaled sliver keeps at least one physical texel. */
    if (px1 <= px0) {
        if (px0 >= alias->pw)
            px0 = alias->pw - 1;
        px1 = px0 + 1;
    }
    if (py1 <= py0) {
        if (py0 >= alias->ph)
            py0 = alias->ph - 1;
        py1 = py0 + 1;
    }
    if (!create_image(px1 - px0, py1 - py0, alias->image.format,
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, copy_image))
        runtime_failure("creating a color alias subimage",
                        VK_ERROR_OUT_OF_DEVICE_MEMORY);
    image_barrier(slot->command, &alias->image,
                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  image_layout_stage(old_layout),
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  image_layout_access(old_layout),
                  VK_ACCESS_TRANSFER_READ_BIT);
    image_barrier(slot->command, copy_image,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  0, VK_ACCESS_TRANSFER_WRITE_BIT);
    memset(&copy, 0, sizeof copy);
    copy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.srcSubresource.layerCount = 1;
    copy.srcOffset.x = (int32_t)px0;
    copy.srcOffset.y = (int32_t)py0;
    copy.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.dstSubresource.layerCount = 1;
    copy.extent.width = px1 - px0;
    copy.extent.height = py1 - py0;
    copy.extent.depth = 1;
    s_vk.fn.CmdCopyImage(slot->command, alias->image.image,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         copy_image->image,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    image_barrier(slot->command, copy_image,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT);
    image_barrier(slot->command, &alias->image, old_layout,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  image_layout_stage(old_layout),
                  VK_ACCESS_TRANSFER_READ_BIT,
                  image_layout_access(old_layout));
    return copy_image->view;
}

static VkImageView prepare_surface_texture(VulkanCommandSlot *slot,
                                           VulkanSurface *alias,
                                           VulkanSurface *target,
                                           const Nv2aTexture *texture)
{
    uint32_t x;
    uint32_t y;

    if (!surface_texture_region(alias, texture, &x, &y)) {
        fprintf(stderr, "[GPU-Vulkan] texture %08X overlaps color surface %08X"
                        " with an incompatible layout (texture %ux%u pitch %u"
                        " format 0x%02X; surface %ux%u pitch %u bpp %u)\n",
                texture->offset, alias->va, texture->width, texture->height,
                texture->pitch, texture->color, alias->layout.width,
                alias->layout.height, alias->layout.pitch,
                alias->layout.bytes_per_pixel);
        abort();
    }
    if (x || y || texture->width != alias->layout.width ||
        texture->height != alias->layout.height)
        return copy_surface_texture_region(slot, alias, texture, x, y);
    if (alias == target) {
        VkImageCopy copy;
        VkPipelineStageFlags alias_source_stage =
            alias->image.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
            : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkAccessFlags alias_source_access =
            alias->image.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            ? VK_ACCESS_SHADER_READ_BIT
            : VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
              VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkPipelineStageFlags copy_source_stage =
            alias->sample_copy.layout == VK_IMAGE_LAYOUT_UNDEFINED
            ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
            : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        VkAccessFlags copy_source_access =
            alias->sample_copy.layout == VK_IMAGE_LAYOUT_UNDEFINED
            ? 0 : VK_ACCESS_SHADER_READ_BIT;

        if (!alias->sample_copy.image &&
            !create_image(alias->pw, alias->ph,
                          alias->image.format,
                          VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                          VK_IMAGE_USAGE_SAMPLED_BIT,
                          VK_IMAGE_ASPECT_COLOR_BIT, &alias->sample_copy))
            runtime_failure("creating a color alias snapshot",
                            VK_ERROR_OUT_OF_DEVICE_MEMORY);
        image_barrier(slot->command, &alias->image,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      alias_source_stage,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      alias_source_access,
                      VK_ACCESS_TRANSFER_READ_BIT);
        image_barrier(slot->command, &alias->sample_copy,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      copy_source_stage,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      copy_source_access,
                      VK_ACCESS_TRANSFER_WRITE_BIT);
        memset(&copy, 0, sizeof copy);
        copy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy.srcSubresource.layerCount = 1;
        copy.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy.dstSubresource.layerCount = 1;
        copy.extent.width = alias->pw;
        copy.extent.height = alias->ph;
        copy.extent.depth = 1;
        s_vk.fn.CmdCopyImage(slot->command, alias->image.image,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             alias->sample_copy.image,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        image_barrier(slot->command, &alias->sample_copy,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_ACCESS_SHADER_READ_BIT);
        image_barrier(slot->command, &alias->image,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_TRANSFER_READ_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        return alias->sample_copy.view;
    }
    if (alias->image.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        image_barrier(slot->command, &alias->image,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                      VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                      VK_ACCESS_SHADER_READ_BIT);
    return alias->image.view;
}

/* Whether a cached texture still holds what guest memory holds, compared where
 * it lies. A no may also mean that this could not be told: copy and see. */
static int texture_unchanged(VulkanTexture *entry, const Nv2aTexture *texture,
                             size_t source_bytes, size_t palette_bytes)
{
    GuestKeptSpan kept[2];

    if (entry->source_bytes != source_bytes ||
        entry->palette_bytes != palette_bytes)
        return 0;
    kept[0].va = texture->offset;
    kept[0].bytes = source_bytes;
    kept[0].kept = entry->snapshot;
    kept[0].identity = &entry->source_identity;
    kept[1].va = texture->palette;
    kept[1].bytes = palette_bytes;
    kept[1].kept = entry->snapshot + source_bytes;
    kept[1].identity = &entry->palette_identity;
    return gpu_guest_compare(kept, palette_bytes ? 2 : 1,
                             GUEST_BOUNDS_TRACK_IF_REGISTERED,
                             &entry->identity_epoch) == GUEST_MATCH_SAME;
}

static int surface_part_stored(const VulkanSurface *surface, uint64_t start,
                               uint64_t end)
{
    unsigned i;
    for (i = 0; i < 4 && i < surface->stored_count; ++i)
        if (start >= surface->stored[i].start && end <= surface->stored[i].end)
            return 1;
    return 0;
}

/*
 * The surface a texture can be sampled from, or NULL for guest memory. If the
 * texture covers a drawn picture that no image view can show in its layout,
 * and the CPU has not written there since, s_vk.overlapped names it: the draw
 * must store the bytes the texture covers in guest memory first and start again.
 */
static VulkanSurface *texture_source_surface(const Nv2aTexture *texture,
                                             const GpuTextureLayout *layout)
{
    uint64_t start = texture->offset;
    uint64_t end = start + layout->span;
    VulkanSurface *overlapped = NULL;
    uint32_t x;
    uint32_t y;
    unsigned i;

    for (i = 0; i < s_vk.surface_count; ++i) {
        VulkanSurface *surface = &s_vk.surfaces[i];
        if (start >= (uint64_t)surface->va + surface->layout.span_bytes ||
            surface->va >= end || !surface_memory_current(surface))
            continue;
        if (surface_texture_region(surface, texture, &x, &y))
            return surface;
        if (surface->gpu_dirty) {
            uint64_t last = (uint64_t)surface->va + surface->layout.span_bytes;
            uint64_t from = start > surface->va ? start : surface->va;
            uint64_t to = end < last ? end : last;
            if (!surface_part_stored(surface, from, to) &&
                surface_guest_untouched(surface, from, to)) {
                overlapped = surface;
                s_vk.overlap_start = from;
                s_vk.overlap_end = to;
            }
        }
    }
    s_vk.overlapped = overlapped;
    return NULL;
}

/* Returns 1 if a texture of this draw needs it to start again. */
static int store_overlapped_surface(VulkanCommandSlot *slot)
{
    static unsigned reports;
    VulkanSurface *surface = s_vk.overlapped;
    uint8_t *drawn;
    size_t first;
    size_t bytes;

    if (!surface)
        return 0;
    s_vk.overlapped = NULL;
    if (reports < VULKAN_CHANGE_REPORTS) {
        reports++;
        fprintf(stderr, "[GPU-Vulkan] a texture covers drawn color surface %08X"
                        " (%ux%u pitch %u bpp %u) in another layout; it is read"
                        " from guest memory%s\n", surface->va,
                surface->layout.width, surface->layout.height,
                surface->layout.pitch, surface->layout.bytes_per_pixel,
                reports == VULKAN_CHANGE_REPORTS
                    ? " (further reports suppressed)" : "");
    }
    finish_commands(slot);
    first = (size_t)(s_vk.overlap_start - surface->va);
    bytes = (size_t)(s_vk.overlap_end - s_vk.overlap_start);
    drawn = copy_drawn_bytes(surface);
    if (!readable_guest_range((uint32_t)s_vk.overlap_start, bytes, 1) ||
        !guarded_guest_write(GUEST((uint32_t)s_vk.overlap_start), drawn + first,
                             bytes)) {
        fprintf(stderr, "[GPU-Vulkan] cannot store color surface %08X for a"
                        " texture that covers it\n", surface->va);
        abort();
    }
    memcpy(surface->guest_shadow + first, drawn + first, bytes);
    free(drawn);
    surface->stored[surface->stored_count % 4].start = s_vk.overlap_start;
    surface->stored[surface->stored_count++ % 4].end = s_vk.overlap_end;
    return 1;
}

/*
 * The depth buffer that a linear 32-bit texture starts at, if 24-bit depth is
 * what was last drawn there, or NULL: its words are on the GPU and not in guest
 * memory. The CPU renderer answers such a texture from its own depth too
 * (zbuf_word, zbuf_read). The size is the texture's at the render scale.
 */
static VulkanDepth *texture_source_depth(const Nv2aTexture *texture,
                                         uint32_t *width, uint32_t *height)
{
    static unsigned reports;
    const VulkanSurface *surface;
    VulkanDepth *depth = NULL;
    unsigned i;

    /* Z16 and Z24S8 use of one address have an image each. */
    for (i = 0; i < s_vk.depth_count; ++i)
        if (s_vk.depths[i].va == texture->offset &&
            s_vk.depths[i].drawn_serial > (depth ? depth->drawn_serial : 0))
            depth = &s_vk.depths[i];
    if (!depth || !gpu_guest_identity_still_valid(
                      depth->va, sizeof(uint32_t), GUEST_BOUNDS_TRACK_IF_REGISTERED,
                      &depth->guest_identity))
        return NULL;
    surface = find_surface(texture->offset);
    if (surface && surface->drawn_serial > depth->drawn_serial &&
        surface_memory_current(surface))
        return NULL;
    if (depth->image.depth_view && texture->pitch == depth->pitch &&
        gpu_scale_surface_size(texture->width, texture->height, depth->aa_sx,
                               depth->aa_sy, width, height) &&
        *width <= depth->width && *height <= depth->height)
        return depth;
    if (reports < VULKAN_CHANGE_REPORTS) {
        reports++;
        fprintf(stderr, "[GPU-Vulkan] a %ux%u color texture (pitch %u format 0x%02X)"
                        " starts at depth surface %08X, which has another layout"
                        " (pitch %u, %u bits); it is read from guest memory%s\n",
                texture->width, texture->height, texture->pitch, texture->color,
                depth->va, depth->pitch, depth->image.depth_view ? 24u : 16u,
                reports == VULKAN_CHANGE_REPORTS
                    ? " (further reports suppressed)" : "");
    }
    return NULL;
}

/*
 * The depth buffer as the color texture that the guest's words would make, at
 * the render scale. It is converted before it is sampled because the console
 * filters the four bytes of the word, not the depth. The copy also lets a draw
 * read the buffer that is bound for its own depth test.
 */
static VkImageView prepare_depth_texture(VulkanCommandSlot *slot, VulkanDepth *depth,
                                         const Nv2aTexture *texture,
                                         uint32_t width, uint32_t height)
{
    static unsigned reports;
    const int opaque = texture->color == 0x1E;
    VulkanImage *packed = &depth->packed;
    VulkanPushConstants constants;

    /* A draw may read the buffer in two ways, so another way gets another image. */
    if (packed->image && (packed->width != width || packed->height != height ||
                          depth->packed_opaque != opaque)) {
        *slot_texture(slot) = *packed;
        memset(packed, 0, sizeof *packed);
    }
    if (packed->image && depth->packed_serial == depth->drawn_serial)
        return packed->view;
    if (!packed->image) {
        if (!create_image(width, height, VK_FORMAT_B8G8R8A8_UNORM,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                          VK_IMAGE_USAGE_SAMPLED_BIT,
                          VK_IMAGE_ASPECT_COLOR_BIT, packed))
            runtime_failure("creating a color copy of a depth surface",
                            VK_ERROR_OUT_OF_DEVICE_MEMORY);
        if (reports < VULKAN_CHANGE_REPORTS) {
            reports++;
            fprintf(stderr, "[GPU-Vulkan] depth surface %08X is read as a %ux%u color"
                            " texture (format 0x%02X) at %ux%u%s\n",
                    depth->va, texture->width, texture->height, texture->color,
                    width, height, reports == VULKAN_CHANGE_REPORTS
                                       ? " (further reports suppressed)" : "");
        }
    }
    image_barrier(slot->command, &depth->image,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                  VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT);
    memset(&constants, 0, sizeof constants);
    constants.geometry[0] = opaque ? 1.0f : 0.0f;
    record_fullscreen_pass(slot, 3, depth->image.depth_view, packed, width, height,
                           &constants);
    image_barrier(slot->command, &depth->image,
                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                  VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                  VK_ACCESS_SHADER_READ_BIT,
                  VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                  VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    image_barrier(slot->command, packed,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT);
    depth->packed_serial = depth->drawn_serial;
    depth->packed_opaque = opaque;
    s_vk.depth_conversions++;
    return packed->view;
}

/*
 * A shadow map (LIN_D24S8, PROJECT3D, the one way the title reads it) whose
 * depth was drawn here: the shader compares with the words of the color copy.
 * Fills the stage's constants and returns its bits for VulkanFixedState, or 0
 * for prepare_texture to decide.
 */
static uint32_t prepare_shadow_map(VulkanCommandSlot *slot, const Nv2aXBatch *batch,
                                   uint32_t mode, unsigned stage,
                                   VulkanExtendedConstants *constants, VkImageView *view)
{
    const Nv2aTexture *texture = &batch->tex[stage];
    const uint32_t registers = stage * 0x40;
    float *info = constants->shadow[stage];
    VulkanDepth *depth;
    uint32_t width, height;

    if (texture->color != 0x2E || mode != 2 || batch->tex_cube[stage] ||
        !texture->width || !texture->height)
        return 0;
    depth = texture_source_depth(texture, &width, &height);
    if (!depth)
        return 0;
    *view = prepare_depth_texture(slot, depth, texture, width, height);
    info[0] = (float)width;
    info[1] = (float)height;
    info[2] = nv2a_backend_reg(0x1B04 + registers) & 8     /* BORDER_SOURCE: color */
            ? (float)(nv2a_backend_reg(0x1B24 + registers) >> 8) : -1.0f;
    info[3] = (float)gpu_shadow_state(nv2a_backend_reg(0x1E6C), texture->filter,
                                      texture->addr_u, texture->addr_v);
    constants->texture_info[stage][0] = 1.0f / texture->width;
    constants->texture_info[stage][1] = 1.0f / texture->height;
    return (1u | (batch->tex_normalized[stage] ? 2u : 0u)) << (stage * 3) |
           1u << (12 + stage);
}

static int prepare_texture(VulkanCommandSlot *slot, VulkanSurface *target,
                           const Nv2aTexture *texture, int cube, unsigned stage,
                           VkImageView *view, VkSampler *sampler)
{
    VkBufferImageCopy regions[GPU_TEXTURE_MAX_FACES * GPU_TEXTURE_MAX_LEVELS];
    VulkanSurface *alias;
    VulkanDepth *depth;
    uint32_t depth_width, depth_height;
    VulkanTexture *entry;
    GpuTextureLayout layout;
    GuestSpanIdentity source_identity;
    GuestSpanIdentity palette_identity;
    uint32_t palette_entries;
    size_t texels;
    size_t decoded_texels = 0;
    size_t used_texels = 0;
    size_t bytes;
    size_t source_bytes;
    size_t palette_bytes;
    size_t snapshot_bytes;
    uint32_t faces = cube ? 6u : 1u;
    uint32_t face;
    uint32_t level;
    uint32_t region_count = 0;
    int cache_hit;
    uint64_t perf_start;

    if (!texture) {
        *view = cube ? s_vk.white_cube.view : s_vk.white.view;
        *sampler = s_vk.white_sampler;
        return 0;
    }
    if (!texture->width || !texture->height ||
        texture->width > 16384 || texture->height > 16384 ||
        texture->height > SIZE_MAX / texture->width) {
        fprintf(stderr, "[GPU-Vulkan] invalid texture dimensions %ux%u\n",
                texture->width, texture->height);
        abort();
    }
    if (!gpu_texture_layout(texture, (int)faces, s_vk.texture_mips, &layout)) {
        fprintf(stderr, "[GPU-Vulkan] unsupported or invalid texture layout 0x%02X"
                        " at %08X\n", texture->color, texture->offset);
        abort();
    }
    depth = faces == 1 && (texture->color == 0x12 || texture->color == 0x1E)
          ? texture_source_depth(texture, &depth_width, &depth_height) : NULL;
    if (depth) {
        *view = prepare_depth_texture(slot, depth, texture, depth_width, depth_height);
        *sampler = get_sampler(texture, stage, 1);
        return 1;
    }
    alias = faces == 1 ? texture_source_surface(texture, &layout) : NULL;
    if (s_vk.overlapped) {
        *view = s_vk.white.view;
        *sampler = s_vk.white_sampler;
        return 0;
    }
    if (alias) {
        if (s_vk.texture_mips &&
            (texture->levels > 1 || mip_filter_requested(texture->filter)))
            mip_fallback("render-target alias is level 0 only", texture, stage);
        *view = prepare_surface_texture(slot, alias, target, texture);
        *sampler = get_sampler(texture, stage, 1);
        return 1;
    }
    if (texture->color == 0x2E) {
        static unsigned reports;
        if (reports < 32) {
            ++reports;
            fprintf(stderr, "[GPU-Vulkan] the LIN_D24S8 texture at %08X is not a"
                            " depth buffer drawn here; it samples white%s\n",
                    texture->offset,
                    reports == 32 ? " (further reports suppressed)" : "");
        }
        *view = cube ? s_vk.white_cube.view : s_vk.white.view;
        *sampler = s_vk.white_sampler;
        return 0;
    }
    palette_entries = texture->color == 0x0B
                    ? nv2a_p8_palette_entries(texture->palette_entries) : 0;
    perf_start = vulkan_perf_begin();
    entry = find_cached_texture(texture, palette_entries, faces);
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.lookup_ticks, &s_vk.perf.lookup_calls);
    cache_hit = 0;
    if (entry && s_vk.compare_in_place) {
        source_bytes = layout.span;
        palette_bytes = (size_t)palette_entries * 4;
        perf_start = vulkan_perf_begin();
        cache_hit = texture_unchanged(entry, texture, source_bytes, palette_bytes);
        if (perf_start) {
            vulkan_perf_finish_call(
                perf_start, &s_vk.perf.exact_ticks,
                &s_vk.perf.exact_checks);
            s_vk.perf.exact_bytes += source_bytes + palette_bytes;
        }
    }
    if (!cache_hit) {
        perf_start = vulkan_perf_begin();
        if (!snapshot_texture(texture, faces, stage, &layout,
                              &palette_entries, &source_bytes,
                              &palette_bytes, &source_identity, &palette_identity)) {
            fprintf(stderr, "[GPU-Vulkan] unsupported or invalid texture layout 0x%02X"
                            " at %08X\n", texture->color, texture->offset);
            abort();
        }
        if (perf_start) {
            vulkan_perf_finish_call(
                perf_start, &s_vk.perf.snapshot_ticks,
                &s_vk.perf.snapshot_calls);
            s_vk.perf.snapshot_bytes += source_bytes + palette_bytes;
        }
        snapshot_bytes = source_bytes + palette_bytes;
        perf_start = entry ? vulkan_perf_begin() : 0;
        cache_hit = entry && entry->snapshot_bytes == snapshot_bytes &&
                    entry->source_bytes == source_bytes &&
                    entry->palette_bytes == palette_bytes &&
                    same_guest_identity(&entry->source_identity, &source_identity) &&
                    (!palette_bytes ||
                     same_guest_identity(&entry->palette_identity, &palette_identity)) &&
                    memcmp(entry->snapshot, s_vk.texture_probe, snapshot_bytes) == 0;
        if (perf_start) {
            vulkan_perf_finish_call(
                perf_start, &s_vk.perf.exact_ticks,
                &s_vk.perf.exact_checks);
            s_vk.perf.exact_bytes += snapshot_bytes;
        }
    }
    if (s_vk.texture_mips) {
        if (layout.storage != GPU_TEXTURE_LINEAR &&
            texture->levels > layout.levels)
            mip_fallback("declared levels exceed the 1x1 chain; capped",
                         texture, stage);
        if (layout.storage == GPU_TEXTURE_LINEAR &&
            mip_filter_requested(texture->filter))
            mip_fallback("linear texture has no mip chain; sampling level 0",
                         texture, stage);
        else if (layout.levels == 1 &&
                 mip_filter_requested(texture->filter))
            mip_fallback("no additional mip levels declared; sampling level 0",
                         texture, stage);
    }
    if (cache_hit) {
        entry->last_use = ++s_vk.texture_serial;
        s_vk.texture_hits++;
        *view = entry->image.view;
        *sampler = get_sampler(texture, stage, entry->image.levels);
        return 1;
    }
    perf_start = vulkan_perf_begin();
    for (face = 0; face < faces; ++face)
        for (level = 0; level < layout.levels; ++level) {
            const GpuTextureSubresource *subresource =
                &layout.subresource[face][level];
            texels = (size_t)subresource->width * subresource->height;
            if (texels > SIZE_MAX - decoded_texels) {
                fprintf(stderr, "[GPU-Vulkan] texture size overflow\n");
                abort();
            }
            decoded_texels += texels;
        }
    if (decoded_texels > SIZE_MAX / sizeof *s_vk.texture_decode) {
        fprintf(stderr, "[GPU-Vulkan] texture size overflow\n");
        abort();
    }
    bytes = decoded_texels * sizeof *s_vk.texture_decode;
    if (!ensure_texture_decode(decoded_texels)) {
        fprintf(stderr, "[GPU-Vulkan] cannot allocate decoded texture\n");
        abort();
    }
    memset(regions, 0, sizeof regions);
    for (face = 0; face < faces; ++face) {
        for (level = 0; level < layout.levels; ++level) {
            const GpuTextureSubresource *subresource =
                &layout.subresource[face][level];
            Nv2aTexture face_texture = *texture;
            VkBufferImageCopy *region = &regions[region_count++];
            int decoded;

            texels = (size_t)subresource->width * subresource->height;
            face_texture.width = subresource->width;
            face_texture.height = subresource->height;
            face_texture.pitch = layout.storage == GPU_TEXTURE_LINEAR
                               ? (uint32_t)subresource->row_pitch : 0;
            face_texture.levels = 1;
            if (texture->color == 0x0B)
                decoded = nv2a_backend_decode_p8_data(
                    &face_texture, s_vk.texture_probe + subresource->offset,
                    subresource->size, s_vk.texture_probe + source_bytes,
                    palette_bytes, s_vk.texture_decode + used_texels, texels);
            else
                decoded = nv2a_backend_decode_texture_data(
                    &face_texture, s_vk.texture_probe + subresource->offset,
                    subresource->size, s_vk.texture_decode + used_texels, texels);
            if (!decoded) {
                fprintf(stderr, "[GPU-Vulkan] unsupported or invalid texture"
                                " format 0x%02X at %08X face %u level %u\n",
                        texture->color, texture->offset, face, level);
                abort();
            }
            region->bufferOffset = used_texels * sizeof *s_vk.texture_decode;
            region->imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region->imageSubresource.mipLevel = level;
            region->imageSubresource.baseArrayLayer = face;
            region->imageSubresource.layerCount = 1;
            region->imageExtent.width = subresource->width;
            region->imageExtent.height = subresource->height;
            region->imageExtent.depth = 1;
            used_texels += texels;
        }
    }
    if (entry)
        s_vk.texture_rewrites++;
    entry = texture_cache_slot(slot, entry, snapshot_bytes);
    if (!entry) {
        fprintf(stderr, "[GPU-Vulkan] texture snapshot cache is exhausted\n");
        abort();
    }
    entry->snapshot = malloc(snapshot_bytes);
    if (!entry->snapshot) {
        fprintf(stderr, "[GPU-Vulkan] cannot retain texture snapshot\n");
        abort();
    }
    if (!create_mip_image(
            texture->width, texture->height, layout.levels, faces, cube,
            VK_FORMAT_B8G8R8A8_UNORM,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, &entry->image)) {
        runtime_failure("creating a sampled texture", VK_ERROR_OUT_OF_DEVICE_MEMORY);
    }
    upload_regions_to_image(slot, &entry->image, s_vk.texture_decode, bytes,
                            regions, region_count);
    image_barrier(slot->command, &entry->image,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT);
    memcpy(entry->snapshot, s_vk.texture_probe, snapshot_bytes);
    entry->snapshot_bytes = snapshot_bytes;
    entry->source_bytes = source_bytes;
    entry->palette_bytes = palette_bytes;
    entry->source_identity = source_identity;
    entry->palette_identity = palette_identity;
    entry->identity_epoch = 0;
    entry->key = *texture;
    entry->key.palette_entries = palette_entries;
    entry->faces = faces;
    entry->last_use = ++s_vk.texture_serial;
    texture_index_insert(entry);
    s_vk.texture_snapshot_bytes += snapshot_bytes;
    s_vk.texture_uploads++;
    if (layout.levels > 1) {
        static unsigned reports;
        s_vk.texture_mip_uploads++;
        if (reports++ < 32)
            fprintf(stderr, "[GPU-MIPS] Vulkan stage %u uploaded %u levels"
                            " for texture 0x%08X format 0x%02X%s\n",
                    stage, layout.levels, texture->offset, texture->color,
                    reports == 32 ? " (further mip upload reports suppressed)" : "");
    }
    *view = entry->image.view;
    *sampler = get_sampler(texture, stage, layout.levels);
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.upload_ticks, &s_vk.perf.upload_calls);
    return 1;
}

static VkDescriptorSet allocate_descriptor_set(VulkanCommandSlot *slot)
{
    VkDescriptorPoolSize sizes[4];
    VkDescriptorPoolCreateInfo pool = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    VkDescriptorSetAllocateInfo allocation = {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO
    };
    VkDescriptorSet set = VK_NULL_HANDLE;

    if (slot->descriptor_count == VULKAN_BATCH_DESCRIPTOR_SETS)
        runtime_failure("allocating batched descriptor sets",
                        VK_ERROR_OUT_OF_POOL_MEMORY);
    if (!slot->descriptor_pool) {
        memset(sizes, 0, sizeof sizes);
        sizes[0].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        sizes[0].descriptorCount = 8 * VULKAN_BATCH_DESCRIPTOR_SETS;
        sizes[1].type = VK_DESCRIPTOR_TYPE_SAMPLER;
        sizes[1].descriptorCount = 4 * VULKAN_BATCH_DESCRIPTOR_SETS;
        sizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        sizes[2].descriptorCount = 3 * VULKAN_BATCH_DESCRIPTOR_SETS;
        sizes[3].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        sizes[3].descriptorCount = 3 * VULKAN_BATCH_DESCRIPTOR_SETS;
        pool.maxSets = VULKAN_BATCH_DESCRIPTOR_SETS;
        pool.poolSizeCount = 4;
        pool.pPoolSizes = sizes;
        vk_require(s_vk.fn.CreateDescriptorPool(s_vk.device, &pool, NULL,
                                                &slot->descriptor_pool),
                   "creating a descriptor pool");
        s_vk.descriptor_pool_creates++;
    }
    allocation.descriptorPool = slot->descriptor_pool;
    allocation.descriptorSetCount = 1;
    allocation.pSetLayouts = &s_vk.descriptor_layout;
    vk_require(s_vk.fn.AllocateDescriptorSets(s_vk.device, &allocation, &set),
               "allocating a descriptor set");
    slot->descriptor_count++;
    return set;
}

static VkDescriptorSet create_descriptor_set(VulkanCommandSlot *slot,
                                             VkImageView view,
                                             VkSampler sampler,
                                             VkBuffer window,
                                             VkDeviceSize window_offset)
{
    VkDescriptorImageInfo image;
    VkDescriptorImageInfo sampler_info;
    VkDescriptorBufferInfo window_buffer;
    VkWriteDescriptorSet writes[3];
    VkDescriptorSet set = allocate_descriptor_set(slot);

    memset(&image, 0, sizeof image);
    image.imageView = view;
    image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    memset(&sampler_info, 0, sizeof sampler_info);
    sampler_info.sampler = sampler;
    memset(&window_buffer, 0, sizeof window_buffer);
    window_buffer.buffer = window;
    window_buffer.offset = window_offset;
    window_buffer.range = sizeof(VulkanWindowClipConstants);
    memset(writes, 0, sizeof writes);
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[0].pImageInfo = &image;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = set;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[1].pImageInfo = &sampler_info;
    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = set;
    writes[2].dstBinding = 15;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[2].pBufferInfo = &window_buffer;
    s_vk.fn.UpdateDescriptorSets(s_vk.device, 3, writes, 0, NULL);
    return set;
}

/*
 * Cover a color image with one of the resolve shaders (create_pipeline). The
 * source must be in SHADER_READ_ONLY layout; the target is left as a color
 * attachment, without a barrier.
 */
static void record_fullscreen_pass(VulkanCommandSlot *slot, uint8_t shader,
                                   VkImageView source, VulkanImage *target,
                                   uint32_t width, uint32_t height,
                                   const VulkanPushConstants *constants)
{
    VulkanPipelineKey key;
    VulkanUpload window;
    VkDescriptorSet descriptors;
    VkPipeline pipeline;
    VkViewport viewport;
    VkRect2D scissor;

    if (!pipeline_key(NULL, target->format, VK_FORMAT_UNDEFINED, 0, 0, &key))
        runtime_failure("mapping render-scale resolve state",
                        VK_ERROR_FORMAT_NOT_SUPPORTED);
    key.resolve_shader = shader;
    pipeline = get_pipeline(&key);
    window = slot_upload(
        slot, sizeof(VulkanWindowClipConstants),
        s_vk.properties.limits.minUniformBufferOffsetAlignment);
    memset(window.mapped, 0, sizeof(VulkanWindowClipConstants));
    descriptors = create_descriptor_set(
        slot, source, s_vk.resolve_sampler, window.buffer, window.offset);
    memset(&viewport, 0, sizeof viewport);
    viewport.width = (float)width;
    viewport.height = (float)height;
    viewport.maxDepth = 1.0f;
    scissor.offset.x = scissor.offset.y = 0;
    scissor.extent.width = width;
    scissor.extent.height = height;
    begin_rendering_image(slot->command, target, width, height, NULL);
    s_vk.fn.CmdSetViewport(slot->command, 0, 1, &viewport);
    s_vk.fn.CmdSetScissor(slot->command, 0, 1, &scissor);
    s_vk.fn.CmdBindPipeline(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline);
    s_vk.fn.CmdBindDescriptorSets(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                  s_vk.pipeline_layout, 0, 1, &descriptors,
                                  0, NULL);
    s_vk.fn.CmdPushConstants(slot->command, s_vk.pipeline_layout,
                             VK_SHADER_STAGE_VERTEX_BIT |
                             VK_SHADER_STAGE_FRAGMENT_BIT,
                             0, sizeof *constants, constants);
    s_vk.fn.CmdDraw(slot->command, 3, 1, 0, 0);
    s_vk.fn.CmdEndRendering(slot->command);
}

/*
 * Resample one complete color image into another with the Blood Wake-derived
 * bilinear seed (upscale) or box downsample (downscale). The source must be
 * in SHADER_READ_ONLY layout; the target is left as a color attachment with
 * its writes visible to later attachment and transfer work.
 */
static void record_scale_blit(VulkanCommandSlot *slot, VulkanImage *source,
                              uint32_t source_width, uint32_t source_height,
                              VulkanImage *target,
                              uint32_t target_width, uint32_t target_height)
{
    VulkanPushConstants constants;

    memset(&constants, 0, sizeof constants);
    constants.geometry[0] = (float)source_width;
    constants.geometry[1] = (float)source_height;
    constants.geometry[2] = 1.0f / source_width;
    constants.geometry[3] = 1.0f / source_height;
    constants.texture_info[0] = (float)target_width;
    constants.texture_info[1] = (float)target_height;
    constants.texture_info[2] = 1.0f / target_width;
    constants.texture_info[3] = 1.0f / target_height;
    record_fullscreen_pass(slot, source_width > target_width ||
                                 source_height > target_height ? 2 : 1,
                           source->view, target, target_width, target_height,
                           &constants);
    image_barrier(slot->command, target,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                  VK_ACCESS_TRANSFER_READ_BIT);
    s_vk.scale_resolves++;
}

static VkDescriptorSet create_extended_descriptor_set(
    VulkanCommandSlot *slot, const VkImageView views[4],
    const VkImageView cube_views[4], const VkSampler samplers[4],
    VkBuffer constants, VkDeviceSize constants_offset,
    VkBuffer window, VkDeviceSize window_offset,
    VkBuffer storage, VkDeviceSize storage_offset, VkDeviceSize storage_size)
{
    VkDescriptorImageInfo images[4];
    VkDescriptorImageInfo cube_images[4];
    VkDescriptorImageInfo sampler_info[4];
    VkDescriptorBufferInfo buffer;
    VkDescriptorBufferInfo window_buffer;
    VkDescriptorBufferInfo storage_buffer;
    VkWriteDescriptorSet writes[15];
    VkDescriptorSet set = allocate_descriptor_set(slot);
    unsigned write_count = 14;
    unsigned i;

    memset(images, 0, sizeof images);
    memset(cube_images, 0, sizeof cube_images);
    memset(sampler_info, 0, sizeof sampler_info);
    memset(&buffer, 0, sizeof buffer);
    memset(&window_buffer, 0, sizeof window_buffer);
    memset(&storage_buffer, 0, sizeof storage_buffer);
    memset(writes, 0, sizeof writes);
    for (i = 0; i < 4; ++i) {
        images[i].imageView = views[i];
        images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        sampler_info[i].sampler = samplers[i];
        cube_images[i].imageView = cube_views[i];
        cube_images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        writes[i * 2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i * 2].dstSet = set;
        writes[i * 2].dstBinding = i * 2;
        writes[i * 2].descriptorCount = 1;
        writes[i * 2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[i * 2].pImageInfo = &images[i];
        writes[i * 2 + 1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i * 2 + 1].dstSet = set;
        writes[i * 2 + 1].dstBinding = i * 2 + 1;
        writes[i * 2 + 1].descriptorCount = 1;
        writes[i * 2 + 1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        writes[i * 2 + 1].pImageInfo = &sampler_info[i];
        writes[9 + i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[9 + i].dstSet = set;
        writes[9 + i].dstBinding = 9 + i;
        writes[9 + i].descriptorCount = 1;
        writes[9 + i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[9 + i].pImageInfo = &cube_images[i];
    }
    buffer.buffer = constants;
    buffer.offset = constants_offset;
    buffer.range = sizeof(VulkanExtendedConstants);
    writes[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[8].dstSet = set;
    writes[8].dstBinding = 8;
    writes[8].descriptorCount = 1;
    writes[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[8].pBufferInfo = &buffer;
    window_buffer.buffer = window;
    window_buffer.offset = window_offset;
    window_buffer.range = sizeof(VulkanWindowClipConstants);
    writes[13].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[13].dstSet = set;
    writes[13].dstBinding = 15;
    writes[13].descriptorCount = 1;
    writes[13].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[13].pBufferInfo = &window_buffer;
    if (storage) {
        storage_buffer.buffer = storage;
        storage_buffer.offset = storage_offset;
        storage_buffer.range = storage_size;
        writes[14].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[14].dstSet = set;
        writes[14].dstBinding = 13;
        writes[14].descriptorCount = 1;
        writes[14].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[14].pBufferInfo = &storage_buffer;
        write_count++;
    }
    s_vk.fn.UpdateDescriptorSets(
        s_vk.device, write_count, writes, 0, NULL);
    return set;
}

static VkDescriptorSet create_vsh_verify_descriptor_set(
    VulkanCommandSlot *slot, const VulkanUpload *constants,
    const VulkanUpload *data, VkDeviceSize data_size,
    const VulkanUpload *output, VkDeviceSize output_size)
{
    VkDescriptorBufferInfo buffers[3];
    VkWriteDescriptorSet writes[3];
    static const uint32_t bindings[3] = { 8, 13, 14 };
    static const VkDescriptorType types[3] = {
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
    };
    const VulkanUpload *uploads[3] = { constants, data, output };
    const VkDeviceSize sizes[3] = {
        sizeof(VulkanExtendedConstants), data_size, output_size,
    };
    VkDescriptorSet set = allocate_descriptor_set(slot);
    unsigned i;

    memset(buffers, 0, sizeof buffers);
    memset(writes, 0, sizeof writes);
    for (i = 0; i < 3; ++i) {
        buffers[i].buffer = uploads[i]->buffer;
        buffers[i].offset = uploads[i]->offset;
        buffers[i].range = sizes[i];
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = bindings[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = types[i];
        writes[i].pBufferInfo = &buffers[i];
    }
    s_vk.fn.UpdateDescriptorSets(s_vk.device, 3, writes, 0, NULL);
    return set;
}

static void fill_vertices(const Nv2aBatch *batch, VulkanVertex *vertices)
{
    uint32_t i;
    for (i = 0; i < batch->count; ++i) {
        const Nv2aVertex *source = &batch->vertices[i];
        VulkanVertex *destination = &vertices[i];
        destination->position[0] = source->x;
        destination->position[1] = source->y;
        destination->position[2] = source->z;
        destination->position[3] = source->rhw;
        destination->color[0] = ((source->diffuse >> 16) & 0xFFu) / 255.0f;
        destination->color[1] = ((source->diffuse >> 8) & 0xFFu) / 255.0f;
        destination->color[2] = (source->diffuse & 0xFFu) / 255.0f;
        destination->color[3] = ((source->diffuse >> 24) & 0xFFu) / 255.0f;
        destination->uv[0] = source->u;
        destination->uv[1] = source->v;
    }
}

/* Adds a draw to RECOMP_GPU_DRAW_CENSUS. The next query counts its pixels. */
static void census_draw(const Nv2aSurface *surface, const Nv2aRenderState *state,
                        const Nv2aXVsBatch *program, enum DrawCensusKind kind,
                        uint32_t vertices)
{
    DrawCensusDraw draw;

    s_vk.census_draw = 0;
    if (!draw_census_requested())
        return;
    memset(&draw, 0, sizeof draw);
    draw.kind = kind;
    draw.width = surface->width / (surface->aa_sx ? surface->aa_sx : 1);
    draw.height = surface->height / (surface->aa_sy ? surface->aa_sy : 1);
    draw.vertices = vertices;
    if (program) {
        draw.kind = draw_census_kind(state->color_mask, state->depth_test_enable != 0,
                                     state->blend_enable != 0);
        draw.program = program->program;
        draw.program_bytes = (size_t)program->ninstr * sizeof *program->program;
        draw.constants = program->consts;
        draw.constant_bytes = 192 * sizeof *program->consts;
        draw.inputs = program->inputs;
        draw.input_bytes = (size_t)program->nverts * program->ninputs * 4 *
                           sizeof *program->inputs;
        draw.indices = program->indices;
        draw.index_bytes = (size_t)program->nindices * sizeof *program->indices;
        draw.input_mask = program->input_mask;
    }
    s_vk.census_draw = draw_census_add(&draw);
}

/* The queries' numbers: the title's visibility test has the slot's own from 0,
 * and the census those from here. Only one of them can count a draw. */
#define CENSUS_QUERY VULKAN_BATCH_OPERATIONS

static int prepare_zpass_query(VulkanCommandSlot *slot)
{
    uint32_t query;
    if (!s_vk.zpass_enabled) {
        if (!s_vk.census_draw)
            return -1;
        s_vk.fn.CmdResetQueryPool(
            slot->command, s_vk.census_query_pool,
            (uint32_t)(slot - s_vk.slots) * VULKAN_BATCH_OPERATIONS + slot->census_count, 1);
        return CENSUS_QUERY + (int)slot->census_count;
    }
    if (slot->zpass_count == VULKAN_BATCH_OPERATIONS)
        runtime_failure("allocating a visibility query",
                        VK_ERROR_OUT_OF_HOST_MEMORY);
    query = (uint32_t)(slot - s_vk.slots) * VULKAN_BATCH_OPERATIONS +
            slot->zpass_count;
    s_vk.fn.CmdResetQueryPool(slot->command, s_vk.zpass_query_pool, query, 1);
    return (int)slot->zpass_count;
}

static void start_zpass_query(VulkanCommandSlot *slot, int query_index)
{
    uint32_t query;
    if (query_index < 0)
        return;
    query = (uint32_t)(slot - s_vk.slots) * VULKAN_BATCH_OPERATIONS +
            (uint32_t)query_index % VULKAN_BATCH_OPERATIONS;
    s_vk.fn.CmdBeginQuery(slot->command, query_index >= CENSUS_QUERY
                          ? s_vk.census_query_pool : s_vk.zpass_query_pool, query,
                          VK_QUERY_CONTROL_PRECISE_BIT);
}

static void end_zpass_query(VulkanCommandSlot *slot,
                            const Nv2aSurface *surface,
                            const VulkanSurface *target, int query_index)
{
    double divisor;
    uint32_t query;
    if (query_index < 0)
        return;
    query = (uint32_t)(slot - s_vk.slots) * VULKAN_BATCH_OPERATIONS +
            (uint32_t)query_index % VULKAN_BATCH_OPERATIONS;
    s_vk.fn.CmdEndQuery(slot->command, query_index >= CENSUS_QUERY
                        ? s_vk.census_query_pool : s_vk.zpass_query_pool, query);
    /*
     * Count guest-screen pixels: undo the guest AA sample factor and the
     * physical-to-logical render-scale area ratio of this target.
     */
    divisor = (double)(surface->aa_sx ? surface->aa_sx : 1) *
              (surface->aa_sy ? surface->aa_sy : 1);
    if (target->pw != target->layout.width ||
        target->ph != target->layout.height)
        divisor *= ((double)target->pw * target->ph) /
                   ((double)target->layout.width * target->layout.height);
    if (query_index >= CENSUS_QUERY) {
        slot->census_divisors[slot->census_count] = divisor;
        slot->census_draws[slot->census_count++] = s_vk.census_draw;
        s_vk.census_draw = 0;
        return;
    }
    slot->zpass_census[slot->zpass_count] = s_vk.census_draw;
    s_vk.census_draw = 0;
    slot->zpass_sequences[slot->zpass_count] = s_vk.zpass_queries;
    slot->zpass_divisors[slot->zpass_count++] = divisor;
    s_vk.zpass_queries++;
}

static void fill_window_clip_constants(
    VulkanWindowClipConstants *constants, const Nv2aSurface *surface,
    const VulkanSurface *target);

static void vulkan_draw(const Nv2aSurface *input, const Nv2aBatch *batch)
{
    VulkanCommandSlot *slot;
    VulkanSurface *surface;
    VulkanDepth *depth;
    VulkanUpload vertices;
    VulkanUpload window;
    VulkanPipelineKey key;
    VulkanPushConstants constants;
    VkPipeline pipeline;
    VkImageView texture_view;
    VkSampler sampler;
    VkDescriptorSet descriptors;
    VkDeviceSize offset = 0;
    float blend[4];
    size_t vertex_bytes;
    int count_zpass;
    uint64_t draw_start;
    uint64_t perf_start;

    if (!batch || !batch->vertices || !batch->state || !batch->count)
        return;
    if (batch->count % 3 || batch->count > SIZE_MAX / sizeof(VulkanVertex)) {
        fprintf(stderr, "[GPU-Vulkan] invalid triangle-list vertex count %u\n", batch->count);
        abort();
    }
    draw_start = vulkan_perf_begin();
    perf_start = draw_start;
    adapt_surface(input);
    slot = begin_commands();
    surface = get_surface(input, slot);
    depth = get_depth(batch->state, surface, slot);
    if (!pipeline_key(batch->state, surface->image.format,
                      depth ? depth->image.format : VK_FORMAT_UNDEFINED,
                      0, 0, &key)) {
        fprintf(stderr, "[GPU-Vulkan] unsupported draw state\n");
        abort();
    }
    if (key.cull_mode == VK_CULL_MODE_FRONT_AND_BACK) {
        finish_commands(slot);
        return;
    }
    pipeline = get_pipeline(&key);
    vulkan_perf_finish(perf_start, &s_vk.perf.setup_ticks);
    perf_start = vulkan_perf_begin();
    vertex_bytes = (size_t)batch->count * sizeof(VulkanVertex);
    vertices = slot_upload(slot, vertex_bytes, 4);
    fill_vertices(batch, vertices.mapped);
    window = slot_upload(
        slot, sizeof(VulkanWindowClipConstants),
        s_vk.properties.limits.minUniformBufferOffsetAlignment);
    fill_window_clip_constants(window.mapped, input, surface);
    if (perf_start)
        s_vk.perf.vertex_bytes += vertex_bytes;
    vulkan_perf_finish(perf_start, &s_vk.perf.vertex_ticks);
    perf_start = vulkan_perf_begin();
    prepare_texture(slot, surface, batch->texture, 0, 0,
                    &texture_view, &sampler);
    if (store_overlapped_surface(slot)) {
        vulkan_draw(input, batch);
        return;
    }
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.texture_ticks, &s_vk.perf.texture_calls);
    perf_start = vulkan_perf_begin();
    descriptors = create_descriptor_set(
        slot, texture_view, sampler, window.buffer, window.offset);
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.descriptor_ticks,
        &s_vk.perf.descriptor_calls);
    memset(&constants, 0, sizeof constants);
    constants.geometry[0] = 1.0f / surface->layout.width;
    constants.geometry[1] = 1.0f / surface->layout.height;
    constants.geometry[2] = 0.0f;
    constants.geometry[3] =
        1.0f / ((((nv2a_backend_reg(0x0208) >> 4) & 0xFu) == 1)
                ? 65535.0f : 16777215.0f);
    if (batch->texture) {
        constants.texture_info[0] = 1.0f / batch->texture->width;
        constants.texture_info[1] = 1.0f / batch->texture->height;
        constants.texture_info[2] = 1.0f;
    }
    constants.texture_info[3] = batch->state->alpha_test_enable ? 1.0f : 0.0f;
    constants.alpha[0] = batch->state->alpha_func >= 0x200u
                       ? batch->state->alpha_func - 0x200u : UINT32_MAX;
    constants.alpha[1] = batch->state->alpha_ref;
    unpack_color(batch->state->blend_color, blend);
    perf_start = vulkan_perf_begin();
    census_draw(input, batch->state, NULL, DRAW_CENSUS_SCREEN, batch->count);
    count_zpass = prepare_zpass_query(slot);
    begin_rendering(slot->command, surface, depth);
    start_zpass_query(slot, count_zpass);
    set_viewport_scissor(slot->command, surface, input, NULL);
    s_vk.fn.CmdBindPipeline(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    offset = vertices.offset;
    s_vk.fn.CmdBindVertexBuffers(slot->command, 0, 1, &vertices.buffer, &offset);
    s_vk.fn.CmdBindDescriptorSets(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                  s_vk.pipeline_layout, 0, 1, &descriptors, 0, NULL);
    s_vk.fn.CmdSetBlendConstants(slot->command, blend);
    s_vk.fn.CmdPushConstants(slot->command, s_vk.pipeline_layout,
                             VK_SHADER_STAGE_VERTEX_BIT |
                             VK_SHADER_STAGE_FRAGMENT_BIT,
                             0, sizeof constants, &constants);
    s_vk.fn.CmdDraw(slot->command, batch->count, 1, 0, 0);
    end_zpass_query(slot, input, surface, count_zpass);
    s_vk.fn.CmdEndRendering(slot->command);
    finish_commands(slot);
    vulkan_perf_finish(perf_start, &s_vk.perf.command_ticks);
    surface_drawn(surface);
    if (depth && key.depth_test && key.depth_write)
        depth_drawn(depth, 0);
    s_vk.draws++;
    vulkan_perf_finish_call(
        draw_start, &s_vk.perf.draw_ticks, &s_vk.perf.draw_calls);
}

static int window_clip_applies(const Nv2aSurface *surface)
{
    return surface->window_clip_enabled && surface->window_clip.axes == 3;
}

static void fill_window_clip_constants(
    VulkanWindowClipConstants *constants, const Nv2aSurface *surface,
    const VulkanSurface *target)
{
    unsigned count;
    unsigned i;
    uint32_t sx;
    uint32_t sy;

    memset(constants, 0, sizeof *constants);
    if (!window_clip_applies(surface))
        return;
    sx = surface->aa_sx > 1 ? 2 : 1;
    sy = surface->aa_sy > 1 ? 2 : 1;
    count = surface->window_clip.uniform ? 1 : NV2A_WINDOW_CLIP_COUNT;
    constants->info[0] = count;
    constants->info[1] = surface->window_clip.exclusive;
    for (i = 0; i < count; ++i) {
        uint32_t horizontal = surface->window_clip.horizontal[i];
        uint32_t vertical = surface->window_clip.vertical[i];
        uint32_t x0 = (horizontal & 0xFFFu) * sx;
        uint32_t x1 = (((horizontal >> 16) & 0xFFFu) + 1) * sx;
        uint32_t y0 = (vertical & 0xFFFu) * sy;
        uint32_t y1 = (((vertical >> 16) & 0xFFFu) + 1) * sy;
        /* Inclusive logical bounds become inclusive physical bounds. */
        constants->rect[i][0] =
            scale_edge(x0, target->layout.width, target->pw);
        constants->rect[i][1] =
            scale_edge(x1, target->layout.width, target->pw) - 1;
        constants->rect[i][2] =
            scale_edge(y0, target->layout.height, target->ph);
        constants->rect[i][3] =
            scale_edge(y1, target->layout.height, target->ph) - 1;
    }
}

/* Everything but the textures, which prepare_texture decides. Words that the
 * pixel shader never reads are left at zero, so that they make no new state. */
static void fill_fixed_state(VulkanFixedState *state, const Nv2aSurface *input,
                             const Nv2aXBatch *batch,
                             const Nv2aCombiner *combiner)
{
    unsigned stages = combiner->control & 0xFFu;
    unsigned stage;

    if (stages > 8)
        stages = 8;
    memset(state, 0, sizeof *state);
    state->final0 = combiner->final0;
    state->final1 = combiner->final1;
    state->control = stages | (combiner->control & 0x11100u);
    state->stage_program = combiner->stage_program & 0xFFFFFu;
    for (stage = 0; stage < 4; ++stage)
        if (((combiner->stage_program >> (stage * 5)) & 0x1Fu) == 5)
            state->clip_planes |= batch->clip_plane_mode & (0xFu << (stage * 4));
    state->alpha_function = 7;
    if (batch->state->alpha_test_enable &&
        batch->state->alpha_func >= 0x200u && batch->state->alpha_func <= 0x207u)
        state->alpha_function = batch->state->alpha_func - 0x200u;
    state->window_clip = window_clip_applies(input);
    memcpy(state->color_icw, combiner->color_icw, stages * sizeof(uint32_t));
    memcpy(state->alpha_icw, combiner->alpha_icw, stages * sizeof(uint32_t));
    memcpy(state->color_ocw, combiner->color_ocw, stages * sizeof(uint32_t));
    memcpy(state->alpha_ocw, combiner->alpha_ocw, stages * sizeof(uint32_t));
}

/* Polygon offset for filled triangles: the bias is in the vertex shader's
 * depth origin (fill_extended_constants), exact in every depth format. The
 * slope is the rasterizer's, per pixel drawn, so a render scale enlarges it. */
static void set_polygon_slope(VkCommandBuffer command, const VulkanSurface *surface)
{
    float factor, bias;

    if (!nv2a_polygon_offset(&factor, &bias))
        factor = 0.0f;
    s_vk.fn.CmdSetDepthBias(command, 0.0f, 0.0f,
                            factor * (float)surface->pw / (float)surface->layout.width);
}

static void fill_extended_constants(VulkanExtendedConstants *constants,
                                    const VulkanSurface *surface,
                                    const Nv2aXBatch *batch,
                                    const Nv2aCombiner *combiner,
                                    const VulkanFixedState *state)
{
    unsigned i;
    float factor, bias;
    memset(constants, 0, sizeof *constants);
    constants->surface[0] = (float)surface->layout.width;
    constants->surface[1] = (float)surface->layout.height;
    constants->surface[2] = 1.0f / surface->layout.width;
    constants->surface[3] = 1.0f / surface->layout.height;
    constants->depth[1] =
        1.0f / ((((nv2a_backend_reg(0x0208) >> 4) & 0xFu) == 1)
                ? 65535.0f : 16777215.0f);
    if (nv2a_polygon_offset(&factor, &bias))
        constants->depth[0] = -bias;
    constants->alpha[1] = (float)(batch->state->alpha_ref & 0xFFu);
    memcpy(constants->fog_color, batch->fogc, sizeof constants->fog_color);
    for (i = 0; i < 8; ++i) {
        unpack_color(combiner->factor0[i], constants->c0[i]);
        unpack_color(combiner->factor1[i], constants->c1[i]);
    }
    unpack_color(combiner->final_c0, constants->final_c0);
    unpack_color(combiner->final_c1, constants->final_c1);
    memcpy(constants->color_icw, state->color_icw,
           sizeof constants->color_icw);
    memcpy(constants->alpha_icw, state->alpha_icw,
           sizeof constants->alpha_icw);
    memcpy(constants->color_ocw, state->color_ocw,
           sizeof constants->color_ocw);
    memcpy(constants->alpha_ocw, state->alpha_ocw,
           sizeof constants->alpha_ocw);
    constants->final_control[0] = state->final0;
    constants->final_control[1] = state->final1;
    constants->final_control[2] = state->control;
    constants->final_control[3] = state->stage_program;
    constants->draw_state[0] = state->clip_planes;
    constants->draw_state[2] = state->alpha_function;
}

static void vulkan_xdraw(const Nv2aSurface *input, const Nv2aXBatch *batch)
{
    Nv2aCombiner default_combiner;
    const Nv2aCombiner *combiner;
    VulkanCommandSlot *slot;
    VulkanSurface *surface;
    VulkanDepth *depth;
    VulkanUpload vertices;
    VulkanUpload constant_buffer;
    VulkanUpload window;
    VulkanExtendedConstants *constants;
    VulkanFixedState state;
    VulkanPipelineKey key;
    VkPipeline pipeline;
    VkImageView texture_views[4];
    VkImageView cube_views[4];
    VkSampler samplers[4];
    VkDescriptorSet descriptors;
    VkDeviceSize offset = 0;
    float blend[4];
    size_t vertex_bytes;
    unsigned stage;
    int count_zpass;
    uint64_t draw_start;
    uint64_t perf_start;
    uint64_t texture_calls = 0;

    if (!batch || !batch->vertices || !batch->state || !batch->count)
        return;
    if (batch->count % 3 || batch->count > SIZE_MAX / sizeof(Nv2aXVertex)) {
        fprintf(stderr, "[GPU-Vulkan] invalid extended triangle-list vertex"
                        " count %u\n", batch->count);
        abort();
    }
    combiner = batch->rc;
    if (!combiner) {
        gpu_combiner_default(batch->tex_valid[0], &default_combiner);
        combiner = &default_combiner;
    }
    draw_start = vulkan_perf_begin();
    perf_start = draw_start;
    adapt_surface(input);
    slot = begin_commands();
    surface = get_surface(input, slot);
    depth = get_depth(batch->state, surface, slot);
    if (!pipeline_key(batch->state, surface->image.format,
                      depth ? depth->image.format : VK_FORMAT_UNDEFINED,
                      0, 0, &key)) {
        fprintf(stderr, "[GPU-Vulkan] unsupported extended draw state\n");
        abort();
    }
    if (!batch->cull)
        key.cull_mode = VK_CULL_MODE_NONE;
    if (key.cull_mode == VK_CULL_MODE_FRONT_AND_BACK) {
        finish_commands(slot);
        return;
    }
    vulkan_perf_finish(perf_start, &s_vk.perf.setup_ticks);
    perf_start = vulkan_perf_begin();
    vertex_bytes = (size_t)batch->count * sizeof(Nv2aXVertex);
    vertices = slot_upload(slot, vertex_bytes, 4);
    memcpy(vertices.mapped, batch->vertices, vertex_bytes);
    constant_buffer = slot_upload(
        slot, sizeof(VulkanExtendedConstants),
        s_vk.properties.limits.minUniformBufferOffsetAlignment);
    constants = constant_buffer.mapped;
    fill_fixed_state(&state, input, batch, combiner);
    fill_extended_constants(constants, surface, batch, combiner, &state);
    window = slot_upload(
        slot, sizeof(VulkanWindowClipConstants),
        s_vk.properties.limits.minUniformBufferOffsetAlignment);
    fill_window_clip_constants(window.mapped, input, surface);
    if (perf_start)
        s_vk.perf.vertex_bytes += vertex_bytes;
    vulkan_perf_finish(perf_start, &s_vk.perf.vertex_ticks);
    perf_start = vulkan_perf_begin();
    for (stage = 0; stage < 4; ++stage) {
        uint32_t mode = (combiner->stage_program >> (stage * 5)) & 0x1Fu;
        uint32_t shadow;
        int cube = mode == 3 && batch->tex_cube[stage];
        texture_views[stage] = s_vk.white.view;
        cube_views[stage] = s_vk.white_cube.view;
        samplers[stage] = s_vk.white_sampler;
        if (!batch->tex_valid[stage] || mode < 1 || mode > 3)
            continue;
        texture_calls++;
        shadow = prepare_shadow_map(slot, batch, mode, stage, constants,
                                    &texture_views[stage]);
        if (shadow) {
            state.textures |= shadow;
            continue;
        }
        if (!prepare_texture(
                slot, surface, &batch->tex[stage], cube, stage,
                cube ? &cube_views[stage] : &texture_views[stage],
                &samplers[stage])) {
            if (store_overlapped_surface(slot)) {
                vulkan_xdraw(input, batch);
                return;
            }
            continue;
        }
        constants->texture_info[stage][0] =
            1.0f / batch->tex[stage].width;
        constants->texture_info[stage][1] =
            1.0f / batch->tex[stage].height;
        state.textures |= (1u | (batch->tex_normalized[stage] ? 2u : 0u) |
                           (cube ? 4u : 0u)) << (stage * 3);
    }
    constants->draw_state[1] = state.textures;
    if (perf_start)
        s_vk.perf.texture_calls += texture_calls;
    vulkan_perf_finish(perf_start, &s_vk.perf.texture_ticks);
    perf_start = vulkan_perf_begin();
    pipeline = get_draw_pipeline(&key, &state);
    vulkan_perf_finish(perf_start, &s_vk.perf.setup_ticks);
    perf_start = vulkan_perf_begin();
    descriptors = create_extended_descriptor_set(
        slot, texture_views, cube_views, samplers,
        constant_buffer.buffer, constant_buffer.offset,
        window.buffer, window.offset,
        VK_NULL_HANDLE, 0, 0);
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.descriptor_ticks,
        &s_vk.perf.descriptor_calls);
    unpack_color(batch->state->blend_color, blend);
    perf_start = vulkan_perf_begin();
    census_draw(input, batch->state, NULL, DRAW_CENSUS_CPU, batch->count);
    count_zpass = prepare_zpass_query(slot);
    begin_rendering(slot->command, surface, depth);
    start_zpass_query(slot, count_zpass);
    set_viewport_scissor(slot->command, surface, input, NULL);
    s_vk.fn.CmdBindPipeline(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline);
    offset = vertices.offset;
    s_vk.fn.CmdBindVertexBuffers(slot->command, 0, 1, &vertices.buffer,
                                 &offset);
    s_vk.fn.CmdBindDescriptorSets(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                  s_vk.pipeline_layout, 0, 1, &descriptors,
                                  0, NULL);
    s_vk.fn.CmdSetBlendConstants(slot->command, blend);
    set_polygon_slope(slot->command, surface);
    s_vk.fn.CmdDraw(slot->command, batch->count, 1, 0, 0);
    end_zpass_query(slot, input, surface, count_zpass);
    s_vk.fn.CmdEndRendering(slot->command);
    finish_commands(slot);
    vulkan_perf_finish(perf_start, &s_vk.perf.command_ticks);
    surface_drawn(surface);
    if (depth && key.depth_test && key.depth_write)
        depth_drawn(depth, 0);
    s_vk.draws++;
    vulkan_perf_finish_call(
        draw_start, &s_vk.perf.draw_ticks, &s_vk.perf.draw_calls);
}

static int vulkan_xdraw_vsh(const Nv2aSurface *input,
                            const Nv2aXVsBatch *batch)
{
    const Nv2aXBatch *xb;
    Nv2aCombiner default_combiner;
    const Nv2aCombiner *combiner;
    VulkanCommandSlot *slot;
    VulkanSurface *surface;
    VulkanDepth *depth;
    VulkanUpload data;
    VulkanUpload indices;
    VulkanUpload constant_buffer;
    VulkanUpload window;
    VulkanExtendedConstants *constants;
    VulkanFixedState state;
    VulkanPipelineKey key;
    VkPipeline pipeline;
    VkImageView texture_views[4];
    VkImageView cube_views[4];
    VkSampler samplers[4];
    VkDescriptorSet descriptors;
    float blend[4];
    size_t program_bytes;
    size_t constant_bytes;
    size_t input_bytes;
    size_t data_bytes;
    size_t index_bytes;
    unsigned expected_inputs = 0;
    unsigned stage;
    unsigned i;
    int count_zpass;
    uint64_t draw_start;
    uint64_t perf_start;
    uint64_t texture_calls = 0;

    if (!batch || !batch->program || !batch->consts || !batch->indices ||
        !batch->xb.state || !batch->ninstr || batch->ninstr > 136 ||
        !batch->nverts || !batch->nindices || batch->nindices % 3)
        return 0;
    for (i = 0; i < 16; ++i)
        expected_inputs += (batch->input_mask >> i) & 1u;
    if (batch->ninputs != expected_inputs ||
        (batch->ninputs && !batch->inputs))
        return 0;
    if (batch->nverts > SIZE_MAX /
            (batch->ninputs ? batch->ninputs : 1) /
            (4 * sizeof(*batch->inputs)) ||
        batch->nindices > SIZE_MAX / sizeof(*batch->indices))
        return 0;
    for (i = 0; i < batch->nindices; ++i)
        if (batch->indices[i] >= batch->nverts)
            return 0;

    program_bytes = (size_t)batch->ninstr * sizeof(*batch->program);
    constant_bytes = 192 * sizeof(*batch->consts);
    input_bytes = (size_t)batch->nverts * batch->ninputs *
                  4 * sizeof(*batch->inputs);
    if (program_bytes > SIZE_MAX - constant_bytes ||
        program_bytes + constant_bytes > SIZE_MAX - input_bytes ||
        program_bytes + constant_bytes + input_bytes > UINT32_MAX)
        return 0;
    data_bytes = program_bytes + constant_bytes + input_bytes;
    index_bytes = (size_t)batch->nindices * sizeof(*batch->indices);
    xb = &batch->xb;
    if (s_vk.vsh_verify.enabled)
        s_vk.vsh_verify.valid = 0;
    combiner = xb->rc;
    if (!combiner) {
        gpu_combiner_default(xb->tex_valid[0], &default_combiner);
        combiner = &default_combiner;
    }

    draw_start = vulkan_perf_begin();
    perf_start = draw_start;
    adapt_surface(input);
    slot = begin_commands();
    surface = get_surface(input, slot);
    depth = get_depth(xb->state, surface, slot);
    if (!pipeline_key(xb->state, surface->image.format,
                      depth ? depth->image.format : VK_FORMAT_UNDEFINED,
                      0, 0, &key)) {
        finish_commands(slot);
        return 0;
    }
    key.vsh_shader = 1;
    key.vertex_program = find_vertex_program(batch);
    if (!xb->cull)
        key.cull_mode = VK_CULL_MODE_NONE;
    if (key.cull_mode == VK_CULL_MODE_FRONT_AND_BACK) {
        finish_commands(slot);
        return 1;
    }
    vulkan_perf_finish(perf_start, &s_vk.perf.setup_ticks);

    perf_start = vulkan_perf_begin();
    data = slot_upload(slot, data_bytes, program_data_alignment());
    memcpy(data.mapped, batch->program, program_bytes);
    memcpy((uint8_t *)data.mapped + program_bytes,
           batch->consts, constant_bytes);
    if (input_bytes)
        memcpy((uint8_t *)data.mapped + program_bytes + constant_bytes,
               batch->inputs, input_bytes);
    indices = slot_upload(slot, index_bytes, sizeof(*batch->indices));
    memcpy(indices.mapped, batch->indices, index_bytes);
    constant_buffer = slot_upload(
        slot, sizeof(VulkanExtendedConstants),
        s_vk.properties.limits.minUniformBufferOffsetAlignment);
    constants = constant_buffer.mapped;
    fill_fixed_state(&state, input, xb, combiner);
    fill_extended_constants(constants, surface, xb, combiner, &state);
    window = slot_upload(
        slot, sizeof(VulkanWindowClipConstants),
        s_vk.properties.limits.minUniformBufferOffsetAlignment);
    fill_window_clip_constants(window.mapped, input, surface);
    constants->vsh_data[0] = 0;
    constants->vsh_data[1] = (uint32_t)program_bytes;
    constants->vsh_data[2] =
        (uint32_t)(program_bytes + constant_bytes);
    constants->vsh_data[3] = batch->ninputs;
    constants->vsh_state[0] = batch->ninstr;
    constants->vsh_state[1] = batch->input_mask;
    constants->vsh_state[2] = batch->fog_enable;
    constants->vsh_state[3] = batch->fog_mode;
    constants->vsh_info[0] = batch->aa[0];
    constants->vsh_info[1] = batch->aa[1];
    constants->vsh_info[2] = xb->near_clip ? 1.0f : 0.0f;
    constants->vsh_info[3] = xb->near_z;
    constants->vsh_fog[0] = batch->fog_param[0];
    constants->vsh_fog[1] = batch->fog_param[1];
    constants->vsh_verify[0] = batch->nverts;
    if (s_vk.vsh_verify.enabled) {
        VulkanVshVerification *verification = &s_vk.vsh_verify;
        if (data_bytes > verification->data_capacity) {
            uint8_t *replacement = realloc(verification->data, data_bytes);
            if (!replacement) {
                verification->valid = 0;
                fprintf(stderr, "[VSH-VERIFY] cannot retain %zu bytes for"
                                " Vulkan verification\n", data_bytes);
            } else {
                verification->data = replacement;
                verification->data_capacity = data_bytes;
            }
        }
        if (data_bytes <= verification->data_capacity) {
            memcpy(verification->data, data.mapped, data_bytes);
            verification->data_size = data_bytes;
            verification->constants = *constants;
            verification->nverts = batch->nverts;
            verification->vertex_program = key.vertex_program;
            verification->valid = 1;
        }
    }
    if (perf_start)
        s_vk.perf.vertex_bytes += data_bytes + index_bytes;
    vulkan_perf_finish(perf_start, &s_vk.perf.vertex_ticks);

    perf_start = vulkan_perf_begin();
    for (stage = 0; stage < 4; ++stage) {
        uint32_t mode = (combiner->stage_program >> (stage * 5)) & 0x1Fu;
        uint32_t shadow;
        int cube = mode == 3 && xb->tex_cube[stage];
        texture_views[stage] = s_vk.white.view;
        cube_views[stage] = s_vk.white_cube.view;
        samplers[stage] = s_vk.white_sampler;
        if (!xb->tex_valid[stage] || mode < 1 || mode > 3)
            continue;
        texture_calls++;
        shadow = prepare_shadow_map(slot, xb, mode, stage, constants,
                                    &texture_views[stage]);
        if (shadow) {
            state.textures |= shadow;
            continue;
        }
        if (!prepare_texture(
                slot, surface, &xb->tex[stage], cube, stage,
                cube ? &cube_views[stage] : &texture_views[stage],
                &samplers[stage])) {
            if (store_overlapped_surface(slot))
                return vulkan_xdraw_vsh(input, batch);
            continue;
        }
        constants->texture_info[stage][0] =
            1.0f / xb->tex[stage].width;
        constants->texture_info[stage][1] =
            1.0f / xb->tex[stage].height;
        state.textures |= (1u | (xb->tex_normalized[stage] ? 2u : 0u) |
                           (cube ? 4u : 0u)) << (stage * 3);
    }
    constants->draw_state[1] = state.textures;
    if (perf_start)
        s_vk.perf.texture_calls += texture_calls;
    vulkan_perf_finish(perf_start, &s_vk.perf.texture_ticks);
    perf_start = vulkan_perf_begin();
    pipeline = get_draw_pipeline(&key, &state);
    vulkan_perf_finish(perf_start, &s_vk.perf.setup_ticks);

    perf_start = vulkan_perf_begin();
    descriptors = create_extended_descriptor_set(
        slot, texture_views, cube_views, samplers,
        constant_buffer.buffer, constant_buffer.offset,
        window.buffer, window.offset,
        data.buffer, data.offset, data_bytes);
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.descriptor_ticks,
        &s_vk.perf.descriptor_calls);
    unpack_color(xb->state->blend_color, blend);

    perf_start = vulkan_perf_begin();
    census_draw(input, xb->state, batch, DRAW_CENSUS_SOLID, batch->nindices);
    count_zpass = prepare_zpass_query(slot);
    begin_rendering(slot->command, surface, depth);
    start_zpass_query(slot, count_zpass);
    set_viewport_scissor(slot->command, surface, input, NULL);
    s_vk.fn.CmdBindPipeline(slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline);
    s_vk.fn.CmdBindIndexBuffer(slot->command, indices.buffer,
                               indices.offset, VK_INDEX_TYPE_UINT32);
    s_vk.fn.CmdBindDescriptorSets(
        slot->command, VK_PIPELINE_BIND_POINT_GRAPHICS,
        s_vk.pipeline_layout, 0, 1, &descriptors, 0, NULL);
    s_vk.fn.CmdSetBlendConstants(slot->command, blend);
    set_polygon_slope(slot->command, surface);
    s_vk.fn.CmdDrawIndexed(
        slot->command, batch->nindices, 1, 0, 0, 0);
    end_zpass_query(slot, input, surface, count_zpass);
    s_vk.fn.CmdEndRendering(slot->command);
    finish_commands(slot);
    vulkan_perf_finish(perf_start, &s_vk.perf.command_ticks);
    surface_drawn(surface);
    if (depth && key.depth_test && key.depth_write)
        depth_drawn(depth, 0);
    s_vk.draws++;
    vulkan_perf_finish_call(
        draw_start, &s_vk.perf.draw_ticks, &s_vk.perf.draw_calls);
    return 1;
}

static int vulkan_vsh_readback(Nv2aXVsOut *out, uint32_t nverts)
{
    VulkanVshVerification *verification = &s_vk.vsh_verify;
    VulkanCommandSlot *slot;
    VulkanUpload data;
    VulkanUpload constants;
    VulkanUpload output;
    VkDescriptorSet descriptors;
    VkBufferMemoryBarrier barrier = {
        VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER
    };
    size_t output_bytes;
    uint32_t i;

    if (!out || !verification->valid ||
        nverts != verification->nverts || !nverts ||
        nverts > SIZE_MAX / sizeof(*out))
        return 0;
    output_bytes = (size_t)nverts * sizeof(*out);
    slot = begin_commands();
    data = slot_upload(slot, verification->data_size, program_data_alignment());
    memcpy(data.mapped, verification->data, verification->data_size);
    constants = slot_upload(
        slot, sizeof(verification->constants),
        s_vk.properties.limits.minUniformBufferOffsetAlignment);
    memcpy(constants.mapped, &verification->constants,
           sizeof(verification->constants));
    output = slot_upload(
        slot, output_bytes,
        s_vk.properties.limits.minStorageBufferOffsetAlignment);
    descriptors = create_vsh_verify_descriptor_set(
        slot, &constants, &data, verification->data_size,
        &output, output_bytes);
    s_vk.fn.CmdBindPipeline(
        slot->command, VK_PIPELINE_BIND_POINT_COMPUTE,
        get_verify_pipeline(verification->vertex_program));
    s_vk.fn.CmdBindDescriptorSets(
        slot->command, VK_PIPELINE_BIND_POINT_COMPUTE,
        s_vk.pipeline_layout, 0, 1, &descriptors, 0, NULL);
    s_vk.fn.CmdDispatch(slot->command, (nverts + 63u) / 64u, 1, 1);
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = output.buffer;
    barrier.offset = output.offset;
    barrier.size = output_bytes;
    s_vk.fn.CmdPipelineBarrier(
        slot->command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_HOST_BIT, 0, 0, NULL, 1, &barrier, 0, NULL);
    finish_commands(slot);
    if (slot->recording)
        submit_commands(slot, 1);
    else if (slot->submitted)
        wait_slot(slot);
    memcpy(out, output.mapped, output_bytes);
    for (i = 0; i < nverts; ++i) {
        float *position = out[i].pos;
        float w = position[3];
        if (w != 0.0f) {
            float depth = position[2] / w;
            position[0] = (position[0] / w + 1.0f) * 0.5f *
                          verification->constants.surface[0];
            position[1] = (1.0f - position[1] / w) * 0.5f *
                          verification->constants.surface[1];
            position[2] = verification->constants.depth[1] != 0.0f
                        ? depth / verification->constants.depth[1] +
                          verification->constants.depth[0]
                        : depth;
        }
    }
    return 1;
}

static void drain_zpass_queries(void)
{
    flush_recording();
    wait_for_submission(s_vk.last_submission_serial);
}

static void prune_zpass_results(void)
{
    uint64_t keep = s_vk.zpass_report_head != s_vk.zpass_report_tail
                  ? s_vk.zpass_reports[
                        s_vk.zpass_report_head %
                        VULKAN_MAX_VISIBILITY_REPORTS].first_query
                  : s_vk.zpass_report_query_start;
    uint64_t available = s_vk.zpass_result_base +
                         s_vk.zpass_result_count;
    size_t remove;
    if (keep <= s_vk.zpass_result_base)
        return;
    if (keep > available)
        keep = available;
    remove = (size_t)(keep - s_vk.zpass_result_base);
    if (remove < s_vk.zpass_result_count)
        memmove(s_vk.zpass_results, s_vk.zpass_results + remove,
                (s_vk.zpass_result_count - remove) *
                sizeof *s_vk.zpass_results);
    s_vk.zpass_result_count -= remove;
    s_vk.zpass_result_base = keep;
}

static uint64_t zpass_result_sum(uint64_t first, uint64_t target)
{
    uint64_t total = 0;
    size_t begin;
    size_t end;
    size_t i;
    if (first > target || first < s_vk.zpass_result_base ||
        target - s_vk.zpass_result_base > s_vk.zpass_result_count) {
        fprintf(stderr, "[GPU-Vulkan] invalid visibility result range"
                        " [%llu, %llu) at base %llu with %zu results\n",
                (unsigned long long)first,
                (unsigned long long)target,
                (unsigned long long)s_vk.zpass_result_base,
                s_vk.zpass_result_count);
        abort();
    }
    begin = (size_t)(first - s_vk.zpass_result_base);
    end = (size_t)(target - s_vk.zpass_result_base);
    for (i = begin; i < end; ++i) {
        if (s_vk.zpass_results[i] > UINT64_MAX - total)
            return UINT64_MAX;
        total += s_vk.zpass_results[i];
    }
    return total;
}

static void complete_zpass_reports(void)
{
    uint64_t perf_start = vulkan_perf_begin();
    poll_submissions();
    while (s_vk.zpass_report_head != s_vk.zpass_report_tail) {
        VulkanVisibilityReport *report =
            &s_vk.zpass_reports[
                s_vk.zpass_report_head % VULKAN_MAX_VISIBILITY_REPORTS];
        uint64_t available = s_vk.zpass_result_base +
                             s_vk.zpass_result_count;
        uint64_t count;
        uint32_t guest_count;
        uint8_t *destination;
        if (!report->submission_assigned ||
            report->submission_target > s_vk.completed_submission_serial ||
            report->query_target > available)
            break;
        count = zpass_result_sum(report->first_query,
                                 report->query_target);
        if (report->reset)
            s_vk.zpass_report_running = 0;
        if (count > UINT64_MAX - s_vk.zpass_report_running)
            s_vk.zpass_report_running = UINT64_MAX;
        else
            s_vk.zpass_report_running += count;
        guest_count = s_vk.zpass_report_running > UINT32_MAX
                    ? UINT32_MAX : (uint32_t)s_vk.zpass_report_running;
        destination = GUEST(report->va);
        memcpy(destination, &report->stamp, sizeof report->stamp);
        memcpy(destination + 8, &guest_count, sizeof guest_count);
        memset(destination + 12, 0, 4);
        s_vk.zpass_report_head++;
        s_vk.zpass_reports_completed++;
        prune_zpass_results();
    }
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.report_complete_ticks,
        &s_vk.perf.report_complete_calls);
}

static int vulkan_zpass_report(uint32_t report_va, uint64_t stamp)
{
    VulkanVisibilityReport *report;
    uint64_t perf_start;
    if (!s_vk.zpass_async)
        return 0;
    perf_start = vulkan_perf_begin();
    claim_device_thread();
    s_vk.zpass_reads++;
    complete_zpass_reports();
    while (s_vk.zpass_report_tail - s_vk.zpass_report_head ==
           VULKAN_MAX_VISIBILITY_REPORTS) {
        VulkanVisibilityReport *oldest =
            &s_vk.zpass_reports[
                s_vk.zpass_report_head % VULKAN_MAX_VISIBILITY_REPORTS];
        if (!oldest->submission_assigned)
            flush_recording();
        if (oldest->submission_assigned)
            wait_for_submission(oldest->submission_target);
        complete_zpass_reports();
    }
    report = &s_vk.zpass_reports[
        s_vk.zpass_report_tail % VULKAN_MAX_VISIBILITY_REPORTS];
    report->va = report_va;
    report->stamp = stamp;
    report->first_query = s_vk.zpass_report_query_start;
    report->query_target = s_vk.zpass_queries;
    report->queued_ms = monotonic_ms();
    if (s_vk.recording_slot) {
        report->submission_target = 0;
        report->submission_assigned = 0;
    } else {
        report->submission_target = s_vk.last_submission_serial;
        report->submission_assigned = 1;
    }
    report->reset = s_vk.zpass_report_reset_next;
    s_vk.zpass_report_query_start = report->query_target;
    s_vk.zpass_report_reset_next = 0;
    s_vk.zpass_report_tail++;
    complete_zpass_reports();
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.report_ticks,
        &s_vk.perf.report_calls);
    return 1;
}

static void vulkan_poll(void)
{
    LONG owner;
    VulkanVisibilityReport *report;
    uint64_t perf_start;
    double age_ms;
    if (!s_vk.zpass_async)
        return;
    owner = InterlockedCompareExchange(&s_vk.device_thread, 0, 0);
    if (!owner || (DWORD)owner != GetCurrentThreadId())
        return;
    if (s_vk.zpass_report_head != s_vk.zpass_report_tail) {
        report = &s_vk.zpass_reports[
            s_vk.zpass_report_head % VULKAN_MAX_VISIBILITY_REPORTS];
        if (!report->submission_assigned) {
            age_ms = monotonic_ms() - report->queued_ms;
            if (age_ms < VULKAN_ZPASS_FLUSH_DELAY_MS) {
                s_vk.zpass_report_polls_deferred++;
                if (g_bruteforce_perf_counters_enabled)
                    s_vk.perf.report_deferred_calls++;
                return;
            }
        }
    }
    perf_start = vulkan_perf_begin();
    if (s_vk.zpass_report_head != s_vk.zpass_report_tail) {
        report = &s_vk.zpass_reports[
            s_vk.zpass_report_head % VULKAN_MAX_VISIBILITY_REPORTS];
        if (!report->submission_assigned)
            flush_recording();
    }
    complete_zpass_reports();
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.report_poll_ticks,
        &s_vk.perf.report_poll_calls);
}

static void vulkan_zpass(int op)
{
    claim_device_thread();
    if (op == NV2A_ZPASS_BEGIN) {
        s_vk.zpass_enabled = 1;
    } else if (op == NV2A_ZPASS_END) {
        s_vk.zpass_enabled = 0;
    } else if (op == NV2A_ZPASS_CLEAR) {
        if (s_vk.zpass_async) {
            s_vk.zpass_report_query_start = s_vk.zpass_queries;
            s_vk.zpass_report_reset_next = 1;
            prune_zpass_results();
        } else {
            drain_zpass_queries();
            s_vk.zpass_total = 0;
        }
    } else {
        fprintf(stderr, "[GPU-Vulkan] invalid visibility operation %d\n", op);
        abort();
    }
}

static uint32_t vulkan_zpass_count(void)
{
    claim_device_thread();
    drain_zpass_queries();
    s_vk.zpass_reads++;
    return s_vk.zpass_total > UINT32_MAX ? UINT32_MAX
                                         : (uint32_t)s_vk.zpass_total;
}

/* With `store`, the bytes guest memory would receive go there instead, and the
 * surface and guest memory stay as they are. */
static int vulkan_readback_internal(uint32_t color_va, int publish_source,
                                    uint8_t *store)
{
    VulkanSurface *surface = find_surface(color_va);
    VulkanCommandSlot *slot;
    VulkanBuffer *readback;
    BruteforceVulkanPresentSource *present_source = NULL;
    VkBufferImageCopy copy;
    size_t row;
    size_t guest_row;
    size_t bytes;
    uint16_t *converted = NULL;
    uint32_t y;
    uint64_t perf_start;
    GuestSpanIdentity identity;
    int sync_result;

    if (!surface)
        return 0;
    perf_start = vulkan_perf_begin();
    sync_result = store ? 1 : sync_surface_guest(surface, NULL, 1, 0);
    if (!sync_result)
        return 0;
    if (publish_source && s_vk.present_registered) {
        if (surface->guest_pending_upload)
            s_vk.present_sources_suppressed++;
        else
            present_source = bruteforce_vulkan_present_begin_source(
                surface->pw, surface->ph,
                bruteforce_vulkan_present_next_frame_id());
    }
    if (!surface->gpu_dirty && !store) {
        if (present_source) {
            slot = begin_commands();
            image_barrier(slot->command, &surface->image,
                          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                          VK_ACCESS_TRANSFER_READ_BIT);
            bruteforce_vulkan_present_record_source(
                present_source, slot->command, surface->image.image);
            image_barrier(slot->command, &surface->image,
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_TRANSFER_READ_BIT,
                          VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
            slot->operation_count++;
            submit_commands(slot, 1);
            bruteforce_vulkan_present_finish_source(present_source);
        } else {
            flush_recording();
            wait_for_submission(s_vk.last_submission_serial);
        }
        vulkan_perf_finish_call(
            perf_start, &s_vk.perf.readback_ticks,
            &s_vk.perf.readback_calls);
        return 1;
    }
    row = (size_t)surface->layout.width * sizeof(uint32_t);
    guest_row = (size_t)surface->layout.width * surface->layout.bytes_per_pixel;
    if (surface->layout.height > SIZE_MAX / row)
        runtime_failure("sizing surface readback", VK_ERROR_OUT_OF_HOST_MEMORY);
    bytes = row * surface->layout.height;
    slot = begin_commands();
    readback = slot_readback(slot, bytes);
    memset(&copy, 0, sizeof copy);
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = 1;
    copy.imageExtent.width = surface->layout.width;
    copy.imageExtent.height = surface->layout.height;
    copy.imageExtent.depth = 1;
    if (surface_scaled(surface)) {
        VkImageLayout old_layout = surface->image.layout;
        /*
         * Guest memory receives the logical picture: box-downsample (or
         * bilinear-upsample) the physical target into the logical image.
         * The physical target remains authoritative for later GPU work.
         */
        ensure_surface_logical(surface);
        image_barrier(slot->command, &surface->image,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      image_layout_stage(old_layout),
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                      image_layout_access(old_layout),
                      VK_ACCESS_SHADER_READ_BIT);
        record_scale_blit(slot, &surface->image, surface->pw, surface->ph,
                          &surface->logical,
                          surface->layout.width, surface->layout.height);
        image_barrier(slot->command, &surface->logical,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_ACCESS_TRANSFER_READ_BIT);
        s_vk.fn.CmdCopyImageToBuffer(slot->command, surface->logical.image,
                                     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                     readback->buffer, 1, &copy);
        image_barrier(slot->command, &surface->image,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_SHADER_READ_BIT,
                      VK_ACCESS_TRANSFER_READ_BIT);
    } else {
        image_barrier(slot->command, &surface->image,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_ACCESS_TRANSFER_READ_BIT);
        s_vk.fn.CmdCopyImageToBuffer(slot->command, surface->image.image,
                                     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                     readback->buffer, 1, &copy);
    }
    if (present_source)
        bruteforce_vulkan_present_record_source(
            present_source, slot->command, surface->image.image);
    image_barrier(slot->command, &surface->image,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_ACCESS_TRANSFER_READ_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    make_readback_visible(slot->command, readback);
    slot->operation_count++;
    submit_commands(slot, 1);
    if (present_source)
        bruteforce_vulkan_present_finish_source(present_source);
    if (!store &&
        !readable_guest_range(color_va, surface->layout.span_bytes, 1)) {
        fprintf(stderr, "[GPU-Vulkan] guest color surface %08X is not writable\n", color_va);
        abort();
    }
    if (surface->layout.bytes_per_pixel == 2) {
        converted = malloc(guest_row);
        if (!converted)
            runtime_failure("allocating RGB565 readback conversion",
                            VK_ERROR_OUT_OF_HOST_MEMORY);
    }
    for (y = 0; y < surface->layout.height; ++y) {
        const uint8_t *source = (const uint8_t *)readback->mapped + (size_t)y * row;
        const void *write_source = source;
        uint32_t x;
        if (converted) {
            const uint32_t *pixels = (const uint32_t *)source;
            for (x = 0; x < surface->layout.width; ++x) {
                uint32_t pixel = pixels[x];
                converted[x] = (uint16_t)(((pixel >> 8) & 0xF800u) |
                                          ((pixel >> 5) & 0x07E0u) |
                                          ((pixel >> 3) & 0x001Fu));
            }
            write_source = converted;
        }
        if (store) {
            memcpy(store + (size_t)y * surface->layout.pitch, write_source,
                   guest_row);
        } else if (!guarded_guest_write(
                GUEST(color_va) + (size_t)y * surface->layout.pitch,
                write_source, guest_row)) {
            free(converted);
            fprintf(stderr, "[GPU-Vulkan] guest color write for %08X failed\n", color_va);
            abort();
        }
    }
    free(converted);
    if (!store) {
        if (!snapshot_surface_guest(surface, &identity))
            return 0;
        remember_surface_guest(surface, &identity);
        surface->guest_pending_upload = 0;
        surface->gpu_dirty = 0;
    }
    s_vk.readbacks++;
    if (perf_start)
        s_vk.perf.readback_bytes += surface->layout.span_bytes;
    vulkan_perf_finish_call(
        perf_start, &s_vk.perf.readback_ticks,
        &s_vk.perf.readback_calls);
    return 1;
}

static int vulkan_readback(uint32_t color_va)
{
    return vulkan_readback_internal(color_va, 0, NULL);
}

static int physical_size_for(float scale, uint32_t width, uint32_t height,
                             uint32_t aa_sx, uint32_t aa_sy,
                             uint32_t *pw, uint32_t *ph)
{
    return gpu_scale_surface_size_for(scale, width, height, aa_sx, aa_sy,
                                      pw, ph) &&
           *pw <= s_vk.properties.limits.maxImageDimension2D &&
           *ph <= s_vk.properties.limits.maxImageDimension2D;
}

/*
 * Commit a native-mode output picture. A scale change prepares every
 * replacement image first; allocation failure discards the candidates and
 * keeps the prior scale, epoch and resources. After the commit, color
 * surfaces are resampled from their old physical images (they are
 * GPU-authoritative, so guest memory may be stale) and depth/stencil
 * surfaces are recreated cleared, as D3D11 does. The migration submission
 * is waited on before any old image is destroyed.
 */
static int apply_native_output(uint32_t width, uint32_t height)
{
    GpuScaleUpdate update;
    VulkanImage colors[VULKAN_MAX_SURFACES];
    VulkanImage depths[VULKAN_MAX_DEPTHS];
    uint32_t color_w[VULKAN_MAX_SURFACES], color_h[VULKAN_MAX_SURFACES];
    uint32_t depth_w[VULKAN_MAX_DEPTHS], depth_h[VULKAN_MAX_DEPTHS];
    unsigned recreated_colors = 0, recreated_depths = 0;
    VulkanCommandSlot *slot;
    VkClearDepthStencilValue clear = { 1.0f, 0 };
    VkImageSubresourceRange range;
    unsigned i;

    claim_device_thread();
    if (!gpu_scale_prepare_output(width, height, &update))
        return 0;
    if (!update.changed)
        return 1;
    memset(colors, 0, sizeof colors);
    memset(depths, 0, sizeof depths);
    if (update.scale_changed) {
        for (i = 0; i < s_vk.surface_count; ++i) {
            VulkanSurface *surface = &s_vk.surfaces[i];
            if (!physical_size_for(update.scale, surface->layout.width,
                                   surface->layout.height, surface->aa_sx,
                                   surface->aa_sy, &color_w[i], &color_h[i]))
                goto failed;
            if (color_w[i] == surface->pw && color_h[i] == surface->ph)
                continue;
            if (test_failure("native-color") ||
                !create_image(color_w[i], color_h[i], surface->image.format,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                              VK_IMAGE_USAGE_SAMPLED_BIT,
                              VK_IMAGE_ASPECT_COLOR_BIT, &colors[i]))
                goto failed;
            recreated_colors++;
        }
        for (i = 0; i < s_vk.depth_count; ++i) {
            VulkanDepth *depth = &s_vk.depths[i];
            if (!physical_size_for(update.scale, depth->logical_width,
                                   depth->logical_height, depth->aa_sx,
                                   depth->aa_sy, &depth_w[i], &depth_h[i]))
                goto failed;
            if (depth_w[i] == depth->width && depth_h[i] == depth->height)
                continue;
            if (test_failure("native-depth") ||
                !create_depth_image(depth_w[i], depth_h[i], depth->image.format,
                                    depth->image.aspect, &depths[i]))
                goto failed;
            recreated_depths++;
        }
    }
    if (!gpu_scale_commit_output(&update))
        goto failed;
    if (!recreated_colors && !recreated_depths)
        return 1;

    slot = begin_commands();
    for (i = 0; i < s_vk.surface_count; ++i) {
        VulkanSurface *surface = &s_vk.surfaces[i];
        VkImageLayout old_layout = surface->image.layout;
        if (!colors[i].image || old_layout == VK_IMAGE_LAYOUT_UNDEFINED)
            continue;
        image_barrier(slot->command, &surface->image,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      image_layout_stage(old_layout),
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                      image_layout_access(old_layout),
                      VK_ACCESS_SHADER_READ_BIT);
        record_scale_blit(slot, &surface->image, surface->pw, surface->ph,
                          &colors[i], color_w[i], color_h[i]);
    }
    memset(&range, 0, sizeof range);
    range.levelCount = 1;
    range.layerCount = 1;
    for (i = 0; i < s_vk.depth_count; ++i) {
        if (!depths[i].image)
            continue;
        range.aspectMask = depths[i].aspect;
        image_barrier(slot->command, &depths[i],
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      0, VK_ACCESS_TRANSFER_WRITE_BIT);
        s_vk.fn.CmdClearDepthStencilImage(slot->command, depths[i].image,
                                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                          &clear, 1, &range);
        image_barrier(slot->command, &depths[i],
                      VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                      VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    }
    slot->operation_count++;
    /* The fence follows queue order: every earlier use of an old image is done. */
    submit_commands(slot, 1);
    for (i = 0; i < s_vk.surface_count; ++i) {
        VulkanSurface *surface = &s_vk.surfaces[i];
        if (!colors[i].image)
            continue;
        destroy_image(&surface->image);
        destroy_image(&surface->sample_copy);
        surface->image = colors[i];
        surface->pw = color_w[i];
        surface->ph = color_h[i];
    }
    for (i = 0; i < s_vk.depth_count; ++i) {
        VulkanDepth *depth = &s_vk.depths[i];
        if (!depths[i].image)
            continue;
        destroy_image(&depth->image);
        destroy_image(&depth->packed);
        depth->drawn_serial = 0;
        depth->image = depths[i];
        depth->width = depth_w[i];
        depth->height = depth_h[i];
    }
    s_vk.scale_migrations++;
    fprintf(stderr, "[GPU-SCALE] Vulkan migrated %u color surface(s) at"
                    " epoch %u", recreated_colors, update.epoch);
    if (recreated_depths)
        fprintf(stderr, "; %u resized depth/stencil surface(s) were cleared"
                        " and require guest reinitialization (depth/stencil"
                        " migration is not implemented)", recreated_depths);
    fputc('\n', stderr);
    return 1;

failed:
    for (i = 0; i < VULKAN_MAX_SURFACES; ++i)
        destroy_image(&colors[i]);
    for (i = 0; i < VULKAN_MAX_DEPTHS; ++i)
        destroy_image(&depths[i]);
    fprintf(stderr, "[GPU-SCALE] output picture %ux%u not committed;"
                    " retaining scale %.3f, epoch %u and prior Vulkan"
                    " resources\n",
            width, height, gpu_scale_value(), gpu_scale_epoch());
    return 0;
}

/* Native mode follows the fitted 4:3 picture of the host presentation provider,
 * and the upscaling LOD bias follows it at any requested scale. */
static void update_native_output(void)
{
    uint32_t width;
    uint32_t height;
    if (!gpu_scale_requested() || !s_vk.present_registered ||
        recomp_present_provider_output_size(&width, &height) != 1)
        return;
    if (gpu_scale_update_due())
        apply_native_output(width, height);
    update_mip_bias(height);
}

static int vulkan_flip_readback(uint32_t color_va)
{
    int tracked;
    int result;
    gpu_scale_step();
    update_native_output();
    tracked = find_surface(color_va) != NULL;
    result = vulkan_readback_internal(color_va, 1, NULL);
    if (tracked && !result) {
        fprintf(stderr, "[GPU-Vulkan] cannot make tracked color surface %08X guest-visible;"
                        " stopping before presentation\n", color_va);
        abort();
    }
    return result;
}

static void report_vulkan_perf(double interval_ms)
{
    VulkanPerfStats *perf = &s_vk.perf;
    fprintf(stderr,
            "[PERF-VULKAN] interval_ms=%.3f draws=%llu draw_ms=%.3f"
            " setup_ms=%.3f vertex_bytes=%llu vertex_ms=%.3f"
            " texture_calls=%llu texture_ms=%.3f"
            " snapshots=%llu snapshot_bytes=%llu snapshot_ms=%.3f"
            " lookups=%llu lookup_ms=%.3f"
            " exact_checks=%llu exact_bytes=%llu exact_ms=%.3f"
            " uploads=%llu upload_ms=%.3f"
            " descriptors=%llu descriptor_ms=%.3f command_ms=%.3f"
            " readbacks=%llu readback_bytes=%llu readback_ms=%.3f"
            " waits=%llu wait_ms=%.3f"
            " reports=%llu report_ms=%.3f"
            " report_polls=%llu report_poll_ms=%.3f"
            " report_deferred=%llu"
            " report_completes=%llu report_complete_ms=%.3f"
            " fence_polls=%llu fence_poll_ms=%.3f\n",
            interval_ms,
            (unsigned long long)perf->draw_calls,
            bruteforce_perf_ticks_ms(perf->draw_ticks),
            bruteforce_perf_ticks_ms(perf->setup_ticks),
            (unsigned long long)perf->vertex_bytes,
            bruteforce_perf_ticks_ms(perf->vertex_ticks),
            (unsigned long long)perf->texture_calls,
            bruteforce_perf_ticks_ms(perf->texture_ticks),
            (unsigned long long)perf->snapshot_calls,
            (unsigned long long)perf->snapshot_bytes,
            bruteforce_perf_ticks_ms(perf->snapshot_ticks),
            (unsigned long long)perf->lookup_calls,
            bruteforce_perf_ticks_ms(perf->lookup_ticks),
            (unsigned long long)perf->exact_checks,
            (unsigned long long)perf->exact_bytes,
            bruteforce_perf_ticks_ms(perf->exact_ticks),
            (unsigned long long)perf->upload_calls,
            bruteforce_perf_ticks_ms(perf->upload_ticks),
            (unsigned long long)perf->descriptor_calls,
            bruteforce_perf_ticks_ms(perf->descriptor_ticks),
            bruteforce_perf_ticks_ms(perf->command_ticks),
            (unsigned long long)perf->readback_calls,
            (unsigned long long)perf->readback_bytes,
            bruteforce_perf_ticks_ms(perf->readback_ticks),
            (unsigned long long)perf->wait_calls,
            bruteforce_perf_ticks_ms(perf->wait_ticks),
            (unsigned long long)perf->report_calls,
            bruteforce_perf_ticks_ms(perf->report_ticks),
            (unsigned long long)perf->report_poll_calls,
            bruteforce_perf_ticks_ms(perf->report_poll_ticks),
            (unsigned long long)perf->report_deferred_calls,
            (unsigned long long)perf->report_complete_calls,
            bruteforce_perf_ticks_ms(perf->report_complete_ticks),
            (unsigned long long)perf->fence_poll_calls,
            bruteforce_perf_ticks_ms(perf->fence_poll_ticks));
    memset(perf, 0, sizeof *perf);
}

static void vulkan_flip(void)
{
    double now;
    double interval_ms;
    uint64_t interval_flips;

    s_vk.flips++;
    if (!s_vk.diagnostic_last_ms) {
        s_vk.diagnostic_last_ms = monotonic_ms();
        s_vk.diagnostic_last_flip = 0;
    }
    if ((s_vk.flips % 300) == 0) {
        now = monotonic_ms();
        interval_ms = now - s_vk.diagnostic_last_ms;
        interval_flips = s_vk.flips - s_vk.diagnostic_last_flip;
        fprintf(stderr, "[GPU-Vulkan] %llu flips, %llu draws, %llu clears,"
                        " %llu readbacks, %llu guest uploads,"
                        " %llu guest preserves, %llu guest conflicts,"
                        " %llu native sources suppressed,"
                        " %u surfaces, %u pipelines, %u textures,"
                        " %llu cache hits, %llu lookup probes, %llu uploads,"
                        " %llu mip uploads,"
                        " %llu visibility queries, %llu visibility reads,"
                        " %llu async reports, %llu pending,"
                        " %llu deferred report polls,"
                        " %llu submissions, %llu fence waits, max batch %llu,"
                        " %llu upload buffers, %llu descriptor pools,"
                        " %u samplers, %llu depth conversions,"
                        " %llu scale resolves,"
                        " %llu scale migrations, epoch %u,"
                        " interval %llu flips in %.3f ms"
                        " (%.3f flips/s)\n",
                (unsigned long long)s_vk.flips,
                (unsigned long long)s_vk.draws,
                (unsigned long long)s_vk.clears,
                (unsigned long long)s_vk.readbacks,
                (unsigned long long)s_vk.guest_surface_uploads,
                (unsigned long long)s_vk.guest_surface_preserves,
                (unsigned long long)s_vk.guest_surface_conflicts,
                (unsigned long long)s_vk.present_sources_suppressed,
                s_vk.surface_count, s_vk.pipeline_count, s_vk.texture_count,
                (unsigned long long)s_vk.texture_hits,
                (unsigned long long)s_vk.texture_lookup_probes,
                (unsigned long long)s_vk.texture_uploads,
                (unsigned long long)s_vk.texture_mip_uploads,
                (unsigned long long)s_vk.zpass_queries,
                (unsigned long long)s_vk.zpass_reads,
                (unsigned long long)s_vk.zpass_reports_completed,
                (unsigned long long)(s_vk.zpass_report_tail -
                                     s_vk.zpass_report_head),
                (unsigned long long)s_vk.zpass_report_polls_deferred,
                (unsigned long long)s_vk.submissions,
                (unsigned long long)s_vk.submission_waits,
                (unsigned long long)s_vk.max_batch_operations,
                (unsigned long long)s_vk.upload_buffer_creates,
                (unsigned long long)s_vk.descriptor_pool_creates,
                s_vk.sampler_count,
                (unsigned long long)s_vk.depth_conversions,
                (unsigned long long)s_vk.scale_resolves,
                (unsigned long long)s_vk.scale_migrations,
                gpu_scale_epoch(),
                (unsigned long long)interval_flips,
                interval_ms,
                interval_ms > 0.0
                    ? (double)interval_flips * 1000.0 / interval_ms : 0.0);
        if (g_bruteforce_perf_counters_enabled)
            report_vulkan_perf(interval_ms);
        s_vk.diagnostic_last_ms = now;
        s_vk.diagnostic_last_flip = s_vk.flips;
    }
    gpu_frame_time_flip();
    draw_census_flip();
    gpu_frame_limit_flip();
}

static const Nv2aBackend s_backend = {
    vulkan_clear,
    vulkan_draw,
    vulkan_flip,
};

static const Nv2aBackendExt s_backend_ext = {
    vulkan_xdraw,
    vulkan_xdraw_vsh,
    vulkan_vsh_readback,
    NULL,
    vulkan_flip_readback,
    vulkan_zpass,
    vulkan_zpass_count,
    vulkan_zpass_report,
    vulkan_poll,
    NV2A_BACKEND_CAP_WINDOW_CLIP,
};

static void query_float_controls(void)
{
    VkPhysicalDeviceFloatControlsProperties controls = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT_CONTROLS_PROPERTIES };
    VkPhysicalDeviceProperties2 properties = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
    properties.pNext = &controls;
    s_vk.fn.GetPhysicalDeviceProperties2(s_vk.physical_device, &properties);
    s_vk.keep_signed_zero = controls.shaderSignedZeroInfNanPreserveFloat32;
}

/* The Windows counters need the adapter's LUID. */
static void open_frame_time(void)
{
    VkPhysicalDeviceIDProperties id = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES };
    VkPhysicalDeviceProperties2 properties = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
    LUID luid;
    if (!gpu_frame_time_requested())
        return;
    properties.pNext = &id;
    s_vk.fn.GetPhysicalDeviceProperties2(s_vk.physical_device, &properties);
    if (!id.deviceLUIDValid) {
        fprintf(stderr, "[GPU-TIME] GPU time is unavailable: the Vulkan device"
                        " reports no adapter LUID\n");
        return;
    }
    memcpy(&luid, id.deviceLUID, sizeof luid);
    gpu_frame_time_open(luid.LowPart, luid.HighPart);
}

static void destroy_state(void)
{
    unsigned i;
    int idle = 0;
    gpu_frame_time_close();
    if (s_vk.present_registered) {
        if (!bruteforce_vulkan_present_unregister()) {
            fprintf(stderr, "[GPU-Vulkan] presentation provider is still active;"
                            " refusing to destroy its Vulkan device\n");
            abort();
        }
        s_vk.present_registered = 0;
    }
    if (s_vk.device && s_vk.fn.DeviceWaitIdle) {
        flush_recording();
        bruteforce_vulkan_present_queue_lock();
        idle = s_vk.fn.DeviceWaitIdle(s_vk.device) == VK_SUCCESS;
        bruteforce_vulkan_present_queue_unlock();
        if (idle && s_vk.last_submission_serial >
                    s_vk.completed_submission_serial)
            retire_through(s_vk.last_submission_serial);
        if (idle && s_vk.zpass_async)
            complete_zpass_reports();
    }
    draw_census_close();
    if (s_vk.device) {
        for (i = 0; i < VULKAN_COMMAND_SLOTS; ++i) {
            s_vk.slots[i].submitted = 0;
            destroy_slot(&s_vk.slots[i]);
        }
        for (i = 0; i < s_vk.texture_count; ++i)
            release_cached_texture(&s_vk.textures[i]);
        for (i = 0; i < s_vk.sampler_count; ++i)
            if (s_vk.samplers[i].sampler)
                s_vk.fn.DestroySampler(
                    s_vk.device, s_vk.samplers[i].sampler, NULL);
        for (i = 0; i < s_vk.pipeline_count; ++i)
            if (s_vk.pipelines[i].pipeline)
                s_vk.fn.DestroyPipeline(s_vk.device, s_vk.pipelines[i].pipeline, NULL);
        for (i = 0; i < s_vk.vertex_program_count; ++i) {
            VulkanVertexProgram *program = s_vk.vertex_programs[i];
            if (program->verify_pipeline)
                s_vk.fn.DestroyPipeline(
                    s_vk.device, program->verify_pipeline, NULL);
            if (program->module)
                s_vk.fn.DestroyShaderModule(s_vk.device, program->module, NULL);
            free(program);
        }
        if (s_vk.vsh_verify_pipeline)
            s_vk.fn.DestroyPipeline(
                s_vk.device, s_vk.vsh_verify_pipeline, NULL);
        for (i = 0; i < s_vk.surface_count; ++i) {
            destroy_image(&s_vk.surfaces[i].sample_copy);
            destroy_image(&s_vk.surfaces[i].logical);
        }
        for (i = 0; i < s_vk.surface_count; ++i) {
            destroy_image(&s_vk.surfaces[i].image);
            free(s_vk.surfaces[i].guest_shadow);
        }
        for (i = 0; i < s_vk.depth_count; ++i) {
            destroy_image(&s_vk.depths[i].image);
            destroy_image(&s_vk.depths[i].packed);
        }
        if (s_vk.white_sampler)
            s_vk.fn.DestroySampler(s_vk.device, s_vk.white_sampler, NULL);
        if (s_vk.resolve_sampler)
            s_vk.fn.DestroySampler(s_vk.device, s_vk.resolve_sampler, NULL);
        destroy_image(&s_vk.white_cube);
        destroy_image(&s_vk.white);
        if (s_vk.base_vs) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.base_vs, NULL);
        if (s_vk.base_ps) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.base_ps, NULL);
        if (s_vk.clear_vs) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.clear_vs, NULL);
        if (s_vk.clear_ps) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.clear_ps, NULL);
        if (s_vk.extended_vs) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.extended_vs, NULL);
        if (s_vk.extended_ps) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.extended_ps, NULL);
        if (s_vk.extended_fixed_ps)
            s_vk.fn.DestroyShaderModule(
                s_vk.device, s_vk.extended_fixed_ps, NULL);
        if (s_vk.vsh_vs) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.vsh_vs, NULL);
        if (s_vk.vsh_gs) s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.vsh_gs, NULL);
        if (s_vk.vsh_verify_cs)
            s_vk.fn.DestroyShaderModule(
                s_vk.device, s_vk.vsh_verify_cs, NULL);
        if (s_vk.resolve_vs)
            s_vk.fn.DestroyShaderModule(s_vk.device, s_vk.resolve_vs, NULL);
        if (s_vk.resolve_bilinear_ps)
            s_vk.fn.DestroyShaderModule(
                s_vk.device, s_vk.resolve_bilinear_ps, NULL);
        if (s_vk.resolve_box_ps)
            s_vk.fn.DestroyShaderModule(
                s_vk.device, s_vk.resolve_box_ps, NULL);
        if (s_vk.depth_color_ps)
            s_vk.fn.DestroyShaderModule(
                s_vk.device, s_vk.depth_color_ps, NULL);
        if (s_vk.pipeline_layout)
            s_vk.fn.DestroyPipelineLayout(s_vk.device, s_vk.pipeline_layout, NULL);
        if (s_vk.descriptor_layout)
            s_vk.fn.DestroyDescriptorSetLayout(s_vk.device, s_vk.descriptor_layout, NULL);
        if (s_vk.zpass_query_pool)
            s_vk.fn.DestroyQueryPool(s_vk.device, s_vk.zpass_query_pool, NULL);
        if (s_vk.census_query_pool)
            s_vk.fn.DestroyQueryPool(s_vk.device, s_vk.census_query_pool, NULL);
        for (i = 0; i < VULKAN_COMMAND_SLOTS; ++i)
            if (s_vk.slots[i].fence)
                s_vk.fn.DestroyFence(s_vk.device, s_vk.slots[i].fence, NULL);
        if (s_vk.command_pool)
            s_vk.fn.DestroyCommandPool(s_vk.device, s_vk.command_pool, NULL);
        if (s_vk.fn.DestroyDevice)
            s_vk.fn.DestroyDevice(s_vk.device, NULL);
    }
    free(s_vk.surface_probe);
    free(s_vk.surface_decode);
    free(s_vk.texture_probe);
    free(s_vk.vsh_verify.data);
    free(s_vk.texture_decode);
    free(s_vk.zpass_results);
    if (s_vk.debug_messenger && s_vk.fn.DestroyDebugUtilsMessengerEXT)
        s_vk.fn.DestroyDebugUtilsMessengerEXT(
            s_vk.instance, s_vk.debug_messenger, NULL);
    if (s_vk.instance && s_vk.fn.DestroyInstance)
        s_vk.fn.DestroyInstance(s_vk.instance, NULL);
    if (s_vk.loader)
        FreeLibrary(s_vk.loader);
    memset(&s_vk, 0, sizeof s_vk);
}

static int has_layer(const char *name)
{
    VkLayerProperties *layers;
    uint32_t count = 0;
    uint32_t i;
    int found = 0;
    if (s_vk.fn.EnumerateInstanceLayerProperties(&count, NULL) != VK_SUCCESS || !count)
        return 0;
    layers = calloc(count, sizeof *layers);
    if (!layers)
        return 0;
    if (s_vk.fn.EnumerateInstanceLayerProperties(&count, layers) == VK_SUCCESS)
        for (i = 0; i < count; ++i)
            if (strcmp(layers[i].layerName, name) == 0) {
                found = 1;
                break;
            }
    free(layers);
    return found;
}

static int has_instance_extension(const char *name)
{
    VkExtensionProperties *extensions;
    uint32_t count = 0;
    uint32_t i;
    int found = 0;
    if (s_vk.fn.EnumerateInstanceExtensionProperties(NULL, &count, NULL) != VK_SUCCESS ||
        !count)
        return 0;
    extensions = calloc(count, sizeof *extensions);
    if (!extensions)
        return 0;
    if (s_vk.fn.EnumerateInstanceExtensionProperties(NULL, &count, extensions) == VK_SUCCESS)
        for (i = 0; i < count; ++i)
            if (strcmp(extensions[i].extensionName, name) == 0) {
                found = 1;
                break;
            }
    free(extensions);
    return found;
}

static int has_device_extension(VkPhysicalDevice device, const char *name)
{
    VkExtensionProperties *extensions;
    uint32_t count = 0;
    uint32_t i;
    int found = 0;
    if (s_vk.fn.EnumerateDeviceExtensionProperties(
            device, NULL, &count, NULL) != VK_SUCCESS || !count)
        return 0;
    extensions = calloc(count, sizeof *extensions);
    if (!extensions)
        return 0;
    if (s_vk.fn.EnumerateDeviceExtensionProperties(
            device, NULL, &count, extensions) == VK_SUCCESS)
        for (i = 0; i < count; ++i)
            if (strcmp(extensions[i].extensionName, name) == 0) {
                found = 1;
                break;
            }
    free(extensions);
    return found;
}

static int device_queue_family(VkPhysicalDevice device, uint32_t *family)
{
    VkQueueFamilyProperties *properties;
    uint32_t count = 0;
    uint32_t i;
    s_vk.fn.GetPhysicalDeviceQueueFamilyProperties(device, &count, NULL);
    if (!count)
        return 0;
    properties = calloc(count, sizeof *properties);
    if (!properties)
        return 0;
    s_vk.fn.GetPhysicalDeviceQueueFamilyProperties(device, &count, properties);
    for (i = 0; i < count; ++i)
        if (properties[i].queueCount &&
            (properties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            *family = i;
            free(properties);
            return 1;
        }
    free(properties);
    return 0;
}

static int format_supported(VkPhysicalDevice device, VkFormat format,
                            VkFormatFeatureFlags required)
{
    VkFormatProperties properties;
    s_vk.fn.GetPhysicalDeviceFormatProperties(device, format, &properties);
    return (properties.optimalTilingFeatures & required) == required;
}

static int choose_depth_formats(VkPhysicalDevice device,
                                VkFormat *depth16, VkFormat *depth_stencil)
{
    if (format_supported(device, VK_FORMAT_D16_UNORM,
                         VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))
        *depth16 = VK_FORMAT_D16_UNORM;
    else if (format_supported(device, VK_FORMAT_D32_SFLOAT,
                              VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))
        *depth16 = VK_FORMAT_D32_SFLOAT;
    else
        return 0;
    if (format_supported(device, VK_FORMAT_D24_UNORM_S8_UINT,
                         VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
                         VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT))
        *depth_stencil = VK_FORMAT_D24_UNORM_S8_UINT;
    else if (format_supported(device, VK_FORMAT_D32_SFLOAT_S8_UINT,
                              VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
                              VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT))
        *depth_stencil = VK_FORMAT_D32_SFLOAT_S8_UINT;
    else
        return 0;
    return 1;
}

static int device_suitable(VkPhysicalDevice device, uint32_t *queue_family,
                           VkPhysicalDeviceProperties *properties,
                           VkFormat *depth16, VkFormat *depth_stencil,
                           char *reason, size_t reason_size)
{
    VkPhysicalDeviceVulkan13Features features13 = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES
    };
    VkPhysicalDeviceFeatures2 features = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2
    };
    VkFormatProperties color;
    VkFormatFeatureFlags color_features =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
        VK_FORMAT_FEATURE_TRANSFER_SRC_BIT |
        VK_FORMAT_FEATURE_TRANSFER_DST_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    int has_queue;
    if (s_vk.native_present)
        color_features |= VK_FORMAT_FEATURE_BLIT_SRC_BIT;
    features.pNext = &features13;
    s_vk.fn.GetPhysicalDeviceProperties(device, properties);
    s_vk.fn.GetPhysicalDeviceFeatures2(device, &features);
    has_queue = device_queue_family(device, queue_family);
    s_vk.fn.GetPhysicalDeviceFormatProperties(
        device, VK_FORMAT_B8G8R8A8_UNORM, &color);
    if (properties->apiVersion < VK_API_VERSION_1_3)
        snprintf(reason, reason_size, "API %u.%u is older than 1.3",
                 VK_API_VERSION_MAJOR(properties->apiVersion),
                 VK_API_VERSION_MINOR(properties->apiVersion));
    else if (!features13.dynamicRendering)
        snprintf(reason, reason_size, "dynamicRendering is unavailable");
    else if (!features13.shaderDemoteToHelperInvocation)
        snprintf(reason, reason_size,
                 "shaderDemoteToHelperInvocation is unavailable");
    else if (!features.features.geometryShader)
        snprintf(reason, reason_size, "geometry shaders are unavailable");
    else if (!features.features.shaderClipDistance)
        snprintf(reason, reason_size, "shader clip distances are unavailable");
    else if (!features.features.occlusionQueryPrecise)
        snprintf(reason, reason_size, "precise occlusion queries are unavailable");
    else if (s_vk.texture_aniso && !features.features.samplerAnisotropy)
        snprintf(reason, reason_size,
                 "samplerAnisotropy is unavailable (RECOMP_GPU_ANISO=1)");
    else if (!has_queue)
        snprintf(reason, reason_size, "no graphics queue is available");
    else if (s_vk.native_present &&
             !has_device_extension(device, VK_KHR_SWAPCHAIN_EXTENSION_NAME))
        snprintf(reason, reason_size, "VK_KHR_swapchain is unavailable");
    else if (!format_supported(device, VK_FORMAT_B8G8R8A8_UNORM,
                               color_features))
        snprintf(reason, reason_size, "B8G8R8A8 features are 0x%08X",
                 color.optimalTilingFeatures);
    else if (!choose_depth_formats(device, depth16, depth_stencil))
        snprintf(reason, reason_size,
                 "no supported 16-bit depth and depth/stencil format pair");
    else
        return 1;
    return 0;
}

static int device_score(const VkPhysicalDeviceProperties *properties)
{
    switch (properties->deviceType) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 500;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 400;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 300;
    case VK_PHYSICAL_DEVICE_TYPE_CPU: return 200;
    default: return 100;
    }
}

static BruteforceRendererStartupResult create_shader(
    const uint32_t *code, size_t size, VkShaderModule *module)
{
    VkShaderModuleCreateInfo info = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    VkResult result;
    info.codeSize = size;
    info.pCode = code;
    result = s_vk.fn.CreateShaderModule(s_vk.device, &info, NULL, module);
    if (result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", result,
                              "cannot create a pinned SPIR-V shader module");
    return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "probe-pipeline",
                          VK_SUCCESS, "shader module created");
}

static BruteforceRendererStartupResult create_device_objects(void)
{
    VkCommandPoolCreateInfo pool = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    VkCommandBufferAllocateInfo commands = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO
    };
    VkFenceCreateInfo fence = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkQueryPoolCreateInfo query_pool = {
        VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO
    };
    VkDescriptorSetLayoutBinding bindings[16];
    VkDescriptorSetLayoutCreateInfo descriptors = {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO
    };
    VkPushConstantRange push;
    VkPipelineLayoutCreateInfo pipeline_layout = {
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO
    };
    VkComputePipelineCreateInfo compute = {
        VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO
    };
    BruteforceRendererStartupResult result;
    VulkanPipelineKey key;
    VkResult vk_result;
    VkCommandBuffer command_buffers[VULKAN_COMMAND_SLOTS];
    unsigned i;

    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = s_vk.queue_family;
    vk_result = s_vk.fn.CreateCommandPool(s_vk.device, &pool, NULL, &s_vk.command_pool);
    if (vk_result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "command-queue", vk_result,
                              "cannot create the Vulkan command pool");
    commands.commandPool = s_vk.command_pool;
    commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commands.commandBufferCount = VULKAN_COMMAND_SLOTS;
    vk_result = s_vk.fn.AllocateCommandBuffers(
        s_vk.device, &commands, command_buffers);
    if (vk_result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "command-queue", vk_result,
                              "cannot allocate bounded command buffers");
    for (i = 0; i < VULKAN_COMMAND_SLOTS; ++i)
        s_vk.slots[i].command = command_buffers[i];
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (i = 0; i < VULKAN_COMMAND_SLOTS; ++i) {
        vk_result = s_vk.fn.CreateFence(s_vk.device, &fence, NULL, &s_vk.slots[i].fence);
        if (vk_result != VK_SUCCESS)
            return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                  "command-queue", vk_result,
                                  "cannot create a bounded submission fence");
    }
    query_pool.queryType = VK_QUERY_TYPE_OCCLUSION;
    query_pool.queryCount =
        VULKAN_COMMAND_SLOTS * VULKAN_BATCH_OPERATIONS;
    vk_result = s_vk.fn.CreateQueryPool(
        s_vk.device, &query_pool, NULL, &s_vk.zpass_query_pool);
    if (vk_result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "command-queue", vk_result,
                              "cannot create the visibility query pool");
    if (draw_census_requested()) {
        vk_result = s_vk.fn.CreateQueryPool(
            s_vk.device, &query_pool, NULL, &s_vk.census_query_pool);
        if (vk_result != VK_SUCCESS)
            return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                  "command-queue", vk_result,
                                  "cannot create the draw census query pool");
    }
    memset(bindings, 0, sizeof bindings);
    for (i = 0; i < 4; ++i) {
        bindings[i * 2].binding = i * 2;
        bindings[i * 2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        bindings[i * 2].descriptorCount = 1;
        bindings[i * 2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[i * 2 + 1].binding = i * 2 + 1;
        bindings[i * 2 + 1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
        bindings[i * 2 + 1].descriptorCount = 1;
        bindings[i * 2 + 1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    bindings[8].binding = 8;
    bindings[8].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[8].descriptorCount = 1;
    bindings[8].stageFlags = VK_SHADER_STAGE_VERTEX_BIT |
                             VK_SHADER_STAGE_FRAGMENT_BIT |
                             VK_SHADER_STAGE_COMPUTE_BIT;
    for (i = 9; i < 13; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    bindings[13].binding = 13;
    bindings[13].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[13].descriptorCount = 1;
    bindings[13].stageFlags = VK_SHADER_STAGE_VERTEX_BIT |
                              VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[14].binding = 14;
    bindings[14].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[14].descriptorCount = 1;
    bindings[14].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[15].binding = 15;
    bindings[15].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[15].descriptorCount = 1;
    bindings[15].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    descriptors.bindingCount = 16;
    descriptors.pBindings = bindings;
    vk_result = s_vk.fn.CreateDescriptorSetLayout(
        s_vk.device, &descriptors, NULL, &s_vk.descriptor_layout);
    if (vk_result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", vk_result,
                              "cannot create the base descriptor layout");
    memset(&push, 0, sizeof push);
    push.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    push.size = sizeof(VulkanPushConstants);
    pipeline_layout.setLayoutCount = 1;
    pipeline_layout.pSetLayouts = &s_vk.descriptor_layout;
    pipeline_layout.pushConstantRangeCount = 1;
    pipeline_layout.pPushConstantRanges = &push;
    vk_result = s_vk.fn.CreatePipelineLayout(
        s_vk.device, &pipeline_layout, NULL, &s_vk.pipeline_layout);
    if (vk_result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", vk_result,
                              "cannot create the base pipeline layout");
    result = create_shader(bruteforce_vk_base_vs,
                           BRUTEFORCE_VK_BASE_VS_SIZE, &s_vk.base_vs);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_base_ps,
                           BRUTEFORCE_VK_BASE_PS_SIZE, &s_vk.base_ps);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_clear_vs,
                           BRUTEFORCE_VK_CLEAR_VS_SIZE, &s_vk.clear_vs);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_clear_ps,
                           BRUTEFORCE_VK_CLEAR_PS_SIZE, &s_vk.clear_ps);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_extended_vs,
                           BRUTEFORCE_VK_EXTENDED_VS_SIZE, &s_vk.extended_vs);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_extended_ps,
                           BRUTEFORCE_VK_EXTENDED_PS_SIZE, &s_vk.extended_ps);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_extended_fixed_ps,
                           BRUTEFORCE_VK_EXTENDED_FIXED_PS_SIZE,
                           &s_vk.extended_fixed_ps);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_vsh_vs,
                           BRUTEFORCE_VK_VSH_VS_SIZE, &s_vk.vsh_vs);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_vsh_gs,
                           BRUTEFORCE_VK_VSH_GS_SIZE, &s_vk.vsh_gs);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_vsh_verify_cs,
                           BRUTEFORCE_VK_VSH_VERIFY_CS_SIZE,
                           &s_vk.vsh_verify_cs);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_resolve_vs,
                           BRUTEFORCE_VK_RESOLVE_VS_SIZE, &s_vk.resolve_vs);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_resolve_bilinear_ps,
                           BRUTEFORCE_VK_RESOLVE_BILINEAR_PS_SIZE,
                           &s_vk.resolve_bilinear_ps);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_resolve_box_ps,
                           BRUTEFORCE_VK_RESOLVE_BOX_PS_SIZE,
                           &s_vk.resolve_box_ps);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    result = create_shader(bruteforce_vk_depth_color_ps,
                           BRUTEFORCE_VK_DEPTH_COLOR_PS_SIZE,
                           &s_vk.depth_color_ps);
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS) return result;
    compute.stage.sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    compute.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    compute.stage.module = s_vk.vsh_verify_cs;
    compute.stage.pName = "vsh_verify_cs";
    compute.layout = s_vk.pipeline_layout;
    vk_result = s_vk.fn.CreateComputePipelines(
        s_vk.device, VK_NULL_HANDLE, 1, &compute, NULL,
        &s_vk.vsh_verify_pipeline);
    if (vk_result != VK_SUCCESS)
        return startup_result(
            BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
            "probe-pipeline", vk_result,
            "cannot create the Vulkan VSH verification pipeline");
    if (test_failure("probe-pipeline"))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", VK_ERROR_INITIALIZATION_FAILED,
                              "injected probe-pipeline failure");
    if (!pipeline_key(NULL, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_UNDEFINED,
                      0, 0, &key))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", VK_ERROR_INITIALIZATION_FAILED,
                              "cannot map the base probe pipeline");
    if (!cache_pipeline(&key, &vk_result))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", vk_result,
                              "cannot create the base probe pipeline");
    return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "probe-pipeline",
                          VK_SUCCESS, "Vulkan base pipeline is ready");
}

static VkResult upload_startup_image(VulkanImage *image,
                                     const void *pixels, size_t bytes)
{
    VulkanCommandSlot *slot = &s_vk.slots[0];
    VulkanUpload staging;
    VkCommandBufferBeginInfo begin = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    VkBufferImageCopy copy;
    VkSubmitInfo submit = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    VkResult result;

    staging = slot_upload(slot, bytes, 4);
    memcpy(staging.mapped, pixels, bytes);
    result = s_vk.fn.WaitForFences(s_vk.device, 1, &slot->fence, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS)
        return result;
    result = s_vk.fn.ResetCommandBuffer(slot->command, 0);
    if (result != VK_SUCCESS)
        return result;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = s_vk.fn.BeginCommandBuffer(slot->command, &begin);
    if (result != VK_SUCCESS)
        return result;
    image_barrier(slot->command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  0, VK_ACCESS_TRANSFER_WRITE_BIT);
    memset(&copy, 0, sizeof copy);
    copy.imageSubresource.aspectMask = image->aspect;
    copy.imageSubresource.layerCount = image->layers;
    copy.imageExtent.width = image->width;
    copy.imageExtent.height = image->height;
    copy.imageExtent.depth = 1;
    copy.bufferOffset = staging.offset;
    s_vk.fn.CmdCopyBufferToImage(slot->command, staging.buffer, image->image,
                                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    image_barrier(slot->command, image,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT);
    result = s_vk.fn.EndCommandBuffer(slot->command);
    if (result != VK_SUCCESS)
        return result;
    result = s_vk.fn.ResetFences(s_vk.device, 1, &slot->fence);
    if (result != VK_SUCCESS)
        return result;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &slot->command;
    bruteforce_vulkan_present_queue_lock();
    result = s_vk.fn.QueueSubmit(s_vk.queue, 1, &submit, slot->fence);
    bruteforce_vulkan_present_queue_unlock();
    if (result != VK_SUCCESS)
        return result;
    s_vk.submissions++;
    slot->submitted = 1;
    result = s_vk.fn.WaitForFences(s_vk.device, 1, &slot->fence, VK_TRUE, UINT64_MAX);
    if (result == VK_SUCCESS) {
        s_vk.submission_waits++;
        slot->submitted = 0;
    }
    return result;
}

static BruteforceRendererStartupResult create_white_texture(void)
{
    VkSamplerCreateInfo sampler = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    uint32_t white[6] = {
        0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
        0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
    };
    VkResult result;

    if (!create_image(1, 1, VK_FORMAT_B8G8R8A8_UNORM,
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT, &s_vk.white))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", VK_ERROR_OUT_OF_DEVICE_MEMORY,
                              "cannot create the default white texture");
    result = upload_startup_image(&s_vk.white, white, sizeof white[0]);
    if (result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", result,
                              "cannot upload the default white texture");
    if (!create_layered_image(
            1, 1, 6, 1, VK_FORMAT_B8G8R8A8_UNORM,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, &s_vk.white_cube))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", VK_ERROR_OUT_OF_DEVICE_MEMORY,
                              "cannot create the default white cube texture");
    result = upload_startup_image(&s_vk.white_cube, white, sizeof white);
    if (result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", result,
                              "cannot upload the default white cube texture");
    sampler.magFilter = VK_FILTER_NEAREST;
    sampler.minFilter = VK_FILTER_NEAREST;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    result = s_vk.fn.CreateSampler(s_vk.device, &sampler, NULL, &s_vk.white_sampler);
    if (result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", result,
                              "cannot create the default texture sampler");
    sampler.magFilter = VK_FILTER_LINEAR;
    sampler.minFilter = VK_FILTER_LINEAR;
    result = s_vk.fn.CreateSampler(s_vk.device, &sampler, NULL,
                                   &s_vk.resolve_sampler);
    if (result != VK_SUCCESS)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                              "probe-pipeline", result,
                              "cannot create the render-scale resolve sampler");
    return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "probe-pipeline",
                          VK_SUCCESS, "default texture resources are ready");
}

BruteforceRendererStartupResult bruteforce_vulkan_install(void *context)
{
    const char *validation_layer = "VK_LAYER_KHRONOS_validation";
    const char *debug_extension = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    const char *zpass = getenv("RECOMP_GPU_ZPASS");
    const char *vsh_verify = getenv("RECOMP_GPU_VSH_VERIFY");
    const char *layers[1];
    const char *extensions[3];
    const char *device_extensions[1];
    VkApplicationInfo application = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    VkDebugUtilsMessengerCreateInfoEXT debug = {
        VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT
    };
    VkInstanceCreateInfo instance = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    VkPhysicalDevice *devices = NULL;
    VkPhysicalDeviceVulkan13Features features13 = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES
    };
    VkDeviceQueueCreateInfo queue = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    VkDeviceCreateInfo device = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    VkPhysicalDeviceFeatures enabled_features = {0};
    char rejection[160] = "no physical device matched";
    BruteforceRendererStartupResult result;
    uint32_t loader_version = VK_API_VERSION_1_0;
    uint32_t requested_device;
    uint32_t device_count = 0;
    uint32_t chosen = UINT32_MAX;
    uint32_t chosen_family = UINT32_MAX;
    uint32_t extension_count = 0;
    int requested;
    int best_score = -1;
    float priority = 1.0f;
    VkResult vk_result;
    GpuScaleConfig scale;
    GpuUpscaleConfig upscale;
    uint32_t i;
    (void)context;

    if (s_vk.installed)
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "complete",
                              VK_SUCCESS, "Vulkan backend is already initialized");
    memset(&s_vk, 0, sizeof s_vk);
    if (!parse_bool_option("RECOMP_VULKAN_VALIDATION", 0, &s_vk.validation, &result) ||
        !parse_bool_option("RECOMP_GPU_MIPS", 0, &s_vk.texture_mips, &result) ||
        !parse_bool_option("RECOMP_GPU_COMPARE_IN_PLACE", 1,
                           &s_vk.compare_in_place, &result) ||
        !parse_bool_option("RECOMP_GPU_ANISO", 0, &s_vk.texture_aniso, &result) ||
        !parse_bool_option("RECOMP_VULKAN_PRESENT", 1, &s_vk.native_present, &result) ||
        !parse_bool_option("RECOMP_VULKAN_FIXED_SHADERS", 1, &s_vk.fixed_shaders, &result) ||
        !parse_device_option(&requested_device, &requested, &result) ||
        !check_option_support(&result))
        return result;
    if (!gpu_scale_prepare_config(&scale))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
                              "configuration", VK_SUCCESS,
                              "RECOMP_GPU_SCALE, RECOMP_GPU_SCALE_RATIO,"
                              " RECOMP_GPU_OUTPUT or RECOMP_GPU_SCALE_STEPS"
                              " is invalid");
    if (!gpu_scale_parse_upscale(getenv("RECOMP_GPU_UPSCALE"), getenv("RECOMP_GPU_FSR_SHARPNESS"),
                                 &upscale))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
                              "configuration", VK_SUCCESS,
                              "RECOMP_GPU_UPSCALE or RECOMP_GPU_FSR_SHARPNESS is invalid");
    if (!gpu_scale_parse_mip_bias(getenv("RECOMP_GPU_UPSCALE_MIP_BIAS"),
                                  &s_vk.mip_bias_config))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
                              "configuration", VK_SUCCESS,
                              "RECOMP_GPU_UPSCALE_MIP_BIAS is invalid");
    if (!gpu_frame_time_parse())
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
                              "configuration", VK_SUCCESS,
                              "RECOMP_GPU_FRAME_TIME cannot be created");
    if (!gpu_frame_limit_parse())
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
                              "configuration", VK_SUCCESS,
                              "RECOMP_GPU_FRAME_LIMIT is invalid");
    if (!draw_census_parse())
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
                              "configuration", VK_SUCCESS,
                              "RECOMP_GPU_DRAW_CENSUS cannot be created");
    /* The Vulkan presenter draws the upscale; without it, readback hands the
     * guest-sized frame to the framework presenter, which never sees it. */
    if (upscale.filter == GPU_UPSCALE_FSR1 && !s_vk.native_present)
        fprintf(stderr, "[GPU-SCALE] RECOMP_GPU_UPSCALE=fsr1 applies on Vulkan only"
                        " with native presentation; RECOMP_VULKAN_PRESENT=0"
                        " uses RECOMP_PRESENT_FILTER\n");
    /* As on D3D11, anisotropy applies only to sampled guest mip chains; without
     * them it is inactive and does not require samplerAnisotropy. */
    if (s_vk.texture_aniso && !s_vk.texture_mips) {
        fprintf(stderr, "[GPU-MIPS] RECOMP_GPU_ANISO=1 is inactive without"
                        " RECOMP_GPU_MIPS=1\n");
        s_vk.texture_aniso = 0;
    }
    if (s_vk.mip_bias_config.automatic || s_vk.mip_bias_config.bias != 0.0f)
        fprintf(stderr, "[GPU-MIPS] experimental upscaling LOD bias %s%s\n",
                getenv("RECOMP_GPU_UPSCALE_MIP_BIAS"),
                !s_vk.texture_mips ? " is inactive without RECOMP_GPU_MIPS=1" :
                !scale.requested ? " is inactive without RECOMP_GPU_SCALE" :
                !s_vk.native_present ? " is inactive with RECOMP_VULKAN_PRESENT=0"
                                     : " applies while the picture is enlarged");
    s_vk.zpass_async = zpass && strcmp(zpass, "async") == 0;
    s_vk.vsh_verify.enabled = vsh_verify && atoi(vsh_verify) > 0;
    if (test_failure("loader"))
        return startup_result(BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE, "loader",
                              VK_SUCCESS, "injected loader failure");
    s_vk.loader = LoadLibraryExW(L"vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!s_vk.loader)
        return bruteforce_renderer_startup_result(
            BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE, "loader",
            "cannot load vulkan-1.dll (Windows error %lu)",
            (unsigned long)GetLastError());
    result = load_global_functions();
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS)
        goto failed;
    if (!s_vk.fn.EnumerateInstanceVersion ||
        s_vk.fn.EnumerateInstanceVersion(&loader_version) != VK_SUCCESS ||
        loader_version < VK_API_VERSION_1_3) {
        result = bruteforce_renderer_startup_result(
            BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE, "loader",
            "Vulkan 1.3 is required; loader reports %u.%u.%u",
            VK_API_VERSION_MAJOR(loader_version),
            VK_API_VERSION_MINOR(loader_version),
            VK_API_VERSION_PATCH(loader_version));
        goto failed;
    }
    if (s_vk.validation &&
        (!has_layer(validation_layer) || !has_instance_extension(debug_extension))) {
        result = startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                "validation", VK_SUCCESS,
                                "RECOMP_VULKAN_VALIDATION=1 requires"
                                " VK_LAYER_KHRONOS_validation and VK_EXT_debug_utils");
        goto failed;
    }
    if (s_vk.native_present &&
        (!has_instance_extension(VK_KHR_SURFACE_EXTENSION_NAME) ||
         !has_instance_extension(VK_KHR_WIN32_SURFACE_EXTENSION_NAME))) {
        result = startup_result(
            BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
            "presentation-provider", VK_SUCCESS,
            "Vulkan presentation requires VK_KHR_surface and VK_KHR_win32_surface;"
            " RECOMP_VULKAN_PRESENT=0 presents through the CPU");
        goto failed;
    }
    application.pApplicationName = "Brute Force";
    application.applicationVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
    application.pEngineName = "xboxrecomp";
    application.engineVersion = VK_MAKE_API_VERSION(0, 0, 18, 0);
    application.apiVersion = VK_API_VERSION_1_3;
    instance.pApplicationInfo = &application;
    if (s_vk.validation) {
        layers[0] = validation_layer;
        instance.enabledLayerCount = 1;
        instance.ppEnabledLayerNames = layers;
        extensions[extension_count++] = debug_extension;
        debug.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        debug.pfnUserCallback = validation_message;
        instance.pNext = &debug;
    }
    if (s_vk.native_present) {
        extensions[extension_count++] = VK_KHR_SURFACE_EXTENSION_NAME;
        extensions[extension_count++] = VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
    }
    instance.enabledExtensionCount = extension_count;
    instance.ppEnabledExtensionNames = extensions;
    vk_result = test_failure("instance") ? VK_ERROR_INITIALIZATION_FAILED :
                s_vk.fn.CreateInstance(&instance, NULL, &s_vk.instance);
    if (vk_result != VK_SUCCESS) {
        result = startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                "instance", vk_result,
                                "cannot create a Vulkan 1.3 instance");
        goto failed;
    }
    result = load_instance_functions();
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS)
        goto failed;
    if (s_vk.validation) {
        vk_result = s_vk.fn.CreateDebugUtilsMessengerEXT(
            s_vk.instance, &debug, NULL, &s_vk.debug_messenger);
        if (vk_result != VK_SUCCESS) {
            result = startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                    "validation", vk_result,
                                    "cannot create the Vulkan validation messenger");
            goto failed;
        }
    }
    vk_result = s_vk.fn.EnumeratePhysicalDevices(s_vk.instance, &device_count, NULL);
    if (vk_result != VK_SUCCESS || !device_count) {
        result = startup_result(BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE,
                                "physical-device", vk_result,
                                "no Vulkan physical device is available");
        goto failed;
    }
    devices = calloc(device_count, sizeof *devices);
    if (!devices) {
        result = startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                "physical-device", VK_ERROR_OUT_OF_HOST_MEMORY,
                                "cannot allocate the Vulkan device list");
        goto failed;
    }
    vk_result = s_vk.fn.EnumeratePhysicalDevices(s_vk.instance, &device_count, devices);
    if (vk_result != VK_SUCCESS) {
        result = startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                "physical-device", vk_result,
                                "cannot enumerate Vulkan physical devices");
        goto failed;
    }
    if (requested && requested_device >= device_count) {
        result = bruteforce_renderer_startup_result(
            BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION, "physical-device",
            "RECOMP_VULKAN_DEVICE=%u is out of range for %u physical devices",
            requested_device, device_count);
        goto failed;
    }
    for (i = 0; i < device_count; ++i) {
        VkPhysicalDeviceProperties properties;
        VkFormat depth16;
        VkFormat depth_stencil;
        uint32_t family;
        int score;
        if (requested && i != requested_device)
            continue;
        if (!device_suitable(devices[i], &family, &properties,
                             &depth16, &depth_stencil,
                             rejection, sizeof rejection)) {
            fprintf(stderr, "[GPU-Vulkan] physical device %u \"%s\" rejected: %s\n",
                    i, properties.deviceName, rejection);
            continue;
        }
        score = device_score(&properties);
        if (score > best_score) {
            chosen = i;
            chosen_family = family;
            s_vk.properties = properties;
            s_vk.depth16_format = depth16;
            s_vk.depth_stencil_format = depth_stencil;
            best_score = score;
        }
    }
    if (chosen == UINT32_MAX) {
        /* Name the last rejection so the player sees which feature is
         * missing, such as samplerAnisotropy for RECOMP_GPU_ANISO=1. */
        result = bruteforce_renderer_startup_result(
            requested ? BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED
                      : BRUTEFORCE_RENDERER_STARTUP_UNAVAILABLE,
            "physical-device",
            "no device supports Vulkan 1.3 dynamic rendering and the required"
            " features; last rejection: %s", rejection);
        goto failed;
    }
    s_vk.physical_device = devices[chosen];
    s_vk.queue_family = chosen_family;
    query_float_controls();
    free(devices);
    devices = NULL;
    features13.dynamicRendering = VK_TRUE;
    features13.shaderDemoteToHelperInvocation = VK_TRUE;
    enabled_features.geometryShader = VK_TRUE;
    enabled_features.shaderClipDistance = VK_TRUE;
    enabled_features.occlusionQueryPrecise = VK_TRUE;
    enabled_features.samplerAnisotropy = s_vk.texture_aniso ? VK_TRUE : VK_FALSE;
    queue.queueFamilyIndex = s_vk.queue_family;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    device.pNext = &features13;
    device.pEnabledFeatures = &enabled_features;
    device.queueCreateInfoCount = 1;
    device.pQueueCreateInfos = &queue;
    if (s_vk.native_present) {
        device_extensions[0] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        device.enabledExtensionCount = 1;
        device.ppEnabledExtensionNames = device_extensions;
    }
    vk_result = test_failure("device") ? VK_ERROR_INITIALIZATION_FAILED :
                s_vk.fn.CreateDevice(s_vk.physical_device, &device, NULL, &s_vk.device);
    if (vk_result != VK_SUCCESS) {
        result = startup_result(BRUTEFORCE_RENDERER_STARTUP_INITIALIZATION_FAILED,
                                "device", vk_result,
                                "cannot create the Vulkan logical device");
        goto failed;
    }
    result = load_device_functions();
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS)
        goto failed;
    s_vk.fn.GetDeviceQueue(s_vk.device, s_vk.queue_family, 0, &s_vk.queue);
    s_vk.fn.GetPhysicalDeviceMemoryProperties(s_vk.physical_device, &s_vk.memory);
    result = create_device_objects();
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS)
        goto failed;
    result = create_white_texture();
    if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS)
        goto failed;
    if (s_vk.native_present) {
        BruteforceVulkanPresentDevice present_device;
        memset(&present_device, 0, sizeof present_device);
        present_device.instance = s_vk.instance;
        present_device.physical_device = s_vk.physical_device;
        present_device.device = s_vk.device;
        present_device.queue = s_vk.queue;
        present_device.queue_family = s_vk.queue_family;
        present_device.memory = s_vk.memory;
        present_device.get_instance_proc_addr = s_vk.fn.GetInstanceProcAddr;
        present_device.get_device_proc_addr = s_vk.fn.GetDeviceProcAddr;
        result = bruteforce_vulkan_present_register(&present_device);
        if (result.status != BRUTEFORCE_RENDERER_STARTUP_SUCCESS)
            goto failed;
        s_vk.present_registered = 1;
    }
    if (!gpu_scale_configured() && !gpu_scale_commit_config(&scale)) {
        result = startup_result(BRUTEFORCE_RENDERER_STARTUP_INVALID_CONFIGURATION,
                                "configuration", VK_SUCCESS,
                                "cannot commit the render-scale configuration");
        goto failed;
    }
    nv2a_backend_ext_register(&s_backend_ext);
    nv2a_backend_register(&s_backend);
    s_vk.installed = 1;
    open_frame_time();
    fprintf(stderr, "[GPU] Vulkan backend registered (RECOMP_GPU=vulkan)\n");
    fprintf(stderr, "[GPU-Vulkan] device=\"%s\" vendor=0x%04X device=0x%04X"
                    " api=%u.%u.%u driver=0x%08X queue=%u DXC=%s"
                    " validation=%s mips=%s presentation=%s scale=%.3f"
                    " zpass=%s texture-decode=cpu anisotropy=%s shaders=%s\n",
            s_vk.properties.deviceName, s_vk.properties.vendorID,
            s_vk.properties.deviceID,
            VK_API_VERSION_MAJOR(s_vk.properties.apiVersion),
            VK_API_VERSION_MINOR(s_vk.properties.apiVersion),
            VK_API_VERSION_PATCH(s_vk.properties.apiVersion),
            s_vk.properties.driverVersion, s_vk.queue_family,
            BRUTEFORCE_VULKAN_DXC_ID, s_vk.validation ? "on" : "off",
            s_vk.texture_mips ? "on" : "off",
            s_vk.native_present ? "native" : "cpu", gpu_scale_value(),
            s_vk.zpass_async ? "async" : "sync",
            s_vk.texture_aniso ? "8x" : "off",
            s_vk.fixed_shaders ? "per-state" : "interpreted");
    if (gpu_scale_native() && !gpu_scale_fixed_output(NULL, NULL) &&
        !s_vk.present_registered)
        fprintf(stderr, "[GPU-SCALE] Vulkan native scale follows the"
                        " presented picture; with RECOMP_VULKAN_PRESENT=0"
                        " it stays at %.3f\n", gpu_scale_value());
    if (s_vk.texture_mips)
        fprintf(stderr, "[GPU-MIPS] Vulkan guest mip chains enabled;"
                        " linear textures and render-target aliases remain"
                        " level 0\n");
    if (s_vk.texture_aniso)
        fprintf(stderr, "[GPU-MIPS] Vulkan 8x anisotropic filtering enabled for"
                        " eligible mipped samplers\n");
    if (s_vk.zpass_async)
        fprintf(stderr, "[GPU-Vulkan] ordered asynchronous visibility reports"
                        " enabled (RECOMP_GPU_ZPASS=async)\n");
    return startup_result(BRUTEFORCE_RENDERER_STARTUP_SUCCESS, "complete",
                          VK_SUCCESS, "Vulkan backend initialized and registered");

failed:
    free(devices);
    destroy_state();
    return result;
}

void bruteforce_vulkan_shutdown(void)
{
    if (!s_vk.loader)
        return;
    if (s_vk.installed) {
        nv2a_backend_register(NULL);
        nv2a_backend_ext_register(NULL);
    }
    destroy_state();
}

#ifdef BRUTEFORCE_VULKAN_TESTING
int bruteforce_vulkan_test_installed(void)
{
    return s_vk.installed;
}

long bruteforce_vulkan_test_validation_errors(void)
{
    return InterlockedCompareExchange(&s_vk.validation_errors, 0, 0);
}

int bruteforce_vulkan_test_native_present(void)
{
    return s_vk.present_registered;
}

int bruteforce_vulkan_test_texture_aniso(void)
{
    return s_vk.texture_aniso;
}

void bruteforce_vulkan_test_clear(const Nv2aSurface *surface,
                                  const Nv2aRenderState *state, uint32_t flags,
                                  uint32_t color, uint32_t zstencil)
{
    vulkan_clear(surface, state, flags, color, zstencil);
}

void bruteforce_vulkan_test_draw(const Nv2aSurface *surface, const Nv2aBatch *batch)
{
    vulkan_draw(surface, batch);
}

void bruteforce_vulkan_test_xdraw(const Nv2aSurface *surface,
                                  const Nv2aXBatch *batch)
{
    vulkan_xdraw(surface, batch);
}

int bruteforce_vulkan_test_draw_vsh(const Nv2aSurface *surface,
                                    const Nv2aXVsBatch *batch)
{
    return vulkan_xdraw_vsh(surface, batch);
}

int bruteforce_vulkan_test_vsh_readback(Nv2aXVsOut *output,
                                        uint32_t vertex_count)
{
    return vulkan_vsh_readback(output, vertex_count);
}

int bruteforce_vulkan_test_readback(uint32_t color_va)
{
    return vulkan_readback(color_va);
}

int bruteforce_vulkan_test_flip_readback(uint32_t color_va)
{
    return vulkan_flip_readback(color_va);
}

void bruteforce_vulkan_test_flip(void)
{
    vulkan_flip();
}

int bruteforce_vulkan_test_native_output(uint32_t width, uint32_t height)
{
    return apply_native_output(width, height);
}

void bruteforce_vulkan_test_mip_bias(uint32_t output_height)
{
    update_mip_bias(output_height);
}

int bruteforce_vulkan_test_surface_size(uint32_t color_va, uint32_t *width,
                                        uint32_t *height)
{
    VulkanSurface *surface = find_surface(color_va);
    if (!surface)
        return 0;
    *width = surface->pw;
    *height = surface->ph;
    return surface->image.width == surface->pw &&
           surface->image.height == surface->ph;
}

int bruteforce_vulkan_test_surface_pixels(uint32_t color_va, uint32_t *pixels)
{
    VulkanSurface *surface = find_surface(color_va);
    VulkanCommandSlot *slot;
    VulkanBuffer *readback;
    VkBufferImageCopy copy;
    size_t bytes;

    if (!surface || surface->guest_pending_upload)
        return 0;
    bytes = (size_t)surface->pw * surface->ph * sizeof *pixels;
    slot = begin_commands();
    readback = slot_readback(slot, bytes);
    memset(&copy, 0, sizeof copy);
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = 1;
    copy.imageExtent.width = surface->pw;
    copy.imageExtent.height = surface->ph;
    copy.imageExtent.depth = 1;
    image_barrier(slot->command, &surface->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    s_vk.fn.CmdCopyImageToBuffer(slot->command, surface->image.image,
                                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                 readback->buffer, 1, &copy);
    image_barrier(slot->command, &surface->image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_ACCESS_TRANSFER_READ_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    make_readback_visible(slot->command, readback);
    slot->operation_count++;
    submit_commands(slot, 1);
    memcpy(pixels, readback->mapped, bytes);
    return 1;
}

int bruteforce_vulkan_test_depth_size(uint32_t zeta_va, uint32_t *width,
                                      uint32_t *height)
{
    unsigned i;
    for (i = 0; i < s_vk.depth_count; ++i)
        if (s_vk.depths[i].va == zeta_va) {
            *width = s_vk.depths[i].width;
            *height = s_vk.depths[i].height;
            return s_vk.depths[i].image.width == *width &&
                   s_vk.depths[i].image.height == *height;
        }
    return 0;
}

int bruteforce_vulkan_test_texture_aliases_surface(const Nv2aTexture *texture)
{
    GpuTextureLayout layout;
    int aliases = gpu_texture_layout(texture, 1, 0, &layout) &&
                  texture_source_surface(texture, &layout) != NULL;
    s_vk.overlapped = NULL;
    return aliases;
}

void bruteforce_vulkan_test_depth_color_stats(uint64_t *conversions)
{
    *conversions = s_vk.depth_conversions;
}

void bruteforce_vulkan_test_texture_cache_stats(uint64_t *hits, uint64_t *uploads,
                                                uint64_t *rewrites)
{
    if (hits)
        *hits = s_vk.texture_hits;
    if (uploads)
        *uploads = s_vk.texture_uploads;
    if (rewrites)
        *rewrites = s_vk.texture_rewrites;
}

void bruteforce_vulkan_test_submission_stats(
    uint64_t *draws, uint64_t *submissions, uint64_t *max_batch_operations)
{
    if (draws)
        *draws = s_vk.draws;
    if (submissions)
        *submissions = s_vk.submissions;
    if (max_batch_operations)
        *max_batch_operations = s_vk.max_batch_operations;
}

void bruteforce_vulkan_test_pipeline_stats(unsigned *count, double *total_ms,
                                           double *max_ms)
{
    if (count)
        *count = s_vk.pipeline_count;
    if (total_ms)
        *total_ms = s_vk.pipeline_create_ms;
    if (max_ms)
        *max_ms = s_vk.pipeline_create_max_ms;
}

void bruteforce_vulkan_test_fixed_shaders(int enabled)
{
    s_vk.fixed_shaders = enabled;
}

uint64_t bruteforce_vulkan_test_guest_conflicts(void)
{
    return s_vk.guest_surface_conflicts;
}

void bruteforce_vulkan_test_zpass_poll_stats(uint64_t *deferred)
{
    if (deferred)
        *deferred = s_vk.zpass_report_polls_deferred;
}

void bruteforce_vulkan_test_set_oldest_zpass_age(double age_ms)
{
    if (s_vk.zpass_report_head != s_vk.zpass_report_tail)
        s_vk.zpass_reports[
            s_vk.zpass_report_head %
            VULKAN_MAX_VISIBILITY_REPORTS].queued_ms = monotonic_ms() - age_ms;
}

void bruteforce_vulkan_test_zpass(int op)
{
    vulkan_zpass(op);
}

uint32_t bruteforce_vulkan_test_zpass_count(void)
{
    return vulkan_zpass_count();
}

int bruteforce_vulkan_test_zpass_report(uint32_t report_va, uint64_t stamp)
{
    return vulkan_zpass_report(report_va, stamp);
}
#endif
