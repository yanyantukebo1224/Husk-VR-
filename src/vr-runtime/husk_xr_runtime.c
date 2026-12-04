/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "husk_xr_runtime.h"
#include <pthread.h>
#include <string.h>
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static HuskXRTrackingSnapshot snapshot;
static HuskXRRuntimeState state=HUSK_XR_STATE_OFF;
void husk_xr_tracking_reset(void){pthread_mutex_lock(&lock);memset(&snapshot,0,sizeof(snapshot));pthread_mutex_unlock(&lock);}
void husk_xr_tracking_publish_head(uint64_t ts,float x,float y,float z,float qx,float qy,float qz,float qw){
 pthread_mutex_lock(&lock);snapshot.timestamp_ns=ts;snapshot.head_position[0]=x;snapshot.head_position[1]=y;snapshot.head_position[2]=z;
 snapshot.head_orientation_xyzw[0]=qx;snapshot.head_orientation_xyzw[1]=qy;snapshot.head_orientation_xyzw[2]=qz;snapshot.head_orientation_xyzw[3]=qw;snapshot.head_valid=1;pthread_mutex_unlock(&lock);
}
void husk_xr_tracking_set_hand_active(int h,bool a){if(h<0||h>1)return;pthread_mutex_lock(&lock);snapshot.hand_active[h]=a?1:0;pthread_mutex_unlock(&lock);}
void husk_xr_tracking_publish_joint(int h,int i,float x,float y,float z,float c,bool v){
 if(h<0||h>1||i<0||i>=HUSK_XR_HAND_JOINT_COUNT)return;pthread_mutex_lock(&lock);
 HuskXRJoint *j=&snapshot.hands[h][i];j->x=x;j->y=y;j->z=z;j->confidence=c;j->valid=v?1:0;pthread_mutex_unlock(&lock);
}
bool husk_xr_tracking_copy(HuskXRTrackingSnapshot *out){if(!out)return false;pthread_mutex_lock(&lock);memcpy(out,&snapshot,sizeof(*out));pthread_mutex_unlock(&lock);return out->head_valid!=0;}
bool husk_xr_runtime_start(void){pthread_mutex_lock(&lock);if(state==HUSK_XR_STATE_LOST){pthread_mutex_unlock(&lock);return false;}state=HUSK_XR_STATE_READY;pthread_mutex_unlock(&lock);return true;}
void husk_xr_runtime_stop(void){pthread_mutex_lock(&lock);state=HUSK_XR_STATE_OFF;pthread_mutex_unlock(&lock);}
HuskXRRuntimeState husk_xr_runtime_state(void){pthread_mutex_lock(&lock);HuskXRRuntimeState s=state;pthread_mutex_unlock(&lock);return s;}
const char *husk_xr_runtime_version(void){return "HuskXR host bridge 0.1.0";}
