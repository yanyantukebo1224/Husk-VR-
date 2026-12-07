/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef HUSK_VR_SESSION_FRAME_LOOP_HPP
#define HUSK_VR_SESSION_FRAME_LOOP_HPP
#include <cstdint>
namespace husk::vr::openxr {
enum class SessionLifecycle : uint8_t { Empty, Ready, Running, Stopping, Exiting };
enum class FramePhase : uint8_t { Idle, Waited, Begun };
struct FrameTiming final {
    uint64_t frameId = 0;
    int64_t predictedDisplayTimeNs = 0;
    int64_t predictedDisplayPeriodNs = 0;
    bool shouldRender = false;
};
/* Platform-neutral state machine; time is supplied in monotonic nanoseconds.
 * It never fabricates tracking, a display, or GPU completion. */
class SessionFrameLoop final {
public:
    explicit SessionFrameLoop(int64_t framePeriodNs = 16666667) noexcept;
    bool create(uint64_t systemId) noexcept;
    bool begin() noexcept;
    bool requestExit() noexcept;
    bool end() noexcept;
    void destroy() noexcept;
    bool waitFrame(int64_t monotonicNowNs, FrameTiming& timing) noexcept;
    bool beginFrame() noexcept;
    bool endFrame() noexcept;
    SessionLifecycle lifecycle() const noexcept { return lifecycle_; }
    FramePhase framePhase() const noexcept { return framePhase_; }
    uint64_t systemId() const noexcept { return systemId_; }
    uint64_t completedFrames() const noexcept { return completedFrames_; }
private:
    int64_t framePeriodNs_;
    int64_t lastPredictedDisplayTimeNs_ = 0;
    uint64_t systemId_ = 0;
    uint64_t nextFrameId_ = 1;
    uint64_t completedFrames_ = 0;
    SessionLifecycle lifecycle_ = SessionLifecycle::Empty;
    FramePhase framePhase_ = FramePhase::Idle;
};
}
#endif
