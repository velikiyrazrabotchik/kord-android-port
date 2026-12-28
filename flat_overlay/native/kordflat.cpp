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
constexpr uintptr_t RVA_Transform_set_localPosition  = 0x2cf8464;
constexpr uintptr_t RVA_Transform_set_localRotation  = 0x2cf9054;
constexpr uintptr_t RVA_Rigidbody_get_velocity       = 0x2d28208;
constexpr uintptr_t RVA_Rigidbody_set_velocity       = 0x2d282a8;
constexpr uintptr_t RVA_Rigidbody_get_isKinematic    = 0x2d286dc;
constexpr uintptr_t RVA_Time_get_deltaTime           = 0x2cf53e8;
constexpr uintptr_t RVA_Physics_Raycast              = 0x2d24ca4;

// GorillaLocomotion.Player (obfuscated class .gc) field offsets
constexpr uintptr_t OFF_Player_headCollider          = 0x20;
constexpr uintptr_t OFF_Player_bodyCollider          = 0x28;
constexpr uintptr_t OFF_Player_leftHandFollower      = 0x30;
constexpr uintptr_t OFF_Player_rightHandFollower     = 0x38;
constexpr uintptr_t OFF_Player_rightHandTransform    = 0x40;
constexpr uintptr_t OFF_Player_leftHandTransform     = 0x48;
constexpr uintptr_t OFF_Player_rigidbody             = 0x78;
constexpr uintptr_t OFF_Player_locomotionLayers      = 0xf4;
constexpr uintptr_t OFF_Player_wasLeftTouching       = 0xf8;
constexpr uintptr_t OFF_Player_wasRightTouching      = 0xf9;
constexpr uintptr_t OFF_Player_disableMovement       = 0xfa;
constexpr uintptr_t OFF_Player_ai                    = 0xfb;

// Button bitmask shared with KordHudView / KordBridge
constexpr int32_t BTN_JUMP    = 1 << 0;
constexpr int32_t BTN_SPRINT  = 1 << 1;
constexpr int32_t BTN_LHAND   = 1 << 2;
constexpr int32_t BTN_RHAND   = 1 << 3;
constexpr int32_t BTN_MENU    = 1 << 4;
constexpr int32_t BTN_TRIGGER = 1 << 5;

constexpr uint64_t kFakeDeviceMagicMask = 0xFFFFFFFF00000000ULL;
constexpr uint64_t kFakeDeviceMagic     = 0x4B4F524400000000ULL; // "KORD"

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
using Fn_Object_op_Implicit     = uint8_t (*)(void* obj, void* methodInfo);
using Fn_Component_get_transform= void* (*)(void* comp, void* methodInfo);
using Fn_Transform_get_position = Vec3 (*)(void* tr, void* methodInfo);
using Fn_Transform_set_localPos = void (*)(void* tr, Vec3 v, void* methodInfo);
using Fn_Transform_set_localRot = void (*)(void* tr, Quat q, void* methodInfo);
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
std::atomic<int32_t> g_accumYawMdeg{0};
std::atomic<int32_t> g_accumPitchMdeg{0};
std::atomic<bool> g_resetCamReq{false};

// UnityMain-thread state
float g_yawDeg = 0.0f;
float g_pitchDeg = 0.0f;
float g_leftReach = 0.0f;
float g_rightReach = 0.0f;
float g_walkPhase = 0.0f;
float g_coyoteTimer = 0.0f;
float g_jumpBuffer = 0.0f;
float g_wallJumpCooldown = 0.0f;
int g_stillYFrames = 0;
bool g_prevJumpDown = false;
uint64_t g_frameCount = 0;
bool g_xrIcallsHooked = false;

// Debug snapshot
std::atomic<float> g_dbgPosX{0.0f};
std::atomic<float> g_dbgPosY{0.0f};
std::atomic<float> g_dbgPosZ{0.0f};
std::atomic<bool> g_dbgGrounded{false};

template <typename T>
inline T resolveFn(uintptr_t base, uintptr_t rva) {
    return reinterpret_cast<T>(base + rva);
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
    // XRNode: LeftEye=0, RightEye=1, CenterEye=2, Head=3, LeftHand=4, RightHand=5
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
        // PlayerList polls LeftHand (node 4) MenuButton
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
        // Keep zero so JoyTurn does not fight smooth touch look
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

// Unity left-handed Euler(pitchDeg, yawDeg, 0) = qY(yaw) * qX(pitch)
static Quat quatFromYawPitch(float yawDeg, float pitchDeg) {
    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    float hy = yawDeg * kDeg2Rad * 0.5f;
    float hp = pitchDeg * kDeg2Rad * 0.5f;
    float cy = cosf(hy), sy = sinf(hy);
    float cp = cosf(hp), sp = sinf(hp);
    Quat q;
    q.x =  cy * sp;
    q.y =  sy * cp;
    q.z = -sy * sp;
    q.w =  cy * cp;
    return q;
}

static inline Vec3 lerpVec3(Vec3 a, Vec3 b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// --- Main per-frame hook replacing GorillaLocomotion.Player::Update (0x157f468) ---
static void Hook_Player_Update(void* player, void* /*methodInfo*/) {
    if (!player) return;

    // Preserve AI / mimic behaviour: original Player::Update returns immediately if ai != 0
    uint8_t isAi = *reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(player) + OFF_Player_ai);
    if (isAi != 0) return;

    uintptr_t base = g_il2cppBase.load(std::memory_order_acquire);
    if (!base) return;

    // Keep XR icall pointers pointed at our virtual device handlers
    if ((g_frameCount & 0x3F) == 0 || !g_xrIcallsHooked) {
        installXrIcallHooks(base);
    }
    ++g_frameCount;

    auto fnPlayerCia      = resolveFn<Fn_Player_cia>(base, RVA_Player_cia);
    auto fnObjValid       = resolveFn<Fn_Object_op_Implicit>(base, RVA_Object_op_Implicit);
    auto fnGetTransform   = resolveFn<Fn_Component_get_transform>(base, RVA_Component_get_transform);
    auto fnGetPos         = resolveFn<Fn_Transform_get_position>(base, RVA_Transform_get_position);
    auto fnSetLocalPos    = resolveFn<Fn_Transform_set_localPos>(base, RVA_Transform_set_localPosition);
    auto fnSetLocalRot    = resolveFn<Fn_Transform_set_localRot>(base, RVA_Transform_set_localRotation);
    auto fnGetVel         = resolveFn<Fn_Rigidbody_get_velocity>(base, RVA_Rigidbody_get_velocity);
    auto fnSetVel         = resolveFn<Fn_Rigidbody_set_velocity>(base, RVA_Rigidbody_set_velocity);
    auto fnIsKinematic    = resolveFn<Fn_Rigidbody_isKinematic>(base, RVA_Rigidbody_get_isKinematic);
    auto fnDeltaTime      = resolveFn<Fn_Time_get_deltaTime>(base, RVA_Time_get_deltaTime);
    auto fnRaycast        = resolveFn<Fn_Physics_Raycast>(base, RVA_Physics_Raycast);

    uintptr_t pAddr = reinterpret_cast<uintptr_t>(player);
    void* headCollider       = *reinterpret_cast<void**>(pAddr + OFF_Player_headCollider);
    void* rightHandTransform = *reinterpret_cast<void**>(pAddr + OFF_Player_rightHandTransform);
    void* leftHandTransform  = *reinterpret_cast<void**>(pAddr + OFF_Player_leftHandTransform);
    void* rb                 = *reinterpret_cast<void**>(pAddr + OFF_Player_rigidbody);
    int32_t locoLayers       = *reinterpret_cast<int32_t*>(pAddr + OFF_Player_locomotionLayers);
    uint8_t disableMove      = *reinterpret_cast<uint8_t*>(pAddr + OFF_Player_disableMovement);

    float dt = clampf(fnDeltaTime(nullptr), 0.001f, 0.05f);

    // Consume look deltas
    int32_t dYawM   = g_accumYawMdeg.exchange(0, std::memory_order_acq_rel);
    int32_t dPitchM = g_accumPitchMdeg.exchange(0, std::memory_order_acq_rel);
    if (g_resetCamReq.exchange(false, std::memory_order_acq_rel)) {
        g_pitchDeg = 0.0f;
    }
    g_yawDeg += static_cast<float>(dYawM) * 0.001f;
    if (g_yawDeg >= 360.0f) g_yawDeg -= 360.0f;
    if (g_yawDeg < 0.0f) g_yawDeg += 360.0f;
    g_pitchDeg = clampf(g_pitchDeg + static_cast<float>(dPitchM) * 0.001f, -82.0f, 82.0f);

    float moveX = clampf(g_moveX.load(std::memory_order_relaxed), -1.0f, 1.0f);
    float moveY = clampf(g_moveY.load(std::memory_order_relaxed), -1.0f, 1.0f);
    int32_t btns = g_buttons.load(std::memory_order_relaxed);
    bool jumpDown = (btns & BTN_JUMP) != 0;
    bool sprintOn = (btns & BTN_SPRINT) != 0;
    bool lHandOn  = (btns & BTN_LHAND) != 0;
    bool rHandOn  = (btns & (BTN_RHAND | BTN_TRIGGER)) != 0;

    // Basis vectors in Camera Offset local space
    constexpr float kDeg2Rad = 3.14159265358979323846f / 180.0f;
    float yRad = g_yawDeg * kDeg2Rad;
    float pRad = g_pitchDeg * kDeg2Rad;
    float sy = sinf(yRad), cy = cosf(yRad);
    float sp = sinf(pRad), cp = cosf(pRad);

    Vec3 flatFwd   = { sy, 0.0f, cy };
    Vec3 flatRight = { cy, 0.0f, -sy };
    Vec3 camFwd    = { sy * cp, -sp, cy * cp };
    Vec3 camRight  = flatRight;
    Vec3 camUp     = { sy * sp, cp, cy * sp };

    Quat headRot = quatFromYawPitch(g_yawDeg, g_pitchDeg);
    Quat flatRot = quatFromYawPitch(g_yawDeg, 0.0f);

    void* headTr = nullptr;
    if (headCollider && fnObjValid(headCollider, nullptr)) {
        headTr = fnGetTransform(headCollider, nullptr);
        if (headTr && fnObjValid(headTr, nullptr)) {
            fnSetLocalPos(headTr, { 0.0f, 0.0f, 0.0f }, nullptr);
            fnSetLocalRot(headTr, headRot, nullptr);
        }
    }

    // Animate virtual hands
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
        // Idle: tucked comfortably to lower-left / lower-right so center screen is clear
        Vec3 idlePos = {
            flatRight.x * (0.28f * sideSign) + flatFwd.x * (0.24f + swingAmt),
            -0.22f + fabsf(swingAmt) * 0.35f,
            flatRight.z * (0.28f * sideSign) + flatFwd.z * (0.24f + swingAmt)
        };
        // Extended: straight out toward center crosshair so grabbing / pressing buttons / laser hits aim point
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

    // Prevent GorillaLocomotion hand-sticking from pulling the player backward during flat walking
    *reinterpret_cast<uint8_t*>(pAddr + OFF_Player_wasLeftTouching)  = 0;
    *reinterpret_cast<uint8_t*>(pAddr + OFF_Player_wasRightTouching) = 0;

    // Run original GorillaLocomotion.Player update (keeps bodyCollider yaw, handFollower sync, avatar sync, colliders)
    fnPlayerCia(player);

    // Apply flat-screen movement, jumping, and Gorilla-style wall climb on Rigidbody
    if (!disableMove && rb && fnObjValid(rb, nullptr) && !fnIsKinematic(rb, nullptr)) {
        Vec3 vel = fnGetVel(rb, nullptr);

        bool grounded = false;
        bool wallAhead = false;
        if (headTr && fnObjValid(headTr, nullptr)) {
            Vec3 headPos = fnGetPos(headTr, nullptr);
            g_dbgPosX.store(headPos.x, std::memory_order_relaxed);
            g_dbgPosY.store(headPos.y, std::memory_order_relaxed);
            g_dbgPosZ.store(headPos.z, std::memory_order_relaxed);

            int32_t mask = (locoLayers != 0) ? locoLayers : -1;
            // Head to bottom of Capsule is ~0.49m; raycast 0.76m down for slopes/grass tolerance
            grounded = fnRaycast(headPos, { 0.0f, -1.0f, 0.0f }, 0.76f, mask, nullptr) != 0;
            if (!grounded && mask != -1) {
                grounded = fnRaycast(headPos, { 0.0f, -1.0f, 0.0f }, 0.76f, -1, nullptr) != 0;
            }
            // Wall check ahead for parkour climb jump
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

        // Horizontal movement
        float speed = sprintOn ? 7.0f : 4.5f;
        float desVx = (flatFwd.x * moveY + flatRight.x * moveX) * speed;
        float desVz = (flatFwd.z * moveY + flatRight.z * moveX) * speed;

        float accel = grounded ? 16.0f : 6.5f;
        float blend = clampf(accel * dt, 0.0f, 1.0f);
        vel.x += (desVx - vel.x) * blend;
        vel.z += (desVz - vel.z) * blend;

        // Jump (ground + coyote) or Wall-climb boost (tap jump while facing a wall/tree)
        if (g_jumpBuffer > 0.0f) {
            if (g_coyoteTimer > 0.0f) {
                vel.y = sprintOn ? 7.2f : 5.8f;
                g_coyoteTimer = 0.0f;
                g_jumpBuffer = 0.0f;
            } else if (wallAhead && g_wallJumpCooldown <= 0.0f) {
                vel.y = 5.8f;
                g_wallJumpCooldown = 0.28f;
                g_jumpBuffer = 0.0f;
            }
        }

        fnSetVel(rb, vel, nullptr);
    }

    if (g_frameCount == 1 || (g_frameCount % 300) == 0) {
        LOGI("Flat tick #%llu pos=(%.2f,%.2f,%.2f) yaw=%.1f pitch=%.1f grounded=%d btns=0x%x",
             static_cast<unsigned long long>(g_frameCount),
             g_dbgPosX.load(), g_dbgPosY.load(), g_dbgPosZ.load(),
             g_yawDeg, g_pitchDeg, g_dbgGrounded.load() ? 1 : 0, btns);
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
    // 16-byte ARM64 absolute branch:
    //   ldr x16, #8   (0x58000050)
    //   br  x16       (0xD61F0200)
    //   .quad destFn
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
            // Wait until GlobalMetadata::Initialize has populated s_GlobalMetadata
            void* metaPtr = *reinterpret_cast<void* volatile*>(base + RVA_s_GlobalMetadata);
            if (metaPtr != nullptr) {
                LOGI("Found libil2cpp.so at %p (s_GlobalMetadata=%p)",
                     reinterpret_cast<void*>(base), metaPtr);
                g_il2cppBase.store(base, std::memory_order_release);

                // Verify expected prologue at Player::Update (0x157f468: ldrb w8, [x0, #0xfb] = 0x3943ec08)
                uint32_t firstInsn = *reinterpret_cast<uint32_t*>(base + RVA_Player_Update);
                LOGI("Player::Update first insn = 0x%08x (expected 0x3943ec08)", firstInsn);
                if (firstInsn != 0x3943ec08u) {
                    LOGE("Unexpected libil2cpp.so binary! Aborting code hooks to avoid crash.");
                    return nullptr;
                }

                // 1. Disable TrackedPoseDriver::PerformUpdate so it never resets camera/hands
                uint32_t retInsn = 0xD65F03C0u; // RET
                bool okTpd = patchCode(base + RVA_TrackedPoseDriver_Perform, &retInsn, sizeof(retInsn));

                // 2. Hook Player::Update (exact 16-byte wrapper around gc::cia)
                bool okPlayer = installAbsJump16(base + RVA_Player_Update, reinterpret_cast<void*>(&Hook_Player_Update));

                // 3. Install virtual XR InputDevice icall pointers
                installXrIcallHooks(base);

                g_hooksInstalled.store(okTpd && okPlayer, std::memory_order_release);
                LOGI("Hooks installed: TrackedPoseDriver=%d Player::Update=%d", okTpd ? 1 : 0, okPlayer ? 1 : 0);
                return nullptr;
            }
        }
        usleep(100000); // 100 ms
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

JNIEXPORT void JNICALL Java_com_pangames_kord_KordBridge_nativeResetCamera(JNIEnv* /*env*/, jclass /*cls*/) {
    g_resetCamReq.store(true, std::memory_order_release);
}

JNIEXPORT jstring JNICALL Java_com_pangames_kord_KordBridge_nativeGetDebugStatus(JNIEnv* env, jclass /*cls*/) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "hook=%d f=%llu pos=(%.1f,%.1f,%.1f) g=%d",
                  g_hooksInstalled.load() ? 1 : 0,
                  static_cast<unsigned long long>(g_frameCount),
                  g_dbgPosX.load(), g_dbgPosY.load(), g_dbgPosZ.load(),
                  g_dbgGrounded.load() ? 1 : 0);
    return env->NewStringUTF(buf);
}

}  // extern "C"
