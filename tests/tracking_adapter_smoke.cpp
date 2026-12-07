#include "HuskVRTrackingAdapter.hpp"
#include <cassert>
#include <cmath>
#include <limits>

int main() {
    using namespace husk::vr::openxr;
    HuskVRARKitPose source{};
    source.orientation_xyzw[3] = 2.0f;
    source.position_xyz[0] = 1.25f;
    source.position_xyz[1] = -0.5f;
    source.position_xyz[2] = 2.0f;
    source.timestamp_ns = 123456789;
    source.tracking_state = HUSK_VR_ARKIT_TRACKING_NORMAL;
    source.orientation_valid = 1;
    source.position_valid = 1;

    HuskVRPose destination{};
    assert(convertARKitPoseToHuskPose(source, destination));
    assert(destination.timestamp_ns == source.timestamp_ns);
    assert(destination.orientation_valid && destination.position_valid);
    assert(std::fabs(destination.orientation[3] - 1.0f) < 1.0e-6f);
    assert(destination.position[0] == source.position_xyz[0]);
    assert(destination.position[1] == source.position_xyz[1]);
    assert(destination.position[2] == source.position_xyz[2]);

    const HuskVRPose unchanged = destination;
    HuskVRARKitPose limited = source;
    limited.tracking_state = HUSK_VR_ARKIT_TRACKING_LIMITED;
    assert(!convertARKitPoseToHuskPose(limited, destination));
    assert(destination.timestamp_ns == unchanged.timestamp_ns);

    HuskVRARKitPose missingPosition = source;
    missingPosition.position_valid = 0;
    assert(!convertARKitPoseToHuskPose(missingPosition, destination));

    HuskVRARKitPose missingTime = source;
    missingTime.timestamp_ns = 0;
    assert(!convertARKitPoseToHuskPose(missingTime, destination));

    HuskVRARKitPose invalidQuaternion = source;
    invalidQuaternion.orientation_xyzw[3] = 0.0f;
    assert(!convertARKitPoseToHuskPose(invalidQuaternion, destination));

    HuskVRARKitPose nonFinite = source;
    nonFinite.position_xyz[1] = std::numeric_limits<float>::quiet_NaN();
    assert(!convertARKitPoseToHuskPose(nonFinite, destination));
    return 0;
}
