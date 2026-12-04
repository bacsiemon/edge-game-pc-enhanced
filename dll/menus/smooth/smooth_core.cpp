#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>

namespace {

using namespace edgemod;

struct FloatTracker {
    float* ptr;
    float  prev;
    float  tgt;
    float  last;
};

static int32_t        g_wsPrev4             = 0;
static int32_t        g_subPrev50           = 0;
static FloatTracker   g_trkPp304_4c{};
static FloatTracker   g_trkPp304_68{};
static FloatTracker   g_trkSm34{};
static float          g_camPrevFov          = 22.0f;
static float          g_camTgtFov           = 22.0f;
static bool           g_camFovValid         = false;

static const uint8_t* g_pauseVisWs          = nullptr;
static uint32_t       g_pauseVisLastWsFrame = 0;
static double         g_pauseExtraTicks     = 0.0;

} // namespace

namespace edgemod {

float          g_uiAlpha      = 0.0f;
uint8_t        g_justTicked   = 0;
uint8_t*       g_subPtr       = nullptr;
int32_t        g_subPrev4     = 0;
int32_t        g_subPrev8     = 0;
int32_t        g_subPrev4c    = 0;
int32_t        g_endPrev3c    = 0;
int32_t        g_endPrev40    = 0;
int32_t        g_msPrevC      = 0;
MsModelTracker g_mmTrackers[4]{};
uint8_t*       g_wsPtr        = nullptr;
int32_t        g_wsPrev2108   = 0;
int32_t        g_wsTgt2108    = 0;
uint32_t       g_wsPrevTst2b  = 0;
int32_t        g_wsPrevTst34  = 0;
int32_t        g_wsPrevTstX   = 0;
int32_t        g_wsPrevTstY   = 0;
uint32_t       g_rbTmp        = 0;

void __cdecl GetActiveSub(uint8_t* sm, uint8_t** outSub, uint32_t* outVtable) {
    uint8_t* ms = *reinterpret_cast<uint8_t**>(sm + 0x4c);
    if (ms != nullptr && *reinterpret_cast<uint32_t*>(ms) == 0x58af10) {
        uint32_t idx = *reinterpret_cast<uint32_t*>(sm + 0x50);
        if (idx <= 0x17) {
            uint8_t* sub = *reinterpret_cast<uint8_t**>(ms + idx * 8 + 0x44);
            if (sub != nullptr) {
                *outSub = sub;
                *outVtable = *reinterpret_cast<uint32_t*>(sub);
                return;
            }
        }
    }
    *outSub = nullptr;
    *outVtable = 0;
}

float __cdecl SmoothCounterPair(int32_t cur, int32_t prev, bool isOut) {
    if (isOut) {
        if (cur < 0 || prev < 0) return static_cast<float>(cur);
    } else {
        if (cur < prev) return static_cast<float>(cur);
    }
    if (cur == prev) return static_cast<float>(prev);
    return static_cast<float>(prev) + static_cast<float>(cur - prev) * g_uiAlpha;
}

int32_t __cdecl ClampPct0_100(float val) {
    if (val < 0.0f) val = 0.0f;
    if (val > 100.0f) val = 100.0f;
    return static_cast<int32_t>(std::lrint(val));
}

int32_t __cdecl DivPct8(float val) {
    return ClampPct0_100(val * 12.5f);
}

int32_t __cdecl DivPct4M4(float val) {
    return ClampPct0_100((val - 4.0f) * 25.0f);
}

int32_t __cdecl CalcSubFadePct(const uint8_t* sub, int32_t mode) {
    int32_t cur4 = *reinterpret_cast<const int32_t*>(sub + 0x4);
    if (cur4 < 8) {
        int32_t prev4 = (g_subPtr == sub) ? g_subPrev4 : cur4;
        float smVal = SmoothCounterPair(cur4, prev4, false);
        uint8_t* sm = GetScreenMgr();
        int32_t prevScreen = sm ? *reinterpret_cast<int32_t*>(sm + 0x54) : 0;
        if (mode == 1) {
            return (prevScreen == 2) ? DivPct8(smVal) : DivPct4M4(smVal);
        }
        if (mode == 2) {
            if (prevScreen == 1 || prevScreen == 0x12 || (prevScreen >= 0x14 && prevScreen <= 0x16)) {
                return DivPct8(smVal);
            }
            return DivPct4M4(smVal);
        }
        return DivPct8(smVal);
    }

    int32_t cur8 = *reinterpret_cast<const int32_t*>(sub + 0x8);
    if (cur8 < 0) return 100;
    int32_t curC = *reinterpret_cast<const int32_t*>(sub + 0xc);
    if (mode == 3 && curC != 3) return 100;

    int32_t prev8 = (g_subPtr == sub) ? g_subPrev8 : cur8;
    float smVal = SmoothCounterPair(cur8, prev8, true);
    if (mode == 4) return ClampPct0_100(smVal * 25.0f);
    if (mode == 2) return DivPct4M4(smVal);
    if (mode == 1) {
        return (curC == 2) ? DivPct8(smVal) : DivPct4M4(smVal);
    }
    return DivPct8(smVal);
}

float __cdecl GetSmoothWsFrame(const uint8_t* ws) {
    uint32_t cur = *reinterpret_cast<const uint32_t*>(ws + 0x4);
    if (g_wsPtr == ws && cur > static_cast<uint32_t>(g_wsPrev4)) {
        return static_cast<float>(static_cast<uint32_t>(g_wsPrev4)) + g_uiAlpha;
    }
    return static_cast<float>(cur);
}

float __cdecl GetVisualWsFrame(const uint8_t* ws) {
    float base = (ws != nullptr) ? GetSmoothWsFrame(ws) : 0.0f;
    if (ws != nullptr && ws == g_pauseVisWs) {
        base += static_cast<float>(g_pauseExtraTicks);
    }
    return base;
}

float __cdecl GetVisualEntityTick(const uint8_t* ws, int32_t animTick) {
    float base = static_cast<float>(animTick);
    if (ws != nullptr) {
        uint32_t cur = *reinterpret_cast<const uint32_t*>(ws + 0x4);
        if (g_wsPtr == ws && cur > static_cast<uint32_t>(g_wsPrev4)) {
            base += std::clamp(g_uiAlpha, 0.0f, 1.0f) - 1.0f;
        }
        if (ws == g_pauseVisWs) {
            base += static_cast<float>(g_pauseExtraTicks);
        }
    }
    return base;
}

double __cdecl GetPauseExtraTicks() {
    return g_pauseExtraTicks;
}

void __cdecl ResetPauseVisualClock() {
    g_pauseVisWs = nullptr;
    g_pauseVisLastWsFrame = 0;
    g_pauseExtraTicks = 0.0;
    ResetPausedLevelVisualsState();
}

uint32_t __cdecl CalcSmoothRainbow(float frame, float ticksPerColor) {
    const uint32_t* pal = reinterpret_cast<const uint32_t*>(0x589bb8);
    float stepsF = frame / ticksPerColor;
    int32_t totalSteps = static_cast<int32_t>(stepsF);
    float frac = stepsF - static_cast<float>(totalSteps);
    int32_t pct = static_cast<int32_t>(std::lrint(frac * 100.0f));
    uint32_t idx = static_cast<uint32_t>(totalSteps) % 13u;
    uint32_t nextIdx = (idx + 1u < 13u) ? (idx + 1u) : 0u;
    return Game_ColorLerp(pal[idx], pal[nextIdx], pct);
}

uint32_t __cdecl GetSmoothMenuRainbow(int32_t frame) {
    uint32_t col = CalcSmoothRainbow(static_cast<float>(frame + 130) + g_uiAlpha, 1.0f);
    g_rbTmp = col;
    return col;
}

uint32_t __cdecl GetSmoothSlowMenuRainbow(int32_t frame) {
    uint32_t col = CalcSmoothRainbow(static_cast<float>(frame + 130) + g_uiAlpha, 2.5f);
    g_rbTmp = col;
    return col;
}

uint32_t __cdecl GetSmoothSlotRainbow(int32_t frame) {
    uint32_t col = ApplyMenuSlotRainbowStyle(GetSmoothSlowMenuRainbow(frame));
    g_rbTmp = col;
    return col;
}

int32_t __cdecl GetSmoothLevelSelectScrollY(const uint8_t* ls) {
    int32_t cur = *reinterpret_cast<const int32_t*>(ls + 0x50);
    if (g_subPtr == ls && cur != g_subPrev50) {
        cur = static_cast<int32_t>(std::lrint(
            static_cast<float>(g_subPrev50) + static_cast<float>(cur - g_subPrev50) * g_uiAlpha
        ));
    }
    return cur;
}

void __cdecl PushUiMatrixTranslate(uint8_t* mstack, float tx, float ty, uint32_t* outSavedMode) {
    uint32_t& stackMode = *reinterpret_cast<uint32_t*>(mstack + 0x4);
    if (outSavedMode != nullptr) *outSavedMode = stackMode;
    stackMode = 1;
    float mat[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        tx,   ty,   0.0f, 1.0f
    };
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(mstack);
    reinterpret_cast<void(__thiscall*)(void*, const float*)>(0x41f520)(mstack, mat);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
}

void __cdecl PopUiMatrixTranslate(uint8_t* mstack, uint32_t savedMode) {
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f610)(mstack);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
    *reinterpret_cast<uint32_t*>(mstack + 0x4) = savedMode;
}

void __cdecl DrawSmoothRainbowSprite(
    uint8_t** sprites, uint32_t ucnt, uint32_t idx, int w, int h, int x, int y, int alpha
) {
    if (sprites == nullptr || ucnt == 0u || w <= 0 || h <= 0 || alpha <= 0) return;
    int a = std::clamp(alpha, 0, 255);
    float t = std::clamp(g_uiAlpha, 0.0f, 1.0f);
    using DrawSpriteAlphaFn = void(__thiscall*)(void*, int, int, int, int, int, int, int);
    auto drawSpriteAlpha = reinterpret_cast<DrawSpriteAlphaFn>(0x4a7e30);

    uint32_t idx0 = idx % ucnt;
    uint32_t idx1 = (idx + 1u) % ucnt;
    float bigA = static_cast<float>(a) / 255.0f;
    float a2f = t * bigA;
    int a2 = std::clamp(static_cast<int>(std::lrint(a2f * 255.0f)), 0, 255);
    if (a2 <= 0) {
        drawSpriteAlpha(sprites[idx0], 0, 0, w, h, x, y, a);
        return;
    }
    if (t >= 0.999f) {
        drawSpriteAlpha(sprites[idx1], 0, 0, w, h, x, y, a);
        return;
    }
    float denom = 1.0f - a2f;
    float a1f = (denom > 1e-4f) ? ((1.0f - t) * bigA / denom) : 1.0f;
    int a1 = std::clamp(static_cast<int>(std::lrint(a1f * 255.0f)), 0, 255);
    if (a1 > 0) {
        drawSpriteAlpha(sprites[idx0], 0, 0, w, h, x, y, a1);
    }
    drawSpriteAlpha(sprites[idx1], 0, 0, w, h, x, y, a2);
}

int32_t __cdecl GetSmoothSubmenuFadePct(const uint8_t* sub, int32_t mode) {
    return CalcSubFadePct(sub, mode);
}

void __cdecl GetSmoothSubmenuCounters(const uint8_t* sub, float* outSm4, float* outSm8) {
    if (sub == nullptr) {
        if (outSm4) *outSm4 = 0.0f;
        if (outSm8) *outSm8 = -1.0f;
        return;
    }
    int32_t cur4 = *reinterpret_cast<const int32_t*>(sub + 0x4);
    int32_t cur8 = *reinterpret_cast<const int32_t*>(sub + 0x8);
    int32_t prev4 = (g_subPtr == sub) ? g_subPrev4 : cur4;
    int32_t prev8 = (g_subPtr == sub) ? g_subPrev8 : cur8;
    if (outSm4) *outSm4 = SmoothCounterPair(cur4, prev4, false);
    if (outSm8) *outSm8 = SmoothCounterPair(cur8, prev8, true);
}

int32_t __cdecl CalcLevelLoadNameFadePct(const uint8_t* menu) {
    if (menu == nullptr) return 100;
    int32_t cur8 = *reinterpret_cast<const int32_t*>(menu + 0x8);
    if (cur8 >= 0) {
        int32_t prev8 = (g_subPtr == menu) ? g_subPrev8 : cur8;
        return DivPct8(SmoothCounterPair(cur8, prev8, true));
    }
    int32_t cur4 = *reinterpret_cast<const int32_t*>(menu + 0x4);
    int32_t prev4 = (g_subPtr == menu) ? g_subPrev4 : cur4;
    float sm4 = SmoothCounterPair(cur4, prev4, false);
    return ClampPct0_100((sm4 - 6.0f) * (100.0f / 8.0f));
}

} // namespace edgemod

namespace {

using namespace edgemod;

// ------------------------------------------------------------------
// Float trackers & frame savePrev / interpolate hooks
// ------------------------------------------------------------------
static float* ResolveSmEntry(uint8_t* sm, uint16_t baseOff, uint16_t valOff) {
    if (baseOff == 0) {
        return reinterpret_cast<float*>(sm + valOff);
    }
    uint8_t* subObj = *reinterpret_cast<uint8_t**>(sm + baseOff);
    if (subObj == nullptr) return nullptr;
    return reinterpret_cast<float*>(subObj + valOff);
}

static void SaveFloatTracker(float* ptr, FloatTracker* trk) {
    if (ptr == nullptr) {
        trk->ptr = nullptr;
        return;
    }
    float val = *ptr;
    if (trk->ptr == ptr && std::memcmp(&val, &trk->last, 4) == 0) {
        val = trk->tgt;
        *ptr = val;
    }
    trk->ptr = ptr;
    trk->prev = val;
    trk->tgt = val;
    trk->last = val;
}

static bool InterpFloatTracker(float* ptr, FloatTracker* trk) {
    if (ptr == nullptr) {
        trk->ptr = nullptr;
        return false;
    }
    float cur = *ptr;
    if (trk->ptr == ptr) {
        if (g_justTicked) {
            trk->tgt = cur;
        } else if (std::memcmp(&cur, &trk->last, 4) != 0) {
            trk->ptr = ptr;
            trk->prev = cur;
            trk->tgt = cur;
            trk->last = cur;
            return false;
        }
    } else {
        trk->ptr = ptr;
        trk->prev = cur;
        trk->tgt = cur;
        trk->last = cur;
        return false;
    }
    if (std::memcmp(&trk->prev, &trk->tgt, 4) == 0) {
        trk->last = trk->prev;
        return false;
    }
    float mixed = trk->prev + (trk->tgt - trk->prev) * g_uiAlpha;
    *ptr = mixed;
    trk->last = mixed;
    return true;
}

static void SavePrevMS() {
    uint8_t* ms = GetMenuScreen();
    if (ms == nullptr) {
        for (int i = 0; i < 4; ++i) {
            g_mmTrackers[i].animNode = nullptr;
            g_mmTrackers[i].nodeTimer = nullptr;
        }
        return;
    }
    g_msPrevC = *reinterpret_cast<int32_t*>(ms + 0xc);
    if (g_subPtr != nullptr && *reinterpret_cast<uint32_t*>(g_subPtr) == 0x58d51c /* VT_LEVELSELECT */) {
        g_subPrev50 = *reinterpret_cast<int32_t*>(g_subPtr + 0x50);
    }
    for (int i = 0; i < 4; ++i) {
        uint8_t* node = *reinterpret_cast<uint8_t**>(ms + 0x120 + i * 8);
        g_mmTrackers[i].animNode = node;
        g_mmTrackers[i].nodeTimer = nullptr;
        if (node != nullptr) {
            float t = *reinterpret_cast<float*>(node + 0x20);
            g_mmTrackers[i].prevAnim = t;
            g_mmTrackers[i].tgtAnim = t;
            uint8_t* model = *reinterpret_cast<uint8_t**>(node);
            if (model != nullptr) {
                uint8_t* nt = *reinterpret_cast<uint8_t**>(model + 0xdc);
                if (nt != nullptr) {
                    g_mmTrackers[i].nodeTimer = nt;
                    float ntVal = *reinterpret_cast<float*>(nt + 0x10);
                    g_mmTrackers[i].prevNodeT = ntVal;
                    g_mmTrackers[i].tgtNodeT = ntVal;
                }
            }
        }
    }
}

static void InterpolateMS(uint8_t* sm) {
    uint8_t* ms = GetMenuScreen();
    if (ms == nullptr || *reinterpret_cast<uint8_t**>(sm + 0x4c) != ms) return;
    if (*reinterpret_cast<uint32_t*>(sm + 0x50) >= 0x10) return;

    void* mstack = GetMatrixStack();
    for (int i = 0; i < 4; ++i) {
        uint8_t* node = *reinterpret_cast<uint8_t**>(ms + 0x120 + i * 8);
        if (node == nullptr || g_mmTrackers[i].animNode != node) continue;
        uint8_t* nt = g_mmTrackers[i].nodeTimer;
        if (nt != nullptr && g_justTicked) {
            uint8_t* model = *reinterpret_cast<uint8_t**>(node);
            if (model != nullptr && *reinterpret_cast<uint8_t**>(model + 0xdc) == nt) {
                g_mmTrackers[i].tgtNodeT = *reinterpret_cast<float*>(nt + 0x10);
            }
        }
        void* spline = *reinterpret_cast<void**>(node + 0x8);
        if (spline == nullptr) continue;
        float curT = *reinterpret_cast<float*>(node + 0x20);
        if (g_justTicked) g_mmTrackers[i].tgtAnim = curT;
        float prev = g_mmTrackers[i].prevAnim;
        float tgt  = g_mmTrackers[i].tgtAnim;
        if (prev == tgt) continue;
        float diff = tgt - prev;
        float evalT = (diff <= 10.0f && diff >= -10.0f) ? (prev + diff * g_uiAlpha) : tgt;

        reinterpret_cast<void(__thiscall*)(void*, float)>(0x432390)(spline, evalT);
        reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(mstack);
        reinterpret_cast<void(__thiscall*)(void*, void*)>(0x41f4d0)(mstack, node + 0x54);
        uint8_t* model = *reinterpret_cast<uint8_t**>(node);
        if (model != nullptr) {
            auto** vt = *reinterpret_cast<void***>(model);
            reinterpret_cast<void(__thiscall*)(void*, void*, void*)>(vt[0xc / 4])(model, node + 0x8, node);
        }
        reinterpret_cast<void(__thiscall*)(void*)>(0x41f610)(mstack);
    }
}

static void __cdecl OnSavePrev_Impl(uint8_t* sm) {
    SaveFloatTracker(ResolveSmEntry(sm, 0x304, 0x4c), &g_trkPp304_4c);
    SaveFloatTracker(ResolveSmEntry(sm, 0x304, 0x68), &g_trkPp304_68);
    SaveFloatTracker(ResolveSmEntry(sm, 0, 0x34),     &g_trkSm34);
    g_camPrevFov = *reinterpret_cast<float*>(sm + 0x8c);
    g_camTgtFov  = g_camPrevFov;
    g_camFovValid = true;

    uint8_t* ws = GetWorldScreen();
    if (ws != nullptr && ws[0x2120] != 0) {
        if (g_wsPtr != ws) {
            g_wsPtr = ws;
        }
        g_wsPrev4 = *reinterpret_cast<int32_t*>(ws + 0x4);
        g_wsPrev2108 = *reinterpret_cast<int32_t*>(ws + 0x2108);
        g_wsTgt2108 = g_wsPrev2108;
        g_wsPrevTst2b = ws[0x2158 + 0x2b];
        g_wsPrevTst34 = *reinterpret_cast<int32_t*>(ws + 0x2158 + 0x34);
        g_wsPrevTstX  = *reinterpret_cast<int32_t*>(ws + 0x2158 + 0x1c);
        g_wsPrevTstY  = *reinterpret_cast<int32_t*>(ws + 0x2158 + 0x20);
    } else {
        g_wsPtr = nullptr;
    }

    uint8_t* sub = nullptr;
    uint32_t vt = 0;
    GetActiveSub(sm, &sub, &vt);
    g_subPtr = sub;
    if (sub != nullptr) {
        g_subPrev4 = *reinterpret_cast<int32_t*>(sub + 0x4);
        g_subPrev8 = *reinterpret_cast<int32_t*>(sub + 0x8);
        if (vt == 0x58cf44 /* PauseMenu */) {
            g_subPrev4c = *reinterpret_cast<int32_t*>(sub + 0x4c);
            g_pauseSubSwipePrevX = g_pauseSubSwipeX;
        } else if (vt == 0x58ce58 /* EndLevel/Debrief */) {
            g_endPrev3c = *reinterpret_cast<int32_t*>(sub + 0x3c);
            g_endPrev40 = *reinterpret_cast<int32_t*>(sub + 0x40);
        }
    }

    SavePrevMS();
    OnSavePrev_Ext();
    g_justTicked = 1;
}

static void __declspec(naked) hk_onSavePrev() {
    __asm {
        push ecx
        push edx
        push esi
        call OnSavePrev_Impl
        add esp, 4
        pop edx
        pop ecx
        mov eax, DWORD PTR [esi + 0x330]
        ret
    }
}

static void __cdecl OnInterpolate_Impl(uint8_t* sm, float alpha) {
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    g_uiAlpha = alpha;

    InterpFloatTracker(ResolveSmEntry(sm, 0x304, 0x4c), &g_trkPp304_4c);
    InterpFloatTracker(ResolveSmEntry(sm, 0x304, 0x68), &g_trkPp304_68);
    bool sm34Chg = InterpFloatTracker(ResolveSmEntry(sm, 0, 0x34), &g_trkSm34);

    if (sm34Chg) {
        float scale = *reinterpret_cast<float*>(sm + 0x34);
        *reinterpret_cast<int32_t*>(sm + 0x2c) = static_cast<int32_t>(
            static_cast<float>(*reinterpret_cast<int32_t*>(sm + 0x24)) * scale
        );
        *reinterpret_cast<int32_t*>(sm + 0x30) = static_cast<int32_t>(
            static_cast<float>(*reinterpret_cast<int32_t*>(sm + 0x28)) * scale
        );
    }

    float curFov = *reinterpret_cast<float*>(sm + 0x8c);
    if (!g_camFovValid) {
        g_camPrevFov = curFov;
        g_camTgtFov = curFov;
        g_camFovValid = true;
    } else if (g_justTicked) {
        g_camTgtFov = curFov;
    } else if (std::memcmp(&curFov, &g_camTgtFov, 4) != 0) {
        g_camPrevFov = curFov;
        g_camTgtFov = curFov;
    }
    bool fovChg = (std::memcmp(&g_camPrevFov, &g_camTgtFov, 4) != 0);

    uint8_t* ws = GetWorldScreen();
    if (ws != nullptr && ws[0x2120] != 0) {
        if (g_justTicked || g_wsPtr != ws) {
            g_wsTgt2108 = *reinterpret_cast<int32_t*>(ws + 0x2108);
        }
        bool orthoMismatch = false;
        uint32_t curIdx = *reinterpret_cast<uint32_t*>(sm + 0x330);
        if (curIdx <= 1u) {
            uint32_t prevIdx = curIdx ^ 1u;
            const uint8_t* slotCur  = sm + (curIdx * 3u + 0xc3u) * 4u;
            const uint8_t* slotPrev = sm + (prevIdx * 3u + 0xc3u) * 4u;
            const uint8_t* camCur   = *reinterpret_cast<const uint8_t* const*>(slotCur);
            const uint8_t* camPrev  = *reinterpret_cast<const uint8_t* const*>(slotPrev);
            if (camCur != nullptr && camPrev != nullptr) {
                bool prevOrtho = (*reinterpret_cast<const float*>(camPrev + 0x1c0) <= kOrthoSentinelRadThreshold);
                bool curOrtho  = (*reinterpret_cast<const float*>(camCur + 0x1c0) <= kOrthoSentinelRadThreshold);
                orthoMismatch = (prevOrtho != curOrtho);
            }
        }
        if ((fovChg && g_camFov < 0.0f) || sm34Chg || orthoMismatch) {
            if (curIdx <= 1u) {
                uint32_t prevIdx = curIdx ^ 1u;
                const uint8_t* slotCur  = sm + (curIdx * 3u + 0xc3u) * 4u;
                const uint8_t* slotPrev = sm + (prevIdx * 3u + 0xc3u) * 4u;
                uint8_t* renderCam = *reinterpret_cast<uint8_t**>(sm + 0x324);
                // Match 0x4a0370's guard: only interpolate when no camera cut/teleport occurred
                if (renderCam != nullptr && slotPrev[8] != 0 && slotPrev[9] != 0 && slotCur[9] != 0) {
                    uint8_t* seg = (ws[0xb5] != 0) ? (ws + 0xe0) : (sm + 0x78);
                    float sFov = *reinterpret_cast<float*>(seg + 0);
                    float tFov = *reinterpret_cast<float*>(seg + 4);
                    bool segActive = (sFov != tFov);
                    float fovAlpha = (fovChg && segActive)
                        ? (g_camPrevFov + (g_camTgtFov - g_camPrevFov) * alpha)
                        : curFov;

                    float savedLookAt[3];
                    std::memcpy(savedLookAt, ws + 0x1c, 12);
                    // Use 0x4a0370's already-interpolated lookAt so cube follow / pause pan stay smooth
                    std::memcpy(ws + 0x1c, renderCam + 0x208, 12);
                    *reinterpret_cast<float*>(sm + 0x8c) = fovAlpha;
                    *reinterpret_cast<uint32_t*>(sm + 0x330) = 2u; // 2*3 + 0xc3 = 0xc9 -> sm + 0x324 (renderCam)
                    g_inRenderCamInterp = true;
                    reinterpret_cast<void(__thiscall*)(void*)>(0x47b8d0)(ws);
                    g_inRenderCamInterp = false;
                    *reinterpret_cast<uint32_t*>(sm + 0x330) = curIdx;
                    *reinterpret_cast<float*>(sm + 0x8c) = curFov;
                    std::memcpy(ws + 0x1c, savedLookAt, 12);
                }
            }
        }
    }

    InterpolateMS(sm);
    OnInterpolate_Ext(sm);

    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    bool wsLoaded = (ws != nullptr && ws[0x2120] != 0);
    bool previewActive = IsGraphicsPreviewActive();
    if (!wsLoaded) {
        ResetPauseVisualClock();
    } else {
        uint32_t wsFrame = *reinterpret_cast<const uint32_t*>(ws + 0x4);
        if (ws != g_pauseVisWs || wsFrame < g_pauseVisLastWsFrame) {
            g_pauseVisWs = ws;
            g_pauseVisLastWsFrame = wsFrame;
            g_pauseExtraTicks = 0.0;
            ResetPausedLevelVisualsState();
        } else {
            g_pauseVisLastWsFrame = wsFrame;
        }
        if (state == 0x12u && !previewActive) {
            uint8_t* renderer = GetRenderer();
            float dt = (renderer != nullptr) ? std::clamp(*reinterpret_cast<const float*>(renderer + 0x08), 0.0f, 0.1f) : 0.0f;
            bool wsFrozen = (g_wsPtr == ws && wsFrame == static_cast<uint32_t>(g_wsPrev4));
            if (wsFrozen) {
                g_pauseExtraTicks += static_cast<double>(dt) * 30.0;
            }
            UpdatePausedLevelVisuals(ws, dt, wsFrozen);
        } else {
            ResetPausedLevelVisualsState();
        }
    }

    g_justTicked = 0;
}

static void __declspec(naked) hk_onInterpolate() {
    __asm {
        call eax
        push DWORD PTR [ebp + 0x8]
        push esi
        call OnInterpolate_Impl
        add esp, 8
        pop edi
        pop esi
        pop ebp
        ret 4
    }
}


} // namespace

void RegisterUiSmoothCore() {
    // Frame savePrev & interpolate
    {
        const uint8_t exSp[6] = {0x8b, 0x86, 0x30, 0x03, 0x00, 0x00};
        RegRelCall(0x481303, exSp, 6, 6, &hk_onSavePrev);
        const uint8_t exIp[8] = {0xff, 0xd0, 0x5f, 0x5e, 0x5d, 0xc2, 0x04, 0x00};
        RegRelJmp(0x48140b, exIp, 8, 8, &hk_onInterpolate, 0x90);
    }
}
