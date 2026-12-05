/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "husk_xr_runtime.h"
#include <pthread.h>
#include <string.h>

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static HuskXRTrackingSnapshot snapshot;
static HuskXRRuntimeState state=HUSK_XR_STATE_OFF;
static HuskXRDragState drag_states[2];

void husk_xr_tracking_reset(void)
{
 pthread_mutex_lock(&lock);
 memset(&snapshot,0,sizeof(snapshot));
 pthread_mutex_unlock(&lock);
}

void husk_xr_tracking_publish_head(uint64_t ts,float x,float y,float z,
                                   float qx,float qy,float qz,float qw)
{
 pthread_mutex_lock(&lock);
 snapshot.timestamp_ns=ts;
 snapshot.head_position[0]=x;
 snapshot.head_position[1]=y;
 snapshot.head_position[2]=z;
 snapshot.head_orientation_xyzw[0]=qx;
 snapshot.head_orientation_xyzw[1]=qy;
 snapshot.head_orientation_xyzw[2]=qz;
 snapshot.head_orientation_xyzw[3]=qw;
 snapshot.head_valid=1;
 pthread_mutex_unlock(&lock);
}

void husk_xr_tracking_begin_hand_frame(void)
{
 pthread_mutex_lock(&lock);
 memset(snapshot.hand_active,0,sizeof(snapshot.hand_active));
 memset(snapshot.hands,0,sizeof(snapshot.hands));
 memset(snapshot.gestures,0,sizeof(snapshot.gestures));
 /* A new camera frame is not a tracking loss. Keep active drags alive until
  * the producer explicitly reports a missing hand or invalid tracking. */
 pthread_mutex_unlock(&lock);
}

void husk_xr_tracking_set_hand_active(int hand,bool active)
{
 if(hand<0||hand>1)return;
 pthread_mutex_lock(&lock);
 snapshot.hand_active[hand]=active?1:0;
 pthread_mutex_unlock(&lock);
}

void husk_xr_tracking_publish_joint(int hand,int joint,float x,float y,float z,
                                    float confidence,bool valid)
{
 if(hand<0||hand>1||joint<0||joint>=HUSK_XR_HAND_JOINT_COUNT)return;
 pthread_mutex_lock(&lock);
 HuskXRJoint *out=&snapshot.hands[hand][joint];
 out->x=x;out->y=y;out->z=z;out->confidence=confidence;
 out->valid=valid?1:0;
 pthread_mutex_unlock(&lock);
}

void husk_xr_tracking_publish_pinch(int hand,bool active,float strength,
                                       float x,float y,float z,bool valid)
{
 if(hand<0||hand>1)return;
 pthread_mutex_lock(&lock);
 HuskXRHandGesture *gesture=&snapshot.gestures[hand];
 gesture->pinch_active=(active&&valid)?1:0;
 gesture->pinch_strength=valid?(strength<0?0:(strength>1?1:strength)):0;
 gesture->pinch_position[0]=x;
 gesture->pinch_position[1]=y;
 gesture->pinch_position[2]=z;
 gesture->valid=valid?1:0;
 pthread_mutex_unlock(&lock);
}

void husk_xr_controller_update(int slot,uint64_t timestamp_ns,bool connected,
                               uint32_t buttons,float lx,float ly,float rx,float ry,
                               float left_trigger,float right_trigger)
{
 if(slot<0||slot>=HUSK_XR_CONTROLLER_COUNT)return;
 pthread_mutex_lock(&lock);
 HuskXRControllerState *pad=&snapshot.controllers[slot];
 memset(pad,0,sizeof(*pad));
 pad->timestamp_ns=timestamp_ns;
 pad->connected=connected?1:0;
 if(connected){
  pad->buttons=buttons;
  pad->left_stick[0]=lx;pad->left_stick[1]=ly;
  pad->right_stick[0]=rx;pad->right_stick[1]=ry;
  pad->triggers[0]=left_trigger;pad->triggers[1]=right_trigger;
 }
 pthread_mutex_unlock(&lock);
}

bool husk_xr_tracking_get_hand_anchor(int hand,float *position,float *head_orientation_xyzw)
{
 if(hand<0||hand>1||!position||!head_orientation_xyzw)return false;
 pthread_mutex_lock(&lock);
 const HuskXRJoint *palm=&snapshot.hands[hand][HUSK_XR_HAND_JOINT_PALM];
 const HuskXRJoint *wrist=&snapshot.hands[hand][HUSK_XR_HAND_JOINT_WRIST];
 const HuskXRJoint *joint=palm->valid?palm:wrist;
 bool valid=snapshot.hand_active[hand]&&joint->valid&&snapshot.head_valid;
 if(valid){
  position[0]=joint->x;position[1]=joint->y;position[2]=joint->z;
  memcpy(head_orientation_xyzw,snapshot.head_orientation_xyzw,
         sizeof(snapshot.head_orientation_xyzw));
 }
 pthread_mutex_unlock(&lock);
 return valid;
}

void husk_xr_controller_pose_update(int slot,uint64_t timestamp_ns,
                                     float x,float y,float z,
                                     float qx,float qy,float qz,float qw,
                                     bool valid)
{
 if(slot<0||slot>=HUSK_XR_CONTROLLER_COUNT)return;
 pthread_mutex_lock(&lock);
 HuskXRControllerState *pad=&snapshot.controllers[slot];
 pad->timestamp_ns=timestamp_ns;
 pad->pose_valid=valid?1:0;
 if(valid){
  pad->position[0]=x;pad->position[1]=y;pad->position[2]=z;
  pad->orientation_xyzw[0]=qx;pad->orientation_xyzw[1]=qy;
  pad->orientation_xyzw[2]=qz;pad->orientation_xyzw[3]=qw;
 }else{
  memset(pad->position,0,sizeof(pad->position));
  memset(pad->orientation_xyzw,0,sizeof(pad->orientation_xyzw));
 }
 pthread_mutex_unlock(&lock);
}

void husk_xr_drag_update(int hand,bool pinch,float x,float y,float z,bool tracking_valid)
{
 if(hand<0||hand>1)return;
 pthread_mutex_lock(&lock);
 HuskXRDragState *drag=&drag_states[hand];
 drag->began=0;drag->ended=0;drag->cancelled=0;
 if(!tracking_valid){
  if(drag->active){drag->active=0;drag->cancelled=1;}
  pthread_mutex_unlock(&lock);return;
 }
 if(pinch&&!drag->active){
  drag->active=1;drag->began=1;
  drag->anchor[0]=x;drag->anchor[1]=y;drag->anchor[2]=z;
  drag->position[0]=x;drag->position[1]=y;drag->position[2]=z;
  memset(drag->delta,0,sizeof(drag->delta));
 }else if(pinch&&drag->active){
  drag->position[0]=x;drag->position[1]=y;drag->position[2]=z;
  for(int i=0;i<3;i++)drag->delta[i]=drag->position[i]-drag->anchor[i];
 }else if(!pinch&&drag->active){
  drag->active=0;drag->ended=1;
  drag->position[0]=x;drag->position[1]=y;drag->position[2]=z;
  for(int i=0;i<3;i++)drag->delta[i]=drag->position[i]-drag->anchor[i];
 }
 pthread_mutex_unlock(&lock);
}

bool husk_xr_drag_copy(int hand,HuskXRDragState *out)
{
 if(hand<0||hand>1||!out)return false;
 pthread_mutex_lock(&lock);
 memcpy(out,&drag_states[hand],sizeof(*out));
 pthread_mutex_unlock(&lock);
 return true;
}

bool husk_xr_controller_copy(int slot,HuskXRControllerState *out)
{
 if(slot<0||slot>=HUSK_XR_CONTROLLER_COUNT||!out)return false;
 pthread_mutex_lock(&lock);
 memcpy(out,&snapshot.controllers[slot],sizeof(*out));
 pthread_mutex_unlock(&lock);
 return out->connected!=0;
}

bool husk_xr_tracking_copy(HuskXRTrackingSnapshot *out)
{
 if(!out)return false;
 pthread_mutex_lock(&lock);
 memcpy(out,&snapshot,sizeof(*out));
 pthread_mutex_unlock(&lock);
 return true;
}

bool husk_xr_runtime_start(void)
{
 pthread_mutex_lock(&lock);
 if(state==HUSK_XR_STATE_LOST){pthread_mutex_unlock(&lock);return false;}
 state=HUSK_XR_STATE_READY;
 pthread_mutex_unlock(&lock);
 return true;
}

void husk_xr_runtime_stop(void)
{
 pthread_mutex_lock(&lock);
 state=HUSK_XR_STATE_OFF;
 pthread_mutex_unlock(&lock);
}

HuskXRRuntimeState husk_xr_runtime_state(void)
{
 pthread_mutex_lock(&lock);
 HuskXRRuntimeState current=state;
 pthread_mutex_unlock(&lock);
 return current;
}

const char *husk_xr_runtime_version(void)
{
 return "HuskXR host bridge 0.2.0";
}

/* Host frame coordinator. Eye offsets are IPD defaults for preview only. */
static bool frame_active;
static uint64_t frame_index;
static uint64_t frame_begun;
static uint64_t frame_submitted;
static uint64_t frame_dropped;

static void rotate_by_quaternion(const float q[4], const float v[3], float out[3])
{
 const float tx=2.0f*(q[1]*v[2]-q[2]*v[1]);
 const float ty=2.0f*(q[2]*v[0]-q[0]*v[2]);
 const float tz=2.0f*(q[0]*v[1]-q[1]*v[0]);
 out[0]=v[0]+q[3]*tx+(q[1]*tz-q[2]*ty);
 out[1]=v[1]+q[3]*ty+(q[2]*tx-q[0]*tz);
 out[2]=v[2]+q[3]*tz+(q[0]*ty-q[1]*tx);
}

bool husk_xr_frame_begin(uint64_t predicted_display_time_ns,bool should_render,
                         HuskXRFrameState *out_frame)
{
 if(!out_frame)return false;
 pthread_mutex_lock(&lock);
 if(frame_active){
  pthread_mutex_unlock(&lock);
  return false;
 }
 frame_active=true;
 frame_index++;
 frame_begun++;
 memset(out_frame,0,sizeof(*out_frame));
 out_frame->frame_index=frame_index;
 out_frame->predicted_display_time_ns=predicted_display_time_ns;
 out_frame->should_render=should_render?1:0;

 float orientation[4]={0,0,0,1};
 float head_position[3]={0,0,0};
 if(snapshot.head_valid){
  memcpy(orientation,snapshot.head_orientation_xyzw,sizeof(orientation));
  memcpy(head_position,snapshot.head_position,sizeof(head_position));
 }
 const float half_ipd=0.032f;
 const float fov[4]={-0.785398163f,0.785398163f,0.785398163f,-0.785398163f};
 for(int eye=0;eye<2;eye++){
  float local_offset[3]={eye==0?-half_ipd:half_ipd,0,0};
  float world_offset[3];
  rotate_by_quaternion(orientation,local_offset,world_offset);
  for(int axis=0;axis<3;axis++){
   out_frame->eyes[eye].position[axis]=head_position[axis]+world_offset[axis];
  }
  memcpy(out_frame->eyes[eye].orientation_xyzw,orientation,sizeof(orientation));
  memcpy(out_frame->eyes[eye].fov,fov,sizeof(fov));
 }
 pthread_mutex_unlock(&lock);
 return true;
}

bool husk_xr_frame_end(uint64_t ended_frame_index,bool submitted)
{
 pthread_mutex_lock(&lock);
 if(!frame_active||ended_frame_index!=frame_index){
  pthread_mutex_unlock(&lock);
  return false;
 }
 frame_active=false;
 if(submitted)frame_submitted++;
 else frame_dropped++;
 pthread_mutex_unlock(&lock);
 return true;
}

void husk_xr_frame_get_stats(uint64_t *begun,uint64_t *submitted,uint64_t *dropped)
{
 pthread_mutex_lock(&lock);
 if(begun)*begun=frame_begun;
 if(submitted)*submitted=frame_submitted;
 if(dropped)*dropped=frame_dropped;
 pthread_mutex_unlock(&lock);
}
