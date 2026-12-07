# Husk VR runtime foundation

Status: **architecture and first native boundary scaffold**. This document deliberately distinguishes code that exists from runtime behavior that has not been implemented or tested.

Target: an iOS-hosted runtime for Android ARM64 VR applications, with a long-term device acceptance target of 6DoF head tracking, tracked hands/finger joints, stereo rendering, and real game execution. A successful compile or a synthetic frame is not device-complete VR.

## Non-negotiable constraints

1. Preserve the existing non-VR Husk launch path while the VR path is developed on `vr/runtime-foundation`.
2. Do not present a feature as supported until it has passed a physical-device test on the declared iPhone/iOS combination.
3. OpenXR is the application-facing API. Meta VrApi is a legacy Quest-native API, not a portable iOS runtime and not a substitute for OpenXR.
4. Quest-specific OpenXR extensions may be exposed only when their semantics can be implemented honestly. Unsupported extension requests must fail cleanly.
5. A runtime is not an Android system. APK execution additionally needs Android app lifecycle, JNI/Java framework, Android NDK ABI, graphics, audio, input, storage, and Quest service compatibility.
6. Do not bypass platform security, entitlement checks, DRM, account checks, or game ownership controls. The runtime targets user-provided, legitimately obtained software and documented compatibility interfaces.

## Runtime topology

```
Android ARM64 VR application
  ├─ OpenXR loader ABI / runtime negotiation
  ├─ Android NativeActivity / GameActivity + JNI
  ├─ Android framework and NDK compatibility
  └─ Quest vendor extensions (selective compatibility)
            │
            ▼
Husk Android application compatibility layer
            │
            ▼
Husk XR runtime (native C/C++)
  ├─ OpenXR runtime interface and dispatch
  ├─ Instance / System / Session / Space / Action state
  ├─ frame timing, wait/begin/end frame
  ├─ swapchain and stereo view configuration
  ├─ tracking provider abstraction
  └─ extension registry and capability reporting
            │
       ┌────┴─────────────┐
       ▼                  ▼
iOS tracking host      Graphics host
ARKit / CoreMotion     Metal compositor
camera hand tracking   image/swapchain bridge
       └────┬─────────────┘
            ▼
       UIKit / iOS host
```

The OpenXR loader and runtime are separate components. The loader locates and negotiates with a runtime; it is not itself the runtime. The initial implementation must choose and pin a known Khronos OpenXR-SDK revision, inspect its loader runtime-interface ABI, and build only the required loader/runtime pieces for iOS. Do not assume the upstream loader has a supported iOS target without verifying its platform source and build configuration.

## Important platform reality

A phone-mounted VR viewer can provide the optical arrangement and split-screen viewing geometry for an iPhone-based headset. The host still has to calibrate lens distortion, eye separation, per-eye projection, focus, and the phone-to-head transform; the viewer itself does not provide electronic tracking. ARKit world tracking can supply 6DoF camera/device pose from visual-inertial odometry, but the camera must retain a usable view of the environment. The current provider reports the ARKit camera pose, not yet the calibrated headset eye-center pose. It does not provide tracked Touch controllers or Quest-equivalent hand joints. iPhone hand tracking is a separate vision subsystem and must be implemented and validated independently.

Metal is the native iOS graphics API. Vulkan is not a native iOS API. If an Android game requires Vulkan, investigate a translation layer such as MoltenVK where technically and legally suitable, but validate the exact Vulkan feature/extension set and performance. Do not claim full Vulkan or Quest GPU parity.

## First implementation boundaries

- `HuskVRTypes.h`: stable C ABI types shared by Swift/Objective-C++ and C++.
- `HuskVRRuntime.hpp/.cpp`: platform-neutral lifecycle state model and capability reporting. This is not yet an OpenXR runtime implementation.
- `HuskVRARKitProvider.h/.mm`: optional iOS host adapter exposing ARKit world-tracking pose through a platform-neutral C ABI. It is not started automatically.
- `HuskVRSystemProvider.hpp/.cpp`: validated headset descriptor boundary and OpenXR system/view-query dispatch. A production system remains unavailable until a calibrated stereo display and tracking descriptor is explicitly published.
- `HuskVRHeadsetCalibration.hpp/.cpp`: validates a measured camera-to-head transform, IPD, per-eye FOV/resolution, and converts valid camera poses into calibrated left/right eye poses. Real viewer measurements and optical validation are still required.
- `HuskVRTrackingAdapter.hpp/.cpp`: accepts only normal ARKit samples with valid position, orientation, and timestamp, then normalizes and converts them into the runtime's 6DoF pose type.
- `HuskVRHost.h`: host callbacks for monotonic time, tracking snapshots, and graphics integration; no UIKit/ARKit types cross the C ABI.
- `HuskVR/README.md`: integration and test gates.

The first native milestone is deliberately narrow: compile the host/runtime boundary into the existing iOS target without changing the default Husk UI or launch behavior. Next milestones implement the OpenXR runtime ABI, tracking providers, and graphics path independently, with tests at each boundary.

## OpenXR implementation sequence

1. **Complete:** pin Khronos OpenXR-SDK and SDK-Source revisions, vendor the generated headers, and retain the upstream license notice (see [08-openxr-upstream.md](08-openxr-upstream.md)).
2. **Complete (host smoke-tested):** implement loader/runtime negotiation using the pinned runtime interface version and ABI. The arm64 ABI layout checks, loader-info compatibility helper, exported negotiation entry point, and initial command dispatch are present. The GitHub Actions host smoke test passes.
3. **System provider foundation added:** OpenXR system lookup, system properties, primary stereo view configuration, per-eye view limits, and opaque blend-mode enumeration now consume a validated provider descriptor. Host tests publish a synthetic descriptor only inside the test process. Production still returns `XR_ERROR_FORM_FACTOR_UNAVAILABLE` until a real headset calibration/display provider publishes verified data.
4. **OpenXR Session/frame dispatch connected (host smoke-tested):** the runtime dispatch now exposes `xrCreateSession`, `xrDestroySession`, `xrBeginSession`, `xrEndSession`, `xrRequestExitSession`, `xrWaitFrame`, `xrBeginFrame`, and `xrEndFrame`. Session state events are queued for `xrPollEvent`. The platform-neutral frame-loop core is linked into the OpenXR ABI test. This is still a non-rendering scaffold: `shouldRender` is false, non-empty composition layers are rejected, graphics bindings/swapchains and real display pacing are not implemented, and the runtime does not yet advertise a graphics extension.
5. **Reference-space lifecycle and relative transforms added (host smoke test pending):** dispatch now includes `xrEnumerateReferenceSpaces`, `xrCreateReferenceSpace`, `xrLocateSpace`, and `xrDestroySpace`. `VIEW` is enumerable; `LOCAL` is exposed only when the validated system descriptor declares positional tracking. Same-type reference-space offsets can be composed and inverted; cross-type locations return no valid location flags rather than inventing a transform. Static offset results set valid bits but never tracked bits. Session destruction is rejected while child spaces remain alive. Live pose sampling, `xrLocateViews`, graphics binding, swapchains, and a real host display clock remain next.
6. **Headset calibration math added:** calibrated left/right eye poses are derived from ARKit camera pose using the measured camera-to-head transform and IPD, with per-eye FOV and render dimensions. Host tests reject unverified optics, invalid IPD/FOV, and invalid tracking samples. The ARKit adapter separately rejects limited tracking and malformed pose data. Physical viewer measurements and optical validation remain pending.
7. **Tracking provider source added (device validation pending):** add the ARKit world-tracking adapter behind a C ABI, then validate camera permission, pose continuity, coordinate convention, tracking-loss behavior, and latency on the target iPhone in the headset mount.
8. **OpenXR System dispatch foundation added:** a verified `SystemDescriptor` gate now backs `xrGetSystem`, `xrGetSystemProperties`, primary-stereo view configuration, two eye-view dimensions, and opaque blend-mode enumeration. Host tests use an explicitly synthetic descriptor; production iOS remains unavailable until calibrated headset and tracking capabilities are actually published.
9. Measure the phone/viewer combination, validate lens distortion and per-eye projection, then implement the Metal stereo compositor; expose an HMD System only after the complete presentation/tracking path is validated.
10. Implement spaces, predicted display timing from the real host clock, view location, and swapchain lifecycle.
11. Integrate Android loader discovery and environment conventions expected by the target application package.
12. Add Quest extension compatibility one extension at a time, based on actual game requirements.

## Acceptance gates

| Gate | Required evidence |
|---|---|
| A. Native boundary | Xcode build for arm64 iOS simulator/device; no regression to standard Husk launch |
| B. Runtime negotiation | Real OpenXR test app loads the runtime and creates/destroys an instance |
| B2. System discovery | Physical viewer calibration publishes a verified descriptor; app queries system and stereo views |
| C. Session | OpenXR Session API, state events, frame loop, and invalid-call tests pass |
| D. Stereo | Both eye swapchains render and present on the physical target setup |
| E. 6DoF | Physical-device pose trace has stable position and orientation with documented coordinate spaces |
| F. Hands | All required hand joints update from real sensor input; confidence/loss behavior tested |
| G. Android integration | Android ARM64 test APK loads OpenXR and launches through Husk's Android compatibility layer |
| H. Game compatibility | Named, legally obtained Quest title reaches interactive gameplay on the physical setup |

No gate is complete by documentation or compilation alone. Record device model, OS build, runtime revision, test application, logs, and known limitations for every pass.


## Latest implementation update

- `HuskVRTrackingSnapshot.hpp/.cpp` stores validated 6DoF samples in the runtime monotonic `XrTime` domain. Platform adapters must explicitly convert their sensor clock before publishing.
- The verified system descriptor now includes the complete measured headset calibration (camera-to-head transform, IPD, per-eye FOV, and eye dimensions). Descriptor publication is rejected if the optical calibration is incomplete or inconsistent.
- `xrLocateViews` is now dispatched for primary stereo. It requires an active frame, a same-session base space, verified calibration, and a fresh tracking snapshot. It returns two eye poses in `LOCAL` or `VIEW` base space and reports valid/tracked flags only when a valid sample is available. Missing or stale samples fail rather than generating a synthetic pose.
- The ARKit adapter is not yet wired to the runtime snapshot: its sensor timestamp must first be mapped into the runtime monotonic clock domain. Camera permission, physical viewer calibration, and mounted-device tracking validation remain open.
- **Next milestone: Metal compositor.** Connect a native Metal stereo presentation backend, then implement graphics requirements, swapchain image ownership/lifecycle, and real display pacing. Do not advertise a graphics extension or set `shouldRender` until the complete present path works.
