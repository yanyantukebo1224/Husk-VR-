/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_XR_RUNTIME_H
#define HUSK_XR_RUNTIME_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HUSK_XR_HAND_JOINT_COUNT 21
typedef struct HuskXRJoint { float x,y,z,confidence; uint8_t valid; uint8_t reserved[3]; } HuskXRJoint;
typedef struct HuskXRTrackingSnapshot {
 uint64_t timestamp_ns; float head_position[3]; float head_orientation_xyzw[4];
 uint8_t head_valid; uint8_t hand_active[2]; uint8_t reserved[5];
 HuskXRJoint hands[2][HUSK_XR_HAND_JOINT_COUNT];
} HuskXRTrackingSnapshot;
void husk_xr_tracking_reset(void);
void husk_xr_tracking_publish_head(uint64_t,float,float,float,float,float,float,float);
void husk_xr_tracking_set_hand_active(int,bool);
void husk_xr_tracking_publish_joint(int,int,float,float,float,float,bool);
bool husk_xr_tracking_copy(HuskXRTrackingSnapshot *);
typedef enum HuskXRRuntimeState { HUSK_XR_STATE_OFF=0,HUSK_XR_STATE_READY=1,HUSK_XR_STATE_RUNNING=2,HUSK_XR_STATE_LOST=3 } HuskXRRuntimeState;
bool husk_xr_runtime_start(void);
void husk_xr_runtime_stop(void);
HuskXRRuntimeState husk_xr_runtime_state(void);
const char *husk_xr_runtime_version(void);
#ifdef __cplusplus
}
#endif
#endif
