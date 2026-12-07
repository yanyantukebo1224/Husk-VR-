/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_METAL_BRIDGE_H
#define HUSK_VR_METAL_BRIDGE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int32_t husk_vr_metal_validate_command_queue(void *queue);
/* 1 completed, 0 timed out, -1 GPU/queue error. timeout is in nanoseconds. */
int32_t husk_vr_metal_wait_queue_idle(void *queue, int64_t timeout_ns);
void *husk_vr_metal_retain_command_queue(void *queue);
void *husk_vr_metal_device_from_queue(void *queue);
void *husk_vr_metal_default_device(void);
void husk_vr_metal_release_object(void *object);
int32_t husk_vr_metal_enumerate_formats(void *queue, uint32_t capacity,
                                        uint32_t *count, int64_t *formats);
void *husk_vr_metal_create_texture(void *device, uint32_t width,
    uint32_t height, uint32_t array_size, uint32_t mip_count,
    int64_t pixel_format, uint64_t usage_flags);
int32_t husk_vr_metal_is_display_attached(void);
void husk_vr_metal_attach_layer(void *metal_layer);
void husk_vr_metal_detach_layer(void *metal_layer);
int32_t husk_vr_metal_present_stereo(void *queue,
    void *left_texture, uint32_t left_slice,
    int32_t left_x, int32_t left_y, int32_t left_width, int32_t left_height,
    void *right_texture, uint32_t right_slice,
    int32_t right_x, int32_t right_y, int32_t right_width, int32_t right_height);
#ifdef __cplusplus
}
#endif
#endif
