/* SPDX-License-Identifier: GPL-2.0-or-later */
#define XR_NO_PROTOTYPES 1
#include "openxr/openxr.h"
#include "openxr/openxr_loader_negotiation.h"
#include "husk-openxr-gles.h"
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

static void *fake_egl_get_current_context(void) { return fake_context; }

void *tl_egl_resolve(const char *name)
{
    if (strcmp(name, "eglGetCurrentContext") == 0)
        return (void *)fake_egl_get_current_context;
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
    assert(extension_count == 1);
    XrExtensionProperties ext = {0};
    ext.type = XR_TYPE_EXTENSION_PROPERTIES;
    assert(enum_ext(NULL, 1, &extension_count, &ext) == XR_SUCCESS);
    assert(strcmp(ext.extensionName, "XR_KHR_opengl_es_enable") == 0);

    PFN_xrCreateInstance create_instance = (PFN_xrCreateInstance)hook("xrCreateInstance");
    PFN_xrDestroyInstance destroy_instance = (PFN_xrDestroyInstance)hook("xrDestroyInstance");
    assert(create_instance && destroy_instance);

    const char *enabled_extensions[] = { "XR_KHR_opengl_es_enable" };
    XrInstanceCreateInfo ci = {0};
    ci.type = XR_TYPE_INSTANCE_CREATE_INFO;
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    strcpy(ci.applicationInfo.applicationName, "HuskXR test");
    strcpy(ci.applicationInfo.engineName, "test");
    ci.enabledExtensionCount = 1;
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

    assert(gipa(instance, "xrEndFrame", &proc) == XR_SUCCESS);
    XrResult (*end_frame)(XrSession, const XrFrameEndInfo *) =
        (XrResult (*)(XrSession, const XrFrameEndInfo *))proc;
    XrFrameEndInfo end_info = {0};
    end_info.type = XR_TYPE_FRAME_END_INFO;
    end_info.displayTime = frame_state.predictedDisplayTime;
    end_info.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    assert(end_frame(session, &end_info) == XR_SUCCESS);

    assert(gipa(instance, "xrDestroySpace", &proc) == XR_SUCCESS);
    XrResult (*destroy_space)(XrSpace) = (XrResult (*)(XrSpace))proc;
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
