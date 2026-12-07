#include "HuskVROpenXRABI.hpp"
#include "HuskVRARKitProvider.h"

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

    systemInfo.formFactor = static_cast<XrFormFactor>(0);
    assert(getSystem(instance, &systemInfo, &systemId) == XR_ERROR_FORM_FACTOR_UNSUPPORTED);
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
    assert(request.getInstanceProcAddr(instance, "xrDestroyInstance", &rawFunction) ==
           XR_ERROR_HANDLE_INVALID);

    return 0;
}
