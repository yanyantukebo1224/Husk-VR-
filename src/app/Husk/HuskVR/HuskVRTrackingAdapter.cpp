/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRTrackingAdapter.hpp"

#include <cmath>

namespace husk::vr::openxr {

bool convertARKitPoseToHuskPose(
    const HuskVRARKitPose& source, HuskVRPose& destination) noexcept {
    if (source.tracking_state != HUSK_VR_ARKIT_TRACKING_NORMAL ||
        source.orientation_valid == 0 || source.position_valid == 0 ||
        source.timestamp_ns == 0) return false;

    float normSquared = 0.0f;
    for (float value : source.orientation_xyzw) {
        if (!std::isfinite(value)) return false;
        normSquared += value * value;
    }
    if (!std::isfinite(normSquared) || normSquared < 1.0e-8f) return false;
    for (float value : source.position_xyz) {
        if (!std::isfinite(value)) return false;
    }

    const float inverseNorm = 1.0f / std::sqrt(normSquared);
    HuskVRPose result{};
    for (uint32_t i = 0; i < 4; ++i) {
        result.orientation[i] = source.orientation_xyzw[i] * inverseNorm;
    }
    for (uint32_t i = 0; i < 3; ++i) {
        result.position[i] = source.position_xyz[i];
    }
    result.timestamp_ns = source.timestamp_ns;
    result.orientation_valid = 1;
    result.position_valid = 1;
    destination = result;
    return true;
}

} // namespace husk::vr::openxr
