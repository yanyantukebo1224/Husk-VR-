/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_XR_RUNTIME_H
#define HUSK_XR_RUNTIME_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Joint order follows XR_EXT_hand_tracking's XrHandJointEXT ordering. */
#define HUSK_XR_HAND_JOINT_COUNT 26
typedef enum HuskXRHandJointIndex {
 HUSK_XR_HAND_JOINT_PALM=0,
 HUSK_XR_HAND_JOINT_WRIST=1,
 HUSK_XR_HAND_JOINT_THUMB_METACARPAL=2,
 HUSK_XR_HAND_JOINT_THUMB_PROXIMAL=3,
 HUSK_XR_HAND_JOINT_THUMB_DISTAL=4,
 HUSK_XR_HAND_JOINT_THUMB_TIP=5,
 HUSK_XR_HAND_JOINT_INDEX_METACARPAL=6,
 HUSK_XR_HAND_JOINT_INDEX_PROXIMAL=7,
 HUSK_XR_HAND_JOINT_INDEX_INTERMEDIATE=8,
 HUSK_XR_HAND_JOINT_INDEX_DISTAL=9,
 HUSK_XR_HAND_JOINT_INDEX_TIP=10,
 HUSK_XR_HAND_JOINT_MIDDLE_METACARPAL=11,
 HUSK_XR_HAND_JOINT_MIDDLE_PROXIMAL=12,
 HUSK_XR_HAND_JOINT_MIDDLE_INTERMEDIATE=13,
 HUSK_XR_HAND_JOINT_MIDDLE_DISTAL=14,
 HUSK_XR_HAND_JOINT_MIDDLE_TIP=15,
 HUSK_XR_HAND_JOINT_RING_METACARPAL=16,
 HUSK_XR_HAND_JOINT_RING_PROXIMAL=17,
 HUSK_XR_HAND_JOINT_RING_INTERMEDIATE=18,
 HUSK_XR_HAND_JOINT_RING_DISTAL=19,
 HUSK_XR_HAND_JOINT_RING_TIP=20,
 HUSK_XR_HAND_JOINT_LITTLE_METACARPAL=21,
 HUSK_XR_HAND_JOINT_LITTLE_PROXIMAL=22,
 HUSK_XR_HAND_JOINT_LITTLE_INTERMEDIATE=23,
 HUSK_XR_HAND_JOINT_LITTLE_DISTAL=24,
 HUSK_XR_HAND_JOINT_LITTLE_TIP=25
} HuskXRHandJointIndex;

typedef struct HuskXRJoint {
 float x,y,z,confidence;
 uint8_t valid;
 uint8_t reserved[3];
} HuskXRJoint;

#define HUSK_XR_CONTROLLER_COUNT 4
typedef struct HuskXRControllerState {
 uint64_t timestamp_ns;
 uint32_t buttons;
 float left_stick[2];
 float right_stick[2];
 float triggers[2];
 float position[3];
 float orientation_xyzw[4];
 uint8_t pose_valid;
 uint8_t connected;
 uint8_t reserved[3];
} HuskXRControllerState;

typedef struct HuskXRDragState {
 float anchor[3];
 float position[3];
 float delta[3];
 uint8_t active;
 uint8_t began;
 uint8_t ended;
 uint8_t cancelled;
} HuskXRDragState;

typedef struct HuskXRHandGesture {
 float pinch_strength;
 float pinch_position[3];
 uint8_t pinch_active;
 uint8_t valid;
 uint8_t reserved[2];
} HuskXRHandGesture;

typedef struct HuskXRTrackingSnapshot {
 uint64_t timestamp_ns;
 float head_position[3];
 float head_orientation_xyzw[4];
 uint8_t head_valid;
 uint8_t hand_active[2];
 uint8_t reserved[5];
 HuskXRJoint hands[2][HUSK_XR_HAND_JOINT_COUNT];
 HuskXRHandGesture gestures[2];
 HuskXRControllerState controllers[HUSK_XR_CONTROLLER_COUNT];
} HuskXRTrackingSnapshot;

void husk_xr_tracking_reset(void);
void husk_xr_tracking_publish_head(uint64_t,float,float,float,float,float,float,float);
/* Call once before publishing a new camera frame to prevent stale joints. */
void husk_xr_tracking_begin_hand_frame(void);
void husk_xr_tracking_set_hand_active(int,bool);
void husk_xr_tracking_publish_joint(int,int,float,float,float,float,bool);
void husk_xr_tracking_publish_pinch(int,bool,float,float,float,float,bool);
bool husk_xr_tracking_copy(HuskXRTrackingSnapshot *);
/* GameController fallback: button/axis state only, not a spatial controller pose. */
void husk_xr_controller_update(int,uint64_t,bool,uint32_t,float,float,float,float,float,float);
bool husk_xr_controller_copy(int,HuskXRControllerState *);
bool husk_xr_tracking_get_hand_anchor(int,float *,float *);
void husk_xr_drag_update(int,bool,float,float,float,bool);
bool husk_xr_drag_copy(int,HuskXRDragState *);
void husk_xr_controller_pose_update(int,uint64_t,float,float,float,float,float,float,float,bool);

typedef enum HuskXRRuntimeState {
 HUSK_XR_STATE_OFF=0,
 HUSK_XR_STATE_READY=1,
 HUSK_XR_STATE_RUNNING=2,
 HUSK_XR_STATE_LOST=3
} HuskXRRuntimeState;

bool husk_xr_runtime_start(void);
void husk_xr_runtime_stop(void);
HuskXRRuntimeState husk_xr_runtime_state(void);
const char *husk_xr_runtime_version(void);


/* Host frame coordinator. This is an internal bridge, not the OpenXR ABI. */
typedef struct HuskXRFrameEye {
 float position[3];
 float orientation_xyzw[4];
 /* left, right, up, down in radians; nominal preview values until calibrated. */
 float fov[4];
} HuskXRFrameEye;

typedef struct HuskXRFrameState {
 uint64_t frame_index;
 uint64_t predicted_display_time_ns;
 uint8_t should_render;
 uint8_t reserved[7];
 HuskXRFrameEye eyes[2];
} HuskXRFrameState;

bool husk_xr_frame_begin(uint64_t predicted_display_time_ns,
                         bool should_render,
                         HuskXRFrameState *out_frame);
bool husk_xr_frame_end(uint64_t frame_index, bool submitted);
void husk_xr_frame_get_stats(uint64_t *begun, uint64_t *submitted, uint64_t *dropped);

#ifdef __cplusplus
}
#endif

#endif /* HUSK_XR_RUNTIME_H */
