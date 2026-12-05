/* SPDX-License-Identifier: GPL-2.0-or-later */
#define XR_NO_PROTOTYPES 1
#include "openxr/openxr.h"
#include "openxr/openxr_loader_negotiation.h"
#include "husk-openxr-gles.h"
#include "../vr-runtime/husk_xr_runtime.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

void husk_xr_openxr_install(void);
XrResult XRAPI_CALL xrNegotiateLoaderRuntimeInterface(
    const XrNegotiateLoaderInfo *loaderInfo,
    XrNegotiateRuntimeRequest *runtimeRequest);

static struct { const char *name; void *fn; } hooks[64];
static size_t hook_count;
static void *fake_context = (void *)(uintptr_t)0x1234;

static unsigned fake_next_object = 10;
static unsigned fake_draw_count;
static void *fake_egl_get_current_context(void) { return fake_context; }
static void fake_gen_textures(int n, unsigned *ids)
{
    for (int i = 0; i < n; ++i) ids[i] = ++fake_next_object;
}
static void fake_delete_textures(int n, const unsigned *ids) { (void)n; (void)ids; }
static void fake_bind_texture(unsigned target, unsigned texture) { (void)target; (void)texture; }
static void fake_tex_storage_2d(unsigned target, int levels, unsigned format, int w, int h)
{ (void)target; (void)levels; (void)format; (void)w; (void)h; }
static void fake_tex_storage_3d(unsigned target, int levels, unsigned format, int w, int h, int d)
{ (void)target; (void)levels; (void)format; (void)w; (void)h; (void)d; }
static void fake_tex_parameteri(unsigned target, unsigned name, int value)
{ (void)target; (void)name; (void)value; }
static unsigned fake_create_shader(unsigned type) { (void)type; return ++fake_next_object; }
static void fake_shader_source(unsigned shader, int count, const char *const *source, const int *length)
{ (void)shader; (void)count; (void)source; (void)length; }
static void fake_compile_shader(unsigned shader) { (void)shader; }
static void fake_get_shaderiv(unsigned shader, unsigned pname, int *value)
{ (void)shader; (void)pname; *value = 1; }
static unsigned fake_create_program(void) { return ++fake_next_object; }
static void fake_attach_shader(unsigned program, unsigned shader) { (void)program; (void)shader; }
static void fake_link_program(unsigned program) { (void)program; }
static void fake_get_programiv(unsigned program, unsigned pname, int *value)
{ (void)program; (void)pname; *value = 1; }
static void fake_delete_shader(unsigned shader) { (void)shader; }
static void fake_delete_program(unsigned program) { (void)program; }
static void fake_use_program(unsigned program) { (void)program; }
static int fake_get_uniform_location(unsigned program, const char *name)
{ (void)program; (void)name; return 1; }
static void fake_uniform1i(int location, int value) { (void)location; (void)value; }
static void fake_uniform1f(int location, float value) { (void)location; (void)value; }
static void fake_uniform4f(int location, float a, float b, float d, float e)
{ (void)location; (void)a; (void)b; (void)d; (void)e; }
static void fake_active_texture(unsigned texture) { (void)texture; }
static void fake_draw_arrays(unsigned mode, int first, int count)
{ (void)mode; (void)first; (void)count; ++fake_draw_count; }
static void fake_viewport(int x, int y, int w, int h)
{ (void)x; (void)y; (void)w; (void)h; }
static void fake_get_integerv(unsigned name, int *value)
{
    if (name == 0x0BA2) { value[0] = 0; value[1] = 0; value[2] = 1024; value[3] = 512; }
    else *value = 0;
}
static unsigned char fake_is_enabled(unsigned cap) { (void)cap; return 0; }
static void fake_enable(unsigned cap) { (void)cap; }
static void fake_disable(unsigned cap) { (void)cap; }
static void fake_bind_framebuffer(unsigned target, unsigned framebuffer)
{ (void)target; (void)framebuffer; }
static void fake_bind_vertex_array(unsigned array) { (void)array; }
static void fake_color_mask(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{ (void)r; (void)g; (void)b; (void)a; }
static void fake_get_booleanv(unsigned name, unsigned char *value)
{ (void)name; value[0] = value[1] = value[2] = value[3] = 1; }
static unsigned fake_get_error(void) { return 0; }

void *tl_egl_resolve(const char *name)
{
#define FAKE(n, f) if (strcmp(name, n) == 0) return (void *)f
    FAKE("eglGetCurrentContext", fake_egl_get_current_context);
    FAKE("glGenTextures", fake_gen_textures);
    FAKE("glDeleteTextures", fake_delete_textures);
    FAKE("glBindTexture", fake_bind_texture);
    FAKE("glTexStorage2D", fake_tex_storage_2d);
    FAKE("glTexStorage3D", fake_tex_storage_3d);
    FAKE("glTexParameteri", fake_tex_parameteri);
    FAKE("glCreateShader", fake_create_shader);
    FAKE("glShaderSource", fake_shader_source);
    FAKE("glCompileShader", fake_compile_shader);
    FAKE("glGetShaderiv", fake_get_shaderiv);
    FAKE("glCreateProgram", fake_create_program);
    FAKE("glAttachShader", fake_attach_shader);
    FAKE("glLinkProgram", fake_link_program);
    FAKE("glGetProgramiv", fake_get_programiv);
    FAKE("glDeleteShader", fake_delete_shader);
    FAKE("glDeleteProgram", fake_delete_program);
    FAKE("glUseProgram", fake_use_program);
    FAKE("glGetUniformLocation", fake_get_uniform_location);
    FAKE("glUniform1i", fake_uniform1i);
    FAKE("glUniform1f", fake_uniform1f);
    FAKE("glUniform4f", fake_uniform4f);
    FAKE("glActiveTexture", fake_active_texture);
    FAKE("glDrawArrays", fake_draw_arrays);
    FAKE("glViewport", fake_viewport);
    FAKE("glGetIntegerv", fake_get_integerv);
    FAKE("glIsEnabled", fake_is_enabled);
    FAKE("glEnable", fake_enable);
    FAKE("glDisable", fake_disable);
    FAKE("glBindFramebuffer", fake_bind_framebuffer);
    FAKE("glBindVertexArray", fake_bind_vertex_array);
    FAKE("glColorMask", fake_color_mask);
    FAKE("glGetBooleanv", fake_get_booleanv);
    FAKE("glGetError", fake_get_error);
#undef FAKE
    return NULL;
}

void tl_ld_interpose(const char *name, void *fn)
{
    assert(hook_count < sizeof(hooks) / sizeof(hooks[0]));
    hooks[hook_count].name = name;
    hooks[hook_count++].fn = fn;
}

static PFN_xrVoidFunction hook(const char *name)
{
    for (size_t i = 0; i < hook_count; ++i)
        if (strcmp(hooks[i].name, name) == 0)
            return (PFN_xrVoidFunction)hooks[i].fn;
    return NULL;
}

typedef struct {
    XrStructureType type;
    const void *next;
    void *display;
    void *config;
    void *context;
} TestGraphicsBindingGLES;

typedef struct {
    XrStructureType type;
    void *next;
    XrVersion minApiVersionSupported;
    XrVersion maxApiVersionSupported;
} TestGraphicsRequirementsGLES;

typedef struct {
    XrStructureType type;
    void *next;
    unsigned int image;
} TestSwapchainImageGLES;

int main(void)
{
    husk_xr_openxr_install();
    assert(hook_count >= 30);

    PFN_xrGetInstanceProcAddr gipa = (PFN_xrGetInstanceProcAddr)hook("xrGetInstanceProcAddr");
    assert(gipa != NULL);

    XrNegotiateLoaderInfo loader = {0};
    loader.structType = XR_LOADER_INTERFACE_STRUCT_LOADER_INFO;
    loader.structVersion = XR_LOADER_INFO_STRUCT_VERSION;
    loader.structSize = sizeof(loader);
    loader.minInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    loader.maxInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    loader.minApiVersion = XR_API_VERSION_1_0;
    loader.maxApiVersion = XR_API_VERSION_1_0;
    XrNegotiateRuntimeRequest request = {0};
    request.structType = XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST;
    request.structVersion = XR_RUNTIME_INFO_STRUCT_VERSION;
    request.structSize = sizeof(request);
    assert(xrNegotiateLoaderRuntimeInterface(&loader, &request) == XR_SUCCESS);
    assert(request.runtimeInterfaceVersion == XR_CURRENT_LOADER_RUNTIME_VERSION);
    assert(request.runtimeApiVersion == XR_API_VERSION_1_0);
    assert(request.getInstanceProcAddr == gipa);

    PFN_xrEnumerateInstanceExtensionProperties enum_ext = NULL;
    assert(gipa(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties",
                (PFN_xrVoidFunction *)&enum_ext) == XR_SUCCESS);
    uint32_t extension_count = 0;
    assert(enum_ext(NULL, 0, &extension_count, NULL) == XR_SUCCESS);
    assert(extension_count == 2);
    XrExtensionProperties ext[2] = {0};
    ext[0].type = XR_TYPE_EXTENSION_PROPERTIES;
    ext[1].type = XR_TYPE_EXTENSION_PROPERTIES;
    assert(enum_ext(NULL, 2, &extension_count, ext) == XR_SUCCESS);
    assert(strcmp(ext[0].extensionName, "XR_KHR_opengl_es_enable") == 0);
    assert(strcmp(ext[1].extensionName, XR_EXT_HAND_TRACKING_EXTENSION_NAME) == 0);

    PFN_xrCreateInstance create_instance = (PFN_xrCreateInstance)hook("xrCreateInstance");
    PFN_xrDestroyInstance destroy_instance = (PFN_xrDestroyInstance)hook("xrDestroyInstance");
    assert(create_instance && destroy_instance);

    const char *enabled_extensions[] = { "XR_KHR_opengl_es_enable", XR_EXT_HAND_TRACKING_EXTENSION_NAME };
    XrInstanceCreateInfo ci = {0};
    ci.type = XR_TYPE_INSTANCE_CREATE_INFO;
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    strcpy(ci.applicationInfo.applicationName, "HuskXR test");
    strcpy(ci.applicationInfo.engineName, "test");
    ci.enabledExtensionCount = 2;
    ci.enabledExtensionNames = enabled_extensions;
    XrInstance instance = XR_NULL_HANDLE;
    assert(create_instance(&ci, &instance) == XR_SUCCESS);
    assert(instance != XR_NULL_HANDLE);

    PFN_xrGetInstanceProperties get_props = NULL;
    assert(gipa(instance, "xrGetInstanceProperties",
                (PFN_xrVoidFunction *)&get_props) == XR_SUCCESS);
    XrInstanceProperties ip = {0};
    ip.type = XR_TYPE_INSTANCE_PROPERTIES;
    assert(get_props(instance, &ip) == XR_SUCCESS);
    assert(strcmp(ip.runtimeName, "HuskXR iOS") == 0);

    PFN_xrGetSystem get_system = NULL;
    assert(gipa(instance, "xrGetSystem", (PFN_xrVoidFunction *)&get_system) == XR_SUCCESS);
    XrSystemGetInfo gi = {0};
    gi.type = XR_TYPE_SYSTEM_GET_INFO;
    gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId system_id = XR_NULL_SYSTEM_ID;
    assert(get_system(instance, &gi, &system_id) == XR_SUCCESS);
    assert(system_id == 1);

    PFN_xrEnumerateViewConfigurations enum_views = NULL;
    assert(gipa(instance, "xrEnumerateViewConfigurations",
                (PFN_xrVoidFunction *)&enum_views) == XR_SUCCESS);
    uint32_t view_count = 0;
    assert(enum_views(instance, system_id, 0, &view_count, NULL) == XR_SUCCESS);
    assert(view_count == 1);
    XrViewConfigurationType view_type = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_MONO;
    assert(enum_views(instance, system_id, 1, &view_count, &view_type) == XR_SUCCESS);
    assert(view_type == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO);

    PFN_xrVoidFunction req_proc = NULL;
    assert(gipa(instance, "xrGetOpenGLESGraphicsRequirementsKHR", &req_proc) == XR_SUCCESS);
    XrResult (*get_gles_requirements)(XrInstance, XrSystemId, TestGraphicsRequirementsGLES *) =
        (XrResult (*)(XrInstance, XrSystemId, TestGraphicsRequirementsGLES *))req_proc;
    TestGraphicsRequirementsGLES requirements = {0};
    requirements.type = (XrStructureType)1000024003;
    assert(get_gles_requirements(instance, system_id, &requirements) == XR_SUCCESS);
    assert(XR_VERSION_MAJOR(requirements.minApiVersionSupported) == 3);

    PFN_xrCreateSession create_session = NULL;
    assert(gipa(instance, "xrCreateSession",
                (PFN_xrVoidFunction *)&create_session) == XR_SUCCESS);
    XrSessionCreateInfo si = {0};
    si.type = XR_TYPE_SESSION_CREATE_INFO;
    si.systemId = system_id;
    XrSession session = XR_NULL_HANDLE;
    assert(create_session(instance, &si, &session) == XR_ERROR_GRAPHICS_DEVICE_INVALID);
    assert(session == XR_NULL_HANDLE);

    TestGraphicsBindingGLES binding = {0};
    binding.type = (XrStructureType)1000024001;
    binding.display = (void *)(uintptr_t)1;
    binding.config = (void *)(uintptr_t)2;
    binding.context = fake_context;
    si.next = &binding;
    assert(create_session(instance, &si, &session) == XR_SUCCESS);
    assert(session != XR_NULL_HANDLE);

    PFN_xrVoidFunction proc = NULL;
    assert(gipa(instance, "xrPollEvent", &proc) == XR_SUCCESS);
    XrResult (*poll_event)(XrInstance, XrEventDataBuffer *) =
        (XrResult (*)(XrInstance, XrEventDataBuffer *))proc;
    XrEventDataBuffer event = {0};
    event.type = XR_TYPE_EVENT_DATA_BUFFER;
    assert(poll_event(instance, &event) == XR_SUCCESS);
    assert(event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED);

    assert(gipa(instance, "xrBeginSession", &proc) == XR_SUCCESS);
    XrResult (*begin_session)(XrSession, const XrSessionBeginInfo *) =
        (XrResult (*)(XrSession, const XrSessionBeginInfo *))proc;
    XrSessionBeginInfo begin_info = {0};
    begin_info.type = XR_TYPE_SESSION_BEGIN_INFO;
    begin_info.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    assert(begin_session(session, &begin_info) == XR_SUCCESS);

    assert(gipa(instance, "xrWaitFrame", &proc) == XR_SUCCESS);
    XrResult (*wait_frame)(XrSession, const XrFrameWaitInfo *, XrFrameState *) =
        (XrResult (*)(XrSession, const XrFrameWaitInfo *, XrFrameState *))proc;
    XrFrameWaitInfo wait_info = {0};
    wait_info.type = XR_TYPE_FRAME_WAIT_INFO;
    XrFrameState frame_state = {0};
    frame_state.type = XR_TYPE_FRAME_STATE;
    assert(wait_frame(session, &wait_info, &frame_state) == XR_SUCCESS);
    assert(frame_state.shouldRender == XR_TRUE);

    assert(gipa(instance, "xrBeginFrame", &proc) == XR_SUCCESS);
    XrResult (*begin_frame)(XrSession, const XrFrameBeginInfo *) =
        (XrResult (*)(XrSession, const XrFrameBeginInfo *))proc;
    XrFrameBeginInfo frame_begin = {0};
    frame_begin.type = XR_TYPE_FRAME_BEGIN_INFO;
    assert(begin_frame(session, &frame_begin) == XR_SUCCESS);

    assert(gipa(instance, "xrCreateReferenceSpace", &proc) == XR_SUCCESS);
    XrResult (*create_space)(XrSession, const XrReferenceSpaceCreateInfo *, XrSpace *) =
        (XrResult (*)(XrSession, const XrReferenceSpaceCreateInfo *, XrSpace *))proc;
    XrReferenceSpaceCreateInfo space_info = {0};
    space_info.type = XR_TYPE_REFERENCE_SPACE_CREATE_INFO;
    space_info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    space_info.poseInReferenceSpace.orientation.w = 1.0f;
    XrSpace space = XR_NULL_HANDLE;
    assert(create_space(session, &space_info, &space) == XR_SUCCESS);
    /* XR_EXT_hand_tracking exposes the host's actual 26-joint snapshot. */
    PFN_xrCreateHandTrackerEXT create_hand_tracker = NULL;
    PFN_xrDestroyHandTrackerEXT destroy_hand_tracker = NULL;
    PFN_xrLocateHandJointsEXT locate_hand_joints = NULL;
    assert(gipa(instance, "xrCreateHandTrackerEXT",
                (PFN_xrVoidFunction *)&create_hand_tracker) == XR_SUCCESS);
    assert(gipa(instance, "xrDestroyHandTrackerEXT",
                (PFN_xrVoidFunction *)&destroy_hand_tracker) == XR_SUCCESS);
    assert(gipa(instance, "xrLocateHandJointsEXT",
                (PFN_xrVoidFunction *)&locate_hand_joints) == XR_SUCCESS);
    XrHandTrackerCreateInfoEXT hand_create = {0};
    hand_create.type = XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT;
    hand_create.hand = XR_HAND_LEFT_EXT;
    hand_create.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
    XrHandTrackerEXT left_tracker = XR_NULL_HANDLE;
    assert(create_hand_tracker(session, &hand_create, &left_tracker) == XR_SUCCESS);
    husk_xr_tracking_begin_hand_frame();
    husk_xr_tracking_set_hand_active(0, true);
    husk_xr_tracking_publish_joint(0, XR_HAND_JOINT_INDEX_TIP_EXT,
                                   0.12f, 0.34f, -0.56f, 0.95f, true);
    XrHandJointLocationEXT hand_joint_locations[XR_HAND_JOINT_COUNT_EXT] = {{0}};
    XrHandJointLocationsEXT hand_locations = {0};
    hand_locations.type = XR_TYPE_HAND_JOINT_LOCATIONS_EXT;
    hand_locations.jointCount = XR_HAND_JOINT_COUNT_EXT;
    hand_locations.jointLocations = hand_joint_locations;
    XrHandJointsLocateInfoEXT hand_locate = {0};
    hand_locate.type = XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT;
    hand_locate.baseSpace = space;
    hand_locate.time = frame_state.predictedDisplayTime;
    assert(locate_hand_joints(left_tracker, &hand_locate, &hand_locations) == XR_SUCCESS);
    assert(hand_locations.isActive == XR_TRUE);
    assert((hand_joint_locations[XR_HAND_JOINT_INDEX_TIP_EXT].locationFlags &
            XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0);
    assert(hand_joint_locations[XR_HAND_JOINT_INDEX_TIP_EXT].pose.position.x == 0.12f);


    assert(gipa(instance, "xrLocateViews", &proc) == XR_SUCCESS);
    XrResult (*locate_views)(XrSession, const XrViewLocateInfo *, XrViewState *,
        uint32_t, uint32_t *, XrView *) =
        (XrResult (*)(XrSession, const XrViewLocateInfo *, XrViewState *,
        uint32_t, uint32_t *, XrView *))proc;
    XrViewLocateInfo locate_info = {0};
    locate_info.type = XR_TYPE_VIEW_LOCATE_INFO;
    locate_info.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    locate_info.displayTime = frame_state.predictedDisplayTime;
    locate_info.space = space;
    XrViewState view_state = {0};
    view_state.type = XR_TYPE_VIEW_STATE;
    XrView views[2] = {{0}};
    views[0].type = XR_TYPE_VIEW;
    views[1].type = XR_TYPE_VIEW;
    uint32_t located = 0;
    assert(locate_views(session, &locate_info, &view_state, 2, &located, views) == XR_SUCCESS);
    assert(located == 2);
    assert(views[0].pose.position.x < views[1].pose.position.x);

    assert(gipa(instance, "xrCreateSwapchain", &proc) == XR_SUCCESS);
    XrResult (*create_swapchain)(XrSession, const XrSwapchainCreateInfo *, XrSwapchain *) =
        (XrResult (*)(XrSession, const XrSwapchainCreateInfo *, XrSwapchain *))proc;
    XrSwapchainCreateInfo swapchain_info = {0};
    swapchain_info.type = XR_TYPE_SWAPCHAIN_CREATE_INFO;
    swapchain_info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    swapchain_info.format = 0x8058; /* GL_RGBA8 */
    swapchain_info.sampleCount = 1;
    swapchain_info.width = 256;
    swapchain_info.height = 256;
    swapchain_info.faceCount = 1;
    swapchain_info.arraySize = 2;
    swapchain_info.mipCount = 1;
    XrSwapchain swapchain = XR_NULL_HANDLE;
    assert(create_swapchain(session, &swapchain_info, &swapchain) == XR_SUCCESS);

    assert(gipa(instance, "xrEnumerateSwapchainImages", &proc) == XR_SUCCESS);
    XrResult (*enumerate_images)(XrSwapchain, uint32_t, uint32_t *,
        XrSwapchainImageBaseHeader *) =
        (XrResult (*)(XrSwapchain, uint32_t, uint32_t *, XrSwapchainImageBaseHeader *))proc;
    TestSwapchainImageGLES swapchain_images[3] = {{0}};
    for (int i = 0; i < 3; ++i) swapchain_images[i].type = (XrStructureType)1000024002;
    uint32_t image_count = 0;
    assert(enumerate_images(swapchain, 3, &image_count,
        (XrSwapchainImageBaseHeader *)swapchain_images) == XR_SUCCESS);
    assert(image_count == 3 && swapchain_images[0].image != 0);

    assert(gipa(instance, "xrAcquireSwapchainImage", &proc) == XR_SUCCESS);
    XrResult (*acquire_image)(XrSwapchain, const XrSwapchainImageAcquireInfo *, uint32_t *) =
        (XrResult (*)(XrSwapchain, const XrSwapchainImageAcquireInfo *, uint32_t *))proc;
    XrSwapchainImageAcquireInfo acquire_info = {0};
    acquire_info.type = XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO;
    uint32_t image_index = 99;
    assert(acquire_image(swapchain, &acquire_info, &image_index) == XR_SUCCESS);
    assert(image_index < 3);

    assert(gipa(instance, "xrWaitSwapchainImage", &proc) == XR_SUCCESS);
    XrResult (*wait_image)(XrSwapchain, const XrSwapchainImageWaitInfo *) =
        (XrResult (*)(XrSwapchain, const XrSwapchainImageWaitInfo *))proc;
    XrSwapchainImageWaitInfo wait_image_info = {0};
    wait_image_info.type = XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO;
    wait_image_info.timeout = XR_INFINITE_DURATION;
    assert(wait_image(swapchain, &wait_image_info) == XR_SUCCESS);

    assert(gipa(instance, "xrReleaseSwapchainImage", &proc) == XR_SUCCESS);
    XrResult (*release_image)(XrSwapchain, const XrSwapchainImageReleaseInfo *) =
        (XrResult (*)(XrSwapchain, const XrSwapchainImageReleaseInfo *))proc;
    XrSwapchainImageReleaseInfo release_info = {0};
    release_info.type = XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO;
    assert(release_image(swapchain, &release_info) == XR_SUCCESS);

    XrCompositionLayerProjectionView projection_views[2] = {{0}};
    for (int eye = 0; eye < 2; ++eye) {
        projection_views[eye].type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
        projection_views[eye].pose.orientation.w = 1.0f;
        projection_views[eye].fov.angleLeft = -0.785f;
        projection_views[eye].fov.angleRight = 0.785f;
        projection_views[eye].fov.angleUp = 0.785f;
        projection_views[eye].fov.angleDown = -0.785f;
        projection_views[eye].subImage.swapchain = swapchain;
        projection_views[eye].subImage.imageRect.extent.width = 256;
        projection_views[eye].subImage.imageRect.extent.height = 256;
        projection_views[eye].subImage.imageArrayIndex = (uint32_t)eye;
    }
    XrCompositionLayerProjection projection = {0};
    projection.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION;
    projection.space = space;
    projection.viewCount = 2;
    projection.views = projection_views;
    const XrCompositionLayerBaseHeader *layers[] = {
        (const XrCompositionLayerBaseHeader *)&projection
    };

    assert(gipa(instance, "xrEndFrame", &proc) == XR_SUCCESS);
    XrResult (*end_frame)(XrSession, const XrFrameEndInfo *) =
        (XrResult (*)(XrSession, const XrFrameEndInfo *))proc;
    XrFrameEndInfo end_info = {0};
    end_info.type = XR_TYPE_FRAME_END_INFO;
    end_info.displayTime = frame_state.predictedDisplayTime;
    end_info.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    end_info.layerCount = 1;
    end_info.layers = layers;
    assert(end_frame(session, &end_info) == XR_SUCCESS);
    assert(fake_draw_count == 2);

    assert(gipa(instance, "xrDestroySwapchain", &proc) == XR_SUCCESS);
    XrResult (*destroy_swapchain)(XrSwapchain) = (XrResult (*)(XrSwapchain))proc;
    assert(destroy_swapchain(swapchain) == XR_SUCCESS);

    assert(gipa(instance, "xrDestroySpace", &proc) == XR_SUCCESS);
    XrResult (*destroy_space)(XrSpace) = (XrResult (*)(XrSpace))proc;
    assert(destroy_hand_tracker(left_tracker) == XR_SUCCESS);
    assert(destroy_space(space) == XR_SUCCESS);

    assert(gipa(instance, "xrEndSession", &proc) == XR_SUCCESS);
    XrResult (*end_session)(XrSession) = (XrResult (*)(XrSession))proc;
    assert(end_session(session) == XR_SUCCESS);
    assert(gipa(instance, "xrDestroySession", &proc) == XR_SUCCESS);
    XrResult (*destroy_session)(XrSession) = (XrResult (*)(XrSession))proc;
    assert(destroy_session(session) == XR_SUCCESS);

    assert(gipa(instance, "xrDefinitelyNotSupported", &(PFN_xrVoidFunction){0}) ==
           XR_ERROR_FUNCTION_UNSUPPORTED);
    assert(destroy_instance(instance) == XR_SUCCESS);
    return 0;
}
