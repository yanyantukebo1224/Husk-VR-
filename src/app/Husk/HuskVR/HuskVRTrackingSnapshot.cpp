/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRTrackingSnapshot.hpp"

#include <cmath>
#include <mutex>

namespace husk::vr::openxr {
namespace {
std::mutex gTrackingMutex;
HuskVRPose gLatestPose{};
XrTime gLatestTime = 0;
bool gHasPose = false;
constexpr XrTime kMaximumSampleAgeNs = 100000000; // 100 ms
}

bool publishTrackingSnapshot(const HuskVRPose& pose, XrTime sampleTime) noexcept {
    if (sampleTime <= 0 || pose.timestamp_ns != static_cast<uint64_t>(sampleTime) ||
        pose.orientation_valid == 0 ||
        pose.position_valid == 0 || pose.timestamp_ns == 0) return false;
    float normSquared = 0.0f;
    for (float value : pose.orientation) {
        if (!std::isfinite(value)) return false;
        normSquared += value * value;
    }
    if (!std::isfinite(normSquared) || normSquared < 1.0e-8f) return false;
    for (float value : pose.position) if (!std::isfinite(value)) return false;
    HuskVRPose normalized = pose;
    const float inverseNorm = 1.0f / std::sqrt(normSquared);
    for (float& value : normalized.orientation) value *= inverseNorm;
    std::lock_guard<std::mutex> lock(gTrackingMutex);
    if (gHasPose && sampleTime < gLatestTime) return false;
    gLatestPose = normalized;
    gLatestTime = sampleTime;
    gHasPose = true;
    return true;
}

void clearTrackingSnapshot() noexcept {
    std::lock_guard<std::mutex> lock(gTrackingMutex);
    gLatestPose = {};
    gLatestTime = 0;
    gHasPose = false;
}

bool copyTrackingSnapshotAt(XrTime targetTime, HuskVRPose& pose) noexcept {
    if (targetTime <= 0) return false;
    std::lock_guard<std::mutex> lock(gTrackingMutex);
    if (!gHasPose || gLatestTime > targetTime ||
        targetTime - gLatestTime > kMaximumSampleAgeNs) return false;
    pose = gLatestPose;
    return true;
}

} // namespace husk::vr::openxr
