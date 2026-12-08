#pragma once

#include "core/engine_abi.h"
#include <cstdint>

namespace edgemod {

// Shared UI scale & auto scale state
extern uint32_t g_autoScale;
extern float    g_uiScale;
extern float    g_iniUiScale;
extern float    g_lastIniScale;
extern int8_t   g_iniAutoScale;
extern int8_t   g_lastIniAuto;
extern const float g_uiScalePresets[9];

// Shared Camera, Time Format & Skip Intro state
extern float   g_camFov;
extern float   g_iniCamFov;
extern float   g_lastIniFov;
extern float   g_camDist;
extern float   g_iniCamDist;
extern float   g_lastIniDist;
extern uint8_t g_camFollow; // 0=default, 1=clamped, 2=tight
extern uint8_t g_camInited;
extern float   g_activeMul;
extern bool    g_inRenderCamInterp;

extern uint8_t g_timeFmt;
extern uint8_t g_skipIntro;
extern uint8_t g_rollCancel;     // 0=off, 1=on
extern uint8_t g_checkpointNotif; // 0=off, 1=flash, 2=arrow, 3=both
extern uint8_t g_ghostPb;        // 0=off, 1=default, 2=solid, 3=android hint, 4=java hint
extern uint8_t g_ghostAnyPct;    // 0=off, 1=default, 2=solid, 3=android hint, 4=java hint
extern uint8_t g_ghost100Pct;    // 0=off, 1=default, 2=solid, 3=android hint, 4=java hint
extern uint8_t g_ghostEdgeTimer; // 0=off, 1=on
extern uint8_t g_ghostIndicator; // 0=off, 1=on (off-screen directional arrow)
extern uint8_t g_turboMode;      // 0=off, 1=on
extern uint8_t g_musicStart;
extern uint8_t g_musicPlaylist;  // 0=pc, 1=java
extern uint8_t g_muteUnfocused;  // 0=off, 1=on
extern uint8_t g_prismVfx;       // 0=off, 1=short (vanilla), 2=medium (1s), 3=long (2s)
extern uint8_t g_chromaAb;       // 0=off, 1=on
extern int32_t g_aaSamples;      // 0=off, 2/4/8/16 MSAA samples
extern uint8_t g_motionBlur;     // 0=off, 1=low, 2=medium, 3=high
extern uint8_t g_blurMode;       // 0=camera, 1=object, 2=both
extern uint8_t g_finishEffect;   // 0=pc, 1=mobile, 2=java
extern uint8_t g_finishPlatform; // 0=pc, 1=mobile, 2=java
extern uint8_t g_colorTheme;     // 0=pc, 1=mobile, 2=java, 3=custom
extern uint8_t g_winterTheme;    // 0=auto (Dec 1 - Jan 2), 1=off, 2=on
extern uint8_t g_cubeDistortion; // 0=off, 1=on
extern uint8_t g_previewLevelTheme; // 0=light 1, 1=light 2, 2=dark 1, 3=dark 2

struct CustomThemeSettings {
    uint8_t terrain;          // 0=pc, 1=mobile, 2=java
    uint8_t wallGradient;     // 0=pc/java (4-tile), 1=mobile (full-level)
    uint8_t planets;          // 0=pc, 1=mobile, 2=java
    uint8_t stars;            // 0=pc, 1=mobile/java
    uint8_t playerCube;       // 0=pc, 1=mobile, 2=java
    uint8_t darkCube;         // 0=pc, 1=mobile, 2=java
    uint8_t cubeDistortion;   // 0=off, 1=on
    uint8_t prisms;           // 0=pc, 1=mobile, 2=java
    uint8_t movingPlatforms;  // 0=pc, 1=mobile, 2=java
    uint8_t platformBorders;  // 0=pc, 1=mobile, 2=java
    uint8_t fallingPlatforms; // 0=pc, 1=mobile, 2=java
    uint8_t bumpers;          // 0=pc, 1=mobile, 2=java
    uint8_t switches;         // 0=pc, 1=mobile, 2=java
    uint8_t hintTile;         // 0=pc, 1=mobile, 2=java
    uint8_t hintGhost;        // 0=pc, 1=mobile, 2=java
    uint8_t cubeShatter;      // 0=pc, 1=mobile, 2=java
    uint8_t overlapEffect;    // 0=pc, 1=mobile, 2=java
    uint8_t shrinkers;        // 0=pc, 1=mobile, 2=java
    uint8_t finishPlatform;   // 0=pc, 1=mobile, 2=java
    uint8_t finishEffect;     // 0=pc, 1=mobile, 2=java
};

extern CustomThemeSettings g_customTheme;
extern uint8_t g_customThemeInited;

// HUD anchor IDs (backward-compatible: 0..3 preserve existing corner IDs in edgemod_settings.ini)
enum HudPos : uint8_t {
    HUD_POS_TL    = 0,
    HUD_POS_TR    = 1,
    HUD_POS_BL    = 2,
    HUD_POS_BR    = 3,
    HUD_POS_TC    = 4,
    HUD_POS_CL    = 5,
    HUD_POS_CR    = 6,
    HUD_POS_BC    = 7,
    HUD_POS_COUNT = 8
};

// Spatial reading order (left-to-right, top-to-bottom around the 3x3 perimeter):
// 0:TL, 1:TC, 2:TR, 3:CL, 4:CR, 5:BL, 6:BC, 7:BR
constexpr uint8_t kHudPosUiOrder[HUD_POS_COUNT] = {
    HUD_POS_TL, HUD_POS_TC, HUD_POS_TR,
    HUD_POS_CL,             HUD_POS_CR,
    HUD_POS_BL, HUD_POS_BC, HUD_POS_BR
};

inline uint8_t HudPosUiIdxToPos(int uiIdx) {
    if (uiIdx < 0 || uiIdx >= static_cast<int>(HUD_POS_COUNT)) return HUD_POS_TL;
    return kHudPosUiOrder[uiIdx];
}

inline int HudPosToUiIdx(uint8_t pos) {
    for (int i = 0; i < static_cast<int>(HUD_POS_COUNT); ++i) {
        if (kHudPosUiOrder[i] == pos) return i;
    }
    return 0;
}

inline void HudPosToAlignXY(uint8_t pos, int32_t* outAlignX, int32_t* outAlignY) {
    int32_t ax = 0;
    int32_t ay = 0;
    switch (pos) {
    case HUD_POS_TL: ax = 0; ay = 0; break;
    case HUD_POS_TC: ax = 1; ay = 0; break;
    case HUD_POS_TR: ax = 2; ay = 0; break;
    case HUD_POS_CL: ax = 0; ay = 1; break;
    case HUD_POS_CR: ax = 2; ay = 1; break;
    case HUD_POS_BL: ax = 0; ay = 2; break;
    case HUD_POS_BC: ax = 1; ay = 2; break;
    case HUD_POS_BR: ax = 2; ay = 2; break;
    default:         ax = 0; ay = 0; break;
    }
    if (outAlignX != nullptr) *outAlignX = ax;
    if (outAlignY != nullptr) *outAlignY = ay;
}

inline uint8_t AlignXYToHudPos(int32_t alignX, int32_t alignY) {
    int32_t ax = (alignX == 1) ? 1 : ((alignX == 2) ? 2 : 0);
    int32_t ay = (alignY == 1) ? 1 : ((alignY == 2) ? 2 : 0);
    if (ay == 0) {
        if (ax == 0) return HUD_POS_TL;
        if (ax == 1) return HUD_POS_TC;
        return HUD_POS_TR;
    }
    if (ay == 1) {
        if (ax == 0) return HUD_POS_CL;
        if (ax == 2) return HUD_POS_CR;
        return HUD_POS_TL;
    }
    if (ax == 0) return HUD_POS_BL;
    if (ax == 1) return HUD_POS_BC;
    return HUD_POS_BR;
}

extern uint8_t g_hudAutoStack; // 0=off, 1=on (default 1)

extern uint8_t g_timerMode;                 // 0=off, 1=level, 2=rank, 3=both
extern float   g_timerSize;                 // 0.25..2.0
extern uint8_t g_timerPos;                  // HudPos 0..7
extern int32_t g_timerOffX;                 // 1 unit = 1% of virtH
extern int32_t g_timerOffY;                 // 1 unit = 1% of virtH
extern uint8_t g_edgeTimerMode;             // 0=2D, 1=2D scaled, 2=3D
extern uint8_t g_prismCounterType;          // 0=off, 1=short, 2=full
extern float   g_prismCounterSize;          // 0.25..2.0
extern uint8_t g_prismCounterPos;           // HudPos 0..7
extern int32_t g_prismOffX;                 // 1 unit = 1% of virtH
extern int32_t g_prismOffY;                 // 1 unit = 1% of virtH
extern int32_t g_timerBgOpacity;            // 0..100, step 10
extern int32_t g_prismBgOpacity;            // 0..100, step 10
extern int32_t g_timerShadowOpacity;        // 0..100, step 10
extern int32_t g_prismShadowOpacity;        // 0..100, step 10
extern uint8_t g_speedometerEnable;         // 0=off, 1=on
extern float   g_speedometerSize;           // 0.25..2.0
extern int32_t g_speedometerBgOpacity;      // 0..100, step 10
extern int32_t g_speedometerShadowOpacity;  // 0..100, step 10
extern uint8_t g_speedometerPos;            // HudPos 0..7
extern int32_t g_speedometerOffX;           // 1 unit = 1% of virtH
extern int32_t g_speedometerOffY;           // 1 unit = 1% of virtH

extern uint8_t g_minimapEnable;             // 0=off, 1=on
extern uint8_t g_minimapEnableOverride;     // 0=use settings.ini visible, 1=set in options menu
extern float   g_minimapWidth;              // 0.5..2.5, step 0.25
extern float   g_minimapHeight;             // 0.5..2.5, step 0.25
extern float   g_minimapRange;              // 0.5..2.5, step 0.25
extern uint8_t g_minimapWidthOverride;
extern uint8_t g_minimapHeightOverride;
extern uint8_t g_minimapRangeOverride;
extern int32_t g_minimapBgOpacity;          // 0..100, step 10
extern uint8_t g_minimapPos;                // HudPos 0..7
extern uint8_t g_minimapPosOverride;
extern int32_t g_minimapOffX;
extern int32_t g_minimapOffY;
extern uint8_t g_minimapOffXOverride;
extern uint8_t g_minimapOffYOverride;

constexpr int32_t kDefMinimapWidth    = 160;
constexpr int32_t kDefMinimapHeight   = 160;
constexpr float   kDefMinimapCellW    = 19.5f;
constexpr float   kDefMinimapCellH    = 19.5f;
constexpr int32_t kIniMinimapOffUnset = -999999;

extern int8_t  g_iniMinimapVisible;
extern int8_t  g_lastIniMinimapVisible;
extern int32_t g_iniMinimapWidth;
extern int32_t g_iniMinimapHeight;
extern float   g_iniMinimapCellW;
extern float   g_iniMinimapCellH;
extern int32_t g_iniMinimapAlignX;
extern int32_t g_iniMinimapAlignY;
extern int32_t g_iniMinimapOffX;
extern int32_t g_iniMinimapOffY;
extern int32_t g_lastIniMinimapWidth;
extern int32_t g_lastIniMinimapHeight;
extern float   g_lastIniMinimapCellW;
extern float   g_lastIniMinimapCellH;
extern int32_t g_lastIniMinimapAlignX;
extern int32_t g_lastIniMinimapAlignY;
extern int32_t g_lastIniMinimapOffX;
extern int32_t g_lastIniMinimapOffY;

extern const float g_timerSizePresets[8];
int NearestMinimapPresetIdx(float v);
int NearestTimerSizeIdx(float v);

inline int GetLegacyDefaultAa(uint8_t legacyFx) {
    const uint8_t* cfg = *reinterpret_cast<const uint8_t* const*>(0x5f9058);
    if (cfg != nullptr) {
        int v = *reinterpret_cast<const int*>(cfg + (legacyFx ? 0x10 : 0x18));
        if (v >= 0 && v <= 16) return v;
    }
    return legacyFx ? 8 : 2;
}

inline bool GetMinimapDisplayEnabled() {
    return (g_minimapEnableOverride != 0) ? (g_minimapEnable != 0) : (g_iniMinimapVisible != 0);
}

inline uint8_t GetMinimapDisplayPos() {
    if (g_minimapPosOverride != 0) {
        return (g_minimapPos < HUD_POS_COUNT) ? g_minimapPos : HUD_POS_TL;
    }
    return AlignXYToHudPos(g_iniMinimapAlignX, g_iniMinimapAlignY);
}

// Custom 3-state Display Mode & resizable windowed mode
enum DisplayMode : uint8_t {
    DISPLAY_MODE_FULLSCREEN = 0,
    DISPLAY_MODE_WINDOWED   = 1,
    DISPLAY_MODE_BORDERLESS = 2,
};

extern uint8_t g_displayMode;
extern int32_t g_customWinW;
extern int32_t g_customWinH;
extern int32_t g_lastIniWinW;
extern int32_t g_lastIniWinH;

void __cdecl SaveModSettingsPublic();

} // namespace edgemod
