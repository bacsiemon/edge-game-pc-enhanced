#include "hud/hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace edgemod {

void MeasureHudPrismCounterOverlay(uint8_t* ws, uint32_t expectedState, HudWidgetSpec* out) {
    *out = HudWidgetSpec{};
    uint8_t type = g_prismCounterType;
    float size = g_prismCounterSize;
    uint8_t pos = g_prismCounterPos;
    int32_t offX = g_prismOffX;
    int32_t offY = g_prismOffY;
    bool forceSample = false;
    bool dockBesideMenu = false;
    bool hasMenuPreview = GetHudPrismCounterMenuPreview(expectedState, &type, &size, &pos, &offX, &offY, &forceSample, &dockBesideMenu);
    if ((expectedState == 9u || expectedState == 0x12u) && !hasMenuPreview) return;
    if (type == 0) return;

    int32_t collected = 7;
    int32_t total = 10;
    if (!forceSample) {
        uint8_t* level = GetLevel();
        if (ws == nullptr || ws[0x2120] == 0 || level == nullptr) return;
        total = *reinterpret_cast<const int16_t*>(level + 0x7c);
        collected = *reinterpret_cast<const int32_t*>(ws + 0x11c);
        if (total <= 0) {
            if (expectedState == 0x12u && hasMenuPreview) {
                collected = 7;
                total = 10;
            } else {
                return;
            }
        }
        if (collected < 0) collected = 0;
    }

    bool showGrid = (type == 2 && total <= 20);
    constexpr int kPadX = 10;
    constexpr int kPadY = 8;
    constexpr int kDot = 10;
    constexpr int kDotGap = 4;
    constexpr int kRowH = 18;
    constexpr int kIconGap = 8;

    int panelW = 0;
    int panelH = 0;
    if (showGrid) {
        int cols = (total <= 10) ? total : 10;
        int rows = (total <= 10) ? 1 : 2;
        panelW = 2 * kPadX + cols * kDot + (cols - 1) * kDotGap;
        panelH = 2 * kPadY + rows * kDot + (rows - 1) * kDotGap;
    } else {
        wchar_t cntBuf[32];
        EdgeWString cntWs;
        FormatPrismRatioWstr(collected, total, cntBuf, 32, &cntWs);
        int textW = MeasureTextWidth(&cntWs, 0x2000, 1);
        if (textW <= 0) textW = static_cast<int>(cntWs.size) * 12;
        panelW = 2 * kPadX + kDot + kIconGap + textW;
        panelH = 2 * kPadY + kRowH;
    }
    float s = std::clamp(size, 0.25f, 2.0f);

    out->active = true;
    out->dockBesideMenu = dockBesideMenu;
    out->pos = pos;
    out->offX = offX;
    out->offY = offY;
    out->w = static_cast<float>(panelW) * s;
    out->h = static_cast<float>(panelH) * s;
}

void __cdecl RenderHudPrismCounterOverlay(
    uint8_t* renderer, uint8_t* ws, uint32_t expectedState, const HudOverlayLayout* layout
) {
    uint8_t type = g_prismCounterType;
    float size = g_prismCounterSize;
    uint8_t pos = g_prismCounterPos;
    int32_t offX = g_prismOffX;
    int32_t offY = g_prismOffY;
    bool forceSample = false;
    bool dockBesideMenu = false;
    bool isFocused = false;
    bool hasMenuPreview = GetHudPrismCounterMenuPreview(expectedState, &type, &size, &pos, &offX, &offY, &forceSample, &dockBesideMenu, &isFocused);
    if ((expectedState == 9u || expectedState == 0x12u) && !hasMenuPreview) return;
    if (type == 0 || renderer == nullptr) return;

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;

    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (state != expectedState) return;

    int32_t virtW = *reinterpret_cast<const int32_t*>(sm + 0x24);
    int32_t virtH = *reinterpret_cast<const int32_t*>(sm + 0x28);
    if (virtW <= 0 || virtH <= 0) return;

    int32_t collected = 7;
    int32_t total = 10;

    if (!forceSample) {
        uint8_t* level = GetLevel();
        if (ws == nullptr || ws[0x2120] == 0 || level == nullptr) return;
        total = *reinterpret_cast<const int16_t*>(level + 0x7c);
        collected = *reinterpret_cast<const int32_t*>(ws + 0x11c);
        if (total <= 0) {
            if (expectedState == 0x12u && hasMenuPreview) {
                collected = 7;
                total = 10;
            } else {
                return;
            }
        }
        if (collected < 0) collected = 0;
    }

    uint8_t fgAlpha = ((expectedState == 9u || expectedState == 0x12u) && !dockBesideMenu)
        ? (isFocused ? 225u : 125u)
        : 255u;

    bool showGrid = (type == 2 && total <= 20);
    constexpr int kPadX = 10;
    constexpr int kPadY = 8;
    constexpr int kDot = 10;
    constexpr int kDotGap = 4;
    constexpr int kRowH = 18;
    constexpr int kIconGap = 8;

    wchar_t cntBuf[32];
    EdgeWString cntWs;
    int panelW = 0;
    int panelH = 0;
    if (showGrid) {
        int cols = (total <= 10) ? total : 10;
        int rows = (total <= 10) ? 1 : 2;
        panelW = 2 * kPadX + cols * kDot + (cols - 1) * kDotGap;
        panelH = 2 * kPadY + rows * kDot + (rows - 1) * kDotGap;
    } else {
        FormatPrismRatioWstr(collected, total, cntBuf, 32, &cntWs);
        int textW = MeasureTextWidth(&cntWs, 0x2000, 1);
        if (textW <= 0) textW = static_cast<int>(cntWs.size) * 12;
        panelW = 2 * kPadX + kDot + kIconGap + textW;
        panelH = 2 * kPadY + kRowH;
    }

    float s = std::clamp(size, 0.25f, 2.0f);
    float scaledW = static_cast<float>(panelW) * s;
    float scaledH = static_cast<float>(panelH) * s;
    if (layout == nullptr || !layout->rect[HUD_WIDGET_PRISM].valid) return;
    float ox = layout->rect[HUD_WIDGET_PRISM].x;
    float oy = layout->rect[HUD_WIDGET_PRISM].y;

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

    uint8_t shAlpha = CalcHudShadowAlpha(g_prismShadowOpacity, fgAlpha);
    uint32_t shadowRgba = MakeRgba(0, 0, 0, shAlpha);

    float clockTicks = static_cast<float>(GetHudTimerClockSec() * 15.0);
    if (showGrid) {
        HudQuad2D quads[5 + 40]{};
        size_t qn = 0;
        AppendHudPanelBgAndBorderQuads(
            quads, &qn, 45, panelW, panelH, g_prismBgOpacity, fgAlpha, drawTop, drawBottom, drawLeft, drawRight
        );
        uint32_t uncollectedRgba = MakeRgba(0x7d, 0x7d, 0x7d, fgAlpha);
        for (int i = 0; i < total; ++i) {
            int r = i / 10;
            int c = i % 10;
            int dx = kPadX + c * (kDot + kDotGap);
            int dy = kPadY + r * (kDot + kDotGap);
            if (shAlpha > 0 && qn < 45) {
                quads[qn++] = {static_cast<float>(dx + 2), static_cast<float>(dy + 2), static_cast<float>(kDot), static_cast<float>(kDot), shadowRgba};
            }
            uint32_t dotRgba = (i < collected)
                ? RgbToRgba(CalcSmoothRainbow(clockTicks - static_cast<float>(i), 1.0f), fgAlpha)
                : uncollectedRgba;
            if (qn < 45) {
                quads[qn++] = {static_cast<float>(dx), static_cast<float>(dy), static_cast<float>(kDot), static_cast<float>(kDot), dotRgba};
            }
        }
        DrawBatchedHudQuads2D(quads, qn);
    } else {
        uint32_t rainbowRgba = RgbToRgba(CalcSmoothRainbow(clockTicks, 1.0f), fgAlpha);
        uint32_t iconRgba = (collected > 0) ? rainbowRgba : MakeRgba(0x7d, 0x7d, 0x7d, fgAlpha);
        int iconY = kPadY + (kRowH - kDot) / 2;
        HudQuad2D quads[7]{};
        size_t qn = 0;
        AppendHudPanelBgAndBorderQuads(
            quads, &qn, 7, panelW, panelH, g_prismBgOpacity, fgAlpha, drawTop, drawBottom, drawLeft, drawRight
        );
        if (shAlpha > 0 && qn < 7) {
            quads[qn++] = {static_cast<float>(kPadX + 2), static_cast<float>(iconY + 2), static_cast<float>(kDot), static_cast<float>(kDot), shadowRgba};
        }
        if (qn < 7) {
            quads[qn++] = {static_cast<float>(kPadX), static_cast<float>(iconY), static_cast<float>(kDot), static_cast<float>(kDot), iconRgba};
        }
        DrawBatchedHudQuads2D(quads, qn);
        if (shAlpha > 0) {
            *pTextCol = shadowRgba;
            Game_DrawText(&cntWs, kPadX + kDot + kIconGap + 2, kPadY + 2, 0x2000, 0x2000, 1, 0, 0x14);
        }
        *pTextCol = (collected >= total) ? rainbowRgba : MakeRgba(255, 255, 255, fgAlpha);
        Game_DrawText(&cntWs, kPadX + kDot + kIconGap, kPadY, 0x2000, 0x2000, 1, 0, 0x14);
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

} // namespace edgemod
