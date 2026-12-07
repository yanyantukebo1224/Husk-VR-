#include "HuskVROpenXRABI.hpp"
#include "HuskVRARKitProvider.h"
#include "HuskVRSystemProvider.hpp"
#include "HuskVRSystemProvider.hpp"

#include <cassert>
#include <cstddef>
#include <cstring>

static_assert(offsetof(HuskVRARKitPose, orientation_xyzw) == 0,
              "ARKit pose orientation ABI offset changed");
static_assert(offsetof(HuskVRARKitPose, position_xyz) == 16,
              "ARKit pose position ABI offset changed");
static_assert(offsetof(HuskVRARKitPose, timestamp_ns) == 32,
              "ARKit pose timestamp ABI offset changed");
static_assert(offsetof(HuskVRARKitPose, tracking_state) == 40,
              "ARKit pose tracking-state ABI offset changed");
static_assert(sizeof(HuskVRARKitPose) == 56,
              "ARKit pose ABI size changed");

static XrNegotiateLoaderInfo validLoaderInfo() {
    XrNegotiateLoaderInfo info{};
    info.structType = XR_LOADER_INTERFACE_STRUCT_LOADER_INFO;
    info.structVersion = XR_LOADER_INFO_STRUCT_VERSION;
    info.structSize = sizeof(XrNegotiateLoaderInfo);
    info.minInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    info.maxInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    info.minApiVersion = XR_MAKE_VERSION(1, 0, 0);
    info.maxApiVersion = XR_MAKE_VERSION(1, 1, 99);
    return info;
}

int main() {
    using husk::vr::openxr::loaderInfoSupportsRuntimeInterfaceV1;

    assert(!loaderInfoSupportsRuntimeInterfaceV1(nullptr));

    auto loader = validLoaderInfo();
    assert(loaderInfoSupportsRuntimeInterfaceV1(&loader));

    auto badLoader = loader;
    badLoader.structSize--;
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&badLoader));

    badLoader = loader;
    badLoader.maxInterfaceVersion = 0;
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&badLoader));

    badLoader = loader;
    badLoader.maxApiVersion = XR_MAKE_VERSION(1, 0, 99);
    assert(!loaderInfoSupportsRuntimeInterfaceV1(&badLoader));

    XrNegotiateRuntimeRequest request{};
    request.structType = XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST;
    request.structVersion = XR_RUNTIME_INFO_STRUCT_VERSION;
    request.structSize = sizeof(XrNegotiateRuntimeRequest);
    assert(xrNegotiateLoaderRuntimeInterface(&loader, &request) == XR_SUCCESS);
    assert(request.runtimeInterfaceVersion == XR_CURRENT_LOADER_RUNTIME_VERSION);
    assert(XR_VERSION_MAJOR(request.runtimeApiVersion) == 1);
    assert(XR_VERSION_MINOR(request.runtimeApiVersion) == 1);
    assert(request.getInstanceProcAddr != nullptr);

    auto badRequest = request;
    badRequest.structSize--;
    assert(xrNegotiateLoaderRuntimeInterface(&loader, &badRequest) ==
           XR_ERROR_INITIALIZATION_FAILED);
    assert(xrNegotiateLoaderRuntimeInterface(nullptr, &request) ==
           XR_ERROR_INITIALIZATION_FAILED);

    PFN_xrVoidFunction rawFunction = nullptr;
    assert(request.getInstanceProcAddr(
               XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties", &rawFunction) ==
           XR_SUCCESS);
    assert(rawFunction != nullptr);

    auto enumerateExtensions =
        reinterpret_cast<PFN_xrEnumerateInstanceExtensionProperties>(rawFunction);
    uint32_t extensionCount = 99;
    assert(enumerateExtensions(nullptr, 0, &extensionCount, nullptr) == XR_SUCCESS);
    assert(extensionCount == 0);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(
               XR_NULL_HANDLE, "xrCreateInstance", &rawFunction) == XR_SUCCESS);
    auto createInstance = reinterpret_cast<PFN_xrCreateInstance>(rawFunction);

    XrInstanceCreateInfo createInfo{};
    createInfo.type = XR_TYPE_INSTANCE_CREATE_INFO;
    createInfo.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    XrInstance instance = XR_NULL_HANDLE;
    assert(createInstance(&createInfo, &instance) == XR_SUCCESS);
    assert(instance != XR_NULL_HANDLE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrGetSystem", &rawFunction) == XR_SUCCESS);
    auto getSystem = reinterpret_cast<PFN_xrGetSystem>(rawFunction);
    XrSystemGetInfo systemInfo{};
    systemInfo.type = XR_TYPE_SYSTEM_GET_INFO;
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId systemId = 0;
    assert(getSystem(instance, &systemInfo, &systemId) == XR_ERROR_FORM_FACTOR_UNAVAILABLE);
    assert(systemId == XR_NULL_SYSTEM_ID);

    husk::vr::openxr::SystemDescriptor descriptor{};
    descriptor.systemId = 7;
    descriptor.vendorId = 0x4855534B;
    std::strncpy(descriptor.systemName, "Husk Phone Viewer (test descriptor)",
                 sizeof(descriptor.systemName) - 1);
    descriptor.maxSwapchainImageWidth = 2400;
    descriptor.maxSwapchainImageHeight = 1200;
    descriptor.maxLayerCount = 16;
    descriptor.recommendedEyeWidth = 1200;
    descriptor.recommendedEyeHeight = 1200;
    descriptor.maxEyeWidth = 1200;
    descriptor.maxEyeHeight = 1200;
    descriptor.recommendedSampleCount = 1;
    descriptor.maxSampleCount = 1;
    descriptor.orientationTracking = true;
    descriptor.positionTracking = true;
    descriptor.stereoPresentation = true;
    descriptor.calibrationVerified = true;
    assert(husk::vr::openxr::publishVerifiedSystemDescriptor(descriptor));

    assert(getSystem(instance, &systemInfo, &systemId) == XR_SUCCESS);
    assert(systemId == descriptor.systemId);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrGetSystemProperties", &rawFunction) == XR_SUCCESS);
    auto getSystemProperties = reinterpret_cast<PFN_xrGetSystemProperties>(rawFunction);
    XrSystemProperties systemProperties{};
    systemProperties.type = XR_TYPE_SYSTEM_PROPERTIES;
    assert(getSystemProperties(instance, systemId, &systemProperties) == XR_SUCCESS);
    assert(systemProperties.vendorId == descriptor.vendorId);
    assert(std::strcmp(systemProperties.systemName, descriptor.systemName) == 0);
    assert(systemProperties.trackingProperties.orientationTracking == XR_TRUE);
    assert(systemProperties.trackingProperties.positionTracking == XR_TRUE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateViewConfigurations", &rawFunction) == XR_SUCCESS);
    auto enumerateViews = reinterpret_cast<PFN_xrEnumerateViewConfigurations>(rawFunction);
    uint32_t viewConfigCount = 0;
    assert(enumerateViews(instance, systemId, 0, &viewConfigCount, nullptr) == XR_SUCCESS);
    assert(viewConfigCount == 1);
    XrViewConfigurationType viewConfig{};
    assert(enumerateViews(instance, systemId, 1, &viewConfigCount, &viewConfig) == XR_SUCCESS);
    assert(viewConfig == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateViewConfigurationViews", &rawFunction) == XR_SUCCESS);
    auto enumerateViewRects = reinterpret_cast<PFN_xrEnumerateViewConfigurationViews>(rawFunction);
    XrViewConfigurationView eyeViews[2]{};
    eyeViews[0].type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
    eyeViews[1].type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
    uint32_t eyeCount = 0;
    assert(enumerateViewRects(instance, systemId, viewConfig, 1, &eyeCount, eyeViews) ==
           XR_ERROR_SIZE_INSUFFICIENT);
    assert(eyeCount == 2);
    assert(enumerateViewRects(instance, systemId, viewConfig, 2, &eyeCount, eyeViews) == XR_SUCCESS);
    assert(eyeViews[0].recommendedImageRectWidth == descriptor.recommendedEyeWidth);
    assert(eyeViews[1].recommendedImageRectHeight == descriptor.recommendedEyeHeight);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateEnvironmentBlendModes", &rawFunction) == XR_SUCCESS);
    auto enumerateBlendModes = reinterpret_cast<PFN_xrEnumerateEnvironmentBlendModes>(rawFunction);
    XrEnvironmentBlendMode blendMode{};
    uint32_t blendCount = 0;
    assert(enumerateBlendModes(instance, systemId, viewConfig, 1, &blendCount, &blendMode) == XR_SUCCESS);
    assert(blendCount == 1 && blendMode == XR_ENVIRONMENT_BLEND_MODE_OPAQUE);

    systemInfo.formFactor = static_cast<XrFormFactor>(0);
    assert(getSystem(instance, &systemInfo, &systemId) == XR_ERROR_FORM_FACTOR_UNSUPPORTED);
    assert(systemId == XR_NULL_SYSTEM_ID);

    // Publish a synthetic, explicitly verified descriptor only in this host test.
    // Production remains unavailable until real headset calibration is validated.
    husk::vr::openxr::SystemDescriptor descriptor{};
    descriptor.systemId = 7;
    descriptor.vendorId = 0x4855534B;
    std::strcpy(descriptor.systemName, "Husk Test Phone Viewer");
    descriptor.maxSwapchainImageWidth = 4096;
    descriptor.maxSwapchainImageHeight = 4096;
    descriptor.maxLayerCount = 16;
    descriptor.recommendedEyeWidth = 1024;
    descriptor.recommendedEyeHeight = 1024;
    descriptor.maxEyeWidth = 2048;
    descriptor.maxEyeHeight = 2048;
    descriptor.recommendedSampleCount = 1;
    descriptor.maxSampleCount = 4;
    descriptor.orientationTracking = true;
    descriptor.positionTracking = true;
    descriptor.stereoPresentation = true;
    descriptor.calibrationVerified = true;

    auto invalidDescriptor = descriptor;
    invalidDescriptor.positionTracking = false;
    assert(!husk::vr::openxr::publishVerifiedSystemDescriptor(invalidDescriptor));
    assert(husk::vr::openxr::publishVerifiedSystemDescriptor(descriptor));

    assert(getSystem(instance, &systemInfo, &systemId) == XR_SUCCESS);
    assert(systemId == descriptor.systemId);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrGetSystemProperties", &rawFunction) == XR_SUCCESS);
    auto getSystemProperties = reinterpret_cast<PFN_xrGetSystemProperties>(rawFunction);
    XrSystemProperties systemProperties{};
    systemProperties.type = XR_TYPE_SYSTEM_PROPERTIES;
    assert(getSystemProperties(instance, systemId, &systemProperties) == XR_SUCCESS);
    assert(std::strcmp(systemProperties.systemName, "Husk Test Phone Viewer") == 0);
    assert(systemProperties.trackingProperties.orientationTracking == XR_TRUE);
    assert(systemProperties.trackingProperties.positionTracking == XR_TRUE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateViewConfigurations", &rawFunction) == XR_SUCCESS);
    auto enumerateViewConfigurations =
        reinterpret_cast<PFN_xrEnumerateViewConfigurations>(rawFunction);
    uint32_t viewConfigurationCount = 0;
    assert(enumerateViewConfigurations(instance, systemId, 0,
        &viewConfigurationCount, nullptr) == XR_SUCCESS);
    assert(viewConfigurationCount == 1);
    XrViewConfigurationType viewConfiguration = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_MONO;
    assert(enumerateViewConfigurations(instance, systemId, 1,
        &viewConfigurationCount, &viewConfiguration) == XR_SUCCESS);
    assert(viewConfiguration == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrGetViewConfigurationProperties", &rawFunction) == XR_SUCCESS);
    auto getViewConfigurationProperties =
        reinterpret_cast<PFN_xrGetViewConfigurationProperties>(rawFunction);
    XrViewConfigurationProperties viewProperties{};
    viewProperties.type = XR_TYPE_VIEW_CONFIGURATION_PROPERTIES;
    assert(getViewConfigurationProperties(instance, systemId,
        XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, &viewProperties) == XR_SUCCESS);
    assert(viewProperties.fovMutable == XR_FALSE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateViewConfigurationViews", &rawFunction) == XR_SUCCESS);
    auto enumerateViewConfigurationViews =
        reinterpret_cast<PFN_xrEnumerateViewConfigurationViews>(rawFunction);
    uint32_t viewCount = 0;
    assert(enumerateViewConfigurationViews(instance, systemId,
        XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &viewCount, nullptr) == XR_SUCCESS);
    assert(viewCount == 2);
    XrViewConfigurationView views[2]{};
    views[0].type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
    views[1].type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
    assert(enumerateViewConfigurationViews(instance, systemId,
        XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 1, &viewCount, views) ==
        XR_ERROR_SIZE_INSUFFICIENT);
    assert(enumerateViewConfigurationViews(instance, systemId,
        XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &viewCount, views) == XR_SUCCESS);
    assert(views[0].recommendedImageRectWidth == descriptor.recommendedEyeWidth);
    assert(views[1].recommendedImageRectHeight == descriptor.recommendedEyeHeight);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateEnvironmentBlendModes", &rawFunction) == XR_SUCCESS);
    auto enumerateBlendModes =
        reinterpret_cast<PFN_xrEnumerateEnvironmentBlendModes>(rawFunction);
    uint32_t blendCount = 0;
    assert(enumerateBlendModes(instance, systemId,
        XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &blendCount, nullptr) == XR_SUCCESS);
    assert(blendCount == 1);
    XrEnvironmentBlendMode blendMode = XR_ENVIRONMENT_BLEND_MODE_ADDITIVE;
    assert(enumerateBlendModes(instance, systemId,
        XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 1, &blendCount, &blendMode) == XR_SUCCESS);
    assert(blendMode == XR_ENVIRONMENT_BLEND_MODE_OPAQUE);

    husk::vr::openxr::clearSystemDescriptor();
    assert(getSystem(instance, &systemInfo, &systemId) == XR_ERROR_FORM_FACTOR_UNAVAILABLE);
    assert(systemId == XR_NULL_SYSTEM_ID);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrGetInstanceProcAddr", &rawFunction) ==
           XR_SUCCESS);
    assert(rawFunction != nullptr);

    rawFunction = reinterpret_cast<PFN_xrVoidFunction>(1);
    assert(request.getInstanceProcAddr(instance, "xrDefinitelyNotAFunction", &rawFunction) ==
           XR_ERROR_FUNCTION_UNSUPPORTED);
    assert(rawFunction == nullptr);

    assert(request.getInstanceProcAddr(
               XR_NULL_HANDLE, "xrDefinitelyNotAFunction", &rawFunction) ==
           XR_ERROR_HANDLE_INVALID);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrGetInstanceProperties", &rawFunction) ==
           XR_SUCCESS);
    auto getProperties = reinterpret_cast<PFN_xrGetInstanceProperties>(rawFunction);
    XrInstanceProperties properties{};
    properties.type = XR_TYPE_INSTANCE_PROPERTIES;
    assert(getProperties(instance, &properties) == XR_SUCCESS);
    assert(std::strcmp(properties.runtimeName, "Husk OpenXR Runtime") == 0);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrDestroyInstance", &rawFunction) ==
           XR_SUCCESS);
    auto destroyInstance = reinterpret_cast<PFN_xrDestroyInstance>(rawFunction);
    assert(destroyInstance(instance) == XR_SUCCESS);
    husk::vr::openxr::clearSystemDescriptor();
    assert(request.getInstanceProcAddr(instance, "xrDestroyInstance", &rawFunction) ==
           XR_ERROR_HANDLE_INVALID);

    return 0;
}
