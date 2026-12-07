/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_TRACKING_SNAPSHOT_HPP
#define HUSK_VR_TRACKING_SNAPSHOT_HPP

#include "HuskVRTypes.h"
#include "OpenXR/openxr.h"

namespace husk::vr::openxr {

/*
 * The timestamp must use the same monotonic XrTime domain as xrWaitFrame.
 * Platform adapters are responsible for converting sensor clock domains.
 */
bool publishTrackingSnapshot(const HuskVRPose& pose, XrTime sampleTime) noexcept;
void clearTrackingSnapshot() noexcept;
bool copyTrackingSnapshotAt(XrTime targetTime, HuskVRPose& pose) noexcept;

} // namespace husk::vr::openxr

#endif /* HUSK_VR_TRACKING_SNAPSHOT_HPP */
