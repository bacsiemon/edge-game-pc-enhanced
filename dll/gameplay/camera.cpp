#include "config/mod_state.h"
#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

static uint8_t* g_camFollowLastWs        = nullptr;
static float    g_camFollowPrevTarget[3] = {0.0f, 0.0f, 0.0f};
static bool     g_camFollowPrevValid     = false;
static float    g_camFollowSmoothVelXZ   = 0.0f;
static float    g_camFollowSmoothVelY    = 0.0f;
static float    g_camFollowClampBlend    = 0.0f;
static bool     g_camFollowPendingSnap   = false;
static bool     g_camFollowGlidingFromUi = false;

static void ResetCamFollowMotion() {
    g_camFollowSmoothVelXZ = 0.0f;
    g_camFollowSmoothVelY  = 0.0f;
    g_camFollowClampBlend  = 0.0f;
}

void ResetCamFollowState() {
    g_camFollowPrevValid     = false;
    g_camFollowPendingSnap   = false;
    g_camFollowGlidingFromUi = false;
    ResetCamFollowMotion();
}

} // namespace edgemod

namespace {

using namespace edgemod;

constexpr float kTan11 = 0.194380309f; // tan(11 deg)
constexpr float kTan10 = 0.176326981f; // tan(10 deg)
constexpr float kPiOver360 = 0.00872664626f;
constexpr float k360OverPi = 114.591559f;
constexpr float kRad22 = 22.0f * (3.14159265358979323846f / 180.0f);

// ------------------------------------------------------------------
// 4. Camera Angle, Vertigo FOV, Near/Far & Skybox Wrap (camera_angle.py)
// ------------------------------------------------------------------
static uint8_t* g_lastCamLevelPtr        = nullptr;
static bool     g_hasLastCamState        = false;
static float    g_lastTickPreAspectFov   = 22.0f;
static float    g_lastTickK              = 0.19438031f; // tan(11 deg)
static bool     g_fovTransActive         = false;
static uint8_t* g_fovTransSeg            = nullptr;
static float    g_fovTransStartFov       = 22.0f;
static float    g_fovTransStartK         = 0.19438031f;
static float    g_fovTransCamFovSetting  = -1.0f;
constexpr float kOrthoDistBoost          = 16.0f;

static bool CheckInLevel() {
    uint8_t* ws = GetWorldScreen();
    if (ws == nullptr || ws[0x2120] == 0) return false;
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || *reinterpret_cast<uint32_t*>(sm + 0x50) < 0x11) return false;
    return true;
}

static float ComputeDeff(float aspect) {
    if (g_camDist > 0.0f) return g_camDist;
    float baseNum = aspect * 0.11558293f + 0.01733744f;
    if (baseNum < 0.19071183f) baseNum = 0.19071183f;
    if (baseNum > 0.26699657f) baseNum = 0.26699657f;
    float denom = (aspect > 1.0f ? aspect : 1.0f) * kTan11;
    return baseNum / denom;
}

static float MapMobileFov(float inFov, bool is568) {
    if (inFov == 22.0f) {
        return is568 ? 35.0f : 0.0f;
    }
    if (inFov <= 0.0f) return 0.0f;
    return std::clamp(inFov, 0.5f, 90.0f);
}

static float ComputeVanillaAspectFov(float rawFov, float aspect) {
    float f = rawFov;
    if (aspect > 1.0f && rawFov > 22.0f) {
        double top = 90.0 / static_cast<double>(aspect);
        f = static_cast<float>(22.0 + (top - 22.0) * (static_cast<double>(rawFov) - 22.0) / (90.0 - 22.0));
    }
    if (f < 1.0f) f = 1.0f;
    if (f > 90.0f) f = 90.0f;
    return f;
}

static double ComputeTargetK(float preAspectFov, float aspect, bool vertFlag) {
    if (g_camFov == -2.0f) {
        double tEff = std::tan(static_cast<double>(preAspectFov) * kPiOver360);
        if (aspect > 1.0f) tEff /= static_cast<double>(aspect);
        if (!vertFlag && preAspectFov > 1.0f) {
            double t10 = static_cast<double>(kTan10);
            if (aspect > 1.0f) t10 /= static_cast<double>(aspect);
            return (static_cast<double>(kTan11) / t10) * tEff;
        }
        return static_cast<double>(kTan11);
    }
    if (!vertFlag && preAspectFov > 1.0f) {
        return std::tan(static_cast<double>(preAspectFov) * kPiOver360);
    }
    return static_cast<double>(kTan11);
}

static void __cdecl OnScreenMgrSetFov_Impl(uint8_t* sm, uint32_t useDefault, float targetFov, int32_t duration, uint32_t vertigo) {
    (void)useDefault;
    (void)targetFov;
    (void)vertigo;
    uint8_t* lvl = GetLevel();
    if (duration > 0 && CheckInLevel() && g_hasLastCamState && lvl != nullptr && lvl == g_lastCamLevelPtr) {
        g_fovTransActive = true;
        g_fovTransSeg = sm + 0x78;
        g_fovTransStartFov = g_lastTickPreAspectFov;
        g_fovTransStartK = g_lastTickK;
        g_fovTransCamFovSetting = g_camFov;
    } else {
        g_fovTransActive = false;
        g_fovTransSeg = nullptr;
    }
}

static void __declspec(naked) hk_setFov() {
    __asm {
        push ebp
        mov ebp, esp
        pushad
        movzx eax, BYTE PTR [ebp + 0x14]
        push eax
        movsx eax, WORD PTR [ebp + 0x10]
        push eax
        push DWORD PTR [ebp + 0xc]
        movzx eax, BYTE PTR [ebp + 0x8]
        push eax
        push ecx
        call OnScreenMgrSetFov_Impl
        add esp, 20
        popad
        cmp BYTE PTR [ebp + 0x8], 0
        mov eax, 0x481bb7
        jmp eax
    }
}

static void __cdecl PerspScaleY_Impl(
    float* pOutMat, const uint8_t* cam, float aspect, float zn, float zf, float fovyRad
) {
    if (!CheckInLevel()) return;
    if (fovyRad <= kOrthoSentinelRadThreshold) {
        if (cam == nullptr || *reinterpret_cast<const void* const*>(cam + 0x304) != pOutMat || aspect <= 0.01f) {
            return;
        }
        double sumSq = 0.0;
        for (int i = 0; i < 3; ++i) {
            float diff = *reinterpret_cast<const float*>(cam + 0x108 + i * 4) -
                         *reinterpret_cast<const float*>(cam + 0x208 + i * 4);
            sumSq += static_cast<double>(diff) * static_cast<double>(diff);
        }
        float dist = static_cast<float>(std::sqrt(sumSq));
        if (dist > 1.0f) {
            float dEff = ComputeDeff(aspect);
            float halfHUnstretched = (dist / kOrthoDistBoost) * dEff * kTan11;
            float w = 2.0f * halfHUnstretched * aspect;
            float stretch = (g_camFov == -2.0f) ? (1.65f / 1.55f) : 1.0f;
            float h = (2.0f * halfHUnstretched) / stretch;
            Game_D3DXMatrixOrthoRH(pOutMat, w, h, zn, zf);
        }
        return;
    }
    if (g_camFov == -2.0f) {
        pOutMat[5] *= (1.65f / 1.55f);
    }
}

static void __declspec(naked) hk_perspScaleY() {
    __asm {
        push eax
        push DWORD PTR [ebp + 0x14]
        push DWORD PTR [ebp + 0x10]
        push DWORD PTR [ebp + 0xc]
        push DWORD PTR [ebp + 0x8]
        push esi
        push eax
        call PerspScaleY_Impl
        add esp, 24
        pop eax
        pop ebp
        ret 0x10
    }
}

static void __cdecl FrustumSetFov_Impl(float* frust, float fovyRad, float aspect) {
    if (fovyRad <= kOrthoSentinelRadThreshold && CheckInLevel()) {
        frust[0] = 100.0f;
    } else {
        frust[0] = static_cast<float>(std::tan(static_cast<double>(fovyRad) * 0.5));
    }
    frust[3] = aspect;
}

static void __declspec(naked) hk_frustumSetFov() {
    __asm {
        push DWORD PTR [esp + 8]
        push DWORD PTR [esp + 8]
        push ecx
        call FrustumSetFov_Impl
        add esp, 12
        ret 8
    }
}

static float __cdecl ComputeCamEffectiveTanHalfFov(const uint8_t* cam) {
    float fovyRad = *reinterpret_cast<const float*>(cam + 0x1c0);
    if (fovyRad <= kOrthoSentinelRadThreshold && CheckInLevel()) {
        float aspect = *reinterpret_cast<const float*>(cam + 0x1dc);
        return (ComputeDeff(aspect) * kTan11) / kOrthoDistBoost;
    }
    return static_cast<float>(std::tan(static_cast<double>(fovyRad) * 0.5));
}

static void __declspec(naked) hk_edgeTimeTanHalfFov() {
    __asm {
        fstp st(0)
        push eax
        push ecx
        push edx
        push edi
        call ComputeCamEffectiveTanHalfFov
        add esp, 4
        pop edx
        pop ecx
        pop eax
        ret
    }
}

static void __declspec(naked) hk_panTanHalfFov() {
    __asm {
        fstp st(0)
        push eax
        push ecx
        push edx
        push eax
        call ComputeCamEffectiveTanHalfFov
        add esp, 4
        pop edx
        pop ecx
        pop eax
        ret
    }
}

static int __cdecl CamFovVertigo_Impl(uint8_t* ebpFrame, float fovIn, float aspect) {
    if (!CheckInLevel()) {
        g_lastCamLevelPtr = nullptr;
        g_hasLastCamState = false;
        g_fovTransActive = false;
        g_fovTransSeg = nullptr;
        return 0; // run original
    }

    uint8_t* lvl = GetLevel();
    if (lvl != g_lastCamLevelPtr) {
        g_lastCamLevelPtr = lvl;
        g_hasLastCamState = false;
        g_fovTransActive = false;
        g_fovTransSeg = nullptr;
    }

    uint8_t* ws = GetWorldScreen();
    bool isWinProbe = (ws != nullptr && ws[0xb5] != 0 && ws[0xf0] == 0);

    if (g_camFov >= 0.0f) {
        // Numeric dolly zoom ignores level FOV/vertigo configurations (level header FOV,
        // camera FOV triggers, level568 overrides, and win-outro FOV transitions).
        if (g_camFov < 0.25f) {
            *reinterpret_cast<float*>(ebpFrame - 0x4) = kOrthoSentinelDeg;
            *reinterpret_cast<float*>(ebpFrame - 0xc) = kOrthoDistBoost;
            if (!g_inRenderCamInterp && !isWinProbe) {
                g_lastTickPreAspectFov = 0.0f;
                g_lastTickK = kTan11;
                g_hasLastCamState = true;
            }
            return 1;
        }
        float fovOut = std::clamp(g_camFov, 0.5f, 90.0f);
        double tEff = std::tan(static_cast<double>(fovOut) * kPiOver360);
        double curK = static_cast<double>(kTan11);
        double vertMul = curK / tEff;
        *reinterpret_cast<float*>(ebpFrame - 0x4) = fovOut;
        *reinterpret_cast<float*>(ebpFrame - 0xc) = static_cast<float>(vertMul * static_cast<double>(ComputeDeff(aspect)));
        if (!g_inRenderCamInterp && !isWinProbe) {
            g_lastTickPreAspectFov = fovOut;
            g_lastTickK = static_cast<float>(curK);
            g_hasLastCamState = true;
        }
        return 1;
    }

    uint8_t* seg = *reinterpret_cast<uint8_t**>(ebpFrame - 0xc);
    float sFov = *reinterpret_cast<float*>(seg + 0);
    float tFov = *reinterpret_cast<float*>(seg + 4);
    float curFov = *reinterpret_cast<float*>(ebpFrame - 0x8);
    bool vertFlag = (seg[0x10] != 0);

    if (ws != nullptr && ws[0xb5] != 0 && ws[0xf0] != 0 && seg == ws + 0xe0 && (!g_fovTransActive || g_fovTransSeg != seg)) {
        if (sFov != tFov && g_hasLastCamState) {
            g_fovTransActive = true;
            g_fovTransSeg = seg;
            g_fovTransStartFov = g_lastTickPreAspectFov;
            g_fovTransStartK = g_lastTickK;
            g_fovTransCamFovSetting = g_camFov;
        }
    }

    bool useTransStart = (sFov != tFov && g_fovTransActive && g_fovTransSeg == seg && g_fovTransCamFovSetting == g_camFov);
    float frac = 1.0f;
    if (sFov != tFov) {
        frac = std::clamp((curFov - sFov) / (tFov - sFov), 0.0f, 1.0f);
    }

    if (g_camFov == -1.0f) {
        double tEff = std::tan(static_cast<double>(fovIn) * kPiOver360);
        double endK = vertFlag
            ? static_cast<double>(kTan11)
            : std::tan(static_cast<double>(ComputeVanillaAspectFov(tFov, aspect)) * kPiOver360);
        double curK;
        if (useTransStart && std::fabs(static_cast<double>(g_fovTransStartK) - endK) > 1e-6) {
            curK = static_cast<double>(g_fovTransStartK)
                + (endK - static_cast<double>(g_fovTransStartK)) * static_cast<double>(frac);
        } else {
            curK = vertFlag ? static_cast<double>(kTan11) : tEff;
        }
        double vertMul = curK / tEff;
        *reinterpret_cast<float*>(ebpFrame - 0xc) = static_cast<float>(vertMul * static_cast<double>(ComputeDeff(aspect)));
        if (!g_inRenderCamInterp && !isWinProbe) {
            g_lastTickPreAspectFov = fovIn;
            g_lastTickK = static_cast<float>(curK);
            g_hasLastCamState = true;
        }
        return 1;
    }

    bool is568 = (lvl != nullptr && *reinterpret_cast<int32_t*>(lvl + 0x78) == 568);
    float mappedT = MapMobileFov(tFov, is568);
    float preAspectFov = mappedT;
    float mappedS = mappedT;
    if (sFov != tFov) {
        mappedS = useTransStart ? g_fovTransStartFov : MapMobileFov(sFov, is568);
        preAspectFov = mappedS + (mappedT - mappedS) * frac;
        if (preAspectFov < 0.0f) preAspectFov = 0.0f;
        if (preAspectFov > 90.0f) preAspectFov = 90.0f;
    }

    if (preAspectFov < 0.25f) {
        *reinterpret_cast<float*>(ebpFrame - 0x4) = kOrthoSentinelDeg;
        *reinterpret_cast<float*>(ebpFrame - 0xc) = kOrthoDistBoost;
        if (!g_inRenderCamInterp && !isWinProbe) {
            g_lastTickPreAspectFov = 0.0f;
            g_lastTickK = kTan11;
            g_hasLastCamState = true;
        }
        return 1;
    }

    double tEff = std::tan(static_cast<double>(preAspectFov) * kPiOver360);
    float fovOut = preAspectFov;
    if (g_camFov == -2.0f && aspect > 1.0f) {
        tEff /= static_cast<double>(aspect);
        fovOut = static_cast<float>(std::atan(tEff) * k360OverPi);
    }
    *reinterpret_cast<float*>(ebpFrame - 0x4) = fovOut;

    double endK = ComputeTargetK(mappedT, aspect, vertFlag);
    double curK = endK;
    if (sFov != tFov) {
        double startK = useTransStart
            ? static_cast<double>(g_fovTransStartK)
            : ComputeTargetK(mappedS, aspect, vertFlag);
        curK = startK + (endK - startK) * static_cast<double>(frac);
    }

    double vertMul = curK / tEff;
    *reinterpret_cast<float*>(ebpFrame - 0xc) = static_cast<float>(vertMul * static_cast<double>(ComputeDeff(aspect)));
    if (!g_inRenderCamInterp && !isWinProbe) {
        g_lastTickPreAspectFov = preAspectFov;
        g_lastTickK = static_cast<float>(curK);
        g_hasLastCamState = true;
    }
    return 1;
}

static void __declspec(naked) hk_camFovVertigo() {
    __asm {
        push ebx
        push esi
        push edi
        push DWORD PTR [ebp - 0x10]
        push DWORD PTR [ebp - 0x4]
        push ebp
        call CamFovVertigo_Impl
        add esp, 12
        pop edi
        pop esi
        pop ebx
        test eax, eax
        je cfv_orig
        mov eax, 0x47ba5f
        jmp eax
    cfv_orig:
        movss xmm0, DWORD PTR [ebp - 0x4]
        movss xmm3, DWORD PTR ds:[0x577c74]
        mov edx, DWORD PTR [ebp - 0xc]
        cmp BYTE PTR [edx + 0x10], 0
        mov eax, 0x47ba42
        jmp eax
    }
}

static void __declspec(naked) hk_saveActiveMul() {
    __asm {
        mov eax, DWORD PTR [ebp - 0xc]
        mov g_activeMul, eax
        mov eax, DWORD PTR ds:[0x5f9080]
        fld DWORD PTR [eax + 0x34]
        mov edx, 0x47ba67
        jmp edx
    }
}

static void __cdecl AdjustNearFar_Impl(const uint8_t* cam, float* pNear, float* pFar) {
    if (!CheckInLevel()) return;
    bool isOrtho = (*reinterpret_cast<const float*>(cam + 0x1c0) <= kOrthoSentinelRadThreshold);
    if (!isOrtho && g_activeMul <= 1.0f) return;
    double sumSq = 0.0;
    for (int i = 0; i < 3; ++i) {
        float diff = *reinterpret_cast<const float*>(cam + 0x108 + i * 4) -
                     *reinterpret_cast<const float*>(cam + 0x208 + i * 4);
        sumSq += static_cast<double>(diff) * static_cast<double>(diff);
    }
    float dist = static_cast<float>(std::sqrt(sumSq));
    if (isOrtho) {
        *pNear = (dist > 8010.0f) ? (dist - 8000.0f) : 10.0f;
        *pFar  = dist + 8000.0f;
        return;
    }
    float invMul = dist / g_activeMul;
    float newNear = dist * 0.80f - invMul;
    if (newNear > *pNear) *pNear = newNear;
    *pFar = (*pFar / g_activeMul) + dist;
}

static void __declspec(naked) hk_adjustNearFar() {
    __asm {
        // Replaces call 0x423840 (which is ret 8: pops [esp+4]=near, [esp+8]=far)
        push ecx
        push edx
        lea eax, [esp + 16] // far ptr
        push eax
        lea eax, [esp + 16] // near ptr
        push eax
        push esi
        call AdjustNearFar_Impl
        add esp, 12
        pop edx
        pop ecx
        mov ecx, esi
        mov eax, 0x423840
        jmp eax
    }
}

static void __cdecl SkyboxProjWrap_Impl(const uint8_t* renderer, void (__cdecl* origRender)(const uint8_t*)) {
    bool previewActive = IsGraphicsPreviewActive();
    if (*reinterpret_cast<const uint32_t*>(renderer + 0x58) == 0 || (!CheckInLevel() && !previewActive)) {
        origRender(renderer);
        return;
    }
    uint8_t* cam = *reinterpret_cast<uint8_t* const*>(renderer + 0x48);
    if (cam == nullptr || *reinterpret_cast<uint32_t*>(cam + 0x2b0) != 1) {
        RenderThemedSkybox(renderer, origRender);
        return;
    }
    float fovy = *reinterpret_cast<float*>(cam + 0x1c0);
    float zn   = *reinterpret_cast<float*>(cam + 0x1c4);
    float zf   = *reinterpret_cast<float*>(cam + 0x1c8);
    if (fovy >= kRad22 && zn <= 500.0f && zf >= 2000.0f) {
        RenderThemedSkybox(renderer, origRender);
        return;
    }

    float fovySky = (fovy < kRad22) ? kRad22 : fovy;
    float aspect = *reinterpret_cast<float*>(cam + 0x1dc);
    float mSky[16];
    float savedFrustum[4];
    std::memcpy(savedFrustum, cam + 0x30c, 16);

    Game_D3DXMatrixPerspectiveFovRH(mSky, fovySky, aspect, 100.0f, 8000.0f);
    Game_SetProjectionTransform(mSky);
    *reinterpret_cast<float*>(cam + 0x30c) = 1.0f;
    *reinterpret_cast<float*>(cam + 0x310) = 8000.0f;
    *reinterpret_cast<float*>(cam + 0x314) = 100.0f;

    RenderThemedSkybox(renderer, origRender);

    std::memcpy(cam + 0x30c, savedFrustum, 16);
    void* origProjMat = *reinterpret_cast<void**>(cam + 0x304);
    Game_SetProjectionTransform(origProjMat);
}

static void __cdecl CallOrigRenderSkybox(const uint8_t* r) {
    reinterpret_cast<void(__thiscall*)(const void*)>(0x4075f0)(r);
}

static void __declspec(naked) hk_skyboxProjWrap() {
    __asm {
        push OFFSET CallOrigRenderSkybox
        push ecx
        call SkyboxProjWrap_Impl
        add esp, 8
        ret
    }
}

// ------------------------------------------------------------------
// 4b. Camera Follow presets (default / clamped / tight)
//     & Instant Checkpoint/Reset Respawn Snap
// ------------------------------------------------------------------
static int __cdecl CamSnapOnRespawn_Impl(uint8_t* ws, uint8_t smooth) {
    g_camFollowLastWs    = ws;
    g_camFollowPrevValid = false;
    ResetCamFollowMotion();
    if (smooth == 0u || g_camFollow != 0u) {
        g_camFollowGlidingFromUi = false;
        g_camFollowPendingSnap   = (g_camFollow != 0u);
        ResetMotionBlurHistory();
        return 1; // take 0x47c175 instant snap path (clears [sm+0x315]/[sm+0x321])
    }
    g_camFollowPendingSnap = false;
    return 0; // stock smooth glide at 0x47c0aa
}

static void __declspec(naked) hk_camSnapOnRespawn() {
    __asm {
        push ecx
        movzx eax, BYTE PTR [ebp + 0xc]
        push eax
        push ecx
        call CamSnapOnRespawn_Impl
        add esp, 8
        pop ecx
        test eax, eax
        jnz csr_snap
        movss xmm2, DWORD PTR [ecx + 0x28]
        mov eax, 0x47c0aa
        jmp eax
    csr_snap:
        xor edx, edx
        mov eax, 0x47c175
        jmp eax
    }
}

static void __cdecl CamFollowStep_Impl(uint8_t* ws, uint8_t sidebarOpen) {
    if (ws == nullptr) return;
    float* lookAt = reinterpret_cast<float*>(ws + 0x1c);
    const float* target = reinterpret_cast<const float*>(ws + 0x28);

    if (ws != g_camFollowLastWs) {
        g_camFollowLastWs = ws;
        ResetCamFollowState();
    }

    auto applyLerpAxes = [&](double kXZ, double kY) {
        const double ks[3] = {kXZ, kY, kXZ};
        for (int i = 0; i < 3; ++i) {
            float diff = static_cast<float>(static_cast<double>(target[i]) - static_cast<double>(lookAt[i]));
            float step = static_cast<float>(static_cast<double>(diff) * ks[i]);
            lookAt[i] = static_cast<float>(static_cast<double>(lookAt[i]) + static_cast<double>(step));
        }
    };

    uint8_t* sm = GetScreenMgr();
    uint8_t* cube = *reinterpret_cast<uint8_t**>(ws + 0x34);
    bool isOverview = (ws[0xb5] != 0);
    bool isGameplayState = (sm != nullptr && *reinterpret_cast<uint32_t*>(sm + 0x50) == 0x11u);
    bool liveFollow = !IsGraphicsPreviewActive()
        && isGameplayState
        && (sidebarOpen == 0u)
        && !isOverview
        && (cube != nullptr)
        && (*reinterpret_cast<int32_t*>(cube + 0x54) >= 0)
        && (cube[0x171] == 0);

    if (isOverview || !isGameplayState || sidebarOpen != 0u) {
        g_camFollowGlidingFromUi = true;
        if (isOverview) g_camFollowPendingSnap = false;
    }

    if (!liveFollow || g_camFollow == 0u) {
        g_camFollowPrevValid = false;
        ResetCamFollowMotion();
        applyLerpAxes(0.25, 0.25);
        return;
    }

    // Complete instant respawn snap onto exact PlayerCube world position on the respawn tick
    if (g_camFollowPendingSnap) {
        g_camFollowPendingSnap   = false;
        g_camFollowGlidingFromUi = false;
        for (int i = 0; i < 3; ++i) {
            lookAt[i] = target[i];
            g_camFollowPrevTarget[i] = target[i];
        }
        g_camFollowPrevValid = true;
        ResetCamFollowMotion();
        sm[0x315] = 0;
        sm[0x321] = 0;
        ResetMotionBlurHistory();
        return;
    }

    float vRaw = 0.0f;
    if (!g_camFollowPrevValid) {
        for (int i = 0; i < 3; ++i) g_camFollowPrevTarget[i] = target[i];
        g_camFollowPrevValid = true;
        ResetCamFollowMotion();
    } else {
        float dvx = target[0] - g_camFollowPrevTarget[0];
        float dvy = target[1] - g_camFollowPrevTarget[1];
        float dvz = target[2] - g_camFollowPrevTarget[2];
        vRaw = std::sqrt(dvx * dvx + dvy * dvy + dvz * dvz);
        for (int i = 0; i < 3; ++i) g_camFollowPrevTarget[i] = target[i];

        // Smooth attack & release separately on horizontal vs vertical speed so 90-deg roll ripples never jolt
        float vXZ = std::sqrt(dvx * dvx + dvz * dvz);
        float vY  = std::fabs(dvy);
        g_camFollowSmoothVelXZ = (vXZ > g_camFollowSmoothVelXZ)
            ? (g_camFollowSmoothVelXZ * 0.70f + vXZ * 0.30f)
            : (g_camFollowSmoothVelXZ * 0.80f + vXZ * 0.20f);
        g_camFollowSmoothVelY = (vY > g_camFollowSmoothVelY)
            ? (g_camFollowSmoothVelY * 0.65f + vY * 0.35f)
            : (g_camFollowSmoothVelY * 0.80f + vY * 0.20f);
    }

    // After unpausing / exiting overview, let the camera glide back from the sidebar offset smoothly
    if (g_camFollowGlidingFromUi) {
        float lx = target[0] - lookAt[0];
        float ly = target[1] - lookAt[1];
        float lz = target[2] - lookAt[2];
        float lagDist = std::sqrt(lx * lx + ly * ly + lz * lz);
        if (lagDist < 8.0f || vRaw > 9.0f) {
            g_camFollowGlidingFromUi = false;
            g_camFollowClampBlend    = 0.0f;
        } else {
            g_camFollowClampBlend = 0.0f;
            applyLerpAxes(0.25, 0.25);
            return;
        }
    }

    // Effective viewport distance scale: combines user cam distance (including mobile) and level zoom ([sm+0x34]),
    // excluding dolly-zoom FOV stretch so screen-fraction lag stays consistent across zoom & FOV settings.
    float aspect = 16.0f / 9.0f;
    uint32_t camIdx = *reinterpret_cast<const uint32_t*>(sm + 0x330);
    if (camIdx <= 2u) {
        const uint8_t* cam = *reinterpret_cast<const uint8_t* const*>(sm + 0x30c + camIdx * 12u);
        if (cam != nullptr) {
            float a = *reinterpret_cast<const float*>(cam + 0x1dc);
            if (a > 0.25f && a < 8.0f) aspect = a;
        }
    }
    float levelZoom = *reinterpret_cast<const float*>(sm + 0x34);
    if (!(levelZoom > 0.1f && levelZoom < 10.0f)) levelZoom = 1.0f;
    float distScale = std::clamp(ComputeDeff(aspect) * levelZoom, 0.45f, 1.8f);

    auto smoothstep = [](float e0, float e1, float x) -> float {
        float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    // C2-smooth tanh soft-knee + stateful clamp-engagement blend (smoothing when clamping):
    // untouched below rSoft, smoothly cushions excess toward rMax without abrupt wall-hit jerk.
    auto smoothClampLag = [&](float rSoft, float rMax) {
        float rx = lookAt[0] - target[0];
        float ry = lookAt[1] - target[1];
        float rz = lookAt[2] - target[2];
        float d = std::sqrt(rx * rx + ry * ry + rz * rz);
        float span = rMax - rSoft;
        if (d > rSoft && d > 1e-4f && span > 1e-4f) {
            float excess = d - rSoft;
            float dTarget = rSoft + span * std::tanh(excess / span);
            float tDepth = smoothstep(rSoft, rMax * 1.15f, d);
            float wantBlend = 0.35f + 0.65f * tDepth;
            g_camFollowClampBlend += (wantBlend - g_camFollowClampBlend) * 0.30f;
            float dNew = d + (dTarget - d) * g_camFollowClampBlend;
            float s = dNew / d;
            lookAt[0] = target[0] + rx * s;
            lookAt[1] = target[1] + ry * s;
            lookAt[2] = target[2] + rz * s;
        } else {
            g_camFollowClampBlend *= 0.80f;
        }
    };

    if (g_camFollow == 1u) {
        // Clamped: vanilla 0.25 damping + smoothed clamp up to exact level-start fall max (3 * 29 = 87u)
        applyLerpAxes(0.25, 0.25);
        smoothClampLag(62.0f * distScale, 87.0f * distScale);
    } else if (g_camFollow == 2u) {
        // Tight: smooth velocity-adaptive damping decoupled on XZ vs Y (eliminates flat-roll bob) + smoothed clamp
        float tXZ = smoothstep(8.0f, 22.0f, g_camFollowSmoothVelXZ);
        float tY  = smoothstep(6.0f, 18.0f, g_camFollowSmoothVelY);
        double kXZ = 0.25 + (0.75 - 0.25) * static_cast<double>(tXZ);
        double kY  = 0.25 + (0.88 - 0.25) * static_cast<double>(tY);
        applyLerpAxes(kXZ, kY);
        smoothClampLag(14.0f * distScale, 30.0f * distScale);
    } else {
        applyLerpAxes(0.25, 0.25);
    }
}

static void __declspec(naked) hk_camFollowStep() {
    __asm {
        movzx eax, bl
        push eax
        push esi
        call CamFollowStep_Impl
        add esp, 8
        mov ecx, esi
        mov eax, 0x47c630
        jmp eax
    }
}

// ------------------------------------------------------------------
// 4b. Roll Cancel: post-tile early-roll prevention (0x49009d) &
//     instant perpendicular early-roll cancel (0x49043f)
// ------------------------------------------------------------------
static bool g_playerInWallLipCrest = false;

static void MarkCubeInterpSnap(const uint8_t* cube) {
    uint8_t* lvl = GetLevel();
    if (lvl == nullptr || cube == nullptr) return;
    int32_t cubeIdx = *reinterpret_cast<const int32_t*>(cube + 0x0);
    if (cubeIdx < 0 || cubeIdx > 1) return;
    uint32_t curBufIdx = *reinterpret_cast<const uint32_t*>(lvl + 0xa4);
    if (curBufIdx > 1u) return;
    uint8_t* buf = *reinterpret_cast<uint8_t* const*>(lvl + 0xa8 + curBufIdx * 4);
    if (buf == nullptr) return;
    // Set CubeInterpSlot::noInterp (+0x00) checked by CubeInterpSlot::blend (0x49adb6)
    // so switching animations mid-roll never triggers 0x49ae76's +1.0 phantom wrap tumble.
    // Automatically cleared on the next tick swap (0x49a974).
    buf[0x0c + cubeIdx * 0x44] = 1;
}

static bool ShouldSnapPostTileInterp(const uint8_t* cube) {
    uint8_t* lvl = GetLevel();
    if (lvl == nullptr || cube == nullptr) return false;
    int32_t cubeIdx = *reinterpret_cast<const int32_t*>(cube + 0x0);
    if (cubeIdx < 0 || cubeIdx > 1) return false;
    uint32_t curBufIdx = *reinterpret_cast<const uint32_t*>(lvl + 0xa4);
    if (curBufIdx > 1u) return false;
    uint8_t* prevBuf = *reinterpret_cast<uint8_t* const*>(lvl + 0xa8 + (curBufIdx ^ 1u) * 4);
    if (prevBuf == nullptr) return false;
    const uint8_t* prevSlot = prevBuf + 0x0c + cubeIdx * 0x44;
    int32_t prevCount = *reinterpret_cast<const int32_t*>(prevSlot + 0x08);
    float   prevFrame = *reinterpret_cast<const float*>(prevSlot + 0x0c);
    // When curVel == 0 and p0 <= 0.5 (possible in Turbo mode), 0x49ae9c won't wrap p1=0 -> 1.0.
    return (prevCount > 1 && prevFrame <= 0.5f * static_cast<float>(prevCount));
}

static int32_t __cdecl CubeTryRollCancelStop_Impl(uint8_t* cube) {
    if (cube == nullptr) return 0;
    if (*reinterpret_cast<const int32_t*>(cube + 0x0) == 0) {
        g_playerInWallLipCrest = (*reinterpret_cast<const int32_t*>(cube + 0x4) == 2);
    }

    if (g_rollCancel == 0 || IsGraphicsPreviewActive()) return 0;
    if (*reinterpret_cast<const int32_t*>(cube + 0x0) != 0) return 0;   // player cube only
    if (*reinterpret_cast<const int32_t*>(cube + 0x4) != 1) return 0;   // flat roll completion only (preserves state==2 climbs & wall crests)
    if (*reinterpret_cast<const int32_t*>(cube + 0x150) > 0) return 0;  // never cancel active bumper impulse

    int32_t inputAxis = *reinterpret_cast<const int32_t*>(cube + 0x184);
    int32_t inputSign = *reinterpret_cast<const int32_t*>(cube + 0x188);
    int32_t rollAxis  = *reinterpret_cast<const int32_t*>(cube + 0x18c);
    int32_t rollSign  = *reinterpret_cast<const int32_t*>(cube + 0x190);

    // Still holding the exact same roll direction: keep vanilla continuous rollover.
    if (inputAxis == rollAxis && inputSign == rollSign) return 0;

    // Input released or switched to another direction: stop cleanly in idle (state=0, vel=0, progress=0)
    // via Cube::stopToIdle (0x48cf20) instead of starting a phantom early-roll in the old direction.
    reinterpret_cast<void(__thiscall*)(void*)>(0x48cf20)(cube);
    if (ShouldSnapPostTileInterp(cube)) {
        MarkCubeInterpSnap(cube);
    }
    return 1;
}

static void __declspec(naked) hk_cubeApplySpeedFwdRollCancel() {
    // At 0x49009d inside Cube::ApplySpeedForward (0x48fe80):
    // Replaces 6 bytes: `mov eax, DWORD PTR [esi+0x18c]` (8b 86 8c 01 00 00).
    // Preserves ebx, esi, edi, ebp (caller-saved eax/ecx/edx are dead on entry).
    __asm {
        push esi
        call CubeTryRollCancelStop_Impl
        add esp, 4
        test eax, eax
        jnz roll_cancel_done
        mov eax, DWORD PTR [esi+0x18c]
        push 0x4900a3
        ret
    roll_cancel_done:
        xor ebx, ebx
        push 0x49014f
        ret
    }
}

static void __cdecl CubePreStartRollCancel_Impl(uint8_t* cube) {
    if (cube == nullptr) return;
    if (*reinterpret_cast<const int32_t*>(cube + 0x0) == 0) {
        int32_t st = *reinterpret_cast<const int32_t*>(cube + 0x4);
        if (st == 0 || st == 3) {
            g_playerInWallLipCrest = false;
        }
    }

    if (g_rollCancel != 0 &&
        !IsGraphicsPreviewActive() &&
        *reinterpret_cast<const int32_t*>(cube + 0x0) == 0 &&     // player cube only
        *reinterpret_cast<const int32_t*>(cube + 0x150) <= 0) {   // never cancel active bumper impulse
        int32_t state     = *reinterpret_cast<const int32_t*>(cube + 0x4);
        int32_t prevState = *reinterpret_cast<const int32_t*>(cube + 0x8);
        int32_t progress  = *reinterpret_cast<const int32_t*>(cube + 0x140);
        int32_t inputAxis = *reinterpret_cast<const int32_t*>(cube + 0x184);
        int32_t rollAxis  = *reinterpret_cast<const int32_t*>(cube + 0x18c);

        // Cancel early-rolls before the 45-degree midpoint (frame < 14 out of 31) on perpendicular axis press.
        if (progress < 0x0e000 && inputAxis != 0 && inputAxis != rollAxis) {
            bool shouldCancel = false;
            bool isWallUnstick = false;

            if (state == 1) {
                // Exclude real wall-lip cresting (state 2 -> state 1 while suspended over empty air).
                bool isLipCrest = (prevState == 2 && g_playerInWallLipCrest);
                if (!isLipCrest) {
                    shouldCancel = true;
                }
            } else if (state == 2) {
                // Allow unsticking from a floor-level wall grab ONLY on perpendicular axis press,
                // never on key release or opposite input (preserves Edge Time & minicube mid-wall climbs).
                int32_t worldZ = *reinterpret_cast<const int32_t*>(cube + 0x54);
                uint8_t* game = *reinterpret_cast<uint8_t* const*>(0x5f9064);
                bool edgeTimeActive = (game != nullptr && game[0x6c] != 0);
                if ((worldZ % 30) == 0 && !edgeTimeActive) {
                    shouldCancel = true;
                    isWallUnstick = true;
                }
            }

            if (shouldCancel) {
                if (isWallUnstick && *reinterpret_cast<const int16_t*>(cube + 0x182) == -1) {
                    reinterpret_cast<void(__thiscall*)(void*)>(0x48aa80)(cube);
                }
                reinterpret_cast<void(__thiscall*)(void*)>(0x48db70)(cube);
                *reinterpret_cast<int32_t*>(cube + 0x18c) = 0; // clear rollAxis
                g_playerInWallLipCrest = false;
                MarkCubeInterpSnap(cube);
            }
        }
    }

    // Run original Cube::startRollIfIdle (0x48d0b0): if cancelled to state==0 and a new
    // perpendicular direction key is held, movement starts in the new direction on this exact tick.
    reinterpret_cast<void(__thiscall*)(void*)>(0x48d0b0)(cube);
}

static void __declspec(naked) hk_cubePreStartRollCancel() {
    // Replaces 5B `call 0x48d0b0` at 0x49043f (`ecx` = Cube*, __thiscall, 0 stack args).
    __asm {
        push ecx
        call CubePreStartRollCancel_Impl
        add esp, 4
        ret
    }
}


} // namespace

void RegisterCamera() {
    using namespace edgemod;

    // 4. Camera Angle, Near/Far & Skybox
    {
        const uint8_t exSetFov[7] = {0x55, 0x8b, 0xec, 0x80, 0x7d, 0x08, 0x00};
        RegRelJmp(0x481bb0, exSetFov, 7, 7, &hk_setFov, 0x90);

        const uint8_t exPsy[5] = {0x5d, 0xc2, 0x10, 0x00, 0xcc};
        RegRelJmp(0x4357f7, exPsy, 5, 5, &hk_perspScaleY, 0x90);

        const uint8_t exFrust[6] = {0x55, 0x8b, 0xec, 0xd9, 0x45, 0x08};
        RegRelJmp(0x435750, exFrust, 6, 6, &hk_frustumSetFov, 0x90);

        const uint8_t exCfv[7] = {0x8b, 0x55, 0xf4, 0x80, 0x7a, 0x10, 0x00};
        RegRelJmp(0x47ba3b, exCfv, 7, 7, &hk_camFovVertigo, 0x90);

        const uint8_t exMul[8] = {0xa1, 0x80, 0x90, 0x5f, 0x00, 0xd9, 0x40, 0x34};
        RegRelJmp(0x47ba5f, exMul, 8, 8, &hk_saveActiveMul, 0x90);

        const uint8_t exAnf[5] = {0xe8, 0x78, 0x7c, 0xfa, 0xff};
        RegRelCall(0x47bbc3, exAnf, 5, 5, &hk_adjustNearFar);

        const uint8_t exSbw[5] = {0xe8, 0xe6, 0xfd, 0xff, 0xff};
        RegRelCall(0x407805, exSbw, 5, 5, &hk_skyboxProjWrap);

        const uint8_t exEtTan[5] = {0xe8, 0xdb, 0xf3, 0x03, 0x00};
        RegRelCall(0x47b826, exEtTan, 5, 5, &hk_edgeTimeTanHalfFov);

        const uint8_t exPanTan[5] = {0xe8, 0xa8, 0x55, 0x02, 0x00};
        RegRelCall(0x495659, exPanTan, 5, 5, &hk_panTanHalfFov);

        const uint8_t exCamRespawn[9] = {0x38, 0x55, 0x0c, 0x0f, 0x84, 0xcb, 0x00, 0x00, 0x00};
        RegRelJmp(0x47c0a1, exCamRespawn, 9, 9, &hk_camSnapOnRespawn, 0x90);

        const uint8_t exCamFollow[5] = {0xf3, 0x0f, 0x10, 0x46, 0x28};
        RegRelJmp(0x47c564, exCamFollow, 5, 5, &hk_camFollowStep, 0x90);

        const uint8_t exRollCancel[6] = {0x8b, 0x86, 0x8c, 0x01, 0x00, 0x00};
        RegRelJmp(0x49009d, exRollCancel, 6, 6, &hk_cubeApplySpeedFwdRollCancel, 0x90);

        const uint8_t exPreStartRoll[5] = {0xe8, 0x6c, 0xcc, 0xff, 0xff};
        RegRelCall(0x49043f, exPreStartRoll, 5, 5, &hk_cubePreStartRollCancel);
    }
}
