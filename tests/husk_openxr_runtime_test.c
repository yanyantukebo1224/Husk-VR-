/* SPDX-License-Identifier: GPL-2.0-or-later */
#define XR_NO_PROTOTYPES 1
#include "openxr/openxr.h"
#include "openxr/openxr_loader_negotiation.h"
#include <assert.h>
#include <stddef.h>
#include <string.h>

void husk_xr_openxr_install(void);

static struct { const char *name; void *fn; } hooks[32];
static size_t hook_count;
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

int main(void)
{
    husk_xr_openxr_install();
    assert(hook_count >= 14);

    PFN_xrGetInstanceProcAddr gipa = (PFN_xrGetInstanceProcAddr)hook("xrGetInstanceProcAddr");
    assert(gipa != NULL);

    PFN_xrEnumerateInstanceVersion enum_version = NULL;
    assert(gipa(XR_NULL_HANDLE, "xrEnumerateInstanceVersion",
                (PFN_xrVoidFunction *)&enum_version) == XR_SUCCESS);
    uint32_t version = 0;
    assert(enum_version(&version) == XR_SUCCESS);
    assert(version == XR_API_VERSION_1_0);

    PFN_xrEnumerateInstanceExtensionProperties enum_ext = NULL;
    assert(gipa(XR_NULL_HANDLE, "xrEnumerateInstanceExtensionProperties",
                (PFN_xrVoidFunction *)&enum_ext) == XR_SUCCESS);
    uint32_t extension_count = 99;
    assert(enum_ext(NULL, 0, &extension_count, NULL) == XR_SUCCESS);
    assert(extension_count == 0);

    PFN_xrCreateInstance create_instance = (PFN_xrCreateInstance)hook("xrCreateInstance");
    PFN_xrDestroyInstance destroy_instance = (PFN_xrDestroyInstance)hook("xrDestroyInstance");
    assert(create_instance && destroy_instance);

    XrInstanceCreateInfo ci = {0};
    ci.type = XR_TYPE_INSTANCE_CREATE_INFO;
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    strcpy(ci.applicationInfo.applicationName, "HuskXR test");
    strcpy(ci.applicationInfo.engineName, "test");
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

    PFN_xrCreateSession create_session = NULL;
    assert(gipa(instance, "xrCreateSession",
                (PFN_xrVoidFunction *)&create_session) == XR_SUCCESS);
    XrSessionCreateInfo si = {0};
    si.type = XR_TYPE_SESSION_CREATE_INFO;
    si.systemId = system_id;
    XrSession session = XR_NULL_HANDLE;
    assert(create_session(instance, &si, &session) == XR_ERROR_GRAPHICS_DEVICE_INVALID);
    assert(session == XR_NULL_HANDLE);

    assert(gipa(instance, "xrDefinitelyNotSupported",
                &(PFN_xrVoidFunction){0}) == XR_ERROR_FUNCTION_UNSUPPORTED);
    assert(destroy_instance(instance) == XR_SUCCESS);
    return 0;
}
