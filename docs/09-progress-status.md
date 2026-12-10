# Husk VR progress memo

Last updated: 2026-12-10
Working branch: `vr/runtime-foundation`
Current branch head at memo creation: `376acc0b350fe245b1ba16972d5324035c9b3763`

This file is the durable handoff/status record. Update it whenever a meaningful milestone lands. Keep implementation, CI, app-build, and physical-device status separate.

## User decisions

- Initial viewer output should be uncomplicated: full-screen landscape presentation, left/right 50:50 split with a center divider.
- Do not block the first visual test on lens-distortion correction, chromatic correction, measured IPD, or elaborate viewer calibration. Keep these as later quality improvements.
- Preserve the long-term goal: iPhone-hosted Android/Quest VR app compatibility, with OpenXR, 6DoF, hands/fingers, stereo rendering, and actual app execution.
- Do not trigger CI for every small edit. Batch changes and run verification at meaningful checkpoints.
- Tell the user explicitly when an app build is genuinely ready and when physical-device testing is needed.

## What is actually present

### Husk Android execution work (separate from VR runtime)

- The repository already contains the original QEMU-based Android guest architecture and an experimental native Android translation layer.
- The QEMU architecture boots a real ARM64 Android guest under QEMU TCG. The project architecture notes still mark guest userspace/frames/input milestones as incomplete.
- The translation layer has an APK store, APK scanner/reporting, ELF/relocation analysis, 16 KiB page planning, device-probe code, JNI/NativeActivity and graphics/audio/input-related source scaffolding in `src/translation-layer-next/` and `src/java-framework/`.
- The translation-layer document explicitly says M0 is the APK store/reports/device checks; nothing opens an Android app yet. M1-M6 (ART execution, native library loading, Activity/framework, NativeActivity/GLES, audio/input/storage/network) are not complete.
- Therefore: **there is meaningful Android compatibility groundwork in Husk, but it is not a finished Android runtime and is not yet connected to this OpenXR VR path.**

### OpenXR and VR work

- Khronos OpenXR 1.1.65 headers and loader/runtime negotiation ABI are pinned/vendored.
- Runtime interface negotiation and a partial OpenXR command dispatch exist.
- System/view, Session/frame loop, reference-space, tracking-snapshot, Metal graphics binding, Metal swapchain, and first side-by-side compositor code exist.
- ARKit provider is wired into the VR Lab permission/start/stop path; latest pose is pulled at `xrWaitFrame`.
- The VR Lab is a development display/host test surface, not an Android APK launcher or a completed OpenXR client path.
- The current stereo compositor draws two submitted eye images into left/right halves of a full-screen `CAMetalLayer`. The center divider is a visual guide. No lens correction is required for the first simple split-screen milestone.
- The real production OpenXR HMD system descriptor is still gated by verified calibration/presentation/tracking data. Synthetic descriptors are used only by host tests.

## Verification status at this memo

- Host smoke tests on workflow run 48543960877: **passed** (OpenXR ABI/instance, session/frame loop, headset calibration/stereo view test, ARKit tracking adapter).
- iOS arm64 compile job on that run: **queued / not yet confirmed** at memo creation.
- Earlier iOS compile attempts failed; fixes were applied to the ARKit quaternion conversion and embedded Metal shader source. Do not treat those earlier failed runs as a successful build.
- Full Xcode app build: **not completed**.
- Simulator build/run: **not completed**.
- Physical iPhone install/run: **not completed**.
- Actual OpenXR client loading: **not tested**.
- Android APK execution through the VR path: **not implemented/tested**.
- Quest title compatibility: **not tested**.

## Remaining work — in dependency order

1. **Build gate:** finish iOS arm64 compile; then run a full XcodeGen/Xcode app build and fix integration errors.
2. **First device visual gate:** install on iPhone; verify full-screen 50:50 split, display orientation, frame submission, and no crashes. ARKit camera permission/start/stop and basic pose continuity can be tested here.
3. **OpenXR application gate:** connect an actual OpenXR client to the iOS-hosted runtime; implement any missing loader/runtime host bridge and lifecycle details.
4. **Tracking/input gate:** calibrated camera-to-head pose, controller/input actions, hand tracking and finger joints, with timestamp/latency/loss handling.
5. **Android compatibility integration gate:** define the guest/app process boundary, connect the existing APK/ART/JNI/NativeActivity/NDK compatibility components to OpenXR, and map Android lifecycle, surfaces, graphics, audio and input into the VR host.
6. **Graphics compatibility gate:** support the app's required GLES/Vulkan feature set through a validated translation path to Metal; do not claim general Vulkan/Quest parity without per-feature tests.
7. **Game test gate:** use a named, legitimately obtained test app; test launch, rendering, input, audio, tracking and stability. Compatibility is app-by-app.

## Explicit architecture distinction

OpenXR is the XR application/runtime API; it does not provide Android's Java framework, JNI, NativeActivity, Android services, package manager, or APK loader. An Android Quest APK needs both sides:

- Android app compatibility/execution layer (ART/framework/JNI/NDK/NativeActivity and required services).
- OpenXR-facing runtime bridge that routes the app's XR calls and frame submissions to the iOS tracking/Metal host.

The current repository has early foundations for both domains, but the two are not integrated into a working Quest APK launch pipeline.

## Next concrete action

Wait for the latest iOS arm64 compile result. If it passes, make a single batched full-app build/integration checkpoint. Do not ask the user to build yet until the full app target is known to compile.
