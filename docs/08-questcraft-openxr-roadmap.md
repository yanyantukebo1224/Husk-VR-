# HuskXR OpenXR runtime path

## Current implementation slice

Husk now vendors the Khronos-generated OpenXR 1.1.65 ABI headers under
`src/translation-layer-next/openxr/` (SPDX: Apache-2.0 OR MIT).

`husk-openxr.c` adds an in-process runtime dispatch boundary:

- registers `xrGetInstanceProcAddr` and supported global/core query entry points
  with Husk's ELF import interposer;
- supports runtime version discovery, extension/layer enumeration (currently
  reports none), instance creation/destruction, HMD system discovery, stereo
  view-configuration queries, and opaque blend-mode discovery;
- exports `xrNegotiateLoaderRuntimeInterface` for a future standalone loader
  integration path;
- explicitly rejects session creation with `XR_ERROR_GRAPHICS_DEVICE_INVALID`
  until a real Vulkan/Metal or GLES graphics binding and swapchain path exists.

The interposer is installed from `tl_ld_add_apk`, before the guest APK's native
libraries are loaded. This is the same key architectural point used by OLFX:
guest `xr*` imports are redirected to an in-process runtime, and calls made
through `xrGetInstanceProcAddr` are resolved from the runtime's dispatch table.

## Why QuestCraft is not yet marked runnable

QuestCraft needs a working graphics binding, real swapchain images, frame
submission, and an input/action path. The current code does not advertise
`XR_KHR_vulkan_enable`, `XR_KHR_vulkan_enable2`, or
`XR_KHR_opengl_es_enable`, and does not claim to accept a graphics session.
Those must only be enabled after the runtime can allocate images on the
game-provided MoltenVK device and present the submitted projection layer.

## Next implementation milestones

1. Vulkan binding negotiation using the game's MoltenVK-backed instance/device.
2. OpenXR swapchain image allocation and acquire/wait/release lifecycle.
3. Projection-layer compositor to Husk's `CAMetalLayer`.
4. `xrWaitFrame` / `xrBeginFrame` / `xrLocateViews` / `xrEndFrame`
   driven by ARKit tracking and the stereo compositor.
5. OpenXR action sets, bindings, controller and hand tracking.
6. QuestCraft APK integration and on-device testing.
