/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../src/vr-runtime/husk_xr_runtime.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    HuskXRTrackingSnapshot snapshot;

    assert(husk_xr_runtime_state() == HUSK_XR_STATE_OFF);
    assert(husk_xr_runtime_start());
    assert(husk_xr_runtime_state() == HUSK_XR_STATE_READY);
    husk_xr_runtime_stop();
    assert(husk_xr_runtime_state() == HUSK_XR_STATE_OFF);

    husk_xr_tracking_reset();
    husk_xr_tracking_publish_head(123456789u, 1.0f, 2.0f, 3.0f,
                                  0.0f, 0.0f, 0.0f, 1.0f);
    husk_xr_tracking_begin_hand_frame();
    husk_xr_tracking_publish_joint(0, HUSK_XR_HAND_JOINT_LITTLE_TIP,
                                   4.0f, 5.0f, 6.0f, 0.9f, true);
    husk_xr_tracking_set_hand_active(0, true);

    husk_xr_controller_update(2, 987654321u, true, 0x15u,
                              0.1f, -0.2f, 0.3f, -0.4f, 0.5f, 0.6f);

    assert(husk_xr_tracking_copy(&snapshot));
    assert(snapshot.head_valid);
    assert(snapshot.timestamp_ns == 123456789u);
    assert(snapshot.hand_active[0]);
    assert(snapshot.hands[0][HUSK_XR_HAND_JOINT_LITTLE_TIP].valid);
    assert(snapshot.hands[0][HUSK_XR_HAND_JOINT_LITTLE_TIP].confidence > 0.89f);
    assert(snapshot.controllers[2].connected);
    assert(snapshot.controllers[2].buttons == 0x15u);
    assert(snapshot.controllers[2].left_stick[0] > 0.09f);
    assert(snapshot.controllers[2].right_stick[1] < -0.39f);
    assert(snapshot.controllers[2].triggers[1] > 0.59f);
    husk_xr_controller_pose_update(2, 987654322u, 0.4f, 0.5f, -0.6f,
                                  0.0f, 0.7071f, 0.0f, 0.7071f, true);
    assert(husk_xr_controller_copy(2, &snapshot.controllers[2]));
    assert(snapshot.controllers[2].pose_valid);
    assert(snapshot.controllers[2].position[0] > 0.39f);
    assert(snapshot.controllers[2].orientation_xyzw[1] > 0.70f);


    /* 3D pinch drag lifecycle: begin, anchored movement, release, loss cancellation. */
    HuskXRDragState drag;
    husk_xr_drag_update(0,true,1.0f,2.0f,3.0f,true);
    assert(husk_xr_drag_copy(0,&drag) && drag.active && drag.began);
    husk_xr_drag_update(0,true,1.25f,1.5f,3.5f,true);
    assert(husk_xr_drag_copy(0,&drag) && drag.active);
    assert(drag.delta[0]>0.24f && drag.delta[1]<-0.49f && drag.delta[2]>0.49f);
    husk_xr_drag_update(0,false,1.25f,1.5f,3.5f,true);
    assert(husk_xr_drag_copy(0,&drag) && !drag.active && drag.ended);
    husk_xr_drag_update(1,true,0,0,0,true);
    husk_xr_drag_update(1,false,0,0,0,false);
    assert(husk_xr_drag_copy(1,&drag) && !drag.active && drag.cancelled);

    /* Normal camera-frame publication must not restart an active pinch drag. */
    husk_xr_drag_update(0,true,2.0f,2.0f,2.0f,true);
    husk_xr_tracking_begin_hand_frame();
    assert(husk_xr_drag_copy(0,&drag) && drag.active && !drag.cancelled);
    husk_xr_drag_update(0,true,2.5f,1.5f,2.25f,true);
    assert(husk_xr_drag_copy(0,&drag) && drag.active);
    assert(drag.delta[0]>0.49f && drag.delta[1]<-0.49f && drag.delta[2]>0.24f);
    husk_xr_drag_update(0,false,2.5f,1.5f,2.25f,true);
    assert(husk_xr_drag_copy(0,&drag) && !drag.active && drag.ended);

    /* A missing hand in the next camera frame must not leak old joint data. */
    husk_xr_tracking_begin_hand_frame();
    assert(husk_xr_tracking_copy(&snapshot));
    assert(!snapshot.hand_active[0]);
    assert(!snapshot.hands[0][HUSK_XR_HAND_JOINT_LITTLE_TIP].valid);
    /* A camera-frame reset must not erase independently polled gamepads. */
    assert(snapshot.controllers[2].connected);

    husk_xr_controller_update(2, 999999999u, false, 0,
                              0, 0, 0, 0, 0, 0);
    assert(husk_xr_tracking_copy(&snapshot));
    assert(!snapshot.controllers[2].connected);

    assert(!husk_xr_controller_copy(-1, &snapshot.controllers[0]));
    assert(!husk_xr_controller_copy(4, &snapshot.controllers[0]));
    assert(!husk_xr_tracking_copy(NULL));

    HuskXRFrameState frame;
    assert(husk_xr_frame_begin(222222222u, true, &frame));
    assert(frame.frame_index == 1u);
    assert(frame.predicted_display_time_ns == 222222222u);
    assert(frame.should_render);
    assert(frame.eyes[0].position[0] < frame.eyes[1].position[0]);
    assert(frame.eyes[0].orientation_xyzw[3] == 1.0f);
    assert(frame.eyes[0].fov[0] < 0.0f && frame.eyes[0].fov[1] > 0.0f);
    /* A second begin is invalid until the active frame has ended. */
    assert(!husk_xr_frame_begin(333333333u, true, &frame));
    assert(husk_xr_frame_end(1u, true));
    assert(!husk_xr_frame_end(1u, true));
    assert(husk_xr_frame_begin(444444444u, true, &frame));
    assert(husk_xr_frame_end(frame.frame_index, false));
    uint64_t begun=0,submitted=0,dropped=0;
    husk_xr_frame_get_stats(&begun,&submitted,&dropped);
    assert(begun==2u && submitted==1u && dropped==1u);

    puts("HuskXR bridge tests passed");
    return 0;
}
