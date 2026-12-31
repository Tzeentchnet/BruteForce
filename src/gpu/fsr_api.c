#include "gpu/fsr_api.h"

#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* AMD's layout, so that a change to the declarations cannot go unnoticed. */
_Static_assert(sizeof(FfxResource) == 48, "FfxResource layout");
_Static_assert(offsetof(FfxUpscaleCreate, message) == 40, "FfxUpscaleCreate layout");
_Static_assert(offsetof(FfxUpscaleDispatch, color) == 24, "FfxUpscaleDispatch layout");
_Static_assert(offsetof(FfxUpscaleDispatch, jitter) == 360, "FfxUpscaleDispatch layout");
_Static_assert(offsetof(FfxUpscaleDispatch, sharpen) == 392, "FfxUpscaleDispatch layout");
_Static_assert(offsetof(FfxUpscaleDispatch, reset) == 408, "FfxUpscaleDispatch layout");
_Static_assert(offsetof(FfxUpscaleDispatch, flags) == 428, "FfxUpscaleDispatch layout");
_Static_assert(sizeof(FfxVersions) == 56, "FfxVersions layout");

static const struct {
    const char *sha256;
    const char *name;
} s_known[] = {
    { "4a7e895af6e0b615d40a84d59eb8c2b1054ad91cdd0c739567940270d51bdab7",
      "FSR 4.1.2 from FidelityFX SDK 2.4.0" },
};

static int hash_file(HANDLE file, char text[65])
{
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    unsigned char digest[32], *buffer = malloc(1 << 20);
    DWORD read = 0;
    unsigned i;
    int ok = buffer &&
        BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
        BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, 0) >= 0;

    while (ok && (ok = ReadFile(file, buffer, 1 << 20, &read, NULL)) != 0 && read)
        ok = BCryptHashData(hash, buffer, read, 0) >= 0;
    ok = ok && BCryptFinishHash(hash, digest, sizeof digest, 0) >= 0;
    if (hash)
        BCryptDestroyHash(hash);
    if (algorithm)
        BCryptCloseAlgorithmProvider(algorithm, 0);
    free(buffer);
    for (i = 0; ok && i < sizeof digest; ++i)
        snprintf(text + i * 2, 3, "%02x", digest[i]);
    return ok;
}

static const char *known_name(const char *sha256)
{
    size_t i;
    for (i = 0; i < sizeof s_known / sizeof s_known[0]; ++i)
        if (strcmp(sha256, s_known[i].sha256) == 0)
            return s_known[i].name;
    return NULL;
}

int fsr_library_open(FsrLibrary *library, const wchar_t *path, int accept_unknown,
                     char *reason, size_t reason_size)
{
    wchar_t full[MAX_PATH * 4];
    char sha256[65] = "";
    HANDLE file;
    DWORD attributes, length;
    DWORD error;

    memset(library, 0, sizeof *library);
    length = GetFullPathNameW(path, (DWORD)(sizeof full / sizeof full[0]), full, NULL);
    if (!length || length + wcslen(FSR_LIBRARY_NAME) + 2 > sizeof full / sizeof full[0]) {
        snprintf(reason, reason_size, "The path to AMD's FSR library is not usable.");
        return 0;
    }
    attributes = GetFileAttributesW(full);
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (full[length - 1] != L'\\')
            wcscat_s(full, sizeof full / sizeof full[0], L"\\");
        wcscat_s(full, sizeof full / sizeof full[0], FSR_LIBRARY_NAME);
    }
    /* No one else may change the file between the check and the load. */
    file = CreateFileW(full, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            snprintf(reason, reason_size, "AMD's FSR library, %ls, was not found.",
                     FSR_LIBRARY_NAME);
        else
            snprintf(reason, reason_size,
                     "AMD's FSR library cannot be read (Windows error %lu).", error);
        return 0;
    }
    if (!hash_file(file, sha256)) {
        snprintf(reason, reason_size, "AMD's FSR library cannot be read.");
        CloseHandle(file);
        return 0;
    }
    library->name = known_name(sha256);
    if (!library->name && !accept_unknown) {
        snprintf(reason, reason_size,
                 "This is not a version of AMD's FSR library that the program knows, so it"
                 " was not loaded. Expected: %s. The file's SHA-256 is %s.",
                 s_known[0].name, sha256);
        CloseHandle(file);
        return 0;
    }
    if (!library->name)
        library->name = "an unknown file";
    /* The libraries it needs come from Windows, never from its own folder. */
    library->module = LoadLibraryExW(full, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    error = GetLastError();
    CloseHandle(file);
    if (!library->module) {
        if (error == ERROR_MOD_NOT_FOUND)
            snprintf(reason, reason_size,
                     "AMD's FSR library needs a file that is missing: the Microsoft Visual"
                     " C++ runtime or the graphics driver's Vulkan loader.");
        else
            snprintf(reason, reason_size,
                     "AMD's FSR library cannot be loaded (Windows error %lu).", error);
        return 0;
    }
    *(FARPROC *)&library->create = GetProcAddress(library->module, "ffxCreateContext");
    *(FARPROC *)&library->destroy = GetProcAddress(library->module, "ffxDestroyContext");
    *(FARPROC *)&library->configure = GetProcAddress(library->module, "ffxConfigure");
    *(FARPROC *)&library->query = GetProcAddress(library->module, "ffxQuery");
    *(FARPROC *)&library->dispatch = GetProcAddress(library->module, "ffxDispatch");
    if (!library->create || !library->destroy || !library->configure || !library->query ||
        !library->dispatch) {
        fsr_library_close(library);
        snprintf(reason, reason_size, "The file is not AMD's FSR library.");
        return 0;
    }
    return 1;
}

void fsr_library_close(FsrLibrary *library)
{
    if (library->module)
        FreeLibrary(library->module);
    memset(library, 0, sizeof *library);
}

const char *fsr_result_name(uint32_t result)
{
    switch (result) {
    case FFX_OK: return "ok";
    case FFX_ERROR: return "an unspecified error";
    case FFX_ERROR_UNKNOWN_DESCRIPTION: return "a request it does not know";
    case FFX_ERROR_RUNTIME: return "a Vulkan error";
    case FFX_NO_PROVIDER: return "no version for this GPU";
    case FFX_ERROR_MEMORY: return "not enough memory";
    case FFX_ERROR_PARAMETER: return "a wrong parameter";
    case FFX_PROVIDER_TOO_OLD: return "a request that is too new for it";
    default: return "an unknown result";
    }
}

static int has_extension(const VkExtensionProperties *extensions, uint32_t count,
                         const char *name)
{
    uint32_t i;
    for (i = 0; i < count; ++i)
        if (strcmp(extensions[i].extensionName, name) == 0)
            return 1;
    return 0;
}

static void link(FsrDevice *device, void *structure)
{
    ((VkBaseOutStructure *)structure)->pNext = device->features.pNext;
    device->features.pNext = structure;
}

int fsr_device_describe(FsrDevice *device, VkInstance instance,
                        VkPhysicalDevice physical_device,
                        PFN_vkGetInstanceProcAddr get_instance_proc_addr)
{
    PFN_vkGetPhysicalDeviceProperties get_properties = (PFN_vkGetPhysicalDeviceProperties)
        get_instance_proc_addr(instance, "vkGetPhysicalDeviceProperties");
    PFN_vkGetPhysicalDeviceFeatures2 get_features = (PFN_vkGetPhysicalDeviceFeatures2)
        get_instance_proc_addr(instance, "vkGetPhysicalDeviceFeatures2");
    PFN_vkEnumerateDeviceExtensionProperties enumerate =
        (PFN_vkEnumerateDeviceExtensionProperties)
        get_instance_proc_addr(instance, "vkEnumerateDeviceExtensionProperties");
    VkPhysicalDeviceProperties properties;
    VkExtensionProperties *extensions = NULL;
    FsrDevice has;
    uint32_t count = 0;

    memset(device, 0, sizeof *device);
    if (!get_properties || !get_features || !enumerate)
        return 0;
    get_properties(physical_device, &properties);
    if (properties.apiVersion < VK_API_VERSION_1_3)
        return 0;
    if (enumerate(physical_device, NULL, &count, NULL) != VK_SUCCESS ||
        !(extensions = calloc(count ? count : 1, sizeof *extensions)) ||
        enumerate(physical_device, NULL, &count, extensions) != VK_SUCCESS)
        count = 0;

    device->features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    device->vulkan11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    device->vulkan12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    device->vulkan13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    device->cooperative_matrix.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR;
    device->float8.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT;
    device->derivatives.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR;
    device->coherent_memory.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD;
    link(device, &device->vulkan11);
    link(device, &device->vulkan12);
    link(device, &device->vulkan13);
#define OPTIONAL_FEATURE(member, extension) \
    if (has_extension(extensions, count, extension)) { \
        device->extensions[device->extension_count++] = extension; \
        link(device, &device->member); \
    }
    OPTIONAL_FEATURE(cooperative_matrix, VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME)
    OPTIONAL_FEATURE(float8, VK_EXT_SHADER_FLOAT8_EXTENSION_NAME)
    OPTIONAL_FEATURE(derivatives, VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME)
    OPTIONAL_FEATURE(coherent_memory, VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME)
#undef OPTIONAL_FEATURE
    if (has_extension(extensions, count, VK_AMD_BUFFER_MARKER_EXTENSION_NAME))
        device->extensions[device->extension_count++] = VK_AMD_BUFFER_MARKER_EXTENSION_NAME;
    free(extensions);

    get_features(physical_device, &device->features);
    /* Of the large structures, keep only what upscaling shaders can use. */
    has = *device;
    memset(&device->features.features, 0, sizeof device->features.features);
    memset((char *)&device->vulkan11 + offsetof(VkPhysicalDeviceVulkan11Features,
           storageBuffer16BitAccess), 0, sizeof device->vulkan11 -
           offsetof(VkPhysicalDeviceVulkan11Features, storageBuffer16BitAccess));
    memset((char *)&device->vulkan12 + offsetof(VkPhysicalDeviceVulkan12Features,
           samplerMirrorClampToEdge), 0, sizeof device->vulkan12 -
           offsetof(VkPhysicalDeviceVulkan12Features, samplerMirrorClampToEdge));
    memset((char *)&device->vulkan13 + offsetof(VkPhysicalDeviceVulkan13Features,
           robustImageAccess), 0, sizeof device->vulkan13 -
           offsetof(VkPhysicalDeviceVulkan13Features, robustImageAccess));
    device->cooperative_matrix.cooperativeMatrixRobustBufferAccess = VK_FALSE;
#define KEEP(member) device->member = has.member
    KEEP(features.features.shaderInt16);
    KEEP(features.features.shaderInt64);
    KEEP(features.features.shaderStorageImageExtendedFormats);
    KEEP(features.features.shaderStorageImageReadWithoutFormat);
    KEEP(features.features.shaderStorageImageWriteWithoutFormat);
    KEEP(features.features.shaderSampledImageArrayDynamicIndexing);
    KEEP(features.features.shaderStorageBufferArrayDynamicIndexing);
    KEEP(features.features.shaderStorageImageArrayDynamicIndexing);
    KEEP(vulkan11.storageBuffer16BitAccess);
    KEEP(vulkan11.uniformAndStorageBuffer16BitAccess);
    KEEP(vulkan12.shaderFloat16);
    KEEP(vulkan12.shaderInt8);
    KEEP(vulkan12.storageBuffer8BitAccess);
    KEEP(vulkan12.uniformAndStorageBuffer8BitAccess);
    KEEP(vulkan12.scalarBlockLayout);
    KEEP(vulkan12.timelineSemaphore);
    KEEP(vulkan12.vulkanMemoryModel);
    KEEP(vulkan12.vulkanMemoryModelDeviceScope);
    KEEP(vulkan12.descriptorIndexing);
    KEEP(vulkan12.runtimeDescriptorArray);
    KEEP(vulkan12.descriptorBindingPartiallyBound);
    KEEP(vulkan12.descriptorBindingVariableDescriptorCount);
    KEEP(vulkan12.descriptorBindingSampledImageUpdateAfterBind);
    KEEP(vulkan12.descriptorBindingStorageImageUpdateAfterBind);
    KEEP(vulkan12.descriptorBindingStorageBufferUpdateAfterBind);
    KEEP(vulkan12.descriptorBindingUniformBufferUpdateAfterBind);
    KEEP(vulkan12.shaderSampledImageArrayNonUniformIndexing);
    KEEP(vulkan12.shaderStorageBufferArrayNonUniformIndexing);
    KEEP(vulkan12.shaderStorageImageArrayNonUniformIndexing);
    KEEP(vulkan13.synchronization2);
    KEEP(vulkan13.subgroupSizeControl);
    KEEP(vulkan13.computeFullSubgroups);
    KEEP(vulkan13.shaderIntegerDotProduct);
    KEEP(vulkan13.shaderZeroInitializeWorkgroupMemory);
    KEEP(vulkan13.maintenance4);
#undef KEEP
    return 1;
}
