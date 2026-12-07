/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_RUNTIME_HPP
#define HUSK_VR_RUNTIME_HPP

#include "HuskVRTypes.h"

namespace husk::vr {

/*
 * Platform-neutral lifecycle scaffold only.
 *
 * This class is intentionally not advertised as an OpenXR runtime. It gives
 * the iOS host and future OpenXR adapter one testable state owner. OpenXR
 * handles, loader negotiation, graphics resources, and tracking providers
 * will be layered on after the ABI is pinned from Khronos OpenXR-SDK-Source.
 */
class Runtime final {
public:
    Runtime() noexcept = default;

    HuskVRResult initialize() noexcept;
    HuskVRResult createSession() noexcept;
    HuskVRResult beginSession() noexcept;
    HuskVRResult requestStop() noexcept;
    HuskVRResult destroySession() noexcept;
    void shutdown() noexcept;

    HuskVRRuntimeState state() const noexcept { return state_; }
    uint32_t capabilities() const noexcept { return capabilities_; }

private:
    HuskVRRuntimeState state_ = HUSK_VR_STATE_COLD;
    uint32_t capabilities_ = HUSK_VR_CAP_NONE;
};

} // namespace husk::vr

#endif /* HUSK_VR_RUNTIME_HPP */
