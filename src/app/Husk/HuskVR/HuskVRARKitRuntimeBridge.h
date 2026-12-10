/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_ARKIT_RUNTIME_BRIDGE_H
#define HUSK_VR_ARKIT_RUNTIME_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Copies the newest normal ARKit pose into the OpenXR tracking snapshot.
 * The ARKit provider must already be running; this function never requests
 * camera permission or starts a session.
 * Returns 1 when a fresh snapshot was published, otherwise 0.
 */
int32_t husk_vr_arkit_publish_runtime_snapshot(void);

/* Clears the last published pose when tracking stops. */
void husk_vr_arkit_clear_runtime_snapshot(void);

#ifdef __cplusplus
}
#endif

#endif /* HUSK_VR_ARKIT_RUNTIME_BRIDGE_H */
