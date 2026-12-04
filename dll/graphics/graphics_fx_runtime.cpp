#include "config/mod_state.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

uint8_t g_graphicsLoaded   = 0;
float   g_prismOverrideSec = 0.0f;
int32_t g_aaLevels[5]      = {0, 0, 0, 0, 0};
int     g_aaLevelCount     = 0;

static int GetLevelThemeIdx() {
    uint8_t* lvl = GetLevel();
    if (lvl == nullptr) return 0;
    uint32_t t = *reinterpret_cast<uint32_t*>(lvl + 0x6c);
    return (t <= 3u) ? static_cast<int>(t) : 0;
}

static float GetBcfgFloat(uint32_t handle) {
    void** ppBcfg = reinterpret_cast<void**(__cdecl*)()>(0x4764c0)();
    if (ppBcfg == nullptr || *ppBcfg == nullptr) return 0.0f;
    return reinterpret_cast<float(__thiscall*)(void*, uint32_t)>(0x4408c0)(*ppBcfg, handle);
}

void ProbeSupportedAaLevels() {
    g_aaLevels[0] = 0;
    g_aaLevelCount = 1;
    uint8_t* renderer = GetRenderer();
    if (renderer == nullptr) return;
    using SetAaFn = int(__thiscall*)(void*, int, int);
    auto setAa = reinterpret_cast<SetAaFn>(0x405a60);
    uint8_t oldEn = renderer[0x2];
    int32_t oldSamples = *reinterpret_cast<int32_t*>(renderer + 0x14);
    static const int32_t kCandidates[4] = {2, 4, 8, 16};
    for (int32_t cand : kCandidates) {
        int got = setAa(renderer, 1, cand);
        if (got == cand && g_aaLevelCount < 5) {
            g_aaLevels[g_aaLevelCount++] = cand;
        }
    }
    setAa(renderer, oldEn ? 1 : 0, oldSamples);
}

void SyncCubeScreenEffectNow(uint8_t* sm) {
    if (sm == nullptr) return;
    uint8_t* fx = *reinterpret_cast<uint8_t**>(sm + 0x304);
    if (fx == nullptr) return;

    float baseSepCfg = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x40));
    float baseSep = (g_chromaAb != 0) ? baseSepCfg : 0.0f;
    float baseWhite = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x50));
    if (baseWhite <= 0.0f) baseWhite = 1.0f;

    float* pCurSep = reinterpret_cast<float*>(fx + 0x4c);
    float* pCurWhite = reinterpret_cast<float*>(fx + 0x68);
    if (g_prismVfx == 0) {
        g_prismOverrideSec = 0.0f;
        *pCurSep = baseSep;
        *pCurWhite = baseWhite;
    } else {
        if (*pCurSep < baseSep || (g_chromaAb == 0 && *pCurSep <= baseSepCfg + 0.01f)) {
            *pCurSep = baseSep;
        }
        if (*pCurWhite < baseWhite) {
            *pCurWhite = baseWhite;
        }
    }
}

void SyncGraphicsRuntime(uint8_t* sm, bool forceAaReset) {
    if (sm == nullptr) return;
    uint8_t* renderer = GetRenderer();
    uint8_t* pp = (renderer != nullptr) ? *reinterpret_cast<uint8_t**>(renderer + 0xb0) : nullptr;
    bool ppSupported = (pp != nullptr && reinterpret_cast<bool(__thiscall*)(void*)>(0x41fd30)(pp));

    if (renderer != nullptr && (forceAaReset || g_aaSamples > 0)) {
        using SetAaFn = int(__thiscall*)(void*, int, int);
        auto setAa = reinterpret_cast<SetAaFn>(0x405a60);
        int req = (g_aaSamples > 0) ? g_aaSamples : 0;
        int actual = setAa(renderer, req > 0 ? 1 : 0, req);
        if (actual <= 0) {
            g_aaSamples = 0;
            setAa(renderer, 0, 0);
        } else {
            g_aaSamples = actual;
        }
    }

    bool needPp = (g_chromaAb != 0 || g_prismVfx != 0 || (ppSupported && g_aaSamples > 0));
    bool wasPp = (pp != nullptr && pp[0x21] != 0);
    sm[0x2b5] = needPp ? 1u : 0u;
    if (needPp != wasPp) {
        reinterpret_cast<void(__thiscall*)(void*, int)>(0x482600)(sm, needPp ? 1 : 0);
    } else if (ppSupported && needPp && forceAaReset) {
        // Recreate [pp+0x18] MSAA target on the live device without calling 0x4816d0 (which toggles fullscreen).
        reinterpret_cast<void(__thiscall*)(void*)>(0x4204a0)(pp);
        reinterpret_cast<void(__thiscall*)(void*)>(0x41fdc0)(pp);
    }

    if (!ppSupported && forceAaReset && renderer != nullptr) {
        reinterpret_cast<void(__thiscall*)(void*, int, int)>(0x4816d0)(sm, g_aaSamples, 1);
        ApplyUiScale(sm);
    }
    SyncCubeScreenEffectNow(sm);
}

static void __cdecl CubeFxUpdate_Impl(uint8_t* fx) {
    if (fx == nullptr) return;
    constexpr double kTickDt = 0.03333333507180214; // matches 0x578108

    float baseSepCfg = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x40));
    float prismSep   = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x44));
    float sepTime    = (g_prismOverrideSec > 0.0f) ? g_prismOverrideSec : GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x48));
    float targetSep  = (g_chromaAb != 0) ? baseSepCfg : 0.0f;

    float curSep = *reinterpret_cast<float*>(fx + 0x4c);
    if (g_prismVfx == 0) {
        curSep = targetSep;
    } else if (curSep > targetSep) {
        if (sepTime > 0.0001f) {
            double ticks = static_cast<double>(sepTime) / kTickDt;
            double step = (static_cast<double>(prismSep) - static_cast<double>(targetSep)) / ticks;
            if (step > 0.0) {
                curSep = static_cast<float>(static_cast<double>(curSep) - step);
                if (curSep < targetSep) curSep = targetSep;
            } else {
                curSep = targetSep;
            }
        } else {
            curSep = targetSep;
        }
    } else {
        curSep = targetSep;
    }
    *reinterpret_cast<float*>(fx + 0x4c) = curSep;

    int theme        = GetLevelThemeIdx();
    float baseWhite  = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x50));
    float prismWhite = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x54 + theme * 4));
    float whiteTime  = (g_prismOverrideSec > 0.0f) ? g_prismOverrideSec : GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x64));

    float curWhite = *reinterpret_cast<float*>(fx + 0x68);
    if (curWhite > baseWhite) {
        if (whiteTime > 0.0001f) {
            double ticks = static_cast<double>(whiteTime) / kTickDt;
            double step = (static_cast<double>(prismWhite) - static_cast<double>(baseWhite)) / ticks;
            if (step > 0.0) {
                curWhite = static_cast<float>(static_cast<double>(curWhite) - step);
                if (curWhite < baseWhite) curWhite = baseWhite;
            } else {
                curWhite = baseWhite;
            }
        } else {
            curWhite = baseWhite;
        }
    } else {
        curWhite = baseWhite;
    }
    *reinterpret_cast<float*>(fx + 0x68) = curWhite;

    if (curSep <= targetSep && curWhite <= baseWhite) {
        g_prismOverrideSec = 0.0f;
    }
}

static void __declspec(naked) hk_cubeFxUpdate() {
    __asm {
        push ecx
        call CubeFxUpdate_Impl
        add esp, 4
        ret
    }
}

static void __cdecl CubeFxTrigger_Impl(uint8_t* fx, int type) {
    if (fx == nullptr) return;
    if (type == 1) {
        if (g_prismVfx == 0) return;
        g_prismOverrideSec = (g_prismVfx == 3) ? 1.0f : ((g_prismVfx == 2) ? 0.5f : 0.0f);
        *reinterpret_cast<float*>(fx + 0x4c) = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x44));
        int theme = GetLevelThemeIdx();
        *reinterpret_cast<float*>(fx + 0x68) = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x54 + theme * 4));
    } else if (type == 2) {
        if (IsGraphicsPreviewActive() || IsGraphicsPreviewLoading()) {
            return;
        }
        g_prismOverrideSec = 0.0f;
        int theme = GetLevelThemeIdx();
        *reinterpret_cast<float*>(fx + 0x68) = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x54 + theme * 4));
    }
}

static void ResetPreviewCubeFxWhiteFlash_Impl() {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint8_t* fx = *reinterpret_cast<uint8_t**>(sm + 0x304);
    if (fx == nullptr) return;
    if (g_prismOverrideSec <= 0.0f) {
        float baseWhite = GetBcfgFloat(*reinterpret_cast<uint32_t*>(fx + 0x50));
        if (baseWhite <= 0.0f) baseWhite = 1.0f;
        *reinterpret_cast<float*>(fx + 0x68) = baseWhite;
    }
}

void TriggerPrismVfxPreviewInternal() {
    if (g_prismVfx == 0) return;
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint8_t* fx = *reinterpret_cast<uint8_t**>(sm + 0x304);
    if (fx != nullptr) {
        CubeFxTrigger_Impl(fx, 1);
    }
}

static void __declspec(naked) hk_cubeFxTrigger() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call CubeFxTrigger_Impl
        add esp, 8
        ret 4
    }
}

static void __cdecl CreatePostEffectsTail_Impl(uint8_t* sm) {
    if (sm == nullptr) return;
    // Route ScreenMgr slot 2 (Pause / Level Finished, normally BoxBlur) to CubeScreenEffect (no blur).
    reinterpret_cast<void(__thiscall*)(void*, void*)>(0x4ecfd0)(sm + 0x2fc, sm + 0x304);
    SyncCubeScreenEffectNow(sm);
}

static void __declspec(naked) hk_createPostEffectsTail() {
    __asm {
        push edi
        call CreatePostEffectsTail_Impl
        add esp, 4
        pop esi
        pop edi
        ret
    }
}

static void __cdecl ApplyStartupGraphics_Impl(uint8_t* sm) {
    if (sm == nullptr) return;
    if (!g_graphicsLoaded) {
        uint8_t legacyFx = sm[0x2b5];
        g_prismVfx = legacyFx ? 1u : 0u;
        g_chromaAb = legacyFx ? 1u : 0u;
        g_aaSamples = GetLegacyDefaultAa(legacyFx);
        g_graphicsLoaded = 1;
    }
    ProbeSupportedAaLevels();

    bool needPp = (g_chromaAb != 0 || g_prismVfx != 0);
    sm[0x2b5] = needPp ? 1u : 0u;
    reinterpret_cast<void(__thiscall*)(void*, int)>(0x482600)(sm, needPp ? 1 : 0);

    uint8_t* renderer = GetRenderer();
    if (renderer != nullptr) {
        using SetAaFn = int(__thiscall*)(void*, int, int);
        auto setAa = reinterpret_cast<SetAaFn>(0x405a60);
        int req = (g_aaSamples > 0) ? g_aaSamples : 0;
        int actual = setAa(renderer, req > 0 ? 1 : 0, req);
        if (actual <= 0) {
            g_aaSamples = 0;
            setAa(renderer, 0, 0);
        } else {
            g_aaSamples = actual;
        }
    }
}

static void __declspec(naked) hk_startupGraphics() {
    __asm {
        push ebx
        push esi
        push edi
        push esi
        call ApplyStartupGraphics_Impl
        add esp, 4
        pop edi
        pop esi
        pop ebx
        ret
    }
}


void __cdecl ResetPreviewCubeFxWhiteFlash() {
    ResetPreviewCubeFxWhiteFlash_Impl();
}

} // namespace edgemod

void RegisterGraphicsFxRuntime() {
    using namespace edgemod;

    // 9. Split Effects (Prism VFX, Chromatic Aberration, Anti-Aliasing) & Remove Pause/Debrief Blur
    {
        static const uint8_t exCubeFxUpd[12] = {
            0x55, 0x8b, 0xec, 0x83, 0xec, 0x1c, 0x53, 0x56, 0x57, 0x8b, 0xf1, 0xe8
        };
        RegRelJmp(0x402ec0, exCubeFxUpd, 12, 5, &hk_cubeFxUpdate, 0x90, 0x403004);

        static const uint8_t exCubeFxTrig[12] = {
            0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x83, 0xe8, 0x00, 0x57, 0x8b, 0xf9
        };
        RegRelJmp(0x403010, exCubeFxTrig, 12, 5, &hk_cubeFxTrigger, 0x90, 0x403078);

        static const uint8_t exNoBlur[16] = {
            0x6a, 0x3c, 0xe8, 0xad, 0x87, 0x03, 0x00, 0x83, 0xc4, 0x04, 0x5e, 0x85, 0xc0, 0x74, 0x15, 0x8b
        };
        RegRelJmp(0x481e8c, exNoBlur, 16, 5, &hk_createPostEffectsTail, 0x90, 0x481ebe);

        static const uint8_t exStartFx[16] = {
            0x8b, 0x3d, 0x58, 0x90, 0x5f, 0x00, 0x38, 0x9e, 0xb5, 0x02, 0x00, 0x00, 0x74, 0x05, 0x83, 0xc7
        };
        RegRelCall(0x482bb0, exStartFx, 16, 0x39, &hk_startupGraphics, 0x90);
    }
}
