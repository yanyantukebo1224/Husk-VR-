/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "husk_xr_runtime.h"
#include <pthread.h>
#include <string.h>

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static HuskXRTrackingSnapshot snapshot;
static HuskXRRuntimeState state=HUSK_XR_STATE_OFF;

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
 return out->head_valid!=0;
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
