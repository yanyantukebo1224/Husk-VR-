/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRMetalBridge.h"
#include "HuskVRARKitProvider.h"
#include <cstdint>
#include <new>

namespace {
struct FakeTexture { uint32_t width, height, arrayLength; };
int queueToken = 0;
int deviceToken = 0;
bool displayAttached = false;
}

extern "C" int32_t husk_vr_metal_validate_command_queue(void *queue) {
    return queue == &queueToken ? 1 : 0;
}
extern "C" int32_t husk_vr_metal_wait_queue_idle(void *queue, int64_t) {
    return queue == &queueToken ? 1 : -1;
}
extern "C" void *husk_vr_metal_retain_command_queue(void *queue) {
    return queue == &queueToken ? queue : nullptr;
}
extern "C" void *husk_vr_metal_device_from_queue(void *queue) {
    return queue == &queueToken ? &deviceToken : nullptr;
}
extern "C" void *husk_vr_metal_default_device(void) { return &deviceToken; }
extern "C" void husk_vr_metal_release_object(void *object) {
    if (object && object != &queueToken && object != &deviceToken)
        delete static_cast<FakeTexture *>(object);
}
extern "C" int32_t husk_vr_metal_enumerate_formats(
    void *queue, uint32_t capacity, uint32_t *count, int64_t *formats) {
    if (queue != &queueToken || !count || (capacity && !formats)) return 0;
    *count = 2;
    if (capacity > 0) formats[0] = 80;
    if (capacity > 1) formats[1] = 70;
    return 1;
}
extern "C" void *husk_vr_metal_create_texture(
    void *device, uint32_t width, uint32_t height, uint32_t arraySize,
    uint32_t mipCount, int64_t, uint64_t) {
    if (device != &deviceToken || !width || !height || !arraySize || mipCount != 1)
        return nullptr;
    return new (std::nothrow) FakeTexture{width, height, arraySize};
}
extern "C" int32_t husk_vr_metal_is_display_attached(void) {
    return displayAttached ? 1 : 0;
}
extern "C" void husk_vr_metal_attach_layer(void *layer) {
    displayAttached = layer != nullptr;
}
extern "C" void husk_vr_metal_detach_layer(void *) { displayAttached = false; }
extern "C" int32_t husk_vr_metal_present_stereo(
    void *queue, void *left, uint32_t leftSlice,
    int32_t leftX, int32_t leftY, int32_t leftWidth, int32_t leftHeight,
    void *right, uint32_t rightSlice,
    int32_t rightX, int32_t rightY, int32_t rightWidth, int32_t rightHeight) {
    if (queue != &queueToken || !displayAttached || !left || !right) return 0;
    const auto *l = static_cast<FakeTexture *>(left);
    const auto *r = static_cast<FakeTexture *>(right);
    return leftSlice < l->arrayLength && rightSlice < r->arrayLength &&
        leftX >= 0 && leftY >= 0 && leftWidth > 0 && leftHeight > 0 &&
        leftX + leftWidth <= static_cast<int32_t>(l->width) &&
        leftY + leftHeight <= static_cast<int32_t>(l->height) &&
        rightX >= 0 && rightY >= 0 && rightWidth > 0 && rightHeight > 0 &&
        rightX + rightWidth <= static_cast<int32_t>(r->width) &&
        rightY + rightHeight <= static_cast<int32_t>(r->height);
}
extern "C" void *husk_vr_metal_test_queue(void) { return &queueToken; }

/* The host smoke test has no camera; report the provider as not running. */
extern "C" HuskVRARKitResult husk_vr_arkit_get_pose(HuskVRARKitPose *outPose) {
    return outPose ? HUSK_VR_ARKIT_ERROR_NOT_RUNNING
                   : HUSK_VR_ARKIT_ERROR_INVALID_ARGUMENT;
}
