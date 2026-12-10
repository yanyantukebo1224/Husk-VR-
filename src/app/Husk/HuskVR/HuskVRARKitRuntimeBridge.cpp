/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRARKitRuntimeBridge.h"

#include "HuskVRTrackingAdapter.hpp"
#include "HuskVRTrackingSnapshot.hpp"

extern "C" int32_t husk_vr_arkit_publish_runtime_snapshot(void) {
    HuskVRARKitPose source{};
    if (husk_vr_arkit_get_pose(&source) != HUSK_VR_ARKIT_SUCCESS) return 0;

    HuskVRPose pose{};
    if (!husk::vr::openxr::convertARKitPoseToHuskPose(source, pose)) return 0;

    const XrTime sampleTime = static_cast<XrTime>(pose.timestamp_ns);
    return husk::vr::openxr::publishTrackingSnapshot(pose, sampleTime) ? 1 : 0;
}

extern "C" void husk_vr_arkit_clear_runtime_snapshot(void) {
    husk::vr::openxr::clearTrackingSnapshot();
}
