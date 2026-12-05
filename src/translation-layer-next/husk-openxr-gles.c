/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * OpenXR OpenGL ES backend for Husk's ANGLE/EGL translation layer.
 *
 * This is the primary QuestCraft compatibility path: the established
 * QuestCraft renderer uses its Light Thin Wrapper / GLES path. Vulkan is a
 * separate optional renderer and is deliberately not advertised here.
 *
 * The game owns the EGL context. Husk creates OpenXR swapchain textures in
 * that context and composites the submitted projection views into the current
 * window framebuffer before the game's eglSwapBuffers call.
 */
#define XR_NO_PROTOTYPES 1
#include "openxr/openxr.h"
#include "husk-openxr-gles.h"
#include "../vr-runtime/husk_xr_runtime.h"
#include "husk-tl-egl.h"

#include <pthread.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define HUSK_XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR ((XrStructureType)1000024001)
#define HUSK_XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR ((XrStructureType)1000024002)
#define HUSK_XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR ((XrStructureType)1000024003)
#define HUSK_XR_GLES_IMAGE_COUNT 3
#define HUSK_XR_GLES_MAX_SWAPCHAINS 16
#define HUSK_XR_GLES_MAX_SPACES 64
#define HUSK_XR_GLES_EVENT_CAPACITY 8
#define HUSK_XR_GLES_MAGIC UINT64_C(0x4855534b474c4553)
#define HUSK_XR_GLES_SWAP_MAGIC UINT64_C(0x4855534b53574150)
#define HUSK_XR_GLES_SPACE_MAGIC UINT64_C(0x4855534b53504143)
#define HUSK_XR_GLES_HAND_MAGIC UINT64_C(0x4855534b48414e44)
#define HUSK_XR_GLES_MAX_HAND_TRACKERS 2
#define HUSK_XR_GLES_MAX_ACTION_SETS 8
#define HUSK_XR_GLES_MAX_PATHS 256
#define HUSK_XR_GLES_ACTION_MAGIC UINT64_C(0x4855534b4143544e)
#define HUSK_XR_GLES_ACTION_SET_MAGIC UINT64_C(0x4855534b41534554)
#define HUSK_XR_FRAME_PERIOD_NS UINT64_C(16666667)

typedef unsigned int HGLenum;
typedef unsigned int HGLuint;
typedef int HGLint;
typedef int HGLsizei;
typedef unsigned char HGLboolean;
typedef unsigned char HGLubyte;
typedef void *HEGLContext;

typedef struct {
    XrStructureType type;
    const void *next;
    void *display;
    void *config;
    void *context;
} HuskXrGraphicsBindingOpenGLESAndroidKHR;

typedef struct {
    XrStructureType type;
    void *next;
    HGLuint image;
} HuskXrSwapchainImageOpenGLESKHR;

typedef struct {
    XrStructureType type;
    void *next;
    XrVersion minApiVersionSupported;
    XrVersion maxApiVersionSupported;
} HuskXrGraphicsRequirementsOpenGLESKHR;

typedef struct HuskXrGlesSwapchain {
    uint64_t magic;
    struct HuskXrGlesSession *session;
    uint32_t width, height, array_size, mip_count, sample_count;
    int64_t format;
    XrSwapchainUsageFlags usage;
    HGLuint images[HUSK_XR_GLES_IMAGE_COUNT];
    uint32_t next_image, acquired_image, released_image;
    bool images_created, acquired, waited, has_released;
} HuskXrGlesSwapchain;

typedef struct HuskXrGlesActionSet HuskXrGlesActionSet;
typedef struct HuskXrGlesAction HuskXrGlesAction;
struct HuskXrGlesAction {
    uint64_t magic;
    HuskXrGlesActionSet *set;
    char name[XR_MAX_ACTION_NAME_SIZE];
    XrActionType type;
    XrPath subaction_paths[4];
    uint32_t subaction_count;
    XrPath bindings[16];
    XrPath binding_profiles[16];
    uint32_t binding_count;
};
struct HuskXrGlesActionSet {
    uint64_t magic;
    XrInstance instance;
    char name[XR_MAX_ACTION_SET_NAME_SIZE];
    uint32_t priority;
    bool attached;
    HuskXrGlesAction *actions[32];
    size_t action_count;
};
typedef struct {
    XrPath path;
    char text[XR_MAX_PATH_LENGTH];
} HuskXrPathEntry;

typedef struct HuskXrGlesSpace {
    uint64_t magic;
    struct HuskXrGlesSession *session;
    XrReferenceSpaceType type;
    XrPosef offset;
    HuskXrGlesAction *action;
    XrPath action_subaction_path;
} HuskXrGlesSpace;

typedef struct HuskXrGlesHandTracker {
    uint64_t magic;
    struct HuskXrGlesSession *session;
    XrHandEXT hand;
} HuskXrGlesHandTracker;

typedef struct HuskXrGlesSession {
    uint64_t magic;
    XrInstance instance;
    void *egl_context;
    bool running, frame_waited, frame_begun;
    bool ready_event_pending, focus_event_pending, stopping_event_pending;
    XrSessionState state;
    XrTime predicted_time;
    HuskXRFrameState host_frame;
    HuskXrGlesSwapchain *swapchains[HUSK_XR_GLES_MAX_SWAPCHAINS];
    size_t swapchain_count;
    HuskXrGlesSpace *spaces[HUSK_XR_GLES_MAX_SPACES];
    size_t space_count;
    HuskXrGlesHandTracker *hand_trackers[HUSK_XR_GLES_MAX_HAND_TRACKERS];
    size_t hand_tracker_count;
    HuskXrGlesActionSet *action_sets[HUSK_XR_GLES_MAX_ACTION_SETS];
    size_t action_set_count;
    bool action_sets_attached, actions_synced;
} HuskXrGlesSession;

static pthread_mutex_t g_gles_lock = PTHREAD_MUTEX_INITIALIZER;
static XrInstance g_enabled_instance;
static XrInstance g_hand_tracking_instance;
static XrInstance g_hand_interaction_instance;
static HuskXrGlesActionSet *g_action_sets[HUSK_XR_GLES_MAX_ACTION_SETS];
static size_t g_action_set_count;
static HuskXrPathEntry g_paths[HUSK_XR_GLES_MAX_PATHS];
static size_t g_path_count;
static HuskXrGlesSession *g_session;

typedef struct {
    void *(*eglGetCurrentContext)(void);
    void (*GenTextures)(HGLsizei, HGLuint *);
    void (*DeleteTextures)(HGLsizei, const HGLuint *);
    void (*BindTexture)(HGLenum, HGLuint);
    void (*TexStorage2D)(HGLenum, HGLsizei, HGLenum, HGLsizei, HGLsizei);
    void (*TexStorage3D)(HGLenum, HGLsizei, HGLenum, HGLsizei, HGLsizei, HGLsizei);
    void (*TexParameteri)(HGLenum, HGLenum, HGLint);
    HGLuint (*CreateShader)(HGLenum);
    void (*ShaderSource)(HGLuint, HGLsizei, const char *const *, const HGLint *);
    void (*CompileShader)(HGLuint);
    void (*GetShaderiv)(HGLuint, HGLenum, HGLint *);
    HGLuint (*CreateProgram)(void);
    void (*AttachShader)(HGLuint, HGLuint);
    void (*LinkProgram)(HGLuint);
    void (*GetProgramiv)(HGLuint, HGLenum, HGLint *);
    void (*DeleteShader)(HGLuint);
    void (*DeleteProgram)(HGLuint);
    void (*UseProgram)(HGLuint);
    HGLint (*GetUniformLocation)(HGLuint, const char *);
    void (*Uniform1i)(HGLint, HGLint);
    void (*Uniform1f)(HGLint, float);
    void (*Uniform4f)(HGLint, float, float, float, float);
    void (*ActiveTexture)(HGLenum);
    void (*DrawArrays)(HGLenum, HGLint, HGLsizei);
    void (*Viewport)(HGLint, HGLint, HGLsizei, HGLsizei);
    void (*GetIntegerv)(HGLenum, HGLint *);
    HGLboolean (*IsEnabled)(HGLenum);
    void (*Enable)(HGLenum);
    void (*Disable)(HGLenum);
    void (*BindFramebuffer)(HGLenum, HGLuint);
    void (*BindVertexArray)(HGLuint);
    void (*ColorMask)(HGLboolean, HGLboolean, HGLboolean, HGLboolean);
    void (*GetBooleanv)(HGLenum, HGLboolean *);
    HGLenum (*GetError)(void);
    bool loaded;
} HuskGlesFns;

static HuskGlesFns G;

#define HGL_TEXTURE_2D 0x0DE1u
#define HGL_TEXTURE_2D_ARRAY 0x8C1Au
#define HGL_TEXTURE0 0x84C0u
#define HGL_TEXTURE_BINDING_2D 0x8069u
#define HGL_TEXTURE_BINDING_2D_ARRAY 0x8C1Du
#define HGL_TEXTURE_MIN_FILTER 0x2801u
#define HGL_TEXTURE_MAG_FILTER 0x2800u
#define HGL_TEXTURE_WRAP_S 0x2802u
#define HGL_TEXTURE_WRAP_T 0x2803u
#define HGL_LINEAR 0x2601
#define HGL_NEAREST 0x2600
#define HGL_CLAMP_TO_EDGE 0x812F
#define HGL_RGBA8 0x8058
#define HGL_SRGB8_ALPHA8 0x8C43
#define HGL_RGBA16F 0x881A
#define HGL_DEPTH_COMPONENT24 0x81A6
#define HGL_DEPTH24_STENCIL8 0x88F0
#define HGL_VERTEX_SHADER 0x8B31u
#define HGL_FRAGMENT_SHADER 0x8B30u
#define HGL_COMPILE_STATUS 0x8B81u
#define HGL_LINK_STATUS 0x8B82u
#define HGL_TRIANGLE_STRIP 0x0005u
#define HGL_CURRENT_PROGRAM 0x8B8Du
#define HGL_ACTIVE_TEXTURE 0x84E0u
#define HGL_FRAMEBUFFER 0x8D40u
#define HGL_FRAMEBUFFER_BINDING 0x8CA6u
#define HGL_VERTEX_ARRAY_BINDING 0x85B5u
#define HGL_VIEWPORT 0x0BA2u
#define HGL_COLOR_WRITEMASK 0x0C23u
#define HGL_DEPTH_TEST 0x0B71u
#define HGL_CULL_FACE 0x0B44u
#define HGL_BLEND 0x0BE2u
#define HGL_SCISSOR_TEST 0x0C11u
#define HGL_STENCIL_TEST 0x0B90u
#define HGL_NO_ERROR 0u

static const int64_t k_gles_formats[] = {
    HGL_RGBA8, HGL_SRGB8_ALPHA8, HGL_RGBA16F,
    HGL_DEPTH24_STENCIL8, HGL_DEPTH_COMPONENT24
};

static bool load_egl_context_query(void)
{
    if (!G.eglGetCurrentContext)
        *(void **)(&G.eglGetCurrentContext) = tl_egl_resolve("eglGetCurrentContext");
    return G.eglGetCurrentContext != NULL;
}

static bool load_gles(void)
{
    if (G.loaded) return true;
    if (!load_egl_context_query()) return false;
#define HGL_LOAD(field, name) do { *(void **)(&G.field) = tl_egl_resolve(name); if (!G.field) return false; } while (0)
    HGL_LOAD(GenTextures, "glGenTextures");
    HGL_LOAD(DeleteTextures, "glDeleteTextures");
    HGL_LOAD(BindTexture, "glBindTexture");
    HGL_LOAD(TexStorage2D, "glTexStorage2D");
    HGL_LOAD(TexStorage3D, "glTexStorage3D");
    HGL_LOAD(TexParameteri, "glTexParameteri");
    HGL_LOAD(CreateShader, "glCreateShader");
    HGL_LOAD(ShaderSource, "glShaderSource");
    HGL_LOAD(CompileShader, "glCompileShader");
    HGL_LOAD(GetShaderiv, "glGetShaderiv");
    HGL_LOAD(CreateProgram, "glCreateProgram");
    HGL_LOAD(AttachShader, "glAttachShader");
    HGL_LOAD(LinkProgram, "glLinkProgram");
    HGL_LOAD(GetProgramiv, "glGetProgramiv");
    HGL_LOAD(DeleteShader, "glDeleteShader");
    HGL_LOAD(DeleteProgram, "glDeleteProgram");
    HGL_LOAD(UseProgram, "glUseProgram");
    HGL_LOAD(GetUniformLocation, "glGetUniformLocation");
    HGL_LOAD(Uniform1i, "glUniform1i");
    HGL_LOAD(Uniform1f, "glUniform1f");
    HGL_LOAD(Uniform4f, "glUniform4f");
    HGL_LOAD(ActiveTexture, "glActiveTexture");
    HGL_LOAD(DrawArrays, "glDrawArrays");
    HGL_LOAD(Viewport, "glViewport");
    HGL_LOAD(GetIntegerv, "glGetIntegerv");
    HGL_LOAD(IsEnabled, "glIsEnabled");
    HGL_LOAD(Enable, "glEnable");
    HGL_LOAD(Disable, "glDisable");
    HGL_LOAD(BindFramebuffer, "glBindFramebuffer");
    HGL_LOAD(BindVertexArray, "glBindVertexArray");
    HGL_LOAD(ColorMask, "glColorMask");
    HGL_LOAD(GetBooleanv, "glGetBooleanv");
    HGL_LOAD(GetError, "glGetError");
#undef HGL_LOAD
    G.loaded = true;
    return true;
}

static uint64_t monotonic_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}


static bool valid_session(XrSession handle);
static uint64_t monotonic_ns(void);

static bool valid_action_set(XrActionSet handle, HuskXrGlesActionSet **out)
{
    if (!handle) return false;
    HuskXrGlesActionSet *set = (HuskXrGlesActionSet *)handle;
    if (set->magic != HUSK_XR_GLES_ACTION_SET_MAGIC) return false;
    if (out) *out = set;
    return true;
}
static bool valid_action(XrAction handle, HuskXrGlesAction **out)
{
    if (!handle) return false;
    HuskXrGlesAction *action = (HuskXrGlesAction *)handle;
    if (action->magic != HUSK_XR_GLES_ACTION_MAGIC || !action->set ||
        action->set->magic != HUSK_XR_GLES_ACTION_SET_MAGIC) return false;
    if (out) *out = action;
    return true;
}
static XrPath path_hash(const char *text)
{
    uint64_t hash = UINT64_C(1469598103934665603);
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        hash ^= *p; hash *= UINT64_C(1099511628211);
    }
    return hash ? hash : 1;
}
static const char *path_text(XrPath path)
{
    for (size_t i = 0; i < g_path_count; ++i)
        if (g_paths[i].path == path) return g_paths[i].text;
    return NULL;
}
static XrResult XRAPI_CALL glesStringToPath(XrInstance instance, const char *text, XrPath *out)
{
    if (!instance || !husk_xr_gles_instance_enabled(instance)) return XR_ERROR_HANDLE_INVALID;
    if (!text || !out || text[0] != '/' || strlen(text) >= XR_MAX_PATH_LENGTH)
        return XR_ERROR_PATH_FORMAT_INVALID;
    XrPath path = path_hash(text);
    for (size_t i = 0; i < g_path_count; ++i) {
        if (g_paths[i].path == path) {
            if (strcmp(g_paths[i].text, text) != 0) return XR_ERROR_RUNTIME_FAILURE;
            *out = path; return XR_SUCCESS;
        }
    }
    if (g_path_count >= HUSK_XR_GLES_MAX_PATHS) return XR_ERROR_LIMIT_REACHED;
    g_paths[g_path_count].path = path;
    snprintf(g_paths[g_path_count].text, sizeof(g_paths[g_path_count].text), "%s", text);
    ++g_path_count;
    *out = path;
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesPathToString(XrInstance instance, XrPath path,
    uint32_t capacity, uint32_t *count, char *buffer)
{
    if (!(instance && husk_xr_gles_instance_enabled(instance))) return XR_ERROR_HANDLE_INVALID;
    const char *text = path_text(path);
    if (!text) return XR_ERROR_PATH_INVALID;
    uint32_t required = (uint32_t)strlen(text) + 1;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    *count = required;
    if (!capacity) return XR_SUCCESS;
    if (capacity < required) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!buffer) return XR_ERROR_VALIDATION_FAILURE;
    memcpy(buffer, text, required);
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesCreateActionSet(XrInstance instance,
    const XrActionSetCreateInfo *info, XrActionSet *out)
{
    if (!(instance && husk_xr_gles_instance_enabled(instance))) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_ACTION_SET_CREATE_INFO || !out ||
        !info->actionSetName[0]) return XR_ERROR_VALIDATION_FAILURE;
    if (g_action_set_count >= HUSK_XR_GLES_MAX_ACTION_SETS) return XR_ERROR_LIMIT_REACHED;
    for (size_t i = 0; i < g_action_set_count; ++i)
        if (strcmp(g_action_sets[i]->name, info->actionSetName) == 0 &&
            g_action_sets[i]->instance == instance) return XR_ERROR_NAME_DUPLICATED;
    HuskXrGlesActionSet *set = calloc(1, sizeof(*set));
    if (!set) return XR_ERROR_OUT_OF_MEMORY;
    set->magic = HUSK_XR_GLES_ACTION_SET_MAGIC;
    set->instance = instance;
    set->priority = info->priority;
    snprintf(set->name, sizeof(set->name), "%s", info->actionSetName);
    g_action_sets[g_action_set_count++] = set;
    *out = (XrActionSet)set;
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesDestroyActionSet(XrActionSet handle)
{
    HuskXrGlesActionSet *set = NULL;
    if (!valid_action_set(handle, &set)) return XR_ERROR_HANDLE_INVALID;
    if (set->attached || set->action_count) return XR_ERROR_CALL_ORDER_INVALID;
    for (size_t i = 0; i < g_action_set_count; ++i) if (g_action_sets[i] == set) {
        for (size_t j = i + 1; j < g_action_set_count; ++j) g_action_sets[j - 1] = g_action_sets[j];
        g_action_sets[--g_action_set_count] = NULL; break;
    }
    set->magic = 0; free(set); return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesCreateAction(XrActionSet handle,
    const XrActionCreateInfo *info, XrAction *out)
{
    HuskXrGlesActionSet *set = NULL;
    if (!valid_action_set(handle, &set)) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_ACTION_CREATE_INFO || !out ||
        !info->actionName[0] || (info->countSubactionPaths && !info->subactionPaths))
        return XR_ERROR_VALIDATION_FAILURE;
    if (set->attached) return XR_ERROR_ACTIONSETS_ALREADY_ATTACHED;
    if (info->actionType < XR_ACTION_TYPE_BOOLEAN_INPUT ||
        (info->actionType > XR_ACTION_TYPE_POSE_INPUT &&
         info->actionType != XR_ACTION_TYPE_VIBRATION_OUTPUT))
        return XR_ERROR_VALIDATION_FAILURE;
    if (info->countSubactionPaths > 4 || set->action_count >= 32) return XR_ERROR_LIMIT_REACHED;
    for (size_t i = 0; i < set->action_count; ++i)
        if (strcmp(set->actions[i]->name, info->actionName) == 0) return XR_ERROR_NAME_DUPLICATED;
    HuskXrGlesAction *action = calloc(1, sizeof(*action));
    if (!action) return XR_ERROR_OUT_OF_MEMORY;
    action->magic = HUSK_XR_GLES_ACTION_MAGIC;
    action->set = set; action->type = info->actionType;
    snprintf(action->name, sizeof(action->name), "%s", info->actionName);
    action->subaction_count = info->countSubactionPaths;
    for (uint32_t i = 0; i < info->countSubactionPaths; ++i) {
        if (!path_text(info->subactionPaths[i])) { free(action); return XR_ERROR_PATH_INVALID; }
        action->subaction_paths[i] = info->subactionPaths[i];
    }
    set->actions[set->action_count++] = action;
    *out = (XrAction)action;
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesDestroyAction(XrAction handle)
{
    HuskXrGlesAction *action = NULL;
    if (!valid_action(handle, &action)) return XR_ERROR_HANDLE_INVALID;
    if (action->set->attached) return XR_ERROR_ACTIONSETS_ALREADY_ATTACHED;
    HuskXrGlesActionSet *set = action->set;
    for (size_t i = 0; i < set->action_count; ++i) if (set->actions[i] == action) {
        for (size_t j = i + 1; j < set->action_count; ++j) set->actions[j - 1] = set->actions[j];
        set->actions[--set->action_count] = NULL; break;
    }
    action->magic = 0; free(action); return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesSuggestInteractionProfileBindings(XrInstance instance,
    const XrInteractionProfileSuggestedBinding *info)
{
    if (!(instance && husk_xr_gles_instance_enabled(instance))) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING ||
        !info->interactionProfile || (info->countSuggestedBindings && !info->suggestedBindings))
        return XR_ERROR_VALIDATION_FAILURE;
    for (uint32_t i = 0; i < info->countSuggestedBindings; ++i) {
        HuskXrGlesAction *action = NULL;
        if (!valid_action(info->suggestedBindings[i].action, &action) ||
            action->set->instance != instance) return XR_ERROR_HANDLE_INVALID;
        if (!path_text(info->suggestedBindings[i].binding)) return XR_ERROR_PATH_INVALID;
        if (action->binding_count < 16) {
            uint32_t index = action->binding_count++;
            action->bindings[index] = info->suggestedBindings[i].binding;
            action->binding_profiles[index] = info->interactionProfile;
        }
    }
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesAttachSessionActionSets(XrSession session,
    const XrSessionActionSetsAttachInfo *info)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO ||
        !info->countActionSets || !info->actionSets) return XR_ERROR_VALIDATION_FAILURE;
    if (g_session->action_sets_attached || g_session->running) return XR_ERROR_ACTIONSETS_ALREADY_ATTACHED;
    if (info->countActionSets > HUSK_XR_GLES_MAX_ACTION_SETS) return XR_ERROR_LIMIT_REACHED;
    for (uint32_t i = 0; i < info->countActionSets; ++i) {
        HuskXrGlesActionSet *set = NULL;
        if (!valid_action_set(info->actionSets[i], &set) || set->instance != g_session->instance)
            return XR_ERROR_HANDLE_INVALID;
        for (uint32_t j = 0; j < i; ++j)
            if (info->actionSets[j] == info->actionSets[i]) return XR_ERROR_VALIDATION_FAILURE;
        if (set->attached) return XR_ERROR_ACTIONSETS_ALREADY_ATTACHED;
    }
    for (uint32_t i = 0; i < info->countActionSets; ++i) {
        HuskXrGlesActionSet *set = (HuskXrGlesActionSet *)info->actionSets[i];
        set->attached = true;
        g_session->action_sets[i] = set;
    }
    g_session->action_set_count = info->countActionSets;
    g_session->action_sets_attached = true;
    return XR_SUCCESS;
}

static HuskXRTrackingSnapshot action_snapshot(void);
static uint32_t action_controller_slot(int hand, HuskXRTrackingSnapshot *snapshot);

static XrResult XRAPI_CALL glesGetCurrentInteractionProfile(XrSession session,
    XrPath topLevelUserPath, XrInteractionProfileState *state)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!state || state->type != XR_TYPE_INTERACTION_PROFILE_STATE)
        return XR_ERROR_VALIDATION_FAILURE;
    const char *user = path_text(topLevelUserPath);
    if (!user || (strcmp(user, "/user/hand/left") != 0 &&
                  strcmp(user, "/user/hand/right") != 0))
        return XR_ERROR_PATH_UNSUPPORTED;
    HuskXRTrackingSnapshot snapshot = action_snapshot();
    int hand = strstr(user, "/right") ? 1 : 0;
    uint32_t slot = action_controller_slot(hand, &snapshot);
    bool controller_available = snapshot.controllers[slot].connected != 0;
    bool hand_available = snapshot.hand_active[hand] != 0;
    if (!controller_available && !hand_available) {
        state->interactionProfile = XR_NULL_PATH;
        return XR_SUCCESS;
    }
    if (!controller_available && hand_available &&
        husk_xr_gles_hand_interaction_enabled(g_session->instance)) {
        return glesStringToPath(g_session->instance,
            "/interaction_profiles/ext/hand_interaction_ext", &state->interactionProfile);
    }
    return glesStringToPath(g_session->instance,
        "/interaction_profiles/khr/simple_controller", &state->interactionProfile);
}
static XrResult XRAPI_CALL glesEnumerateBoundSourcesForAction(XrSession session,
    const XrBoundSourcesForActionEnumerateInfo *info, uint32_t capacity,
    uint32_t *count, XrPath *sources)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_BOUND_SOURCES_FOR_ACTION_ENUMERATE_INFO || !count)
        return XR_ERROR_VALIDATION_FAILURE;
    HuskXrGlesAction *action = NULL;
    if (!valid_action(info->action, &action)) return XR_ERROR_HANDLE_INVALID;
    if (!action->set->attached) return XR_ERROR_ACTIONSET_NOT_ATTACHED;
    *count = action->binding_count;
    if (!capacity) return XR_SUCCESS;
    if (capacity < action->binding_count) return XR_ERROR_SIZE_INSUFFICIENT;
    if (action->binding_count && !sources) return XR_ERROR_VALIDATION_FAILURE;
    for (uint32_t i = 0; i < action->binding_count; ++i) sources[i] = action->bindings[i];
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesGetInputSourceLocalizedName(XrSession session,
    const XrInputSourceLocalizedNameGetInfo *info, uint32_t capacity,
    uint32_t *count, char *buffer)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_INPUT_SOURCE_LOCALIZED_NAME_GET_INFO || !count)
        return XR_ERROR_VALIDATION_FAILURE;
    const char *name = path_text(info->sourcePath);
    if (!name) return XR_ERROR_PATH_INVALID;
    uint32_t required = (uint32_t)strlen(name) + 1;
    *count = required;
    if (!capacity) return XR_SUCCESS;
    if (capacity < required) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!buffer) return XR_ERROR_VALIDATION_FAILURE;
    memcpy(buffer, name, required);
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesSyncActions(XrSession session, const XrActionsSyncInfo *info)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_ACTIONS_SYNC_INFO ||
        (info->countActiveActionSets && !info->activeActionSets))
        return XR_ERROR_VALIDATION_FAILURE;
    if (!g_session->action_sets_attached) return XR_ERROR_ACTIONSET_NOT_ATTACHED;
    for (uint32_t i = 0; i < info->countActiveActionSets; ++i) {
        HuskXrGlesActionSet *set = NULL;
        if (!valid_action_set(info->activeActionSets[i].actionSet, &set) || !set->attached)
            return XR_ERROR_ACTIONSET_NOT_ATTACHED;
    }
    g_session->actions_synced = true;
    return XR_SUCCESS;
}
static HuskXrGlesAction *action_from_get_info(XrSession session,
    const XrActionStateGetInfo *info, XrResult *result)
{
    if (!valid_session(session)) { *result = XR_ERROR_HANDLE_INVALID; return NULL; }
    if (!info || info->type != XR_TYPE_ACTION_STATE_GET_INFO) {
        *result = XR_ERROR_VALIDATION_FAILURE; return NULL;
    }
    HuskXrGlesAction *action = NULL;
    if (!valid_action(info->action, &action)) { *result = XR_ERROR_HANDLE_INVALID; return NULL; }
    if (!action->set->attached) { *result = XR_ERROR_ACTIONSET_NOT_ATTACHED; return NULL; }
    if (info->subactionPath && action->subaction_count) {
        bool found = false;
        for (uint32_t i = 0; i < action->subaction_count; ++i)
            if (action->subaction_paths[i] == info->subactionPath) found = true;
        if (!found) { *result = XR_ERROR_PATH_UNSUPPORTED; return NULL; }
    }
    if (!g_session->actions_synced) { *result = XR_ERROR_CALL_ORDER_INVALID; return NULL; }
    *result = XR_SUCCESS; return action;
}
static int action_hand_index(HuskXrGlesAction *action, XrPath subaction)
{
    const char *path = path_text(subaction);
    if (!path && action->subaction_count) path = path_text(action->subaction_paths[0]);
    if (path && strstr(path, "/right")) return 1;
    return 0;
}
static HuskXRTrackingSnapshot action_snapshot(void)
{
    HuskXRTrackingSnapshot snapshot; memset(&snapshot, 0, sizeof(snapshot));
    (void)husk_xr_tracking_copy(&snapshot); return snapshot;
}
static const char *action_binding(HuskXrGlesAction *action, int hand)
{
    HuskXRTrackingSnapshot snapshot = action_snapshot();
    uint32_t slot = (hand == 1 && snapshot.controllers[1].connected) ? 1u : 0u;
    bool controller_available = snapshot.controllers[slot].connected != 0;
    bool use_hand_profile = !controller_available && snapshot.hand_active[hand] &&
        husk_xr_gles_hand_interaction_enabled(action->set->instance);
    const char *desired_profile = use_hand_profile
        ? "/interaction_profiles/ext/hand_interaction_ext"
        : "/interaction_profiles/khr/simple_controller";
    const char *fallback = NULL;
    for (size_t i = 0; i < action->binding_count; ++i) {
        const char *path = path_text(action->bindings[i]);
        if (!path) continue;
        bool matches_hand = (hand == 0 && strstr(path, "/user/hand/left/")) ||
                            (hand == 1 && strstr(path, "/user/hand/right/"));
        if (!matches_hand) continue;
        if (!fallback) fallback = path;
        const char *profile = path_text(action->binding_profiles[i]);
        if (profile && strcmp(profile, desired_profile) == 0) return path;
    }
    return fallback;
}
static uint32_t action_controller_slot(int hand, HuskXRTrackingSnapshot *snapshot)
{
    if (hand == 1 && snapshot->controllers[1].connected) return 1;
    return 0;
}
static bool action_button_value(HuskXrGlesAction *action, int hand,
    HuskXRTrackingSnapshot *snapshot, bool *active)
{
    const char *binding = action_binding(action, hand);
    *active = false;
    if (binding && (strstr(binding, "/input/select/click") ||
                    strstr(binding, "/input/pinch_ext/value") ||
                    strstr(binding, "/input/pinch"))) {
        HuskXRHandGesture *gesture = &snapshot->gestures[hand];
        *active = gesture->valid != 0 && snapshot->hand_active[hand] != 0;
        return *active && gesture->pinch_active;
    }
    uint32_t slot = action_controller_slot(hand, snapshot);
    HuskXRControllerState *pad = &snapshot->controllers[slot];
    if (!pad->connected) return false;
    *active = true;
    if (!binding) return (pad->buttons & (1u << 0)) != 0;
    if (strstr(binding, "/a/click")) return (pad->buttons & (1u << 0)) != 0;
    if (strstr(binding, "/b/click")) return (pad->buttons & (1u << 1)) != 0;
    if (strstr(binding, "/x/click")) return (pad->buttons & (1u << 2)) != 0;
    if (strstr(binding, "/y/click")) return (pad->buttons & (1u << 3)) != 0;
    if (strstr(binding, "/squeeze/click")) return (pad->buttons & (1u << (hand ? 5 : 4))) != 0;
    if (strstr(binding, "/trigger/click")) return pad->triggers[hand ? 1 : 0] > 0.55f;
    if (strstr(binding, "/menu/click")) return (pad->buttons & (1u << 8)) != 0;
    if (strstr(binding, "/thumbstick/click")) return (pad->buttons & (1u << (hand ? 7 : 6))) != 0;
    return false;
}
static XrResult XRAPI_CALL glesGetActionStateBoolean(XrSession session,
    const XrActionStateGetInfo *info, XrActionStateBoolean *state)
{
    if (!state || state->type != XR_TYPE_ACTION_STATE_BOOLEAN) return XR_ERROR_VALIDATION_FAILURE;
    XrResult result; HuskXrGlesAction *action = action_from_get_info(session, info, &result);
    if (!action) return result;
    if (action->type != XR_ACTION_TYPE_BOOLEAN_INPUT) return XR_ERROR_ACTION_TYPE_MISMATCH;
    HuskXRTrackingSnapshot snapshot = action_snapshot();
    int hand = action_hand_index(action, info->subactionPath);
    bool active = false, value = action_button_value(action, hand, &snapshot, &active);
    state->currentState = value ? XR_TRUE : XR_FALSE;
    state->changedSinceLastSync = XR_FALSE; state->lastChangeTime = (XrTime)monotonic_ns();
    state->isActive = active ? XR_TRUE : XR_FALSE; return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesGetActionStateFloat(XrSession session,
    const XrActionStateGetInfo *info, XrActionStateFloat *state)
{
    if (!state || state->type != XR_TYPE_ACTION_STATE_FLOAT) return XR_ERROR_VALIDATION_FAILURE;
    XrResult result; HuskXrGlesAction *action = action_from_get_info(session, info, &result);
    if (!action) return result;
    if (action->type != XR_ACTION_TYPE_FLOAT_INPUT) return XR_ERROR_ACTION_TYPE_MISMATCH;
    HuskXRTrackingSnapshot snapshot = action_snapshot();
    int hand = action_hand_index(action, info->subactionPath);
    const char *binding = action_binding(action, hand);
    bool active = false; float value = 0;
    if (binding && (strstr(binding, "/input/pinch_ext/value") ||
                    strstr(binding, "/input/aim_activate_ext/value") ||
                    strstr(binding, "/input/select") ||
                    strstr(binding, "/input/pinch"))) {
        active = snapshot.gestures[hand].valid && snapshot.hand_active[hand];
        value = snapshot.gestures[hand].pinch_strength;
    } else {
        uint32_t slot = action_controller_slot(hand, &snapshot);
        HuskXRControllerState *pad = &snapshot.controllers[slot];
        active = pad->connected != 0;
        if (active) value = pad->triggers[hand ? 1 : 0];
    }
    state->currentState = value; state->changedSinceLastSync = XR_FALSE;
    state->lastChangeTime = (XrTime)monotonic_ns(); state->isActive = active ? XR_TRUE : XR_FALSE;
    return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesGetActionStateVector2f(XrSession session,
    const XrActionStateGetInfo *info, XrActionStateVector2f *state)
{
    if (!state || state->type != XR_TYPE_ACTION_STATE_VECTOR2F) return XR_ERROR_VALIDATION_FAILURE;
    XrResult result; HuskXrGlesAction *action = action_from_get_info(session, info, &result);
    if (!action) return result;
    if (action->type != XR_ACTION_TYPE_VECTOR2F_INPUT) return XR_ERROR_ACTION_TYPE_MISMATCH;
    HuskXRTrackingSnapshot snapshot = action_snapshot();
    int hand = action_hand_index(action, info->subactionPath);
    uint32_t slot = action_controller_slot(hand, &snapshot);
    HuskXRControllerState *pad = &snapshot.controllers[slot];
    const char *binding = action_binding(action, hand);
    float x = 0, y = 0;
    if (pad->connected) {
        if (binding && strstr(binding, "/right")) { x = pad->right_stick[0]; y = pad->right_stick[1]; }
        else { x = pad->left_stick[0]; y = pad->left_stick[1]; }
    }
    state->currentState = (XrVector2f){x,y};
    state->changedSinceLastSync = XR_FALSE; state->lastChangeTime = (XrTime)monotonic_ns();
    state->isActive = pad->connected ? XR_TRUE : XR_FALSE; return XR_SUCCESS;
}
static XrResult XRAPI_CALL glesGetActionStatePose(XrSession session,
    const XrActionStateGetInfo *info, XrActionStatePose *state)
{
    if (!state || state->type != XR_TYPE_ACTION_STATE_POSE) return XR_ERROR_VALIDATION_FAILURE;
    XrResult result; HuskXrGlesAction *action = action_from_get_info(session, info, &result);
    if (!action) return result;
    if (action->type != XR_ACTION_TYPE_POSE_INPUT) return XR_ERROR_ACTION_TYPE_MISMATCH;
    HuskXRTrackingSnapshot snapshot = action_snapshot();
    int hand = action_hand_index(action, info->subactionPath);
    uint32_t slot = action_controller_slot(hand, &snapshot);
    const bool controllerPose = snapshot.controllers[slot].connected && snapshot.controllers[slot].pose_valid;
    state->isActive = (controllerPose || snapshot.hand_active[hand]) ? XR_TRUE : XR_FALSE;
    return XR_SUCCESS;
}

static bool valid_session(XrSession handle)
{
    return g_session && (XrSession)g_session == handle &&
           g_session->magic == HUSK_XR_GLES_MAGIC;
}

static bool valid_swapchain(XrSwapchain handle, HuskXrGlesSwapchain **out)
{
    if (!handle) return false;
    HuskXrGlesSwapchain *sc = (HuskXrGlesSwapchain *)handle;
    if (sc->magic != HUSK_XR_GLES_SWAP_MAGIC || !sc->session ||
        !valid_session((XrSession)sc->session)) return false;
    if (out) *out = sc;
    return true;
}

static bool valid_space(XrSpace handle, HuskXrGlesSpace **out)
{
    if (!handle) return false;
    HuskXrGlesSpace *sp = (HuskXrGlesSpace *)handle;
    if (sp->magic != HUSK_XR_GLES_SPACE_MAGIC || !sp->session ||
        !valid_session((XrSession)sp->session)) return false;
    if (out) *out = sp;
    return true;
}

static XrPosef pose_multiply(const XrPosef *a, const XrPosef *b);
static XrPosef pose_inverse(const XrPosef *p);
static XrPosef space_world_pose(const HuskXrGlesSpace *space, bool *tracked);

void husk_xr_gles_set_instance_enabled(XrInstance instance, bool enabled)
{
    pthread_mutex_lock(&g_gles_lock);
    if (enabled) g_enabled_instance = instance;
    else if (g_enabled_instance == instance) g_enabled_instance = XR_NULL_HANDLE;
    pthread_mutex_unlock(&g_gles_lock);
}

bool husk_xr_gles_has_session(XrInstance instance)
{
    pthread_mutex_lock(&g_gles_lock);
    bool result = g_session && g_session->instance == instance;
    pthread_mutex_unlock(&g_gles_lock);
    return result;
}

bool husk_xr_gles_has_action_sets(XrInstance instance)
{
    for (size_t i = 0; i < g_action_set_count; ++i)
        if (g_action_sets[i] && g_action_sets[i]->instance == instance)
            return true;
    return false;
}

void husk_xr_gles_set_hand_tracking_enabled(XrInstance instance, bool enabled)
{
    pthread_mutex_lock(&g_gles_lock);
    if (enabled) g_hand_tracking_instance = instance;
    else if (g_hand_tracking_instance == instance) g_hand_tracking_instance = XR_NULL_HANDLE;
    pthread_mutex_unlock(&g_gles_lock);
}

bool husk_xr_gles_hand_tracking_enabled(XrInstance instance)
{
    pthread_mutex_lock(&g_gles_lock);
    bool enabled = instance && g_hand_tracking_instance == instance;
    pthread_mutex_unlock(&g_gles_lock);
    return enabled;
}

void husk_xr_gles_set_hand_interaction_enabled(XrInstance instance, bool enabled)
{
    pthread_mutex_lock(&g_gles_lock);
    if (enabled) g_hand_interaction_instance = instance;
    else if (g_hand_interaction_instance == instance) g_hand_interaction_instance = XR_NULL_HANDLE;
    pthread_mutex_unlock(&g_gles_lock);
}

bool husk_xr_gles_hand_interaction_enabled(XrInstance instance)
{
    pthread_mutex_lock(&g_gles_lock);
    bool enabled = instance && g_hand_interaction_instance == instance;
    pthread_mutex_unlock(&g_gles_lock);
    return enabled;
}

bool husk_xr_gles_instance_enabled(XrInstance instance)
{
    pthread_mutex_lock(&g_gles_lock);
    bool enabled = instance && g_enabled_instance == instance;
    pthread_mutex_unlock(&g_gles_lock);
    return enabled;
}

XrResult husk_xr_gles_create_session(XrInstance instance,
    const XrSessionCreateInfo *createInfo, XrSession *session)
{
    if (!createInfo || !session || createInfo->type != XR_TYPE_SESSION_CREATE_INFO)
        return XR_ERROR_VALIDATION_FAILURE;
    if (createInfo->systemId != 1) return XR_ERROR_SYSTEM_INVALID;

    pthread_mutex_lock(&g_gles_lock);
    bool enabled = g_enabled_instance == instance;
    if (!enabled) {
        pthread_mutex_unlock(&g_gles_lock);
        return XR_ERROR_EXTENSION_NOT_PRESENT;
    }
    if (g_session) {
        pthread_mutex_unlock(&g_gles_lock);
        return XR_ERROR_LIMIT_REACHED;
    }
    pthread_mutex_unlock(&g_gles_lock);

    const HuskXrGraphicsBindingOpenGLESAndroidKHR *binding = NULL;
    for (const XrBaseInStructure *node = (const XrBaseInStructure *)createInfo->next;
         node; node = node->next) {
        if (node->type == HUSK_XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR) {
            binding = (const HuskXrGraphicsBindingOpenGLESAndroidKHR *)node;
            break;
        }
    }
    if (!binding || !binding->context || !load_egl_context_query())
        return XR_ERROR_GRAPHICS_DEVICE_INVALID;
    if (G.eglGetCurrentContext() != binding->context)
        return XR_ERROR_GRAPHICS_DEVICE_INVALID;

    HuskXrGlesSession *s = calloc(1, sizeof(*s));
    if (!s) return XR_ERROR_RUNTIME_FAILURE;
    s->magic = HUSK_XR_GLES_MAGIC;
    s->instance = instance;
    s->egl_context = binding->context;
    s->state = XR_SESSION_STATE_READY;
    s->ready_event_pending = true;

    pthread_mutex_lock(&g_gles_lock);
    if (g_session) {
        pthread_mutex_unlock(&g_gles_lock);
        free(s);
        return XR_ERROR_LIMIT_REACHED;
    }
    g_session = s;
    pthread_mutex_unlock(&g_gles_lock);
    *session = (XrSession)s;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesDestroySession(XrSession session)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    HuskXrGlesSession *s = g_session;
    if (s->running || s->frame_waited || s->swapchain_count || s->space_count || s->hand_tracker_count)
        return XR_ERROR_CALL_ORDER_INVALID;
    for (size_t i = 0; i < s->action_set_count; ++i)
        s->action_sets[i]->attached = false;
    pthread_mutex_lock(&g_gles_lock);
    s->magic = 0;
    g_session = NULL;
    pthread_mutex_unlock(&g_gles_lock);
    free(s);
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesBeginSession(XrSession session,
    const XrSessionBeginInfo *beginInfo)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!beginInfo || beginInfo->type != XR_TYPE_SESSION_BEGIN_INFO)
        return XR_ERROR_VALIDATION_FAILURE;
    if (beginInfo->primaryViewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    if (g_session->running || g_session->state != XR_SESSION_STATE_READY)
        return XR_ERROR_CALL_ORDER_INVALID;
    g_session->running = true;
    g_session->state = XR_SESSION_STATE_FOCUSED;
    g_session->focus_event_pending = true;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesEndSession(XrSession session)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!g_session->running || g_session->frame_waited)
        return XR_ERROR_CALL_ORDER_INVALID;
    g_session->running = false;
    g_session->state = XR_SESSION_STATE_STOPPING;
    g_session->stopping_event_pending = true;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesRequestExitSession(XrSession session)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!g_session->running) return XR_ERROR_SESSION_NOT_RUNNING;
    g_session->state = XR_SESSION_STATE_STOPPING;
    g_session->stopping_event_pending = true;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesPollEvent(XrInstance instance, XrEventDataBuffer *buffer)
{
    if (!buffer || buffer->type != XR_TYPE_EVENT_DATA_BUFFER)
        return XR_ERROR_VALIDATION_FAILURE;
    if (!g_session || g_session->instance != instance)
        return XR_EVENT_UNAVAILABLE;

    XrSessionState next = XR_SESSION_STATE_UNKNOWN;
    bool pending = false;
    if (g_session->ready_event_pending) {
        g_session->ready_event_pending = false;
        next = XR_SESSION_STATE_READY;
        pending = true;
    } else if (g_session->focus_event_pending) {
        g_session->focus_event_pending = false;
        next = XR_SESSION_STATE_FOCUSED;
        pending = true;
    } else if (g_session->stopping_event_pending) {
        g_session->stopping_event_pending = false;
        next = XR_SESSION_STATE_STOPPING;
        pending = true;
    }
    if (!pending) return XR_EVENT_UNAVAILABLE;

    XrEventDataSessionStateChanged *event =
        (XrEventDataSessionStateChanged *)buffer;
    memset(buffer, 0, sizeof(*buffer));
    event->type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED;
    event->session = (XrSession)g_session;
    event->time = (XrTime)monotonic_ns();
    event->state = next;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesWaitFrame(XrSession session,
    const XrFrameWaitInfo *waitInfo, XrFrameState *frameState)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!waitInfo || waitInfo->type != XR_TYPE_FRAME_WAIT_INFO ||
        !frameState || frameState->type != XR_TYPE_FRAME_STATE)
        return XR_ERROR_VALIDATION_FAILURE;
    if (!g_session->running) return XR_ERROR_SESSION_NOT_RUNNING;
    if (g_session->frame_waited) return XR_ERROR_CALL_ORDER_INVALID;
    g_session->predicted_time = (XrTime)(monotonic_ns() + HUSK_XR_FRAME_PERIOD_NS);
    g_session->frame_waited = true;
    frameState->predictedDisplayTime = g_session->predicted_time;
    frameState->predictedDisplayPeriod = (XrDuration)HUSK_XR_FRAME_PERIOD_NS;
    frameState->shouldRender = XR_TRUE;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesBeginFrame(XrSession session,
    const XrFrameBeginInfo *beginInfo)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!beginInfo || beginInfo->type != XR_TYPE_FRAME_BEGIN_INFO)
        return XR_ERROR_VALIDATION_FAILURE;
    if (!g_session->running) return XR_ERROR_SESSION_NOT_RUNNING;
    if (!g_session->frame_waited || g_session->frame_begun)
        return XR_ERROR_CALL_ORDER_INVALID;
    if (!husk_xr_frame_begin((uint64_t)g_session->predicted_time, true,
                             &g_session->host_frame))
        return XR_ERROR_RUNTIME_FAILURE;
    g_session->frame_begun = true;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesLocateViews(XrSession session,
    const XrViewLocateInfo *locateInfo, XrViewState *viewState,
    uint32_t capacity, uint32_t *count, XrView *views)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!locateInfo || locateInfo->type != XR_TYPE_VIEW_LOCATE_INFO ||
        !viewState || viewState->type != XR_TYPE_VIEW_STATE || !count)
        return XR_ERROR_VALIDATION_FAILURE;
    if (locateInfo->viewConfigurationType != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
        return XR_ERROR_VIEW_CONFIGURATION_TYPE_UNSUPPORTED;
    HuskXrGlesSpace *base_space = NULL;
    if (!valid_space(locateInfo->space, &base_space) || base_space->session != g_session)
        return XR_ERROR_HANDLE_INVALID;
    if (!g_session->frame_waited || !g_session->frame_begun)
        return XR_ERROR_CALL_ORDER_INVALID;
    *count = 2;
    if (!capacity) return XR_SUCCESS;
    if (capacity < 2) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!views) return XR_ERROR_VALIDATION_FAILURE;

    HuskXRTrackingSnapshot tracking = {0};
    bool tracked = husk_xr_tracking_copy(&tracking) && tracking.head_valid;
    bool base_tracked = false;
    XrPosef base_world = space_world_pose(base_space, &base_tracked);
    XrPosef inverse_base = pose_inverse(&base_world);
    viewState->viewStateFlags = (tracked && base_tracked)
        ? (XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT |
           XR_VIEW_STATE_ORIENTATION_TRACKED_BIT | XR_VIEW_STATE_POSITION_TRACKED_BIT)
        : (XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT);

    for (uint32_t eye = 0; eye < 2; ++eye) {
        if (views[eye].type != XR_TYPE_VIEW) return XR_ERROR_VALIDATION_FAILURE;
        XrPosef eye_world = {
            {
                g_session->host_frame.eyes[eye].orientation_xyzw[0],
                g_session->host_frame.eyes[eye].orientation_xyzw[1],
                g_session->host_frame.eyes[eye].orientation_xyzw[2],
                g_session->host_frame.eyes[eye].orientation_xyzw[3]
            },
            {
                g_session->host_frame.eyes[eye].position[0],
                g_session->host_frame.eyes[eye].position[1],
                g_session->host_frame.eyes[eye].position[2]
            }
        };
        views[eye].pose = pose_multiply(&inverse_base, &eye_world);
        views[eye].fov.angleLeft = g_session->host_frame.eyes[eye].fov[0];
        views[eye].fov.angleRight = g_session->host_frame.eyes[eye].fov[1];
        views[eye].fov.angleUp = g_session->host_frame.eyes[eye].fov[2];
        views[eye].fov.angleDown = g_session->host_frame.eyes[eye].fov[3];
    }
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesEnumerateSwapchainFormats(XrSession session,
    uint32_t capacity, uint32_t *count, int64_t *formats)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    uint32_t n = (uint32_t)(sizeof(k_gles_formats) / sizeof(k_gles_formats[0]));
    *count = n;
    if (!capacity) return XR_SUCCESS;
    if (capacity < n) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!formats) return XR_ERROR_VALIDATION_FAILURE;
    memcpy(formats, k_gles_formats, sizeof(k_gles_formats));
    return XR_SUCCESS;
}

static bool valid_format(int64_t format)
{
    for (size_t i = 0; i < sizeof(k_gles_formats)/sizeof(k_gles_formats[0]); ++i)
        if (k_gles_formats[i] == format) return true;
    return false;
}

static XrResult XRAPI_CALL glesCreateSwapchain(XrSession session,
    const XrSwapchainCreateInfo *createInfo, XrSwapchain *swapchain)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!createInfo || createInfo->type != XR_TYPE_SWAPCHAIN_CREATE_INFO || !swapchain)
        return XR_ERROR_VALIDATION_FAILURE;
    if (createInfo->width == 0 || createInfo->height == 0 ||
        createInfo->width > 2048 || createInfo->height > 2048 ||
        createInfo->arraySize == 0 || createInfo->arraySize > 2 ||
        createInfo->faceCount != 1 || createInfo->mipCount == 0 ||
        createInfo->mipCount > 4 || createInfo->sampleCount != 1 ||
        !valid_format(createInfo->format))
        return XR_ERROR_SWAPCHAIN_FORMAT_UNSUPPORTED;
    if (g_session->swapchain_count >= HUSK_XR_GLES_MAX_SWAPCHAINS)
        return XR_ERROR_LIMIT_REACHED;

    HuskXrGlesSwapchain *sc = calloc(1, sizeof(*sc));
    if (!sc) return XR_ERROR_RUNTIME_FAILURE;
    sc->magic = HUSK_XR_GLES_SWAP_MAGIC;
    sc->session = g_session;
    sc->width = createInfo->width;
    sc->height = createInfo->height;
    sc->array_size = createInfo->arraySize;
    sc->mip_count = createInfo->mipCount;
    sc->sample_count = createInfo->sampleCount;
    sc->format = createInfo->format;
    sc->usage = createInfo->usageFlags;
    g_session->swapchains[g_session->swapchain_count++] = sc;
    *swapchain = (XrSwapchain)sc;
    return XR_SUCCESS;
}

static XrResult create_swapchain_images(HuskXrGlesSwapchain *sc)
{
    if (sc->images_created) return XR_SUCCESS;
    if (!load_gles() || G.eglGetCurrentContext() != sc->session->egl_context)
        return XR_ERROR_GRAPHICS_DEVICE_INVALID;

    HGLenum target = sc->array_size > 1 ? HGL_TEXTURE_2D_ARRAY : HGL_TEXTURE_2D;
    for (int i = 0; i < 8 && G.GetError() != HGL_NO_ERROR; ++i) { }
    G.GenTextures(HUSK_XR_GLES_IMAGE_COUNT, sc->images);
    for (int i = 0; i < HUSK_XR_GLES_IMAGE_COUNT; ++i) {
        G.BindTexture(target, sc->images[i]);
        if (sc->array_size > 1)
            G.TexStorage3D(target, (HGLsizei)sc->mip_count, (HGLenum)sc->format,
                           (HGLsizei)sc->width, (HGLsizei)sc->height,
                           (HGLsizei)sc->array_size);
        else
            G.TexStorage2D(target, (HGLsizei)sc->mip_count, (HGLenum)sc->format,
                           (HGLsizei)sc->width, (HGLsizei)sc->height);
        HGLint filter = (sc->format == HGL_DEPTH24_STENCIL8 ||
                         sc->format == HGL_DEPTH_COMPONENT24) ? HGL_NEAREST : HGL_LINEAR;
        G.TexParameteri(target, HGL_TEXTURE_MIN_FILTER, filter);
        G.TexParameteri(target, HGL_TEXTURE_MAG_FILTER, filter);
        G.TexParameteri(target, HGL_TEXTURE_WRAP_S, HGL_CLAMP_TO_EDGE);
        G.TexParameteri(target, HGL_TEXTURE_WRAP_T, HGL_CLAMP_TO_EDGE);
        if (G.GetError() != HGL_NO_ERROR) {
            G.DeleteTextures(HUSK_XR_GLES_IMAGE_COUNT, sc->images);
            memset(sc->images, 0, sizeof(sc->images));
            return XR_ERROR_RUNTIME_FAILURE;
        }
    }
    sc->images_created = true;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesEnumerateSwapchainImages(XrSwapchain swapchain,
    uint32_t capacity, uint32_t *count, XrSwapchainImageBaseHeader *images)
{
    HuskXrGlesSwapchain *sc = NULL;
    if (!valid_swapchain(swapchain, &sc)) return XR_ERROR_HANDLE_INVALID;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    *count = HUSK_XR_GLES_IMAGE_COUNT;
    if (!capacity) return XR_SUCCESS;
    if (capacity < HUSK_XR_GLES_IMAGE_COUNT) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!images) return XR_ERROR_VALIDATION_FAILURE;
    XrResult result = create_swapchain_images(sc);
    if (result != XR_SUCCESS) return result;
    HuskXrSwapchainImageOpenGLESKHR *out = (HuskXrSwapchainImageOpenGLESKHR *)images;
    for (uint32_t i = 0; i < HUSK_XR_GLES_IMAGE_COUNT; ++i) {
        if (out[i].type != HUSK_XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR)
            return XR_ERROR_VALIDATION_FAILURE;
        out[i].image = sc->images[i];
    }
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesDestroySwapchain(XrSwapchain swapchain)
{
    HuskXrGlesSwapchain *sc = NULL;
    if (!valid_swapchain(swapchain, &sc)) return XR_ERROR_HANDLE_INVALID;
    if (sc->acquired) return XR_ERROR_CALL_ORDER_INVALID;
    if (sc->images_created && load_gles() &&
        G.eglGetCurrentContext() == sc->session->egl_context)
        G.DeleteTextures(HUSK_XR_GLES_IMAGE_COUNT, sc->images);
    for (size_t i = 0; i < g_session->swapchain_count; ++i) {
        if (g_session->swapchains[i] == sc) {
            for (size_t j = i + 1; j < g_session->swapchain_count; ++j)
                g_session->swapchains[j - 1] = g_session->swapchains[j];
            g_session->swapchains[--g_session->swapchain_count] = NULL;
            break;
        }
    }
    sc->magic = 0;
    free(sc);
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesAcquireSwapchainImage(XrSwapchain swapchain,
    const XrSwapchainImageAcquireInfo *info, uint32_t *index)
{
    (void)info;
    HuskXrGlesSwapchain *sc = NULL;
    if (!valid_swapchain(swapchain, &sc)) return XR_ERROR_HANDLE_INVALID;
    if (!index) return XR_ERROR_VALIDATION_FAILURE;
    if (!g_session->running) return XR_ERROR_SESSION_NOT_RUNNING;
    if (!sc->images_created) return XR_ERROR_CALL_ORDER_INVALID;
    if (sc->acquired) return XR_ERROR_CALL_ORDER_INVALID;
    sc->acquired_image = sc->next_image;
    sc->next_image = (sc->next_image + 1) % HUSK_XR_GLES_IMAGE_COUNT;
    sc->acquired = true;
    *index = sc->acquired_image;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesWaitSwapchainImage(XrSwapchain swapchain,
    const XrSwapchainImageWaitInfo *info)
{
    (void)info;
    HuskXrGlesSwapchain *sc = NULL;
    if (!valid_swapchain(swapchain, &sc)) return XR_ERROR_HANDLE_INVALID;
    if (!sc->acquired) return XR_ERROR_CALL_ORDER_INVALID;
    sc->waited = true;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesReleaseSwapchainImage(XrSwapchain swapchain,
    const XrSwapchainImageReleaseInfo *info)
{
    (void)info;
    HuskXrGlesSwapchain *sc = NULL;
    if (!valid_swapchain(swapchain, &sc)) return XR_ERROR_HANDLE_INVALID;
    if (!sc->acquired || !sc->waited) return XR_ERROR_CALL_ORDER_INVALID;
    sc->released_image = sc->acquired_image;
    sc->has_released = true;
    sc->acquired = false;
    sc->waited = false;
    return XR_SUCCESS;
}

static HGLuint g_compositor_program, g_compositor_array_program;
static HGLint g_compositor_rect, g_compositor_texture;
static HGLint g_compositor_array_rect, g_compositor_array_texture, g_compositor_layer;
static bool g_compositor_ready;

static bool build_compositor(void)
{
    if (g_compositor_ready) return true;
    if (!load_gles()) return false;
    static const char *vs =
        "#version 300 es\n"
        "out vec2 vUv; uniform vec4 uRect;\n"
        "void main(){ vec2 p=vec2(float(gl_VertexID&1),float((gl_VertexID>>1)&1));"
        "vUv=uRect.xy+p*uRect.zw; gl_Position=vec4(p*2.0-1.0,0.0,1.0); }\n";
    static const char *fs =
        "#version 300 es\nprecision highp float; in vec2 vUv; out vec4 o;"
        "uniform sampler2D uTex; void main(){ o=texture(uTex,vUv); }\n";
    static const char *fs_array =
        "#version 300 es\nprecision highp float; precision highp sampler2DArray;"
        "in vec2 vUv; out vec4 o; uniform sampler2DArray uTex; uniform float uLayer;"
        "void main(){ o=texture(uTex,vec3(vUv,uLayer)); }\n";

    HGLuint v = G.CreateShader(HGL_VERTEX_SHADER);
    HGLuint f = G.CreateShader(HGL_FRAGMENT_SHADER);
    HGLuint fa = G.CreateShader(HGL_FRAGMENT_SHADER);
    if (!v || !f || !fa) return false;
    G.ShaderSource(v, 1, &vs, NULL);
    G.ShaderSource(f, 1, &fs, NULL);
    G.ShaderSource(fa, 1, &fs_array, NULL);
    G.CompileShader(v); G.CompileShader(f); G.CompileShader(fa);
    HGLint ok = 0;
    G.GetShaderiv(v, HGL_COMPILE_STATUS, &ok); if (!ok) return false;
    G.GetShaderiv(f, HGL_COMPILE_STATUS, &ok); if (!ok) return false;
    G.GetShaderiv(fa, HGL_COMPILE_STATUS, &ok); if (!ok) return false;

    g_compositor_program = G.CreateProgram();
    G.AttachShader(g_compositor_program, v); G.AttachShader(g_compositor_program, f);
    G.LinkProgram(g_compositor_program);
    G.GetProgramiv(g_compositor_program, HGL_LINK_STATUS, &ok);
    if (!ok) return false;
    g_compositor_rect = G.GetUniformLocation(g_compositor_program, "uRect");
    g_compositor_texture = G.GetUniformLocation(g_compositor_program, "uTex");

    g_compositor_array_program = G.CreateProgram();
    G.AttachShader(g_compositor_array_program, v); G.AttachShader(g_compositor_array_program, fa);
    G.LinkProgram(g_compositor_array_program);
    G.GetProgramiv(g_compositor_array_program, HGL_LINK_STATUS, &ok);
    if (!ok) return false;
    g_compositor_array_rect = G.GetUniformLocation(g_compositor_array_program, "uRect");
    g_compositor_array_texture = G.GetUniformLocation(g_compositor_array_program, "uTex");
    g_compositor_layer = G.GetUniformLocation(g_compositor_array_program, "uLayer");

    G.DeleteShader(v); G.DeleteShader(f); G.DeleteShader(fa);
    g_compositor_ready = true;
    return true;
}

typedef struct {
    HGLint program, active_texture, texture_2d, texture_array;
    HGLint framebuffer, vertex_array, viewport[4];
    HGLboolean color_mask[4], enabled[5];
} HuskGlesSavedState;

static const HGLenum k_gl_caps[5] = {
    HGL_DEPTH_TEST, HGL_CULL_FACE, HGL_BLEND, HGL_SCISSOR_TEST, HGL_STENCIL_TEST
};

static bool composite_projection(const XrCompositionLayerProjection *projection)
{
    if (!projection || !projection->views || projection->viewCount < 2 || !load_gles() ||
        G.eglGetCurrentContext() != g_session->egl_context || !build_compositor())
        return false;

    HuskGlesSavedState st = {0};
    G.GetIntegerv(HGL_CURRENT_PROGRAM, &st.program);
    G.GetIntegerv(HGL_ACTIVE_TEXTURE, &st.active_texture);
    G.GetIntegerv(HGL_FRAMEBUFFER_BINDING, &st.framebuffer);
    G.GetIntegerv(HGL_VERTEX_ARRAY_BINDING, &st.vertex_array);
    G.GetIntegerv(HGL_VIEWPORT, st.viewport);
    G.GetBooleanv(HGL_COLOR_WRITEMASK, st.color_mask);
    G.ActiveTexture(HGL_TEXTURE0);
    G.GetIntegerv(HGL_TEXTURE_BINDING_2D, &st.texture_2d);
    G.GetIntegerv(HGL_TEXTURE_BINDING_2D_ARRAY, &st.texture_array);
    for (int i = 0; i < 5; ++i) {
        st.enabled[i] = G.IsEnabled(k_gl_caps[i]);
        G.Disable(k_gl_caps[i]);
    }

    G.BindFramebuffer(HGL_FRAMEBUFFER, 0);
    G.BindVertexArray(0);
    G.ColorMask(1, 1, 1, 1);
    bool drawn = true;
    for (uint32_t eye = 0; eye < 2; ++eye) {
        const XrCompositionLayerProjectionView *view = &projection->views[eye];
        HuskXrGlesSwapchain *sc = NULL;
        if (!valid_swapchain(view->subImage.swapchain, &sc) ||
            !sc->images_created || !sc->has_released ||
            view->subImage.imageArrayIndex >= sc->array_size) {
            drawn = false;
            break;
        }
        bool array = sc->array_size > 1;
        HGLenum target = array ? HGL_TEXTURE_2D_ARRAY : HGL_TEXTURE_2D;
        HGLuint program = array ? g_compositor_array_program : g_compositor_program;
        HGLint rect_location = array ? g_compositor_array_rect : g_compositor_rect;
        HGLint texture_location = array ? g_compositor_array_texture : g_compositor_texture;
        G.UseProgram(program);
        G.BindTexture(target, sc->images[sc->released_image]);
        G.Uniform1i(texture_location, 0);
        if (array) G.Uniform1f(g_compositor_layer, (float)view->subImage.imageArrayIndex);

        const XrRect2Di *rect = &view->subImage.imageRect;
        float x = (float)rect->offset.x / (float)sc->width;
        float y = (float)rect->offset.y / (float)sc->height;
        float w = rect->extent.width ? (float)rect->extent.width / (float)sc->width : 1.0f;
        float h = rect->extent.height ? (float)rect->extent.height / (float)sc->height : 1.0f;
        G.Uniform4f(rect_location, x, y, w, h);
        G.Viewport(st.viewport[0] + (eye == 0 ? 0 : st.viewport[2] / 2),
                   st.viewport[1], st.viewport[2] / 2, st.viewport[3]);
        G.DrawArrays(HGL_TRIANGLE_STRIP, 0, 4);
    }

    G.Viewport(st.viewport[0], st.viewport[1], st.viewport[2], st.viewport[3]);
    G.ColorMask(st.color_mask[0], st.color_mask[1], st.color_mask[2], st.color_mask[3]);
    for (int i = 0; i < 5; ++i) if (st.enabled[i]) G.Enable(k_gl_caps[i]);
    G.BindTexture(HGL_TEXTURE_2D, (HGLuint)st.texture_2d);
    G.BindTexture(HGL_TEXTURE_2D_ARRAY, (HGLuint)st.texture_array);
    G.ActiveTexture((HGLenum)st.active_texture);
    G.UseProgram((HGLuint)st.program);
    G.BindVertexArray((HGLuint)st.vertex_array);
    G.BindFramebuffer(HGL_FRAMEBUFFER, (HGLuint)st.framebuffer);
    return drawn;
}

static XrResult XRAPI_CALL glesEndFrame(XrSession session,
    const XrFrameEndInfo *endInfo)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!endInfo || endInfo->type != XR_TYPE_FRAME_END_INFO ||
        (endInfo->layerCount && !endInfo->layers))
        return XR_ERROR_VALIDATION_FAILURE;
    if (!g_session->running) return XR_ERROR_SESSION_NOT_RUNNING;
    if (!g_session->frame_begun || !g_session->frame_waited)
        return XR_ERROR_CALL_ORDER_INVALID;

    bool submitted = false;
    for (uint32_t i = 0; i < endInfo->layerCount; ++i) {
        const XrCompositionLayerBaseHeader *base = endInfo->layers[i];
        if (!base || base->type != XR_TYPE_COMPOSITION_LAYER_PROJECTION) continue;
        submitted = composite_projection((const XrCompositionLayerProjection *)base);
        break;
    }
    (void)husk_xr_frame_end(g_session->host_frame.frame_index, submitted);
    g_session->frame_begun = false;
    g_session->frame_waited = false;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesEnumerateReferenceSpaces(XrSession session,
    uint32_t capacity, uint32_t *count, XrReferenceSpaceType *spaces)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    *count = 2;
    if (!capacity) return XR_SUCCESS;
    if (capacity < 2) return XR_ERROR_SIZE_INSUFFICIENT;
    if (!spaces) return XR_ERROR_VALIDATION_FAILURE;
    spaces[0] = XR_REFERENCE_SPACE_TYPE_VIEW;
    spaces[1] = XR_REFERENCE_SPACE_TYPE_LOCAL;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesCreateActionSpace(XrSession session,
    const XrActionSpaceCreateInfo *info, XrSpace *space)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!info || info->type != XR_TYPE_ACTION_SPACE_CREATE_INFO || !space)
        return XR_ERROR_VALIDATION_FAILURE;
    HuskXrGlesAction *action = NULL;
    if (!valid_action(info->action, &action)) return XR_ERROR_HANDLE_INVALID;
    if (action->type != XR_ACTION_TYPE_POSE_INPUT) return XR_ERROR_ACTION_TYPE_MISMATCH;
    if (!action->set->attached || !g_session->action_sets_attached)
        return XR_ERROR_ACTIONSET_NOT_ATTACHED;
    if (info->subactionPath && action->subaction_count) {
        bool found = false;
        for (uint32_t i = 0; i < action->subaction_count; ++i)
            if (action->subaction_paths[i] == info->subactionPath) found = true;
        if (!found) return XR_ERROR_PATH_UNSUPPORTED;
    }
    if (g_session->space_count >= HUSK_XR_GLES_MAX_SPACES) return XR_ERROR_LIMIT_REACHED;
    HuskXrGlesSpace *sp = calloc(1, sizeof(*sp));
    if (!sp) return XR_ERROR_OUT_OF_MEMORY;
    sp->magic = HUSK_XR_GLES_SPACE_MAGIC;
    sp->session = g_session;
    sp->type = XR_REFERENCE_SPACE_TYPE_LOCAL;
    sp->offset = info->poseInActionSpace;
    sp->action = action;
    sp->action_subaction_path = info->subactionPath;
    g_session->spaces[g_session->space_count++] = sp;
    *space = (XrSpace)sp;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesCreateReferenceSpace(XrSession session,
    const XrReferenceSpaceCreateInfo *createInfo, XrSpace *space)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!createInfo || createInfo->type != XR_TYPE_REFERENCE_SPACE_CREATE_INFO || !space)
        return XR_ERROR_VALIDATION_FAILURE;
    if (createInfo->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_VIEW &&
        createInfo->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_LOCAL)
        return XR_ERROR_REFERENCE_SPACE_UNSUPPORTED;
    if (g_session->space_count >= HUSK_XR_GLES_MAX_SPACES) return XR_ERROR_LIMIT_REACHED;
    HuskXrGlesSpace *sp = calloc(1, sizeof(*sp));
    if (!sp) return XR_ERROR_RUNTIME_FAILURE;
    sp->magic = HUSK_XR_GLES_SPACE_MAGIC;
    sp->session = g_session;
    sp->type = createInfo->referenceSpaceType;
    sp->offset = createInfo->poseInReferenceSpace;
    g_session->spaces[g_session->space_count++] = sp;
    *space = (XrSpace)sp;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesDestroySpace(XrSpace space)
{
    HuskXrGlesSpace *sp = NULL;
    if (!valid_space(space, &sp)) return XR_ERROR_HANDLE_INVALID;
    for (size_t i = 0; i < g_session->space_count; ++i) {
        if (g_session->spaces[i] == sp) {
            for (size_t j = i + 1; j < g_session->space_count; ++j)
                g_session->spaces[j - 1] = g_session->spaces[j];
            g_session->spaces[--g_session->space_count] = NULL;
            break;
        }
    }
    sp->magic = 0;
    free(sp);
    return XR_SUCCESS;
}

static void quat_multiply(const XrQuaternionf *a, const XrQuaternionf *b, XrQuaternionf *o)
{
    o->x = a->w*b->x + a->x*b->w + a->y*b->z - a->z*b->y;
    o->y = a->w*b->y - a->x*b->z + a->y*b->w + a->z*b->x;
    o->z = a->w*b->z + a->x*b->y - a->y*b->x + a->z*b->w;
    o->w = a->w*b->w - a->x*b->x - a->y*b->y - a->z*b->z;
}

static XrVector3f rotate_vector(const XrQuaternionf *q, XrVector3f v)
{
    XrVector3f t = {
        2.0f*(q->y*v.z - q->z*v.y),
        2.0f*(q->z*v.x - q->x*v.z),
        2.0f*(q->x*v.y - q->y*v.x)
    };
    XrVector3f out = {
        v.x + q->w*t.x + (q->y*t.z - q->z*t.y),
        v.y + q->w*t.y + (q->z*t.x - q->x*t.z),
        v.z + q->w*t.z + (q->x*t.y - q->y*t.x)
    };
    return out;
}

static XrPosef pose_multiply(const XrPosef *a, const XrPosef *b)
{
    XrPosef out;
    quat_multiply(&a->orientation, &b->orientation, &out.orientation);
    XrVector3f p = rotate_vector(&a->orientation, b->position);
    out.position.x = a->position.x + p.x;
    out.position.y = a->position.y + p.y;
    out.position.z = a->position.z + p.z;
    return out;
}

static XrPosef pose_inverse(const XrPosef *p)
{
    XrPosef out;
    out.orientation = (XrQuaternionf){ -p->orientation.x, -p->orientation.y,
                                      -p->orientation.z, p->orientation.w };
    XrVector3f neg = { -p->position.x, -p->position.y, -p->position.z };
    out.position = rotate_vector(&out.orientation, neg);
    return out;
}

static XrPosef space_world_pose(const HuskXrGlesSpace *space, bool *tracked)
{
    XrPosef base = { { 0, 0, 0, 1 }, { 0, 0, 0 } };
    if (space->action) {
        HuskXRTrackingSnapshot snapshot = action_snapshot();
        int hand = action_hand_index(space->action, space->action_subaction_path);
        uint32_t slot = action_controller_slot(hand, &snapshot);
        const HuskXRControllerState *controller = &snapshot.controllers[slot];
        const HuskXRJoint *palm = &snapshot.hands[hand][HUSK_XR_HAND_JOINT_PALM];
        if (controller->connected && controller->pose_valid) {
            base.position = (XrVector3f){controller->position[0], controller->position[1], controller->position[2]};
            base.orientation = (XrQuaternionf){controller->orientation_xyzw[0], controller->orientation_xyzw[1], controller->orientation_xyzw[2], controller->orientation_xyzw[3]};
            if (tracked) *tracked = true;
        } else if (snapshot.hand_active[hand] && palm->valid) {
            base.position = (XrVector3f){palm->x, palm->y, palm->z};
            if (tracked) *tracked = true;
        } else if (tracked) *tracked = false;
        return pose_multiply(&base, &space->offset);
    }
    if (space->type == XR_REFERENCE_SPACE_TYPE_VIEW) {
        HuskXRTrackingSnapshot snapshot = {0};
        if (husk_xr_tracking_copy(&snapshot) && snapshot.head_valid) {
            base.orientation = (XrQuaternionf){
                snapshot.head_orientation_xyzw[0], snapshot.head_orientation_xyzw[1],
                snapshot.head_orientation_xyzw[2], snapshot.head_orientation_xyzw[3]
            };
            base.position = (XrVector3f){
                snapshot.head_position[0], snapshot.head_position[1], snapshot.head_position[2]
            };
            if (tracked) *tracked = true;
        } else if (tracked) *tracked = false;
    } else if (tracked) {
        *tracked = true;
    }
    return pose_multiply(&base, &space->offset);
}

static XrResult XRAPI_CALL glesLocateSpace(XrSpace space, XrSpace baseSpace,
    XrTime time, XrSpaceLocation *location)
{
    (void)time;
    HuskXrGlesSpace *target = NULL, *base = NULL;
    if (!valid_space(space, &target) || !valid_space(baseSpace, &base))
        return XR_ERROR_HANDLE_INVALID;
    if (target->session != base->session) return XR_ERROR_HANDLE_INVALID;
    if (!location || location->type != XR_TYPE_SPACE_LOCATION)
        return XR_ERROR_VALIDATION_FAILURE;
    bool targetTracked = false, baseTracked = false;
    XrPosef targetWorld = space_world_pose(target, &targetTracked);
    XrPosef baseWorld = space_world_pose(base, &baseTracked);
    XrPosef inverse = pose_inverse(&baseWorld);
    location->pose = pose_multiply(&inverse, &targetWorld);
    location->locationFlags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
                              XR_SPACE_LOCATION_POSITION_VALID_BIT;
    if (targetTracked && baseTracked)
        location->locationFlags |= XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT |
                                   XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
    return XR_SUCCESS;
}


static bool valid_hand_tracker(XrHandTrackerEXT handle, HuskXrGlesHandTracker **out)
{
    if (!handle) return false;
    HuskXrGlesHandTracker *tracker = (HuskXrGlesHandTracker *)handle;
    if (tracker->magic != HUSK_XR_GLES_HAND_MAGIC || !tracker->session ||
        !valid_session((XrSession)tracker->session)) return false;
    if (out) *out = tracker;
    return true;
}

static XrResult XRAPI_CALL glesCreateHandTrackerEXT(
    XrSession session, const XrHandTrackerCreateInfoEXT *createInfo,
    XrHandTrackerEXT *handTracker)
{
    if (!valid_session(session)) return XR_ERROR_HANDLE_INVALID;
    if (!husk_xr_gles_hand_tracking_enabled(g_session->instance))
        return XR_ERROR_EXTENSION_NOT_PRESENT;
    if (!createInfo || createInfo->type != XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT ||
        !handTracker) return XR_ERROR_VALIDATION_FAILURE;
    if (createInfo->hand != XR_HAND_LEFT_EXT && createInfo->hand != XR_HAND_RIGHT_EXT)
        return XR_ERROR_VALIDATION_FAILURE;
    if (createInfo->handJointSet != XR_HAND_JOINT_SET_DEFAULT_EXT)
        return XR_ERROR_FEATURE_UNSUPPORTED;
    if (g_session->hand_tracker_count >= HUSK_XR_GLES_MAX_HAND_TRACKERS)
        return XR_ERROR_LIMIT_REACHED;
    for (size_t i = 0; i < g_session->hand_tracker_count; ++i)
        if (g_session->hand_trackers[i]->hand == createInfo->hand)
            return XR_ERROR_LIMIT_REACHED;
    HuskXrGlesHandTracker *tracker = calloc(1, sizeof(*tracker));
    if (!tracker) return XR_ERROR_OUT_OF_MEMORY;
    tracker->magic = HUSK_XR_GLES_HAND_MAGIC;
    tracker->session = g_session;
    tracker->hand = createInfo->hand;
    g_session->hand_trackers[g_session->hand_tracker_count++] = tracker;
    *handTracker = (XrHandTrackerEXT)tracker;
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesDestroyHandTrackerEXT(XrHandTrackerEXT handTracker)
{
    HuskXrGlesHandTracker *tracker = NULL;
    if (!valid_hand_tracker(handTracker, &tracker)) return XR_ERROR_HANDLE_INVALID;
    for (size_t i = 0; i < tracker->session->hand_tracker_count; ++i) {
        if (tracker->session->hand_trackers[i] == tracker) {
            for (size_t j = i + 1; j < tracker->session->hand_tracker_count; ++j)
                tracker->session->hand_trackers[j - 1] = tracker->session->hand_trackers[j];
            tracker->session->hand_trackers[--tracker->session->hand_tracker_count] = NULL;
            break;
        }
    }
    tracker->magic = 0;
    free(tracker);
    return XR_SUCCESS;
}

/* Approximate joint frame: local +Y follows the outgoing bone.
 * Vision has no metric 3D joint rotations; roll about the bone remains ambiguous. */
static XrQuaternionf joint_direction_orientation(XrVector3f from, XrVector3f to)
{
    float x=to.x-from.x, y=to.y-from.y, z=to.z-from.z;
    float length=sqrtf(x*x+y*y+z*z);
    if(length<1.0e-5f)return (XrQuaternionf){0,0,0,1};
    x/=length;y/=length;z/=length;
    /* shortest-arc quaternion rotating local +Y onto the bone direction */
    float qx=z, qy=0.0f, qz=-x, qw=1.0f+y;
    float qlen=sqrtf(qx*qx+qy*qy+qz*qz+qw*qw);
    if(qlen<1.0e-5f)return (XrQuaternionf){1,0,0,0};
    return (XrQuaternionf){qx/qlen,qy/qlen,qz/qlen,qw/qlen};
}

static uint32_t joint_child_index(uint32_t joint)
{
    if(joint==XR_HAND_JOINT_WRIST_EXT)return XR_HAND_JOINT_PALM_EXT;
    if(joint==XR_HAND_JOINT_PALM_EXT)return XR_HAND_JOINT_INDEX_METACARPAL_EXT;
    if(joint>=XR_HAND_JOINT_THUMB_METACARPAL_EXT &&
       joint<XR_HAND_JOINT_THUMB_TIP_EXT)return joint+1;
    if(joint>=XR_HAND_JOINT_INDEX_METACARPAL_EXT &&
       joint<XR_HAND_JOINT_INDEX_TIP_EXT)return joint+1;
    if(joint>=XR_HAND_JOINT_MIDDLE_METACARPAL_EXT &&
       joint<XR_HAND_JOINT_MIDDLE_TIP_EXT)return joint+1;
    if(joint>=XR_HAND_JOINT_RING_METACARPAL_EXT &&
       joint<XR_HAND_JOINT_RING_TIP_EXT)return joint+1;
    if(joint>=XR_HAND_JOINT_LITTLE_METACARPAL_EXT &&
       joint<XR_HAND_JOINT_LITTLE_TIP_EXT)return joint+1;
    return joint;
}

static XrResult XRAPI_CALL glesLocateHandJointsEXT(
    XrHandTrackerEXT handTracker, const XrHandJointsLocateInfoEXT *locateInfo,
    XrHandJointLocationsEXT *locations)
{
    HuskXrGlesHandTracker *tracker = NULL;
    if (!valid_hand_tracker(handTracker, &tracker)) return XR_ERROR_HANDLE_INVALID;
    if (!locateInfo || locateInfo->type != XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT ||
        !locations || locations->type != XR_TYPE_HAND_JOINT_LOCATIONS_EXT ||
        locations->jointCount != XR_HAND_JOINT_COUNT_EXT || !locations->jointLocations)
        return XR_ERROR_VALIDATION_FAILURE;
    HuskXrGlesSpace *base = NULL;
    if (!valid_space(locateInfo->baseSpace, &base) || base->session != tracker->session)
        return XR_ERROR_HANDLE_INVALID;

    HuskXRTrackingSnapshot snapshot = {0};
    const int hand_index = tracker->hand == XR_HAND_LEFT_EXT ? 0 : 1;
    const bool active = husk_xr_tracking_copy(&snapshot) &&
                        snapshot.hand_active[hand_index] != 0;
    locations->isActive = active ? XR_TRUE : XR_FALSE;
    bool baseTracked = false;
    XrPosef baseWorld = space_world_pose(base, &baseTracked);
    XrPosef inverseBase = pose_inverse(&baseWorld);
    for (uint32_t i = 0; i < XR_HAND_JOINT_COUNT_EXT; ++i) {
        XrHandJointLocationEXT *out = &locations->jointLocations[i];
        memset(out, 0, sizeof(*out));
        out->pose.orientation.w = 1.0f;
        out->radius = (i == XR_HAND_JOINT_PALM_EXT || i == XR_HAND_JOINT_WRIST_EXT)
            ? 0.018f : 0.007f;
        const HuskXRJoint *joint = &snapshot.hands[hand_index][i];
        if (!active || !joint->valid) continue;
        XrPosef world = {
            { 0.0f, 0.0f, 0.0f, 1.0f },
            { joint->x, joint->y, joint->z }
        };
        uint32_t childIndex=joint_child_index(i);
        const HuskXRJoint *child=&snapshot.hands[hand_index][childIndex];
        bool orientationValid=false;
        if(childIndex!=i && child->valid){
            world.orientation=joint_direction_orientation(world.position,
                (XrVector3f){child->x,child->y,child->z});
            orientationValid=true;
        }else if(i>0 && snapshot.hands[hand_index][i-1].valid){
            const HuskXRJoint *parent=&snapshot.hands[hand_index][i-1];
            world.orientation=joint_direction_orientation(
                (XrVector3f){parent->x,parent->y,parent->z},world.position);
            orientationValid=true;
        }
        XrPosef relative = pose_multiply(&inverseBase, &world);
        out->pose.position = relative.position;
        out->pose.orientation = relative.orientation;
        /* Position and bone-axis orientation are estimates from Vision's
         * projected landmarks; rotation around the bone axis is unobservable. */
        out->locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT;
        if(orientationValid)
            out->locationFlags |= XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (baseTracked) {
            out->locationFlags |= XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
            if(orientationValid)
                out->locationFlags |= XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        }
    }
    return XR_SUCCESS;
}

static XrResult XRAPI_CALL glesGetOpenGLESGraphicsRequirementsKHR(
    XrInstance instance, XrSystemId systemId,
    HuskXrGraphicsRequirementsOpenGLESKHR *requirements)
{
    if (!husk_xr_gles_instance_enabled(instance)) return XR_ERROR_HANDLE_INVALID;
    if (!requirements ||
        requirements->type != HUSK_XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR)
        return XR_ERROR_VALIDATION_FAILURE;
    if (systemId != 1) return XR_ERROR_SYSTEM_INVALID;
    requirements->minApiVersionSupported = XR_MAKE_VERSION(3, 0, 0);
    requirements->maxApiVersionSupported = XR_MAKE_VERSION(3, 2, 0);
    return XR_SUCCESS;
}

PFN_xrVoidFunction husk_xr_gles_get_proc(const char *name)
{
    if (!name) return NULL;
#define HUSK_GLES_PROC(n, f) if (strcmp(name, n) == 0) return (PFN_xrVoidFunction)(f)
    HUSK_GLES_PROC("xrDestroySession", glesDestroySession);
    HUSK_GLES_PROC("xrBeginSession", glesBeginSession);
    HUSK_GLES_PROC("xrEndSession", glesEndSession);
    HUSK_GLES_PROC("xrRequestExitSession", glesRequestExitSession);
    HUSK_GLES_PROC("xrPollEvent", glesPollEvent);
    HUSK_GLES_PROC("xrWaitFrame", glesWaitFrame);
    HUSK_GLES_PROC("xrBeginFrame", glesBeginFrame);
    HUSK_GLES_PROC("xrEndFrame", glesEndFrame);
    HUSK_GLES_PROC("xrLocateViews", glesLocateViews);
    HUSK_GLES_PROC("xrEnumerateSwapchainFormats", glesEnumerateSwapchainFormats);
    HUSK_GLES_PROC("xrCreateSwapchain", glesCreateSwapchain);
    HUSK_GLES_PROC("xrDestroySwapchain", glesDestroySwapchain);
    HUSK_GLES_PROC("xrEnumerateSwapchainImages", glesEnumerateSwapchainImages);
    HUSK_GLES_PROC("xrAcquireSwapchainImage", glesAcquireSwapchainImage);
    HUSK_GLES_PROC("xrWaitSwapchainImage", glesWaitSwapchainImage);
    HUSK_GLES_PROC("xrReleaseSwapchainImage", glesReleaseSwapchainImage);
    HUSK_GLES_PROC("xrEnumerateReferenceSpaces", glesEnumerateReferenceSpaces);
    HUSK_GLES_PROC("xrCreateReferenceSpace", glesCreateReferenceSpace);
    HUSK_GLES_PROC("xrCreateActionSpace", glesCreateActionSpace);
    HUSK_GLES_PROC("xrDestroySpace", glesDestroySpace);
    HUSK_GLES_PROC("xrLocateSpace", glesLocateSpace);
    HUSK_GLES_PROC("xrGetOpenGLESGraphicsRequirementsKHR", glesGetOpenGLESGraphicsRequirementsKHR);
    HUSK_GLES_PROC("xrStringToPath", glesStringToPath);
    HUSK_GLES_PROC("xrPathToString", glesPathToString);
    HUSK_GLES_PROC("xrCreateActionSet", glesCreateActionSet);
    HUSK_GLES_PROC("xrDestroyActionSet", glesDestroyActionSet);
    HUSK_GLES_PROC("xrCreateAction", glesCreateAction);
    HUSK_GLES_PROC("xrDestroyAction", glesDestroyAction);
    HUSK_GLES_PROC("xrSuggestInteractionProfileBindings", glesSuggestInteractionProfileBindings);
    HUSK_GLES_PROC("xrAttachSessionActionSets", glesAttachSessionActionSets);
    HUSK_GLES_PROC("xrSyncActions", glesSyncActions);
    HUSK_GLES_PROC("xrGetCurrentInteractionProfile", glesGetCurrentInteractionProfile);
    HUSK_GLES_PROC("xrEnumerateBoundSourcesForAction", glesEnumerateBoundSourcesForAction);
    HUSK_GLES_PROC("xrGetInputSourceLocalizedName", glesGetInputSourceLocalizedName);
    HUSK_GLES_PROC("xrGetActionStateBoolean", glesGetActionStateBoolean);
    HUSK_GLES_PROC("xrGetActionStateFloat", glesGetActionStateFloat);
    HUSK_GLES_PROC("xrGetActionStateVector2f", glesGetActionStateVector2f);
    HUSK_GLES_PROC("xrGetActionStatePose", glesGetActionStatePose);
    HUSK_GLES_PROC("xrCreateHandTrackerEXT", glesCreateHandTrackerEXT);
    HUSK_GLES_PROC("xrDestroyHandTrackerEXT", glesDestroyHandTrackerEXT);
    HUSK_GLES_PROC("xrLocateHandJointsEXT", glesLocateHandJointsEXT);
#undef HUSK_GLES_PROC
    return NULL;
}
