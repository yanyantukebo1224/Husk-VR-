/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRSystemProvider.hpp"

#include <cstring>
#include <mutex>

namespace husk::vr::openxr {
namespace {
std::mutex gSystemMutex;
SystemDescriptor gSystemDescriptor{};
bool gSystemAvailable = false;

bool descriptorIsValid(const SystemDescriptor& d) noexcept {
    if (!d.calibrationVerified || !d.stereoPresentation ||
        !d.orientationTracking || !d.positionTracking) return false;
    if (d.systemId == XR_NULL_SYSTEM_ID || d.systemName[0] == '\0') return false;
    if (std::memchr(d.systemName, '\0', sizeof(d.systemName)) == nullptr) return false;
    if (d.maxSwapchainImageWidth == 0 || d.maxSwapchainImageHeight == 0 ||
        d.maxLayerCount == 0) return false;
    if (d.recommendedEyeWidth == 0 || d.recommendedEyeHeight == 0 ||
        d.maxEyeWidth < d.recommendedEyeWidth ||
        d.maxEyeHeight < d.recommendedEyeHeight) return false;
    if (d.recommendedSampleCount == 0 ||
        d.maxSampleCount < d.recommendedSampleCount) return false;
    if (d.recommendedEyeWidth > d.maxSwapchainImageWidth ||
        d.recommendedEyeHeight > d.maxSwapchainImageHeight) return false;
    if (!validateHeadsetCalibration(d.headsetCalibration) ||
        d.headsetCalibration.eyeWidth != d.recommendedEyeWidth ||
        d.headsetCalibration.eyeHeight != d.recommendedEyeHeight) return false;
    return true;
}
} // namespace

bool publishVerifiedSystemDescriptor(const SystemDescriptor& descriptor) noexcept {
    if (!descriptorIsValid(descriptor)) return false;
    std::lock_guard<std::mutex> lock(gSystemMutex);
    gSystemDescriptor = descriptor;
    gSystemAvailable = true;
    return true;
}

void clearSystemDescriptor() noexcept {
    std::lock_guard<std::mutex> lock(gSystemMutex);
    gSystemDescriptor = {};
    gSystemAvailable = false;
}

bool copySystemDescriptor(SystemDescriptor& descriptor) noexcept {
    std::lock_guard<std::mutex> lock(gSystemMutex);
    if (!gSystemAvailable) return false;
    descriptor = gSystemDescriptor;
    return true;
}

} // namespace husk::vr::openxr
