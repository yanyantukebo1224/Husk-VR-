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

    puts("HuskXR bridge tests passed");
    return 0;
}
