# HuskXR OpenXR runtime path

## Current implementation

Husk vendors the Khronos-generated OpenXR 1.1.65 ABI headers under
`src/translation-layer-next/openxr/` (SPDX: Apache-2.0 OR MIT).

The runtime is split into a core dispatch layer and an OpenGL ES backend:

- `husk-openxr.c` handles instance creation/destruction, HMD system discovery,
  stereo view configuration, extension enumeration, GIPA dispatch, and the
  in-process ELF interpose registration.
- `husk-openxr-gles.c` implements the `XR_KHR_opengl_es_enable` path using
  the game's EGL context exposed through Husk's ANGLE translation layer.
- `xrCreateSession` accepts an OpenGL ES Android graphics binding only when
  its EGL context is the current ANGLE context. It does not fabricate a
  successful session for an unsupported graphics binding.
- GLES swapchains allocate three GL texture images per swapchain, including
  2D-array textures for two-layer stereo targets. Acquire / wait / release
  state is tracked.
- `xrWaitFrame`, `xrBeginFrame`, `xrLocateViews`, and `xrEndFrame` are
  connected to Husk's host frame coordinator and tracking snapshot.
- View and local reference spaces, basic space location, session state events,
  and stereo projection-layer submission are implemented.
- The projection compositor draws the two released eye images side-by-side
  into the game's current EGL framebuffer before the game's normal buffer swap.
  It saves and restores the key GLES state it changes.

The interposer is installed from `tl_ld_add_apk`, before guest APK native
libraries are loaded. Guest `xr*` imports are redirected to this in-process
runtime, and calls made through `xrGetInstanceProcAddr` use the same dispatch
table.

## Why QuestCraft is not yet marked runnable

The GLES backend is a meaningful graphics path, but it is not yet a complete
QuestCraft runtime:

1. The compositor currently targets the current EGL framebuffer. It has not
   yet been connected to a dedicated full-screen VR presentation surface or
   the app's native Metal stereo presentation view.
2. OpenXR action sets, interaction profiles, controller poses, haptic output,
   and the OpenXR hand-tracking extension are not implemented yet.
3. Only the basic VIEW and LOCAL reference spaces are supported. STAGE and
   additional reference-space extensions are not advertised.
4. The Vulkan extensions are not advertised. QuestCraft's established
   Light Thin Wrapper renderer is the first compatibility target; Vulkan is a
   separate experimental renderer path and needs its own verified MoltenVK
   binding and compositor.
5. The standalone loader negotiation export is not yet connected to an
   Android OpenXR loader manifest. The current guest path relies on direct
   ELF import interposition.

## Next implementation milestones

1. Connect the GLES compositor to Husk's actual full-screen VR presentation
   surface and validate it with a real game EGL context.
2. Implement OpenXR action sets, bindings, controller state, and haptics using
   Husk's GameController provider.
3. Add the OpenXR hand-tracking extension using the existing Vision landmark
   provider, while clearly distinguishing estimated depth from metric tracking.
4. Port the Vulkan binding and swapchain path for QuestCraft's optional
   experimental Vulkan renderer, using the game's MoltenVK device and
   Metal-backed presentation.
5. Build with Xcode and test on the target iPhone, then test QuestCraft's
   launcher, menu, and in-game rendering separately.

## Validation boundary

GitHub Actions compiles the portable C runtime and OpenXR GLES backend with
stub EGL/GLES entry points. It exercises instance/extension negotiation,
session events, frame lifecycle, reference spaces, swapchain image allocation,
acquire/wait/release, and two-eye projection submission.

This does not compile the complete iOS app, validate ANGLE/MoltenVK on device,
or prove that QuestCraft launches. Xcode build and physical-device testing are
still required.
