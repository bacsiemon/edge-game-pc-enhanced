#include "hud/hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

using namespace edgemod;

struct SpeedoSample {
    double dt;
    float  dist;
};

struct SpeedometerTracker {
    const uint8_t* lastCube = nullptr;
    bool         hasPos = false;
    float        lastX = 0.0f;
    float        lastZ = 0.0f;
    float        displaySpeed = 0.0f;
    bool         rollsInit = false;
    float        smoothRollsLeft = 0.0f;
    SpeedoSample ring[256]{};
    uint32_t     head = 0;
    uint32_t     count = 0;
    double       totalDt = 0.0;
    float        totalDist = 0.0f;

    void ResetWindow() {
        head = 0;
        count = 0;
        totalDt = 0.0;
        totalDist = 0.0f;
        displaySpeed = 0.0f;
    }

    void ResetAll() {
        lastCube = nullptr;
        hasPos = false;
        lastX = 0.0f;
        lastZ = 0.0f;
        rollsInit = false;
        smoothRollsLeft = 0.0f;
        ResetWindow();
    }
};

static SpeedometerTracker g_speedTracker{};

static void GetPlayerCubeWorldXZ(const uint8_t* cube, float* outX, float* outZ) {
    if (cube == nullptr) {
        *outX = 0.0f;
        *outZ = 0.0f;
        return;
    }
    uint8_t* model = *reinterpret_cast<uint8_t* const*>(cube + 0x1fc);
    if (model == nullptr) {
        model = *reinterpret_cast<uint8_t* const*>(cube + 0x1f4);
    }
    if (model != nullptr) {
        float pos[3]{};
        reinterpret_cast<float*(__thiscall*)(uint8_t*, float*)>(0x421400)(model, pos);
        if (std::isfinite(pos[0]) && std::isfinite(pos[2]) &&
            std::fabs(pos[0]) < 1.0e6f && std::fabs(pos[2]) < 1.0e6f) {
            *outX = pos[0];
            *outZ = pos[2];
            return;
        }
    }
    float scaleDiv = 1.0f;
    if (*reinterpret_cast<const int32_t*>(cube + 0x138) != 1) {
        scaleDiv = static_cast<float>(*reinterpret_cast<const int32_t*>(cube + 0x134)) * 0.000244140625f;
        if (scaleDiv <= 0.1f) scaleDiv = 1.0f;
    }
    float halfSz = 15.0f / scaleDiv;
    *outX = static_cast<float>(*reinterpret_cast<const int32_t*>(cube + 0x4c)) + halfSz;
    *outZ = static_cast<float>(*reinterpret_cast<const int32_t*>(cube + 0x50)) + halfSz;
}

static void FormatSpeedIntWstr(int32_t val, wchar_t* wbuf, size_t cap, EdgeWString* out) {
    if (val < 0) val = 0;
    int n = std::swprintf(wbuf, cap, L"%d", val);
    if (n < 0) {
        wbuf[0] = L'\0';
        n = 0;
    }
    std::memset(out, 0, sizeof(*out));
    out->ptr = wbuf;
    out->size = static_cast<uint32_t>(n);
    out->cap = static_cast<uint32_t>(cap - 1);
}

} // namespace

namespace edgemod {

void UpdateSpeedometerTracker(uint8_t* renderer, uint8_t* ws) {
    if (g_speedometerEnable == 0) {
        if (g_speedTracker.hasPos || g_speedTracker.lastCube != nullptr) {
            g_speedTracker.ResetAll();
        }
        return;
    }
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || *reinterpret_cast<const uint32_t*>(sm + 0x50) != 0x11u) {
        return;
    }
    if (ws == nullptr || ws[0x2120] == 0) {
        g_speedTracker.ResetAll();
        return;
    }
    uint8_t* cube = *reinterpret_cast<uint8_t* const*>(ws + 0x34);
    if (cube == nullptr) {
        g_speedTracker.ResetAll();
        return;
    }
    if (cube != g_speedTracker.lastCube) {
        g_speedTracker.ResetAll();
        g_speedTracker.lastCube = cube;
    }
    if (cube[0x171] != 0) {
        g_speedTracker.hasPos = false;
        g_speedTracker.ResetWindow();
        return;
    }

    float dt = (renderer != nullptr) ? *reinterpret_cast<const float*>(renderer + 0x08) : 0.0f;
    if (!std::isfinite(dt) || dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;

    float curX = 0.0f;
    float curZ = 0.0f;
    GetPlayerCubeWorldXZ(cube, &curX, &curZ);

    if (!g_speedTracker.hasPos) {
        g_speedTracker.hasPos = true;
        g_speedTracker.lastX = curX;
        g_speedTracker.lastZ = curZ;
    } else if (dt > 0.0f) {
        float dx = curX - g_speedTracker.lastX;
        float dz = curZ - g_speedTracker.lastZ;
        float stepDist = std::hypot(dx, dz);
        g_speedTracker.lastX = curX;
        g_speedTracker.lastZ = curZ;

        const float maxStepDist = (g_turboMode != 0) ? 90.0f : 45.0f;
        if (!std::isfinite(stepDist) || stepDist > maxStepDist) {
            g_speedTracker.ResetWindow();
        } else {
            constexpr double kWindowSec = 0.20;
            constexpr float kMaxNormalUnitsPerSec = 150.0f;

            if (g_speedTracker.count >= 256u) {
                uint32_t tail = (g_speedTracker.head + 256u - g_speedTracker.count) & 255u;
                g_speedTracker.totalDt -= g_speedTracker.ring[tail].dt;
                g_speedTracker.totalDist -= g_speedTracker.ring[tail].dist;
                --g_speedTracker.count;
            }
            g_speedTracker.ring[g_speedTracker.head] = {static_cast<double>(dt), stepDist};
            g_speedTracker.head = (g_speedTracker.head + 1u) & 255u;
            ++g_speedTracker.count;
            g_speedTracker.totalDt += static_cast<double>(dt);
            g_speedTracker.totalDist += stepDist;

            while (g_speedTracker.count > 1u) {
                uint32_t tail = (g_speedTracker.head + 256u - g_speedTracker.count) & 255u;
                if (g_speedTracker.totalDt - g_speedTracker.ring[tail].dt < kWindowSec) break;
                g_speedTracker.totalDt -= g_speedTracker.ring[tail].dt;
                g_speedTracker.totalDist -= g_speedTracker.ring[tail].dist;
                --g_speedTracker.count;
            }
            if (g_speedTracker.totalDt < 0.0) g_speedTracker.totalDt = 0.0;
            if (g_speedTracker.totalDist < 0.0f) g_speedTracker.totalDist = 0.0f;

            double denom = (std::max)(g_speedTracker.totalDt, kWindowSec);
            float targetSpeed = (g_speedTracker.totalDist / static_cast<float>(denom)) * (100.0f / kMaxNormalUnitsPerSec);
            float alpha = 1.0f - std::exp(-dt / 0.05f);
            g_speedTracker.displaySpeed += (targetSpeed - g_speedTracker.displaySpeed) * alpha;
            if (g_speedTracker.displaySpeed < 0.25f && targetSpeed < 0.25f) {
                g_speedTracker.displaySpeed = 0.0f;
            }
        }
    }

    int32_t rollsUsed = *reinterpret_cast<const int32_t*>(cube + 0x160);
    float targetRollsLeft = static_cast<float>(std::clamp<int32_t>(22 - rollsUsed, 0, 22));
    if (!g_speedTracker.rollsInit || targetRollsLeft > g_speedTracker.smoothRollsLeft) {
        g_speedTracker.smoothRollsLeft = targetRollsLeft;
        g_speedTracker.rollsInit = true;
    } else if (dt > 0.0f) {
        float rAlpha = 1.0f - std::exp(-dt / 0.06f);
        g_speedTracker.smoothRollsLeft += (targetRollsLeft - g_speedTracker.smoothRollsLeft) * rAlpha;
        if (std::fabs(targetRollsLeft - g_speedTracker.smoothRollsLeft) < 0.01f) {
            g_speedTracker.smoothRollsLeft = targetRollsLeft;
        }
    }
}

void MeasureHudSpeedometerOverlay(uint8_t* ws, uint32_t expectedState, HudWidgetSpec* out) {
    *out = HudWidgetSpec{};
    uint8_t enable = g_speedometerEnable;
    float size = g_speedometerSize;
    uint8_t pos = g_speedometerPos;
    int32_t offX = g_speedometerOffX;
    int32_t offY = g_speedometerOffY;
    bool forceSample = false;
    bool dockBesideMenu = false;
    bool hasMenuPreview = GetHudSpeedometerMenuPreview(expectedState, &enable, &size, &pos, &offX, &offY, &forceSample, &dockBesideMenu);
    if ((expectedState == 9u || expectedState == 0x12u) && !hasMenuPreview) return;
    if (enable == 0) return;

    uint8_t* cube = nullptr;
    int32_t curActiveTicks = 0;
    int32_t curRollsUsed = 22;
    if (!forceSample) {
        if (ws == nullptr || ws[0x2120] == 0) {
            if (!(expectedState == 0x12u && hasMenuPreview)) return;
        } else {
            cube = *reinterpret_cast<uint8_t* const*>(ws + 0x34);
            if (cube != nullptr) {
                curActiveTicks = *reinterpret_cast<const int32_t*>(cube + 0x168);
                curRollsUsed = *reinterpret_cast<const int32_t*>(cube + 0x160);
            }
        }
    }
    bool useSampleAnim = forceSample || (expectedState == 0x12u && dockBesideMenu && curActiveTicks <= 0 && curRollsUsed >= 22);
    if (!useSampleAnim && cube == nullptr) return;

    constexpr int kPanelW = 200;
    constexpr int kPadY   = 8;
    constexpr int kRowH   = 18;
    constexpr int kRowGap = 6;
    constexpr int kBarH   = 6;
    constexpr int kPanelH = kPadY + kRowH + kRowGap + kBarH + kPadY;
    float s = std::clamp(size, 0.25f, 2.0f);

    out->active = true;
    out->dockBesideMenu = dockBesideMenu;
    out->pos = pos;
    out->offX = offX;
    out->offY = offY;
    out->w = static_cast<float>(kPanelW) * s;
    out->h = static_cast<float>(kPanelH) * s;
}

void __cdecl RenderHudSpeedometerOverlay(
    uint8_t* renderer, uint8_t* ws, uint32_t expectedState, const HudOverlayLayout* layout
) {
    uint8_t enable = g_speedometerEnable;
    float size = g_speedometerSize;
    uint8_t pos = g_speedometerPos;
    int32_t offX = g_speedometerOffX;
    int32_t offY = g_speedometerOffY;
    bool forceSample = false;
    bool dockBesideMenu = false;
    bool isFocused = false;
    bool hasMenuPreview = GetHudSpeedometerMenuPreview(expectedState, &enable, &size, &pos, &offX, &offY, &forceSample, &dockBesideMenu, &isFocused);
    if ((expectedState == 9u || expectedState == 0x12u) && !hasMenuPreview) return;
    if (enable == 0 || renderer == nullptr) return;

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;

    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (state != expectedState) return;

    int32_t virtW = *reinterpret_cast<const int32_t*>(sm + 0x24);
    int32_t virtH = *reinterpret_cast<const int32_t*>(sm + 0x28);
    if (virtW <= 0 || virtH <= 0) return;

    uint8_t* cube = nullptr;
    int32_t curActiveTicks = 0;
    int32_t curRollsUsed = 22;
    if (!forceSample) {
        if (ws == nullptr || ws[0x2120] == 0) {
            if (!(expectedState == 0x12u && hasMenuPreview)) return;
        } else {
            cube = *reinterpret_cast<uint8_t* const*>(ws + 0x34);
            if (cube != nullptr) {
                curActiveTicks = *reinterpret_cast<const int32_t*>(cube + 0x168);
                curRollsUsed = *reinterpret_cast<const int32_t*>(cube + 0x160);
            }
        }
    }

    double animSec = GetHudTimerClockSec();
    int32_t displaySpeed = 0;
    double effActiveTicks = 0.0;
    double effRollsLeft = 0.0;

    bool useSampleAnim = forceSample || (expectedState == 0x12u && dockBesideMenu && curActiveTicks <= 0 && curRollsUsed >= 22);
    if (useSampleAnim) {
        double phase = std::fmod(animSec, 6.0);
        displaySpeed = 100;
        if (phase < 3.5) {
            effActiveTicks = 100.0 * (1.0 - phase / 3.5);
            effRollsLeft = 22.0;
        } else {
            effActiveTicks = 0.0;
            effRollsLeft = 22.0 * (1.0 - (phase - 3.5) / 2.5);
        }
    } else {
        if (cube == nullptr) return;
        displaySpeed = static_cast<int32_t>(std::lround(g_speedTracker.displaySpeed));
        if (displaySpeed < 0) displaySpeed = 0;

        double effActive = static_cast<double>((std::max)(curActiveTicks, 0));
        if (state == 0x11u && g_extWsPtr == ws && curActiveTicks >= 0 &&
            g_wsPrevBuffTicks > curActiveTicks && (g_wsPrevBuffTicks - curActiveTicks) <= 2) {
            effActive = static_cast<double>(g_wsPrevBuffTicks)
                      + static_cast<double>(curActiveTicks - g_wsPrevBuffTicks) * static_cast<double>(g_uiAlpha);
        }
        effActiveTicks = std::clamp(effActive, 0.0, 100.0);

        if (g_speedTracker.rollsInit) {
            effRollsLeft = std::clamp(static_cast<double>(g_speedTracker.smoothRollsLeft), 0.0, 22.0);
        } else {
            effRollsLeft = static_cast<double>(std::clamp<int32_t>(22 - curRollsUsed, 0, 22));
        }
    }

    uint8_t fgAlpha = ((expectedState == 9u || expectedState == 0x12u) && !dockBesideMenu)
        ? (isFocused ? 225u : 125u)
        : 255u;

    constexpr int kPanelW = 200;
    constexpr int kPadX   = 10;
    constexpr int kPadY   = 8;
    constexpr int kRowH   = 18;
    constexpr int kRowGap = 6;
    constexpr int kBarH   = 6;
    constexpr int kBarW   = kPanelW - 2 * kPadX;
    constexpr int kRowY   = kPadY;
    constexpr int kBarY   = kPadY + kRowH + kRowGap;
    constexpr int kPanelH = kBarY + kBarH + kPadY;

    float s = std::clamp(size, 0.25f, 2.0f);
    float scaledW = static_cast<float>(kPanelW) * s;
    float scaledH = static_cast<float>(kPanelH) * s;

    if (layout == nullptr || !layout->rect[HUD_WIDGET_SPEEDO].valid) return;
    float ox = layout->rect[HUD_WIDGET_SPEEDO].x;
    float oy = layout->rect[HUD_WIDGET_SPEEDO].y;

    bool drawLeft   = (ox > 0.5f);
    bool drawRight  = (ox + scaledW < static_cast<float>(virtW) - 0.5f);
    bool drawTop    = (oy > 0.5f);
    bool drawBottom = (oy + scaledH < static_cast<float>(virtH) - 0.5f);

    uint8_t* mstack = GetMatrixStack();
    if (mstack == nullptr) return;
    uint32_t& stackMode = *reinterpret_cast<uint32_t*>(mstack + 0x4);
    uint32_t savedMode = stackMode;
    stackMode = 1;

    float mat[16] = {
        s,    0.0f, 0.0f, 0.0f,
        0.0f, s,    0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        ox,   -oy,  0.0f, 1.0f
    };
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(mstack);
    reinterpret_cast<void(__thiscall*)(void*, const float*)>(0x41f520)(mstack, mat);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);

    Game_SetBlend(renderer, 0);
    uint32_t* pTextCol = reinterpret_cast<uint32_t*>(0x5f4268);
    uint32_t savedTextCol = *pTextCol;

    DrawHudPanelBgAndBorder(kPanelW, kPanelH, g_speedometerBgOpacity, fgAlpha, drawTop, drawBottom, drawLeft, drawRight);
    uint8_t trkAlpha = static_cast<uint8_t>((42u * fgAlpha) / 255u);
    uint32_t trackRgba = MakeRgba(255, 255, 255, trkAlpha);
    uint8_t shAlpha = CalcHudShadowAlpha(g_speedometerShadowOpacity, fgAlpha);
    uint32_t shadowRgba = MakeRgba(0, 0, 0, shAlpha);

    bool hasActiveBuff = (effActiveTicks > 0.05);
    bool hasRollBuff   = (!hasActiveBuff && effRollsLeft > 0.05);

    uint32_t row1Rgba = MakeRgba(255, 255, 255, fgAlpha);
    if (hasActiveBuff) {
        row1Rgba = RgbToRgba(CalcSmoothRainbow(static_cast<float>(animSec * 36.0), 1.0f), fgAlpha);
    } else if (hasRollBuff) {
        row1Rgba = RgbToRgba(CalcSmoothRainbow(static_cast<float>(animSec * 10.0), 1.0f), fgAlpha);
    }

    wchar_t spdBuf[32];
    EdgeWString spdWs;
    FormatSpeedIntWstr(displaySpeed, spdBuf, 32, &spdWs);
    if (shAlpha > 0) {
        *pTextCol = shadowRgba;
        Game_DrawText(&spdWs, kPadX + 2, kRowY + 2, 0x2000, 0x2000, 1, 0, 0x14);
    }
    *pTextCol = row1Rgba;
    Game_DrawText(&spdWs, kPadX, kRowY, 0x2000, 0x2000, 1, 0, 0x14);

    if (hasActiveBuff || hasRollBuff) {
        EdgeWString arrowWs;
        if (hasActiveBuff) {
            arrowWs.set_literal(L">>", 2u);
        } else {
            arrowWs.set_literal(L">", 1u);
        }
        if (shAlpha > 0) {
            *pTextCol = shadowRgba;
            Game_DrawText(&arrowWs, kPanelW - kPadX + 2, kRowY + 2, 0x2000, 0x2000, 1, 0, 0x18);
        }
        *pTextCol = row1Rgba;
        Game_DrawText(&arrowWs, kPanelW - kPadX, kRowY, 0x2000, 0x2000, 1, 0, 0x18);
    }

    if (shAlpha > 0) {
        Game_DrawQuad(kPadX + 2, kBarY + 2, kBarW, kBarH, &shadowRgba);
    }
    Game_DrawQuad(kPadX, kBarY, kBarW, kBarH, &trackRgba);

    int rollFillW = std::clamp(
        static_cast<int>(std::lround((effRollsLeft / 22.0) * static_cast<double>(kBarW))), 0, kBarW
    );
    if (rollFillW > 0) {
        uint32_t rollRgb = CalcSmoothRainbow(static_cast<float>(animSec * 10.0), 1.0f);
        if (hasActiveBuff) {
            rollRgb = ScaleRgb(rollRgb, 0.65f);
        }
        uint32_t rollRgba = RgbToRgba(rollRgb, fgAlpha);
        Game_DrawQuad(kPadX, kBarY, rollFillW, kBarH, &rollRgba);
    }

    int activeFillW = std::clamp(
        static_cast<int>(std::lround((effActiveTicks / 100.0) * static_cast<double>(kBarW))), 0, kBarW
    );
    if (activeFillW > 0) {
        bool drewSprite = false;
        uint8_t* hGrp = *reinterpret_cast<uint8_t* const*>(sm + 0x58);
        if (hGrp != nullptr) {
            int16_t cnt = *reinterpret_cast<const int16_t*>(hGrp + 8);
            uint8_t** hSprites = *reinterpret_cast<uint8_t** const*>(hGrp + 0x20);
            if (cnt > 0 && hSprites != nullptr) {
                DrawSmoothRainbowSpriteAtFrac(
                    hSprites, static_cast<uint32_t>(cnt), animSec * 30.0,
                    activeFillW, kBarH, kPadX, kBarY, fgAlpha
                );
                Game_SetBlend(renderer, 0);
                drewSprite = true;
            }
        }
        if (!drewSprite) {
            uint32_t actRgba = RgbToRgba(CalcSmoothRainbow(static_cast<float>(animSec * 36.0), 1.0f), fgAlpha);
            Game_DrawQuad(kPadX, kBarY, activeFillW, kBarH, &actRgba);
        }
        if (activeFillW > 1 && activeFillW < kBarW) {
            uint32_t capRgba = MakeRgba(255, 255, 255, fgAlpha);
            Game_DrawQuad(kPadX + activeFillW - 1, kBarY, 1, kBarH, &capRgba);
        }
    }

    *pTextCol = savedTextCol;
    Game_SetBlend(renderer, 0);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f610)(mstack);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
    stackMode = savedMode;
    if ((expectedState == 9u || expectedState == 0x12u) && !dockBesideMenu && isFocused) {
        int rx = static_cast<int>(std::lround(ox));
        int ry = static_cast<int>(std::lround(oy));
        int rw = (std::max)(4, static_cast<int>(std::lround(scaledW)));
        int rh = (std::max)(4, static_cast<int>(std::lround(scaledH)));
        Game_DrawRainbowRectBorder(GetCurrentMenuRenderFrame(), rx, ry, rw, rh, 2, 255);
        Game_SetBlend(renderer, 0);
    }
}

void __cdecl ResetSpeedometerState() {
    g_speedTracker.ResetAll();
    g_wsPrevBuffTicks = 0;
}

} // namespace edgemod
