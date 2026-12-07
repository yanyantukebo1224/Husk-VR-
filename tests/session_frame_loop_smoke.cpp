#include "HuskVRSessionFrameLoop.hpp"
#include <cassert>
#include <cstdint>
#include <limits>
int main() {
 using namespace husk::vr::openxr;
 SessionFrameLoop loop(11111111);
 assert(loop.lifecycle()==SessionLifecycle::Empty);
 assert(!loop.create(0)); assert(loop.create(42));
 assert(loop.lifecycle()==SessionLifecycle::Ready); assert(!loop.create(42));
 FrameTiming timing{}; assert(!loop.waitFrame(100,timing)); assert(!loop.beginFrame());
 assert(loop.begin()); assert(!loop.begin());
 FrameTiming first{}; assert(loop.waitFrame(1000000000,first));
 assert(first.frameId==1 && first.predictedDisplayTimeNs==1011111111);
 assert(first.predictedDisplayPeriodNs==11111111 && first.shouldRender);
 assert(loop.framePhase()==FramePhase::Waited);
 assert(!loop.waitFrame(1000000001,timing)); assert(!loop.endFrame());
 assert(loop.beginFrame()); assert(!loop.beginFrame()); assert(loop.endFrame());
 assert(loop.completedFrames()==1);
 FrameTiming second{}; assert(loop.waitFrame(1000000000,second));
 assert(second.frameId==2 && second.predictedDisplayTimeNs>first.predictedDisplayTimeNs);
 assert(loop.beginFrame() && loop.endFrame()); assert(loop.completedFrames()==2);
 assert(loop.requestExit()); assert(loop.lifecycle()==SessionLifecycle::Stopping);
 assert(!loop.waitFrame(2000000000,timing)); assert(loop.end());
 assert(loop.lifecycle()==SessionLifecycle::Exiting); assert(!loop.begin());
 loop.destroy(); assert(loop.lifecycle()==SessionLifecycle::Empty && loop.systemId()==0);
 SessionFrameLoop overflow; assert(overflow.create(1) && overflow.begin());
 assert(!overflow.waitFrame(std::numeric_limits<int64_t>::max(),timing));
 return 0;
}
