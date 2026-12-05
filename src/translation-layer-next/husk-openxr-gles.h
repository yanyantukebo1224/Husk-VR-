/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_OPENXR_GLES_H
#define HUSK_OPENXR_GLES_H
#define XR_NO_PROTOTYPES 1
#include "openxr/openxr.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void husk_xr_gles_set_instance_enabled(XrInstance instance, bool enabled);
void husk_xr_gles_set_hand_tracking_enabled(XrInstance instance, bool enabled);
bool husk_xr_gles_hand_tracking_enabled(XrInstance instance);
void husk_xr_gles_set_hand_interaction_enabled(XrInstance instance, bool enabled);
bool husk_xr_gles_hand_interaction_enabled(XrInstance instance);
bool husk_xr_gles_has_action_sets(XrInstance instance);
bool husk_xr_gles_has_session(XrInstance instance);
bool husk_xr_gles_instance_enabled(XrInstance instance);
XrResult husk_xr_gles_create_session(XrInstance, const XrSessionCreateInfo *, XrSession *);
PFN_xrVoidFunction husk_xr_gles_get_proc(const char *name);

#ifdef __cplusplus
}
#endif
#endif
