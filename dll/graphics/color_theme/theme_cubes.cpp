#include "graphics/color_theme/theme_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

static void BeginDarkCubeLight(ScopedThemeLight& guard, const CustomThemeSettings& eff, bool isSolid) {
    uint8_t style = isSolid ? eff.darkCube : eff.hintGhost;
    if (style == 0u) {
        if (eff.playerCube != 0u) {
            guard.BeginRestorePc();
        }
    } else if (style == 1u) {
        if (isSolid) {
            uint8_t themeIdx = 0;
            uint8_t* lvl = GetLevel();
            if (lvl != nullptr) themeIdx = lvl[0x6c] & 3u;
            if (themeIdx < 2u) {
                guard.BeginSingle({0.35895f, 0.35895f, 0.35895f, 1.0f}, {-0.24874f, -0.88303f, -0.39798f});
            } else {
                guard.BeginSingle({0.24639f, 0.24639f, 0.24639f, 1.0f}, {-0.19931f, -0.92407f, -0.32614f});
            }
        } else {
            guard.BeginWorldStyle(1u);
        }
    } else {
        if (isSolid) {
            guard.BeginWorldStyle(2u);
        } else {
            guard.BeginSingle({1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, -0.8819171f, -0.4714045f});
        }
    }
}

static void __fastcall Hook_DarkCubeRender(void* cube) {
    using OrigFn = void(__thiscall*)(void*);
    MotionBlurEntityScope mbScope(cube, true, true);
    const CustomThemeSettings eff = GetEffectiveTheme();
    ScopedThemeLight darkLight;
    BeginDarkCubeLight(darkLight, eff, true);
    reinterpret_cast<OrigFn>(0x48c630)(cube);
}

struct ScopedPlayerCubeDistort {
    explicit ScopedPlayerCubeDistort(void* cube) { BeginPlayerCubeDistortion(cube); }
    ~ScopedPlayerCubeDistort() { EndCubeDistortion(); }
};

struct ScopedGhostCubeDistort {
    bool active = false;
    explicit ScopedGhostCubeDistort(void* ws, bool enable) : active(enable) {
        if (active) BeginGhostCubeDistortion(ws);
    }
    ~ScopedGhostCubeDistort() {
        if (active) EndCubeDistortion();
    }
};

struct ScopedCustomHintGhost {
    bool active = false;
    explicit ScopedCustomHintGhost(const uint8_t* ws, uint8_t style) : active(style == 1u || style == 2u) {
        if (active) BeginCustomHintGhostOverride(ws, style);
    }
    ~ScopedCustomHintGhost() {
        if (active) EndCustomHintGhostOverride();
    }
};

static void __fastcall Hook_GhostCubeTransparents(void* renderer) {
    using OrigFn = void(__thiscall*)(void*);
    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
    bool isGhostDarkCube = (ws != nullptr && ws[0x48] == 0);
    bool isSolidDarkCube = (ws != nullptr && ws[0x48] != 0);
    ScopedThemeLight darkLight;
    if (isSolidDarkCube) {
        BeginDarkCubeLight(darkLight, eff, true);
    } else if (isGhostDarkCube && eff.hintGhost == 0u) {
        BeginDarkCubeLight(darkLight, eff, false);
    }
    bool usePcDistort = isGhostDarkCube && (eff.hintGhost == 0u);
    ScopedGhostCubeDistort ghostDistort(ws, usePcDistort);
    ScopedCustomHintGhost  customGhost(ws, isGhostDarkCube ? eff.hintGhost : 0u);
    reinterpret_cast<OrigFn>(0x407410)(renderer);
}

static void __fastcall Hook_HintGhostRender(void* cube) {
    using OrigFn = void(__thiscall*)(void*);
    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);

    static const uint8_t* s_pcGhostWs = nullptr;
    static uint32_t s_pcGhostLastFrame = 0;
    static uint8_t s_pcGhostPrevA = 0;
    static uint8_t s_pcGhostCurA = 0;
    static bool s_pcGhostHasPrev = false;

    if (eff.hintGhost == 0u && cube != nullptr && ws != nullptr) {
        uint8_t* mat = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(cube) + 0x204);
        if (mat != nullptr) {
            uint32_t wsFrame = *reinterpret_cast<const uint32_t*>(ws + 0x04);
            if (ws != s_pcGhostWs || wsFrame < s_pcGhostLastFrame) {
                s_pcGhostHasPrev = false;
            }
            if (wsFrame != s_pcGhostLastFrame || !s_pcGhostHasPrev) {
                uint8_t freshA = mat[0x3f];
                s_pcGhostPrevA = s_pcGhostHasPrev ? s_pcGhostCurA : freshA;
                s_pcGhostCurA = freshA;
                s_pcGhostHasPrev = true;
                s_pcGhostLastFrame = wsFrame;
                s_pcGhostWs = ws;
            }
            const uint8_t* sm = GetScreenMgr();
            uint32_t state = (sm != nullptr) ? *reinterpret_cast<const uint32_t*>(sm + 0x50) : 0u;
            if (state != 0x12u || IsGraphicsPreviewActive()) {
                uint8_t smoothA = s_pcGhostCurA;
                if (state == 0x11u) {
                    float a = std::clamp(g_uiAlpha, 0.0f, 1.0f);
                    smoothA = static_cast<uint8_t>(std::clamp(
                        static_cast<int>(std::lround(
                            static_cast<float>(s_pcGhostPrevA) +
                            static_cast<float>(static_cast<int>(s_pcGhostCurA) - static_cast<int>(s_pcGhostPrevA)) * a
                        )),
                        0, 255
                    ));
                }
                mat[0x3f] = smoothA;
                mat[0x43] = smoothA;
                *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
            }
        }
    } else if (ws == nullptr) {
        s_pcGhostWs = nullptr;
        s_pcGhostHasPrev = false;
    }

    ScopedThemeLight darkLight;
    if (eff.hintGhost == 0u) {
        BeginDarkCubeLight(darkLight, eff, false);
    }
    bool usePcDistort = (eff.hintGhost == 0u);
    ScopedGhostCubeDistort ghostDistort(ws, usePcDistort);
    ScopedCustomHintGhost  customGhost(ws, eff.hintGhost);
    reinterpret_cast<OrigFn>(0x48c670)(cube);
}

static int32_t g_curMatCubeType = 0;

static uint8_t GetEffectiveCubeMatStyle() {
    const CustomThemeSettings eff = GetEffectiveTheme();
    if (g_curMatCubeType == 0) return eff.playerCube;
    const uint8_t* ws = *reinterpret_cast<const uint8_t* const*>(0x5f9064);
    if (ws != nullptr && ws[0x48] == 0) {
        return eff.hintGhost;
    }
    return eff.darkCube;
}

static bool IsPcHintGhostWithJavaPlayerCube() {
    if (g_curMatCubeType != 1) return false;
    const uint8_t* ws = *reinterpret_cast<const uint8_t* const*>(0x5f9064);
    if (ws == nullptr || ws[0x48] != 0) return false;
    const CustomThemeSettings eff = GetEffectiveTheme();
    return (eff.hintGhost == 0u && eff.playerCube == 2u);
}

static void* __cdecl Hook_ComputeCubeDiffuse(
    uint8_t* out, const uint8_t* baseColor,
    int multR, int multG, int multB,
    int addR, int addG, int addB
) {
    uint8_t style = GetEffectiveCubeMatStyle();
    if (style == 2u) {
        constexpr float kInvDenom = 1.0f / (2.0f * 0.8819171f);
        for (int c = 0; c < 3; ++c) {
            int v = static_cast<int>(std::lround(static_cast<float>(g_javaCubeDeltaTopRight[c]) * kInvDenom));
            out[c] = static_cast<uint8_t>(std::clamp(v, 0, 255));
        }
        out[3] = baseColor[3];
        return out;
    }
    uint8_t cleanBase[4]{};
    if (baseColor != nullptr && IsPcHintGhostWithJavaPlayerCube()) {
        cleanBase[0] = static_cast<uint8_t>((g_rawCubePal15 >> 16) & 0xffu);
        cleanBase[1] = static_cast<uint8_t>((g_rawCubePal15 >> 8) & 0xffu);
        cleanBase[2] = static_cast<uint8_t>(g_rawCubePal15 & 0xffu);
        cleanBase[3] = baseColor[3];
        baseColor = cleanBase;
    }
    using OrigFn = void*(__cdecl*)(uint8_t*, const uint8_t*, int, int, int, int, int, int);
    return reinterpret_cast<OrigFn>(0x490e30)(out, baseColor, multR, multG, multB, addR, addG, addB);
}

static void __declspec(naked) Hook_ComputeCubeDiffuse_Naked() {
    __asm {
        mov eax, dword ptr [esi]
        mov g_curMatCubeType, eax
        jmp Hook_ComputeCubeDiffuse
    }
}

static void* __cdecl Hook_ComputeCubeMatColor(
    uint8_t* out, const uint8_t* baseColor,
    int multR, int multG, int multB,
    int addR, int addG, int addB
) {
    uint8_t style = GetEffectiveCubeMatStyle();
    if (style != 0u) {
        int targetScale = (style == 2u) ? 254 : 255;
        auto scaleMult = [targetScale](int m) -> int {
            if (m <= 0) return 0;
            return (std::min)(255, (m * targetScale + 111) / 223);
        };
        multR = scaleMult(multR);
        multG = scaleMult(multG);
        multB = scaleMult(multB);
    }
    uint8_t cleanBase[4]{};
    if (baseColor != nullptr && IsPcHintGhostWithJavaPlayerCube()) {
        cleanBase[0] = static_cast<uint8_t>((g_rawCubePal15 >> 16) & 0xffu);
        cleanBase[1] = static_cast<uint8_t>((g_rawCubePal15 >> 8) & 0xffu);
        cleanBase[2] = static_cast<uint8_t>(g_rawCubePal15 & 0xffu);
        cleanBase[3] = baseColor[3];
        baseColor = cleanBase;
    }
    using OrigFn = void*(__cdecl*)(uint8_t*, const uint8_t*, int, int, int, int, int, int);
    return reinterpret_cast<OrigFn>(0x490e30)(out, baseColor, multR, multG, multB, addR, addG, addB);
}

static void __declspec(naked) Hook_ComputeCubeMatColor_Naked() {
    __asm {
        mov eax, dword ptr [esi]
        mov g_curMatCubeType, eax
        jmp Hook_ComputeCubeMatColor
    }
}

struct CubeMatColors {
    uint8_t amb[4]{};
    uint8_t diff[4]{};
    uint8_t emi[4]{};
    bool    valid = false;
};

static bool          s_pauseCubeActive     = false;
static double        s_pauseCubeTickAcc    = 0.0;
static uint8_t       s_pauseCubeLastStyle  = 0;
static uint8_t       s_pauseGhostLastStyle = 0;
static CubeMatColors s_pausePlayerPrev{};
static CubeMatColors s_pausePlayerCur{};
static CubeMatColors s_pauseGhostPrev{};
static CubeMatColors s_pauseGhostCur{};

static void SeedCubeMatColorsFromCube(const uint8_t* cube, CubeMatColors* out) {
    if (cube == nullptr) {
        out->valid = false;
        return;
    }
    const uint8_t* mat = *reinterpret_cast<const uint8_t* const*>(cube + 0x204);
    if (mat == nullptr) {
        out->valid = false;
        return;
    }
    std::memcpy(out->amb,  mat + 0x3c, 4);
    std::memcpy(out->diff, mat + 0x40, 4);
    std::memcpy(out->emi,  mat + 0x48, 4);
    out->valid = true;
}

static void ComputeCubeMaterialColors(
    const uint8_t* ws, const uint8_t* cube, bool isHintGhost, uint32_t visTickForGhost, CubeMatColors* out
) {
    if (ws == nullptr || cube == nullptr || out == nullptr) {
        if (out != nullptr) out->valid = false;
        return;
    }
    uint32_t pal15 = *reinterpret_cast<const uint32_t*>(0x5f914c);
    uint8_t baseColor[4] = {
        static_cast<uint8_t>((pal15 >> 16) & 0xffu),
        static_cast<uint8_t>((pal15 >> 8) & 0xffu),
        static_cast<uint8_t>(pal15 & 0xffu),
        0xffu
    };

    if (!isHintGhost) {
        float flashT = *reinterpret_cast<const float*>(cube + 0x2a8);
        if (flashT > 0.0f) {
            uint8_t flashCol[4] = {
                *reinterpret_cast<const uint8_t*>(0x5e3de4),
                *reinterpret_cast<const uint8_t*>(0x5e3de5),
                *reinterpret_cast<const uint8_t*>(0x5e3de6),
                0xffu
            };
            uint8_t tmp[4]{};
            reinterpret_cast<void*(__cdecl*)(uint8_t*, const uint8_t*, const uint8_t*, float)>(0x490ce0)(
                tmp, baseColor, flashCol, flashT
            );
            std::memcpy(baseColor, tmp, 4);
        }
    } else {
        uint32_t m = visTickForGhost % 10u;
        int32_t b = (m < 5u)
            ? static_cast<int32_t>(5u * (50u + m))
            : static_cast<int32_t>(5u * (60u - m));
        if (ws[0x50] != 0u) {
            int32_t fadeIn = *reinterpret_cast<const int32_t*>(ws + 0x64);
            if (fadeIn > 0) {
                b = (((6 - fadeIn) * 4096 / 6) * 250) >> 12;
            }
        } else {
            int32_t fadeOut = *reinterpret_cast<const int32_t*>(ws + 0x68);
            if (fadeOut > 0) {
                b = ((fadeOut * 4096 / 5) * 250) >> 12;
            }
        }
        baseColor[3] = static_cast<uint8_t>(std::clamp(b / 2, 0, 255));
    }

    void** cfgPtr = reinterpret_cast<void**(__cdecl*)()>(0x4764c0)();
    void* cfg = (cfgPtr != nullptr) ? *cfgPtr : nullptr;
    if (cfg == nullptr) {
        out->valid = false;
        return;
    }
    auto cfgInt = reinterpret_cast<int(__thiscall*)(void*, int)>(0x4408f0);

    g_curMatCubeType = isHintGhost ? 1 : 0;
    Hook_ComputeCubeDiffuse(
        out->diff, baseColor,
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1c4)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1c8)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1cc)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1d0)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1d4)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1d8))
    );
    Hook_ComputeCubeMatColor(
        out->amb, baseColor,
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1dc)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1e0)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1e4)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1e8)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1ec)),
        cfgInt(cfg, *reinterpret_cast<const int*>(cube + 0x1f0))
    );
    out->emi[0] = *reinterpret_cast<const uint8_t*>(0x5f88e0);
    out->emi[1] = *reinterpret_cast<const uint8_t*>(0x5f88e1);
    out->emi[2] = *reinterpret_cast<const uint8_t*>(0x5f88e2);
    out->emi[3] = 0xffu;
    out->valid = true;
}

static void WriteLerpedCubeMat(
    uint8_t* cube, const CubeMatColors& prev, const CubeMatColors& cur, float frac
) {
    if (cube == nullptr || !cur.valid) return;
    uint8_t* mat = *reinterpret_cast<uint8_t**>(cube + 0x204);
    if (mat == nullptr) return;
    const CubeMatColors& p = prev.valid ? prev : cur;
    float f = std::clamp(frac, 0.0f, 1.0f);
    auto lerp4 = [f](const uint8_t a[4], const uint8_t b[4], uint8_t out[4]) {
        for (int i = 0; i < 4; ++i) {
            int v = static_cast<int>(std::lround(
                static_cast<float>(a[i]) + static_cast<float>(static_cast<int>(b[i]) - static_cast<int>(a[i])) * f
            ));
            out[i] = static_cast<uint8_t>(std::clamp(v, 0, 255));
        }
    };
    lerp4(p.amb,  cur.amb,  mat + 0x3c);
    lerp4(p.diff, cur.diff, mat + 0x40);
    lerp4(p.emi,  cur.emi,  mat + 0x48);
    *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
}

static void __fastcall Hook_StartLevelResetPlayerCube(
    void* cube, void* /*edx*/, const int32_t* gridPos, uint8_t isLevelStart
) {
    reinterpret_cast<void(__thiscall*)(void*, const int32_t*, uint8_t)>(0x48dc30)(cube, gridPos, isLevelStart);

    uint8_t* ws  = GetWorldScreen();
    uint8_t* lvl = GetLevel();
    if (ws == nullptr || lvl == nullptr || cube == nullptr) return;

    // Pre-compute g_cubePalette (0x5f9110..0x5f914f), g_rawCubePal15, and g_javaCubeDeltaTopRight
    // for the new level's theme without advancing g_cubePalettePhase (0x5f9104) so Tick 0 reads
    // the real initial player cube color instead of 0x00000000 (dark cube) or a stale level color.
    int theme = *reinterpret_cast<const int*>(lvl + 0x6c);
    uint32_t savedPhase = *reinterpret_cast<const uint32_t*>(0x5f9104);
    Hook_ComputeCubePalette(theme);
    *reinterpret_cast<uint32_t*>(0x5f9104) = savedPhase;

    // Seed the computed initial diffuse/ambient/emissive into all 3 LevelInterpState buffers
    // (cubes[0] at +0x0c: +0x35 diffuse, +0x39 ambient, +0x3d emissive) and directly onto
    // playerCube->material ([cube+0x204]: +0x3c ambient, +0x40 diffuse, +0x48 emissive, +0x08 |= 0x40)
    // so Frame 0 and Tick 0/1 interpolation never blend from uninitialized white or black.
    CubeMatColors initCol{};
    ComputeCubeMaterialColors(ws, static_cast<const uint8_t*>(cube), false, 0u, &initCol);
    if (!initCol.valid) return;

    uint8_t* const* interpBufs = reinterpret_cast<uint8_t* const*>(lvl + 0xa8);
    for (int i = 0; i < 3; ++i) {
        uint8_t* state = interpBufs[i];
        if (state == nullptr) continue;
        uint8_t* cubeInterp = state + 0x0c;
        std::memcpy(cubeInterp + 0x35, initCol.diff, 4);
        std::memcpy(cubeInterp + 0x39, initCol.amb,  4);
        std::memcpy(cubeInterp + 0x3d, initCol.emi,  4);
    }

    uint8_t* mat = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(cube) + 0x204);
    if (mat != nullptr) {
        std::memcpy(mat + 0x3c, initCol.amb,  4);
        std::memcpy(mat + 0x40, initCol.diff, 4);
        std::memcpy(mat + 0x48, initCol.emi,  4);
        *reinterpret_cast<uint32_t*>(mat + 0x08) |= 0x40u;
    }
}

} // namespace

namespace edgemod {

void __cdecl ResetPausedLevelVisualsState() {
    s_pauseCubeActive = false;
    s_pauseCubeTickAcc = 0.0;
    s_pausePlayerPrev.valid = false;
    s_pausePlayerCur.valid = false;
    s_pauseGhostPrev.valid = false;
    s_pauseGhostCur.valid = false;
}

void __cdecl UpdatePausedLevelVisuals(uint8_t* ws, float dt, bool wsFrozen) {
    if (ws == nullptr) return;
    uint8_t* lvl = GetLevel();

    // 1. Keep PC finish platform, shrinker, and all-theme prism spinning animations running
    if (lvl != nullptr) {
        auto modelUpdate = reinterpret_cast<void(__thiscall*)(void*)>(0x421590);
        uint8_t* fin = *reinterpret_cast<uint8_t**>(lvl + 0x0);
        if (fin != nullptr) {
            void* finModel = *reinterpret_cast<void**>(fin + 0xc);
            if (finModel != nullptr) modelUpdate(finModel);
        }

        int32_t shrinkerCount = *reinterpret_cast<const int32_t*>(lvl + 0x50);
        uint8_t** shrinkers = *reinterpret_cast<uint8_t***>(lvl + 0x54);
        if (shrinkers != nullptr && shrinkerCount > 0) {
            for (int32_t i = 0; i < shrinkerCount; ++i) {
                uint8_t* sh = shrinkers[i];
                if (sh != nullptr && sh[0x10] != 0u) {
                    void* shModel = *reinterpret_cast<void**>(sh + 0x18);
                    if (shModel != nullptr) modelUpdate(shModel);
                }
            }
        }

        int32_t prismCount = *reinterpret_cast<const int32_t*>(lvl + 0x30);
        uint8_t** prisms = *reinterpret_cast<uint8_t***>(lvl + 0x34);
        if (prisms != nullptr && prismCount > 0) {
            for (int32_t i = 0; i < prismCount; ++i) {
                uint8_t* pr = prisms[i];
                if (pr != nullptr && *reinterpret_cast<void* const*>(pr + 0x24) == nullptr && pr[0x18] != 0u) {
                    void* prModel = *reinterpret_cast<void**>(pr + 0x1c);
                    void* prShadow = *reinterpret_cast<void**>(pr + 0x2c);
                    if (prModel != nullptr) modelUpdate(prModel);
                    if (prShadow != nullptr) modelUpdate(prShadow);
                }
            }
        }
    }

    // 2. Advance Player Cube & PC Hint Ghost palette/material colors smoothly at 30 Hz + sub-tick lerp
    if (!wsFrozen || lvl == nullptr) return;

    int theme = *reinterpret_cast<const int*>(lvl + 0x6c);
    uint8_t* cube0 = *reinterpret_cast<uint8_t**>(ws + 0x34);
    uint8_t* cube1 = *reinterpret_cast<uint8_t**>(ws + 0x38);
    bool hasPlayer = (cube0 != nullptr && cube0[0x171] == 0u);
    bool hasHintGhost = (cube1 != nullptr && ws[0x48] == 0u &&
                         (ws[0x50] != 0u || *reinterpret_cast<const int32_t*>(ws + 0x68) > 0));
    const CustomThemeSettings eff = GetEffectiveTheme();

    auto stepOneCubeTick = [&](uint32_t visTick, bool shiftPrev) {
        uint32_t origWsFrame = *reinterpret_cast<uint32_t*>(ws + 0x4);
        *reinterpret_cast<uint32_t*>(ws + 0x4) = visTick;
        Hook_ComputeCubePalette(theme);
        *reinterpret_cast<uint32_t*>(ws + 0x4) = origWsFrame;

        if (shiftPrev) s_pausePlayerPrev = s_pausePlayerCur;
        if (hasPlayer) {
            ComputeCubeMaterialColors(ws, cube0, false, visTick, &s_pausePlayerCur);
        } else {
            s_pausePlayerCur.valid = false;
        }

        if (shiftPrev) s_pauseGhostPrev = s_pauseGhostCur;
        if (hasHintGhost) {
            ComputeCubeMaterialColors(ws, cube1, true, visTick, &s_pauseGhostCur);
        } else {
            s_pauseGhostCur.valid = false;
        }
    };

    uint32_t baseVisTick = *reinterpret_cast<const uint32_t*>(ws + 0x4)
                         + static_cast<uint32_t>(std::floor(GetPauseExtraTicks()));

    if (!s_pauseCubeActive) {
        if (hasPlayer) SeedCubeMatColorsFromCube(cube0, &s_pausePlayerPrev);
        else s_pausePlayerPrev.valid = false;
        if (hasHintGhost) SeedCubeMatColorsFromCube(cube1, &s_pauseGhostPrev);
        else s_pauseGhostPrev.valid = false;
        stepOneCubeTick(baseVisTick, false);
        s_pauseCubeActive = true;
        s_pauseCubeTickAcc = 0.0;
    } else if (eff.playerCube != s_pauseCubeLastStyle || eff.hintGhost != s_pauseGhostLastStyle) {
        uint32_t savedPhase = *reinterpret_cast<uint32_t*>(0x5f9104);
        stepOneCubeTick(baseVisTick, false);
        *reinterpret_cast<uint32_t*>(0x5f9104) = savedPhase;
        s_pausePlayerPrev = s_pausePlayerCur;
        s_pauseGhostPrev = s_pauseGhostCur;
    }
    s_pauseCubeLastStyle = eff.playerCube;
    s_pauseGhostLastStyle = eff.hintGhost;

    s_pauseCubeTickAcc += static_cast<double>(dt) * 30.0;
    int steps = 0;
    while (s_pauseCubeTickAcc >= 1.0 && steps < 4) {
        s_pauseCubeTickAcc -= 1.0;
        stepOneCubeTick(baseVisTick, true);
        ++steps;
    }
    if (s_pauseCubeTickAcc >= 1.0) {
        s_pauseCubeTickAcc = std::fmod(s_pauseCubeTickAcc, 1.0);
    }

    float frac = static_cast<float>(std::clamp(s_pauseCubeTickAcc, 0.0, 1.0));
    if (hasPlayer) {
        WriteLerpedCubeMat(cube0, s_pausePlayerPrev, s_pausePlayerCur, frac);
    }
    if (hasHintGhost && eff.hintGhost == 0u) {
        WriteLerpedCubeMat(cube1, s_pauseGhostPrev, s_pauseGhostCur, frac);
    }
}


uint32_t __cdecl GetCleanHintGhostBaseRgb() {
    return g_rawCubePal15;
}

uint32_t __fastcall RenderPlayerCubeWithColorTheme(void* cube) {
    using OrigFn = uint32_t(__thiscall*)(void*);
    MotionBlurEntityScope mbScope(cube, true, true);
    uint32_t ret = 0;
    {
        ScopedThemeLight cubeLight;
        if (GetEffectiveTheme().playerCube == 2u) {
            cubeLight.BeginSingle({1.0f, 1.0f, 1.0f, 1.0f}, {0.0f, -0.8819171f, -0.4714045f});
        }
        ScopedPlayerCubeDistort cubeDistort(cube);
        ret = reinterpret_cast<OrigFn>(0x48c630)(cube);
    }
    return ret;
}

} // namespace edgemod

void RegisterColorThemeCubes() {
    using namespace edgemod;

    // 4. Cube::update Cube::computeMaterialColor (0x490c82, 5B)
    static const uint8_t exCubeMat[5] = {0xe8, 0xa9, 0x01, 0x00, 0x00};
    RegRelCall(0x490c82, exCubeMat, 5, 5, &Hook_ComputeCubeMatColor_Naked);


    // 16. Cube::update Diffuse computeMaterialColor (0x490bd5, 5B)
    static const uint8_t exCubeDiff[5] = {0xe8, 0x56, 0x02, 0x00, 0x00};
    RegRelCall(0x490bd5, exCubeDiff, 5, 5, &Hook_ComputeCubeDiffuse_Naked);

    // 17. WorldScreen::render Ghost Cube::render Transparents (0x47b406, 5B)
    static const uint8_t exGhostCubeTransp[5] = {0xe8, 0x05, 0xc0, 0xf8, 0xff};
    RegRelCall(0x47b406, exGhostCubeTransp, 5, 5, &Hook_GhostCubeTransparents);


    // 22. WorldScreen::render DarkCube Cube::render (0x47b3f8, 5B)
    static const uint8_t exDarkCubeRender[5] = {0xe8, 0x33, 0x12, 0x01, 0x00};
    RegRelCall(0x47b3f8, exDarkCubeRender, 5, 5, &Hook_DarkCubeRender);

    // 23. WorldScreen::render HintGhost Cube::renderGhost (0x47b3ff, 5B)
    static const uint8_t exHintGhostRender[5] = {0xe8, 0x6c, 0x12, 0x01, 0x00};
    RegRelCall(0x47b3ff, exHintGhostRender, 5, 5, &Hook_HintGhostRender);

    // 24. WorldScreen::start Cube::resetToGrid (0x47f969, 5B)
    static const uint8_t exStartResetCube[5] = {0xe8, 0xc2, 0xe2, 0x00, 0x00};
    RegRelCall(0x47f969, exStartResetCube, 5, 5, &Hook_StartLevelResetPlayerCube);
}
