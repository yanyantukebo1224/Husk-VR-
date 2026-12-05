# HuskXR hand tracking: implementation status

## Implemented on the native iOS host

- ARKit world tracking publishes the host head/camera pose and world-aligned camera transform.
- Vision detects up to two hands and maps its 21 landmarks into the OpenXR default 26-joint ordering.
- Wrist and finger landmarks are published independently with per-joint confidence. Palm and the four long-finger metacarpals are inferred from nearby landmarks.
- Hand inference is sampled at up to 30 Hz while head pose can continue at the ARKit frame rate. This avoids intentionally queuing every camera frame for Vision.
- A failed Vision frame clears hand activity and pinch state, cancels any active drag, and prevents a late queued frame from republishing after tracking is stopped.
- Pinch uses thumb-tip/index-tip separation normalized by that hand's detected palm width. Hysteresis enters below 0.28 palm widths and releases at 0.42, avoiding dependence on the estimated metric depth.
- Pinch publishes an OpenXR select-style boolean/float signal and updates a host 3D drag lifecycle (begin, anchored delta, release, tracking-loss cancellation).
- The GLES OpenXR backend exposes `XR_EXT_hand_tracking`, 26 joint locations, estimated bone-axis orientations, hand-palm action spaces, and select/pinch actions.
- Portable C tests cover snapshot publication/reset, controller pose state, drag begin/move/release/cancel, OpenXR action state, hand tracker creation, and valid joint position/orientation flags.

## Accuracy boundary

This is a monocular camera + Vision hand-pose implementation, not a sensor-measured 3D skeleton.

- Vision supplies 2D landmarks. On devices that support ARKit smoothed scene depth, each landmark samples its own registered depth-map value (accepted range 0.15–3.0 m). On devices without scene depth, including the iPhone 16e target, the host falls back to one hand-level depth estimated from apparent palm width (75 mm reference, clamped to 0.25–1.20 m).
- The 26-joint skeleton includes inferred palm/metacarpal positions; it is not 26 independently observed joints.
- Joint orientation follows the outgoing bone direction. Rotation around the bone axis is not observable from this method, so orientation is approximate.
- Pinch is scale-normalized in the image plane. On depth-capable devices the 3D midpoint uses per-landmark scene depth; on the iPhone 16e fallback it inherits the shared hand-depth estimate.
- The 30 Hz Vision rate is a sampling target, not a guaranteed throughput or latency measurement.
- The rear camera/world-tracking arrangement assumes the camera can see the user's hands. Device placement and lighting can prevent detection.
- ARKit camera pose is 6DoF for the camera. It does not make the estimated hand depth independently accurate 6DoF.

## Still required before calling hand tracking complete

1. **On-device camera validation:** verify left/right chirality, camera orientation/intrinsics alignment, landmark stability, and actual inference rate on the target iPhone.
2. **Metric hand calibration:** validate the scene-depth sampling path on LiDAR devices; for the iPhone 16e monocular fallback, add a guided per-user scale/depth calibration and report degraded confidence when calibration is unavailable.
3. **Full 3D joint orientation:** add a depth-aware hand-pose source or a constrained hand kinematic solver; do not label bone-axis estimates as fully tracked rotations.
4. **Interaction profiles:** compare QuestCraft/MCXR and HandPhysicsLab's exact action paths and binding expectations. Add the profiles and bindings those apps request rather than assuming a generic simple-controller mapping is sufficient.
5. **Real game interaction:** verify that pinch/select and action spaces cause the expected in-game menu and object interactions. The host drag state is not a substitute for an app's world-space grab implementation.
6. **Controller fusion:** verify which Joy-Con models expose `GCController.motion` on the installed iOS version; calibrate left/right identity, controller-to-hand offset, and IMU drift. Add haptics only for devices that expose a supported haptic actuator.
7. **Device validation:** test sustained tracking, thermal behavior, frame pacing, tracking loss/reacquisition, and stereo presentation during a real guest session.

## Acceptance checklist

| Area | Current state | Evidence still needed |
|---|---|---|
| Head pose | Implemented | iPhone runtime validation |
| 2D hand landmarks | Implemented | Device/lighting validation |
| 26-joint OpenXR mapping | Implemented with inferred joints | App compatibility validation |
| Joint orientation | Approximate bone-axis orientation | Full 3D rotation source/solver |
| Pinch/select | Implemented with scale-normalized hysteresis | Physical interaction tests |
| Host drag lifecycle | Implemented and C-tested | Connect to game-specific interaction |
| Joy-Con buttons/axes | Existing GameController path | Joy-Con model-specific validation |
| Joy-Con pose | Conditional IMU + visible-hand fusion | Identity/offset/drift calibration |
| Haptics | Not implemented | Device capability/API work |
| QuestCraft / HandPhysicsLab | Not verified | Launch, menus, in-game interaction |
| Full-screen stereo | Not verified | Real game EGL + iPhone display test |
| Full iOS build | Not verified | XcodeGen + Xcode build with all artifacts |

## Build and test boundary

GitHub Actions validates the portable C/OpenXR backend with stub EGL/GLES entry points. It does not compile Swift, link the iOS app, validate ANGLE on device, or establish QuestCraft/HandPhysicsLab compatibility. The iOS app still requires a macOS/Xcode build with the QEMU dylib, ANGLE, guest image, firmware, and other build artifacts staged as described by `src/app/project.yml` and `scripts/build_ios.sh`.
