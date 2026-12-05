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

The runtime now exposes a larger input foundation, but this is not yet a
verified QuestCraft or HandPhysicsLab implementation:

1. The compositor still targets the guest's current EGL framebuffer. It has
   not been connected to a dedicated full-screen stereo presentation surface
   or the native Metal stereo view.
2. `XR_EXT_hand_tracking` is now enumerated and implemented for the default
   26-joint set. Vision landmarks provide estimated world-space joint
   positions. Joint orientation validity is intentionally left clear because
   Vision's 2D landmarks do not provide measured 3D joint rotations.
3. Core OpenXR action-set/action creation, path conversion, binding suggestion,
   session attachment/sync, boolean/float/vector2f/pose state queries, and
   hand-palm action spaces are implemented. GameController button/stick/
   trigger state maps into actions; pinch can drive select-style actions.
4. Joy-Con controller spatial pose and haptic output are not implemented.
   A GameController device currently provides button/axis input only; it must
   not be mistaken for a tracked 6DoF controller.
5. Pinch is estimated from Vision thumb-tip/index-tip distance with hysteresis.
   Hand depth is estimated from apparent palm width and is not sensor-measured
   or individually calibrated.
6. Only VIEW and LOCAL reference spaces are supported. STAGE and additional
   reference-space extensions are not advertised.
7. Vulkan extensions are not advertised. QuestCraft's established Light Thin
   Wrapper renderer is the first compatibility target; Vulkan remains a
   separate experimental path requiring a verified MoltenVK binding.
8. The standalone loader negotiation export is not yet connected to an
   Android OpenXR loader manifest. The guest path still relies on direct ELF
   import interposition.

## Next implementation milestones

1. Connect the GLES compositor to Husk's actual full-screen VR presentation
   surface and validate it with a real game EGL context.
2. Add valid hand-joint orientation estimation or a calibrated 3D hand pose
   provider, without marking unmeasured rotations as valid.
3. Add controller pose tracking with a shared world coordinate frame, plus
   haptic output where the connected controller exposes it.
4. Verify exact QuestCraft / MCXR and HandPhysicsLab extension, action, and
   interaction-profile requests; implement only supported contracts.
5. Port the optional Vulkan path after the GLES path is verified.
6. Build with Xcode and test on the target iPhone, then test QuestCraft and
   HandPhysicsLab launch, menu interaction, and in-game interaction separately.

## Validation boundary

GitHub Actions compiles the portable C runtime and OpenXR GLES backend with
stub EGL/GLES entry points. It exercises instance/extension negotiation,
session events, frame lifecycle, reference spaces, swapchain image allocation,
acquire/wait/release, and two-eye projection submission.

This does not compile the complete iOS app, validate ANGLE/MoltenVK on device,
or prove that QuestCraft launches. Xcode build and physical-device testing are
still required.
