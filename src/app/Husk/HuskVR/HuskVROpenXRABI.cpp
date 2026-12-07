/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVROpenXRABI.hpp"

#include <cstddef>

namespace husk::vr::openxr {

static_assert(XR_CURRENT_LOADER_RUNTIME_VERSION == 1,
              "Update the Husk adapter when Khronos changes the runtime ABI");
static_assert(XR_RUNTIME_INFO_STRUCT_VERSION == 1,
              "Update the Husk adapter when Khronos changes runtime request structs");
static_assert(sizeof(void*) == 8,
              "Husk's current iOS target is arm64-only");
static_assert(sizeof(XrNegotiateLoaderInfo) == 40,
              "Unexpected arm64 XrNegotiateLoaderInfo layout");
static_assert(sizeof(XrNegotiateRuntimeRequest) == 40,
              "Unexpected arm64 XrNegotiateRuntimeRequest layout");
static_assert(offsetof(XrNegotiateRuntimeRequest, getInstanceProcAddr) >
                  offsetof(XrNegotiateRuntimeRequest, runtimeApiVersion),
              "Unexpected Khronos runtime request field ordering");

bool loaderInfoSupportsRuntimeInterfaceV1(
    const XrNegotiateLoaderInfo* loaderInfo) noexcept {
    if (loaderInfo == nullptr) return false;
    if (loaderInfo->structType != XR_LOADER_INTERFACE_STRUCT_LOADER_INFO) {
        return false;
    }
    if (loaderInfo->structVersion != XR_LOADER_INFO_STRUCT_VERSION) {
        return false;
    }
    if (loaderInfo->structSize < sizeof(XrNegotiateLoaderInfo)) {
        return false;
    }

    return loaderInfo->minInterfaceVersion <= XR_CURRENT_LOADER_RUNTIME_VERSION &&
           loaderInfo->maxInterfaceVersion >= XR_CURRENT_LOADER_RUNTIME_VERSION;
}

} // namespace husk::vr::openxr
