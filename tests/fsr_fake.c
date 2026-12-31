/* Stands in for AMD's FSR library in the probe's tests. FSR_FAKE chooses how it
 * behaves; it checks what it is given and never draws anything. */
#include "gpu/fsr_api.h"

#include <stdlib.h>
#include <string.h>

#define EXPORT __declspec(dllexport)

static const uint64_t s_ids[] = { 0x401002, 0x301006 };
static const char *const s_names[] = { "4.1.2", "3.1.6" };
static int s_context;

static int mode(const char *name)
{
    const char *value = getenv("FSR_FAKE");
    return value && strcmp(value, name) == 0;
}

static const FfxHeader *find(const FfxHeader *header, uint64_t type)
{
    while (header && header->type != type)
        header = header->next;
    return header;
}

EXPORT uint32_t ffxCreateContext(FfxContext *context, FfxHeader *description,
                                 const void *memory)
{
    const FfxUpscaleCreate *create = (const FfxUpscaleCreate *)description;
    const FfxUseVersion *use = (const FfxUseVersion *)find(description, FFX_TYPE_USE_VERSION);
    const FfxUpscaleApiVersion *api = (const FfxUpscaleApiVersion *)
        find(description, FFX_TYPE_UPSCALE_API_VERSION);
    const FfxVulkanBackend *backend = (const FfxVulkanBackend *)
        find(description, FFX_TYPE_VULKAN_BACKEND);
    (void)memory;
    if (mode("refuse"))
        return FFX_ERROR_MEMORY;
    if (mode("crash"))
        RaiseException(0xE0000001, 0, 0, NULL);
    if (description->type != FFX_TYPE_UPSCALE_CREATE || !use || !api || !backend ||
        (use->id != s_ids[0] && use->id != s_ids[1]) || api->version != 0x01001002 ||
        !backend->device.device || !backend->device.physical_device ||
        !backend->device.get_device_proc_addr || !create->message ||
        create->max_render_size.width >= create->max_output_size.width)
        return FFX_ERROR_PARAMETER;
    create->message(1, L"this is the stand-in");
    *context = &s_context;
    return FFX_OK;
}

EXPORT uint32_t ffxDestroyContext(FfxContext *context, const void *memory)
{
    (void)memory;
    *context = NULL;
    return FFX_OK;
}

EXPORT uint32_t ffxConfigure(FfxContext *context, const FfxHeader *description)
{
    (void)context;
    (void)description;
    return FFX_OK;
}

EXPORT uint32_t ffxQuery(FfxContext *context, FfxHeader *description)
{
    if (description->type == FFX_TYPE_VERSIONS) {
        FfxVersions *versions = (FfxVersions *)description;
        uint64_t i;
        if (context || versions->create_type != FFX_TYPE_UPSCALE_CREATE || !versions->device)
            return FFX_ERROR_PARAMETER;
        if (mode("none"))
            *versions->count = 0;
        else if (!versions->ids)
            *versions->count = 2;
        for (i = 0; versions->ids && i < *versions->count; ++i) {
            versions->ids[i] = s_ids[i];
            versions->names[i] = s_names[i];
        }
        return FFX_OK;
    }
    if (!context || *context != &s_context)
        return FFX_ERROR_PARAMETER;
    if (description->type == FFX_TYPE_UPSCALE_JITTER_COUNT) {
        *((FfxUpscaleJitterCount *)description)->count = 2;
    } else if (description->type == FFX_TYPE_UPSCALE_JITTER_OFFSET) {
        FfxUpscaleJitterOffset *offset = (FfxUpscaleJitterOffset *)description;
        *offset->x = offset->index ? 0.25f : -0.25f;
        *offset->y = 0.125f;
    } else if (description->type == FFX_TYPE_UPSCALE_MEMORY) {
        ((FfxUpscaleMemory *)description)->memory->total = 3 << 20;
    } else {
        return FFX_ERROR_UNKNOWN_DESCRIPTION;
    }
    return FFX_OK;
}

EXPORT uint32_t ffxDispatch(FfxContext *context, const FfxHeader *description)
{
    const FfxUpscaleDispatch *dispatch = (const FfxUpscaleDispatch *)description;
    if (*context != &s_context || description->type != FFX_TYPE_UPSCALE_DISPATCH ||
        !dispatch->command_buffer || !dispatch->color.image || !dispatch->depth.image ||
        !dispatch->motion.image || !dispatch->output.image || dispatch->exposure.image ||
        dispatch->color.width != dispatch->render_size.width ||
        dispatch->output.width != dispatch->output_size.width ||
        dispatch->frame_ms <= 0 || dispatch->pre_exposure != 1.0f)
        return FFX_ERROR_PARAMETER;
    return FFX_OK;
}
