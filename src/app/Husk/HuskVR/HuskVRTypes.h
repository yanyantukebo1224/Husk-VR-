/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_TYPES_H
#define HUSK_VR_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HUSK_VR_ABI_VERSION 1u
#define HUSK_VR_MAX_VIEWS 2u
#define HUSK_VR_MAX_HAND_JOINTS 26u

typedef enum HuskVRResult {
    HUSK_VR_SUCCESS = 0,
    HUSK_VR_ERROR_INVALID_ARGUMENT = -1,
    HUSK_VR_ERROR_INVALID_STATE = -2,
    HUSK_VR_ERROR_UNAVAILABLE = -3,
    HUSK_VR_ERROR_NOT_IMPLEMENTED = -4
} HuskVRResult;

typedef enum HuskVRRuntimeState {
    HUSK_VR_STATE_COLD = 0,
    HUSK_VR_STATE_READY = 1,
    HUSK_VR_STATE_SESSION_CREATED = 2,
    HUSK_VR_STATE_RUNNING = 3,
    HUSK_VR_STATE_STOPPING = 4,
    HUSK_VR_STATE_LOST = 5
} HuskVRRuntimeState;

typedef enum HuskVRCapability {
    HUSK_VR_CAP_NONE = 0,
    HUSK_VR_CAP_POSITIONAL_TRACKING = 1u << 0,
    HUSK_VR_CAP_ORIENTATION_TRACKING = 1u << 1,
    HUSK_VR_CAP_HAND_TRACKING = 1u << 2,
    HUSK_VR_CAP_STEREO_PRESENTATION = 1u << 3,
    HUSK_VR_CAP_VULKAN_TRANSLATION = 1u << 4
} HuskVRCapability;

typedef struct HuskVRPose {
    /* Quaternion x,y,z,w and position x,y,z in metres. */
    float orientation[4];
    float position[3];
    uint64_t timestamp_ns;
    uint32_t position_valid;
    uint32_t orientation_valid;
} HuskVRPose;

typedef struct HuskVRHandJoint {
    HuskVRPose pose;
    float radius_m;
    uint32_t valid;
} HuskVRHandJoint;

typedef struct HuskVRHandSnapshot {
    uint64_t timestamp_ns;
    uint32_t is_active;
    uint32_t joint_count;
    HuskVRHandJoint joints[HUSK_VR_MAX_HAND_JOINTS];
} HuskVRHandSnapshot;

typedef struct HuskVRView {
    float pose_orientation[4];
    float pose_position[3];
    float fov_left;
    float fov_right;
    float fov_up;
    float fov_down;
    uint32_t width;
    uint32_t height;
} HuskVRView;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* HUSK_VR_TYPES_H */
