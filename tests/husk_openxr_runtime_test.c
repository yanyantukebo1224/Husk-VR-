/* SPDX-License-Identifier: GPL-2.0-or-later */
#define XR_NO_PROTOTYPES 1
#include "openxr/openxr.h"
struct _jobject;
typedef struct _jobject *jobject;
#define XR_USE_PLATFORM_ANDROID 1
#include "openxr/openxr_platform.h"
#undef XR_USE_PLATFORM_ANDROID
#include "openxr/openxr_loader_negotiation.h"
#include "husk-openxr-gles.h"
#include "../vr-runtime/husk_xr_runtime.h"
#include <assert.h>
#include <math.h>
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
    PFN_xrVoidFunction init_fn = hook("xrInitializeLoaderKHR");
    assert(init_fn != NULL);
    PFN_xrVoidFunction init_from_gipa = NULL;
    PFN_xrGetInstanceProcAddr pre_instance_gipa = (PFN_xrGetInstanceProcAddr)hook("xrGetInstanceProcAddr");
    assert(pre_instance_gipa(XR_NULL_HANDLE, "xrInitializeLoaderKHR", &init_from_gipa) == XR_SUCCESS);
    assert(init_from_gipa == init_fn);
    XrLoaderInitInfoAndroidKHR loader_init = {0};
    loader_init.type = XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR;
    assert(((XrResult (XRAPI_CALL *)(const XrLoaderInitInfoAndroidKHR *))init_fn)(&loader_init) == XR_SUCCESS);
    loader_init.type = XR_TYPE_UNKNOWN;
    assert(((XrResult (XRAPI_CALL *)(const XrLoaderInitInfoAndroidKHR *))init_fn)(&loader_init) == XR_ERROR_VALIDATION_FAILURE);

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
    assert(extension_count == 5);
    XrExtensionProperties ext[5] = {0};
    for (size_t i = 0; i < 5; ++i) ext[i].type = XR_TYPE_EXTENSION_PROPERTIES;
    assert(enum_ext(NULL, 5, &extension_count, ext) == XR_SUCCESS);
    assert(strcmp(ext[0].extensionName, "XR_KHR_opengl_es_enable") == 0);
    assert(strcmp(ext[1].extensionName, XR_EXT_HAND_TRACKING_EXTENSION_NAME) == 0);
    assert(strcmp(ext[2].extensionName, XR_EXT_HAND_INTERACTION_EXTENSION_NAME) == 0);
    assert(strcmp(ext[3].extensionName, XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME) == 0);
    assert(strcmp(ext[4].extensionName, XR_KHR_LOADER_INIT_ANDROID_EXTENSION_NAME) == 0);

    PFN_xrCreateInstance create_instance = (PFN_xrCreateInstance)hook("xrCreateInstance");
    PFN_xrDestroyInstance destroy_instance = (PFN_xrDestroyInstance)hook("xrDestroyInstance");
    assert(create_instance && destroy_instance);

    const char *enabled_extensions[] = {
        "XR_KHR_opengl_es_enable",
        XR_EXT_HAND_TRACKING_EXTENSION_NAME,
        XR_EXT_HAND_INTERACTION_EXTENSION_NAME,
        XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
        XR_KHR_LOADER_INIT_ANDROID_EXTENSION_NAME
    };
    XrInstanceCreateInfoAndroidKHR android_create_info = {0};
    android_create_info.type = XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR;
    XrInstanceCreateInfo ci = {0};
    ci.type = XR_TYPE_INSTANCE_CREATE_INFO;
    ci.next = &android_create_info;
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    strcpy(ci.applicationInfo.applicationName, "HuskXR test");
    strcpy(ci.applicationInfo.engineName, "test");
    ci.enabledExtensionCount = 5;
    ci.enabledExtensionNames = enabled_extensions;

    XrInstance instance = XR_NULL_HANDLE;
    XrInstanceCreateInfo missing_android_info = ci;
    missing_android_info.next = NULL;
    assert(create_instance(&missing_android_info, &instance) == XR_ERROR_VALIDATION_FAILURE);
    assert(create_instance(&ci, &instance) == XR_SUCCESS);

    /* Create a minimal action map before session start. */
    PFN_xrStringToPath string_to_path = NULL;
    PFN_xrCreateActionSet create_action_set = NULL;
    PFN_xrCreateAction create_action = NULL;
    PFN_xrSuggestInteractionProfileBindings suggest_bindings = NULL;
    assert(gipa(instance, "xrStringToPath", (PFN_xrVoidFunction *)&string_to_path) == XR_SUCCESS);
    assert(gipa(instance, "xrCreateActionSet", (PFN_xrVoidFunction *)&create_action_set) == XR_SUCCESS);
    assert(gipa(instance, "xrCreateAction", (PFN_xrVoidFunction *)&create_action) == XR_SUCCESS);
    assert(gipa(instance, "xrSuggestInteractionProfileBindings",
                (PFN_xrVoidFunction *)&suggest_bindings) == XR_SUCCESS);
    XrPath left_path=0,right_path=0,profile_path=0,select_path=0,stick_path=0;
    XrPath hand_profile_path=0,pinch_path=0,trigger_path=0;
    assert(string_to_path(instance,"/user/hand/left",&left_path)==XR_SUCCESS);
    assert(string_to_path(instance,"/user/hand/right",&right_path)==XR_SUCCESS);
    assert(string_to_path(instance,"/interaction_profiles/khr/simple_controller",&profile_path)==XR_SUCCESS);
    assert(string_to_path(instance,"/interaction_profiles/ext/hand_interaction_ext",&hand_profile_path)==XR_SUCCESS);
    assert(string_to_path(instance,"/user/hand/left/input/pinch_ext/value",&pinch_path)==XR_SUCCESS);
    assert(string_to_path(instance,"/user/hand/left/input/trigger/value",&trigger_path)==XR_SUCCESS);
    assert(string_to_path(instance,"/user/hand/left/input/select/click",&select_path)==XR_SUCCESS);
    assert(string_to_path(instance,"/user/hand/left/input/thumbstick",&stick_path)==XR_SUCCESS);
    XrActionSetCreateInfo action_set_info={0};
    action_set_info.type=XR_TYPE_ACTION_SET_CREATE_INFO;
    strcpy(action_set_info.actionSetName,"gameplay");
    strcpy(action_set_info.localizedActionSetName,"Gameplay");
    XrActionSet action_set=XR_NULL_HANDLE;
    assert(create_action_set(instance,&action_set_info,&action_set)==XR_SUCCESS);
    XrPath subactions[2]={left_path,right_path};
    XrActionCreateInfo action_info={0};
    action_info.type=XR_TYPE_ACTION_CREATE_INFO;
    strcpy(action_info.actionName,"select");
    strcpy(action_info.localizedActionName,"Select");
    action_info.actionType=XR_ACTION_TYPE_BOOLEAN_INPUT;
    action_info.countSubactionPaths=2;
    action_info.subactionPaths=subactions;
    XrAction select_action=XR_NULL_HANDLE;
    assert(create_action(action_set,&action_info,&select_action)==XR_SUCCESS);
    strcpy(action_info.actionName,"move");
    strcpy(action_info.localizedActionName,"Move");
    action_info.actionType=XR_ACTION_TYPE_VECTOR2F_INPUT;
    XrAction move_action=XR_NULL_HANDLE;
    assert(create_action(action_set,&action_info,&move_action)==XR_SUCCESS);
    strcpy(action_info.actionName,"hand_pose");
    strcpy(action_info.localizedActionName,"Hand Pose");
    action_info.actionType=XR_ACTION_TYPE_POSE_INPUT;
    XrAction pose_action=XR_NULL_HANDLE;
    assert(create_action(action_set,&action_info,&pose_action)==XR_SUCCESS);
    strcpy(action_info.actionName,"pinch_strength");
    strcpy(action_info.localizedActionName,"Pinch Strength");
    action_info.actionType=XR_ACTION_TYPE_FLOAT_INPUT;
    XrAction pinch_action=XR_NULL_HANDLE;
    assert(create_action(action_set,&action_info,&pinch_action)==XR_SUCCESS);
    XrActionSuggestedBinding suggested[3]={{select_action,select_path},{move_action,stick_path},{pinch_action,trigger_path}};
    XrInteractionProfileSuggestedBinding profile={0};
    profile.type=XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING;
    profile.interactionProfile=profile_path;
    profile.countSuggestedBindings=3;
    profile.suggestedBindings=suggested;
    assert(suggest_bindings(instance,&profile)==XR_SUCCESS);
    XrActionSuggestedBinding hand_suggested[1]={{pinch_action,pinch_path}};
    XrInteractionProfileSuggestedBinding hand_profile={0};
    hand_profile.type=XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING;
    hand_profile.interactionProfile=hand_profile_path;
    hand_profile.countSuggestedBindings=1;
    hand_profile.suggestedBindings=hand_suggested;
    assert(suggest_bindings(instance,&hand_profile)==XR_SUCCESS);
    assert(instance != XR_NULL_HANDLE);

    PFN_xrGetInstanceProperties get_props = NULL;
    assert(gipa(instance, "xrGetInstanceProperties",
                (PFN_xrVoidFunction *)&get_props) == XR_SUCCESS);
    XrInstanceProperties ip = {0};
    ip.type = XR_TYPE_INSTANCE_PROPERTIES;
    assert(get_props(instance, &ip) == XR_SUCCESS);
    assert(strcmp(ip.runtimeName, "HuskXR iOS") == 0);

    PFN_xrGetSystemProperties get_system_properties = NULL;
    assert(gipa(instance,"xrGetSystemProperties",
                (PFN_xrVoidFunction *)&get_system_properties)==XR_SUCCESS);
    XrSystemHandTrackingPropertiesEXT hand_system={0};
    hand_system.type=XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT;
    XrSystemProperties system_properties={0};
    system_properties.type=XR_TYPE_SYSTEM_PROPERTIES;
    system_properties.next=&hand_system;
    assert(get_system_properties(instance,1,&system_properties)==XR_SUCCESS);
    assert(hand_system.supportsHandTracking==XR_TRUE);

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
    PFN_xrAttachSessionActionSets attach_action_sets=NULL;
    assert(gipa(instance,"xrAttachSessionActionSets",
                (PFN_xrVoidFunction *)&attach_action_sets)==XR_SUCCESS);
    XrSessionActionSetsAttachInfo attach_info={0};
    attach_info.type=XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO;
    attach_info.countActionSets=1;
    attach_info.actionSets=&action_set;
    assert(attach_action_sets(session,&attach_info)==XR_SUCCESS);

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
    PFN_xrSyncActions sync_actions=NULL;
    PFN_xrGetActionStateBoolean get_bool=NULL;
    PFN_xrGetActionStateFloat get_float=NULL;
    PFN_xrGetActionStateVector2f get_vec2=NULL;
    PFN_xrGetActionStatePose get_pose=NULL;
    PFN_xrCreateActionSpace create_action_space=NULL;
    assert(gipa(instance,"xrSyncActions",(PFN_xrVoidFunction *)&sync_actions)==XR_SUCCESS);
    assert(gipa(instance,"xrGetActionStateBoolean",(PFN_xrVoidFunction *)&get_bool)==XR_SUCCESS);
    assert(gipa(instance,"xrGetActionStateFloat",(PFN_xrVoidFunction *)&get_float)==XR_SUCCESS);
    assert(gipa(instance,"xrGetActionStateVector2f",(PFN_xrVoidFunction *)&get_vec2)==XR_SUCCESS);
    assert(gipa(instance,"xrGetActionStatePose",(PFN_xrVoidFunction *)&get_pose)==XR_SUCCESS);
    assert(gipa(instance,"xrCreateActionSpace",(PFN_xrVoidFunction *)&create_action_space)==XR_SUCCESS);
    XrActiveActionSet active_set={action_set,XR_NULL_PATH};
    XrActionsSyncInfo sync_info={0};
    sync_info.type=XR_TYPE_ACTIONS_SYNC_INFO;
    sync_info.countActiveActionSets=1;
    sync_info.activeActionSets=&active_set;
    assert(sync_actions(session,&sync_info)==XR_SUCCESS);
    husk_xr_tracking_set_hand_active(0,true);
    husk_xr_tracking_publish_joint(0,XR_HAND_JOINT_PALM_EXT,0.10f,0.20f,-0.30f,0.9f,true);
    husk_xr_tracking_publish_pinch(0,true,0.9f,0.11f,0.21f,-0.31f,true);
    husk_xr_controller_update(0,123,true,1u,0.25f,-0.5f,0.75f,-0.25f,0.1f,0.2f);
    XrActionStateGetInfo state_info={0};
    state_info.type=XR_TYPE_ACTION_STATE_GET_INFO;
    state_info.action=select_action;
    state_info.subactionPath=left_path;
    XrActionStateBoolean bool_state={0};
    bool_state.type=XR_TYPE_ACTION_STATE_BOOLEAN;
    assert(get_bool(session,&state_info,&bool_state)==XR_SUCCESS);
    assert(bool_state.isActive==XR_TRUE && bool_state.currentState==XR_TRUE);
    state_info.action=pinch_action;
    XrActionStateFloat float_state={0};
    float_state.type=XR_TYPE_ACTION_STATE_FLOAT;
    assert(get_float(session,&state_info,&float_state)==XR_SUCCESS);
    assert(float_state.isActive==XR_TRUE && float_state.currentState==0.1f);
    /* With the controller disconnected, the same action switches to the
       hand-interaction profile and reads the pinch value instead. */
    husk_xr_controller_update(0,124,false,0,0,0,0,0,0,0);
    assert(get_float(session,&state_info,&float_state)==XR_SUCCESS);
    assert(float_state.isActive==XR_TRUE && float_state.currentState==0.9f);
    husk_xr_controller_update(0,125,true,1u,0.25f,-0.5f,0.75f,-0.25f,0.1f,0.2f);
    state_info.action=move_action;
    XrActionStateVector2f vec_state={0};
    vec_state.type=XR_TYPE_ACTION_STATE_VECTOR2F;
    assert(get_vec2(session,&state_info,&vec_state)==XR_SUCCESS);
    assert(vec_state.isActive==XR_TRUE && vec_state.currentState.x==0.25f &&
           vec_state.currentState.y==-0.5f);
    state_info.action=pose_action;
    XrActionStatePose pose_state={0};
    pose_state.type=XR_TYPE_ACTION_STATE_POSE;
    assert(get_pose(session,&state_info,&pose_state)==XR_SUCCESS && pose_state.isActive==XR_TRUE);
    XrActionSpaceCreateInfo action_space_info={0};
    action_space_info.type=XR_TYPE_ACTION_SPACE_CREATE_INFO;
    action_space_info.action=pose_action;
    action_space_info.subactionPath=left_path;
    action_space_info.poseInActionSpace.orientation.w=1.0f;
    XrSpace hand_space=XR_NULL_HANDLE;
    assert(create_action_space(session,&action_space_info,&hand_space)==XR_SUCCESS);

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
    husk_xr_tracking_publish_joint(0, XR_HAND_JOINT_INDEX_DISTAL_EXT,
                                   0.11f, 0.30f, -0.52f, 0.92f, true);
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
    assert((hand_joint_locations[XR_HAND_JOINT_INDEX_TIP_EXT].locationFlags &
            XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) != 0);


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
    husk_xr_tracking_set_hand_active(0,true);
    husk_xr_tracking_publish_joint(0,XR_HAND_JOINT_PALM_EXT,0.10f,0.20f,-0.30f,0.9f,true);
    XrSpaceLocation hand_space_location={0};
    hand_space_location.type=XR_TYPE_SPACE_LOCATION;
    assert(((XrResult (*)(XrSpace,XrSpace,XrTime,XrSpaceLocation *))hook("xrLocateSpace"))(
        hand_space,space,frame_state.predictedDisplayTime,&hand_space_location)==XR_SUCCESS);
    assert((hand_space_location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)!=0);
    assert(fabsf(hand_space_location.pose.position.x-0.10f)<0.0001f);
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
    assert(destroy_space(hand_space) == XR_SUCCESS);
    assert(destroy_space(space) == XR_SUCCESS);

    assert(gipa(instance, "xrEndSession", &proc) == XR_SUCCESS);
    XrResult (*end_session)(XrSession) = (XrResult (*)(XrSession))proc;
    assert(end_session(session) == XR_SUCCESS);
    assert(gipa(instance, "xrDestroySession", &proc) == XR_SUCCESS);
    XrResult (*destroy_session)(XrSession) = (XrResult (*)(XrSession))proc;

    assert(destroy_session(session) == XR_SUCCESS);
    PFN_xrDestroyAction destroy_action=NULL;
    PFN_xrDestroyActionSet destroy_action_set=NULL;
    assert(gipa(instance,"xrDestroyAction",(PFN_xrVoidFunction *)&destroy_action)==XR_SUCCESS);
    assert(gipa(instance,"xrDestroyActionSet",(PFN_xrVoidFunction *)&destroy_action_set)==XR_SUCCESS);
    assert(destroy_action(select_action)==XR_SUCCESS);
    assert(destroy_action(move_action)==XR_SUCCESS);
    assert(destroy_action(pose_action)==XR_SUCCESS);
    assert(destroy_action(pinch_action)==XR_SUCCESS);
    assert(destroy_action_set(action_set)==XR_SUCCESS);

    assert(gipa(instance, "xrDefinitelyNotSupported", &(PFN_xrVoidFunction){0}) ==
           XR_ERROR_FUNCTION_UNSUPPORTED);
    assert(destroy_instance(instance) == XR_SUCCESS);
    return 0;
}
