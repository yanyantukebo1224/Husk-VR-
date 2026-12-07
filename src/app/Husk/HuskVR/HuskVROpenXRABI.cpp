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

namespace {
constexpr XrVersion kRuntimeApiVersion = XR_MAKE_VERSION(1, 1, 0);

bool versionAtLeastIgnoringPatch(XrVersion lhs, XrVersion rhs) noexcept {
    const auto lhsMajor = XR_VERSION_MAJOR(lhs);
    const auto rhsMajor = XR_VERSION_MAJOR(rhs);
    if (lhsMajor != rhsMajor) return lhsMajor > rhsMajor;
    return XR_VERSION_MINOR(lhs) >= XR_VERSION_MINOR(rhs);
}

bool versionInRangeIgnoringPatch(
    XrVersion value, XrVersion minimum, XrVersion maximum) noexcept {
    return versionAtLeastIgnoringPatch(value, minimum) &&
           versionAtLeastIgnoringPatch(maximum, value);
}
} // namespace

bool loaderInfoSupportsRuntimeInterfaceV1(
    const XrNegotiateLoaderInfo* loaderInfo) noexcept {
    if (loaderInfo == nullptr) return false;
    if (loaderInfo->structType != XR_LOADER_INTERFACE_STRUCT_LOADER_INFO ||
        loaderInfo->structVersion != XR_LOADER_INFO_STRUCT_VERSION ||
        loaderInfo->structSize != sizeof(XrNegotiateLoaderInfo)) {
        return false;
    }

    return loaderInfo->minInterfaceVersion <= XR_CURRENT_LOADER_RUNTIME_VERSION &&
           loaderInfo->maxInterfaceVersion >= XR_CURRENT_LOADER_RUNTIME_VERSION &&
           versionInRangeIgnoringPatch(
               kRuntimeApiVersion, loaderInfo->minApiVersion, loaderInfo->maxApiVersion);
}

} // namespace husk::vr::openxr
