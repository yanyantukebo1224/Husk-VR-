/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVROpenXRABI.hpp"
#include "HuskVRSystemProvider.hpp"
#include "HuskVRSystemProvider.hpp"

#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <unordered_set>

struct XrInstance_T {
    uint64_t magic;
};

namespace {
constexpr uint64_t kInstanceMagic = 0x4855534B58523131ULL;
constexpr XrVersion kRuntimeApiVersion = XR_MAKE_VERSION(1, 1, 0);
constexpr char kRuntimeName[] = "Husk OpenXR Runtime";

std::mutex gInstanceMutex;
std::unordered_set<XrInstance> gInstances;

bool isKnownInstance(XrInstance instance) noexcept {
    if (instance == XR_NULL_HANDLE) return false;
    std::lock_guard<std::mutex> lock(gInstanceMutex);
    return gInstances.find(instance) != gInstances.end();
}

bool versionAtLeastIgnoringPatch(XrVersion lhs, XrVersion rhs) noexcept {
    const auto lhsMajor = XR_VERSION_MAJOR(lhs);
    const auto rhsMajor = XR_VERSION_MAJOR(rhs);
    if (lhsMajor != rhsMajor) return lhsMajor > rhsMajor;
    return XR_VERSION_MINOR(lhs) >= XR_VERSION_MINOR(rhs);
}

bool applicationApiVersionSupported(XrVersion version) noexcept {
    const XrVersion minimum = XR_MAKE_VERSION(1, 0, 0);
    return versionAtLeastIgnoringPatch(version, minimum) &&
           versionAtLeastIgnoringPatch(kRuntimeApiVersion, version);
}

XrResult XRAPI_CALL huskEnumerateApiLayerProperties(
    uint32_t capacity, uint32_t* count, XrApiLayerProperties* properties) {
    if (count == nullptr) return XR_ERROR_VALIDATION_FAILURE;
    if (capacity != 0 && properties == nullptr) return XR_ERROR_VALIDATION_FAILURE;
    *count = 0;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskEnumerateInstanceExtensionProperties(
    const char* layerName,
    uint32_t capacity,
    uint32_t* count,
    XrExtensionProperties* properties) {
    if (count == nullptr) return XR_ERROR_VALIDATION_FAILURE;
    if (capacity != 0 && properties == nullptr) return XR_ERROR_VALIDATION_FAILURE;
    if (layerName != nullptr) return XR_ERROR_API_LAYER_NOT_PRESENT;
    *count = 0;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskCreateInstance(
    const XrInstanceCreateInfo* createInfo, XrInstance* instance) {
    if (createInfo == nullptr || instance == nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }
    *instance = XR_NULL_HANDLE;

    if (createInfo->type != XR_TYPE_INSTANCE_CREATE_INFO ||
        createInfo->next != nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }
    if (createInfo->enabledApiLayerCount != 0) {
        if (createInfo->enabledApiLayerNames == nullptr) {
            return XR_ERROR_VALIDATION_FAILURE;
        }
        return XR_ERROR_API_LAYER_NOT_PRESENT;
    }
    if (createInfo->enabledExtensionCount != 0) {
        if (createInfo->enabledExtensionNames == nullptr) {
            return XR_ERROR_VALIDATION_FAILURE;
        }
        return XR_ERROR_EXTENSION_NOT_PRESENT;
    }
    if (!applicationApiVersionSupported(createInfo->applicationInfo.apiVersion)) {
        return XR_ERROR_API_VERSION_UNSUPPORTED;
    }

    XrInstance handle = new (std::nothrow) XrInstance_T{kInstanceMagic};
    if (handle == nullptr) return XR_ERROR_OUT_OF_MEMORY;

    try {
        std::lock_guard<std::mutex> lock(gInstanceMutex);
        gInstances.insert(handle);
    } catch (...) {
        delete handle;
        return XR_ERROR_OUT_OF_MEMORY;
    }

    *instance = handle;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskDestroyInstance(XrInstance instance) {
    if (instance == XR_NULL_HANDLE) return XR_ERROR_HANDLE_INVALID;

    {
        std::lock_guard<std::mutex> lock(gInstanceMutex);
        const auto found = gInstances.find(instance);
        if (found == gInstances.end()) return XR_ERROR_HANDLE_INVALID;
        gInstances.erase(found);
    }

    delete instance;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskGetSystem(
    XrInstance instance, const XrSystemGetInfo* getInfo, XrSystemId* systemId) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (getInfo == nullptr || systemId == nullptr ||
        getInfo->type != XR_TYPE_SYSTEM_GET_INFO || getInfo->next != nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }
    *systemId = XR_NULL_SYSTEM_ID;
    if (getInfo->formFactor != XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY) {
        return XR_ERROR_FORM_FACTOR_UNSUPPORTED;
    }

    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor)) {
        return XR_ERROR_FORM_FACTOR_UNAVAILABLE;
    }
    *systemId = descriptor.systemId;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskGetSystemProperties(
    XrInstance instance, XrSystemId systemId, XrSystemProperties* properties) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (properties == nullptr || properties->type != XR_TYPE_SYSTEM_PROPERTIES ||
        properties->next != nullptr) return XR_ERROR_VALIDATION_FAILURE;

    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        systemId != descriptor.systemId) return XR_ERROR_SYSTEM_INVALID;

    properties->systemId = descriptor.systemId;
    properties->vendorId = descriptor.vendorId;
    std::snprintf(properties->systemName, sizeof(properties->systemName), "%s",
                  descriptor.systemName);
    properties->graphicsProperties.maxSwapchainImageWidth =
        descriptor.maxSwapchainImageWidth;
    properties->graphicsProperties.maxSwapchainImageHeight =
        descriptor.maxSwapchainImageHeight;
    properties->graphicsProperties.maxLayerCount = descriptor.maxLayerCount;
    properties->trackingProperties.orientationTracking =
        descriptor.orientationTracking ? XR_TRUE : XR_FALSE;
    properties->trackingProperties.positionTracking =
        descriptor.positionTracking ? XR_TRUE : XR_FALSE;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskEnumerateViewConfigurations(
    XrInstance instance, XrSystemId systemId, uint32_t capacity,
    uint32_t* count, XrViewConfigurationType* types) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (count == nullptr || (capacity != 0 && types == nullptr))
        return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        systemId != descriptor.systemId) return XR_ERROR_SYSTEM_INVALID;
    *count = 1;
    if (capacity == 0) return XR_SUCCESS;
    types[0] = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskGetViewConfigurationProperties(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType viewType,
    XrViewConfigurationProperties* properties) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (properties == nullptr ||
        properties->type != XR_TYPE_VIEW_CONFIGURATION_PROPERTIES ||
        properties->next != nullptr) return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        systemId != descriptor.systemId) return XR_ERROR_SYSTEM_INVALID;
    if (viewType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    properties->viewConfigurationType = viewType;
    properties->fovMutable = XR_FALSE;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskEnumerateViewConfigurationViews(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType viewType, uint32_t capacity,
    uint32_t* count, XrViewConfigurationView* views) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (count == nullptr || (capacity != 0 && views == nullptr))
        return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        systemId != descriptor.systemId) return XR_ERROR_SYSTEM_INVALID;
    if (viewType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    *count = 2;
    if (capacity == 0) return XR_SUCCESS;
    if (capacity < 2) return XR_ERROR_SIZE_INSUFFICIENT;
    for (uint32_t i = 0; i < 2; ++i) {
        if (views[i].type != XR_TYPE_VIEW_CONFIGURATION_VIEW ||
            views[i].next != nullptr) return XR_ERROR_VALIDATION_FAILURE;
        views[i].recommendedImageRectWidth = descriptor.recommendedEyeWidth;
        views[i].maxImageRectWidth = descriptor.maxEyeWidth;
        views[i].recommendedImageRectHeight = descriptor.recommendedEyeHeight;
        views[i].maxImageRectHeight = descriptor.maxEyeHeight;
        views[i].recommendedSwapchainSampleCount =
            descriptor.recommendedSampleCount;
        views[i].maxSwapchainSampleCount = descriptor.maxSampleCount;
    }
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskEnumerateEnvironmentBlendModes(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType viewType, uint32_t capacity,
    uint32_t* count, XrEnvironmentBlendMode* modes) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (count == nullptr || (capacity != 0 && modes == nullptr))
        return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        systemId != descriptor.systemId) return XR_ERROR_SYSTEM_INVALID;
    if (viewType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    *count = 1;
    if (capacity == 0) return XR_SUCCESS;
    modes[0] = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    return XR_SUCCESS;
}


XrResult XRAPI_CALL huskGetSystemProperties(
    XrInstance instance, XrSystemId systemId, XrSystemProperties* properties) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (properties == nullptr || properties->type != XR_TYPE_SYSTEM_PROPERTIES ||
        properties->next != nullptr) return XR_ERROR_VALIDATION_FAILURE;

    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        descriptor.systemId != systemId) return XR_ERROR_SYSTEM_INVALID;

    properties->systemId = descriptor.systemId;
    properties->vendorId = descriptor.vendorId;
    std::snprintf(properties->systemName, sizeof(properties->systemName), "%s",
                  descriptor.systemName);
    properties->graphicsProperties.maxSwapchainImageWidth =
        descriptor.maxSwapchainImageWidth;
    properties->graphicsProperties.maxSwapchainImageHeight =
        descriptor.maxSwapchainImageHeight;
    properties->graphicsProperties.maxLayerCount = descriptor.maxLayerCount;
    properties->trackingProperties.orientationTracking =
        descriptor.orientationTracking ? XR_TRUE : XR_FALSE;
    properties->trackingProperties.positionTracking =
        descriptor.positionTracking ? XR_TRUE : XR_FALSE;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskEnumerateViewConfigurations(
    XrInstance instance, XrSystemId systemId, uint32_t capacity,
    uint32_t* count, XrViewConfigurationType* configurations) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (count == nullptr || (capacity != 0 && configurations == nullptr))
        return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        descriptor.systemId != systemId) return XR_ERROR_SYSTEM_INVALID;
    *count = 1;
    if (capacity == 0) return XR_SUCCESS;
    configurations[0] = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskGetViewConfigurationProperties(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType configuration,
    XrViewConfigurationProperties* properties) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (properties == nullptr ||
        properties->type != XR_TYPE_VIEW_CONFIGURATION_PROPERTIES ||
        properties->next != nullptr) return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        descriptor.systemId != systemId) return XR_ERROR_SYSTEM_INVALID;
    if (configuration != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    properties->viewConfigurationType = configuration;
    properties->fovMutable = XR_FALSE;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskEnumerateViewConfigurationViews(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType configuration, uint32_t capacity,
    uint32_t* count, XrViewConfigurationView* views) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (count == nullptr || (capacity != 0 && views == nullptr))
        return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        descriptor.systemId != systemId) return XR_ERROR_SYSTEM_INVALID;
    if (configuration != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    *count = 2;
    const uint32_t n = capacity < 2 ? capacity : 2;
    for (uint32_t i = 0; i < n; ++i) {
        if (views[i].type != XR_TYPE_VIEW_CONFIGURATION_VIEW || views[i].next != nullptr)
            return XR_ERROR_VALIDATION_FAILURE;
        views[i].recommendedImageRectWidth = descriptor.recommendedEyeWidth;
        views[i].maxImageRectWidth = descriptor.maxEyeWidth;
        views[i].recommendedImageRectHeight = descriptor.recommendedEyeHeight;
        views[i].maxImageRectHeight = descriptor.maxEyeHeight;
        views[i].recommendedSwapchainSampleCount = descriptor.recommendedSampleCount;
        views[i].maxSwapchainSampleCount = descriptor.maxSampleCount;
    }
    return capacity < 2 ? XR_ERROR_SIZE_INSUFFICIENT : XR_SUCCESS;
}

XrResult XRAPI_CALL huskEnumerateEnvironmentBlendModes(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType configuration, uint32_t capacity,
    uint32_t* count, XrEnvironmentBlendMode* modes) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (count == nullptr || (capacity != 0 && modes == nullptr))
        return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        descriptor.systemId != systemId) return XR_ERROR_SYSTEM_INVALID;
    if (configuration != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    *count = 1;
    if (capacity == 0) return XR_SUCCESS;
    modes[0] = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskGetInstanceProperties(
    XrInstance instance, XrInstanceProperties* properties) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (properties == nullptr || properties->type != XR_TYPE_INSTANCE_PROPERTIES ||
        properties->next != nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }

    properties->runtimeVersion = kRuntimeApiVersion;
    std::snprintf(properties->runtimeName, sizeof(properties->runtimeName), "%s", kRuntimeName);
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskPollEvent(
    XrInstance instance, XrEventDataBuffer* eventData) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (eventData == nullptr || eventData->type != XR_TYPE_EVENT_DATA_BUFFER ||
        eventData->next != nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }
    return XR_EVENT_UNAVAILABLE;
}

XrResult XRAPI_CALL huskGetInstanceProcAddr(
    XrInstance instance, const char* name, PFN_xrVoidFunction* function) {
    if (name == nullptr || function == nullptr) return XR_ERROR_VALIDATION_FAILURE;
    *function = nullptr;

    const bool hasInstance = instance != XR_NULL_HANDLE;
    if (hasInstance && !isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;

#define HUSK_MAP_GLOBAL(commandName, functionName) \
    if (std::strcmp(name, commandName) == 0) { \
        *function = reinterpret_cast<PFN_xrVoidFunction>(&functionName); \
        return XR_SUCCESS; \
    }
#define HUSK_MAP_INSTANCE(commandName, functionName) \
    if (hasInstance && std::strcmp(name, commandName) == 0) { \
        *function = reinterpret_cast<PFN_xrVoidFunction>(&functionName); \
        return XR_SUCCESS; \
    }

    HUSK_MAP_GLOBAL("xrEnumerateApiLayerProperties", huskEnumerateApiLayerProperties)
    HUSK_MAP_GLOBAL("xrEnumerateInstanceExtensionProperties", huskEnumerateInstanceExtensionProperties)
    HUSK_MAP_GLOBAL("xrCreateInstance", huskCreateInstance)
    HUSK_MAP_INSTANCE("xrGetInstanceProcAddr", huskGetInstanceProcAddr)
    HUSK_MAP_INSTANCE("xrDestroyInstance", huskDestroyInstance)
    HUSK_MAP_INSTANCE("xrGetSystem", huskGetSystem)
    HUSK_MAP_INSTANCE("xrGetSystemProperties", huskGetSystemProperties)
    HUSK_MAP_INSTANCE("xrEnumerateViewConfigurations", huskEnumerateViewConfigurations)
    HUSK_MAP_INSTANCE("xrGetViewConfigurationProperties", huskGetViewConfigurationProperties)
    HUSK_MAP_INSTANCE("xrEnumerateViewConfigurationViews", huskEnumerateViewConfigurationViews)
    HUSK_MAP_INSTANCE("xrEnumerateEnvironmentBlendModes", huskEnumerateEnvironmentBlendModes)
    HUSK_MAP_INSTANCE("xrGetInstanceProperties", huskGetInstanceProperties)
    HUSK_MAP_INSTANCE("xrPollEvent", huskPollEvent)

#undef HUSK_MAP_GLOBAL
#undef HUSK_MAP_INSTANCE

    return hasInstance ? XR_ERROR_FUNCTION_UNSUPPORTED : XR_ERROR_HANDLE_INVALID;
}
} // namespace

extern "C" __attribute__((visibility("default"), used))
XRAPI_ATTR XrResult XRAPI_CALL xrNegotiateLoaderRuntimeInterface(
    const XrNegotiateLoaderInfo* loaderInfo,
    XrNegotiateRuntimeRequest* runtimeRequest) {
    if (!husk::vr::openxr::loaderInfoSupportsRuntimeInterfaceV1(loaderInfo) ||
        runtimeRequest == nullptr ||
        runtimeRequest->structType != XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST ||
        runtimeRequest->structVersion != XR_RUNTIME_INFO_STRUCT_VERSION ||
        runtimeRequest->structSize != sizeof(XrNegotiateRuntimeRequest)) {
        return XR_ERROR_INITIALIZATION_FAILED;
    }

    runtimeRequest->runtimeInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    runtimeRequest->runtimeApiVersion = kRuntimeApiVersion;
    runtimeRequest->getInstanceProcAddr = &huskGetInstanceProcAddr;
    return XR_SUCCESS;
}
