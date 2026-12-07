/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRRuntime.hpp"

namespace husk::vr {

HuskVRResult Runtime::initialize() noexcept {
    if (state_ != HUSK_VR_STATE_COLD) return HUSK_VR_ERROR_INVALID_STATE;

    /*
     * No sensor or graphics backend is wired yet. Do not advertise capabilities
     * until a physical-device provider has passed its acceptance tests.
     */
    capabilities_ = HUSK_VR_CAP_NONE;
    state_ = HUSK_VR_STATE_READY;
    return HUSK_VR_SUCCESS;
}

HuskVRResult Runtime::createSession() noexcept {
    if (state_ != HUSK_VR_STATE_READY) return HUSK_VR_ERROR_INVALID_STATE;
    state_ = HUSK_VR_STATE_SESSION_CREATED;
    return HUSK_VR_SUCCESS;
}

HuskVRResult Runtime::beginSession() noexcept {
    if (state_ != HUSK_VR_STATE_SESSION_CREATED) return HUSK_VR_ERROR_INVALID_STATE;
    state_ = HUSK_VR_STATE_RUNNING;
    return HUSK_VR_SUCCESS;
}

HuskVRResult Runtime::requestStop() noexcept {
    if (state_ != HUSK_VR_STATE_RUNNING) return HUSK_VR_ERROR_INVALID_STATE;
    state_ = HUSK_VR_STATE_STOPPING;
    return HUSK_VR_SUCCESS;
}

HuskVRResult Runtime::destroySession() noexcept {
    if (state_ != HUSK_VR_STATE_SESSION_CREATED &&
        state_ != HUSK_VR_STATE_STOPPING) {
        return HUSK_VR_ERROR_INVALID_STATE;
    }
    state_ = HUSK_VR_STATE_READY;
    return HUSK_VR_SUCCESS;
}

void Runtime::shutdown() noexcept {
    capabilities_ = HUSK_VR_CAP_NONE;
    state_ = HUSK_VR_STATE_COLD;
}

} // namespace husk::vr
