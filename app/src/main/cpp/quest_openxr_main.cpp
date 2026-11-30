#include "math3d.h"
#include "character_skin.h"
#include "customs_map.h"
#include "battle_gameplay.h"
#include "cyberpunk_visual_preset.h"
#include "asset_catalog.h"
#include "gltf_loader.h"
#include "gles3_renderer.h"

#if defined(__ANDROID__)
#include <android/log.h>
#include <android/asset_manager.h>
#include <android/native_activity.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <jni.h>

#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <ctime>
#include <cstring>
#include <deque>
#include <cctype>
#include <mutex>
#include <string>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "RebelCitizensVR", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "RebelCitizensVR", __VA_ARGS__)

namespace misfits {

struct SwapchainBuffer {
    XrSwapchain handle = XR_NULL_HANDLE;
    int32_t width = 0;
    int32_t height = 0;
    std::vector<XrSwapchainImageOpenGLESKHR> images;
};

struct VisualBounds {
    Vec3 min{0.0f, 0.0f, 0.0f};
    Vec3 max{0.0f, 0.0f, 0.0f};
    bool valid = false;
};

struct QuestVrApp {
    android_app* app = nullptr;
    bool resumed = false;
    bool windowReady = false;

    EGLDisplay eglDisplay = EGL_NO_DISPLAY;
    EGLConfig eglConfig = nullptr;
    EGLContext eglContext = EGL_NO_CONTEXT;
    EGLSurface eglPbufferSurface = EGL_NO_SURFACE;
    EGLSurface eglWindowSurface = EGL_NO_SURFACE;

    // OpenXR handles
    bool openXrActive = false;
    bool sessionRunning = false;
    XrInstance xrInstance = XR_NULL_HANDLE;
    XrSystemId xrSystemId = XR_NULL_SYSTEM_ID;
    XrSession xrSession = XR_NULL_HANDLE;
    XrSpace xrAppSpace = XR_NULL_HANDLE;
    XrSpace xrHeadSpace = XR_NULL_HANDLE;
    bool usingStageSpace = false;
    XrSessionState xrSessionState = XR_SESSION_STATE_UNKNOWN;

    std::vector<XrViewConfigurationView> viewConfigs;
    std::vector<SwapchainBuffer> swapchains;
    std::vector<XrView> views;

    // OpenXR Actions (Oculus Touch Controllers)
    XrActionSet actionSet = XR_NULL_HANDLE;
    XrAction handPoseAction = XR_NULL_HANDLE;
    XrAction handAimPoseAction = XR_NULL_HANDLE;
    XrAction thumbstickAction = XR_NULL_HANDLE;
    XrAction triggerAction = XR_NULL_HANDLE;
    XrAction squeezeAction = XR_NULL_HANDLE;
    XrAction buttonAAction = XR_NULL_HANDLE;
    XrAction buttonBAction = XR_NULL_HANDLE;
    XrAction buttonXAction = XR_NULL_HANDLE;
    XrAction buttonYAction = XR_NULL_HANDLE;
    XrAction grenadeCycleAction = XR_NULL_HANDLE;
    XrAction grenadePinAction = XR_NULL_HANDLE;
    XrPath handSubactionPaths[2] = {XR_NULL_PATH, XR_NULL_PATH};
    XrSpace handSpaces[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    XrSpace handAimSpaces[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};

    Gles3Renderer renderer;
    BattleEngine battleEngine;
    VRControllerInput vrInput;
    StandingCalibration standingCalibration;
    bool previousGrenadePin = false;
    jclass backendBridgeClass = nullptr;
    jmethodID backendPublishMethod = nullptr;
    jmethodID backendShutdownMethod = nullptr;
    JNIEnv* backendJniEnv = nullptr;
    bool backendThreadAttached = false;
    float networkPublishAccumulator = 0.0f;
    std::vector<GlbAsset> operatorAssets;
    std::vector<GlbAsset> firearmAssets;
    std::vector<VisualBounds> operatorBounds;
    std::vector<Quat> operatorBindCorrections;
    std::vector<VisualBounds> firearmBounds;
    std::vector<GlbAsset> environmentAssets;
    struct EnvPlacement {
        size_t assetIndex = 0;
        Vec3 position;
        float yawRad = 0.0f;
        float uniformScale = 1.0f;
    };
    std::vector<EnvPlacement> environmentPlacements;

    double lastTimeSec = 0.0;
    float elapsedSec = 0.0f;
};

enum class NetworkEventKind : uint8_t {
    PlayerState,
    PlayerLeft
};

struct NetworkEvent {
    NetworkEventKind kind = NetworkEventKind::PlayerState;
    std::string playerId;
    Vec3 footPosition;
    float yawRad = 0.0f;
    float health = 100.0f;
    int weapon = 0;
};

static std::mutex gNetworkEventMutex;
static std::deque<NetworkEvent> gNetworkEvents;

static double getMonotonicSeconds() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}

static VisualBounds computeVisualBounds(const GlbAsset& asset, const Quat& bindCorrection) {
    VisualBounds bounds;
    for (const GlbMesh& mesh : asset.meshes) {
        for (const Vertex& vertex : mesh.geometry.vertices) {
            const Vec3 corrected = bindCorrection.rotate(vertex.pos);
            if (!bounds.valid) {
                bounds.min = corrected;
                bounds.max = corrected;
                bounds.valid = true;
            } else {
                bounds.min.x = std::min(bounds.min.x, corrected.x);
                bounds.min.y = std::min(bounds.min.y, corrected.y);
                bounds.min.z = std::min(bounds.min.z, corrected.z);
                bounds.max.x = std::max(bounds.max.x, corrected.x);
                bounds.max.y = std::max(bounds.max.y, corrected.y);
                bounds.max.z = std::max(bounds.max.z, corrected.z);
            }
        }
    }
    return bounds;
}

static bool loadPackagedVisualAssets(QuestVrApp& state) {
    AAssetManager* manager = state.app && state.app->activity
        ? state.app->activity->assetManager
        : nullptr;
    if (!manager) return false;

    for (const OperatorAsset& catalogEntry : AssetCatalog::operators()) {
        GlbAsset asset;
        GlbLoadError error;
        if (!GlbLoader::loadFromAndroidAsset(
                manager, catalogEntry.assetPath, asset, error)) {
            LOGE("Operator asset %s failed: %s",
                 catalogEntry.assetPath.c_str(), error.message.c_str());
            return false;
        }
        const Quat bindCorrection = Quat::fromAxisAngle(
            {1.0f, 0.0f, 0.0f},
            catalogEntry.bindCorrectionPitchDeg * kDegToRad);
        state.operatorBindCorrections.push_back(bindCorrection);
        state.operatorBounds.push_back(computeVisualBounds(asset, bindCorrection));
        state.operatorAssets.push_back(std::move(asset));
    }
    for (const FirearmAsset& catalogEntry : AssetCatalog::firearms()) {
        GlbAsset asset;
        GlbLoadError error;
        if (!GlbLoader::loadFromAndroidAsset(
                manager, catalogEntry.assetPath, asset, error)) {
            LOGE("Firearm asset %s failed: %s",
                 catalogEntry.assetPath.c_str(), error.message.c_str());
            return false;
        }
        state.firearmBounds.push_back(computeVisualBounds(asset, Quat::identity()));
        state.firearmAssets.push_back(std::move(asset));
    }
    static const char* kEnvPaths[] = {
        "models/env_concrete_road_barrier.glb",
        "models/env_modular_industrial_pipes.glb",
    };
    for (const char* envPath : kEnvPaths) {
        GlbAsset asset;
        GlbLoadError error;
        if (!GlbLoader::loadFromAndroidAsset(manager, envPath, asset, error)) {
            LOGE("Environment asset %s failed: %s", envPath, error.message.c_str());
            continue;
        }
        state.environmentAssets.push_back(std::move(asset));
    }
    if (state.environmentAssets.size() >= 2) {
        state.environmentPlacements = {
            {0, {-14.0f, 0.0f, 6.0f}, 0.35f, 0.012f},
            {0, {12.0f, 0.0f, -8.0f}, -0.2f, 0.012f},
            {0, {-6.0f, 0.0f, -16.0f}, 1.1f, 0.012f},
            {1, {18.0f, 0.0f, 4.0f}, 0.9f, 0.45f},
            {1, {-18.0f, 0.0f, -6.0f}, 2.4f, 0.45f},
        };
    }

    LOGI("Loaded %zu operator, %zu firearm, %zu environment GLB profiles",
         state.operatorAssets.size(), state.firearmAssets.size(), state.environmentAssets.size());
    return true;
}

static uint32_t remoteCombatantId(const std::string& playerId) {
    uint32_t hash = 2166136261u;
    for (const unsigned char value : playerId) {
        hash = (hash ^ value) * 16777619u;
    }
    return (hash | 0x80000000u);
}

static bool initializeWeurBackend(QuestVrApp& state) {
    if (!state.app || !state.app->activity || !state.app->activity->vm ||
        !state.app->activity->clazz) {
        return false;
    }
    JNIEnv* env = nullptr;
    if (state.app->activity->vm->GetEnv(
            reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (state.app->activity->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
            return false;
        }
        state.backendThreadAttached = true;
    }
    state.backendJniEnv = env;
    jclass localBridge = env->FindClass("com/rebelcitizens/vr/BackendBridge");
    if (!localBridge) {
        env->ExceptionClear();
        LOGE("BackendBridge class unavailable");
        return false;
    }
    state.backendBridgeClass =
        static_cast<jclass>(env->NewGlobalRef(localBridge));
    env->DeleteLocalRef(localBridge);
    if (!state.backendBridgeClass) return false;

    const jmethodID start = env->GetStaticMethodID(
        state.backendBridgeClass, "start", "(Landroid/content/Context;)V");
    state.backendPublishMethod = env->GetStaticMethodID(
        state.backendBridgeClass, "publishState", "(FFFFFFI)V");
    state.backendShutdownMethod = env->GetStaticMethodID(
        state.backendBridgeClass, "shutdown", "()V");
    if (!start || !state.backendPublishMethod || !state.backendShutdownMethod) {
        env->ExceptionClear();
        LOGE("BackendBridge multiplayer methods unavailable");
        return false;
    }
    env->CallStaticVoidMethod(
        state.backendBridgeClass, start, state.app->activity->clazz);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        LOGE("Unable to start WEUR multiplayer bridge");
        return false;
    }
    return true;
}

static void drainWeurNetworkEvents(QuestVrApp& state) {
    std::deque<NetworkEvent> pending;
    {
        std::lock_guard<std::mutex> lock(gNetworkEventMutex);
        pending.swap(gNetworkEvents);
    }
    for (const NetworkEvent& event : pending) {
        const uint32_t id = remoteCombatantId(event.playerId);
        if (event.kind == NetworkEventKind::PlayerLeft) {
            state.battleEngine.removeRemoteCombatant(id);
            continue;
        }
        const std::string displayName =
            "WEUR-" + event.playerId.substr(0, std::min<size_t>(8, event.playerId.size()));
        const int weaponIndex = std::clamp(event.weapon, 0, 4);
        state.battleEngine.upsertRemoteCombatant(
            id,
            displayName,
            event.footPosition,
            event.yawRad,
            event.health,
            static_cast<WeaponClass>(weaponIndex));
    }
}

static void publishWeurPlayerState(QuestVrApp& state, float dt) {
    if (!state.backendJniEnv || !state.backendBridgeClass ||
        !state.backendPublishMethod) {
        return;
    }
    state.networkPublishAccumulator += std::max(dt, 0.0f);
    if (state.networkPublishAccumulator < 0.05f) return;
    state.networkPublishAccumulator =
        std::fmod(state.networkPublishAccumulator, 0.05f);
    const CombatantState& player = state.battleEngine.getLocalPlayer();
    state.backendJniEnv->CallStaticVoidMethod(
        state.backendBridgeClass,
        state.backendPublishMethod,
        player.footPosition.x,
        player.footPosition.y,
        player.footPosition.z,
        player.yawRad,
        player.health,
        static_cast<jint>(player.equippedWeapon));
    if (state.backendJniEnv->ExceptionCheck()) {
        state.backendJniEnv->ExceptionClear();
        LOGE("WEUR multiplayer state publish failed");
    }
}

static void shutdownWeurBackend(QuestVrApp& state) {
    if (!state.backendJniEnv) return;
    if (state.backendBridgeClass && state.backendShutdownMethod) {
        state.backendJniEnv->CallStaticVoidMethod(
            state.backendBridgeClass, state.backendShutdownMethod);
        if (state.backendJniEnv->ExceptionCheck()) {
            state.backendJniEnv->ExceptionClear();
        }
    }
    if (state.backendBridgeClass) {
        state.backendJniEnv->DeleteGlobalRef(state.backendBridgeClass);
        state.backendBridgeClass = nullptr;
    }
    if (state.backendThreadAttached && state.app && state.app->activity &&
        state.app->activity->vm) {
        state.app->activity->vm->DetachCurrentThread();
    }
    state.backendJniEnv = nullptr;
}

static bool initEglContext(QuestVrApp& state) {
    state.eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (state.eglDisplay == EGL_NO_DISPLAY) return false;

    EGLint major = 0, minor = 0;
    if (!eglInitialize(state.eglDisplay, &major, &minor)) return false;

    const EGLint configAttribs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT | EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24,
        EGL_NONE
    };
    EGLint numConfigs = 0;
    eglChooseConfig(state.eglDisplay, configAttribs, &state.eglConfig, 1, &numConfigs);
    if (numConfigs <= 0) return false;

    const EGLint contextAttribs[] = {
        EGL_CONTEXT_CLIENT_VERSION, 3,
        EGL_NONE
    };
    state.eglContext = eglCreateContext(state.eglDisplay, state.eglConfig, EGL_NO_CONTEXT, contextAttribs);
    if (state.eglContext == EGL_NO_CONTEXT) return false;

    const EGLint pbufferAttribs[] = {
        EGL_WIDTH, 16,
        EGL_HEIGHT, 16,
        EGL_NONE
    };
    state.eglPbufferSurface = eglCreatePbufferSurface(state.eglDisplay, state.eglConfig, pbufferAttribs);
    eglMakeCurrent(state.eglDisplay, state.eglPbufferSurface, state.eglPbufferSurface, state.eglContext);
    return true;
}

static bool initOpenXrActions(QuestVrApp& state) {
    xrStringToPath(state.xrInstance, "/user/hand/left", &state.handSubactionPaths[0]);
    xrStringToPath(state.xrInstance, "/user/hand/right", &state.handSubactionPaths[1]);

    XrActionSetCreateInfo asci{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strncpy(asci.actionSetName, "gameplay", XR_MAX_ACTION_SET_NAME_SIZE);
    std::strncpy(asci.localizedActionSetName, "Gameplay Actions", XR_MAX_LOCALIZED_ACTION_SET_NAME_SIZE);
    asci.priority = 0;
    if (XR_FAILED(xrCreateActionSet(state.xrInstance, &asci, &state.actionSet))) return false;

    auto createAction = [&](XrActionType type, const char* name, const char* locName, bool bothHands, XrAction& outAct) {
        XrActionCreateInfo aci{XR_TYPE_ACTION_CREATE_INFO};
        aci.actionType = type;
        std::strncpy(aci.actionName, name, XR_MAX_ACTION_NAME_SIZE);
        std::strncpy(aci.localizedActionName, locName, XR_MAX_LOCALIZED_ACTION_NAME_SIZE);
        if (bothHands) {
            aci.countSubactionPaths = 2;
            aci.subactionPaths = state.handSubactionPaths;
        }
        xrCreateAction(state.actionSet, &aci, &outAct);
    };

    createAction(XR_ACTION_TYPE_POSE_INPUT,    "hand_pose",  "Hand Grip Pose", true,  state.handPoseAction);
    createAction(XR_ACTION_TYPE_POSE_INPUT,    "hand_aim_pose", "Hand Aim Pose", true, state.handAimPoseAction);
    createAction(XR_ACTION_TYPE_VECTOR2F_INPUT,"thumbstick", "Thumbstick",     true,  state.thumbstickAction);
    createAction(XR_ACTION_TYPE_FLOAT_INPUT,   "trigger",    "Index Trigger",  true,  state.triggerAction);
    createAction(XR_ACTION_TYPE_FLOAT_INPUT,   "squeeze",    "Grip Squeeze",   true,  state.squeezeAction);
    createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "button_a",   "Button A",       false, state.buttonAAction);
    createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "button_b",   "Button B",       false, state.buttonBAction);
    createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "button_x",   "Button X",       false, state.buttonXAction);
    createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "button_y",   "Button Y",       false, state.buttonYAction);
    createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "grenade_cycle", "Cycle Grenade", false, state.grenadeCycleAction);
    createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "grenade_pin", "Grenade Pin", false, state.grenadePinAction);

    auto bind = [&](XrAction act, const char* pathStr) -> XrActionSuggestedBinding {
        XrPath p = XR_NULL_PATH;
        xrStringToPath(state.xrInstance, pathStr, &p);
        return {act, p};
    };

    std::vector<XrActionSuggestedBinding> bindings = {
        bind(state.handPoseAction,   "/user/hand/left/input/grip/pose"),
        bind(state.handPoseAction,   "/user/hand/right/input/grip/pose"),
        bind(state.handAimPoseAction,"/user/hand/left/input/aim/pose"),
        bind(state.handAimPoseAction,"/user/hand/right/input/aim/pose"),
        bind(state.thumbstickAction, "/user/hand/left/input/thumbstick"),
        bind(state.thumbstickAction, "/user/hand/right/input/thumbstick"),
        bind(state.triggerAction,    "/user/hand/left/input/trigger/value"),
        bind(state.triggerAction,    "/user/hand/right/input/trigger/value"),
        bind(state.squeezeAction,    "/user/hand/left/input/squeeze/value"),
        bind(state.squeezeAction,    "/user/hand/right/input/squeeze/value"),
        bind(state.buttonAAction,    "/user/hand/right/input/a/click"),
        bind(state.buttonBAction,    "/user/hand/right/input/b/click"),
        bind(state.buttonXAction,    "/user/hand/left/input/x/click"),
        bind(state.buttonYAction,    "/user/hand/left/input/y/click"),
        bind(state.grenadeCycleAction, "/user/hand/right/input/thumbstick/click"),
        bind(state.grenadePinAction, "/user/hand/left/input/trigger/click")
    };

    static const char* kInteractionProfiles[] = {
        "/interaction_profiles/oculus/touch_controller",
        "/interaction_profiles/meta/quest_touch_pro_controller",
        "/interaction_profiles/meta/quest_touch_plus_controller",
    };
    for (const char* profilePath : kInteractionProfiles) {
        XrPath touchProfile = XR_NULL_PATH;
        xrStringToPath(state.xrInstance, profilePath, &touchProfile);
        XrInteractionProfileSuggestedBinding suggested{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggested.interactionProfile = touchProfile;
        suggested.suggestedBindings = bindings.data();
        suggested.countSuggestedBindings = static_cast<uint32_t>(bindings.size());
        const XrResult suggestResult =
            xrSuggestInteractionProfileBindings(state.xrInstance, &suggested);
        if (XR_FAILED(suggestResult)) {
            LOGE("OpenXR suggest bindings failed for %s (%d)", profilePath, suggestResult);
        }
    }

    for (int i = 0; i < 2; ++i) {
        XrActionSpaceCreateInfo asciSpace{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        asciSpace.action = state.handPoseAction;
        asciSpace.subactionPath = state.handSubactionPaths[i];
        asciSpace.poseInActionSpace.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
        xrCreateActionSpace(state.xrSession, &asciSpace, &state.handSpaces[i]);
        asciSpace.action = state.handAimPoseAction;
        xrCreateActionSpace(state.xrSession, &asciSpace, &state.handAimSpaces[i]);
    }

    XrSessionActionSetsAttachInfo attachInfo{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attachInfo.countActionSets = 1;
    attachInfo.actionSets = &state.actionSet;
    const XrResult attachResult = xrAttachSessionActionSets(state.xrSession, &attachInfo);
    if (XR_FAILED(attachResult)) {
        LOGE("OpenXR attach session action sets failed (%d)", attachResult);
        return false;
    }
    return true;
}

static bool initOpenXrRuntime(QuestVrApp& state) {
    PFN_xrInitializeLoaderKHR pfnInitializeLoaderKHR = nullptr;
    if (XR_SUCCEEDED(xrGetInstanceProcAddr(
            XR_NULL_HANDLE, "xrInitializeLoaderKHR",
            reinterpret_cast<PFN_xrVoidFunction*>(&pfnInitializeLoaderKHR))) &&
        pfnInitializeLoaderKHR != nullptr) {
        XrLoaderInitInfoAndroidKHR loaderInfo{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        loaderInfo.applicationVM = state.app->activity->vm;
        loaderInfo.applicationContext = state.app->activity->clazz;
        if (XR_FAILED(pfnInitializeLoaderKHR(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loaderInfo)))) {
            LOGE("xrInitializeLoaderKHR failed; falling back to simulator surface mode");
            return false;
        }
    }

    const char* enabledExts[] = {
        XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
        XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME
    };

    XrInstanceCreateInfoAndroidKHR androidCreateInfo{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
    androidCreateInfo.applicationVM = state.app->activity->vm;
    androidCreateInfo.applicationActivity = state.app->activity->clazz;

    XrInstanceCreateInfo ici{XR_TYPE_INSTANCE_CREATE_INFO};
    ici.next = &androidCreateInfo;
    std::strncpy(ici.applicationInfo.applicationName, "Rebel Citizens", XR_MAX_APPLICATION_NAME_SIZE);
    ici.applicationInfo.applicationVersion = 110;
    std::strncpy(ici.applicationInfo.engineName, "RebelCitizensEngine", XR_MAX_ENGINE_NAME_SIZE);
    ici.applicationInfo.engineVersion = 110;
    ici.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
    ici.enabledExtensionCount = 2;
    ici.enabledExtensionNames = enabledExts;

    if (XR_FAILED(xrCreateInstance(&ici, &state.xrInstance))) {
        LOGI("OpenXR runtime not active on device; running in 2D/Simulator fallback mode");
        return false;
    }

    XrSystemGetInfo sgi{XR_TYPE_SYSTEM_GET_INFO};
    sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (XR_FAILED(xrGetSystem(state.xrInstance, &sgi, &state.xrSystemId))) {
        return false;
    }

    PFN_xrGetOpenGLESGraphicsRequirementsKHR pfnGetReqs = nullptr;
    xrGetInstanceProcAddr(state.xrInstance, "xrGetOpenGLESGraphicsRequirementsKHR",
                          reinterpret_cast<PFN_xrVoidFunction*>(&pfnGetReqs));
    if (pfnGetReqs) {
        XrGraphicsRequirementsOpenGLESKHR reqs{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
        pfnGetReqs(state.xrInstance, state.xrSystemId, &reqs);
    }

    XrGraphicsBindingOpenGLESAndroidKHR gfxBinding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    gfxBinding.display = state.eglDisplay;
    gfxBinding.config = state.eglConfig;
    gfxBinding.context = state.eglContext;

    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO};
    sci.next = &gfxBinding;
    sci.systemId = state.xrSystemId;
    if (XR_FAILED(xrCreateSession(state.xrInstance, &sci, &state.xrSession))) {
        return false;
    }

    XrReferenceSpaceCreateInfo rsci{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    rsci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
    rsci.poseInReferenceSpace.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
    if (XR_SUCCEEDED(xrCreateReferenceSpace(state.xrSession, &rsci, &state.xrAppSpace))) {
        state.usingStageSpace = true;
        LOGI("Using OpenXR STAGE reference space");
    } else {
        rsci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        if (XR_FAILED(xrCreateReferenceSpace(state.xrSession, &rsci, &state.xrAppSpace))) {
            LOGE("Unable to create STAGE or LOCAL OpenXR reference space");
            return false;
        }
        state.usingStageSpace = false;
        LOGI("STAGE unavailable; using calibrated LOCAL reference space");
    }

    rsci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    xrCreateReferenceSpace(state.xrSession, &rsci, &state.xrHeadSpace);

    uint32_t viewCount = 0;
    xrEnumerateViewConfigurationViews(state.xrInstance, state.xrSystemId,
                                      XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &viewCount, nullptr);
    state.viewConfigs.resize(viewCount, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    xrEnumerateViewConfigurationViews(state.xrInstance, state.xrSystemId,
                                      XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, viewCount, &viewCount,
                                      state.viewConfigs.data());
    state.views.resize(viewCount, {XR_TYPE_VIEW});
    state.swapchains.resize(viewCount);

    for (uint32_t i = 0; i < viewCount; ++i) {
        SwapchainBuffer& sb = state.swapchains[i];
        sb.width = static_cast<int32_t>(state.viewConfigs[i].recommendedImageRectWidth);
        sb.height = static_cast<int32_t>(state.viewConfigs[i].recommendedImageRectHeight);

        XrSwapchainCreateInfo swci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        swci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        swci.format = GL_SRGB8_ALPHA8;
        swci.sampleCount = 1;
        swci.width = sb.width;
        swci.height = sb.height;
        swci.faceCount = 1;
        swci.arraySize = 1;
        swci.mipCount = 1;
        xrCreateSwapchain(state.xrSession, &swci, &sb.handle);

        uint32_t imgCount = 0;
        xrEnumerateSwapchainImages(sb.handle, 0, &imgCount, nullptr);
        sb.images.resize(imgCount, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
        xrEnumerateSwapchainImages(sb.handle, imgCount, &imgCount,
                                   reinterpret_cast<XrSwapchainImageBaseHeader*>(sb.images.data()));
    }

    initOpenXrActions(state);
    state.openXrActive = true;
    LOGI("Rebel Citizens OpenXR 6DoF Stereo Runtime Initialized (%u views)", viewCount);
    return true;
}

// Quest input path (v1.0.6 review, unchanged): xrAttachSessionActionSets on session ready;
// each frame xrSyncActions on gameplay action set, then xrLocateSpace + xrGetActionState* per
// hand subaction path; Touch profile bindings in initOpenXrActions; focus-aware via manifest.
static void pollOpenXrEventsAndActions(QuestVrApp& state, XrTime predictedDisplayTime) {
    XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(state.xrInstance, &ev) == XR_SUCCESS) {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            auto* ssc = reinterpret_cast<XrEventDataSessionStateChanged*>(&ev);
            state.xrSessionState = ssc->state;
            if (state.xrSessionState == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo sbi{XR_TYPE_SESSION_BEGIN_INFO};
                sbi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                if (XR_SUCCEEDED(xrBeginSession(state.xrSession, &sbi))) {
                    state.sessionRunning = true;
                }
            } else if (state.xrSessionState == XR_SESSION_STATE_STOPPING) {
                xrEndSession(state.xrSession);
                state.sessionRunning = false;
            }
        }
        ev = {XR_TYPE_EVENT_DATA_BUFFER};
    }

    if (!state.sessionRunning || predictedDisplayTime == 0) return;
    if (state.xrSessionState != XR_SESSION_STATE_FOCUSED) return;

    XrActiveActionSet activeSet{state.actionSet, XR_NULL_PATH};
    XrActionsSyncInfo syncInfo{XR_TYPE_ACTIONS_SYNC_INFO};
    syncInfo.countActiveActionSets = 1;
    syncInfo.activeActionSets = &activeSet;
    xrSyncActions(state.xrSession, &syncInfo);

    bool headPositionValid = false;
    bool gripPositionValid[2] = {false, false};
    bool aimPositionValid[2] = {false, false};
    Vec3 rawHead = state.vrInput.headPos;
    Vec3 rawGrip[2] = {state.vrInput.leftHandPos, state.vrInput.rightHandPos};
    Vec3 rawAim[2] = {state.vrInput.leftAimPos, state.vrInput.rightAimPos};

    // Head pose
    XrSpaceLocation headLoc{XR_TYPE_SPACE_LOCATION};
    if (XR_SUCCEEDED(xrLocateSpace(state.xrHeadSpace, state.xrAppSpace, predictedDisplayTime, &headLoc))) {
        if (headLoc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) {
            rawHead = {headLoc.pose.position.x, headLoc.pose.position.y, headLoc.pose.position.z};
            headPositionValid = true;
        }
        if (headLoc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) {
            state.vrInput.headRot = {
                headLoc.pose.orientation.x,
                headLoc.pose.orientation.y,
                headLoc.pose.orientation.z,
                headLoc.pose.orientation.w
            };
        }
    }

    // Left & Right Touch Controllers
    for (int h = 0; h < 2; ++h) {
        XrSpaceVelocity velocity{XR_TYPE_SPACE_VELOCITY};
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        loc.next = &velocity;
        if (XR_SUCCEEDED(xrLocateSpace(state.handSpaces[h], state.xrAppSpace, predictedDisplayTime, &loc))) {
            Vec3 pos{loc.pose.position.x, loc.pose.position.y, loc.pose.position.z};
            Quat rot{loc.pose.orientation.x, loc.pose.orientation.y, loc.pose.orientation.z, loc.pose.orientation.w};
            gripPositionValid[h] = (loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
            rawGrip[h] = pos;
            if (h == 0) {
                state.vrInput.leftHandRot = rot;
            } else {
                state.vrInput.rightHandRot = rot;
                if (velocity.velocityFlags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) {
                    state.vrInput.rightHandLinearVelocity = {
                        velocity.linearVelocity.x,
                        velocity.linearVelocity.y,
                        velocity.linearVelocity.z
                    };
                }
            }
        }

        XrSpaceLocation aimLocation{XR_TYPE_SPACE_LOCATION};
        if (XR_SUCCEEDED(xrLocateSpace(
                state.handAimSpaces[h], state.xrAppSpace, predictedDisplayTime, &aimLocation))) {
            rawAim[h] = {
                aimLocation.pose.position.x,
                aimLocation.pose.position.y,
                aimLocation.pose.position.z
            };
            aimPositionValid[h] =
                (aimLocation.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
            Quat aimRotation{
                aimLocation.pose.orientation.x,
                aimLocation.pose.orientation.y,
                aimLocation.pose.orientation.z,
                aimLocation.pose.orientation.w
            };
            if (h == 0) state.vrInput.leftAimRot = aimRotation;
            else state.vrInput.rightAimRot = aimRotation;
        }

        XrActionStateGetInfo getInfo{XR_TYPE_ACTION_STATE_GET_INFO};
        getInfo.subactionPath = state.handSubactionPaths[h];

        getInfo.action = state.thumbstickAction;
        XrActionStateVector2f stickState{XR_TYPE_ACTION_STATE_VECTOR2F};
        if (XR_SUCCEEDED(xrGetActionStateVector2f(state.xrSession, &getInfo, &stickState))) {
            if (h == 0) state.vrInput.leftThumbstick = {stickState.currentState.x, stickState.currentState.y};
            else        state.vrInput.rightThumbstick = {stickState.currentState.x, stickState.currentState.y};
        }

        getInfo.action = state.triggerAction;
        XrActionStateFloat trigState{XR_TYPE_ACTION_STATE_FLOAT};
        if (XR_SUCCEEDED(xrGetActionStateFloat(state.xrSession, &getInfo, &trigState))) {
            if (h == 0) state.vrInput.leftTrigger = trigState.currentState;
            else        state.vrInput.rightTrigger = trigState.currentState;
        }

        getInfo.action = state.squeezeAction;
        XrActionStateFloat gripState{XR_TYPE_ACTION_STATE_FLOAT};
        if (XR_SUCCEEDED(xrGetActionStateFloat(state.xrSession, &getInfo, &gripState))) {
            if (h == 0) state.vrInput.leftGrip = gripState.currentState;
            else        state.vrInput.rightGrip = gripState.currentState;
        }
    }

    auto readBool = [&](XrAction act) -> bool {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = act;
        XrActionStateBoolean bs{XR_TYPE_ACTION_STATE_BOOLEAN};
        if (XR_SUCCEEDED(xrGetActionStateBoolean(state.xrSession, &gi, &bs))) {
            return bs.currentState == XR_TRUE;
        }
        return false;
    };

    state.vrInput.buttonAPressed = readBool(state.buttonAAction);
    state.vrInput.buttonBPressed = readBool(state.buttonBAction);
    state.vrInput.buttonXPressed = readBool(state.buttonXAction);
    state.vrInput.buttonYPressed = readBool(state.buttonYAction);
    state.vrInput.grenadeCyclePressed = readBool(state.grenadeCycleAction);
    const bool grenadePin = readBool(state.grenadePinAction);
    state.vrInput.grenadePinHeld = grenadePin;
    state.vrInput.grenadeThrowReleased = state.previousGrenadePin && !grenadePin;
    state.previousGrenadePin = grenadePin;

    if (!state.usingStageSpace && headPositionValid) {
        state.standingCalibration.observeTrackingHeadHeight(
            rawHead.y,
            state.vrInput.buttonAPressed ||
            (state.vrInput.buttonAPressed && state.vrInput.buttonXPressed)
        );
    }
    auto floorRelative = [&](const Vec3& position) {
        return state.usingStageSpace
            ? position
            : state.standingCalibration.toFloorRelative(position);
    };
    if (headPositionValid) state.vrInput.headPos = floorRelative(rawHead);
    if (gripPositionValid[0]) state.vrInput.leftHandPos = floorRelative(rawGrip[0]);
    if (gripPositionValid[1]) state.vrInput.rightHandPos = floorRelative(rawGrip[1]);
    if (aimPositionValid[0]) state.vrInput.leftAimPos = floorRelative(rawAim[0]);
    if (aimPositionValid[1]) state.vrInput.rightAimPos = floorRelative(rawAim[1]);
}

static void renderPackagedVisualAssets(
    QuestVrApp& state,
    const Mat4& viewProjection,
    const Vec3& cameraPosition
) {
    for (const QuestVrApp::EnvPlacement& placement : state.environmentPlacements) {
        if (placement.assetIndex >= state.environmentAssets.size()) continue;
        const GlbAsset& envAsset = state.environmentAssets[placement.assetIndex];
        const Quat rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, placement.yawRad);
        const Mat4 model = Mat4::trs(placement.position, rotation,
                                     {placement.uniformScale, placement.uniformScale, placement.uniformScale});
        for (const GlbMesh& mesh : envAsset.meshes) {
            state.renderer.renderMesh(
                mesh.geometry, viewProjection, cameraPosition, state.elapsedSec, model);
        }
    }

    const std::vector<CombatantState>& combatants = state.battleEngine.getCombatants();
    const std::vector<OperatorAsset>& operatorCatalog = AssetCatalog::operators();
    for (size_t combatantIndex = 1; combatantIndex < combatants.size(); ++combatantIndex) {
        const CombatantState& combatant = combatants[combatantIndex];
        if (combatant.isBot) continue;
        // P0: never draw skinned GLB for corpses — bind/TPose reads as flat (see shot-death findings).
        if (!combatant.alive || state.operatorAssets.empty()) continue;
        const size_t profile = (combatantIndex - 1) % state.operatorAssets.size();
        const VisualBounds& bounds = state.operatorBounds[profile];
        if (!bounds.valid) continue;
        const float heightRaw = std::max(0.001f, bounds.max.y - bounds.min.y);
        constexpr float kTargetOperatorHeight = 1.78f;
        const float assetUnitToMeters = operatorCatalog[profile].uniformScale;
        const float scale =
            assetUnitToMeters * (kTargetOperatorHeight / heightRaw);
        const Vec3 feetPivot{
            (bounds.min.x + bounds.max.x) * 0.5f,
            bounds.min.y,
            (bounds.min.z + bounds.max.z) * 0.5f
        };
        const Quat bindCorrection = profile < state.operatorBindCorrections.size()
            ? state.operatorBindCorrections[profile]
            : Quat::identity();
        const Quat rotation =
            Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, combatant.yawRad) * bindCorrection;
        const Vec3 translation = combatant.footPosition - rotation.rotate(feetPivot * scale);
        const Mat4 model = Mat4::trs(translation, rotation, {scale, scale, scale});
        for (const GlbMesh& mesh : state.operatorAssets[profile].meshes) {
            state.renderer.renderMesh(
                mesh.geometry, viewProjection, cameraPosition, state.elapsedSec, model);
        }

        // Sculpted clearcoat visor and armor accents preserve the four faction silhouettes.
        MeshData overlay;
        const Vec3 visorCenter = combatant.footPosition +
            rotation.rotate({0.0f, 1.63f, -0.12f});
        const Color4 visor = operatorCatalog[profile].visorEmissive;
        CharacterSystem::appendHexPrism(
            overlay,
            visorCenter + Vec3{0.0f, -0.055f, 0.0f},
            visorCenter + Vec3{0.0f, 0.055f, 0.0f},
            0.115f, 0.035f, 0.105f, 0.032f,
            {visor.r * 1.35f, visor.g * 1.35f, visor.b * 1.35f, 0.88f}, 7);
        if (profile > 0) {
            for (int side : {-1, 1}) {
                const Vec3 shoulder = combatant.footPosition +
                    rotation.rotate({0.24f * static_cast<float>(side), 1.42f, 0.0f});
                CharacterSystem::appendHexPrism(
                    overlay, shoulder - Vec3{0.0f, 0.04f, 0.0f},
                    shoulder + Vec3{0.02f * static_cast<float>(side), 0.07f, 0.0f},
                    profile >= 2 ? 0.11f : 0.085f, 0.09f,
                    profile >= 2 ? 0.095f : 0.07f, 0.075f,
                    {0.12f, 0.14f, 0.18f, 1.0f}, 7);
            }
        }
        state.renderer.renderMesh(
            overlay, viewProjection, cameraPosition, state.elapsedSec);
    }

    if (combatants.empty() || state.firearmAssets.empty()) return;
    const CombatantState& player = combatants[0];
    const size_t weaponIndex = std::min(
        static_cast<size_t>(player.equippedWeapon), state.firearmAssets.size() - 1);
    const VisualBounds& bounds = state.firearmBounds[weaponIndex];
    if (!bounds.valid) return;
    const Vec3 extents = bounds.max - bounds.min;
    const float longest = std::max({extents.x, extents.y, extents.z, 0.001f});
    const float scale = 0.52f / longest;
    const Vec3 center = (bounds.min + bounds.max) * 0.5f;
    const Quat playerYaw = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, player.yawRad);
    const Quat rotation = playerYaw * state.vrInput.rightAimRot;
    const Vec3 desiredCenter =
        player.footPosition + playerYaw.rotate(state.vrInput.rightAimPos) +
        rotation.forward() * 0.16f;
    const Vec3 translation = desiredCenter - rotation.rotate(center * scale);
    const Mat4 model = Mat4::trs(translation, rotation, {scale, scale, scale});
    for (const GlbMesh& mesh : state.firearmAssets[weaponIndex].meshes) {
        state.renderer.renderMesh(
            mesh.geometry, viewProjection, cameraPosition, state.elapsedSec, model);
    }

    // Diegetic holo optic and ammo counter geometry layered on every firearm profile.
    MeshData weaponOverlay;
    const Color4 optic = AssetCatalog::firearms()[weaponIndex].opticEmissive;
    const Vec3 opticBase = desiredCenter + rotation.up() * 0.075f;
    CharacterSystem::appendHexPrism(
        weaponOverlay, opticBase, opticBase + rotation.up() * 0.055f,
        0.045f, 0.025f, 0.035f, 0.018f,
        {optic.r * 2.2f, optic.g * 2.2f, optic.b * 2.2f, 0.9f}, 7);
    const Vec3 counterStart = desiredCenter + rotation.right() * 0.055f;
    CharacterSystem::appendHexPrism(
        weaponOverlay, counterStart, counterStart + rotation.forward() * 0.06f,
        0.018f, 0.008f, 0.018f, 0.008f,
        {optic.r * 1.8f, optic.g * 1.8f, optic.b * 1.8f, 1.0f}, 7);
    state.renderer.renderMesh(
        weaponOverlay, viewProjection, cameraPosition, state.elapsedSec);
}

static void renderOpenXrStereoFrame(QuestVrApp& state, float dt) {
    pollOpenXrEventsAndActions(state, 0);
    if (!state.sessionRunning) return;

    XrFrameWaitInfo waitInfo{XR_TYPE_FRAME_WAIT_INFO};
    XrFrameState frameState{XR_TYPE_FRAME_STATE};
    if (XR_FAILED(xrWaitFrame(state.xrSession, &waitInfo, &frameState))) return;

    XrFrameBeginInfo beginInfo{XR_TYPE_FRAME_BEGIN_INFO};
    if (XR_FAILED(xrBeginFrame(state.xrSession, &beginInfo))) return;

    std::vector<XrCompositionLayerProjectionView> projViews;
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    std::vector<const XrCompositionLayerBaseHeader*> layers;

    if (frameState.shouldRender) {
        pollOpenXrEventsAndActions(state, frameState.predictedDisplayTime);
        drainWeurNetworkEvents(state);
        state.battleEngine.tick(dt, state.vrInput);
        publishWeurPlayerState(state, dt);

        MeshData worldMesh, hudMesh;
        state.battleEngine.buildFrameGeometry(state.vrInput, worldMesh, hudMesh);
        state.renderer.renderShadowMap(
            worldMesh, state.battleEngine.getLocalPlayer().footPosition);

        XrViewLocateInfo locateInfo{XR_TYPE_VIEW_LOCATE_INFO};
        locateInfo.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        locateInfo.displayTime = frameState.predictedDisplayTime;
        locateInfo.space = state.xrAppSpace;

        XrViewState viewState{XR_TYPE_VIEW_STATE};
        uint32_t viewCountOutput = 0;
        xrLocateViews(state.xrSession, &locateInfo, &viewState,
                      static_cast<uint32_t>(state.views.size()), &viewCountOutput, state.views.data());

        projViews.resize(viewCountOutput, {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW});

        const CombatantState& player = state.battleEngine.getLocalPlayer();
        Quat playerYawQ = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, player.yawRad);

        for (uint32_t i = 0; i < viewCountOutput; ++i) {
            SwapchainBuffer& sb = state.swapchains[i];
            uint32_t imgIdx = 0;
            XrSwapchainImageAcquireInfo acqInfo{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            xrAcquireSwapchainImage(sb.handle, &acqInfo, &imgIdx);

            XrSwapchainImageWaitInfo swWaitInfo{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
            swWaitInfo.timeout = XR_INFINITE_DURATION;
            xrWaitSwapchainImage(sb.handle, &swWaitInfo);

            const XrView& v = state.views[i];
            Vec3 eyeLocalPos{v.pose.position.x, v.pose.position.y, v.pose.position.z};
            Quat eyeLocalRot{v.pose.orientation.x, v.pose.orientation.y, v.pose.orientation.z, v.pose.orientation.w};

            Vec3 eyeWorldPos = player.footPosition + playerYawQ.rotate(eyeLocalPos);
            Quat eyeWorldRot = playerYawQ * eyeLocalRot;

            Mat4 viewMat = Mat4::viewFromPose(eyeWorldPos, eyeWorldRot);
            Mat4 projMat = Mat4::perspectiveAsymmetric(
                v.fov.angleLeft, v.fov.angleRight, v.fov.angleUp, v.fov.angleDown, 0.08f, 150.0f
            );
            Mat4 viewProj = projMat * viewMat;

            Color4 skyCol = state.battleEngine.getEditorState().editorActive
                ? CyberpunkVisualPreset::editorSkyClear()
                : CyberpunkVisualPreset::combatSkyClear();

            state.renderer.beginEyeFrame(sb.width, sb.height, sb.images[imgIdx].image, skyCol);
            state.renderer.renderMesh(worldMesh, viewProj, eyeWorldPos, state.elapsedSec);
            renderPackagedVisualAssets(state, viewProj, eyeWorldPos);
            state.renderer.renderMesh(hudMesh, viewProj, eyeWorldPos, state.elapsedSec);
            state.renderer.endEyeFrame();

            XrSwapchainImageReleaseInfo relInfo{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(sb.handle, &relInfo);

            projViews[i].pose = v.pose;
            projViews[i].fov = v.fov;
            projViews[i].subImage.swapchain = sb.handle;
            projViews[i].subImage.imageRect.offset = {0, 0};
            projViews[i].subImage.imageRect.extent = {sb.width, sb.height};
        }

        layer.space = state.xrAppSpace;
        layer.viewCount = viewCountOutput;
        layer.views = projViews.data();
        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer));
    }

    XrFrameEndInfo endInfo{XR_TYPE_FRAME_END_INFO};
    endInfo.displayTime = frameState.predictedDisplayTime;
    endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    endInfo.layerCount = static_cast<uint32_t>(layers.size());
    endInfo.layers = layers.data();
    xrEndFrame(state.xrSession, &endInfo);
}

static void renderFallbackSimulatorFrame(QuestVrApp& state, float dt) {
    if (!state.windowReady || state.eglWindowSurface == EGL_NO_SURFACE) return;

    // Smooth demo patrol & combat input when running in 2D Android window fallback
    state.vrInput.leftThumbstick = {std::sin(state.elapsedSec * 0.5f) * 0.4f, 0.6f};
    state.vrInput.rightTrigger = (std::fmod(state.elapsedSec, 1.8f) < 0.35f) ? 0.9f : 0.0f;
    drainWeurNetworkEvents(state);
    state.battleEngine.tick(dt, state.vrInput);
    publishWeurPlayerState(state, dt);

    MeshData worldMesh, hudMesh;
    state.battleEngine.buildFrameGeometry(state.vrInput, worldMesh, hudMesh);

    EGLint w = 1280, h = 720;
    eglQuerySurface(state.eglDisplay, state.eglWindowSurface, EGL_WIDTH, &w);
    eglQuerySurface(state.eglDisplay, state.eglWindowSurface, EGL_HEIGHT, &h);

    const CombatantState& player = state.battleEngine.getLocalPlayer();
    Quat playerYawQ = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, player.yawRad);
    Vec3 camPos = player.footPosition + playerYawQ.rotate(state.vrInput.headPos);
    Mat4 viewMat = Mat4::viewFromPose(camPos, playerYawQ * state.vrInput.headRot);
    Mat4 projMat = Mat4::perspectiveAsymmetric(-0.8f, 0.8f, 0.5f, -0.5f, 0.1f, 150.0f);
    Mat4 vp = projMat * viewMat;

    state.renderer.renderShadowMap(worldMesh, player.footPosition);
    state.renderer.beginEyeFrame(w, h, 0, CyberpunkVisualPreset::combatSkyClear());
    state.renderer.renderMesh(worldMesh, vp, camPos, state.elapsedSec);
    renderPackagedVisualAssets(state, vp, camPos);
    state.renderer.renderMesh(hudMesh, vp, camPos, state.elapsedSec);
    state.renderer.endEyeFrame();

    eglSwapBuffers(state.eglDisplay, state.eglWindowSurface);
}

static void handleAppCmd(android_app* app, int32_t cmd) {
    auto* state = static_cast<QuestVrApp*>(app->userData);
    switch (cmd) {
        case APP_CMD_RESUME:
            state->resumed = true;
            break;
        case APP_CMD_PAUSE:
            state->resumed = false;
            break;
        case APP_CMD_INIT_WINDOW:
            if (app->window != nullptr && state->eglDisplay != EGL_NO_DISPLAY) {
                state->eglWindowSurface = eglCreateWindowSurface(state->eglDisplay, state->eglConfig, app->window, nullptr);
                if (!state->openXrActive && state->eglWindowSurface != EGL_NO_SURFACE) {
                    eglMakeCurrent(state->eglDisplay, state->eglWindowSurface, state->eglWindowSurface, state->eglContext);
                }
                state->windowReady = true;
            }
            break;
        case APP_CMD_TERM_WINDOW:
            state->windowReady = false;
            if (state->eglWindowSurface != EGL_NO_SURFACE) {
                eglDestroySurface(state->eglDisplay, state->eglWindowSurface);
                state->eglWindowSurface = EGL_NO_SURFACE;
            }
            break;
        default:
            break;
    }
}

static bool isValidNetworkPlayerId(const std::string& playerId) {
    if (playerId.empty() || playerId.size() > 64) return false;
    for (unsigned char byte : playerId) {
        if (!std::isalnum(byte) && byte != '_' && byte != '-') return false;
    }
    return true;
}

static bool sanitizeNetworkScalars(
    float& x,
    float& y,
    float& z,
    float& yaw,
    float& health,
    int& weapon
) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        !std::isfinite(yaw) || !std::isfinite(health)) {
        return false;
    }
    constexpr float kArenaExtent = 128.0f;
    x = std::clamp(x, -kArenaExtent, kArenaExtent);
    y = std::clamp(y, -32.0f, 96.0f);
    z = std::clamp(z, -kArenaExtent, kArenaExtent);
    health = std::clamp(health, 0.0f, 1000.0f);
    weapon = std::clamp(weapon, 0, 4);
    return true;
}

} // namespace misfits

extern "C" JNIEXPORT void JNICALL
Java_com_rebelcitizens_vr_BackendBridge_nativeOnPlayerState(
    JNIEnv* env,
    jclass,
    jstring playerId,
    jfloat x,
    jfloat y,
    jfloat z,
    jfloat yaw,
    jfloat health,
    jint weapon
) {
    if (!env || !playerId) return;
    const jsize length = env->GetStringUTFLength(playerId);
    if (length <= 0 || length > 64) return;
    const char* utf = env->GetStringUTFChars(playerId, nullptr);
    if (!utf) return;
    if (!misfits::sanitizeNetworkScalars(x, y, z, yaw, health, weapon)) {
        env->ReleaseStringUTFChars(playerId, utf);
        return;
    }
    misfits::NetworkEvent event;
    event.kind = misfits::NetworkEventKind::PlayerState;
    event.playerId.assign(utf, static_cast<size_t>(length));
    env->ReleaseStringUTFChars(playerId, utf);
    if (!misfits::isValidNetworkPlayerId(event.playerId)) return;
    event.footPosition = {x, y, z};
    event.yawRad = yaw;
    event.health = health;
    event.weapon = weapon;
    std::lock_guard<std::mutex> lock(misfits::gNetworkEventMutex);
    if (misfits::gNetworkEvents.size() >= 256) {
        misfits::gNetworkEvents.pop_front();
    }
    misfits::gNetworkEvents.push_back(std::move(event));
}

extern "C" JNIEXPORT void JNICALL
Java_com_rebelcitizens_vr_BackendBridge_nativeOnPlayerLeft(
    JNIEnv* env,
    jclass,
    jstring playerId
) {
    if (!env || !playerId) return;
    const jsize length = env->GetStringUTFLength(playerId);
    if (length <= 0 || length > 64) return;
    const char* utf = env->GetStringUTFChars(playerId, nullptr);
    if (!utf) return;
    misfits::NetworkEvent event;
    event.kind = misfits::NetworkEventKind::PlayerLeft;
    event.playerId.assign(utf, static_cast<size_t>(length));
    env->ReleaseStringUTFChars(playerId, utf);
    if (!misfits::isValidNetworkPlayerId(event.playerId)) return;
    std::lock_guard<std::mutex> lock(misfits::gNetworkEventMutex);
    if (misfits::gNetworkEvents.size() >= 256) {
        misfits::gNetworkEvents.pop_front();
    }
    misfits::gNetworkEvents.push_back(std::move(event));
}

extern "C" JNIEXPORT void JNICALL android_main(struct android_app* app) {
    misfits::QuestVrApp state{};
    state.app = app;
    app->userData = &state;
    app->onAppCmd = misfits::handleAppCmd;

    std::string internalDir = (app->activity && app->activity->internalDataPath)
        ? app->activity->internalDataPath
        : "/data/local/tmp";

    misfits::initEglContext(state);
    state.renderer.initialize();
    state.battleEngine.initialize(internalDir);
    const bool visualAssetsLoaded = misfits::loadPackagedVisualAssets(state);
    state.battleEngine.setExternalVisualAssetsEnabled(visualAssetsLoaded);
    misfits::initializeWeurBackend(state);
    misfits::initOpenXrRuntime(state);

    state.lastTimeSec = misfits::getMonotonicSeconds();

    while (app->destroyRequested == 0) {
        int events = 0;
        android_poll_source* source = nullptr;
        int timeoutMs = (state.resumed || state.sessionRunning) ? 0 : 250;

        while (ALooper_pollAll(timeoutMs, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source != nullptr) {
                source->process(app, source);
            }
            if (app->destroyRequested != 0) break;
            timeoutMs = 0;
        }

        double now = misfits::getMonotonicSeconds();
        float dt = static_cast<float>(now - state.lastTimeSec);
        state.lastTimeSec = now;
        state.elapsedSec += dt;

        if (state.openXrActive) {
            misfits::renderOpenXrStereoFrame(state, dt);
        } else if (state.resumed && state.windowReady) {
            misfits::renderFallbackSimulatorFrame(state, dt);
        }
    }

    misfits::shutdownWeurBackend(state);
    state.renderer.shutdown();
}
#endif // defined(__ANDROID__)
