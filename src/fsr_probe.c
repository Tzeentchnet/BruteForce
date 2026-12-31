/* What AMD's FSR library offers on this computer, without the game.
 *
 * NEXTSTEPS B-U, U9: someone with a handheld can run this beside AMD's library
 * and send back the report. For each graphics processor it creates the Vulkan
 * device the library needs, lists the versions offered, and enlarges a drawn
 * test picture with each one: how long it takes, how much memory it uses, and
 * whether the result is closer to a full-size picture than plain enlarging. */
#include "gpu/fsr_api.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    EXIT_WORKED = 0,
    EXIT_USAGE = 2,
    EXIT_NO_LIBRARY = 3,
    EXIT_NO_VULKAN = 4,
    EXIT_NOTHING_OFFERED = 5,
    EXIT_FAILED = 6,
    MAX_VERSIONS = 16,
    MAX_PHASES = 128,
    IN_FLIGHT = 2,
    WARM_FRAMES = 32,
    TIMED_FRAMES = 96,
    MOVING_FRAMES = 40,
};

typedef struct Size { uint32_t width, height; } Size;
typedef struct Mode { const char *name; float ratio; } Mode;

static const Mode s_modes[] = {
    { "Quality", 1.5f }, { "Balanced", 1.7f }, { "Performance", 2.0f },
};

static struct {
    const wchar_t *library;
    const wchar_t *report;
    const wchar_t *pictures;
    int device;              /* -1: all */
    int any_file, list_only, validate, verbose, all_modes;
    int flip_jitter, flip_motion;
    Size output;             /* 0: the usual sizes */
} s_options = { .device = -1 };

static FILE *s_report;
static unsigned s_validation_errors, s_library_messages;

static void say(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vprintf(format, arguments);
    va_end(arguments);
    fflush(stdout);
    if (s_report) {
        va_start(arguments, format);
        vfprintf(s_report, format, arguments);
        va_end(arguments);
        fflush(s_report);
    }
}

/* --- Vulkan --- */

#define INSTANCE_FUNCTIONS(X) \
    X(DestroyInstance) X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties2) \
    X(GetPhysicalDeviceQueueFamilyProperties) X(GetPhysicalDeviceMemoryProperties) \
    X(CreateDevice) X(GetDeviceProcAddr)
#define DEVICE_FUNCTIONS(X) \
    X(DestroyDevice) X(GetDeviceQueue) X(DeviceWaitIdle) X(QueueSubmit) \
    X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) \
    X(BeginCommandBuffer) X(EndCommandBuffer) X(CreateFence) X(DestroyFence) \
    X(WaitForFences) X(ResetFences) X(CreateImage) X(DestroyImage) \
    X(GetImageMemoryRequirements) X(CreateBuffer) X(DestroyBuffer) \
    X(GetBufferMemoryRequirements) X(AllocateMemory) X(FreeMemory) \
    X(BindImageMemory) X(BindBufferMemory) X(MapMemory) \
    X(CmdPipelineBarrier) X(CmdCopyBufferToImage) X(CmdCopyImageToBuffer) \
    X(CmdClearColorImage) X(CreateQueryPool) X(DestroyQueryPool) \
    X(CmdResetQueryPool) X(CmdWriteTimestamp) X(GetQueryPoolResults)

typedef struct Image {
    VkImage image;
    VkDeviceMemory memory;
    VkFormat format;
    Size size;
    VkImageLayout layout;
} Image;

typedef struct Buffer {
    VkBuffer buffer;
    VkDeviceMemory memory;
    unsigned char *bytes;
} Buffer;

static struct {
    HMODULE loader;
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
    VkInstance instance;
    VkDebugUtilsMessengerEXT messenger;
    VkPhysicalDevice physical_device;
    VkPhysicalDeviceMemoryProperties memory;
    VkDevice device;
    VkQueue queue;
    VkCommandPool pool;
    VkCommandBuffer commands[IN_FLIGHT];
    VkFence fences[IN_FLIGHT];
    VkQueryPool queries;
    double tick_ns;
    uint32_t tick_bits;
#define DECLARE(name) PFN_vk##name name;
    INSTANCE_FUNCTIONS(DECLARE)
    DEVICE_FUNCTIONS(DECLARE)
#undef DECLARE
} vk;

static VKAPI_ATTR VkBool32 VKAPI_CALL validation_message(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT types,
    const VkDebugUtilsMessengerCallbackDataEXT *data, void *user)
{
    (void)types;
    (void)user;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        ++s_validation_errors;
        if (s_validation_errors <= 20)
            say("    validation: %.900s\n", data->pMessage);
    }
    return VK_FALSE;
}

static int create_instance(void)
{
    PFN_vkCreateInstance create;
    PFN_vkCreateDebugUtilsMessengerEXT create_messenger;
    VkApplicationInfo application = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    VkInstanceCreateInfo info = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    VkDebugUtilsMessengerCreateInfoEXT messenger = {
        VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT
    };
    const char *layer = "VK_LAYER_KHRONOS_validation";
    const char *extension = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;

    vk.loader = LoadLibraryExW(L"vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!vk.loader)
        return 0;
    vk.GetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)
        GetProcAddress(vk.loader, "vkGetInstanceProcAddr");
    create = vk.GetInstanceProcAddr
        ? (PFN_vkCreateInstance)vk.GetInstanceProcAddr(NULL, "vkCreateInstance") : NULL;
    if (!create)
        return 0;
    application.pApplicationName = "FSR probe";
    application.apiVersion = VK_API_VERSION_1_3;
    info.pApplicationInfo = &application;
    if (s_options.validate) {
        info.enabledLayerCount = 1;
        info.ppEnabledLayerNames = &layer;
        info.enabledExtensionCount = 1;
        info.ppEnabledExtensionNames = &extension;
    }
    if (create(&info, NULL, &vk.instance) != VK_SUCCESS)
        return 0;
#define LOAD(name) \
    vk.name = (PFN_vk##name)vk.GetInstanceProcAddr(vk.instance, "vk" #name); \
    if (!vk.name) return 0;
    INSTANCE_FUNCTIONS(LOAD)
#undef LOAD
    if (s_options.validate) {
        create_messenger = (PFN_vkCreateDebugUtilsMessengerEXT)
            vk.GetInstanceProcAddr(vk.instance, "vkCreateDebugUtilsMessengerEXT");
        messenger.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        messenger.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
        messenger.pfnUserCallback = validation_message;
        if (!create_messenger || create_messenger(vk.instance, &messenger, NULL,
                                                  &vk.messenger) != VK_SUCCESS)
            return 0;
    }
    return 1;
}

static void destroy_device(void)
{
    unsigned i;
    if (!vk.device)
        return;
    vk.DeviceWaitIdle(vk.device);
    for (i = 0; i < IN_FLIGHT; ++i)
        if (vk.fences[i])
            vk.DestroyFence(vk.device, vk.fences[i], NULL);
    if (vk.queries)
        vk.DestroyQueryPool(vk.device, vk.queries, NULL);
    if (vk.pool)
        vk.DestroyCommandPool(vk.device, vk.pool, NULL);
    vk.DestroyDevice(vk.device, NULL);
    memset(vk.fences, 0, sizeof vk.fences);
    vk.queries = VK_NULL_HANDLE;
    vk.pool = VK_NULL_HANDLE;
    vk.device = VK_NULL_HANDLE;
}

static int create_device(const FsrDevice *features)
{
    VkQueueFamilyProperties families[16];
    uint32_t count = 16, family, i;
    float priority = 1.0f;
    VkDeviceQueueCreateInfo queue = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    VkDeviceCreateInfo info = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    VkCommandPoolCreateInfo pool = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    VkCommandBufferAllocateInfo commands = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO
    };
    VkFenceCreateInfo fence = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkQueryPoolCreateInfo queries = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };

    vk.GetPhysicalDeviceMemoryProperties(vk.physical_device, &vk.memory);
    vk.GetPhysicalDeviceQueueFamilyProperties(vk.physical_device, &count, families);
    /* The renderer draws and computes on one queue, and so does this. */
    for (family = 0; family < count; ++family)
        if ((families[family].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
            (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))
            break;
    if (family == count)
        return 0;
    vk.tick_bits = families[family].timestampValidBits;
    queue.queueFamilyIndex = family;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    info.pNext = &features->features;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    info.enabledExtensionCount = features->extension_count;
    info.ppEnabledExtensionNames = features->extensions;
    if (vk.CreateDevice(vk.physical_device, &info, NULL, &vk.device) != VK_SUCCESS)
        return 0;
#define LOAD(name) \
    vk.name = (PFN_vk##name)vk.GetDeviceProcAddr(vk.device, "vk" #name); \
    if (!vk.name) return 0;
    DEVICE_FUNCTIONS(LOAD)
#undef LOAD
    vk.GetDeviceQueue(vk.device, family, 0, &vk.queue);
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = family;
    if (vk.CreateCommandPool(vk.device, &pool, NULL, &vk.pool) != VK_SUCCESS)
        return 0;
    commands.commandPool = vk.pool;
    commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commands.commandBufferCount = IN_FLIGHT;
    if (vk.AllocateCommandBuffers(vk.device, &commands, vk.commands) != VK_SUCCESS)
        return 0;
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (i = 0; i < IN_FLIGHT; ++i)
        if (vk.CreateFence(vk.device, &fence, NULL, &vk.fences[i]) != VK_SUCCESS)
            return 0;
    queries.queryType = VK_QUERY_TYPE_TIMESTAMP;
    queries.queryCount = IN_FLIGHT * 2;
    return vk.CreateQueryPool(vk.device, &queries, NULL, &vk.queries) == VK_SUCCESS;
}

static int allocate(const VkMemoryRequirements *needs, VkMemoryPropertyFlags wanted,
                    VkDeviceMemory *memory)
{
    VkMemoryAllocateInfo info = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    uint32_t i;
    for (i = 0; i < vk.memory.memoryTypeCount; ++i)
        if ((needs->memoryTypeBits & (1u << i)) &&
            (vk.memory.memoryTypes[i].propertyFlags & wanted) == wanted &&
            !(vk.memory.memoryTypes[i].propertyFlags &
              VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD)) {
            info.allocationSize = needs->size;
            info.memoryTypeIndex = i;
            if (vk.AllocateMemory(vk.device, &info, NULL, memory) == VK_SUCCESS)
                return 1;
        }
    return 0;
}

static int create_image(Image *image, Size size, VkFormat format, VkImageUsageFlags usage)
{
    VkImageCreateInfo info = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    VkMemoryRequirements needs;
    memset(image, 0, sizeof *image);
    image->format = format;
    image->size = size;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent.width = size.width;
    info.extent.height = size.height;
    info.extent.depth = 1;
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    if (vk.CreateImage(vk.device, &info, NULL, &image->image) != VK_SUCCESS)
        return 0;
    vk.GetImageMemoryRequirements(vk.device, image->image, &needs);
    return allocate(&needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &image->memory) &&
           vk.BindImageMemory(vk.device, image->image, image->memory, 0) == VK_SUCCESS;
}

static void destroy_image(Image *image)
{
    if (image->image)
        vk.DestroyImage(vk.device, image->image, NULL);
    if (image->memory)
        vk.FreeMemory(vk.device, image->memory, NULL);
    memset(image, 0, sizeof *image);
}

static int create_buffer(Buffer *buffer, VkDeviceSize size)
{
    VkBufferCreateInfo info = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    VkMemoryRequirements needs;
    VkMemoryPropertyFlags visible = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    memset(buffer, 0, sizeof *buffer);
    info.size = size;
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vk.CreateBuffer(vk.device, &info, NULL, &buffer->buffer) != VK_SUCCESS)
        return 0;
    vk.GetBufferMemoryRequirements(vk.device, buffer->buffer, &needs);
    return (allocate(&needs, visible | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, &buffer->memory) ||
            allocate(&needs, visible, &buffer->memory)) &&
           vk.BindBufferMemory(vk.device, buffer->buffer, buffer->memory, 0) == VK_SUCCESS &&
           vk.MapMemory(vk.device, buffer->memory, 0, VK_WHOLE_SIZE, 0,
                        (void **)&buffer->bytes) == VK_SUCCESS;
}

static void destroy_buffer(Buffer *buffer)
{
    if (buffer->buffer)
        vk.DestroyBuffer(vk.device, buffer->buffer, NULL);
    if (buffer->memory)
        vk.FreeMemory(vk.device, buffer->memory, NULL);
    memset(buffer, 0, sizeof *buffer);
}

static void to_layout(VkCommandBuffer commands, Image *image, VkImageLayout layout)
{
    VkImageMemoryBarrier barrier = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    barrier.oldLayout = image->layout;
    barrier.newLayout = layout;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image->image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = barrier.subresourceRange.layerCount = 1;
    vk.CmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                          VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
    image->layout = layout;
}

static void copy(VkCommandBuffer commands, Buffer *buffer, Image *image, int to_image)
{
    VkBufferImageCopy region;
    memset(&region, 0, sizeof region);
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent.width = image->size.width;
    region.imageExtent.height = image->size.height;
    region.imageExtent.depth = 1;
    if (to_image) {
        to_layout(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vk.CmdCopyBufferToImage(commands, buffer->buffer, image->image,
                                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    } else {
        to_layout(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        vk.CmdCopyImageToBuffer(commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                buffer->buffer, 1, &region);
    }
}

/* The next command buffer, once the GPU has finished with it. */
static VkCommandBuffer begin(unsigned slot)
{
    VkCommandBufferBeginInfo info = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    /* A GPU that does not answer for ten seconds has stopped. */
    if (vk.WaitForFences(vk.device, 1, &vk.fences[slot], VK_TRUE, 10000000000ull) != VK_SUCCESS)
        return NULL;
    vk.ResetFences(vk.device, 1, &vk.fences[slot]);
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    return vk.BeginCommandBuffer(vk.commands[slot], &info) == VK_SUCCESS
        ? vk.commands[slot] : NULL;
}

static int submit(unsigned slot, int wait)
{
    VkSubmitInfo info = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    info.commandBufferCount = 1;
    info.pCommandBuffers = &vk.commands[slot];
    return vk.EndCommandBuffer(vk.commands[slot]) == VK_SUCCESS &&
           vk.QueueSubmit(vk.queue, 1, &info, vk.fences[slot]) == VK_SUCCESS &&
           (!wait || vk.WaitForFences(vk.device, 1, &vk.fences[slot], VK_TRUE,
                                      10000000000ull) == VK_SUCCESS);
}

/* --- The test picture --- */

/* Rows of a picture, shared between a few threads. */
typedef struct Rows {
    void (*row)(const struct Rows *rows, uint32_t y);
    unsigned char *pixels;
    Size size;
    float scale_x, scale_y;
    FfxFloat2 jitter, moved;
    volatile LONG next;
} Rows;

static DWORD WINAPI draw_rows(void *argument)
{
    Rows *rows = argument;
    LONG y;
    while ((y = InterlockedIncrement(&rows->next) - 1) < (LONG)rows->size.height)
        rows->row(rows, (uint32_t)y);
    return 0;
}

static void draw(Rows *rows)
{
    HANDLE threads[7];
    SYSTEM_INFO system;
    DWORD count = 0, wanted;
    GetSystemInfo(&system);
    wanted = min(system.dwNumberOfProcessors / 2, 8);
    while (count + 1 < wanted && (threads[count] = CreateThread(NULL, 0, draw_rows, rows, 0,
                                                               NULL)) != NULL)
        ++count;
    draw_rows(rows);
    while (count) {
        WaitForSingleObject(threads[--count], INFINITE);
        CloseHandle(threads[count]);
    }
}

/* A picture with fine lines, a rotated pattern and rings, in output pixels. */
static void scene(float x, float y, float color[3])
{
    float rotated = 0.8f * x + 0.6f * y, across = -0.6f * x + 0.8f * y;
    float line = fabsf(rotated / 23.0f - floorf(rotated / 23.0f + 0.5f)) * 23.0f;
    float steep = fabsf((y + 0.07f * x) / 17.0f - floorf((y + 0.07f * x) / 17.0f + 0.5f)) * 17.0f;
    float ring_x = x - 420.0f, ring_y = y - 330.0f;
    float rings = 0.5f + 0.5f * cosf((ring_x * ring_x + ring_y * ring_y) * 0.0022f);
    int check = ((int)floorf(rotated / 9.0f) ^ (int)floorf(across / 9.0f)) & 1;

    color[0] = 0.25f + 0.0002f * x;
    color[1] = 0.35f + 0.0001f * y;
    color[2] = 0.45f;
    if (ring_x * ring_x + ring_y * ring_y < 300.0f * 300.0f)
        color[0] = color[1] = color[2] = 0.15f + 0.7f * rings;
    else if (((int)floorf(x / 160.0f) + (int)floorf(y / 160.0f)) & 1)
        color[0] = check ? 0.8f : 0.2f, color[1] = check ? 0.6f : 0.3f, color[2] = 0.25f;
    if (line < 0.9f)
        color[0] = 0.95f, color[1] = 0.9f, color[2] = 0.6f;
    if (steep < 0.7f)
        color[0] = 0.05f, color[1] = 0.1f, color[2] = 0.2f;
}

static unsigned char to_byte(float value)
{
    return value <= 0.0f ? 0 : value >= 1.0f ? 255 : (unsigned char)(value * 255.0f + 0.5f);
}

/* The picture as a game would render it: one sample per render pixel, with the
 * whole scene moved by the jitter. moved is in output pixels. */
static void render_row(const Rows *rows, uint32_t y)
{
    unsigned char *bgra = rows->pixels + (size_t)y * rows->size.width * 4;
    uint32_t x;
    for (x = 0; x < rows->size.width; ++x, bgra += 4) {
        float color[3];
        scene((x + 0.5f - rows->jitter.x) * rows->scale_x - rows->moved.x,
              (y + 0.5f - rows->jitter.y) * rows->scale_y - rows->moved.y, color);
        bgra[0] = to_byte(color[2]);
        bgra[1] = to_byte(color[1]);
        bgra[2] = to_byte(color[0]);
        bgra[3] = 255;
    }
}

static void render(unsigned char *bgra, Size size, float scale_x, float scale_y,
                   FfxFloat2 jitter, FfxFloat2 moved)
{
    Rows rows = { render_row, bgra, size, scale_x, scale_y, jitter, moved, 0 };
    draw(&rows);
}

/* The picture at output size with 16 samples per pixel: what the upscaler
 * should come close to. */
static void reference_row(const Rows *rows, uint32_t y)
{
    unsigned char *rgba = rows->pixels + (size_t)y * rows->size.width * 4;
    uint32_t x;
    int i, c;
    for (x = 0; x < rows->size.width; ++x, rgba += 4) {
        float sum[3] = { 0 }, color[3];
        for (i = 0; i < 16; ++i) {
            scene(x + ((i & 3) + 0.5f) / 4.0f - rows->moved.x,
                  y + ((i >> 2) + 0.5f) / 4.0f - rows->moved.y, color);
            for (c = 0; c < 3; ++c)
                sum[c] += color[c];
        }
        for (c = 0; c < 3; ++c)
            rgba[c] = to_byte(sum[c] / 16.0f);
        rgba[3] = 255;
    }
}

static void reference(unsigned char *rgba, Size size, FfxFloat2 moved)
{
    Rows rows = { reference_row, rgba, size, 1, 1, { 0, 0 }, moved, 0 };
    draw(&rows);
}

/* Plain bilinear enlarging of an unjittered picture, for comparison. */
static void enlarge(const unsigned char *bgra, Size from, unsigned char *rgba, Size to)
{
    uint32_t x, y;
    int c;
    for (y = 0; y < to.height; ++y)
        for (x = 0; x < to.width; ++x, rgba += 4) {
            float u = (x + 0.5f) * from.width / to.width - 0.5f;
            float v = (y + 0.5f) * from.height / to.height - 0.5f;
            int x0 = (int)floorf(u), y0 = (int)floorf(v);
            int x1 = min(x0 + 1, (int)from.width - 1), y1 = min(y0 + 1, (int)from.height - 1);
            const unsigned char *row0, *row1;
            float a, b;
            u -= x0;
            v -= y0;
            x0 = max(x0, 0);
            y0 = max(y0, 0);
            row0 = bgra + (size_t)y0 * from.width * 4;
            row1 = bgra + (size_t)y1 * from.width * 4;
            for (c = 0; c < 3; ++c) {
                a = row0[x0 * 4 + 2 - c] * (1 - u) + row0[x1 * 4 + 2 - c] * u;
                b = row1[x0 * 4 + 2 - c] * (1 - u) + row1[x1 * 4 + 2 - c] * u;
                rgba[c] = (unsigned char)(a * (1 - v) + b * v + 0.5f);
            }
            rgba[3] = 255;
        }
}

/* Likeness in dB, without a border the moving scene enters through. */
static double likeness(const unsigned char *a, const unsigned char *b, Size size)
{
    const uint32_t border = min(size.width, size.height) / 8;
    double sum = 0;
    uint32_t x, y;
    int c;
    for (y = border; y < size.height - border; ++y)
        for (x = border; x < size.width - border; ++x)
            for (c = 0; c < 3; ++c) {
                size_t at = ((size_t)y * size.width + x) * 4 + c;
                double difference = (double)a[at] - b[at];
                sum += difference * difference;
            }
    sum /= 3.0 * (size.width - 2 * border) * (size.height - 2 * border);
    return sum > 0 ? 10 * log10(255.0 * 255.0 / sum) : 99.0;
}

static void save_picture(const wchar_t *name, const unsigned char *rgba, Size size)
{
    wchar_t path[MAX_PATH * 2];
    BITMAPFILEHEADER file = { 0x4d42 };
    BITMAPINFOHEADER info = { sizeof info };
    FILE *out;
    size_t i, count = (size_t)size.width * size.height;
    if (!s_options.pictures)
        return;
    CreateDirectoryW(s_options.pictures, NULL);
    _snwprintf_s(path, sizeof path / sizeof path[0], _TRUNCATE, L"%ls\\%ls.bmp",
                 s_options.pictures, name);
    if (_wfopen_s(&out, path, L"wb") != 0)
        return;
    file.bfOffBits = sizeof file + sizeof info;
    file.bfSize = (DWORD)(file.bfOffBits + count * 4);
    info.biWidth = (LONG)size.width;
    info.biHeight = -(LONG)size.height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    fwrite(&file, sizeof file, 1, out);
    fwrite(&info, sizeof info, 1, out);
    for (i = 0; i < count; ++i, rgba += 4) {
        unsigned char bgra[4] = { rgba[2], rgba[1], rgba[0], 255 };
        fwrite(bgra, 4, 1, out);
    }
    fclose(out);
}

/* --- One upscaler at one size --- */

typedef struct Run {
    const FsrLibrary *library;
    FfxContext context;
    Size render, output;
    float scale_x, scale_y;
    int phases;
    FfxFloat2 jitter[MAX_PHASES];
    Image color[MAX_PHASES];
    Image moving, depth, motion, result;
    Buffer staging;
    unsigned char *wanted, *plain;
    double milliseconds[TIMED_FRAMES];
} Run;

static void library_message(uint32_t type, const wchar_t *message)
{
    ++s_library_messages;
    if (s_library_messages <= 40 || s_options.verbose)
        say("    AMD's library, %s: %ls\n", type == 0 ? "error" : "warning", message);
}

static FfxResource resource(const Image *image, uint32_t format, int output)
{
    FfxResource result;
    memset(&result, 0, sizeof result);
    result.image = (void *)image->image;
    result.type = FFX_RESOURCE_TEXTURE_2D;
    result.format = format;
    result.width = image->size.width;
    result.height = image->size.height;
    result.depth = result.mips = 1;
    result.usage = output ? FFX_USAGE_STORAGE : FFX_USAGE_READ_ONLY;
    result.state = output ? FFX_STATE_STORAGE : FFX_STATE_COMPUTE_READ;
    return result;
}

static uint32_t upscale(Run *run, VkCommandBuffer commands, const Image *color,
                        FfxFloat2 jitter, int reset)
{
    FfxUpscaleDispatch dispatch;
    memset(&dispatch, 0, sizeof dispatch);
    dispatch.header.type = FFX_TYPE_UPSCALE_DISPATCH;
    dispatch.command_buffer = commands;
    dispatch.color = resource(color, FFX_FORMAT_B8G8R8A8_UNORM, 0);
    dispatch.depth = resource(&run->depth, FFX_FORMAT_R32_FLOAT, 0);
    dispatch.motion = resource(&run->motion, FFX_FORMAT_R16G16_FLOAT, 0);
    dispatch.output = resource(&run->result, FFX_FORMAT_R8G8B8A8_UNORM, 1);
    dispatch.jitter = jitter;
    if (s_options.flip_jitter) {
        dispatch.jitter.x = -jitter.x;
        dispatch.jitter.y = -jitter.y;
    }
    dispatch.motion_scale.x = dispatch.motion_scale.y = s_options.flip_motion ? -1.0f : 1.0f;
    dispatch.render_size.width = run->render.width;
    dispatch.render_size.height = run->render.height;
    dispatch.output_size.width = run->output.width;
    dispatch.output_size.height = run->output.height;
    dispatch.frame_ms = 1000.0f / 60.0f;
    dispatch.pre_exposure = 1.0f;
    dispatch.reset = reset != 0;
    dispatch.camera_near = 0.1f;
    dispatch.camera_far = 1000.0f;
    dispatch.camera_fov_vertical = 1.0f;
    dispatch.view_to_meters = 1.0f;
    dispatch.flags = FFX_DISPATCH_COLOR_IS_SRGB;
    return run->library->dispatch(&run->context, &dispatch.header);
}

static int fill(Image *image, float red, float green)
{
    VkCommandBuffer commands = begin(0);
    VkClearColorValue color = { { red, green, 0, 0 } };
    VkImageSubresourceRange range = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if (!commands)
        return 0;
    to_layout(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    vk.CmdClearColorImage(commands, image->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          &color, 1, &range);
    to_layout(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return submit(0, 1);
}

static int upload(Run *run, Image *image, FfxFloat2 jitter, FfxFloat2 moved)
{
    VkCommandBuffer commands = begin(0);
    if (!commands)
        return 0;
    render(run->staging.bytes, run->render, run->scale_x, run->scale_y, jitter, moved);
    copy(commands, &run->staging, image, 1);
    to_layout(commands, image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return submit(0, 1);
}

static int read_result(Run *run)
{
    VkCommandBuffer commands;
    vk.DeviceWaitIdle(vk.device);
    commands = begin(0);
    if (!commands)
        return 0;
    copy(commands, &run->staging, &run->result, 0);
    to_layout(commands, &run->result, VK_IMAGE_LAYOUT_GENERAL);
    return submit(0, 1);
}

static int compare_doubles(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static int setup(Run *run, uint64_t version, char *reason, size_t reason_size)
{
    FfxVulkanBackend backend;
    FfxUpscaleApiVersion api;
    FfxUseVersion use;
    FfxUpscaleCreate create;
    FfxUpscaleJitterCount count;
    FfxUpscaleJitterOffset offset;
    const VkImageUsageFlags input = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkCommandBuffer commands;
    int32_t phases = 0;
    uint32_t result;
    size_t bytes = (size_t)run->output.width * run->output.height * 4;
    int i;

    memset(&backend, 0, sizeof backend);
    memset(&api, 0, sizeof api);
    memset(&use, 0, sizeof use);
    memset(&create, 0, sizeof create);
    backend.header.type = FFX_TYPE_VULKAN_BACKEND;
    backend.device.device = vk.device;
    backend.device.physical_device = vk.physical_device;
    backend.device.get_device_proc_addr = vk.GetDeviceProcAddr;
    api.header.type = FFX_TYPE_UPSCALE_API_VERSION;
    api.header.next = &backend.header;
    api.version = FFX_UPSCALE_API_VERSION;
    use.header.type = FFX_TYPE_USE_VERSION;
    use.header.next = &api.header;
    use.id = version;
    create.header.type = FFX_TYPE_UPSCALE_CREATE;
    create.header.next = &use.header;
    /* The game's colours are what the television shows, not linear light. */
    create.flags = FFX_CREATE_AUTO_EXPOSURE | FFX_CREATE_NON_LINEAR_COLOR |
                   FFX_CREATE_DEBUG_CHECKING;
    create.max_render_size.width = run->render.width;
    create.max_render_size.height = run->render.height;
    create.max_output_size.width = run->output.width;
    create.max_output_size.height = run->output.height;
    create.message = library_message;
    result = run->library->create(&run->context, &create.header, NULL);
    if (result != FFX_OK || !run->context) {
        snprintf(reason, reason_size, "AMD's library could not start it: %s",
                 fsr_result_name(result));
        run->context = NULL;
        return 0;
    }

    memset(&count, 0, sizeof count);
    count.header.type = FFX_TYPE_UPSCALE_JITTER_COUNT;
    count.render_width = run->render.width;
    count.output_width = run->output.width;
    count.count = &phases;
    if (run->library->query(&run->context, &count.header) != FFX_OK || phases < 1) {
        snprintf(reason, reason_size, "AMD's library gave no jitter pattern");
        return 0;
    }
    run->phases = min(phases, MAX_PHASES);
    for (i = 0; i < run->phases; ++i) {
        memset(&offset, 0, sizeof offset);
        offset.header.type = FFX_TYPE_UPSCALE_JITTER_OFFSET;
        offset.index = i;
        offset.count = phases;
        offset.x = &run->jitter[i].x;
        offset.y = &run->jitter[i].y;
        if (run->library->query(&run->context, &offset.header) != FFX_OK) {
            snprintf(reason, reason_size, "AMD's library gave no jitter pattern");
            return 0;
        }
    }

    snprintf(reason, reason_size, "the graphics driver refused the test pictures");
    run->wanted = malloc(bytes);
    run->plain = malloc(bytes);
    if (!run->wanted || !run->plain || !create_buffer(&run->staging, bytes) ||
        !create_image(&run->moving, run->render, VK_FORMAT_B8G8R8A8_UNORM, input) ||
        !create_image(&run->depth, run->render, VK_FORMAT_R32_SFLOAT, input) ||
        !create_image(&run->motion, run->render, VK_FORMAT_R16G16_SFLOAT, input) ||
        !create_image(&run->result, run->output, VK_FORMAT_R8G8B8A8_UNORM,
                      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT))
        return 0;
    for (i = 0; i < run->phases; ++i)
        if (!create_image(&run->color[i], run->render, VK_FORMAT_B8G8R8A8_UNORM, input) ||
            !upload(run, &run->color[i], run->jitter[i], (FfxFloat2){ 0, 0 }))
            return 0;
    if (!fill(&run->depth, 0.5f, 0) || !fill(&run->motion, 0, 0) || !(commands = begin(0)))
        return 0;
    to_layout(commands, &run->result, VK_IMAGE_LAYOUT_GENERAL);
    return submit(0, 1);
}

static void teardown(Run *run)
{
    int i;
    vk.DeviceWaitIdle(vk.device);
    if (run->context)
        run->library->destroy(&run->context, NULL);
    for (i = 0; i < run->phases; ++i)
        destroy_image(&run->color[i]);
    destroy_image(&run->moving);
    destroy_image(&run->depth);
    destroy_image(&run->motion);
    destroy_image(&run->result);
    destroy_buffer(&run->staging);
    free(run->wanted);
    free(run->plain);
}

/* A still scene, drawn back to back so that the GPU runs at full speed. */
static int run_still(Run *run, char *reason, size_t reason_size)
{
    int frame, slot;
    for (frame = 0; frame < WARM_FRAMES + TIMED_FRAMES + IN_FLIGHT; ++frame) {
        VkCommandBuffer commands = begin(slot = frame % IN_FLIGHT);
        uint64_t ticks[2] = { 0 };
        uint32_t result;
        int timed = frame - IN_FLIGHT - WARM_FRAMES;
        if (!commands) {
            snprintf(reason, reason_size, "the GPU stopped answering");
            return 0;
        }
        if (timed >= 0 && vk.tick_bits &&
            vk.GetQueryPoolResults(vk.device, vk.queries, slot * 2, 2, sizeof ticks, ticks,
                                   sizeof ticks[0], VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            run->milliseconds[timed] = (double)(ticks[1] - ticks[0]) * vk.tick_ns / 1e6;
        vk.CmdResetQueryPool(commands, vk.queries, slot * 2, 2);
        if (vk.tick_bits)
            vk.CmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk.queries,
                                 slot * 2);
        result = upscale(run, commands, &run->color[frame % run->phases],
                         run->jitter[frame % run->phases], frame == 0);
        if (vk.tick_bits)
            vk.CmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk.queries,
                                 slot * 2 + 1);
        to_layout(commands, &run->result, VK_IMAGE_LAYOUT_GENERAL);
        if (!submit(slot, 0)) {
            snprintf(reason, reason_size, "the graphics driver refused its work");
            return 0;
        }
        if (result != FFX_OK) {
            snprintf(reason, reason_size, "AMD's library could not draw: %s",
                     fsr_result_name(result));
            return 0;
        }
    }
    snprintf(reason, reason_size, "the finished picture could not be read");
    return read_result(run);
}

/* The scene moving by a known distance per frame, with matching vectors. */
static int run_moving(Run *run, FfxFloat2 step, FfxFloat2 *moved, char *reason,
                      size_t reason_size)
{
    int frame;
    snprintf(reason, reason_size, "the moving picture could not be drawn");
    if (!fill(&run->motion, -step.x / run->scale_x, -step.y / run->scale_y))
        return 0;
    for (frame = 0; frame < MOVING_FRAMES; ++frame) {
        FfxFloat2 jitter = run->jitter[frame % run->phases];
        VkCommandBuffer commands;
        uint32_t result;
        moved->x = step.x * frame;
        moved->y = step.y * frame;
        if (!upload(run, &run->moving, jitter, *moved) || !(commands = begin(0)))
            return 0;
        result = upscale(run, commands, &run->moving, jitter, frame == 0);
        if (!submit(0, 1) || result != FFX_OK)
            return 0;
    }
    return read_result(run);
}

static double judge(Run *run, const char *what, const wchar_t *name, FfxFloat2 moved)
{
    unsigned char *small = malloc((size_t)run->render.width * run->render.height * 4);
    wchar_t file[128];
    double upscaled, plain;
    if (!small)
        return 0;
    render(small, run->render, run->scale_x, run->scale_y, (FfxFloat2){ 0, 0 }, moved);
    enlarge(small, run->render, run->plain, run->output);
    free(small);
    reference(run->wanted, run->output, moved);
    upscaled = likeness(run->staging.bytes, run->wanted, run->output);
    plain = likeness(run->plain, run->wanted, run->output);
    say("      %-14s %5.1f dB from the full-size picture; plain enlarging %5.1f dB%s\n", what,
        upscaled, plain, upscaled > plain + 1.0 ? "" : "  <- NOT BETTER");
    _snwprintf_s(file, 128, _TRUNCATE, L"%ls-%hs-upscaled", name, what);
    save_picture(file, run->staging.bytes, run->output);
    _snwprintf_s(file, 128, _TRUNCATE, L"%ls-%hs-plain", name, what);
    save_picture(file, run->plain, run->output);
    _snwprintf_s(file, 128, _TRUNCATE, L"%ls-%hs-full", name, what);
    save_picture(file, run->wanted, run->output);
    return upscaled - plain;
}

static int run_size(const FsrLibrary *library, uint64_t id, const char *version, Size output,
                    const Mode *mode)
{
    Run *run = calloc(1, sizeof *run);
    FfxFloat2 step = { 3.25f, 1.5f }, moved = { 0, 0 };
    FfxMemory memory = { 0 };
    FfxUpscaleMemory query;
    char reason[256] = "";
    wchar_t name[96];
    double still, moving;
    int ok = 0;

    if (!run)
        return 0;
    run->library = library;
    run->output = output;
    run->render.width = (uint32_t)(output.width / mode->ratio + 0.5f);
    run->render.height = (uint32_t)(output.height / mode->ratio + 0.5f);
    run->scale_x = (float)output.width / run->render.width;
    run->scale_y = (float)output.height / run->render.height;
    say("    %s, %ux%u to %ux%u\n", mode->name, run->render.width, run->render.height,
        output.width, output.height);
    if (!setup(run, id, reason, sizeof reason) || !run_still(run, reason, sizeof reason)) {
        say("      failed: %s\n", reason);
    } else {
        memset(&query, 0, sizeof query);
        query.header.type = FFX_TYPE_UPSCALE_MEMORY;
        query.memory = &memory;
        library->query(&run->context, &query.header);
        qsort(run->milliseconds, TIMED_FRAMES, sizeof run->milliseconds[0], compare_doubles);
        if (vk.tick_bits)
            say("      GPU time %.2f ms (middle of %d frames; fastest tenth %.2f, slowest tenth"
                " %.2f)\n", run->milliseconds[TIMED_FRAMES / 2], TIMED_FRAMES,
                run->milliseconds[TIMED_FRAMES / 10], run->milliseconds[TIMED_FRAMES * 9 / 10]);
        say("      memory %.1f MB\n", memory.total / 1048576.0);
        _snwprintf_s(name, 96, _TRUNCATE, L"%hs-%ux%u-%hs", version, output.width,
                     output.height, mode->name);
        still = judge(run, "still picture", name, moved);
        if (!run_moving(run, step, &moved, reason, sizeof reason)) {
            say("      failed: %s\n", reason);
        } else {
            moving = judge(run, "moving picture", name, moved);
            ok = still > 1.0 && moving > 1.0;
        }
    }
    teardown(run);
    free(run);
    return ok;
}

/* --- One graphics processor --- */

static const char *yes(VkBool32 value) { return value ? "yes" : "no"; }

static void describe_matrices(void)
{
    PFN_vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR get =
        (PFN_vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR)
        vk.GetInstanceProcAddr(vk.instance, "vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR");
    VkCooperativeMatrixPropertiesKHR kinds[256];
    uint32_t count = 256, i, int8 = 0, float8 = 0, float16 = 0;
    if (!get)
        return;
    for (i = 0; i < 256; ++i) {
        memset(&kinds[i], 0, sizeof kinds[i]);
        kinds[i].sType = VK_STRUCTURE_TYPE_COOPERATIVE_MATRIX_PROPERTIES_KHR;
    }
    if (get(vk.physical_device, &count, kinds) < VK_SUCCESS)
        return;
    for (i = 0; i < count; ++i) {
        int8 += kinds[i].AType == VK_COMPONENT_TYPE_SINT8_KHR;
        float8 += kinds[i].AType == VK_COMPONENT_TYPE_FLOAT8_E4M3_EXT;
        float16 += kinds[i].AType == VK_COMPONENT_TYPE_FLOAT16_KHR;
    }
    say("    matrix kinds: %u with 8-bit integers, %u with 8-bit floats, %u with 16-bit"
        " floats\n", int8, float8, float16);
}

/* Returns how many versions worked, and adds the number offered. */
static int run_device(const FsrLibrary *library, uint32_t index, unsigned *offered)
{
    static const Size usual[] = { { 1440, 1080 }, { 1920, 1080 } };
    VkPhysicalDeviceDriverProperties driver = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES
    };
    VkPhysicalDeviceProperties2 properties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
    FsrDevice *features = calloc(1, sizeof *features);
    FfxVulkanDevice device;
    FfxVersions versions;
    uint64_t count = 0, ids[MAX_VERSIONS], i;
    const char *names[MAX_VERSIONS] = { 0 };
    uint32_t result;
    int worked = 0;
    unsigned size, mode;

    properties.pNext = &driver;
    vk.GetPhysicalDeviceProperties2(vk.physical_device, &properties);
    say("\nGPU %u: %s\n", index, properties.properties.deviceName);
    say("    driver: %s %s, Vulkan %u.%u.%u, device %04x:%04x\n", driver.driverName,
        driver.driverInfo, VK_API_VERSION_MAJOR(properties.properties.apiVersion),
        VK_API_VERSION_MINOR(properties.properties.apiVersion),
        VK_API_VERSION_PATCH(properties.properties.apiVersion),
        properties.properties.vendorID, properties.properties.deviceID);
    vk.tick_ns = properties.properties.limits.timestampPeriod;
    if (!features || !fsr_device_describe(features, vk.instance, vk.physical_device,
                                          vk.GetInstanceProcAddr)) {
        say("    This GPU's driver has no Vulkan 1.3, which FSR needs here.\n");
        free(features);
        return 0;
    }
    say("    can do: 8-bit integers %s, integer dot products %s, 16-bit floats %s,"
        " cooperative matrices %s, 8-bit floats %s\n",
        yes(features->vulkan12.shaderInt8), yes(features->vulkan13.shaderIntegerDotProduct),
        yes(features->vulkan12.shaderFloat16),
        yes(features->cooperative_matrix.cooperativeMatrix), yes(features->float8.shaderFloat8));
    if (features->cooperative_matrix.cooperativeMatrix)
        describe_matrices();
    if (!create_device(features)) {
        say("    The Vulkan device could not be created.\n");
        destroy_device();
        free(features);
        return 0;
    }

    device.device = vk.device;
    device.physical_device = vk.physical_device;
    device.get_device_proc_addr = vk.GetDeviceProcAddr;
    memset(&versions, 0, sizeof versions);
    versions.header.type = FFX_TYPE_VERSIONS;
    versions.create_type = FFX_TYPE_UPSCALE_CREATE;
    versions.device = &device;
    versions.count = &count;
    result = library->query(NULL, &versions.header);
    if (result == FFX_OK && count) {
        count = min(count, MAX_VERSIONS);
        versions.ids = ids;
        versions.names = names;
        result = library->query(NULL, &versions.header);
    }
    if (result != FFX_OK || !count) {
        say("    FSR versions offered: none%s%s\n", result == FFX_OK ? "" : ", ",
            result == FFX_OK ? "" : fsr_result_name(result));
        count = 0;
    } else {
        say("    FSR versions offered:");
        for (i = 0; i < count; ++i)
            say("%s %s", i ? "," : "", names[i] ? names[i] : "(no name)");
        say("\n");
    }
    *offered += (unsigned)count;
    for (i = 0; i < count && !s_options.list_only; ++i) {
        int good = 1;
        const char *name = names[i] ? names[i] : "unnamed";
        say("  FSR %s\n", name);
        for (size = 0; size < (s_options.output.width ? 1u : 2u); ++size)
            for (mode = 0; mode < sizeof s_modes / sizeof s_modes[0]; ++mode)
                if (mode == 0 || s_options.all_modes)
                    good &= run_size(library, ids[i], name,
                                     s_options.output.width ? s_options.output : usual[size],
                                     &s_modes[mode]);
        worked += good;
    }
    destroy_device();
    free(features);
    return worked;
}

/* --- Command line --- */

static void usage(void)
{
    puts("Reports what AMD's FSR library offers on this computer. The game is not needed.\n"
         "\n"
         "Put the program in the folder that holds amd_fidelityfx_upscaler_vk.dll and\n"
         "start it. It writes what it finds to fsr-report.txt in the same folder.\n"
         "\n"
         "  --library PATH   the library, or the folder that holds it\n"
         "  --report FILE    where to write the report\n"
         "  --device N       only this GPU, by its number in the report\n"
         "  --size WxH       only this output size\n"
         "  --all-modes      also Balanced and Performance, not only Quality\n"
         "  --list           only list the versions, draw nothing\n"
         "  --pictures DIR   save the test pictures\n"
         "  --validate       use the Vulkan validation layer\n"
         "  --verbose        print every message from the library\n"
         "\n"
         "For checking the conventions and for tests:\n"
         "  --flip-jitter, --flip-motion   give the library the opposite sign\n"
         "  --any-file                     load a library this program does not know");
}

static int parse(int argc, wchar_t **argv)
{
    int i;
    for (i = 1; i < argc; ++i) {
        const wchar_t *name = argv[i], *value = i + 1 < argc ? argv[i + 1] : NULL;
        wchar_t end;
        if (!wcscmp(name, L"--all-modes")) s_options.all_modes = 1;
        else if (!wcscmp(name, L"--list")) s_options.list_only = 1;
        else if (!wcscmp(name, L"--validate")) s_options.validate = 1;
        else if (!wcscmp(name, L"--verbose")) s_options.verbose = 1;
        else if (!wcscmp(name, L"--any-file")) s_options.any_file = 1;
        else if (!wcscmp(name, L"--flip-jitter")) s_options.flip_jitter = 1;
        else if (!wcscmp(name, L"--flip-motion")) s_options.flip_motion = 1;
        else if (!value) return 0;
        else if (!wcscmp(name, L"--library")) s_options.library = value, ++i;
        else if (!wcscmp(name, L"--report")) s_options.report = value, ++i;
        else if (!wcscmp(name, L"--pictures")) s_options.pictures = value, ++i;
        else if (!wcscmp(name, L"--device")) {
            if (swscanf_s(value, L"%d%c", &s_options.device, &end, 1) != 1 ||
                s_options.device < 0)
                return 0;
            ++i;
        } else if (!wcscmp(name, L"--size")) {
            if (swscanf_s(value, L"%ux%u%c", &s_options.output.width, &s_options.output.height,
                          &end, 1) != 2 ||
                s_options.output.width < 320 || s_options.output.width > 7680 ||
                s_options.output.height < 240 || s_options.output.height > 4320)
                return 0;
            ++i;
        } else return 0;
    }
    return 1;
}

static int probe(const wchar_t *folder)
{
    FsrLibrary library;
    VkPhysicalDevice devices[16];
    uint32_t count = 16, i;
    unsigned offered = 0;
    int worked = 0;
    char reason[512];

    if (!fsr_library_open(&library, s_options.library ? s_options.library : folder,
                          s_options.any_file, reason, sizeof reason)) {
        say("%s\n", reason);
        return EXIT_NO_LIBRARY;
    }
    say("AMD's library: %s\n", library.name);
    if (!create_instance() ||
        vk.EnumeratePhysicalDevices(vk.instance, &count, devices) < VK_SUCCESS || !count) {
        say("Vulkan is not available%s.\n",
            s_options.validate ? ", or its validation layer is not installed" : "");
        return EXIT_NO_VULKAN;
    }
    if (s_options.device >= (int)count) {
        say("There is no GPU %d; this computer has %u.\n", s_options.device, count);
        return EXIT_USAGE;
    }
    for (i = 0; i < count; ++i)
        if (s_options.device < 0 || s_options.device == (int)i) {
            vk.physical_device = devices[i];
            worked += run_device(&library, i, &offered);
        }
    if (s_options.validate)
        say("\nValidation errors: %u\n", s_validation_errors);
    say("\n%s\n", !offered ? "Result: this library offers no FSR version for this computer."
        : s_options.list_only ? "Result: versions are offered; nothing was drawn."
        : worked == (int)offered && !s_validation_errors ? "Result: every version offered works."
        : "Result: at least one version did not work.");
    fsr_library_close(&library);
    return !offered ? EXIT_NOTHING_OFFERED
         : s_options.list_only || (worked == (int)offered && !s_validation_errors)
         ? EXIT_WORKED : EXIT_FAILED;
}

int wmain(int argc, wchar_t **argv)
{
    wchar_t folder[MAX_PATH * 2], beside[MAX_PATH * 2 + 32], *slash;
    DWORD processes[2];
    /* Started by a double click: the window closes when the program ends. */
    int own_window = GetConsoleProcessList(processes, 2) == 1;
    int result;

    if (!parse(argc, argv)) {
        usage();
        return EXIT_USAGE;
    }
    GetModuleFileNameW(NULL, folder, (DWORD)(sizeof folder / sizeof folder[0]));
    slash = wcsrchr(folder, L'\\');
    if (slash)
        slash[1] = 0;
    if (!s_options.report && own_window) {
        _snwprintf_s(beside, sizeof beside / sizeof beside[0], _TRUNCATE, L"%lsfsr-report.txt",
                     folder);
        s_options.report = beside;
    }
    if (s_options.report && _wfopen_s(&s_report, s_options.report, L"w") != 0) {
        s_report = NULL;
        puts("The report file cannot be written; the report is only shown here.");
    }
    __try {
        result = probe(folder);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        say("\nResult: AMD's library or the graphics driver crashed (0x%08lx).\n",
            GetExceptionCode());
        result = EXIT_FAILED;
    }
    if (s_report)
        fclose(s_report);
    if (own_window) {
        puts(s_report ? "\nThe report is in fsr-report.txt. Press Enter to close."
                      : "\nPress Enter to close.");
        getchar();
    }
    return result;
}
