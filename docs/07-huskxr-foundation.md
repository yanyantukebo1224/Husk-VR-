# HuskXR foundation status

## Implemented in this branch

- Internal C tracking snapshot with synchronized publication and copy-out.
- Head pose (position and quaternion).
- A 26-joint hand array ordered to match the joint ordering used by
  `XR_EXT_hand_tracking`.
- Per-frame hand reset so joints from a previously detected frame cannot remain
  marked valid after a hand disappears.
- Runtime lifecycle state for the host-side provider.
- iOS ARKit world-tracking provider and Vision hand-landmark provider.
- A diagnostic SwiftUI view that reports sensor state.
- A four-slot controller snapshot fed by iOS GameController, including buttons,
  sticks and triggers for later OpenXR action-set mapping.

Vision supplies 21 two-dimensional landmarks. The provider maps those into the
26-joint layout: palm and metacarpal joints are estimates, and depth uses a
fixed 0.48 m projection. This is an interoperability-shaped data layout, not
metric 3D hand tracking or a conformant OpenXR implementation. Controller
snapshots currently contain buttons and analog axes only; they do not provide
controller position/orientation or tracked controller velocities.

## Not implemented or verified

This is not yet a complete Khronos OpenXR runtime. It does not export the OpenXR
core ABI, implement loader runtime negotiation, create XrInstance/XrSession/
XrSpace objects, provide swapchains, or submit stereo frames. The C interface
is an internal host-side sensor bridge for those future components.

QuestCraft is also not yet integrated. Its launcher, Java/Android dependencies,
Minecraft account flow, VR mod stack, graphics submission, and controller
bindings must be brought up against Husk's Android compatibility layer. It is
not a drop-in APK integration.

## Next milestones

1. Pin and vendor Khronos OpenXR-Headers, then implement loader negotiation and
   the OpenXR core ABI in a separate C runtime target.
2. Build a Metal stereo compositor and frame pacing path.
3. Map ARKit/Vision/controller data into OpenXR spaces and
   XR_EXT_hand_tracking.
4. Validate a minimal OpenXR application before introducing QuestCraft.
5. Integrate QuestCraft's launcher and dependencies and test on hardware.

Reference: https://registry.khronos.org/OpenXR/
