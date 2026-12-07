# HuskVR native subsystem

This directory is the isolated native boundary for the experimental VR runtime.

Current status:
- C ABI types and a platform-neutral runtime lifecycle scaffold are being introduced.
- No OpenXR loader/runtime negotiation is implemented yet.
- No ARKit tracking, hand tracking, stereo compositor, Vulkan translation, or Android VR game launch is implemented here yet.
- The ordinary Husk UI and launch path remain unchanged.

Keep platform frameworks out of public C headers. Swift and Objective-C++ may provide host adapters; the runtime core must remain testable without UIKit, ARKit, Metal, or Android headers.

See [docs/07-vr-runtime-foundation.md](../../../../docs/07-vr-runtime-foundation.md) for architecture and acceptance gates.
