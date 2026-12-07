/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_ARKIT_PROVIDER_H
#define HUSK_VR_ARKIT_PROVIDER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum HuskVRARKitResult {
    HUSK_VR_ARKIT_SUCCESS = 0,
    HUSK_VR_ARKIT_ERROR_INVALID_ARGUMENT = -1,
    HUSK_VR_ARKIT_ERROR_UNSUPPORTED = -2,
    HUSK_VR_ARKIT_ERROR_NOT_RUNNING = -3,
    HUSK_VR_ARKIT_ERROR_NO_FRAME = -4
} HuskVRARKitResult;

typedef enum HuskVRARKitTrackingState {
    HUSK_VR_ARKIT_TRACKING_NOT_AVAILABLE = 0,
    HUSK_VR_ARKIT_TRACKING_LIMITED = 1,
    HUSK_VR_ARKIT_TRACKING_NORMAL = 2
} HuskVRARKitTrackingState;

/*
 * ARKit world-space camera pose. ARKit and OpenXR both use a right-handed,
 * Y-up coordinate convention with the camera looking along -Z. This is the
 * camera/device pose, not yet the calibrated eye-center pose of a headset.
 */
typedef struct HuskVRARKitPose {
    float orientation_xyzw[4];
    float position_xyz[3];
    /* Mapped into the host steady_clock nanosecond domain. */
    uint64_t timestamp_ns;
    uint32_t tracking_state;
    uint32_t orientation_valid;
    uint32_t position_valid;
} HuskVRARKitPose;

/* Returns 1 when ARWorldTrackingConfiguration is supported on this device. */
int32_t husk_vr_arkit_is_supported(void);

/* Starts rear-camera visual-inertial world tracking; requests camera access. */
HuskVRARKitResult husk_vr_arkit_start(void);

/* Pauses tracking and releases the ARSession. Safe to call more than once. */
void husk_vr_arkit_stop(void);

/*
 * Copies the newest available pose. A successful copy may report LIMITED or
 * NOT_AVAILABLE tracking; callers must honor the validity flags.
 */
HuskVRARKitResult husk_vr_arkit_get_pose(HuskVRARKitPose *out_pose);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* HUSK_VR_ARKIT_PROVIDER_H */
