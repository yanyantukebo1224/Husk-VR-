# HuskVR native subsystem

This directory is the isolated native boundary for the experimental VR runtime.

Current status:
- C ABI types and a platform-neutral runtime lifecycle scaffold are being introduced.
- Khronos OpenXR 1.1.65 headers are vendored and pinned.
- The runtime exports the Khronos loader negotiation entry point and supplies a minimal command dispatch for extension/layer enumeration, instance creation/destruction, instance properties, and event polling.
- The current runtime exposes no extensions, no API layers, and no HMD/system; `xrGetSystem` and all graphics/tracking/session functionality remain unimplemented.
- No ARKit tracking, hand tracking, stereo compositor, Vulkan translation, Android guest-runtime bridge, or Quest game launch is implemented here yet.
- The ordinary Husk UI and launch path remain unchanged.

Keep platform frameworks out of public C headers. Swift and Objective-C++ may provide host adapters; the runtime core must remain testable without UIKit, ARKit, Metal, or Android headers.

See [docs/07-vr-runtime-foundation.md](../../../../docs/07-vr-runtime-foundation.md) for architecture and acceptance gates, and [docs/08-openxr-upstream.md](../../../../docs/08-openxr-upstream.md) for the pinned Khronos contract and platform boundary.
