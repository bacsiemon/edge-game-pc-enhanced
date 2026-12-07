#pragma once

#include "config/settings.h"

namespace edgemod {

struct EffectiveMinimapMetrics {
    bool    enabled;
    float   width;
    float   height;
    float   cellW;
    float   cellH;
    int32_t alignX;    // 0=left, 1=center, 2=right
    int32_t alignY;    // 0=top, 1=center, 2=bottom
    int32_t offX;
    int32_t offY;
    uint8_t posCorner; // HudPos (0..7) resolved anchor for UI/preview
};

// HUD preview queries (from Options / Pause P1 UI)
bool GetHudTimerMenuPreview(uint32_t state, uint8_t* outMode, float* outSize, uint8_t* outPos, int32_t* outOffX, int32_t* outOffY, bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused = nullptr);
bool GetHudPrismCounterMenuPreview(uint32_t state, uint8_t* outType, float* outSize, uint8_t* outPos, int32_t* outOffX, int32_t* outOffY, bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused = nullptr);
bool GetHudSpeedometerMenuPreview(uint32_t state, uint8_t* outEnable, float* outSize, uint8_t* outPos, int32_t* outOffX, int32_t* outOffY, bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused = nullptr);
bool __cdecl GetMinimapMenuPreview(uint32_t state, uint8_t* outPos, bool* outHoveringPosPopup, bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused = nullptr);

// Minimap metrics, alignment & preview
void __cdecl GetEffectiveMinimapMetrics(EffectiveMinimapMetrics* out);
void __cdecl ResolveMinimapPreviewAlignAndOffset(
    const EffectiveMinimapMetrics& eff, uint8_t previewPos, bool hoveringPosPopup,
    int32_t* outAlignX, int32_t* outAlignY, int32_t* outOffX, int32_t* outOffY
);
void __cdecl SyncLiveWorldMinimapFields();
void __cdecl ResetMinimapCache();
int32_t __cdecl ComputeMinimapAlignedY(
    uint8_t* ws, uint32_t expectedState,
    int32_t alignX, int32_t alignY, int32_t offX, int32_t offY,
    int32_t boxW, int32_t boxH, int32_t virtW, int32_t virtH
);
void __cdecl RenderMinimapMenuPreview(uint8_t* renderer, uint8_t* ws, uint32_t expectedState);

// HUD overlay widgets (Timer, Prism Counter, Speedometer, Pause Header Timer)
void __cdecl GetHudWidgetDisplaySize(uint8_t widgetKind, bool inPause, float* outW, float* outH);
void __cdecl ResetSpeedometerState();
void __cdecl RenderPauseHeaderTimer(int x, int y, int width);

// Floating EDGE Timer (2D/3D)
float __cdecl ComputeEdgeTimerZoomScale(const uint8_t* ws, int32_t slot);
void  __cdecl RenderGhostEdgeTimer2D(uint8_t* ws);
void  __cdecl RenderEdgeTimer3D();
void  __cdecl ReleaseEdgeTimer3DResources();
void  __cdecl GetEdgeTimerSmoothState(const uint8_t* ws, int32_t slot, float* outEffTicks, float* outEffRise, uint32_t* outBaseRgb);

} // namespace edgemod
