/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_SYSTEM_PROVIDER_HPP
#define HUSK_VR_SYSTEM_PROVIDER_HPP

#include "OpenXR/openxr.h"
#include "HuskVRHeadsetCalibration.hpp"

namespace husk::vr::openxr {

/*
 * A SystemDescriptor may be published only after the phone viewer's optical
 * calibration and the complete tracking-to-eye transform have been validated.
 * The test suite uses a synthetic descriptor solely to exercise dispatch.
 */
struct SystemDescriptor final {
    XrSystemId systemId = 1;
    uint32_t vendorId = 0;
    char systemName[XR_MAX_SYSTEM_NAME_SIZE] = {};
    uint32_t maxSwapchainImageWidth = 0;
    uint32_t maxSwapchainImageHeight = 0;
    uint32_t maxLayerCount = 0;
    uint32_t recommendedEyeWidth = 0;
    uint32_t recommendedEyeHeight = 0;
    uint32_t maxEyeWidth = 0;
    uint32_t maxEyeHeight = 0;
    uint32_t recommendedSampleCount = 1;
    uint32_t maxSampleCount = 1;
    bool orientationTracking = false;
    bool positionTracking = false;
    bool stereoPresentation = false;
    bool calibrationVerified = false;
    HeadsetCalibration headsetCalibration{};
};

bool publishVerifiedSystemDescriptor(const SystemDescriptor& descriptor) noexcept;
void clearSystemDescriptor() noexcept;
bool copySystemDescriptor(SystemDescriptor& descriptor) noexcept;

} // namespace husk::vr::openxr

#endif /* HUSK_VR_SYSTEM_PROVIDER_HPP */
