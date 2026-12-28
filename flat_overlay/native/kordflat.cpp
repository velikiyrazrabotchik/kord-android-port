#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <link.h>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#define LOG_TAG "KordFlat"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

// Verified RVAs for Kord 0.5.5 (versionCode 6) arm64-v8a libil2cpp.so
constexpr uintptr_t RVA_s_GlobalMetadata             = 0x32a2c38;
constexpr uintptr_t RVA_Player_Update                = 0x157f468; // 16-byte wrapper -> gc::cia
constexpr uintptr_t RVA_Player_cia                   = 0x157f478;
constexpr uintptr_t RVA_TrackedPoseDriver_Perform    = 0x2bb1250;
constexpr uintptr_t RVA_RealtimeAvatar_mi            = 0x1497e10; // Svyaz.RealtimeAvatar::mi
constexpr uintptr_t RVA_Realtime_TypeInfo            = 0x3139af8; // Svyaz.Realtime Il2CppClass*
constexpr uintptr_t RVA_Realtime_Connect             = 0x1483f80; // Svyaz.Realtime::kr()
constexpr uintptr_t RVA_Realtime_Disconnect          = 0x14856cc; // Svyaz.Realtime::kyh()

// UnityEngine.XR.InputDevices cached icall function pointers in .bss
constexpr uintptr_t RVA_XR_GetDeviceAtXRNode_icall   = 0x32a1810;
constexpr uintptr_t RVA_XR_TryGetFeature_bool_icall  = 0x32a1830;
constexpr uintptr_t RVA_XR_TryGetFeature_float_icall = 0x32a1838;
constexpr uintptr_t RVA_XR_TryGetFeature_vec2_icall  = 0x32a1840;
constexpr uintptr_t RVA_XR_IsDeviceValid_icall       = 0x32a1848;

// UnityEngine managed methods (AAPCS64 HFA ABI verified from disassembly)
constexpr uintptr_t RVA_Object_op_Implicit           = 0x2cf3008;
constexpr uintptr_t RVA_Component_get_transform      = 0x2ced1f8;
constexpr uintptr_t RVA_Transform_get_position       = 0x2cf8db0;
constexpr uintptr_t RVA_Transform_set_position       = 0x2cf8e50;
constexpr uintptr_t RVA_Transform_get_rotation       = 0x2cf7898;
constexpr uintptr_t RVA_Transform_set_localPosition  = 0x2cf8464;
constexpr uintptr_t RVA_Transform_set_localRotation  = 0x2cf9054;
constexpr uintptr_t RVA_Transform_get_localScale     = 0x2cf9384;
constexpr uintptr_t RVA_Transform_set_localScale     = 0x2cf9424;
constexpr uintptr_t RVA_Transform_SetPosAndRot       = 0x2cf97d8;
constexpr uintptr_t RVA_Rigidbody_get_velocity       = 0x2d28208;
constexpr uintptr_t RVA_Rigidbody_set_velocity       = 0x2d282a8;
constexpr uintptr_t RVA_Rigidbody_get_isKinematic    = 0x2d286dc;
constexpr uintptr_t RVA_Time_get_deltaTime           = 0x2cf53e8;
constexpr uintptr_t RVA_Physics_Raycast              = 0x2d24ca4;

// GorillaLocomotion.Player (obfuscated class .gc) field offsets
constexpr uintptr_t OFF_Player_headCollider          = 0x20;
constexpr uintptr_t OFF_Player_bodyCollider          = 0x28;
constexpr uintptr_t OFF_Player_rightHandTransform    = 0x40;
constexpr uintptr_t OFF_Player_leftHandTransform     = 0x48;
constexpr uintptr_t OFF_Player_rigidbody             = 0x78;
constexpr uintptr_t OFF_Player_locomotionLayers      = 0xf4;
constexpr uintptr_t OFF_Player_wasLeftTouching       = 0xf8;
constexpr uintptr_t OFF_Player_wasRightTouching      = 0xf9;
constexpr uintptr_t OFF_Player_disableMovement       = 0xfa;
constexpr uintptr_t OFF_Player_ai                    = 0xfb;

// Svyaz.RealtimeAvatar & .LocalPlayer field offsets
constexpr uintptr_t OFF_Avatar_head                  = 0x30;
constexpr uintptr_t OFF_Avatar_leftHand              = 0x38;
constexpr uintptr_t OFF_Avatar_rightHand             = 0x40;
constexpr uintptr_t OFF_Avatar_localPlayer           = 0x48;
constexpr uintptr_t OFF_LocalPlayer_root             = 0x10;
constexpr uintptr_t OFF_LocalPlayer_head             = 0x18;
constexpr uintptr_t OFF_LocalPlayer_leftHand         = 0x20;
constexpr uintptr_t OFF_LocalPlayer_rightHand        = 0x28;

// Button bitmask shared with KordHudView / KordBridge
constexpr int32_t BTN_JUMP    = 1 << 0;
constexpr int32_t BTN_SPRINT  = 1 << 1;
constexpr int32_t BTN_LHAND   = 1 << 2;
constexpr int32_t BTN_RHAND   = 1 << 3;
constexpr int32_t BTN_MENU    = 1 << 4;
constexpr int32_t BTN_TRIGGER = 1 << 5;

// Server-safe Secret Menu self-avatar FX bitmask:
// All effects stay strictly within normal VR physical reach (<= 0.90m arms, <= 0.22m head Y)
// and never modify gravity/flight physics so they will not trip server anti-cheat.
constexpr int32_t FX_HEAD_180      = 1 << 0;  // Owl head facing backward 180 deg
constexpr int32_t FX_HEAD_UPSIDE   = 1 << 1;  // Upside-down head (roll 180)
constexpr int32_t FX_HEAD_SPIN     = 1 << 2;  // Exorcist 360 spinning head
constexpr int32_t FX_NECK_BREAK    = 1 << 3;  // Broken neck 95 deg tilt + twitch
constexpr int32_t FX_BOBBLEHEAD    = 1 << 4;  // Rhythmic bobblehead nod & sway
constexpr int32_t FX_TWISTED_ARMS  = 1 << 5;  // Swapped & inverted pretzel arms behind back
constexpr int32_t FX_HELICOPTER    = 1 << 6;  // Helicopter propeller spinning arms (safe 0.85m radius)
constexpr int32_t FX_TPOSE         = 1 << 7;  // Classic meme T-Pose (safe 0.88m reach)
constexpr int32_t FX_NARUTO_RUN    = 1 << 8;  // Naruto run arms swept back
constexpr int32_t FX_WAVE          = 1 << 9;  // Friendly double-hand wave overhead
constexpr int32_t FX_CLAP          = 1 << 10; // Rhythmic clapping in front
constexpr int32_t FX_FLAIL         = 1 << 11; // Panic flailing arms + head shake
constexpr int32_t FX_DANCE         = 1 << 12; // Rhythmic bob / squat dance (safe +-0.16m)
constexpr int32_t FX_SPIN_BODY     = 1 << 13; // Whole avatar spinning like a top
constexpr int32_t FX_GLITCH        = 1 << 14; // Safe-radius high-freq jitter shake
constexpr int32_t FX_SELFIE_CAM    = 1 << 15; // Local-only front mirror camera
constexpr int32_t FX_THIRD_PERSON  = 1 << 16; // Local-only 3rd person camera
constexpr int32_t FX_INVERT_CAM    = 1 << 17; // Local-only upside-down camera

constexpr uint64_t kFakeDeviceMagicMask = 0xFFFFFFFF00000000ULL;
constexpr uint64_t kFakeDeviceMagic     = 0x4B4F524400000000ULL; // "KORD"
constexpr float kPi                     = 3.14159265358979323846f;
constexpr float kDeg2Rad                = kPi / 180.0f;

struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
struct Quat { float x, y, z, w; };

struct Il2CppString {
    void* klass;
    void* monitor;
    int32_t length;
    uint16_t chars[1];
};

// Function pointer typedefs
using Fn_Player_cia             = void (*)(void* self);
using Fn_Void_Self              = void (*)(void* self);
using Fn_Object_op_Implicit     = uint8_t (*)(void* obj, void* methodInfo);
using Fn_Component_get_transform= void* (*)(void* comp, void* methodInfo);
using Fn_Transform_get_position = Vec3 (*)(void* tr, void* methodInfo);
using Fn_Transform_set_position = void (*)(void* tr, Vec3 v, void* methodInfo);
using Fn_Transform_get_rotation = Quat (*)(void* tr, void* methodInfo);
using Fn_Transform_set_localPos = void (*)(void* tr, Vec3 v, void* methodInfo);
using Fn_Transform_set_localRot = void (*)(void* tr, Quat q, void* methodInfo);
using Fn_Transform_get_scale    = Vec3 (*)(void* tr, void* methodInfo);
using Fn_Transform_set_scale    = void (*)(void* tr, Vec3 v, void* methodInfo);
using Fn_Transform_SetPosAndRot = void (*)(void* tr, Vec3 pos, Quat rot, void* methodInfo);
using Fn_Rigidbody_get_velocity = Vec3 (*)(void* rb, void* methodInfo);
using Fn_Rigidbody_set_velocity = void (*)(void* rb, Vec3 v, void* methodInfo);
using Fn_Rigidbody_isKinematic  = uint8_t (*)(void* rb, void* methodInfo);
using Fn_Time_get_deltaTime     = float (*)(void* methodInfo);
using Fn_Physics_Raycast        = uint8_t (*)(Vec3 origin, Vec3 dir, float maxDist, int32_t layerMask, void* methodInfo);

// Globals
std::atomic<uintptr_t> g_il2cppBase{0};
std::atomic<bool> g_hooksInstalled{false};
std::atomic<bool> g_watcherStarted{false};

// Input state (written from Android UI thread, read from UnityMain thread)
std::atomic<float> g_moveX{0.0f};
std::atomic<float> g_moveY{0.0f};
std::atomic<int32_t> g_buttons{0};
std::atomic<int32_t> g_fxMask{0};
std::atomic<int32_t> g_accumYawMdeg{0};
std::atomic<int32_t> g_accumPitchMdeg{0};
std::atomic<bool> g_resetCamReq{false};
std::atomic<bool> g_reconnectReq{false};

// UnityMain-thread state
float g_yawDeg = 0.0f;
float g_pitchDeg = 0.0f;
float g_leftReach = 0.0f;
float g_rightReach = 0.0f;
float g_walkPhase = 0.0f;
float g_fxTime = 0.0f;
float g_coyoteTimer = 0.0f;
float g_jumpBuffer = 0.0f;
float g_wallJumpCooldown = 0.0f;
int g_stillYFrames = 0;
bool g_prevJumpDown = false;
uint64_t g_frameCount = 0;
bool g_xrIcallsHooked = false;
uint32_t g_rngState = 0x1337C0DEu;

bool g_hasTruePose = false;
Vec3 g_trueHeadPos = {0, 0, 0};
Quat g_trueHeadRot = {0, 0, 0, 1};

// Debug snapshot
std::atomic<float> g_dbgPosX{0.0f};
std::atomic<float> g_dbgPosY{0.0f};
std::atomic<float> g_dbgPosZ{0.0f};
std::atomic<bool> g_dbgGrounded{false};

template <typename T>
inline T resolveFn(uintptr_t base, uintptr_t rva) {
    return reinterpret_cast<T>(base + rva);
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline Vec3 vAdd(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static inline Vec3 vSub(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static inline Vec3 vScale(Vec3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
static inline Vec3 lerpVec3(Vec3 a, Vec3 b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

static inline Vec3 clampDistFrom(Vec3 origin, Vec3 pt, float maxDist) {
    Vec3 d = vSub(pt, origin);
    float len2 = d.x * d.x + d.y * d.y + d.z * d.z;
    if (len2 > maxDist * maxDist && len2 > 1e-6f) {
        float s = maxDist / sqrtf(len2);
        return vAdd(origin, vScale(d, s));
    }
    return pt;
}

static inline Quat qMul(Quat a, Quat b) {
    return {
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
    };
}

static inline Quat qAxisAngle(float ax, float ay, float az, float deg) {
    float h = deg * kDeg2Rad * 0.5f;
    float s = sinf(h);
    return { ax * s, ay * s, az * s, cosf(h) };
}

static inline Quat quatFromEuler(float pitchDeg, float yawDeg, float rollDeg) {
    Quat qy = qAxisAngle(0.0f, 1.0f, 0.0f, yawDeg);
    Quat qx = qAxisAngle(1.0f, 0.0f, 0.0f, pitchDeg);
    Quat qz = qAxisAngle(0.0f, 0.0f, 1.0f, rollDeg);
    return qMul(qMul(qy, qx), qz);
}

static inline Vec3 qRotate(Quat q, Vec3 v) {
    float tx = 2.0f * (q.y * v.z - q.z * v.y);
    float ty = 2.0f * (q.z * v.x - q.x * v.z);
    float tz = 2.0f * (q.x * v.y - q.y * v.x);
    return {
        v.x + q.w * tx + (q.y * tz - q.z * ty),
        v.y + q.w * ty + (q.z * tx - q.x * tz),
        v.z + q.w * tz + (q.x * ty - q.y * tx)
    };
}

static inline float randSigned() {
    g_rngState = g_rngState * 1664525u + 1013904223u;
    int32_t s = static_cast<int32_t>((g_rngState >> 8) & 0xFFFF) - 32768;
    return static_cast<float>(s) / 32768.0f;
}

static bool strEqualsAscii(const Il2CppString* s, const char* ascii) {
    if (!s || !ascii) return false;
    int32_t len = s->length;
    if (len < 0 || len > 128) return false;
    for (int32_t i = 0; i < len; ++i) {
        char c = ascii[i];
        if (c == '\0' || s->chars[i] != static_cast<uint16_t>(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    return ascii[len] == '\0';
}

// --- Virtual XR InputDevices icall hooks ---
static uint64_t Hook_XR_GetDeviceAtXRNode(int32_t node) {
    if (node >= 0 && node <= 9) {
        return kFakeDeviceMagic | static_cast<uint64_t>(static_cast<uint32_t>(node));
    }
    return ~0ULL;
}

static uint8_t Hook_XR_IsDeviceValid(uint64_t deviceId) {
    return ((deviceId & kFakeDeviceMagicMask) == kFakeDeviceMagic) ? 1 : 0;
}

static uint8_t Hook_XR_TryGetFeatureValue_bool(uint64_t deviceId, void* usagePtr, uint8_t* outVal) {
    if (!outVal) return 0;
    *outVal = 0;
    if ((deviceId & kFakeDeviceMagicMask) != kFakeDeviceMagic) return 0;

    uint32_t node = static_cast<uint32_t>(deviceId & 0xFFFFFFFFULL);
    auto* usage = reinterpret_cast<const Il2CppString*>(usagePtr);
    int32_t btns = g_buttons.load(std::memory_order_relaxed);

    if (strEqualsAscii(usage, "IsTracked") || strEqualsAscii(usage, "UserPresence")) {
        *outVal = 1;
        return 1;
    }
    if (strEqualsAscii(usage, "MenuButton")) {
        *outVal = (node == 4 && (btns & BTN_MENU)) ? 1 : 0;
        return 1;
    }
    if (strEqualsAscii(usage, "TriggerButton")) {
        if (node == 4) *outVal = (btns & BTN_LHAND) ? 1 : 0;
        else if (node == 5) *outVal = (btns & (BTN_RHAND | BTN_TRIGGER)) ? 1 : 0;
        return 1;
    }
    if (strEqualsAscii(usage, "GripButton")) {
        if (node == 4) *outVal = (btns & BTN_LHAND) ? 1 : 0;
        else if (node == 5) *outVal = (btns & BTN_RHAND) ? 1 : 0;
        return 1;
    }
    if (strEqualsAscii(usage, "PrimaryButton") ||
        strEqualsAscii(usage, "SecondaryButton") ||
        strEqualsAscii(usage, "Primary2DAxisClick")) {
        *outVal = 0;
        return 1;
    }
    return 0;
}

static uint8_t Hook_XR_TryGetFeatureValue_float(uint64_t deviceId, void* usagePtr, float* outVal) {
    if (!outVal) return 0;
    *outVal = 0.0f;
    if ((deviceId & kFakeDeviceMagicMask) != kFakeDeviceMagic) return 0;

    uint32_t node = static_cast<uint32_t>(deviceId & 0xFFFFFFFFULL);
    auto* usage = reinterpret_cast<const Il2CppString*>(usagePtr);
    int32_t btns = g_buttons.load(std::memory_order_relaxed);

    if (strEqualsAscii(usage, "Grip")) {
        if (node == 4) *outVal = (btns & BTN_LHAND) ? 1.0f : 0.0f;
        else if (node == 5) *outVal = (btns & BTN_RHAND) ? 1.0f : 0.0f;
        return 1;
    }
    if (strEqualsAscii(usage, "Trigger")) {
        if (node == 4) *outVal = (btns & BTN_LHAND) ? 1.0f : 0.0f;
        else if (node == 5) *outVal = (btns & (BTN_RHAND | BTN_TRIGGER)) ? 1.0f : 0.0f;
        return 1;
    }
    return 0;
}

static uint8_t Hook_XR_TryGetFeatureValue_vec2(uint64_t deviceId, void* usagePtr, Vec2* outVal) {
    if (!outVal) return 0;
    outVal->x = 0.0f;
    outVal->y = 0.0f;
    if ((deviceId & kFakeDeviceMagicMask) != kFakeDeviceMagic) return 0;

    auto* usage = reinterpret_cast<const Il2CppString*>(usagePtr);
    if (strEqualsAscii(usage, "Primary2DAxis") || strEqualsAscii(usage, "Secondary2DAxis")) {
        return 1;
    }
    return 0;
}

static void installXrIcallHooks(uintptr_t base) {
    *reinterpret_cast<void**>(base + RVA_XR_GetDeviceAtXRNode_icall)   = reinterpret_cast<void*>(&Hook_XR_GetDeviceAtXRNode);
    *reinterpret_cast<void**>(base + RVA_XR_IsDeviceValid_icall)       = reinterpret_cast<void*>(&Hook_XR_IsDeviceValid);
    *reinterpret_cast<void**>(base + RVA_XR_TryGetFeature_bool_icall)  = reinterpret_cast<void*>(&Hook_XR_TryGetFeatureValue_bool);
    *reinterpret_cast<void**>(base + RVA_XR_TryGetFeature_float_icall) = reinterpret_cast<void*>(&Hook_XR_TryGetFeatureValue_float);
    *reinterpret_cast<void**>(base + RVA_XR_TryGetFeature_vec2_icall)  = reinterpret_cast<void*>(&Hook_XR_TryGetFeatureValue_vec2);
    if (!g_xrIcallsHooked) {
        g_xrIcallsHooked = true;
        LOGI("Virtual XR InputDevice icall hooks installed");
    }
}

// Clean standard reconnect via Svyaz.Realtime.Instance (respects all server checks/bans)
static void triggerCleanReconnect(uintptr_t base, Fn_Object_op_Implicit fnObjValid) {
    void* rtClass = *reinterpret_cast<void**>(base + RVA_Realtime_TypeInfo);
    if (!rtClass) {
        LOGW("Reconnect: Svyaz.Realtime TypeInfo not initialized yet");
        return;
    }
    void* staticFields = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(rtClass) + 0xb8);
    if (!staticFields) return;
    void* rt = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(staticFields) + 0x18);
    if (!rt || !fnObjValid(rt, nullptr)) {
        LOGW("Reconnect: Svyaz.Realtime instance is null");
        return;
    }
    auto fnDisconnect = resolveFn<Fn_Void_Self>(base, RVA_Realtime_Disconnect);
    auto fnConnect    = resolveFn<Fn_Void_Self>(base, RVA_Realtime_Connect);
    uint8_t connected = *reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(rt) + 0xa0);
    LOGI("Reconnect requested (was connected=%d)", connected ? 1 : 0);
    if (connected) {
        fnDisconnect(rt);
    }
    fnConnect(rt);
}

// --- Networked Local Avatar Pose Hook (Svyaz.RealtimeAvatar::mi @ 0x1497e10) ---
static void Hook_RealtimeAvatar_mi(void* avatar) {
    if (!avatar) return;
    uintptr_t base = g_il2cppBase.load(std::memory_order_acquire);
    if (!base) return;

    uintptr_t avAddr = reinterpret_cast<uintptr_t>(avatar);
    void* lp = *reinterpret_cast<void**>(avAddr + OFF_Avatar_localPlayer);
    if (!lp) return;

    auto fnObjValid     = resolveFn<Fn_Object_op_Implicit>(base, RVA_Object_op_Implicit);
    auto fnGetTransform = resolveFn<Fn_Component_get_transform>(base, RVA_Component_get_transform);
    auto fnGetPos       = resolveFn<Fn_Transform_get_position>(base, RVA_Transform_get_position);
    auto fnGetRot       = resolveFn<Fn_Transform_get_rotation>(base, RVA_Transform_get_rotation);
    auto fnGetScale     = resolveFn<Fn_Transform_get_scale>(base, RVA_Transform_get_localScale);
    auto fnSetScale     = resolveFn<Fn_Transform_set_scale>(base, RVA_Transform_set_localScale);
    auto fnSetPosAndRot = resolveFn<Fn_Transform_SetPosAndRot>(base, RVA_Transform_SetPosAndRot);

    uintptr_t lpAddr = reinterpret_cast<uintptr_t>(lp);
    void* lpRoot  = *reinterpret_cast<void**>(lpAddr + OFF_LocalPlayer_root);
    void* lpHead  = *reinterpret_cast<void**>(lpAddr + OFF_LocalPlayer_head);
    void* lpLeft  = *reinterpret_cast<void**>(lpAddr + OFF_LocalPlayer_leftHand);
    void* lpRight = *reinterpret_cast<void**>(lpAddr + OFF_LocalPlayer_rightHand);

    void* avHead  = *reinterpret_cast<void**>(avAddr + OFF_Avatar_head);
    void* avLeft  = *reinterpret_cast<void**>(avAddr + OFF_Avatar_leftHand);
    void* avRight = *reinterpret_cast<void**>(avAddr + OFF_Avatar_rightHand);

    if (lpRoot && fnObjValid(lpRoot, nullptr)) {
        void* avRoot = fnGetTransform(avatar, nullptr);
        if (avRoot && fnObjValid(avRoot, nullptr)) {
            Vec3 rp  = fnGetPos(lpRoot, nullptr);
            Quat rr  = fnGetRot(lpRoot, nullptr);
            Vec3 rsc = fnGetScale(lpRoot, nullptr);
            fnSetPosAndRot(avRoot, rp, rr, nullptr);
            fnSetScale(avRoot, rsc, nullptr);
        }
    }

    bool hasHead  = (avHead && fnObjValid(avHead, nullptr) && lpHead && fnObjValid(lpHead, nullptr));
    bool hasLeft  = (avLeft && fnObjValid(avLeft, nullptr) && lpLeft && fnObjValid(lpLeft, nullptr));
    bool hasRight = (avRight && fnObjValid(avRight, nullptr) && lpRight && fnObjValid(lpRight, nullptr));

    Vec3 baseHeadPos = hasHead ? (g_hasTruePose ? g_trueHeadPos : fnGetPos(lpHead, nullptr)) : Vec3{0, 0, 0};
    Vec3 hPos = baseHeadPos;
    Quat hRot = hasHead ? (g_hasTruePose ? g_trueHeadRot : fnGetRot(lpHead, nullptr)) : Quat{0, 0, 0, 1};
    Vec3 lPos = hasLeft ? fnGetPos(lpLeft, nullptr) : hPos;
    Quat lRot = hasLeft ? fnGetRot(lpLeft, nullptr) : hRot;
    Vec3 rPos = hasRight ? fnGetPos(lpRight, nullptr) : hPos;
    Quat rRot = hasRight ? fnGetRot(lpRight, nullptr) : hRot;

    int32_t fx = g_fxMask.load(std::memory_order_relaxed);
    if (fx != 0 && hasHead) {
        float t = g_fxTime;

        float yRad = g_yawDeg * kDeg2Rad;
        if (fx & FX_SPIN_BODY) {
            yRad += t * 8.0f;
            Quat spinQ = qAxisAngle(0.0f, 1.0f, 0.0f, t * 460.0f);
            hRot = qMul(spinQ, hRot);
            lPos = vAdd(hPos, qRotate(spinQ, vSub(lPos, hPos)));
            rPos = vAdd(hPos, qRotate(spinQ, vSub(rPos, hPos)));
            lRot = qMul(spinQ, lRot);
            rRot = qMul(spinQ, rRot);
        }
        float sy = sinf(yRad), cy = cosf(yRad);
        Vec3 fwd   = { sy, 0.0f, cy };
        Vec3 right = { cy, 0.0f, -sy };
        Quat flatFacing = qAxisAngle(0.0f, 1.0f, 0.0f, yRad / kDeg2Rad);

        // Gentle rhythmic dance within safe +-0.15m head offset
        if (fx & FX_DANCE) {
            float bob  = sinf(t * 9.0f);
            float side = cosf(t * 4.5f);
            hPos.y += bob * 0.14f;
            hPos = vAdd(hPos, vScale(right, side * 0.12f));
            lPos = vAdd(hPos, vAdd(vScale(right, -0.38f), vAdd(vScale(fwd, 0.30f), Vec3{0, 0.18f + bob * 0.25f, 0})));
            rPos = vAdd(hPos, vAdd(vScale(right,  0.38f), vAdd(vScale(fwd, 0.30f), Vec3{0, 0.18f - bob * 0.25f, 0})));
            hRot = qMul(hRot, qAxisAngle(0.0f, 0.0f, 1.0f, side * 26.0f));
        }

        // Arm / IK poses (strictly within safe <= 0.90m VR reach!)
        if (fx & FX_TPOSE) {
            lPos = vAdd(hPos, vAdd(vScale(right, -0.88f), Vec3{0, -0.05f, 0}));
            rPos = vAdd(hPos, vAdd(vScale(right,  0.88f), Vec3{0, -0.05f, 0}));
            lRot = qMul(flatFacing, qAxisAngle(0.0f, 0.0f, 1.0f,  90.0f));
            rRot = qMul(flatFacing, qAxisAngle(0.0f, 0.0f, 1.0f, -90.0f));
        } else if (fx & FX_HELICOPTER) {
            float ang = t * 13.0f;
            float rad = 0.85f;
            float ca = cosf(ang), sa = sinf(ang);
            Vec3 armDir = vAdd(vScale(right, ca * rad), vScale(fwd, sa * rad));
            lPos = vAdd(hPos, vAdd(armDir, Vec3{0, 0.18f, 0}));
            rPos = vAdd(hPos, vAdd(vScale(armDir, -1.0f), Vec3{0, 0.18f, 0}));
            lRot = qAxisAngle(0.0f, 1.0f, 0.0f, ang / kDeg2Rad);
            rRot = qAxisAngle(0.0f, 1.0f, 0.0f, ang / kDeg2Rad + 180.0f);
        } else if (fx & FX_NARUTO_RUN) {
            lPos = vAdd(hPos, vAdd(vScale(right, -0.32f), vAdd(vScale(fwd, -0.68f), Vec3{0, -0.10f, 0})));
            rPos = vAdd(hPos, vAdd(vScale(right,  0.32f), vAdd(vScale(fwd, -0.68f), Vec3{0, -0.10f, 0})));
            lRot = qMul(flatFacing, quatFromEuler(45.0f, 180.0f, 0.0f));
            rRot = qMul(flatFacing, quatFromEuler(45.0f, 180.0f, 0.0f));
            hRot = qMul(hRot, qAxisAngle(1.0f, 0.0f, 0.0f, 22.0f));
        } else if (fx & FX_WAVE) {
            float w = sinf(t * 11.0f);
            lPos = vAdd(hPos, vAdd(vScale(right, -0.40f + w * 0.18f), vAdd(vScale(fwd, 0.25f), Vec3{0, 0.42f, 0})));
            rPos = vAdd(hPos, vAdd(vScale(right,  0.40f - w * 0.18f), vAdd(vScale(fwd, 0.25f), Vec3{0, 0.42f, 0})));
            lRot = qMul(flatFacing, qAxisAngle(0.0f, 0.0f, 1.0f,  w * 35.0f));
            rRot = qMul(flatFacing, qAxisAngle(0.0f, 0.0f, 1.0f, -w * 35.0f));
        } else if (fx & FX_CLAP) {
            float c = 0.04f + fabsf(sinf(t * 9.0f)) * 0.34f;
            lPos = vAdd(hPos, vAdd(vScale(right, -c), vAdd(vScale(fwd, 0.48f), Vec3{0, -0.06f, 0})));
            rPos = vAdd(hPos, vAdd(vScale(right,  c), vAdd(vScale(fwd, 0.48f), Vec3{0, -0.06f, 0})));
            lRot = qMul(flatFacing, qAxisAngle(0.0f, 1.0f, 0.0f,  90.0f));
            rRot = qMul(flatFacing, qAxisAngle(0.0f, 1.0f, 0.0f, -90.0f));
        } else if (fx & FX_FLAIL) {
            float f1 = sinf(t * 18.0f);
            float f2 = cosf(t * 15.0f);
            lPos = vAdd(hPos, vAdd(vScale(right, -0.35f + f2 * 0.20f), vAdd(vScale(fwd, 0.55f), Vec3{0, 0.18f + f1 * 0.32f, 0})));
            rPos = vAdd(hPos, vAdd(vScale(right,  0.35f - f1 * 0.20f), vAdd(vScale(fwd, 0.55f), Vec3{0, 0.18f - f2 * 0.32f, 0})));
            lRot = qMul(lRot, qAxisAngle(1.0f, 0.0f, 0.0f, f1 * 110.0f));
            rRot = qMul(rRot, qAxisAngle(1.0f, 0.0f, 0.0f, f2 * 110.0f));
            hRot = qMul(hRot, qAxisAngle(0.0f, 1.0f, 0.0f, f1 * 32.0f));
        }

        if (fx & FX_TWISTED_ARMS) {
            // Swap left & right hands behind back within safe 0.65m radius + invert wrists
            Vec3 newL = vAdd(hPos, vAdd(vScale(right,  0.42f), vAdd(vScale(fwd, -0.38f), Vec3{0,  0.10f, 0})));
            Vec3 newR = vAdd(hPos, vAdd(vScale(right, -0.42f), vAdd(vScale(fwd, -0.38f), Vec3{0, -0.10f, 0})));
            lPos = newL;
            rPos = newR;
            lRot = qMul(rRot, quatFromEuler(180.0f, 180.0f, 180.0f));
            rRot = qMul(lRot, quatFromEuler(180.0f, 180.0f, 180.0f));
        }

        // Pure head-rotation effects (zero position drift!)
        if (fx & FX_HEAD_180) {
            hRot = qMul(hRot, qAxisAngle(0.0f, 1.0f, 0.0f, 180.0f));
        }
        if (fx & FX_HEAD_UPSIDE) {
            hRot = qMul(hRot, qAxisAngle(0.0f, 0.0f, 1.0f, 180.0f));
        }
        if (fx & FX_HEAD_SPIN) {
            hRot = qMul(hRot, qAxisAngle(0.0f, 1.0f, 0.0f, t * 500.0f));
        }
        if (fx & FX_NECK_BREAK) {
            float twitch = sinf(t * 25.0f) * 14.0f;
            hRot = qMul(hRot, quatFromEuler(35.0f, twitch, 95.0f));
        }
        if (fx & FX_BOBBLEHEAD) {
            float nod  = sinf(t * 14.0f) * 38.0f;
            float roll = cosf(t * 11.0f) * 32.0f;
            hRot = qMul(hRot, quatFromEuler(nod, 0.0f, roll));
        }

        // Safe-radius glitch jitter (strong visual rotation chaos, tiny +-0.08m pos jitter)
        if (fx & FX_GLITCH) {
            hPos.x += randSigned() * 0.05f;
            hPos.y += randSigned() * 0.05f;
            hPos.z += randSigned() * 0.05f;
            lPos.x += randSigned() * 0.14f;
            lPos.y += randSigned() * 0.14f;
            lPos.z += randSigned() * 0.14f;
            rPos.x += randSigned() * 0.14f;
            rPos.y += randSigned() * 0.14f;
            rPos.z += randSigned() * 0.14f;
            hRot = qMul(hRot, quatFromEuler(randSigned() * 65.0f, randSigned() * 90.0f, randSigned() * 65.0f));
            lRot = qMul(lRot, quatFromEuler(randSigned() * 140.0f, randSigned() * 140.0f, randSigned() * 140.0f));
            rRot = qMul(rRot, quatFromEuler(randSigned() * 140.0f, randSigned() * 140.0f, randSigned() * 140.0f));
        }

        // Final hard safety clamp: keep head within 0.25m of true head and hands within 1.05m
        hPos = clampDistFrom(baseHeadPos, hPos, 0.25f);
        lPos = clampDistFrom(hPos, lPos, 1.05f);
        rPos = clampDistFrom(hPos, rPos, 1.05f);
    }

    if (hasHead)  fnSetPosAndRot(avHead,  hPos, hRot, nullptr);
    if (hasLeft)  fnSetPosAndRot(avLeft,  lPos, lRot, nullptr);
    if (hasRight) fnSetPosAndRot(avRight, rPos, rRot, nullptr);
}

// --- Main per-frame hook replacing GorillaLocomotion.Player::Update (0x157f468) ---
static void Hook_Player_Update(void* player, void* /*methodInfo*/) {
    if (!player) return;

    uint8_t isAi = *reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(player) + OFF_Player_ai);
    if (isAi != 0) return;

    uintptr_t base = g_il2cppBase.load(std::memory_order_acquire);
    if (!base) return;

    if ((g_frameCount & 0x3F) == 0 || !g_xrIcallsHooked) {
        installXrIcallHooks(base);
    }

    auto fnPlayerCia      = resolveFn<Fn_Player_cia>(base, RVA_Player_cia);
    auto fnObjValid       = resolveFn<Fn_Object_op_Implicit>(base, RVA_Object_op_Implicit);
    auto fnGetTransform   = resolveFn<Fn_Component_get_transform>(base, RVA_Component_get_transform);
    auto fnGetPos         = resolveFn<Fn_Transform_get_position>(base, RVA_Transform_get_position);
    auto fnSetPos         = resolveFn<Fn_Transform_set_position>(base, RVA_Transform_set_position);
    auto fnSetLocalPos    = resolveFn<Fn_Transform_set_localPos>(base, RVA_Transform_set_localPosition);
    auto fnSetLocalRot    = resolveFn<Fn_Transform_set_localRot>(base, RVA_Transform_set_localRotation);
    auto fnGetVel         = resolveFn<Fn_Rigidbody_get_velocity>(base, RVA_Rigidbody_get_velocity);
    auto fnSetVel         = resolveFn<Fn_Rigidbody_set_velocity>(base, RVA_Rigidbody_set_velocity);
    auto fnIsKinematic    = resolveFn<Fn_Rigidbody_isKinematic>(base, RVA_Rigidbody_get_isKinematic);
    auto fnDeltaTime      = resolveFn<Fn_Time_get_deltaTime>(base, RVA_Time_get_deltaTime);
    auto fnRaycast        = resolveFn<Fn_Physics_Raycast>(base, RVA_Physics_Raycast);

    // Handle manual clean reconnect request on UnityMain thread
    if (g_reconnectReq.exchange(false, std::memory_order_acq_rel)) {
        triggerCleanReconnect(base, fnObjValid);
    }

    uintptr_t pAddr = reinterpret_cast<uintptr_t>(player);
    void* headCollider       = *reinterpret_cast<void**>(pAddr + OFF_Player_headCollider);
    void* bodyCollider       = *reinterpret_cast<void**>(pAddr + OFF_Player_bodyCollider);
    void* rightHandTransform = *reinterpret_cast<void**>(pAddr + OFF_Player_rightHandTransform);
    void* leftHandTransform  = *reinterpret_cast<void**>(pAddr + OFF_Player_leftHandTransform);
    void* rb                 = *reinterpret_cast<void**>(pAddr + OFF_Player_rigidbody);
    int32_t locoLayers       = *reinterpret_cast<int32_t*>(pAddr + OFF_Player_locomotionLayers);
    uint8_t disableMove      = *reinterpret_cast<uint8_t*>(pAddr + OFF_Player_disableMovement);

    float dt = clampf(fnDeltaTime(nullptr), 0.001f, 0.05f);
    g_fxTime += dt;

    int32_t dYawM   = g_accumYawMdeg.exchange(0, std::memory_order_acq_rel);
    int32_t dPitchM = g_accumPitchMdeg.exchange(0, std::memory_order_acq_rel);
    if (g_frameCount == 0) {
        dYawM = 0;
        dPitchM = 0;
    }
    ++g_frameCount;

    if (g_resetCamReq.exchange(false, std::memory_order_acq_rel)) {
        g_pitchDeg = 0.0f;
    }
    int32_t fx = g_fxMask.load(std::memory_order_relaxed);
    float invertSign = (fx & FX_INVERT_CAM) ? -1.0f : 1.0f;
    g_yawDeg += static_cast<float>(dYawM) * 0.001f * invertSign;
    if (g_yawDeg >= 360.0f) g_yawDeg -= 360.0f;
    if (g_yawDeg < 0.0f) g_yawDeg += 360.0f;
    g_pitchDeg = clampf(g_pitchDeg + static_cast<float>(dPitchM) * 0.001f * invertSign, -82.0f, 82.0f);

    float moveX = clampf(g_moveX.load(std::memory_order_relaxed), -1.0f, 1.0f);
    float moveY = clampf(g_moveY.load(std::memory_order_relaxed), -1.0f, 1.0f);
    int32_t btns = g_buttons.load(std::memory_order_relaxed);
    bool jumpDown = (btns & BTN_JUMP) != 0;
    bool sprintOn = (btns & BTN_SPRINT) != 0;
    bool lHandOn  = (btns & BTN_LHAND) != 0;
    bool rHandOn  = (btns & (BTN_RHAND | BTN_TRIGGER)) != 0;

    float yRad = g_yawDeg * kDeg2Rad;
    float pRad = g_pitchDeg * kDeg2Rad;
    float sy = sinf(yRad), cy = cosf(yRad);
    float sp = sinf(pRad), cp = cosf(pRad);

    Vec3 flatFwd   = { sy, 0.0f, cy };
    Vec3 flatRight = { cy, 0.0f, -sy };
    Vec3 camFwd    = { sy * cp, -sp, cy * cp };
    Vec3 camRight  = flatRight;
    Vec3 camUp     = { sy * sp, cp, cy * sp };

    Quat headRot = quatFromEuler(g_pitchDeg, g_yawDeg, 0.0f);
    Quat flatRot = quatFromEuler(0.0f, g_yawDeg, 0.0f);

    void* headTr = nullptr;
    if (headCollider && fnObjValid(headCollider, nullptr)) {
        headTr = fnGetTransform(headCollider, nullptr);
        if (headTr && fnObjValid(headTr, nullptr)) {
            fnSetLocalPos(headTr, { 0.0f, 0.0f, 0.0f }, nullptr);
            fnSetLocalRot(headTr, headRot, nullptr);
        }
    }

    void* bodyTr = nullptr;
    if (bodyCollider && fnObjValid(bodyCollider, nullptr)) {
        bodyTr = fnGetTransform(bodyCollider, nullptr);
        if (bodyTr && fnObjValid(bodyTr, nullptr)) {
            fnSetLocalPos(bodyTr, { 0.0f, -0.24f, -0.06f }, nullptr);
        }
    }

    float reachRate = clampf(dt * 12.0f, 0.0f, 1.0f);
    g_leftReach  += ((lHandOn ? 1.0f : 0.0f) - g_leftReach) * reachRate;
    g_rightReach += ((rHandOn ? 1.0f : 0.0f) - g_rightReach) * reachRate;

    float moveMag = sqrtf(moveX * moveX + moveY * moveY);
    if (moveMag > 0.1f) {
        g_walkPhase += dt * (sprintOn ? 11.5f : 7.5f) * clampf(moveMag, 0.3f, 1.0f);
    }
    float swing = sinf(g_walkPhase) * 0.07f * clampf(moveMag, 0.0f, 1.0f);

    auto placeHand = [&](void* handTr, float sideSign, float reach, float swingAmt) {
        if (!handTr || !fnObjValid(handTr, nullptr)) return;
        Vec3 idlePos = {
            flatRight.x * (0.28f * sideSign) + flatFwd.x * (0.24f + swingAmt),
            -0.22f + fabsf(swingAmt) * 0.35f,
            flatRight.z * (0.28f * sideSign) + flatFwd.z * (0.24f + swingAmt)
        };
        Vec3 extPos = {
            camFwd.x * 0.72f + camRight.x * (0.06f * sideSign) + camUp.x * (-0.05f),
            camFwd.y * 0.72f + camRight.y * (0.06f * sideSign) + camUp.y * (-0.05f),
            camFwd.z * 0.72f + camRight.z * (0.06f * sideSign) + camUp.z * (-0.05f)
        };
        Vec3 pos = lerpVec3(idlePos, extPos, reach);
        fnSetLocalPos(handTr, pos, nullptr);
        fnSetLocalRot(handTr, reach > 0.15f ? headRot : flatRot, nullptr);
    };

    placeHand(leftHandTransform,  -1.0f, g_leftReach,  swing);
    placeHand(rightHandTransform, +1.0f, g_rightReach, -swing);

    *reinterpret_cast<uint8_t*>(pAddr + OFF_Player_wasLeftTouching)  = 0;
    *reinterpret_cast<uint8_t*>(pAddr + OFF_Player_wasRightTouching) = 0;

    fnPlayerCia(player);

    if (headTr && fnObjValid(headTr, nullptr)) {
        g_trueHeadPos = fnGetPos(headTr, nullptr);
        g_trueHeadRot = headRot;
        g_hasTruePose = true;
    }

    // Standard physics movement & jumping (strictly within normal Quest GorillaLocomotion limits!)
    if (!disableMove && rb && fnObjValid(rb, nullptr) && !fnIsKinematic(rb, nullptr)) {
        Vec3 vel = fnGetVel(rb, nullptr);

        bool grounded = false;
        bool wallAhead = false;
        if (g_hasTruePose) {
            Vec3 headPos = g_trueHeadPos;
            g_dbgPosX.store(headPos.x, std::memory_order_relaxed);
            g_dbgPosY.store(headPos.y, std::memory_order_relaxed);
            g_dbgPosZ.store(headPos.z, std::memory_order_relaxed);

            int32_t mask = (locoLayers != 0) ? locoLayers : -1;
            grounded = fnRaycast(headPos, { 0.0f, -1.0f, 0.0f }, 0.76f, mask, nullptr) != 0;
            if (!grounded && mask != -1) {
                grounded = fnRaycast(headPos, { 0.0f, -1.0f, 0.0f }, 0.76f, -1, nullptr) != 0;
            }
            wallAhead = fnRaycast(headPos, flatFwd, 0.68f, mask, nullptr) != 0;
        }

        if (fabsf(vel.y) < 0.06f) {
            if (++g_stillYFrames >= 3) grounded = true;
        } else {
            g_stillYFrames = 0;
        }
        g_dbgGrounded.store(grounded, std::memory_order_relaxed);

        if (grounded) {
            g_coyoteTimer = 0.16f;
        } else if (g_coyoteTimer > 0.0f) {
            g_coyoteTimer -= dt;
        }

        if (jumpDown && !g_prevJumpDown) {
            g_jumpBuffer = 0.14f;
        } else if (g_jumpBuffer > 0.0f) {
            g_jumpBuffer -= dt;
        }
        g_prevJumpDown = jumpDown;

        if (g_wallJumpCooldown > 0.0f) {
            g_wallJumpCooldown -= dt;
        }

        float speed = sprintOn ? 6.8f : 4.5f;
        float desVx = (flatFwd.x * moveY + flatRight.x * moveX) * speed;
        float desVz = (flatFwd.z * moveY + flatRight.z * moveX) * speed;

        float accel = grounded ? 16.0f : 6.5f;
        float blend = clampf(accel * dt, 0.0f, 1.0f);
        vel.x += (desVx - vel.x) * blend;
        vel.z += (desVz - vel.z) * blend;

        if (g_jumpBuffer > 0.0f) {
            if (g_coyoteTimer > 0.0f) {
                vel.y = sprintOn ? 6.8f : 5.6f;
                g_coyoteTimer = 0.0f;
                g_jumpBuffer = 0.0f;
            } else if (wallAhead && g_wallJumpCooldown <= 0.0f) {
                vel.y = 5.4f;
                g_wallJumpCooldown = 0.30f;
                g_jumpBuffer = 0.0f;
            }
        }

        fnSetVel(rb, vel, nullptr);
    }

    // Local-only camera modes AFTER physics & true-pose capture
    if (headTr && fnObjValid(headTr, nullptr)) {
        float roll = (fx & FX_INVERT_CAM) ? 180.0f : 0.0f;
        if (fx & FX_SELFIE_CAM) {
            Vec3 camOff = { flatFwd.x * 1.75f, 0.22f, flatFwd.z * 1.75f };
            Quat camRot = quatFromEuler(8.0f - g_pitchDeg * 0.35f, g_yawDeg + 180.0f, roll);
            fnSetLocalPos(headTr, camOff, nullptr);
            fnSetLocalRot(headTr, camRot, nullptr);
            if (bodyTr && fnObjValid(bodyTr, nullptr) && g_hasTruePose) {
                fnSetPos(bodyTr, { g_trueHeadPos.x, g_trueHeadPos.y - 0.24f, g_trueHeadPos.z }, nullptr);
            }
        } else if (fx & FX_THIRD_PERSON) {
            Vec3 camOff = { -camFwd.x * 2.15f, -camFwd.y * 2.15f + 0.55f, -camFwd.z * 2.15f };
            Quat camRot = quatFromEuler(g_pitchDeg + 8.0f, g_yawDeg, roll);
            fnSetLocalPos(headTr, camOff, nullptr);
            fnSetLocalRot(headTr, camRot, nullptr);
            if (bodyTr && fnObjValid(bodyTr, nullptr) && g_hasTruePose) {
                fnSetPos(bodyTr, { g_trueHeadPos.x, g_trueHeadPos.y - 0.24f, g_trueHeadPos.z }, nullptr);
            }
        } else if (roll != 0.0f) {
            fnSetLocalRot(headTr, quatFromEuler(g_pitchDeg, g_yawDeg, roll), nullptr);
        }
    }

    if (g_frameCount == 1 || (g_frameCount % 300) == 0) {
        LOGI("Flat tick #%llu pos=(%.2f,%.2f,%.2f) yaw=%.1f pitch=%.1f grounded=%d btns=0x%x fx=0x%x",
             static_cast<unsigned long long>(g_frameCount),
             g_dbgPosX.load(), g_dbgPosY.load(), g_dbgPosZ.load(),
             g_yawDeg, g_pitchDeg, g_dbgGrounded.load() ? 1 : 0, btns, fx);
    }
}

// --- Code patching utilities (ARM64) ---
static bool patchCode(uintptr_t addr, const void* bytes, size_t len) {
    long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) pageSize = 4096;
    uintptr_t pageStart = addr & ~(static_cast<uintptr_t>(pageSize) - 1);
    uintptr_t pageEnd   = (addr + len + static_cast<uintptr_t>(pageSize) - 1) & ~(static_cast<uintptr_t>(pageSize) - 1);
    size_t regionLen    = pageEnd - pageStart;

    bool wxOk = (mprotect(reinterpret_cast<void*>(pageStart), regionLen, PROT_READ | PROT_WRITE | PROT_EXEC) == 0);
    if (!wxOk) {
        if (mprotect(reinterpret_cast<void*>(pageStart), regionLen, PROT_READ | PROT_WRITE) != 0) {
            LOGE("mprotect(RW) failed at %p", reinterpret_cast<void*>(addr));
            return false;
        }
    }
    std::memcpy(reinterpret_cast<void*>(addr), bytes, len);
    __builtin___clear_cache(reinterpret_cast<char*>(addr), reinterpret_cast<char*>(addr + len));
    mprotect(reinterpret_cast<void*>(pageStart), regionLen, PROT_READ | PROT_EXEC);
    return true;
}

static bool installAbsJump16(uintptr_t targetAddr, void* destFn) {
    struct __attribute__((packed)) JumpStub {
        uint32_t ldr_x16;
        uint32_t br_x16;
        uint64_t dest;
    };
    static_assert(sizeof(JumpStub) == 16, "JumpStub must be 16 bytes");
    JumpStub stub{ 0x58000050u, 0xD61F0200u, reinterpret_cast<uint64_t>(destFn) };
    return patchCode(targetAddr, &stub, sizeof(stub));
}

static int findIl2CppCb(struct dl_phdr_info* info, size_t /*size*/, void* data) {
    if (info && info->dlpi_name && std::strstr(info->dlpi_name, "libil2cpp.so") != nullptr) {
        *reinterpret_cast<uintptr_t*>(data) = static_cast<uintptr_t>(info->dlpi_addr);
        return 1;
    }
    return 0;
}

static uintptr_t findIl2CppBase() {
    uintptr_t base = 0;
    dl_iterate_phdr(findIl2CppCb, &base);
    return base;
}

static void* hookWatcherThread(void*) {
    LOGI("Watcher thread started, waiting for libil2cpp.so...");
    for (int attempt = 0; attempt < 600; ++attempt) {
        uintptr_t base = findIl2CppBase();
        if (base != 0) {
            void* metaPtr = *reinterpret_cast<void* volatile*>(base + RVA_s_GlobalMetadata);
            if (metaPtr != nullptr) {
                LOGI("Found libil2cpp.so at %p (s_GlobalMetadata=%p)",
                     reinterpret_cast<void*>(base), metaPtr);
                g_il2cppBase.store(base, std::memory_order_release);

                uint32_t playerInsn = *reinterpret_cast<uint32_t*>(base + RVA_Player_Update);
                uint32_t avatarInsn = *reinterpret_cast<uint32_t*>(base + RVA_RealtimeAvatar_mi);
                LOGI("Prologues: Player::Update=0x%08x (exp 0x3943ec08), Avatar::mi=0x%08x (exp 0xfc1c0fea)",
                     playerInsn, avatarInsn);
                if (playerInsn != 0x3943ec08u) {
                    LOGE("Unexpected libil2cpp.so binary! Aborting code hooks.");
                    return nullptr;
                }

                uint32_t retInsn = 0xD65F03C0u;
                bool okTpd = patchCode(base + RVA_TrackedPoseDriver_Perform, &retInsn, sizeof(retInsn));
                bool okPlayer = installAbsJump16(base + RVA_Player_Update, reinterpret_cast<void*>(&Hook_Player_Update));
                bool okAvatar = false;
                if (avatarInsn == 0xfc1c0feau) {
                    okAvatar = installAbsJump16(base + RVA_RealtimeAvatar_mi, reinterpret_cast<void*>(&Hook_RealtimeAvatar_mi));
                }

                installXrIcallHooks(base);

                g_hooksInstalled.store(okTpd && okPlayer, std::memory_order_release);
                LOGI("Hooks installed: TrackedPoseDriver=%d Player::Update=%d Avatar::mi=%d",
                     okTpd ? 1 : 0, okPlayer ? 1 : 0, okAvatar ? 1 : 0);
                return nullptr;
            }
        }
        usleep(100000);
    }
    LOGE("Timed out waiting for libil2cpp.so");
    return nullptr;
}

}  // namespace

extern "C" {

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* /*vm*/, void* /*reserved*/) {
    LOGI("libkordflat.so JNI_OnLoad");
    return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeInit(JNIEnv* /*env*/, jclass /*cls*/) {
    bool expected = false;
    if (g_watcherStarted.compare_exchange_strong(expected, true)) {
        pthread_t tid;
        if (pthread_create(&tid, nullptr, hookWatcherThread, nullptr) == 0) {
            pthread_detach(tid);
        } else {
            LOGE("Failed to spawn hook watcher thread");
        }
    }
}

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeSetMove(JNIEnv* /*env*/, jclass /*cls*/, jfloat x, jfloat y) {
    g_moveX.store(x, std::memory_order_relaxed);
    g_moveY.store(y, std::memory_order_relaxed);
}

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeAddLook(JNIEnv* /*env*/, jclass /*cls*/, jfloat dYaw, jfloat dPitch) {
    g_accumYawMdeg.fetch_add(static_cast<int32_t>(dYaw * 1000.0f), std::memory_order_acq_rel);
    g_accumPitchMdeg.fetch_add(static_cast<int32_t>(dPitch * 1000.0f), std::memory_order_acq_rel);
}

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeSetButtons(JNIEnv* /*env*/, jclass /*cls*/, jint mask) {
    g_buttons.store(mask, std::memory_order_relaxed);
}

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeSetFxMask(JNIEnv* /*env*/, jclass /*cls*/, jint mask) {
    g_fxMask.store(mask, std::memory_order_relaxed);
}

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeResetCamera(JNIEnv* /*env*/, jclass /*cls*/) {
    g_resetCamReq.store(true, std::memory_order_release);
}

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeReconnect(JNIEnv* /*env*/, jclass /*cls*/) {
    g_fxMask.store(0, std::memory_order_relaxed);
    g_reconnectReq.store(true, std::memory_order_release);
}

JNIEXPORT jstring JNICALL Java_com_pangames_kord_KordBridge_nativeGetDebugStatus(JNIEnv* env, jclass /*cls*/) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "hook=%d f=%llu pos=(%.1f,%.1f,%.1f) g=%d fx=0x%x",
                  g_hooksInstalled.load() ? 1 : 0,
                  static_cast<unsigned long long>(g_frameCount),
                  g_dbgPosX.load(), g_dbgPosY.load(), g_dbgPosZ.load(),
                  g_dbgGrounded.load() ? 1 : 0,
                  g_fxMask.load());
    return env->NewStringUTF(buf);
}

}  // extern "C"
