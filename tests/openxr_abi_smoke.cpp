#define XR_USE_GRAPHICS_API_METAL 1
#include "HuskVROpenXRABI.hpp"
#include "OpenXR/openxr_platform.h"
#include "HuskVRMetalBridge.h"
#include "HuskVRARKitProvider.h"
#include "HuskVRSystemProvider.hpp"
#include "HuskVRTrackingSnapshot.hpp"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstring>

extern "C" void *husk_vr_metal_test_queue(void);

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
    assert(extensionCount == 1);
    XrExtensionProperties extensionProperties{};
    extensionProperties.type = XR_TYPE_EXTENSION_PROPERTIES;
    assert(enumerateExtensions(nullptr, 1, &extensionCount, &extensionProperties) == XR_SUCCESS);
    assert(extensionCount == 1);
    assert(std::strcmp(extensionProperties.extensionName, XR_KHR_METAL_ENABLE_EXTENSION_NAME) == 0);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(
               XR_NULL_HANDLE, "xrCreateInstance", &rawFunction) == XR_SUCCESS);
    auto createInstance = reinterpret_cast<PFN_xrCreateInstance>(rawFunction);

    XrInstanceCreateInfo createInfo{};
    createInfo.type = XR_TYPE_INSTANCE_CREATE_INFO;
    createInfo.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    const char *enabledExtensions[] = {XR_KHR_METAL_ENABLE_EXTENSION_NAME};
    createInfo.enabledExtensionCount = 1;
    createInfo.enabledExtensionNames = enabledExtensions;
    XrInstance instance = XR_NULL_HANDLE;
    assert(createInstance(&createInfo, &instance) == XR_SUCCESS);
    assert(instance != XR_NULL_HANDLE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrGetMetalGraphicsRequirementsKHR", &rawFunction) == XR_SUCCESS);
    auto getMetalRequirements = reinterpret_cast<PFN_xrGetMetalGraphicsRequirementsKHR>(rawFunction);
    XrGraphicsRequirementsMetalKHR metalRequirements{};
    metalRequirements.type = XR_TYPE_GRAPHICS_REQUIREMENTS_METAL_KHR;
    assert(getMetalRequirements(instance, 7, &metalRequirements) == XR_ERROR_SYSTEM_INVALID);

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
    descriptor.headsetCalibration.cameraFromHeadPosition[2] = 0.10f;
    descriptor.headsetCalibration.ipdMeters = 0.064f;
    descriptor.headsetCalibration.fovLeft = -0.75f;
    descriptor.headsetCalibration.fovRight = 0.75f;
    descriptor.headsetCalibration.fovUp = 0.70f;
    descriptor.headsetCalibration.fovDown = -0.70f;
    descriptor.headsetCalibration.eyeWidth = 1200;
    descriptor.headsetCalibration.eyeHeight = 1200;
    descriptor.headsetCalibration.cameraToHeadTransformVerified = true;
    descriptor.headsetCalibration.opticalCalibrationVerified = true;
    auto invalidDescriptor = descriptor;
    invalidDescriptor.positionTracking = false;
    assert(!husk::vr::openxr::publishVerifiedSystemDescriptor(invalidDescriptor));
    assert(husk::vr::openxr::publishVerifiedSystemDescriptor(descriptor));

    assert(getSystem(instance, &systemInfo, &systemId) == XR_SUCCESS);
    assert(systemId == descriptor.systemId);
    metalRequirements = {};
    metalRequirements.type = XR_TYPE_GRAPHICS_REQUIREMENTS_METAL_KHR;
    assert(getMetalRequirements(instance, systemId, &metalRequirements) == XR_SUCCESS);
    assert(metalRequirements.metalDevice != nullptr);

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
    assert(request.getInstanceProcAddr(instance, "xrGetViewConfigurationProperties", &rawFunction) == XR_SUCCESS);
    auto getViewProperties =
        reinterpret_cast<PFN_xrGetViewConfigurationProperties>(rawFunction);
    XrViewConfigurationProperties viewProperties{};
    viewProperties.type = XR_TYPE_VIEW_CONFIGURATION_PROPERTIES;
    assert(getViewProperties(instance, systemId, viewConfig, &viewProperties) == XR_SUCCESS);
    assert(viewProperties.viewConfigurationType == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO);
    assert(viewProperties.fovMutable == XR_FALSE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateEnvironmentBlendModes", &rawFunction) == XR_SUCCESS);
    auto enumerateBlendModes = reinterpret_cast<PFN_xrEnumerateEnvironmentBlendModes>(rawFunction);
    XrEnvironmentBlendMode blendMode{};
    uint32_t blendCount = 0;
    assert(enumerateBlendModes(instance, systemId, viewConfig, 1, &blendCount, &blendMode) == XR_SUCCESS);
    assert(blendCount == 1 && blendMode == XR_ENVIRONMENT_BLEND_MODE_OPAQUE);


    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrCreateSession", &rawFunction) == XR_SUCCESS);
    auto createSession = reinterpret_cast<PFN_xrCreateSession>(rawFunction);
    XrSessionCreateInfo sessionCreateInfo{};
    sessionCreateInfo.type = XR_TYPE_SESSION_CREATE_INFO;
    sessionCreateInfo.systemId = systemId;
    XrGraphicsBindingMetalKHR metalBinding{};
    metalBinding.type = XR_TYPE_GRAPHICS_BINDING_METAL_KHR;
    metalBinding.commandQueue = husk_vr_metal_test_queue();
    sessionCreateInfo.next = &metalBinding;
    XrSession session = XR_NULL_HANDLE;
    assert(createSession(instance, &sessionCreateInfo, &session) == XR_SUCCESS);
    assert(session != XR_NULL_HANDLE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateSwapchainFormats", &rawFunction) == XR_SUCCESS);
    auto enumerateSwapchainFormats = reinterpret_cast<PFN_xrEnumerateSwapchainFormats>(rawFunction);
    uint32_t formatCount = 0;
    assert(enumerateSwapchainFormats(session, 0, &formatCount, nullptr) == XR_SUCCESS);
    assert(formatCount == 2);
    int64_t swapchainFormats[2]{};
    assert(enumerateSwapchainFormats(session, 2, &formatCount, swapchainFormats) == XR_SUCCESS);
    assert(swapchainFormats[0] == 80);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrCreateSwapchain", &rawFunction) == XR_SUCCESS);
    auto createSwapchain = reinterpret_cast<PFN_xrCreateSwapchain>(rawFunction);
    XrSwapchainCreateInfo swapchainInfo{};
    swapchainInfo.type = XR_TYPE_SWAPCHAIN_CREATE_INFO;
    swapchainInfo.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    swapchainInfo.format = swapchainFormats[0];
    swapchainInfo.sampleCount = 1;
    swapchainInfo.width = 1200;
    swapchainInfo.height = 1200;
    swapchainInfo.faceCount = 1;
    swapchainInfo.arraySize = 2;
    swapchainInfo.mipCount = 1;
    XrSwapchain swapchain = XR_NULL_HANDLE;
    assert(createSwapchain(session, &swapchainInfo, &swapchain) == XR_SUCCESS);
    assert(swapchain != XR_NULL_HANDLE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateSwapchainImages", &rawFunction) == XR_SUCCESS);
    auto enumerateSwapchainImages = reinterpret_cast<PFN_xrEnumerateSwapchainImages>(rawFunction);
    uint32_t swapchainImageCount = 0;
    assert(enumerateSwapchainImages(swapchain, 0, &swapchainImageCount, nullptr) == XR_SUCCESS);
    assert(swapchainImageCount == 3);
    XrSwapchainImageMetalKHR metalImages[3]{};
    for (auto &image : metalImages) image.type = XR_TYPE_SWAPCHAIN_IMAGE_METAL_KHR;
    assert(enumerateSwapchainImages(swapchain, 3, &swapchainImageCount,
        reinterpret_cast<XrSwapchainImageBaseHeader *>(metalImages)) == XR_SUCCESS);
    assert(metalImages[0].texture != nullptr);
    assert(metalImages[1].texture != nullptr);
    assert(metalImages[2].texture != nullptr);
    assert(metalImages[0].texture != metalImages[1].texture);
    assert(metalImages[1].texture != metalImages[2].texture);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrAcquireSwapchainImage", &rawFunction) == XR_SUCCESS);
    auto acquireSwapchainImage = reinterpret_cast<PFN_xrAcquireSwapchainImage>(rawFunction);
    XrSwapchainImageAcquireInfo acquireInfo{};
    acquireInfo.type = XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO;
    uint32_t acquiredIndex = 99;
    assert(acquireSwapchainImage(swapchain, &acquireInfo, &acquiredIndex) == XR_SUCCESS);
    assert(acquiredIndex < swapchainImageCount);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrWaitSwapchainImage", &rawFunction) == XR_SUCCESS);
    auto waitSwapchainImage = reinterpret_cast<PFN_xrWaitSwapchainImage>(rawFunction);
    XrSwapchainImageWaitInfo swapchainWaitInfo{};
    swapchainWaitInfo.type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO;
    swapchainWaitInfo.timeout = XR_INFINITE_DURATION;
    assert(waitSwapchainImage(swapchain, &swapchainWaitInfo) == XR_SUCCESS);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrReleaseSwapchainImage", &rawFunction) == XR_SUCCESS);
    auto releaseSwapchainImage = reinterpret_cast<PFN_xrReleaseSwapchainImage>(rawFunction);
    XrSwapchainImageReleaseInfo releaseInfo{};
    releaseInfo.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
    assert(releaseSwapchainImage(swapchain, &releaseInfo) == XR_SUCCESS);
    int displayLayerToken = 0;
    husk_vr_metal_attach_layer(&displayLayerToken);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrPollEvent", &rawFunction) == XR_SUCCESS);
    auto pollEvent = reinterpret_cast<PFN_xrPollEvent>(rawFunction);
    XrEventDataBuffer eventBuffer{};
    eventBuffer.type = XR_TYPE_EVENT_DATA_BUFFER;
    assert(pollEvent(instance, &eventBuffer) == XR_SUCCESS);
    auto readyEvent = reinterpret_cast<const XrEventDataSessionStateChanged*>(&eventBuffer);
    assert(readyEvent->type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED);
    assert(readyEvent->session == session && readyEvent->state == XR_SESSION_STATE_READY);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrBeginSession", &rawFunction) == XR_SUCCESS);
    auto beginSession = reinterpret_cast<PFN_xrBeginSession>(rawFunction);
    XrSessionBeginInfo beginInfo{};
    beginInfo.type = XR_TYPE_SESSION_BEGIN_INFO;
    beginInfo.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    assert(beginSession(session, &beginInfo) == XR_SUCCESS);
    assert(beginSession(session, &beginInfo) == XR_ERROR_SESSION_NOT_READY);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrWaitFrame", &rawFunction) == XR_SUCCESS);
    auto waitFrame = reinterpret_cast<PFN_xrWaitFrame>(rawFunction);
    XrFrameWaitInfo waitInfo{};
    waitInfo.type = XR_TYPE_FRAME_WAIT_INFO;
    XrFrameState frameState{};
    frameState.type = XR_TYPE_FRAME_STATE;
    assert(waitFrame(session, &waitInfo, &frameState) == XR_SUCCESS);
    assert(frameState.predictedDisplayTime > 0);
    assert(frameState.predictedDisplayPeriod > 0);
    assert(frameState.shouldRender == XR_TRUE);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrBeginFrame", &rawFunction) == XR_SUCCESS);
    auto beginFrame = reinterpret_cast<PFN_xrBeginFrame>(rawFunction);
    XrFrameBeginInfo frameBeginInfo{};
    frameBeginInfo.type = XR_TYPE_FRAME_BEGIN_INFO;
    assert(beginFrame(session, &frameBeginInfo) == XR_SUCCESS);
    assert(beginFrame(session, &frameBeginInfo) == XR_ERROR_CALL_ORDER_INVALID);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEndFrame", &rawFunction) == XR_SUCCESS);
    auto endFrame = reinterpret_cast<PFN_xrEndFrame>(rawFunction);
    XrFrameEndInfo frameEndInfo{};
    frameEndInfo.type = XR_TYPE_FRAME_END_INFO;
    frameEndInfo.displayTime = frameState.predictedDisplayTime;
    frameEndInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEnumerateReferenceSpaces", &rawFunction) == XR_SUCCESS);
    auto enumerateSpaces = reinterpret_cast<PFN_xrEnumerateReferenceSpaces>(rawFunction);
    uint32_t referenceSpaceCount = 0;
    assert(enumerateSpaces(session, 0, &referenceSpaceCount, nullptr) == XR_SUCCESS);
    assert(referenceSpaceCount == 2);
    XrReferenceSpaceType referenceSpaceTypes[2]{};
    assert(enumerateSpaces(session, 2, &referenceSpaceCount, referenceSpaceTypes) == XR_SUCCESS);
    assert(referenceSpaceTypes[0] == XR_REFERENCE_SPACE_TYPE_VIEW);
    assert(referenceSpaceTypes[1] == XR_REFERENCE_SPACE_TYPE_LOCAL);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrCreateReferenceSpace", &rawFunction) == XR_SUCCESS);
    auto createReferenceSpace = reinterpret_cast<PFN_xrCreateReferenceSpace>(rawFunction);
    XrReferenceSpaceCreateInfo referenceCreateInfo{};
    referenceCreateInfo.type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO;
    referenceCreateInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    referenceCreateInfo.poseInReferenceSpace.orientation.w = 1.0f;
    XrSpace localOrigin = XR_NULL_HANDLE;
    assert(createReferenceSpace(session, &referenceCreateInfo, &localOrigin) == XR_SUCCESS);
    referenceCreateInfo.poseInReferenceSpace.position.x = 1.0f;
    XrSpace offsetLocal = XR_NULL_HANDLE;
    assert(createReferenceSpace(session, &referenceCreateInfo, &offsetLocal) == XR_SUCCESS);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrLocateViews", &rawFunction) == XR_SUCCESS);
    auto locateViews = reinterpret_cast<PFN_xrLocateViews>(rawFunction);
    XrViewLocateInfo locateInfo{};
    locateInfo.type = XR_TYPE_VIEW_LOCATE_INFO;
    locateInfo.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    locateInfo.displayTime = frameState.predictedDisplayTime;
    locateInfo.space = localOrigin;
    XrViewState locatedState{};
    locatedState.type = XR_TYPE_VIEW_STATE;
    XrView locatedViews[2]{};
    locatedViews[0].type = XR_TYPE_VIEW;
    locatedViews[1].type = XR_TYPE_VIEW;
    uint32_t locatedCount = 0;
    assert(locateViews(session, &locateInfo, &locatedState, 2, &locatedCount,
                       locatedViews) == XR_ERROR_TIME_INVALID);
    HuskVRPose testTrackingPose{};
    testTrackingPose.orientation[3] = 1.0f;
    testTrackingPose.position[0] = 1.0f;
    testTrackingPose.position[1] = 2.0f;
    testTrackingPose.position[2] = 3.0f;
    testTrackingPose.timestamp_ns = static_cast<uint64_t>(frameState.predictedDisplayTime);
    testTrackingPose.orientation_valid = 1;
    testTrackingPose.position_valid = 1;
    assert(husk::vr::openxr::publishTrackingSnapshot(
        testTrackingPose, frameState.predictedDisplayTime));
    assert(locateViews(session, &locateInfo, &locatedState, 1, &locatedCount,
                       locatedViews) == XR_ERROR_SIZE_INSUFFICIENT);
    assert(locatedCount == 2);
    assert(locateViews(session, &locateInfo, &locatedState, 2, &locatedCount,
                       locatedViews) == XR_SUCCESS);
    assert(locatedCount == 2);
    assert((locatedState.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) != 0);
    assert((locatedState.viewStateFlags & XR_VIEW_STATE_POSITION_TRACKED_BIT) != 0);
    assert(std::fabs(locatedViews[0].pose.position.x - 0.968f) < 1.0e-4f);
    assert(std::fabs(locatedViews[1].pose.position.x - 1.032f) < 1.0e-4f);
    assert(std::fabs(locatedViews[1].pose.position.x -
                     locatedViews[0].pose.position.x - 0.064f) < 1.0e-4f);
    assert(std::fabs(locatedViews[0].pose.position.z - 3.10f) < 1.0e-4f);
    assert(std::fabs(locatedViews[0].fov.angleLeft + 0.75f) < 1.0e-5f);
    HuskVRPose ignoredStalePose{};
    assert(!husk::vr::openxr::copyTrackingSnapshotAt(
        frameState.predictedDisplayTime + 200000000, ignoredStalePose));

    locateInfo.space = offsetLocal;
    assert(locateViews(session, &locateInfo, &locatedState, 2, &locatedCount,
                       locatedViews) == XR_SUCCESS);
    assert(std::fabs(locatedViews[0].pose.position.x + 0.032f) < 1.0e-4f);
    assert(std::fabs(locatedViews[1].pose.position.x - 0.032f) < 1.0e-4f);

    referenceCreateInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    referenceCreateInfo.poseInReferenceSpace.position.x = 0.0f;
    XrSpace viewSpace = XR_NULL_HANDLE;
    assert(createReferenceSpace(session, &referenceCreateInfo, &viewSpace) == XR_SUCCESS);
    locateInfo.space = viewSpace;
    assert(locateViews(session, &locateInfo, &locatedState, 2, &locatedCount,
                       locatedViews) == XR_SUCCESS);
    assert(std::fabs(locatedViews[0].pose.position.x + 0.032f) < 1.0e-4f);
    assert(std::fabs(locatedViews[1].pose.position.x - 0.032f) < 1.0e-4f);

    XrCompositionLayerProjectionView projectionViews[2]{};
    for (auto &view : projectionViews) view.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
    projectionViews[0].subImage.swapchain = swapchain;
    projectionViews[0].subImage.imageRect.extent = {1200, 1200};
    projectionViews[0].subImage.imageArrayIndex = 0;
    projectionViews[1].subImage.swapchain = swapchain;
    projectionViews[1].subImage.imageRect.extent = {1200, 1200};
    projectionViews[1].subImage.imageArrayIndex = 1;
    XrCompositionLayerProjection projection{};
    projection.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION;
    projection.space = localOrigin;
    projection.viewCount = 2;
    projection.views = projectionViews;
    const XrCompositionLayerBaseHeader *projectionHeader =
        reinterpret_cast<const XrCompositionLayerBaseHeader *>(&projection);
    frameEndInfo.layerCount = 1;
    frameEndInfo.layers = &projectionHeader;
    assert(endFrame(session, &frameEndInfo) == XR_SUCCESS);
    frameEndInfo.layerCount = 0;
    frameEndInfo.layers = nullptr;
    assert(endFrame(session, &frameEndInfo) == XR_ERROR_CALL_ORDER_INVALID);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrDestroySwapchain", &rawFunction) == XR_SUCCESS);
    auto destroySwapchain = reinterpret_cast<PFN_xrDestroySwapchain>(rawFunction);
    assert(destroySwapchain(swapchain) == XR_SUCCESS);

    referenceCreateInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
    XrSpace unsupportedSpace = XR_NULL_HANDLE;
    assert(createReferenceSpace(session, &referenceCreateInfo, &unsupportedSpace) ==
           XR_ERROR_REFERENCE_SPACE_UNSUPPORTED);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrLocateSpace", &rawFunction) == XR_SUCCESS);
    auto locateSpace = reinterpret_cast<PFN_xrLocateSpace>(rawFunction);
    XrSpaceLocation spaceLocation{};
    spaceLocation.type = XR_TYPE_SPACE_LOCATION;
    assert(locateSpace(offsetLocal, localOrigin, frameState.predictedDisplayTime,
                       &spaceLocation) == XR_SUCCESS);
    assert((spaceLocation.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0);
    assert((spaceLocation.locationFlags & XR_SPACE_LOCATION_POSITION_TRACKED_BIT) == 0);
    assert(std::fabs(spaceLocation.pose.position.x - 1.0f) < 0.0001f);
    spaceLocation = {};
    spaceLocation.type = XR_TYPE_SPACE_LOCATION;
    assert(locateSpace(localOrigin, offsetLocal, frameState.predictedDisplayTime,
                       &spaceLocation) == XR_SUCCESS);
    assert(std::fabs(spaceLocation.pose.position.x + 1.0f) < 0.0001f);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrDestroySpace", &rawFunction) == XR_SUCCESS);
    auto destroySpace = reinterpret_cast<PFN_xrDestroySpace>(rawFunction);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrRequestExitSession", &rawFunction) == XR_SUCCESS);
    auto requestExitSession = reinterpret_cast<PFN_xrRequestExitSession>(rawFunction);
    assert(requestExitSession(session) == XR_SUCCESS);

    eventBuffer = {};
    eventBuffer.type = XR_TYPE_EVENT_DATA_BUFFER;
    assert(pollEvent(instance, &eventBuffer) == XR_SUCCESS);
    auto syncEvent = reinterpret_cast<const XrEventDataSessionStateChanged*>(&eventBuffer);
    assert(syncEvent->session == session && syncEvent->state == XR_SESSION_STATE_SYNCHRONIZED);
    eventBuffer = {};
    eventBuffer.type = XR_TYPE_EVENT_DATA_BUFFER;
    assert(pollEvent(instance, &eventBuffer) == XR_SUCCESS);
    auto stoppingEvent = reinterpret_cast<const XrEventDataSessionStateChanged*>(&eventBuffer);
    assert(stoppingEvent->session == session && stoppingEvent->state == XR_SESSION_STATE_STOPPING);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrEndSession", &rawFunction) == XR_SUCCESS);
    auto endSession = reinterpret_cast<PFN_xrEndSession>(rawFunction);
    assert(endSession(session) == XR_SUCCESS);
    eventBuffer = {};
    eventBuffer.type = XR_TYPE_EVENT_DATA_BUFFER;
    assert(pollEvent(instance, &eventBuffer) == XR_SUCCESS);
    auto exitingEvent = reinterpret_cast<const XrEventDataSessionStateChanged*>(&eventBuffer);
    assert(exitingEvent->session == session && exitingEvent->state == XR_SESSION_STATE_EXITING);

    rawFunction = nullptr;
    assert(request.getInstanceProcAddr(instance, "xrDestroySession", &rawFunction) == XR_SUCCESS);
    auto destroySession = reinterpret_cast<PFN_xrDestroySession>(rawFunction);
    assert(destroySession(session) == XR_ERROR_CALL_ORDER_INVALID);
    assert(destroySpace(viewSpace) == XR_SUCCESS);
    assert(destroySpace(offsetLocal) == XR_SUCCESS);
    assert(destroySpace(localOrigin) == XR_SUCCESS);
    assert(destroySpace(localOrigin) == XR_ERROR_HANDLE_INVALID);
    assert(destroySession(session) == XR_SUCCESS);
    husk_vr_metal_detach_layer(&displayLayerToken);
    assert(destroySession(session) == XR_ERROR_HANDLE_INVALID);

    systemInfo.formFactor = static_cast<XrFormFactor>(0);
    assert(getSystem(instance, &systemInfo, &systemId) == XR_ERROR_FORM_FACTOR_UNSUPPORTED);
    assert(systemId == XR_NULL_SYSTEM_ID);
    husk::vr::openxr::clearSystemDescriptor();
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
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
