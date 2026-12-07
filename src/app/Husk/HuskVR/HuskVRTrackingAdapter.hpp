/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_TRACKING_ADAPTER_HPP
#define HUSK_VR_TRACKING_ADAPTER_HPP

#include "HuskVRARKitProvider.h"
#include "HuskVRTypes.h"

namespace husk::vr::openxr {

/* Accepts only a complete, normal ARKit world-tracking sample for 6DoF use. */
bool convertARKitPoseToHuskPose(
    const HuskVRARKitPose& source, HuskVRPose& destination) noexcept;

} // namespace husk::vr::openxr

#endif /* HUSK_VR_TRACKING_ADAPTER_HPP */
