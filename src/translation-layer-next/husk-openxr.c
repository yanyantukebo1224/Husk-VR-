/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Husk's in-process OpenXR dispatch boundary.
 *
 * The Khronos ABI headers are vendored under openxr/. The core dispatch
 * layer delegates graphics sessions to the GLES backend, which uses the game's
 * ANGLE/EGL context and implements OpenXR swapchains and projection submission.
 * Vulkan remains unadvertised until its separate MoltenVK path is complete.
 */
#define XR_NO_PROTOTYPES 1
#include "openxr/openxr.h"
/* QuestCraft's Android loader calls these platform entry points before the
 * first OpenXR instance. The structures use opaque pointers, so the ABI can
 * be validated on iOS without importing Android headers. */
/* openxr_platform.h exposes Android function-pointer signatures using JNI's
 * opaque jobject. The guest ABI needs only the pointer type on this iOS host. */
struct _jobject;
typedef struct _jobject *jobject;
#define XR_USE_PLATFORM_ANDROID 1
#include "openxr/openxr_platform.h"
#undef XR_USE_PLATFORM_ANDROID
#include "openxr/openxr_loader_negotiation.h"
#include "husk-openxr-gles.h"

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void tl_ld_interpose(const char *name, void *fn);

#define HUSK_XR_RUNTIME_VERSION XR_MAKE_VERSION(0, 1, 0)
#define HUSK_XR_SYSTEM_ID ((XrSystemId)1)
#define HUSK_XR_EYE_WIDTH 896u
#define HUSK_XR_EYE_HEIGHT 896u

typedef struct HuskXRInstanceHandle {
    uint64_t magic;
    uint32_t sessions;
} HuskXRInstanceHandle;

#define HUSK_XR_INSTANCE_MAGIC UINT64_C(0x4855534b58524931)

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t g_install_once = PTHREAD_ONCE_INIT;
static HuskXRInstanceHandle *g_instance;

static bool valid_instance_locked(XrInstance instance)
{
    HuskXRInstanceHandle *h = (HuskXRInstanceHandle *)instance;
    return h && h == g_instance && h->magic == HUSK_XR_INSTANCE_MAGIC;
}

static bool valid_instance(XrInstance instance)
{
    pthread_mutex_lock(&g_lock);
    bool valid = valid_instance_locked(instance);
    pthread_mutex_unlock(&g_lock);
    return valid;
}

static XrResult XRAPI_CALL oxrEnumerateInstanceExtensionProperties(
    const char *layerName, uint32_t capacity, uint32_t *count,
    XrExtensionProperties *properties)
{
    static const char *const extensions[] = {
        "XR_KHR_opengl_es_enable",
        XR_EXT_HAND_TRACKING_EXTENSION_NAME,
        XR_EXT_HAND_INTERACTION_EXTENSION_NAME,
        XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
        XR_KHR_LOADER_INIT_ANDROID_EXTENSION_NAME
    };
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    if (layerName && layerName[0]) return XR_ERROR_API_LAYER_NOT_PRESENT;
    *count = (uint32_t)(sizeof(extensions) / sizeof(extensions[0]));
    if (!capacity) return XR_SUCCESS;
    if (capacity < *count) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!properties) return XR_ERROR_VALIDATION_FAILURE;
    for (uint32_t i = 0; i < *count; ++i) {
        if (properties[i].type != XR_TYPE_EXTENSION_PROPERTIES)
            return XR_ERROR_VALIDATION_FAILURE;
        snprintf(properties[i].extensionName, sizeof(properties[i].extensionName), "%s", extensions[i]);
        static const uint32_t versions[] = {
            10u,
            XR_EXT_hand_tracking_SPEC_VERSION,
            XR_EXT_hand_interaction_SPEC_VERSION,
            XR_KHR_android_create_instance_SPEC_VERSION,
            XR_KHR_loader_init_android_SPEC_VERSION
        };
        properties[i].extensionVersion = versions[i];
    }
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrEnumerateApiLayerProperties(
    uint32_t capacity, uint32_t *count, XrApiLayerProperties *properties)
{
    (void)capacity;
    (void)properties;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    *count = 0;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrCreateInstance(
    const XrInstanceCreateInfo *createInfo, XrInstance *instance)
{
    if (!createInfo || !instance ||
        createInfo->type != XR_TYPE_INSTANCE_CREATE_INFO)
        return XR_ERROR_VALIDATION_FAILURE;
    if (createInfo->enabledApiLayerCount)
        return XR_ERROR_API_LAYER_NOT_PRESENT;
    if (createInfo->applicationInfo.apiVersion &&
        createInfo->applicationInfo.apiVersion > XR_API_VERSION_1_0)
        return XR_ERROR_API_VERSION_UNSUPPORTED;

    if (createInfo->enabledExtensionCount && !createInfo->enabledExtensionNames)
        return XR_ERROR_VALIDATION_FAILURE;
    bool gles_enabled = false;
    bool hand_tracking_enabled = false;
    bool hand_interaction_enabled = false;
    bool android_create_instance_enabled = false;
    for (uint32_t i = 0; i < createInfo->enabledExtensionCount; ++i) {
        const char *name = createInfo->enabledExtensionNames[i];
        if (!name) return XR_ERROR_VALIDATION_FAILURE;
        if (strcmp(name, "XR_KHR_opengl_es_enable") == 0) {
            if (gles_enabled) return XR_ERROR_NAME_INVALID;
            gles_enabled = true;
        } else if (strcmp(name, XR_EXT_HAND_TRACKING_EXTENSION_NAME) == 0) {
            if (hand_tracking_enabled) return XR_ERROR_NAME_INVALID;
            hand_tracking_enabled = true;
        } else if (strcmp(name, XR_EXT_HAND_INTERACTION_EXTENSION_NAME) == 0) {
            if (hand_interaction_enabled) return XR_ERROR_NAME_INVALID;
            hand_interaction_enabled = true;
        } else if (strcmp(name, XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME) == 0) {
            if (android_create_instance_enabled) return XR_ERROR_NAME_INVALID;
            android_create_instance_enabled = true;
        } else if (strcmp(name, XR_KHR_LOADER_INIT_ANDROID_EXTENSION_NAME) == 0) {
            /* Loader init is intercepted below; it is a no-op on the iOS host. */
        } else {
            fprintf(stderr, "[HuskXR] xrCreateInstance rejected unsupported extension: %s\\n", name);
            return XR_ERROR_EXTENSION_NOT_PRESENT;
        }
    }

    bool android_create_info_seen = false;
    for (const XrBaseInStructure *node = (const XrBaseInStructure *)createInfo->next;
         node; node = node->next) {
        if (node->type == XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR) {
            if (android_create_info_seen) return XR_ERROR_VALIDATION_FAILURE;
            android_create_info_seen = true;
        }
    }
    if (android_create_instance_enabled && !android_create_info_seen) {
        fprintf(stderr, "[HuskXR] xrCreateInstance missing XrInstanceCreateInfoAndroidKHR\\n");
        return XR_ERROR_VALIDATION_FAILURE;
    }

    pthread_mutex_lock(&g_lock);
    if (g_instance) {
        pthread_mutex_unlock(&g_lock);
        return XR_ERROR_LIMIT_REACHED;
    }
    HuskXRInstanceHandle *h = calloc(1, sizeof(*h));
    if (!h) {
        pthread_mutex_unlock(&g_lock);
        return XR_ERROR_RUNTIME_FAILURE;
    }
    h->magic = HUSK_XR_INSTANCE_MAGIC;
    g_instance = h;
    *instance = (XrInstance)h;
    pthread_mutex_unlock(&g_lock);
    husk_xr_gles_set_instance_enabled((XrInstance)h, gles_enabled);
    husk_xr_gles_set_hand_tracking_enabled((XrInstance)h, hand_tracking_enabled);
    husk_xr_gles_set_hand_interaction_enabled((XrInstance)h, hand_interaction_enabled);
    fprintf(stderr, "[HuskXR] xrCreateInstance accepted (GLES=%d hands=%d interaction=%d Android=%d)\\n",
            gles_enabled, hand_tracking_enabled, hand_interaction_enabled,
            android_create_instance_enabled);
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrDestroyInstance(XrInstance instance)
{
    pthread_mutex_lock(&g_lock);
    if (!valid_instance_locked(instance)) {
        pthread_mutex_unlock(&g_lock);
        return XR_ERROR_HANDLE_INVALID;
    }
    if (g_instance->sessions || husk_xr_gles_has_session(instance) ||
        husk_xr_gles_has_action_sets(instance)) {
        pthread_mutex_unlock(&g_lock);
        return XR_ERROR_CALL_ORDER_INVALID;
    }
    husk_xr_gles_set_instance_enabled(instance, false);
    husk_xr_gles_set_hand_tracking_enabled(instance, false);
    husk_xr_gles_set_hand_interaction_enabled(instance, false);
    g_instance->magic = 0;
    free(g_instance);
    g_instance = NULL;
    pthread_mutex_unlock(&g_lock);
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrGetInstanceProperties(
    XrInstance instance, XrInstanceProperties *properties)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (!properties || properties->type != XR_TYPE_INSTANCE_PROPERTIES)
        return XR_ERROR_VALIDATION_FAILURE;
    properties->runtimeVersion = HUSK_XR_RUNTIME_VERSION;
    snprintf(properties->runtimeName, sizeof(properties->runtimeName),
             "HuskXR iOS");
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrGetSystem(
    XrInstance instance, const XrSystemGetInfo *getInfo, XrSystemId *systemId)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (!getInfo || !systemId || getInfo->type != XR_TYPE_SYSTEM_GET_INFO)
        return XR_ERROR_VALIDATION_FAILURE;
    if (getInfo->formFactor != XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY)
        return XR_ERROR_FORM_FACTOR_UNSUPPORTED;
    *systemId = HUSK_XR_SYSTEM_ID;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrGetSystemProperties(
    XrInstance instance, XrSystemId systemId, XrSystemProperties *properties)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (systemId != HUSK_XR_SYSTEM_ID) return XR_ERROR_SYSTEM_INVALID;
    if (!properties || properties->type != XR_TYPE_SYSTEM_PROPERTIES)
        return XR_ERROR_VALIDATION_FAILURE;

    properties->systemId = HUSK_XR_SYSTEM_ID;
    properties->vendorId = 0x4855u;
    snprintf(properties->systemName, sizeof(properties->systemName),
             "Husk iPhone VR");
    properties->graphicsProperties.maxSwapchainImageWidth = 4096;
    properties->graphicsProperties.maxSwapchainImageHeight = 4096;
    properties->graphicsProperties.maxLayerCount = 16;
    /* ARKit world tracking is the intended provider; runtime activation is separate. */
    properties->trackingProperties.orientationTracking = XR_TRUE;
    properties->trackingProperties.positionTracking = XR_TRUE;
    for (XrBaseOutStructure *node = (XrBaseOutStructure *)properties->next;
         node; node = node->next) {
        if (node->type == XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT) {
            XrSystemHandTrackingPropertiesEXT *hand =
                (XrSystemHandTrackingPropertiesEXT *)node;
            hand->supportsHandTracking =
                husk_xr_gles_hand_tracking_enabled(instance) ? XR_TRUE : XR_FALSE;
        }
    }
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrEnumerateViewConfigurations(
    XrInstance instance, XrSystemId systemId, uint32_t capacity,
    uint32_t *count, XrViewConfigurationType *types)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (systemId != HUSK_XR_SYSTEM_ID) return XR_ERROR_SYSTEM_INVALID;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    *count = 1;
    if (!capacity) return XR_SUCCESS;
    if (capacity < 1) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!types) return XR_ERROR_VALIDATION_FAILURE;
    types[0] = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrGetViewConfigurationProperties(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType viewConfigurationType,
    XrViewConfigurationProperties *properties)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (systemId != HUSK_XR_SYSTEM_ID) return XR_ERROR_SYSTEM_INVALID;
    if (!properties ||
        properties->type != XR_TYPE_VIEW_CONFIGURATION_PROPERTIES)
        return XR_ERROR_VALIDATION_FAILURE;
    if (viewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    properties->viewConfigurationType = viewConfigurationType;
    properties->fovMutable = XR_FALSE;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrEnumerateViewConfigurationViews(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType viewConfigurationType, uint32_t capacity,
    uint32_t *count, XrViewConfigurationView *views)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (systemId != HUSK_XR_SYSTEM_ID) return XR_ERROR_SYSTEM_INVALID;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    if (viewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    *count = 2;
    if (!capacity) return XR_SUCCESS;
    if (capacity < 2) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!views) return XR_ERROR_VALIDATION_FAILURE;
    for (uint32_t eye = 0; eye < 2; ++eye) {
        if (views[eye].type != XR_TYPE_VIEW_CONFIGURATION_VIEW)
            return XR_ERROR_VALIDATION_FAILURE;
        views[eye].recommendedImageRectWidth = HUSK_XR_EYE_WIDTH;
        views[eye].recommendedImageRectHeight = HUSK_XR_EYE_HEIGHT;
        views[eye].maxImageRectWidth = 2048;
        views[eye].maxImageRectHeight = 2048;
        views[eye].recommendedSwapchainSampleCount = 1;
        views[eye].maxSwapchainSampleCount = 1;
    }
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrEnumerateEnvironmentBlendModes(
    XrInstance instance, XrSystemId systemId,
    XrViewConfigurationType viewConfigurationType, uint32_t capacity,
    uint32_t *count, XrEnvironmentBlendMode *modes)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    if (systemId != HUSK_XR_SYSTEM_ID) return XR_ERROR_SYSTEM_INVALID;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    if (viewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    *count = 1;
    if (!capacity) return XR_SUCCESS;
    if (capacity < 1) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!modes) return XR_ERROR_VALIDATION_FAILURE;
    modes[0] = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    return XR_SUCCESS;
}

/* GLES sessions are delegated to the ANGLE-backed swapchain implementation.
 * Vulkan remains unadvertised until its separate MoltenVK binding is complete. */
static XrResult XRAPI_CALL oxrCreateSession(
    XrInstance instance, const XrSessionCreateInfo *createInfo,
    XrSession *session)
{
    if (!valid_instance(instance)) return XR_ERROR_HANDLE_INVALID;
    XrResult result = husk_xr_gles_create_session(instance, createInfo, session);
    fprintf(stderr, "[HuskXR] xrCreateSession result=%d\\n", (int)result);
    return result;
}

/* XR_KHR_loader_init_android is normally handled by Android's OpenXR
 * loader before runtime dispatch. Husk runs the guest in-process on iOS, so
 * there is no Android Activity/JavaVM to initialize. Accept the ABI structure
 * and keep all runtime work on Husk's native host instead of letting the
 * bundled Android loader fail before xrCreateInstance. */
static XrResult XRAPI_CALL oxrInitializeLoaderKHR(
    const XrLoaderInitInfoAndroidKHR *loaderInitInfo)
{
    if (!loaderInitInfo ||
        loaderInitInfo->type != XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR) {
        fprintf(stderr, "[HuskXR] xrInitializeLoaderKHR rejected invalid init structure\\n");
        return XR_ERROR_VALIDATION_FAILURE;
    }
    fprintf(stderr, "[HuskXR] xrInitializeLoaderKHR Android compatibility shim active\\n");
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL oxrGetInstanceProcAddr(
    XrInstance instance, const char *name, PFN_xrVoidFunction *function);

static PFN_xrVoidFunction find_proc(const char *name)
{
#define HUSK_XR_PROC(n, f) if (strcmp(name, n) == 0) return (PFN_xrVoidFunction)(f)
    HUSK_XR_PROC("xrGetInstanceProcAddr", oxrGetInstanceProcAddr);
    HUSK_XR_PROC("xrInitializeLoaderKHR", oxrInitializeLoaderKHR);
    HUSK_XR_PROC("xrEnumerateInstanceExtensionProperties", oxrEnumerateInstanceExtensionProperties);
    HUSK_XR_PROC("xrEnumerateApiLayerProperties", oxrEnumerateApiLayerProperties);
    HUSK_XR_PROC("xrCreateInstance", oxrCreateInstance);
    HUSK_XR_PROC("xrDestroyInstance", oxrDestroyInstance);
    HUSK_XR_PROC("xrGetInstanceProperties", oxrGetInstanceProperties);
    HUSK_XR_PROC("xrGetSystem", oxrGetSystem);
    HUSK_XR_PROC("xrGetSystemProperties", oxrGetSystemProperties);
    HUSK_XR_PROC("xrEnumerateViewConfigurations", oxrEnumerateViewConfigurations);
    HUSK_XR_PROC("xrGetViewConfigurationProperties", oxrGetViewConfigurationProperties);
    HUSK_XR_PROC("xrEnumerateViewConfigurationViews", oxrEnumerateViewConfigurationViews);
    HUSK_XR_PROC("xrEnumerateEnvironmentBlendModes", oxrEnumerateEnvironmentBlendModes);
    HUSK_XR_PROC("xrCreateSession", oxrCreateSession);
#undef HUSK_XR_PROC
    PFN_xrVoidFunction gles = husk_xr_gles_get_proc(name);
    if (gles && valid_instance(g_instance ? (XrInstance)g_instance : XR_NULL_HANDLE)) {
        if (strcmp(name, "xrGetOpenGLESGraphicsRequirementsKHR") == 0 &&
            !husk_xr_gles_instance_enabled((XrInstance)g_instance))
            return NULL;
        if ((strcmp(name, "xrCreateHandTrackerEXT") == 0 ||
             strcmp(name, "xrDestroyHandTrackerEXT") == 0 ||
             strcmp(name, "xrLocateHandJointsEXT") == 0) &&
            !husk_xr_gles_hand_tracking_enabled((XrInstance)g_instance))
            return NULL;
        return gles;
    }
    return NULL;
}

static XrResult XRAPI_CALL oxrGetInstanceProcAddr(
    XrInstance instance, const char *name, PFN_xrVoidFunction *function)
{
    if (!name || !function) return XR_ERROR_VALIDATION_FAILURE;
    *function = NULL;
    if (strcmp(name, "xrGetInstanceProcAddr") != 0 &&
        strcmp(name, "xrEnumerateInstanceExtensionProperties") != 0 &&
        strcmp(name, "xrEnumerateApiLayerProperties") != 0 &&
        strcmp(name, "xrInitializeLoaderKHR") != 0 &&
        strcmp(name, "xrCreateInstance") != 0 && !valid_instance(instance))
        return XR_ERROR_HANDLE_INVALID;

    PFN_xrVoidFunction found = find_proc(name);
    if (!found) return XR_ERROR_FUNCTION_UNSUPPORTED;
    *function = found;
    return XR_SUCCESS;
}

static void install_interposes(void)
{
    static const struct { const char *name; PFN_xrVoidFunction fn; } entries[] = {
        { "xrGetInstanceProcAddr", (PFN_xrVoidFunction)oxrGetInstanceProcAddr },
        { "xrInitializeLoaderKHR", (PFN_xrVoidFunction)oxrInitializeLoaderKHR },
        { "xrEnumerateInstanceExtensionProperties", (PFN_xrVoidFunction)oxrEnumerateInstanceExtensionProperties },
        { "xrEnumerateApiLayerProperties", (PFN_xrVoidFunction)oxrEnumerateApiLayerProperties },
        { "xrCreateInstance", (PFN_xrVoidFunction)oxrCreateInstance },
        { "xrDestroyInstance", (PFN_xrVoidFunction)oxrDestroyInstance },
        { "xrGetInstanceProperties", (PFN_xrVoidFunction)oxrGetInstanceProperties },
        { "xrGetSystem", (PFN_xrVoidFunction)oxrGetSystem },
        { "xrGetSystemProperties", (PFN_xrVoidFunction)oxrGetSystemProperties },
        { "xrEnumerateViewConfigurations", (PFN_xrVoidFunction)oxrEnumerateViewConfigurations },
        { "xrGetViewConfigurationProperties", (PFN_xrVoidFunction)oxrGetViewConfigurationProperties },
        { "xrEnumerateViewConfigurationViews", (PFN_xrVoidFunction)oxrEnumerateViewConfigurationViews },
        { "xrEnumerateEnvironmentBlendModes", (PFN_xrVoidFunction)oxrEnumerateEnvironmentBlendModes },
        { "xrCreateSession", (PFN_xrVoidFunction)oxrCreateSession },
    };
    for (size_t i = 0; i < sizeof(entries) / sizeof(entries[0]); ++i)
        tl_ld_interpose(entries[i].name, (void *)entries[i].fn);

    static const char *const gles_names[] = {
        "xrDestroySession", "xrBeginSession", "xrEndSession", "xrRequestExitSession",
        "xrPollEvent", "xrWaitFrame", "xrBeginFrame", "xrEndFrame", "xrLocateViews",
        "xrEnumerateSwapchainFormats", "xrCreateSwapchain", "xrDestroySwapchain",
        "xrEnumerateSwapchainImages", "xrAcquireSwapchainImage", "xrWaitSwapchainImage",
        "xrReleaseSwapchainImage", "xrEnumerateReferenceSpaces", "xrCreateReferenceSpace",
        "xrDestroySpace", "xrLocateSpace", "xrGetOpenGLESGraphicsRequirementsKHR",
        "xrStringToPath", "xrPathToString", "xrCreateActionSet", "xrDestroyActionSet",
        "xrCreateAction", "xrDestroyAction", "xrSuggestInteractionProfileBindings",
        "xrAttachSessionActionSets", "xrSyncActions", "xrGetCurrentInteractionProfile",
        "xrEnumerateBoundSourcesForAction", "xrGetInputSourceLocalizedName", "xrGetActionStateBoolean",
        "xrGetActionStateFloat", "xrGetActionStateVector2f", "xrGetActionStatePose",
        "xrCreateActionSpace", "xrCreateHandTrackerEXT", "xrDestroyHandTrackerEXT",
        "xrLocateHandJointsEXT"
    };
    for (size_t i = 0; i < sizeof(gles_names) / sizeof(gles_names[0]); ++i) {
        PFN_xrVoidFunction fn = husk_xr_gles_get_proc(gles_names[i]);
        if (fn) tl_ld_interpose(gles_names[i], (void *)fn);
    }
}

void husk_xr_openxr_install(void)
{
    pthread_once(&g_install_once, install_interposes);
}

XRAPI_ATTR XrResult XRAPI_CALL xrNegotiateLoaderRuntimeInterface(
    const XrNegotiateLoaderInfo *loaderInfo,
    XrNegotiateRuntimeRequest *runtimeRequest)
{
    if (!loaderInfo || !runtimeRequest ||
        loaderInfo->structType != XR_LOADER_INTERFACE_STRUCT_LOADER_INFO ||
        runtimeRequest->structType != XR_LOADER_INTERFACE_STRUCT_RUNTIME_REQUEST ||
        loaderInfo->structVersion != XR_LOADER_INFO_STRUCT_VERSION ||
        runtimeRequest->structVersion != XR_RUNTIME_INFO_STRUCT_VERSION ||
        loaderInfo->structSize < sizeof(*loaderInfo) ||
        runtimeRequest->structSize < sizeof(*runtimeRequest))
        return XR_ERROR_INITIALIZATION_FAILED;
    if (loaderInfo->minInterfaceVersion > XR_CURRENT_LOADER_RUNTIME_VERSION ||
        loaderInfo->maxInterfaceVersion < XR_CURRENT_LOADER_RUNTIME_VERSION)
        return XR_ERROR_INITIALIZATION_FAILED;
    if (loaderInfo->minApiVersion > XR_API_VERSION_1_0 ||
        loaderInfo->maxApiVersion < XR_API_VERSION_1_0)
        return XR_ERROR_API_VERSION_UNSUPPORTED;

    runtimeRequest->runtimeInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    runtimeRequest->runtimeApiVersion = XR_API_VERSION_1_0;
    runtimeRequest->getInstanceProcAddr = oxrGetInstanceProcAddr;
    return XR_SUCCESS;
}
