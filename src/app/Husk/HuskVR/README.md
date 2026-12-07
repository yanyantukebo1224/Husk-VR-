# HuskVR native subsystem

This directory is the isolated native boundary for the experimental VR runtime.

Current status:
- C ABI types and a platform-neutral runtime lifecycle scaffold are being introduced.
- Khronos OpenXR 1.1.65 headers are vendored and pinned.
- The runtime exports the Khronos loader negotiation entry point and supplies command dispatch for extension/layer enumeration, instance creation/destruction, instance properties, system/view queries, Session lifecycle, frame calls, and event polling.
- The dispatch includes `xrGetInstanceProcAddr` for valid instances and distinguishes unsupported form factors from a temporarily unavailable HMD. Session events are queued for `xrPollEvent`; `xrWaitFrame` currently returns `shouldRender = XR_FALSE`, and `xrEndFrame` accepts only an empty layer list.
- The current runtime exposes no extensions or API layers. `HuskVRSystemProvider.hpp/.cpp` now gates `xrGetSystem` on an explicitly validated headset descriptor and implements `xrGetSystemProperties`, stereo view configuration enumeration/properties, per-eye view limits, and opaque blend-mode enumeration. Production has no published descriptor yet, so `xrGetSystem` correctly remains `XR_ERROR_FORM_FACTOR_UNAVAILABLE`. Session/frame loop, spaces, swapchains, and game launch remain unimplemented.
- The host ABI/instance smoke tests pass in GitHub Actions; no Xcode or physical-device test has been completed.
- `HuskVRARKitProvider.h/.mm` now provides an optional ARKit world-tracking adapter through a C ABI: start, stop, support query, and latest camera pose snapshot. It is not started automatically; camera permission is declared for VR mode.
- The ARKit adapter is source-implemented but not yet Xcode-built or device-tested. It reports the camera pose, not the calibrated headset eye-center pose.
- `HuskVRSystemProvider.hpp/.cpp` now defines a validated system descriptor gate. OpenXR `xrGetSystem`, `xrGetSystemProperties`, stereo view-configuration enumeration, per-eye recommended/max dimensions, and opaque blend-mode enumeration consume only a published descriptor. A descriptor is rejected unless calibration, stereo presentation, orientation tracking, and positional tracking are all explicitly verified.
- The host smoke test publishes a synthetic descriptor only inside the test process to validate dispatch. No production descriptor is currently published by the iOS host, so `xrGetSystem` correctly remains unavailable on a real device.
- `HuskVRSessionFrameLoop.hpp/.cpp` now backs the OpenXR Session/frame dispatch with tested lifecycle and strict wait/begin/end ordering. This is still non-rendering: no graphics binding, swapchains, real display pacing, or GPU submission are implemented.
- `HuskVRHeadsetCalibration.hpp/.cpp` validates camera-to-head transform, IPD, per-eye FOV/resolution, and derives calibrated left/right eye poses. Physical viewer measurements remain pending.
- `HuskVRTrackingAdapter.hpp/.cpp` converts only normal, fully valid ARKit 6DoF samples into the runtime pose type; limited/lost tracking is rejected. It is host-tested but not yet validated with physical ARKit samples.
- Hand/finger joints, Metal compositor, Vulkan translation, Android guest-runtime bridge, and Quest game launch remain unimplemented.
- The ordinary Husk UI and launch path remain unchanged.

Keep platform frameworks out of public C headers. Swift and Objective-C++ may provide host adapters; the runtime core must remain testable without UIKit, ARKit, Metal, or Android headers.

See [docs/07-vr-runtime-foundation.md](../../../../docs/07-vr-runtime-foundation.md) for architecture and acceptance gates, and [docs/08-openxr-upstream.md](../../../../docs/08-openxr-upstream.md) for the pinned Khronos contract and platform boundary.

- `HuskVRHeadsetCalibration.hpp/.cpp` validates the measured camera-to-head transform, IPD, per-eye FOV and eye resolution, then derives left/right eye poses from valid ARKit camera poses. It is math-only until real viewer measurements are supplied and physically checked; no Metal compositor is wired yet.
- `HuskVRSessionFrameLoop.hpp/.cpp` implements and host-tests a platform-neutral lifecycle and strict wait/begin/end frame-ordering core. It is not yet exposed through OpenXR session/frame commands and does not submit graphics work.
