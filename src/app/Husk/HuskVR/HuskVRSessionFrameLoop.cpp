/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "HuskVRSessionFrameLoop.hpp"
#include <limits>
namespace husk::vr::openxr {
SessionFrameLoop::SessionFrameLoop(int64_t period) noexcept
    : framePeriodNs_(period > 0 ? period : 16666667) {}
bool SessionFrameLoop::create(uint64_t id) noexcept {
    if (lifecycle_ != SessionLifecycle::Empty || id == 0) return false;
    systemId_ = id; lifecycle_ = SessionLifecycle::Ready; return true;
}
bool SessionFrameLoop::begin() noexcept {
    if (lifecycle_ != SessionLifecycle::Ready || framePhase_ != FramePhase::Idle) return false;
    lifecycle_ = SessionLifecycle::Running; return true;
}
bool SessionFrameLoop::requestExit() noexcept {
    if (lifecycle_ != SessionLifecycle::Running || framePhase_ != FramePhase::Idle) return false;
    lifecycle_ = SessionLifecycle::Stopping; return true;
}
bool SessionFrameLoop::end() noexcept {
    if (framePhase_ != FramePhase::Idle) return false;
    if (lifecycle_ == SessionLifecycle::Running) { lifecycle_ = SessionLifecycle::Ready; return true; }
    if (lifecycle_ == SessionLifecycle::Stopping) { lifecycle_ = SessionLifecycle::Exiting; return true; }
    return false;
}
void SessionFrameLoop::destroy() noexcept {
    systemId_ = 0; framePhase_ = FramePhase::Idle; lifecycle_ = SessionLifecycle::Empty;
    lastPredictedDisplayTimeNs_ = 0; nextFrameId_ = 1; completedFrames_ = 0;
}
bool SessionFrameLoop::waitFrame(int64_t now, FrameTiming& timing) noexcept {
    if (lifecycle_ != SessionLifecycle::Running || framePhase_ != FramePhase::Idle ||
        now < 0 || nextFrameId_ == std::numeric_limits<uint64_t>::max()) return false;
    const int64_t base = now > lastPredictedDisplayTimeNs_ ? now : lastPredictedDisplayTimeNs_;
    if (base > std::numeric_limits<int64_t>::max() - framePeriodNs_) return false;
    FrameTiming next{};
    next.frameId = nextFrameId_++;
    next.predictedDisplayTimeNs = base + framePeriodNs_;
    next.predictedDisplayPeriodNs = framePeriodNs_;
    next.shouldRender = true;
    timing = next; lastPredictedDisplayTimeNs_ = next.predictedDisplayTimeNs;
    framePhase_ = FramePhase::Waited; return true;
}
bool SessionFrameLoop::beginFrame() noexcept {
    if (lifecycle_ != SessionLifecycle::Running || framePhase_ != FramePhase::Waited) return false;
    framePhase_ = FramePhase::Begun; return true;
}
bool SessionFrameLoop::endFrame() noexcept {
    if (lifecycle_ != SessionLifecycle::Running || framePhase_ != FramePhase::Begun) return false;
    framePhase_ = FramePhase::Idle; ++completedFrames_; return true;
}
}
