# OpenXR upstream contract and pin

Status: **Khronos headers pinned; initial runtime negotiation and instance dispatch implemented and host-smoke-tested.**

## Upstream pin

The initial ABI contract is pinned to the signed Khronos OpenXR SDK release:

| Component | Version | Commit |
|---|---|---|
| OpenXR-SDK (generated headers and loader distribution) | `release-1.1.65` | `24a1f2b92d212501a2b1b8d30ffd53abf55fcfa8` |
| OpenXR-SDK-Source (loader/runtime source and design) | `release-1.1.65` | `a9f14c416e383d05c142f5a2539a91fe3931b52a` |

The SDK release tag was signed and GitHub reports its signature as verified. The vendored headers are from the SDK commit above, not from a moving `main` branch.

Vendored under `src/app/Husk/HuskVR/OpenXR/`:

- `openxr.h`
- `openxr_platform.h`
- `openxr_platform_defines.h`
- `openxr_loader_negotiation.h`

The upstream headers retain their Khronos copyright and SPDX notices. The upstream Apache-2.0 license text is kept in `LICENSES/Khronos-OpenXR-SDK-Apache-2.0.txt`.

## Critical platform distinction

Khronos' standard loader documentation describes loader builds for Windows, Linux, macOS, and Android; it does not provide an iOS loader target. The runtime/loader negotiation structs themselves are portable C ABI definitions, but that does **not** make the desktop/Android loader directly usable on iOS.

Android runtime discovery is also Android-specific. The Android loader can query an OpenXR RuntimeBroker ContentProvider or system runtime provider and then load an ABI-specific shared library. Husk's iOS host does not have that Android package/provider environment. The Android compatibility layer will need a deliberate bridge for the Android guest's runtime discovery and the actual guest library-loading path.

Therefore this project will not copy the Android runtime manifest mechanism and pretend it works on iOS. It will keep these boundaries separate:

1. Khronos OpenXR API and loader/runtime ABI contract.
2. Husk's iOS-native host/runtime implementation.
3. Android guest-facing runtime discovery and library loading compatibility.
4. Tracking and presentation providers, which must be backed by real hardware capabilities.

## What is implemented now

- The official 1.1.65 headers are vendored.
- `HuskVROpenXRABI.cpp` includes the official negotiation header and contains arm64 struct-layout `static_assert` checks (not yet verified by a build).
- `loaderInfoSupportsRuntimeInterfaceV1` validates the loader-info envelope and interface-version range.
- `tests/openxr_abi_smoke.cpp` covers null, valid, incompatible-version, wrong-struct, and undersized-struct inputs; run it with `sh scripts/test_openxr_abi.sh` on a host with Clang.

## Implemented slice

- The exported `xrNegotiateLoaderRuntimeInterface` entry point is implemented for Runtime Interface v1 and OpenXR API 1.1.
- `xrGetInstanceProcAddr` dispatches the implemented core commands, including itself for a valid instance, and follows the null-instance lookup restrictions.
- Unsupported form factors return `XR_ERROR_FORM_FACTOR_UNSUPPORTED`; the supported HMD form factor returns `XR_ERROR_FORM_FACTOR_UNAVAILABLE` until a verified physical provider is connected.
- Implemented commands: `xrEnumerateApiLayerProperties`, `xrEnumerateInstanceExtensionProperties`, `xrCreateInstance`, `xrDestroyInstance`, `xrGetInstanceProperties`, `xrGetSystem`, and `xrPollEvent`.
- The runtime reports zero API layers and zero extensions. `xrGetSystem` is present and explicitly returns `XR_ERROR_FORM_FACTOR_UNAVAILABLE` because no physical HMD/system provider is connected. Session, spaces, swapchains, frame loop, views, and actions are not implemented.
## Not implemented yet

- No Android RuntimeBroker/provider implementation.
- No 6DoF, hand tracking, stereo compositor, or Quest game launch.

The expanded ABI/runtime smoke-test runner has passed in GitHub Actions. An ARKit world-tracking host adapter has now been added behind a platform-neutral C ABI, but its Objective-C++ compilation, camera permission flow, and pose output have not yet been validated by an Xcode build or on a physical iPhone. The provider reports the ARKit camera pose only; it is not yet calibrated to the headset eye center and does not create an OpenXR HMD System. No real Khronos Loader integration or physical-device test has been run.

## Why the stock loader is not the first step

The OpenXR SDK's loader source is useful as the authoritative reference for negotiation and dispatch behavior, but its platform runtime-discovery backends do not include iOS. Porting the entire loader before defining Husk's runtime-loading and Android guest boundary would couple the project to the wrong platform assumptions. We will first implement and test the runtime side of the documented ABI, then decide whether a small iOS-specific loader shim or a maintained loader port is the right host integration.
