/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_HEADSET_CALIBRATION_HPP
#define HUSK_VR_HEADSET_CALIBRATION_HPP

#include "HuskVRTypes.h"

namespace husk::vr::openxr {

/*
 * Calibration values are measured for one specific phone + viewer + mounting
 * orientation. Angles follow XrFovf: left/down are negative; right/up positive.
 * cameraFromHead is the calibrated head-center transform expressed in the
 * ARKit camera coordinate system.
 */
struct HeadsetCalibration final {
    float cameraFromHeadOrientation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float cameraFromHeadPosition[3] = {};
    float ipdMeters = 0.0f;
    float fovLeft = 0.0f;
    float fovRight = 0.0f;
    float fovUp = 0.0f;
    float fovDown = 0.0f;
    uint32_t eyeWidth = 0;
    uint32_t eyeHeight = 0;
    bool cameraToHeadTransformVerified = false;
    bool opticalCalibrationVerified = false;
};

bool validateHeadsetCalibration(const HeadsetCalibration& calibration) noexcept;

/* Converts an ARKit camera pose to calibrated head-center and left/right eye poses. */
bool buildCalibratedStereoViews(
    const HuskVRPose& cameraPose,
    const HeadsetCalibration& calibration,
    HuskVRView outViews[2]) noexcept;

} // namespace husk::vr::openxr

#endif /* HUSK_VR_HEADSET_CALIBRATION_HPP */
