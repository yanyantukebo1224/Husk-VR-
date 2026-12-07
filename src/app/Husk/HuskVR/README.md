# HuskVR native subsystem

This directory is the isolated native boundary for the experimental VR runtime.

Current status:
- C ABI types and a platform-neutral runtime lifecycle scaffold are being introduced.
- Khronos OpenXR 1.1.65 headers are vendored and pinned.
- The runtime exports the Khronos loader negotiation entry point and supplies a minimal command dispatch for extension/layer enumeration, instance creation/destruction, instance properties, and event polling.
- The dispatch includes `xrGetInstanceProcAddr` for valid instances and distinguishes unsupported form factors from a temporarily unavailable HMD.
- The current runtime exposes no extensions or API layers. `xrGetSystem` returns `XR_ERROR_FORM_FACTOR_UNAVAILABLE` until a verified physical HMD/system provider is connected; graphics, tracking, sessions, spaces, swapchains, and game launch remain unimplemented.
- The host ABI/instance smoke tests pass in GitHub Actions; no Xcode or physical-device test has been completed.
- No ARKit tracking, hand tracking, stereo compositor, Vulkan translation, Android guest-runtime bridge, or Quest game launch is implemented here yet.
- The ordinary Husk UI and launch path remain unchanged.

Keep platform frameworks out of public C headers. Swift and Objective-C++ may provide host adapters; the runtime core must remain testable without UIKit, ARKit, Metal, or Android headers.

See [docs/07-vr-runtime-foundation.md](../../../../docs/07-vr-runtime-foundation.md) for architecture and acceptance gates, and [docs/08-openxr-upstream.md](../../../../docs/08-openxr-upstream.md) for the pinned Khronos contract and platform boundary.
