/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <ARKit/ARKit.h>
#import <Foundation/Foundation.h>
#import <simd/simd.h>

#include "HuskVRARKitProvider.h"

#include <cmath>
#include <chrono>
#include <cstring>
#include <mutex>

@interface HuskARKitTrackingProvider : NSObject <ARSessionDelegate> {
@private
    std::mutex _poseMutex;
    HuskVRARKitPose _latestPose;
    bool _hasPose;
    int64_t _clockOffsetNs;
    bool _hasClockOffset;
}
@property(nonatomic, strong) ARSession *session;
@property(nonatomic, assign, getter=isRunning) BOOL running;
- (HuskVRARKitResult)start;
- (void)stop;
- (HuskVRARKitResult)copyLatestPose:(HuskVRARKitPose *)outPose;
@end

@implementation HuskARKitTrackingProvider

- (instancetype)init {
    self = [super init];
    if (self) {
        std::memset(&_latestPose, 0, sizeof(_latestPose));
        _hasPose = false;
        _clockOffsetNs = 0;
        _hasClockOffset = false;
    }
    return self;
}

- (HuskVRARKitResult)start {
    if (self.running) return HUSK_VR_ARKIT_SUCCESS;
    if (![ARWorldTrackingConfiguration isSupported]) {
        return HUSK_VR_ARKIT_ERROR_UNSUPPORTED;
    }

    ARSession *session = [[ARSession alloc] init];
    session.delegate = self;

    ARWorldTrackingConfiguration *configuration =
        [[ARWorldTrackingConfiguration alloc] init];
    configuration.worldAlignment = ARWorldAlignmentGravity;

    self.session = session;
    self.running = YES;
    [session runWithConfiguration:configuration
                           options:(ARSessionRunOptionResetTracking |
                                    ARSessionRunOptionRemoveExistingAnchors)];
    return HUSK_VR_ARKIT_SUCCESS;
}

- (void)stop {
    if (self.session != nil) {
        self.session.delegate = nil;
        [self.session pause];
        self.session = nil;
    }
    self.running = NO;
    std::lock_guard<std::mutex> lock(_poseMutex);
    _hasPose = false;
    std::memset(&_latestPose, 0, sizeof(_latestPose));
}

- (HuskVRARKitResult)copyLatestPose:(HuskVRARKitPose *)outPose {
    if (outPose == nullptr) return HUSK_VR_ARKIT_ERROR_INVALID_ARGUMENT;
    std::lock_guard<std::mutex> lock(_poseMutex);
    if (!_hasPose) return HUSK_VR_ARKIT_ERROR_NO_FRAME;
    *outPose = _latestPose;
    return HUSK_VR_ARKIT_SUCCESS;
}

- (void)session:(ARSession *)session didUpdateFrame:(ARFrame *)frame {
    (void)session;
    const simd_float4x4 transform = frame.camera.transform;
    simd_float3x3 rotation{};
    rotation.columns[0] = simd_make_float3(
        transform.columns[0].x, transform.columns[0].y, transform.columns[0].z);
    rotation.columns[1] = simd_make_float3(
        transform.columns[1].x, transform.columns[1].y, transform.columns[1].z);
    rotation.columns[2] = simd_make_float3(
        transform.columns[2].x, transform.columns[2].y, transform.columns[2].z);
    const simd_quatf orientation = simd_quaternion(rotation);
    const simd_float3 position = simd_make_float3(
        transform.columns[3].x,
        transform.columns[3].y,
        transform.columns[3].z);

    HuskVRARKitPose pose = {};
    pose.orientation_xyzw[0] = orientation.vector.x;
    pose.orientation_xyzw[1] = orientation.vector.y;
    pose.orientation_xyzw[2] = orientation.vector.z;
    pose.orientation_xyzw[3] = orientation.vector.w;
    pose.position_xyz[0] = position.x;
    pose.position_xyz[1] = position.y;
    pose.position_xyz[2] = position.z;

    const double sensorTimestampNs = frame.timestamp * 1000000000.0;
    const auto hostNow = std::chrono::steady_clock::now().time_since_epoch();
    const int64_t hostNowNs =
        std::chrono::duration_cast<std::chrono::nanoseconds>(hostNow).count();

    switch (frame.camera.trackingState) {
        case ARTrackingStateNormal:
            pose.tracking_state = HUSK_VR_ARKIT_TRACKING_NORMAL;
            pose.orientation_valid = 1;
            pose.position_valid = 1;
            break;
        case ARTrackingStateLimited:
            pose.tracking_state = HUSK_VR_ARKIT_TRACKING_LIMITED;
            break;
        case ARTrackingStateNotAvailable:
        default:
            pose.tracking_state = HUSK_VR_ARKIT_TRACKING_NOT_AVAILABLE;
            break;
    }

    std::lock_guard<std::mutex> lock(_poseMutex);
    if (std::isfinite(sensorTimestampNs) && sensorTimestampNs > 0.0) {
        const int64_t sensorNs = static_cast<int64_t>(sensorTimestampNs);
        if (!_hasClockOffset) {
            _clockOffsetNs = hostNowNs - sensorNs;
            _hasClockOffset = true;
        }
        const int64_t runtimeTimestampNs = sensorNs + _clockOffsetNs;
        pose.timestamp_ns = runtimeTimestampNs > 0
            ? static_cast<uint64_t>(runtimeTimestampNs) : 0;
    }
    _latestPose = pose;
    _hasPose = true;
}

@end

static std::mutex gProviderMutex;
static __strong HuskARKitTrackingProvider *gProvider = nil;

extern "C" int32_t husk_vr_arkit_is_supported(void) {
    return [ARWorldTrackingConfiguration isSupported] ? 1 : 0;
}

extern "C" HuskVRARKitResult husk_vr_arkit_start(void) {
    std::lock_guard<std::mutex> lock(gProviderMutex);
    if (gProvider != nil && gProvider.isRunning) {
        return HUSK_VR_ARKIT_SUCCESS;
    }
    if (![ARWorldTrackingConfiguration isSupported]) {
        return HUSK_VR_ARKIT_ERROR_UNSUPPORTED;
    }

    HuskARKitTrackingProvider *provider =
        [[HuskARKitTrackingProvider alloc] init];
    const HuskVRARKitResult result = [provider start];
    if (result == HUSK_VR_ARKIT_SUCCESS) {
        gProvider = provider;
    }
    return result;
}

extern "C" void husk_vr_arkit_stop(void) {
    std::lock_guard<std::mutex> lock(gProviderMutex);
    [gProvider stop];
    gProvider = nil;
}

extern "C" HuskVRARKitResult husk_vr_arkit_get_pose(
    HuskVRARKitPose *out_pose) {
    if (out_pose == nullptr) return HUSK_VR_ARKIT_ERROR_INVALID_ARGUMENT;

    HuskARKitTrackingProvider *provider = nil;
    {
        std::lock_guard<std::mutex> lock(gProviderMutex);
        provider = gProvider;
    }
    if (provider == nil) {
        return HUSK_VR_ARKIT_ERROR_NOT_RUNNING;
    }
    return [provider copyLatestPose:out_pose];
}
