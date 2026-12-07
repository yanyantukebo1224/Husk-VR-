#include "HuskVRHeadsetCalibration.hpp"
#include <cassert>
#include <cmath>

int main() {
    using namespace husk::vr::openxr;
    HeadsetCalibration c{};
    c.cameraFromHeadPosition[2] = 0.10f;
    c.ipdMeters = 0.064f;
    c.fovLeft = -0.75f;
    c.fovRight = 0.75f;
    c.fovUp = 0.70f;
    c.fovDown = -0.70f;
    c.eyeWidth = 1200;
    c.eyeHeight = 1200;
    c.cameraToHeadTransformVerified = true;
    c.opticalCalibrationVerified = true;
    assert(validateHeadsetCalibration(c));

    HuskVRPose camera{};
    camera.orientation[3] = 1.0f;
    camera.orientation_valid = 1;
    camera.position_valid = 1;
    camera.position[0] = 1.0f;
    camera.position[1] = 2.0f;
    camera.position[2] = 3.0f;

    HuskVRView views[2]{};
    assert(buildCalibratedStereoViews(camera, c, views));
    assert(std::fabs(views[0].pose_position[0] - 0.968f) < 1.0e-5f);
    assert(std::fabs(views[1].pose_position[0] - 1.032f) < 1.0e-5f);
    assert(std::fabs(views[1].pose_position[0] - views[0].pose_position[0] - 0.064f) < 1.0e-5f);
    assert(std::fabs(views[0].pose_position[2] - 3.10f) < 1.0e-5f);
    assert(views[0].width == 1200 && views[1].height == 1200);
    assert(views[0].fov_left < 0.0f && views[1].fov_right > 0.0f);

    HeadsetCalibration unverified = c;
    unverified.opticalCalibrationVerified = false;
    assert(!validateHeadsetCalibration(unverified));
    assert(!buildCalibratedStereoViews(camera, unverified, views));

    HuskVRPose lost = camera;
    lost.position_valid = 0;
    assert(!buildCalibratedStereoViews(lost, c, views));

    HeadsetCalibration badIPD = c;
    badIPD.ipdMeters = 0.2f;
    assert(!validateHeadsetCalibration(badIPD));

    HeadsetCalibration badFOV = c;
    badFOV.fovLeft = 0.2f;
    assert(!validateHeadsetCalibration(badFOV));

    HuskVRPose invalidRotation = camera;
    invalidRotation.orientation[3] = 0.0f;
    assert(!buildCalibratedStereoViews(invalidRotation, c, views));
    return 0;
}
