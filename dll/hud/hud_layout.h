#pragma once

#include "menus/smooth/smooth_shared.h"
#include <cstdint>

namespace edgemod {

enum HudWidgetSlot : int {
    HUD_WIDGET_TIMER  = 0,
    HUD_WIDGET_PRISM  = 1,
    HUD_WIDGET_SPEEDO = 2,
    HUD_WIDGET_COUNT  = 3
};

struct HudWidgetSpec {
    bool    active         = false;
    bool    dockBesideMenu = false;
    uint8_t pos            = HUD_POS_TL;
    int32_t offX           = 0;
    int32_t offY           = 0;
    float   w              = 0.0f;
    float   h              = 0.0f;
};

struct HudWidgetRect {
    bool  valid = false;
    float x     = 0.0f;
    float y     = 0.0f;
};

struct HudOverlayLayout {
    HudWidgetRect rect[HUD_WIDGET_COUNT]{};
};

// Shared HUD color & drawing helpers (defined in hud/hud_layout.cpp)
inline uint32_t MakeRgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return static_cast<uint32_t>(r)
         | (static_cast<uint32_t>(g) << 8)
         | (static_cast<uint32_t>(b) << 16)
         | (static_cast<uint32_t>(a) << 24);
}

inline uint32_t RgbToRgba(uint32_t rgb, uint8_t a) {
    return ((rgb & 0xff0000u) >> 16)
         | (rgb & 0x00ff00u)
         | ((rgb & 0x0000ffu) << 16)
         | (static_cast<uint32_t>(a) << 24);
}

inline uint32_t ScaleRgb(uint32_t rgb, float factor) {
    auto ch = [factor](uint32_t c) -> uint32_t {
        int v = static_cast<int>(std::lrint(static_cast<float>(c) * factor));
        return static_cast<uint32_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
    };
    return (ch((rgb >> 16) & 0xffu) << 16) | (ch((rgb >> 8) & 0xffu) << 8) | ch(rgb & 0xffu);
}

double  GetHudTimerClockSec();
void    FormatTicksWstr(double ticks, wchar_t* wbuf, size_t cap, EdgeWString* out);
void    DrawSmoothRainbowSpriteAtFrac(
    uint8_t** sprites, uint32_t ucnt, double frameF, int w, int h, int x, int y, int alpha
);
struct HudQuad2D {
    float    x, y, w, h;
    uint32_t rgba; // R | (G<<8) | (B<<16) | (A<<24) (same layout as MakeRgba / RgbToRgba)
};

void    DrawBatchedHudQuads2D(const HudQuad2D* quads, size_t count);
void    AppendHudPanelBgAndBorderQuads(
    HudQuad2D* out, size_t* count, size_t cap,
    int panelW, int panelH, int32_t opacityPct, uint8_t fgAlpha,
    bool drawTop, bool drawBottom, bool drawLeft, bool drawRight
);
void    DrawHudPanelBgAndBorder(
    int panelW, int panelH, int32_t opacityPct, uint8_t fgAlpha,
    bool drawTop, bool drawBottom, bool drawLeft, bool drawRight
);
uint8_t CalcHudShadowAlpha(int32_t shadowOpacityPct, uint8_t fgAlpha);
void    ComputeMenuPreviewBesidePos(
    uint32_t expectedState, float panelW, float panelH, int32_t virtW, int32_t virtH,
    float* outX, float* outY
);

// Per-widget entry points (hud_timer.cpp, hud_prism_counter.cpp, hud_speedometer.cpp)
void MeasureHudTimerOverlay(uint8_t* ws, uint32_t expectedState, HudWidgetSpec* out);
void __cdecl RenderHudTimerOverlay(
    uint8_t* renderer, uint8_t* ws, uint32_t expectedState,
    const HudOverlayLayout* layout
);

void MeasureHudPrismCounterOverlay(uint8_t* ws, uint32_t expectedState, HudWidgetSpec* out);
void __cdecl RenderHudPrismCounterOverlay(
    uint8_t* renderer, uint8_t* ws, uint32_t expectedState,
    const HudOverlayLayout* layout
);

void UpdateSpeedometerTracker(uint8_t* renderer, uint8_t* ws);
void MeasureHudSpeedometerOverlay(uint8_t* ws, uint32_t expectedState, HudWidgetSpec* out);
void __cdecl RenderHudSpeedometerOverlay(
    uint8_t* renderer, uint8_t* ws, uint32_t expectedState,
    const HudOverlayLayout* layout
);

} // namespace edgemod
