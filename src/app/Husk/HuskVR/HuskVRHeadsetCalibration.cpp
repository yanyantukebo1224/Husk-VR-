/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRHeadsetCalibration.hpp"

#include <cmath>

namespace husk::vr::openxr {
namespace {
struct Vec3 { float x, y, z; };
struct Quat { float x, y, z, w; };

bool finite(float v) noexcept { return std::isfinite(v); }

bool normalize(Quat& q) noexcept {
    const float n2 = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
    if (!finite(n2) || n2 < 1.0e-8f) return false;
    const float inv = 1.0f / std::sqrt(n2);
    q.x *= inv; q.y *= inv; q.z *= inv; q.w *= inv;
    return true;
}

Quat multiply(const Quat& a, const Quat& b) noexcept {
    return {
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
        a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z
    };
}

Vec3 rotate(const Quat& q, const Vec3& v) noexcept {
    const Vec3 u{q.x, q.y, q.z};
    const float dotUV = u.x*v.x + u.y*v.y + u.z*v.z;
    const float dotUU = u.x*u.x + u.y*u.y + u.z*u.z;
    const Vec3 cross{
        u.y*v.z - u.z*v.y,
        u.z*v.x - u.x*v.z,
        u.x*v.y - u.y*v.x
    };
    return {
        2.0f*dotUV*u.x + (q.w*q.w-dotUU)*v.x + 2.0f*q.w*cross.x,
        2.0f*dotUV*u.y + (q.w*q.w-dotUU)*v.y + 2.0f*q.w*cross.y,
        2.0f*dotUV*u.z + (q.w*q.w-dotUU)*v.z + 2.0f*q.w*cross.z
    };
}
} // namespace

bool validateHeadsetCalibration(const HeadsetCalibration& c) noexcept {
    if (!c.cameraToHeadTransformVerified || !c.opticalCalibrationVerified) return false;
    if (!finite(c.ipdMeters) || c.ipdMeters < 0.040f || c.ipdMeters > 0.090f) return false;
    if (c.eyeWidth == 0 || c.eyeHeight == 0) return false;
    for (float v : c.cameraFromHeadPosition) if (!finite(v)) return false;
    for (float v : c.cameraFromHeadOrientation) if (!finite(v)) return false;
    if (!finite(c.fovLeft) || !finite(c.fovRight) ||
        !finite(c.fovUp) || !finite(c.fovDown)) return false;
    if (c.fovLeft >= 0.0f || c.fovRight <= 0.0f ||
        c.fovDown >= 0.0f || c.fovUp <= 0.0f) return false;
    constexpr float kMaxFovAngle = 1.55f;
    if (-c.fovLeft > kMaxFovAngle || c.fovRight > kMaxFovAngle ||
        c.fovUp > kMaxFovAngle || -c.fovDown > kMaxFovAngle) return false;

    Quat cameraFromHead{
        c.cameraFromHeadOrientation[0], c.cameraFromHeadOrientation[1],
        c.cameraFromHeadOrientation[2], c.cameraFromHeadOrientation[3]};
    return normalize(cameraFromHead);
}

bool buildCalibratedStereoViews(
    const HuskVRPose& cameraPose,
    const HeadsetCalibration& c,
    HuskVRView outViews[2]) noexcept {
    if (outViews == nullptr || !validateHeadsetCalibration(c) ||
        cameraPose.orientation_valid == 0 || cameraPose.position_valid == 0) return false;

    Quat worldFromCamera{
        cameraPose.orientation[0], cameraPose.orientation[1],
        cameraPose.orientation[2], cameraPose.orientation[3]};
    Quat cameraFromHead{
        c.cameraFromHeadOrientation[0], c.cameraFromHeadOrientation[1],
        c.cameraFromHeadOrientation[2], c.cameraFromHeadOrientation[3]};
    if (!normalize(worldFromCamera) || !normalize(cameraFromHead)) return false;

    for (float v : cameraPose.position) if (!finite(v)) return false;
    const Vec3 cameraPosition{
        cameraPose.position[0], cameraPose.position[1], cameraPose.position[2]};
    const Vec3 cameraToHead{
        c.cameraFromHeadPosition[0], c.cameraFromHeadPosition[1],
        c.cameraFromHeadPosition[2]};
    const Vec3 rotatedOffset = rotate(worldFromCamera, cameraToHead);
    const Vec3 headPosition{
        cameraPosition.x + rotatedOffset.x,
        cameraPosition.y + rotatedOffset.y,
        cameraPosition.z + rotatedOffset.z
    };
    const Quat worldFromHead = multiply(worldFromCamera, cameraFromHead);

    HuskVRView result[2]{};
    for (uint32_t eye = 0; eye < 2; ++eye) {
        const float eyeOffset = (eye == 0 ? -0.5f : 0.5f) * c.ipdMeters;
        const Vec3 eyeLocal{eyeOffset, 0.0f, 0.0f};
        const Vec3 eyeWorldOffset = rotate(worldFromHead, eyeLocal);
        result[eye].pose_orientation[0] = worldFromHead.x;
        result[eye].pose_orientation[1] = worldFromHead.y;
        result[eye].pose_orientation[2] = worldFromHead.z;
        result[eye].pose_orientation[3] = worldFromHead.w;
        result[eye].pose_position[0] = headPosition.x + eyeWorldOffset.x;
        result[eye].pose_position[1] = headPosition.y + eyeWorldOffset.y;
        result[eye].pose_position[2] = headPosition.z + eyeWorldOffset.z;
        result[eye].fov_left = c.fovLeft;
        result[eye].fov_right = c.fovRight;
        result[eye].fov_up = c.fovUp;
        result[eye].fov_down = c.fovDown;
        result[eye].width = c.eyeWidth;
        result[eye].height = c.eyeHeight;
    }
    outViews[0] = result[0];
    outViews[1] = result[1];
    return true;
}

} // namespace husk::vr::openxr
