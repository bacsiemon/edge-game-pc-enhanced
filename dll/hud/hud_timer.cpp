#include "hud/hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

using namespace edgemod;

constexpr int kRankD  = 0;
constexpr int kRankC  = 1;
constexpr int kRankB  = 2;
constexpr int kRankA  = 3;
constexpr int kRankS  = 4;
constexpr int kRankSP = 5;
constexpr int kRankPB = 6;

static uint32_t GetCurrentLevelPbTicks() {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return 0u;

    uint32_t state    = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    int32_t levelType = *reinterpret_cast<const int32_t*>(sm + 0x1e0);
    int32_t levelIdx  = *reinterpret_cast<const int32_t*>(sm + 0x1c0);
    if (levelType < 0 || levelType > 2 || levelIdx < 0) return 0u;

    uint8_t* lvl = GetLevel();
    static bool     s_pbCacheValid = false;
    static int32_t  s_pbLevelType  = -1;
    static int32_t  s_pbLevelIdx   = -1;
    static uint8_t  s_pbTurbo      = 0;
    static uint8_t* s_pbLvlPtr     = nullptr;
    static uint32_t s_pbTicks      = 0u;

    if (state == 0x11u && s_pbCacheValid && s_pbLevelType == levelType &&
        s_pbLevelIdx == levelIdx && s_pbTurbo == g_turboMode && s_pbLvlPtr == lvl) {
        return s_pbTicks;
    }

    void* levelList = sm + 0x24c;
    using HasLevelFn = bool(__thiscall*)(void*, int32_t, int32_t);
    if (!reinterpret_cast<HasLevelFn>(0x4a45d0)(levelList, levelType, levelIdx)) {
        s_pbCacheValid = false;
        return 0u;
    }

    using GetLevelInfoFn = uint8_t*(__thiscall*)(void*, int32_t, int32_t);
    uint8_t* info = reinterpret_cast<GetLevelInfoFn>(0x4a4620)(levelList, levelType, levelIdx);
    if (info == nullptr) {
        s_pbCacheValid = false;
        return 0u;
    }

    int32_t levelId = *reinterpret_cast<const int32_t*>(info + 0x3c);
    using GetLevelSaveInfoFn = uint8_t*(__thiscall*)(void*, int32_t);
    uint8_t* save = reinterpret_cast<GetLevelSaveInfoFn>(0x4920e0)(sm + 0x298, levelId);
    uint32_t ticks = (save != nullptr && save[0] != 0) ? *reinterpret_cast<const uint32_t*>(save + 0x4) : 0u;

    if (state == 0x11u) {
        s_pbCacheValid = true;
        s_pbLevelType  = levelType;
        s_pbLevelIdx   = levelIdx;
        s_pbTurbo      = g_turboMode;
        s_pbLvlPtr     = lvl;
        s_pbTicks      = ticks;
    } else {
        s_pbCacheValid = false;
    }
    return ticks;
}

static void SetTimerRankTextWstr(int rank, EdgeWString* out) {
    static const wchar_t* const kRankTexts[7] = {L"D", L"C", L"B", L"A", L"S", L"S+", L"PB"};
    int idx = std::clamp(rank, 0, 6);
    out->set_literal(kRankTexts[idx], (idx >= 5) ? 2u : 1u);
}

static uint32_t GetTimerRankRgb(int rank) {
    if (rank == kRankPB) {
        double s = 0.5 + 0.5 * std::sin(GetHudTimerClockSec() * 2.0 * 3.14159265358979323846 * 1.15);
        uint32_t g = static_cast<uint32_t>(std::lround(215.0 + (242.0 - 215.0) * s));
        uint32_t b = static_cast<uint32_t>(std::lround(168.0 * s));
        return (0xffu << 16) | ((g & 0xffu) << 8) | (b & 0xffu);
    }
    if (rank >= kRankS) {
        return CalcSmoothRainbow(static_cast<float>(GetHudTimerClockSec() * 22.0), 1.0f);
    }
    if (rank == kRankA) return 0x55ff77u; // A
    if (rank == kRankB) return 0x55ccffu; // B
    if (rank == kRankC) return 0xffaa33u; // C
    return 0xff5555u;                     // D
}

static void ComputeTimerStats(
    const uint8_t* level, uint32_t pbTicks, double effEl, double effEd,
    int* outRank, int* outUnderRank, double* outRemTicks, double* outBarFrac, uint32_t* outRankRgb
) {
    double effNet = (std::max)(0.0, effEl - effEd);

    struct RankStep {
        double thresh;
        int    rank;
    };
    RankStep steps[6]{};
    int count = 0;
    bool pbInserted = false;
    double pbThresh = static_cast<double>(pbTicks);

    for (int i = 0; i < 5; ++i) {
        double th = static_cast<double>(*reinterpret_cast<const uint32_t*>(level + 0x80 + i * 4));
        if (pbTicks > 0u && !pbInserted && pbThresh <= th) {
            steps[count++] = {pbThresh, kRankPB};
            pbInserted = true;
        }
        steps[count++] = {th, kRankSP - i};
    }
    if (pbTicks > 0u && !pbInserted) {
        steps[count++] = {pbThresh, kRankPB};
    }

    int rank = kRankD;
    int underRank = -1;
    double remTicks = 0.0;
    double barFrac = 0.0;
    for (int idx = 0; idx < count; ++idx) {
        double hi = steps[idx].thresh;
        if (effNet <= hi) {
            rank = steps[idx].rank;
            remTicks = hi - effNet;
            double lo = (idx == 0) ? 0.0 : steps[idx - 1].thresh;
            double span = (hi > lo) ? (hi - lo) : hi;
            barFrac = (span > 0.0) ? std::clamp(remTicks / span, 0.0, 1.0) : 0.0;
            underRank = kRankD;
            for (int k = idx + 1; k < count; ++k) {
                if (steps[k].thresh > hi) {
                    underRank = steps[k].rank;
                    break;
                }
            }
            break;
        }
    }

    *outRank = rank;
    *outUnderRank = underRank;
    *outRemTicks = remTicks;
    *outBarFrac = barFrac;
    *outRankRgb = GetTimerRankRgb(rank);
}

static bool DrawSPlusBarSprite(
    uint8_t* renderer, uint8_t* sm, int x, int y, int w, int h, uint8_t fgAlpha
) {
    if (renderer == nullptr || sm == nullptr || w <= 0 || h <= 0) return false;
    uint8_t* hGrp = *reinterpret_cast<uint8_t* const*>(sm + 0x58);
    if (hGrp == nullptr) return false;
    int16_t cnt = *reinterpret_cast<const int16_t*>(hGrp + 8);
    uint8_t** hSprites = *reinterpret_cast<uint8_t** const*>(hGrp + 0x20);
    if (cnt <= 0 || hSprites == nullptr) return false;

    int32_t savedSrc = *reinterpret_cast<const int32_t*>(renderer + 0x18);
    int32_t savedDst = *reinterpret_cast<const int32_t*>(renderer + 0x1c);
    uint8_t* mstack = GetMatrixStack();
    uint32_t savedMode = (mstack != nullptr) ? *reinterpret_cast<const uint32_t*>(mstack + 0x4) : 1u;
    Game_SetBlend(renderer, 0);
    DrawSmoothRainbowSpriteAtFrac(
        hSprites, static_cast<uint32_t>(cnt), GetHudTimerClockSec() * 30.0,
        w, h, x, y, fgAlpha
    );
    if (mstack != nullptr) {
        *reinterpret_cast<uint32_t*>(mstack + 0x4) = 1u;
        reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
        *reinterpret_cast<uint32_t*>(mstack + 0x4) = savedMode;
    }
    Game_SetD3DBlend(renderer, savedSrc, savedDst);
    return true;
}

static void DrawTimerRankBar(
    uint8_t* renderer, uint8_t* sm, int rank, int underRank, double barFrac,
    int x, int y, int barW, int barH, uint32_t rankRgba, uint8_t fgAlpha
) {
    if (barW <= 0 || barH <= 0 || fgAlpha == 0) return;

    if (underRank < 0) {
        // Bottom rank (D): no lower rank underneath; fills bar with solid D color.
        Game_DrawQuad(x, y, barW, barH, &rankRgba);
        return;
    }

    int fillW = std::clamp(static_cast<int>(std::lround(barFrac * static_cast<double>(barW))), 0, barW);

    // Underlying next-rank layer (dimmed to 65% while the current rank layer is active,
    // matching the speedometer's 2-layer buff bar stacking rule).
    if (underRank == kRankSP && DrawSPlusBarSprite(renderer, sm, x, y, barW, barH, fgAlpha)) {
        if (fillW > 0) {
            uint32_t dimRgba = MakeRgba(0, 0, 0, static_cast<uint8_t>(std::lround(0.35 * static_cast<double>(fgAlpha))));
            Game_DrawQuad(x, y, barW, barH, &dimRgba);
        }
    } else {
        uint32_t underRgb = GetTimerRankRgb(underRank);
        if (fillW > 0) {
            underRgb = ScaleRgb(underRgb, 0.65f);
        }
        uint32_t underRgba = RgbToRgba(underRgb, fgAlpha);
        Game_DrawQuad(x, y, barW, barH, &underRgba);
    }

    if (fillW > 0) {
        if (!(rank == kRankSP && DrawSPlusBarSprite(renderer, sm, x, y, fillW, barH, fgAlpha))) {
            Game_DrawQuad(x, y, fillW, barH, &rankRgba);
        }
        if (fillW > 1 && fillW < barW) {
            uint32_t capRgba = MakeRgba(255, 255, 255, fgAlpha);
            Game_DrawQuad(x + fillW - 1, y, 1, barH, &capRgba);
        }
    }
}

} // namespace

namespace edgemod {

void MeasureHudTimerOverlay(uint8_t* ws, uint32_t expectedState, HudWidgetSpec* out) {
    *out = HudWidgetSpec{};
    uint8_t mode = g_timerMode;
    float size = g_timerSize;
    uint8_t pos = g_timerPos;
    int32_t offX = g_timerOffX;
    int32_t offY = g_timerOffY;
    bool forceSample = false;
    bool dockBesideMenu = false;
    bool hasMenuPreview = GetHudTimerMenuPreview(expectedState, &mode, &size, &pos, &offX, &offY, &forceSample, &dockBesideMenu);
    if ((expectedState == 9u || expectedState == 0x12u) && !hasMenuPreview) return;
    if (mode == 0) return;
    if (!forceSample) {
        uint8_t* level = GetLevel();
        if (ws == nullptr || ws[0x2120] == 0 || level == nullptr) return;
    }

    constexpr int kPanelW = 200;
    constexpr int kPadY   = 8;
    constexpr int kRowH   = 18;
    constexpr int kRowGap = 6;
    constexpr int kBarH   = 6;
    int curY = kPadY;
    if (mode == 1 || mode == 3) curY += kRowH + kRowGap;
    if (mode == 2 || mode == 3) curY += kRowH + kRowGap;
    int panelH = curY + kBarH + kPadY;
    float s = std::clamp(size, 0.25f, 2.0f);

    out->active = true;
    out->dockBesideMenu = dockBesideMenu;
    out->pos = pos;
    out->offX = offX;
    out->offY = offY;
    out->w = static_cast<float>(kPanelW) * s;
    out->h = static_cast<float>(panelH) * s;
}

void __cdecl RenderHudTimerOverlay(
    uint8_t* renderer, uint8_t* ws, uint32_t expectedState, const HudOverlayLayout* layout
) {
    uint8_t mode = g_timerMode;
    float size = g_timerSize;
    uint8_t pos = g_timerPos;
    int32_t offX = g_timerOffX;
    int32_t offY = g_timerOffY;
    bool forceSample = false;
    bool dockBesideMenu = false;
    bool isFocused = false;
    bool hasMenuPreview = GetHudTimerMenuPreview(expectedState, &mode, &size, &pos, &offX, &offY, &forceSample, &dockBesideMenu, &isFocused);
    if ((expectedState == 9u || expectedState == 0x12u) && !hasMenuPreview) return;
    if (mode == 0 || renderer == nullptr) return;

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;

    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (state != expectedState) return;

    int32_t virtW = *reinterpret_cast<const int32_t*>(sm + 0x24);
    int32_t virtH = *reinterpret_cast<const int32_t*>(sm + 0x28);
    if (virtW <= 0 || virtH <= 0) return;

    double effEl = 415.0;
    double remTicks = 185.0;
    double barFrac = 0.62;
    int rank = kRankSP;
    int underRank = kRankS;
    uint32_t rankRgb = GetTimerRankRgb(kRankSP);

    if (!forceSample) {
        uint8_t* level = GetLevel();
        if (ws == nullptr || ws[0x2120] == 0 || level == nullptr) return;

        int32_t curEl = *reinterpret_cast<const int32_t*>(ws + 0x10c);
        int32_t curEd = *reinterpret_cast<const int32_t*>(ws + 0x108)
                      + ((ws[0x6c] != 0) ? *reinterpret_cast<const int32_t*>(ws + 0x78) : 0);

        effEl = static_cast<double>(curEl);
        double effEd = static_cast<double>(curEd);
        if (state == 0x11 && g_extWsPtr == ws) {
            int32_t dEl = curEl - g_wsPrevElapsed;
            if (dEl >= 0 && dEl <= 2) {
                effEl = static_cast<double>(g_wsPrevElapsed) + static_cast<double>(dEl) * static_cast<double>(g_uiAlpha);
            }
            int32_t dEd = curEd - g_wsPrevTotalEdge;
            if (dEd >= 0 && dEd <= 2) {
                effEd = static_cast<double>(g_wsPrevTotalEdge) + static_cast<double>(dEd) * static_cast<double>(g_uiAlpha);
            }
        }
        ComputeTimerStats(level, GetCurrentLevelPbTicks(), effEl, effEd, &rank, &underRank, &remTicks, &barFrac, &rankRgb);
    }

    uint8_t fgAlpha = ((expectedState == 9u || expectedState == 0x12u) && !dockBesideMenu)
        ? (isFocused ? 225u : 125u)
        : 255u;
    uint32_t rankRgba = RgbToRgba(rankRgb, fgAlpha);

    constexpr int kPanelW = 200;
    constexpr int kPadX   = 10;
    constexpr int kPadY   = 8;
    constexpr int kRowH   = 18;
    constexpr int kRowGap = 6;
    constexpr int kBarH   = 6;
    constexpr int kBarW   = kPanelW - 2 * kPadX;

    bool showElapsed = (mode == 1 || mode == 3);
    bool showRank    = (mode == 2 || mode == 3);

    int curY = kPadY;
    int elY = curY; if (showElapsed) curY += kRowH + kRowGap;
    int rkY = curY; if (showRank)    curY += kRowH + kRowGap;
    int barY = curY; curY += kBarH + kPadY;
    int panelH = curY;

    float s = std::clamp(size, 0.25f, 2.0f);
    float scaledW = static_cast<float>(kPanelW) * s;
    float scaledH = static_cast<float>(panelH) * s;

    if (layout == nullptr || !layout->rect[HUD_WIDGET_TIMER].valid) return;
    float ox = layout->rect[HUD_WIDGET_TIMER].x;
    float oy = layout->rect[HUD_WIDGET_TIMER].y;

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

    DrawHudPanelBgAndBorder(kPanelW, panelH, g_timerBgOpacity, fgAlpha, drawTop, drawBottom, drawLeft, drawRight);
    uint8_t trkAlpha = static_cast<uint8_t>((42u * fgAlpha) / 255u);
    uint32_t trackRgba = MakeRgba(255, 255, 255, trkAlpha);
    uint8_t shAlpha = CalcHudShadowAlpha(g_timerShadowOpacity, fgAlpha);
    uint32_t shadowRgba = MakeRgba(0, 0, 0, shAlpha);

    if (showElapsed) {
        wchar_t elBuf[32];
        EdgeWString elWs;
        FormatTicksWstr(effEl, elBuf, 32, &elWs);
        if (shAlpha > 0) {
            *pTextCol = shadowRgba;
            Game_DrawText(&elWs, kPadX + 2, elY + 2, 0x2000, 0x2000, 1, 0, 0x14);
        }
        *pTextCol = MakeRgba(255, 255, 255, fgAlpha);
        Game_DrawText(&elWs, kPadX, elY, 0x2000, 0x2000, 1, 0, 0x14);
    }

    if (showRank) {
        wchar_t remBuf[32];
        EdgeWString remWs;
        FormatTicksWstr(remTicks, remBuf, 32, &remWs);
        if (shAlpha > 0) {
            *pTextCol = shadowRgba;
            Game_DrawText(&remWs, kPadX + 2, rkY + 2, 0x2000, 0x2000, 1, 0, 0x14);
        }
        *pTextCol = rankRgba;
        Game_DrawText(&remWs, kPadX, rkY, 0x2000, 0x2000, 1, 0, 0x14);
    }

    {
        EdgeWString rankWs;
        SetTimerRankTextWstr(rank, &rankWs);
        int rankTextY = showRank ? rkY : elY;
        if (shAlpha > 0) {
            *pTextCol = shadowRgba;
            Game_DrawText(&rankWs, kPanelW - kPadX + 2, rankTextY + 2, 0x2000, 0x2000, 1, 0, 0x18);
        }
        *pTextCol = rankRgba;
        Game_DrawText(&rankWs, kPanelW - kPadX, rankTextY, 0x2000, 0x2000, 1, 0, 0x18);
    }

    if (shAlpha > 0) {
        Game_DrawQuad(kPadX + 2, barY + 2, kBarW, kBarH, &shadowRgba);
    }
    Game_DrawQuad(kPadX, barY, kBarW, kBarH, &trackRgba);
    DrawTimerRankBar(renderer, sm, rank, underRank, barFrac, kPadX, barY, kBarW, kBarH, rankRgba, fgAlpha);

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

void __cdecl RenderPauseHeaderTimer(int x, int y, int width) {
    uint8_t* ws = GetWorldScreen();
    uint8_t* level = GetLevel();
    if (ws == nullptr || ws[0x2120] == 0 || level == nullptr || width <= 0) return;

    int32_t curEl = *reinterpret_cast<const int32_t*>(ws + 0x10c);
    int32_t curEd = *reinterpret_cast<const int32_t*>(ws + 0x108)
                  + ((ws[0x6c] != 0) ? *reinterpret_cast<const int32_t*>(ws + 0x78) : 0);

    int rank = kRankSP;
    int underRank = kRankS;
    double remTicks = 0.0;
    double barFrac = 0.0;
    uint32_t rankRgb = 0xffffffu;
    ComputeTimerStats(level, GetCurrentLevelPbTicks(), static_cast<double>(curEl), static_cast<double>(curEd), &rank, &underRank, &remTicks, &barFrac, &rankRgb);

    uint32_t rankRgba = RgbToRgba(rankRgb, 255u);
    uint32_t* pTextCol = reinterpret_cast<uint32_t*>(0x5f4268);
    uint32_t savedTextCol = *pTextCol;

    wchar_t elBuf[32];
    EdgeWString elWs;
    FormatTicksWstr(static_cast<double>(curEl), elBuf, 32, &elWs);
    *pTextCol = 0xffffffffu;
    Game_DrawText(&elWs, x, y, 0x2000, 0x2000, 1, 0, 0x14);

    wchar_t remBuf[32];
    EdgeWString remWs;
    FormatTicksWstr(remTicks, remBuf, 32, &remWs);
    *pTextCol = rankRgba;
    Game_DrawText(&remWs, x, y + 18, 0x2000, 0x2000, 1, 0, 0x14);

    EdgeWString rankWs;
    SetTimerRankTextWstr(rank, &rankWs);
    *pTextCol = rankRgba;
    Game_DrawText(&rankWs, x + width, y + 18, 0x2000, 0x2000, 1, 0, 0x18);

    uint32_t trackRgba = MakeRgba(255, 255, 255, 42);
    Game_DrawQuad(x, y + 38, width, 5, &trackRgba);
    DrawTimerRankBar(GetRenderer(), GetScreenMgr(), rank, underRank, barFrac, x, y + 38, width, 5, rankRgba, 255u);

    *pTextCol = savedTextCol;
}

} // namespace edgemod
