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
5. **Reference-space lifecycle and relative transforms added:** dispatch includes `xrEnumerateReferenceSpaces`, `xrCreateReferenceSpace`, `xrLocateSpace`, and `xrDestroySpace`. `VIEW` is enumerable; `LOCAL` is exposed only when positional tracking is declared. Same-type static offsets are composed and inverted; cross-type locations return no valid flags. Static transforms never claim tracked bits.
6. **Calibrated stereo view location added (host test source updated; execution deferred):** `xrLocateViews` requires an active frame, a same-session base space, verified stereo calibration, and a timestamped tracking snapshot in the runtime monotonic time domain. It returns two eye poses transformed into the requested `LOCAL` or `VIEW` base space, using measured IPD/FOV and valid/tracked flags only when a valid sample is available. Missing or stale samples fail rather than fabricating a pose. The system descriptor carries the optical calibration.
7. **Tracking snapshot boundary added:** platform adapters publish complete 6DoF samples with an explicit `XrTime` timestamp. The ARKit adapter maps its sensor timestamp into the host `steady_clock` domain, and `HuskVRARKitRuntimeBridge` explicitly publishes the latest normal-tracking pose into the runtime snapshot. The application must start ARKit only after its camera-permission flow and call the bridge before `xrLocateViews`; automatic startup is intentionally absent. Physical-device validation remains required.
8. **System dispatch foundation:** `xrGetSystem`, `xrGetSystemProperties`, primary-stereo view configuration, per-eye dimensions, and opaque blend-mode enumeration consume the verified descriptor. Host tests use synthetic calibration only; production iOS remains unavailable until real viewer calibration and tracking are published.
9. **Next: Metal compositor.** Connect a native Metal stereo presentation backend, then implement graphics requirements, swapchain image ownership/lifecycle, and real display pacing. Do not advertise a graphics extension or set `shouldRender` until the complete present path works.
10. Call the ARKit runtime bridge from the app's per-frame path, then validate pose continuity, coordinate conventions, tracking loss, clock alignment, and latency on the mounted iPhone.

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

- **Metal graphics binding foundation added (host test and iOS compile pending):** the runtime advertises `XR_KHR_metal_enable`, returns the system Metal device through `xrGetMetalGraphicsRequirementsKHR`, validates that the session command queue belongs to that device, and accepts `XrGraphicsBindingMetalKHR` in `xrCreateSession`.
- **Metal swapchain lifecycle added:** the runtime allocates three private Metal texture-array images per swapchain and exposes them as `XrSwapchainImageMetalKHR`. Acquire, wait, and release use FIFO image ownership; `xrWaitSwapchainImage` fences the shared Metal queue so earlier app rendering has completed before the image is handed back.
- **First stereo compositor pass added:** `xrEndFrame` accepts one primary projection layer with two views, samples the released swapchain images/slices, and renders left/right images side-by-side into a host-attached `CAMetalLayer`. `HuskVRMetalCompositorView` provides the UIKit/SwiftUI display surface and attaches/detaches its layer with view lifecycle.
- **VR Lab host screen connected:** a development entry point now opens the Metal compositor surface, requests camera permission explicitly, starts/stops the ARKit provider, and clears the last tracking sample on stop. `xrWaitFrame` pulls the newest ARKit pose into the OpenXR tracking snapshot before view-location calls. This is a host integration test surface, not yet a complete headset/game launcher.
- The compositor is intentionally a **basic side-by-side presenter**, not an optically calibrated phone-headset compositor yet. Lens distortion, chromatic correction, viewer-specific warp, per-eye optical geometry, reprojection, and display-clock prediction remain unimplemented.
- Host smoke tests use a fake Metal bridge to validate OpenXR dispatch, swapchain ownership, and projection-layer routing. They do not validate Apple's Metal driver or actual display presentation. The iOS workflow now also compiles the Objective-C++ Metal bridge; the workflow has not yet been run for this batch.
- ARKit can now be started from the VR Lab permission flow and its newest pose is copied during `xrWaitFrame`. Sensor-clock alignment, tracking quality under headset mounting, real viewer calibration, and physical 6DoF validation remain open. Production system discovery remains unavailable until a verified phone/viewer descriptor is published.
- The SwiftUI Metal display component is reachable through the development-only VR Lab entry point. It is not yet connected to an actual OpenXR application launch route. Runtime registration/loader integration, a real OpenXR client app, input/action handling, controller and finger tracking, Android framework/JNI compatibility, Quest service compatibility, and actual Android/Quest game execution remain open.
- **Next:** integrate the display surface into the VR host lifecycle, connect ARKit snapshots to the frame loop, add lens calibration/warp, then validate on the mounted iPhone. Do not claim Quest game compatibility until a named, legally obtained test app launches and renders.

