/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVROpenXRABI.hpp"
#include "HuskVRSystemProvider.hpp"
#include "HuskVRSessionFrameLoop.hpp"
#include "HuskVRTrackingSnapshot.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <cstring>
#include <mutex>
#include <new>
#include <unordered_map>
#include <unordered_set>

struct XrInstance_T { uint64_t magic; };
struct XrSession_T {
    XrInstance instance;
    husk::vr::openxr::SessionFrameLoop frameLoop;
    XrSessionState state;
    husk::vr::openxr::FrameTiming lastFrame{};
};
struct XrSpace_T {
    XrSession session;
    XrReferenceSpaceType type;
    XrPosef poseInReferenceSpace;
};

namespace {
constexpr uint64_t kInstanceMagic = 0x4855534B58523131ULL;
constexpr XrVersion kRuntimeApiVersion = XR_MAKE_VERSION(1, 1, 0);
constexpr char kRuntimeName[] = "Husk OpenXR Runtime";

std::mutex gInstanceMutex;
std::unordered_set<XrInstance> gInstances;
std::mutex gSessionMutex;
std::unordered_set<XrSession> gSessions;
std::unordered_set<XrSpace> gSpaces;
std::unordered_map<XrInstance, std::deque<XrEventDataSessionStateChanged>> gSessionEvents;

int64_t monotonicNowNs() noexcept {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
}

bool isKnownSpace(XrSpace space) noexcept {
    if (space == XR_NULL_HANDLE) return false;
    std::lock_guard<std::mutex> lock(gSessionMutex);
    return gSpaces.find(space) != gSpaces.end();
}

bool isKnownSession(XrSession session) noexcept {
    if (session == XR_NULL_HANDLE) return false;
    std::lock_guard<std::mutex> lock(gSessionMutex);
    return gSessions.find(session) != gSessions.end();
}

void queueSessionState(XrSession session, XrSessionState state) {
    XrEventDataSessionStateChanged event{};
    event.type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED;
    event.session = session;
    event.state = state;
    event.time = monotonicNowNs();
    std::lock_guard<std::mutex> lock(gSessionMutex);
    auto found = gSessionEvents.find(session->instance);
    if (found != gSessionEvents.end()) found->second.push_back(event);
    session->state = state;
}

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
        std::lock_guard<std::mutex> sessionLock(gSessionMutex);
        for (XrSession session : gSessions) {
            if (session->instance == instance) return XR_ERROR_CALL_ORDER_INVALID;
        }
        gSessionEvents.erase(instance);
    }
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

XrPosef inversePose(const XrPosef& pose) noexcept;
XrPosef composePose(const XrPosef& a, const XrPosef& b) noexcept;

XrResult XRAPI_CALL huskLocateViews(
    XrSession session, const XrViewLocateInfo* locateInfo,
    XrViewState* viewState, uint32_t capacity, uint32_t* count,
    XrView* views) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (session->state != XR_SESSION_STATE_SYNCHRONIZED ||
        session->frameLoop.framePhase() == husk::vr::openxr::FramePhase::Idle)
        return XR_ERROR_SESSION_NOT_RUNNING;
    if (locateInfo == nullptr || viewState == nullptr || count == nullptr ||
        locateInfo->type != XR_TYPE_VIEW_LOCATE_INFO ||
        locateInfo->next != nullptr ||
        viewState->type != XR_TYPE_VIEW_STATE || viewState->next != nullptr ||
        (capacity != 0 && views == nullptr)) return XR_ERROR_VALIDATION_FAILURE;
    if (locateInfo->viewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    if (locateInfo->displayTime <= 0 ||
        locateInfo->displayTime != session->lastFrame.predictedDisplayTimeNs)
        return XR_ERROR_TIME_INVALID;
    if (!isKnownSpace(locateInfo->space) || locateInfo->space->session != session)
        return XR_ERROR_HANDLE_INVALID;
    *count = 2;
    viewState->viewStateFlags = 0;
    if (capacity == 0) return XR_SUCCESS;
    if (capacity < 2) return XR_ERROR_SIZE_INSUFFICIENT;
    for (uint32_t i = 0; i < 2; ++i) {
        if (views[i].type != XR_TYPE_VIEW || views[i].next != nullptr)
            return XR_ERROR_VALIDATION_FAILURE;
    }

    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor))
        return XR_ERROR_FORM_FACTOR_UNAVAILABLE;
    HuskVRPose trackingPose{};
    if (!husk::vr::openxr::copyTrackingSnapshotAt(locateInfo->displayTime, trackingPose))
        return XR_ERROR_TIME_INVALID;

    HuskVRView stereoViews[2]{};
    if (!husk::vr::openxr::buildCalibratedStereoViews(
            trackingPose, descriptor.headsetCalibration, stereoViews))
        return XR_ERROR_POSE_INVALID;

    XrPosef worldFromHead{};
    worldFromHead.orientation = {
        stereoViews[0].pose_orientation[0], stereoViews[0].pose_orientation[1],
        stereoViews[0].pose_orientation[2], stereoViews[0].pose_orientation[3]};
    worldFromHead.position = {
        (stereoViews[0].pose_position[0] + stereoViews[1].pose_position[0]) * 0.5f,
        (stereoViews[0].pose_position[1] + stereoViews[1].pose_position[1]) * 0.5f,
        (stereoViews[0].pose_position[2] + stereoViews[1].pose_position[2]) * 0.5f};

    XrPosef worldFromBase = locateInfo->space->poseInReferenceSpace;
    if (locateInfo->space->type == XR_REFERENCE_SPACE_TYPE_VIEW)
        worldFromBase = composePose(worldFromHead, worldFromBase);
    else if (locateInfo->space->type != XR_REFERENCE_SPACE_TYPE_LOCAL)
        return XR_ERROR_REFERENCE_SPACE_UNSUPPORTED;

    const XrPosef baseFromWorld = inversePose(worldFromBase);
    for (uint32_t i = 0; i < 2; ++i) {
        const XrPosef worldFromEye{
            {stereoViews[i].pose_orientation[0], stereoViews[i].pose_orientation[1],
             stereoViews[i].pose_orientation[2], stereoViews[i].pose_orientation[3]},
            {stereoViews[i].pose_position[0], stereoViews[i].pose_position[1],
             stereoViews[i].pose_position[2]}};
        const XrPosef eyeInBase = composePose(baseFromWorld, worldFromEye);
        views[i].pose = eyeInBase;
        views[i].fov = {stereoViews[i].fov_left, stereoViews[i].fov_right,
                        stereoViews[i].fov_up, stereoViews[i].fov_down};
    }
    viewState->viewStateFlags =
        XR_VIEW_STATE_ORIENTATION_VALID_BIT |
        XR_VIEW_STATE_POSITION_VALID_BIT |
        XR_VIEW_STATE_ORIENTATION_TRACKED_BIT |
        XR_VIEW_STATE_POSITION_TRACKED_BIT;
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



bool validPose(const XrPosef& pose) noexcept {
    const float qx = pose.orientation.x, qy = pose.orientation.y;
    const float qz = pose.orientation.z, qw = pose.orientation.w;
    const float norm = qx*qx + qy*qy + qz*qz + qw*qw;
    return std::isfinite(norm) && std::fabs(norm - 1.0f) < 0.01f &&
        std::isfinite(pose.position.x) && std::isfinite(pose.position.y) &&
        std::isfinite(pose.position.z);
}

XrQuaternionf multiplyQuaternion(const XrQuaternionf& a, const XrQuaternionf& b) noexcept {
    return {
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
        a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z
    };
}

XrVector3f rotateVector(const XrQuaternionf& q, const XrVector3f& v) noexcept {
    const XrQuaternionf p{v.x, v.y, v.z, 0.0f};
    const XrQuaternionf inverse{-q.x, -q.y, -q.z, q.w};
    const XrQuaternionf rotated = multiplyQuaternion(multiplyQuaternion(q, p), inverse);
    return {rotated.x, rotated.y, rotated.z};
}

XrPosef inversePose(const XrPosef& pose) noexcept {
    const XrQuaternionf inverse{-pose.orientation.x, -pose.orientation.y,
                               -pose.orientation.z, pose.orientation.w};
    const XrVector3f negative{-pose.position.x, -pose.position.y, -pose.position.z};
    const XrVector3f position = rotateVector(inverse, negative);
    return {inverse, position};
}

XrPosef composePose(const XrPosef& a, const XrPosef& b) noexcept {
    const XrVector3f translated = rotateVector(a.orientation, b.position);
    return {
        multiplyQuaternion(a.orientation, b.orientation),
        {a.position.x + translated.x, a.position.y + translated.y,
         a.position.z + translated.z}
    };
}

XrResult XRAPI_CALL huskEnumerateReferenceSpaces(
    XrSession session, uint32_t capacity, uint32_t* count,
    XrReferenceSpaceType* spaces) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (count == nullptr || (capacity != 0 && spaces == nullptr))
        return XR_ERROR_VALIDATION_FAILURE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor))
        return XR_ERROR_FORM_FACTOR_UNAVAILABLE;
    const uint32_t supported = descriptor.positionTracking ? 2u : 1u;
    *count = supported;
    if (capacity == 0) return XR_SUCCESS;
    if (capacity < supported) return XR_ERROR_SIZE_INSUFFICIENT;
    spaces[0] = XR_REFERENCE_SPACE_TYPE_VIEW;
    if (supported > 1) spaces[1] = XR_REFERENCE_SPACE_TYPE_LOCAL;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskCreateReferenceSpace(
    XrSession session, const XrReferenceSpaceCreateInfo* info, XrSpace* output) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (info == nullptr || output == nullptr ||
        info->type != XR_TYPE_REFERENCE_SPACE_CREATE_INFO || info->next != nullptr)
        return XR_ERROR_VALIDATION_FAILURE;
    *output = XR_NULL_HANDLE;
    if (!validPose(info->poseInReferenceSpace)) return XR_ERROR_POSE_INVALID;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor))
        return XR_ERROR_FORM_FACTOR_UNAVAILABLE;
    if (info->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL &&
        !descriptor.positionTracking) return XR_ERROR_REFERENCE_SPACE_UNSUPPORTED;
    if (info->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_VIEW &&
        info->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_LOCAL)
        return XR_ERROR_REFERENCE_SPACE_UNSUPPORTED;
    XrSpace space = new (std::nothrow) XrSpace_T{
        session, info->referenceSpaceType, info->poseInReferenceSpace};
    if (space == nullptr) return XR_ERROR_OUT_OF_MEMORY;
    try {
        std::lock_guard<std::mutex> lock(gSessionMutex);
        gSpaces.insert(space);
    } catch (...) {
        delete space;
        return XR_ERROR_OUT_OF_MEMORY;
    }
    *output = space;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskLocateSpace(
    XrSpace space, XrSpace baseSpace, XrTime time, XrSpaceLocation* location) {
    if (!isKnownSpace(space) || !isKnownSpace(baseSpace))
        return XR_ERROR_HANDLE_INVALID;
    if (location == nullptr || location->type != XR_TYPE_SPACE_LOCATION ||
        location->next != nullptr) return XR_ERROR_VALIDATION_FAILURE;
    if (space->session != baseSpace->session) return XR_ERROR_HANDLE_INVALID;
    if (time <= 0) return XR_ERROR_TIME_INVALID;
    location->locationFlags = 0;
    location->pose = XrPosef{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    if (space->type != baseSpace->type) return XR_SUCCESS;
    location->pose = composePose(inversePose(baseSpace->poseInReferenceSpace),
                                 space->poseInReferenceSpace);
    location->locationFlags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
                              XR_SPACE_LOCATION_POSITION_VALID_BIT;
    /* Valid static transform only; tracked bits require a live provider sample. */
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskDestroySpace(XrSpace space) {
    if (!isKnownSpace(space)) return XR_ERROR_HANDLE_INVALID;
    {
        std::lock_guard<std::mutex> lock(gSessionMutex);
        gSpaces.erase(space);
    }
    delete space;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskCreateSession(
    XrInstance instance, const XrSessionCreateInfo* info, XrSession* output) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (info == nullptr || output == nullptr ||
        info->type != XR_TYPE_SESSION_CREATE_INFO || info->next != nullptr)
        return XR_ERROR_VALIDATION_FAILURE;
    *output = XR_NULL_HANDLE;
    husk::vr::openxr::SystemDescriptor descriptor{};
    if (!husk::vr::openxr::copySystemDescriptor(descriptor) ||
        info->systemId != descriptor.systemId) return XR_ERROR_SYSTEM_INVALID;
    XrSession session = new (std::nothrow) XrSession_T{
        instance, husk::vr::openxr::SessionFrameLoop{}, XR_SESSION_STATE_READY, {}};
    if (session == nullptr) return XR_ERROR_OUT_OF_MEMORY;
    if (!session->frameLoop.create(info->systemId)) {
        delete session; return XR_ERROR_RUNTIME_FAILURE;
    }
    try {
        std::lock_guard<std::mutex> lock(gSessionMutex);
        gSessions.insert(session);
        gSessionEvents[instance].push_back(XrEventDataSessionStateChanged{
            XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED, nullptr, session,
            XR_SESSION_STATE_READY, monotonicNowNs()});
    } catch (...) {
        std::lock_guard<std::mutex> lock(gSessionMutex);
        gSessions.erase(session);
        delete session;
        return XR_ERROR_OUT_OF_MEMORY;
    }
    *output = session;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskDestroySession(XrSession session) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (session->state == XR_SESSION_STATE_SYNCHRONIZED ||
        session->state == XR_SESSION_STATE_VISIBLE ||
        session->state == XR_SESSION_STATE_FOCUSED ||
        session->frameLoop.framePhase() != husk::vr::openxr::FramePhase::Idle)
        return XR_ERROR_CALL_ORDER_INVALID;
    {
        std::lock_guard<std::mutex> lock(gSessionMutex);
        for (XrSpace space : gSpaces) {
            if (space->session == session) return XR_ERROR_CALL_ORDER_INVALID;
        }
        gSessions.erase(session);
        auto& events = gSessionEvents[session->instance];
        events.erase(std::remove_if(events.begin(), events.end(),
            [session](const XrEventDataSessionStateChanged& e) { return e.session == session; }),
            events.end());
    }
    session->frameLoop.destroy();
    delete session;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskBeginSession(
    XrSession session, const XrSessionBeginInfo* info) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (info == nullptr || info->type != XR_TYPE_SESSION_BEGIN_INFO || info->next != nullptr)
        return XR_ERROR_VALIDATION_FAILURE;
    if (info->primaryViewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    if (session->state != XR_SESSION_STATE_READY || !session->frameLoop.begin())
        return XR_ERROR_SESSION_NOT_READY;
    queueSessionState(session, XR_SESSION_STATE_SYNCHRONIZED);
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskRequestExitSession(XrSession session) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (session->state != XR_SESSION_STATE_SYNCHRONIZED ||
        !session->frameLoop.requestExit()) return XR_ERROR_SESSION_NOT_RUNNING;
    queueSessionState(session, XR_SESSION_STATE_STOPPING);
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskEndSession(XrSession session) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (session->state != XR_SESSION_STATE_STOPPING)
        return XR_ERROR_SESSION_NOT_STOPPING;
    if (!session->frameLoop.end()) return XR_ERROR_CALL_ORDER_INVALID;
    queueSessionState(session, XR_SESSION_STATE_EXITING);
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskWaitFrame(
    XrSession session, const XrFrameWaitInfo* info, XrFrameState* state) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (info == nullptr || state == nullptr ||
        info->type != XR_TYPE_FRAME_WAIT_INFO || info->next != nullptr ||
        state->type != XR_TYPE_FRAME_STATE || state->next != nullptr)
        return XR_ERROR_VALIDATION_FAILURE;
    if (session->state != XR_SESSION_STATE_SYNCHRONIZED)
        return XR_ERROR_SESSION_NOT_RUNNING;
    husk::vr::openxr::FrameTiming timing{};
    if (!session->frameLoop.waitFrame(monotonicNowNs(), timing))
        return XR_ERROR_CALL_ORDER_INVALID;
    session->lastFrame = timing;
    state->predictedDisplayTime = timing.predictedDisplayTimeNs;
    state->predictedDisplayPeriod = timing.predictedDisplayPeriodNs;
    /* No verified compositor is connected yet: timing is available, rendering is not. */
    state->shouldRender = XR_FALSE;
    return XR_SUCCESS;
}

XrResult XRAPI_CALL huskBeginFrame(
    XrSession session, const XrFrameBeginInfo* info) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (info == nullptr || info->type != XR_TYPE_FRAME_BEGIN_INFO || info->next != nullptr)
        return XR_ERROR_VALIDATION_FAILURE;
    if (session->state != XR_SESSION_STATE_SYNCHRONIZED)
        return XR_ERROR_SESSION_NOT_RUNNING;
    return session->frameLoop.beginFrame() ? XR_SUCCESS : XR_ERROR_CALL_ORDER_INVALID;
}

XrResult XRAPI_CALL huskEndFrame(
    XrSession session, const XrFrameEndInfo* info) {
    if (!isKnownSession(session)) return XR_ERROR_HANDLE_INVALID;
    if (info == nullptr || info->type != XR_TYPE_FRAME_END_INFO || info->next != nullptr)
        return XR_ERROR_VALIDATION_FAILURE;
    if (session->state != XR_SESSION_STATE_SYNCHRONIZED)
        return XR_ERROR_SESSION_NOT_RUNNING;
    if (info->environmentBlendMode != XR_ENVIRONMENT_BLEND_MODE_OPAQUE)
        return XR_ERROR_ENVIRONMENT_BLEND_MODE_UNSUPPORTED;
    if (info->layerCount != 0 || info->layers != nullptr)
        return XR_ERROR_LAYER_INVALID;
    if (info->displayTime != session->lastFrame.predictedDisplayTimeNs)
        return XR_ERROR_TIME_INVALID;
    return session->frameLoop.endFrame() ? XR_SUCCESS : XR_ERROR_CALL_ORDER_INVALID;
}

XrResult XRAPI_CALL huskPollEvent(
    XrInstance instance, XrEventDataBuffer* eventData) {
    if (!isKnownInstance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (eventData == nullptr || eventData->type != XR_TYPE_EVENT_DATA_BUFFER ||
        eventData->next != nullptr) {
        return XR_ERROR_VALIDATION_FAILURE;
    }
    {
        std::lock_guard<std::mutex> lock(gSessionMutex);
        auto found = gSessionEvents.find(instance);
        if (found != gSessionEvents.end() && !found->second.empty()) {
            const auto event = found->second.front();
            found->second.pop_front();
            std::memset(eventData, 0, sizeof(*eventData));
            std::memcpy(eventData, &event, sizeof(event));
            return XR_SUCCESS;
        }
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
    HUSK_MAP_INSTANCE("xrLocateViews", huskLocateViews)
    HUSK_MAP_INSTANCE("xrGetInstanceProperties", huskGetInstanceProperties)
    HUSK_MAP_INSTANCE("xrEnumerateReferenceSpaces", huskEnumerateReferenceSpaces)
    HUSK_MAP_INSTANCE("xrCreateReferenceSpace", huskCreateReferenceSpace)
    HUSK_MAP_INSTANCE("xrLocateSpace", huskLocateSpace)
    HUSK_MAP_INSTANCE("xrDestroySpace", huskDestroySpace)
    HUSK_MAP_INSTANCE("xrCreateSession", huskCreateSession)
    HUSK_MAP_INSTANCE("xrDestroySession", huskDestroySession)
    HUSK_MAP_INSTANCE("xrBeginSession", huskBeginSession)
    HUSK_MAP_INSTANCE("xrEndSession", huskEndSession)
    HUSK_MAP_INSTANCE("xrRequestExitSession", huskRequestExitSession)
    HUSK_MAP_INSTANCE("xrWaitFrame", huskWaitFrame)
    HUSK_MAP_INSTANCE("xrBeginFrame", huskBeginFrame)
    HUSK_MAP_INSTANCE("xrEndFrame", huskEndFrame)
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
