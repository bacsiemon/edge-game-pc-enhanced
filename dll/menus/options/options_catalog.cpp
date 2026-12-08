#include "menus/options/options_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace edgemod {

int                  g_mainOptCat              = OPT_CAT_ROOT;
int                  g_mainOptPendingReturnCat = -1;
int                  g_pauseOptCat             = OPT_CAT_ROOT;
int                  g_pauseSubCatAtDepth[3]   = {OPT_CAT_ROOT, OPT_CAT_DISPLAY, OPT_CAT_TIMER};
int                  g_pauseSubRow[3]          = {0, 0, 0};
OptUiState           g_optUi{};
OptScrollState       g_mainOptScroll{};
OptScrollState       g_pauseOptScroll{};
std::atomic<int32_t> g_optWheelAccum{0};

const float g_distPresets[8] = {-1.0f, 0.5f, 0.65f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f};
const float g_fovPresets[11] = {-1.0f, -2.0f, 0.0f, 5.0f, 10.0f, 15.0f, 20.0f, 25.0f, 30.0f, 40.0f, 50.0f};

EDGE_STATIC_WSTR(g_wstrPrismVfx,  "prism vfx");
EDGE_STATIC_WSTR(g_wstrChromaAb,  "chromatic aberration");
EDGE_STATIC_WSTR(g_wstrAntiAlias, "anti-aliasing");
EDGE_STATIC_WSTR(g_wstrMotionBlur,"motion blur");
EDGE_STATIC_WSTR(g_wstrBlurMode,  "blur mode");
EDGE_STATIC_WSTR(g_wstrLow,       "low");
EDGE_STATIC_WSTR(g_wstrShort,     "short");
EDGE_STATIC_WSTR(g_wstrMedium,    "medium");
EDGE_STATIC_WSTR(g_wstrHigh,      "high");
EDGE_STATIC_WSTR(g_wstrLong,      "long");
EDGE_STATIC_WSTR(g_wstrCamera,    "camera");
EDGE_STATIC_WSTR(g_wstrObject,    "object");
EDGE_STATIC_WSTR(g_wstrUiScale,   "ui scale");
EDGE_STATIC_WSTR(g_wstrAuto,      "auto scale");
EDGE_STATIC_WSTR(g_wstrCamDist,   "cam distance");
EDGE_STATIC_WSTR(g_wstrCamFov,    "dolly zoom");
EDGE_STATIC_WSTR(g_wstrCamFollow, "cam follow");
EDGE_STATIC_WSTR(g_wstrDefault,   "default");
EDGE_STATIC_WSTR(g_wstrClamped,   "clamped");
EDGE_STATIC_WSTR(g_wstrTight,     "tight");
EDGE_STATIC_WSTR(g_wstrTimeFmt,   "time format");
EDGE_STATIC_WSTR(g_wstrHudAutoStack, "avoid overlap");
EDGE_STATIC_WSTR(g_wstrSkipIntro, "skip intro");
EDGE_STATIC_WSTR(g_wstrRollCancel, "roll cancel");
EDGE_STATIC_WSTR(g_wstrCheckpointNotif, "checkpoint");
EDGE_STATIC_WSTR(g_wstrCkptFlash,       "flash");
EDGE_STATIC_WSTR(g_wstrCkptArrow,       "arrow");
EDGE_STATIC_WSTR(g_wstrGhost,         "ghost");
EDGE_STATIC_WSTR(g_wstrGhostPb,       "personal best");
EDGE_STATIC_WSTR(g_wstrGhostAnyPct,   "any% speedrun");
EDGE_STATIC_WSTR(g_wstrGhost100Pct,   "100% speedrun");
EDGE_STATIC_WSTR(g_wstrGhostSolid,    "solid");
EDGE_STATIC_WSTR(g_wstrGhostMobile,   "mobile hint");
EDGE_STATIC_WSTR(g_wstrGhostJava,     "java hint");
EDGE_STATIC_WSTR(g_wstrGhostIndicator,"off-view arrows");
EDGE_STATIC_WSTR(g_wstrMusicStart,   "music start");
EDGE_STATIC_WSTR(g_wstrMusicPlaylist, "music playlist");
EDGE_STATIC_WSTR(g_wstrMuteUnfocused, "mute when unfocused");
EDGE_STATIC_WSTR(g_wstrTimer,        "timer");
EDGE_STATIC_WSTR(g_wstrTimerSizeLbl, "size");
EDGE_STATIC_WSTR(g_wstrTimerPosLbl,  "position");
EDGE_STATIC_WSTR(g_wstrHudOffXLbl,   "hor. offset");
EDGE_STATIC_WSTR(g_wstrHudOffYLbl,   "vert. offset");
EDGE_STATIC_WSTR(g_wstrTimerLevel,   "level");
EDGE_STATIC_WSTR(g_wstrTimerRank,    "rank");
EDGE_STATIC_WSTR(g_wstrTimerBoth,    "both");
EDGE_STATIC_WSTR(g_wstrTimerPosTL,   "TL");
EDGE_STATIC_WSTR(g_wstrTimerPosTC,   "TC");
EDGE_STATIC_WSTR(g_wstrTimerPosTR,   "TR");
EDGE_STATIC_WSTR(g_wstrTimerPosCL,   "CL");
EDGE_STATIC_WSTR(g_wstrTimerPosCR,   "CR");
EDGE_STATIC_WSTR(g_wstrTimerPosBL,   "BL");
EDGE_STATIC_WSTR(g_wstrTimerPosBC,   "BC");
EDGE_STATIC_WSTR(g_wstrTimerPosBR,   "BR");
EDGE_STATIC_WSTR(g_wstrResetNormalScore, "reset normal score");
EDGE_STATIC_WSTR(g_wstrResetTurboScore,  "reset turbo score");
EDGE_STATIC_WSTR(g_wstrCatDisplay,   "display");
EDGE_STATIC_WSTR(g_wstrDisplayMode,  "display mode");
EDGE_STATIC_WSTR(g_wstrFullscreen,   "fullscreen");
EDGE_STATIC_WSTR(g_wstrWindowed,     "windowed");
EDGE_STATIC_WSTR(g_wstrBorderless,   "borderless");
EDGE_STATIC_WSTR(g_wstrCatGraphics,  "graphics");
EDGE_STATIC_WSTR(g_wstrCatAudio,     "audio");
EDGE_STATIC_WSTR(g_wstrCatUi,        "ui");
EDGE_STATIC_WSTR(g_wstrCatGameplay,  "gameplay");
EDGE_STATIC_WSTR(g_wstrSubmenuArrow, ">");
EDGE_STATIC_WSTR(g_wstrLand,         "land");
EDGE_STATIC_WSTR(g_wstrFall,         "fall");
EDGE_STATIC_WSTR(g_wstrPc,           "pc");
EDGE_STATIC_WSTR(g_wstrMobile,       "mobile");
EDGE_STATIC_WSTR(g_wstrJava,         "java");
EDGE_STATIC_WSTR(g_wstrCustom,       "custom");
EDGE_STATIC_WSTR(g_wstrFinishEffect,   "finish effect");
EDGE_STATIC_WSTR(g_wstrFinishPlatform, "finish platform");
EDGE_STATIC_WSTR(g_wstrColorTheme,     "theme");
EDGE_STATIC_WSTR(g_wstrCustomizeTheme, "customize theme");
EDGE_STATIC_WSTR(g_wstrWinterTheme,    "winter theme");
EDGE_STATIC_WSTR(g_wstrAutoMode,       "auto");
EDGE_STATIC_WSTR(g_wstrPreviewLevel,   "preview level");
EDGE_STATIC_WSTR(g_wstrPreviewLight1,  "light 1");
EDGE_STATIC_WSTR(g_wstrPreviewLight2,  "light 2");
EDGE_STATIC_WSTR(g_wstrPreviewDark1,   "dark 1");
EDGE_STATIC_WSTR(g_wstrPreviewDark2,   "dark 2");
EDGE_STATIC_WSTR(g_wstrPreviewMissing, "missing");
EDGE_STATIC_WSTR(g_wstrCubeDistortion, "cube idle distortion");
EDGE_STATIC_WSTR(g_wstrThemeTerrain,   "terrain");
EDGE_STATIC_WSTR(g_wstrThemeWallGrad,  "wall gradient");
EDGE_STATIC_WSTR(g_wstrThemePcJava,    "pc/java");
EDGE_STATIC_WSTR(g_wstrThemePlanets,   "planets");
EDGE_STATIC_WSTR(g_wstrThemeStars,     "stars");
EDGE_STATIC_WSTR(g_wstrThemeMobileJava,"mobile/java");
EDGE_STATIC_WSTR(g_wstrThemePlayerCube,"player cube");
EDGE_STATIC_WSTR(g_wstrThemeDarkCube,  "dark cube");
EDGE_STATIC_WSTR(g_wstrThemePrisms,    "prisms");
EDGE_STATIC_WSTR(g_wstrThemeMovPlat,   "moving platforms");
EDGE_STATIC_WSTR(g_wstrThemePlatEdge,  "platform borders");
EDGE_STATIC_WSTR(g_wstrThemeFallPlat,  "falling platforms");
EDGE_STATIC_WSTR(g_wstrThemeBumpers,     "bumpers");
EDGE_STATIC_WSTR(g_wstrThemeSwitches,    "switches");
EDGE_STATIC_WSTR(g_wstrThemeHintTile,    "hint tile");
EDGE_STATIC_WSTR(g_wstrThemeHintGhost,   "hint ghost");
EDGE_STATIC_WSTR(g_wstrCubeShatter,      "cube shatter");
EDGE_STATIC_WSTR(g_wstrOverlapEffect,    "overlap effect");
EDGE_STATIC_WSTR(g_wstrThemeShrinkers,   "shrinkers");
EDGE_STATIC_WSTR(g_wstrDef,          "def");
EDGE_STATIC_WSTR(g_wstrNew,          "new");
EDGE_STATIC_WSTR(g_wstrDot,          ".");
EDGE_STATIC_WSTR(g_wstrEdgeTimer,         "edge timer");
EDGE_STATIC_WSTR(g_wstrEdgeTimer2D,       "2D");
EDGE_STATIC_WSTR(g_wstrEdgeTimer2DScaled, "2D scaled");
EDGE_STATIC_WSTR(g_wstrEdgeTimer3D,       "3D");
EDGE_STATIC_WSTR(g_wstrPrismCounter,      "prism counter");
EDGE_STATIC_WSTR(g_wstrFull,              "full");
EDGE_STATIC_WSTR(g_wstrBgOpacity,         "background");
EDGE_STATIC_WSTR(g_wstrShadowOpacity,     "drop shadow");
EDGE_STATIC_WSTR(g_wstrMinimap,           "minimap");
EDGE_STATIC_WSTR(g_wstrMinimapEnable,     "enable");
EDGE_STATIC_WSTR(g_wstrMinimapWidth,      "width");
EDGE_STATIC_WSTR(g_wstrMinimapHeight,     "height");
EDGE_STATIC_WSTR(g_wstrMinimapRange,      "range");
EDGE_STATIC_WSTR(g_wstrSpeedometer,       "speedometer");

static const EdgeWString* GetTimerSizeValWstr(float v) {
    EDGE_STATIC_WSTR(s_val0, "0.25");
    EDGE_STATIC_WSTR(s_val1, "0.5");
    EDGE_STATIC_WSTR(s_val2, "0.75");
    EDGE_STATIC_WSTR(s_val3, "1");
    EDGE_STATIC_WSTR(s_val4, "1.25");
    EDGE_STATIC_WSTR(s_val5, "1.5");
    EDGE_STATIC_WSTR(s_val6, "1.75");
    EDGE_STATIC_WSTR(s_val7, "2");
    static const EdgeWString* const kVals[8] = {
        &s_val0, &s_val1, &s_val2, &s_val3, &s_val4, &s_val5, &s_val6, &s_val7
    };
    return kVals[NearestTimerSizeIdx(v)];
}



// ------------------------------------------------------------------
// 3. Nested Options & Pause Page 1 state, dispatch, hitTest & rendering
// ------------------------------------------------------------------
int GetOptTargetCategory(OptItem item) {
    switch (item) {
    case OPT_CAT_BTN_DISPLAY:         return OPT_CAT_DISPLAY;
    case OPT_CAT_BTN_GRAPHICS:        return OPT_CAT_GRAPHICS;
    case OPT_CAT_BTN_CUSTOMIZE_THEME: return OPT_CAT_CUSTOMIZE_THEME;
    case OPT_CAT_BTN_AUDIO:           return OPT_CAT_AUDIO;
    case OPT_CAT_BTN_UI:              return OPT_CAT_UI;
    case OPT_CAT_BTN_TIMER:           return OPT_CAT_TIMER;
    case OPT_CAT_BTN_PRISM_COUNTER:   return OPT_CAT_PRISM_COUNTER;
    case OPT_CAT_BTN_MINIMAP:         return OPT_CAT_MINIMAP;
    case OPT_CAT_BTN_SPEEDOMETER:     return OPT_CAT_SPEEDOMETER;
    case OPT_CAT_BTN_GAMEPLAY:        return OPT_CAT_GAMEPLAY;
    case OPT_CAT_BTN_GHOST:           return OPT_CAT_GHOST;
    default:                          return -1;
    }
}

bool IsOptSubmenuItem(OptItem item) {
    return GetOptTargetCategory(item) >= 0;
}

int GetOptParentCategory(int cat) {
    switch (cat) {
    case OPT_CAT_CUSTOMIZE_THEME:
        return OPT_CAT_GRAPHICS;
    case OPT_CAT_TIMER:
    case OPT_CAT_PRISM_COUNTER:
    case OPT_CAT_MINIMAP:
    case OPT_CAT_SPEEDOMETER:
        return OPT_CAT_UI;
    case OPT_CAT_GHOST:
        return OPT_CAT_GAMEPLAY;
    case OPT_CAT_DISPLAY:
    case OPT_CAT_GRAPHICS:
    case OPT_CAT_AUDIO:
    case OPT_CAT_UI:
    case OPT_CAT_GAMEPLAY:
        return OPT_CAT_ROOT;
    case OPT_CAT_ROOT:
    default:
        return -1;
    }
}

int GetOptCategoryDepth(int cat) {
    if (cat == OPT_CAT_ROOT) return 0;
    if (cat == OPT_CAT_CUSTOMIZE_THEME || cat == OPT_CAT_TIMER ||
        cat == OPT_CAT_PRISM_COUNTER || cat == OPT_CAT_MINIMAP ||
        cat == OPT_CAT_SPEEDOMETER || cat == OPT_CAT_GHOST) {
        return 2;
    }
    return 1;
}

int GetOptParentRowForCategory(int cat, bool inPause) {
    switch (cat) {
    case OPT_CAT_DISPLAY:         return 0;
    case OPT_CAT_GRAPHICS:        return 1;
    case OPT_CAT_AUDIO:           return 2;
    case OPT_CAT_UI:              return 3;
    case OPT_CAT_GAMEPLAY:        return 4;
    case OPT_CAT_CUSTOMIZE_THEME: return (inPause ? 6 : 7) + (g_motionBlur != 0u ? 1 : 0);
    case OPT_CAT_TIMER:           return 2; // row 2 in OPT_CAT_UI (below time format + avoid overlap)
    case OPT_CAT_PRISM_COUNTER:   return 3; // row 3 in OPT_CAT_UI (below timer)
    case OPT_CAT_MINIMAP:         return 4; // row 4 in OPT_CAT_UI (below prism counter)
    case OPT_CAT_SPEEDOMETER:     return 5; // row 5 in OPT_CAT_UI (below minimap)
    case OPT_CAT_GHOST:           return 3; // row 3 in OPT_CAT_GAMEPLAY (below roll cancel)
    default:                      return 0;
    }
}

int GetOptItems(int cat, bool inPause, OptItem* outItems) {
    switch (cat) {
    case OPT_CAT_DISPLAY:
        outItems[0] = OPT_DISPLAY_MODE;
        outItems[1] = OPT_UI_SCALE;
        outItems[2] = OPT_AUTO_SCALE;
        outItems[3] = OPT_BACK;
        return 4;
    case OPT_CAT_GRAPHICS: {
        int n = 0;
        if (!inPause) {
            outItems[n++] = OPT_PREVIEW_LEVEL;
        }
        outItems[n++] = OPT_AA;
        outItems[n++] = OPT_CHROMA_AB;
        outItems[n++] = OPT_PRISM_VFX;
        outItems[n++] = OPT_MOTION_BLUR;
        if (g_motionBlur != 0u) {
            outItems[n++] = OPT_BLUR_MODE;
        }
        outItems[n++] = OPT_EDGE_TIMER;
        outItems[n++] = OPT_COLOR_THEME;
        if (g_colorTheme == 3u) {
            outItems[n++] = OPT_CAT_BTN_CUSTOMIZE_THEME;
        }
        outItems[n++] = OPT_WINTER_THEME;
        outItems[n++] = OPT_BACK;
        return n;
    }
    case OPT_CAT_CUSTOMIZE_THEME:
        outItems[0]  = OPT_THEME_TERRAIN;
        outItems[1]  = OPT_THEME_WALL_GRADIENT;
        outItems[2]  = OPT_THEME_PLANETS;
        outItems[3]  = OPT_THEME_STARS;
        outItems[4]  = OPT_THEME_PLAYER_CUBE;
        outItems[5]  = OPT_THEME_DARK_CUBE;
        outItems[6]  = OPT_THEME_HINT_GHOST;
        outItems[7]  = OPT_CUBE_DISTORTION;
        outItems[8]  = OPT_CUBE_SHATTER;
        outItems[9]  = OPT_OVERLAP_EFFECT;
        outItems[10] = OPT_THEME_PRISMS;
        outItems[11] = OPT_THEME_MOVING_PLATFORMS;
        outItems[12] = OPT_THEME_PLATFORM_BORDERS;
        outItems[13] = OPT_THEME_FALLING_PLATFORMS;
        outItems[14] = OPT_THEME_BUMPERS;
        outItems[15] = OPT_THEME_SWITCHES;
        outItems[16] = OPT_THEME_HINT_TILE;
        outItems[17] = OPT_THEME_SHRINKERS;
        outItems[18] = OPT_FINISH_PLATFORM;
        outItems[19] = OPT_FINISH_EFFECT;
        outItems[20] = OPT_BACK;
        return 21;
    case OPT_CAT_AUDIO:
        outItems[0] = OPT_SOUNDS;
        outItems[1] = OPT_MUSIC;
        outItems[2] = OPT_MUSIC_START;
        outItems[3] = OPT_MUSIC_PLAYLIST;
        outItems[4] = OPT_MUTE_UNFOCUSED;
        outItems[5] = OPT_BACK;
        return 6;
    case OPT_CAT_UI:
        outItems[0] = OPT_TIME_FMT;
        outItems[1] = OPT_HUD_AUTO_STACK;
        outItems[2] = OPT_CAT_BTN_TIMER;
        outItems[3] = OPT_CAT_BTN_PRISM_COUNTER;
        outItems[4] = OPT_CAT_BTN_MINIMAP;
        outItems[5] = OPT_CAT_BTN_SPEEDOMETER;
        outItems[6] = OPT_BACK;
        return 7;
    case OPT_CAT_TIMER:
        outItems[0] = OPT_TIMER;
        outItems[1] = OPT_TIMER_SIZE;
        outItems[2] = OPT_TIMER_BG_OPACITY;
        outItems[3] = OPT_TIMER_SHADOW_OPACITY;
        outItems[4] = OPT_TIMER_POS;
        outItems[5] = OPT_TIMER_OFFSET_X;
        outItems[6] = OPT_TIMER_OFFSET_Y;
        outItems[7] = OPT_BACK;
        return 8;
    case OPT_CAT_PRISM_COUNTER:
        outItems[0] = OPT_PRISM_COUNTER_TYPE;
        outItems[1] = OPT_PRISM_COUNTER_SIZE;
        outItems[2] = OPT_PRISM_BG_OPACITY;
        outItems[3] = OPT_PRISM_SHADOW_OPACITY;
        outItems[4] = OPT_PRISM_COUNTER_POS;
        outItems[5] = OPT_PRISM_COUNTER_OFFSET_X;
        outItems[6] = OPT_PRISM_COUNTER_OFFSET_Y;
        outItems[7] = OPT_BACK;
        return 8;
    case OPT_CAT_MINIMAP:
        outItems[0] = OPT_MINIMAP_ENABLE;
        outItems[1] = OPT_MINIMAP_WIDTH;
        outItems[2] = OPT_MINIMAP_HEIGHT;
        outItems[3] = OPT_MINIMAP_RANGE;
        outItems[4] = OPT_MINIMAP_BG_OPACITY;
        outItems[5] = OPT_MINIMAP_POS;
        outItems[6] = OPT_MINIMAP_OFFSET_X;
        outItems[7] = OPT_MINIMAP_OFFSET_Y;
        outItems[8] = OPT_BACK;
        return 9;
    case OPT_CAT_SPEEDOMETER:
        outItems[0] = OPT_SPEEDOMETER_ENABLE;
        outItems[1] = OPT_SPEEDOMETER_SIZE;
        outItems[2] = OPT_SPEEDOMETER_BG_OPACITY;
        outItems[3] = OPT_SPEEDOMETER_SHADOW_OPACITY;
        outItems[4] = OPT_SPEEDOMETER_POS;
        outItems[5] = OPT_SPEEDOMETER_OFFSET_X;
        outItems[6] = OPT_SPEEDOMETER_OFFSET_Y;
        outItems[7] = OPT_BACK;
        return 8;
    case OPT_CAT_GAMEPLAY: {
        int n = 0;
        outItems[n++] = OPT_UP_KEY;
        outItems[n++] = OPT_SKIP_INTRO;
        outItems[n++] = OPT_ROLL_CANCEL;
        outItems[n++] = OPT_CHECKPOINT_NOTIF;
        outItems[n++] = OPT_CAT_BTN_GHOST;
        outItems[n++] = OPT_CAM_DIST;
        outItems[n++] = OPT_DOLLY_ZOOM;
        outItems[n++] = OPT_CAM_FOLLOW;
        if (!inPause) {
            outItems[n++] = OPT_RESET_NORMAL_SCORE;
            outItems[n++] = OPT_RESET_TURBO_SCORE;
        }
        outItems[n++] = OPT_BACK;
        return n;
    }
    case OPT_CAT_GHOST:
        outItems[0] = OPT_GHOST_PB;
        outItems[1] = OPT_GHOST_ANY_PCT;
        outItems[2] = OPT_GHOST_100_PCT;
        outItems[3] = OPT_GHOST_EDGE_TIMER;
        outItems[4] = OPT_GHOST_INDICATOR;
        outItems[5] = OPT_BACK;
        return 6;
    case OPT_CAT_ROOT:
    default:
        outItems[0] = OPT_CAT_BTN_DISPLAY;
        outItems[1] = OPT_CAT_BTN_GRAPHICS;
        outItems[2] = OPT_CAT_BTN_AUDIO;
        outItems[3] = OPT_CAT_BTN_UI;
        outItems[4] = OPT_CAT_BTN_GAMEPLAY;
        outItems[5] = OPT_BACK;
        return 6;
    }
}

int GetOptRowCount(int cat, bool inPause) {
    OptItem tmp[kMaxOptRows];
    return GetOptItems(cat, inPause, tmp);
}

int __cdecl GetPauseOptRowCount() {
    return GetOptRowCount(g_pauseOptCat, true);
}

bool IsOptItemAdjustable(OptItem item) {
    switch (item) {
    case OPT_DISPLAY_MODE:
    case OPT_PREVIEW_LEVEL:
    case OPT_PRISM_VFX:
    case OPT_CHROMA_AB:
    case OPT_AA:
    case OPT_MOTION_BLUR:
    case OPT_BLUR_MODE:
    case OPT_UI_SCALE:
    case OPT_AUTO_SCALE:
    case OPT_CAM_DIST:
    case OPT_DOLLY_ZOOM:
    case OPT_CAM_FOLLOW:
    case OPT_FINISH_EFFECT:
    case OPT_FINISH_PLATFORM:
    case OPT_COLOR_THEME:
    case OPT_WINTER_THEME:
    case OPT_CUBE_DISTORTION:
    case OPT_THEME_TERRAIN:
    case OPT_THEME_WALL_GRADIENT:
    case OPT_THEME_PLANETS:
    case OPT_THEME_STARS:
    case OPT_THEME_PLAYER_CUBE:
    case OPT_THEME_DARK_CUBE:
    case OPT_THEME_PRISMS:
    case OPT_THEME_MOVING_PLATFORMS:
    case OPT_THEME_PLATFORM_BORDERS:
    case OPT_THEME_FALLING_PLATFORMS:
    case OPT_THEME_BUMPERS:
    case OPT_THEME_SWITCHES:
    case OPT_THEME_HINT_TILE:
    case OPT_THEME_HINT_GHOST:
    case OPT_CUBE_SHATTER:
    case OPT_OVERLAP_EFFECT:
    case OPT_THEME_SHRINKERS:
    case OPT_SOUNDS:
    case OPT_MUSIC:
    case OPT_MUSIC_START:
    case OPT_MUSIC_PLAYLIST:
    case OPT_MUTE_UNFOCUSED:
    case OPT_UP_KEY:
    case OPT_SKIP_INTRO:
    case OPT_ROLL_CANCEL:
    case OPT_CHECKPOINT_NOTIF:
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT:
    case OPT_GHOST_EDGE_TIMER:
    case OPT_GHOST_INDICATOR:
    case OPT_TIME_FMT:
    case OPT_HUD_AUTO_STACK:
    case OPT_EDGE_TIMER:
    case OPT_TIMER:
    case OPT_TIMER_SIZE:
    case OPT_TIMER_POS:
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_TIMER_BG_OPACITY:
    case OPT_TIMER_SHADOW_OPACITY:
    case OPT_PRISM_COUNTER_TYPE:
    case OPT_PRISM_COUNTER_SIZE:
    case OPT_PRISM_COUNTER_POS:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_PRISM_BG_OPACITY:
    case OPT_PRISM_SHADOW_OPACITY:
    case OPT_MINIMAP_ENABLE:
    case OPT_MINIMAP_WIDTH:
    case OPT_MINIMAP_HEIGHT:
    case OPT_MINIMAP_RANGE:
    case OPT_MINIMAP_BG_OPACITY:
    case OPT_MINIMAP_POS:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_ENABLE:
    case OPT_SPEEDOMETER_SIZE:
    case OPT_SPEEDOMETER_BG_OPACITY:
    case OPT_SPEEDOMETER_SHADOW_OPACITY:
    case OPT_SPEEDOMETER_POS:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y:
        return true;
    default:
        return false;
    }
}

const EdgeWString* GetOptHeaderWstr(int cat, EdgeWString* tmp, bool* outFreeHeap) {
    *outFreeHeap = false;
    switch (cat) {
    case OPT_CAT_DISPLAY:         return &g_wstrCatDisplay;
    case OPT_CAT_GRAPHICS:        return &g_wstrCatGraphics;
    case OPT_CAT_CUSTOMIZE_THEME: return &g_wstrCustomizeTheme;
    case OPT_CAT_AUDIO:           return &g_wstrCatAudio;
    case OPT_CAT_UI:            return &g_wstrCatUi;
    case OPT_CAT_TIMER:         return &g_wstrTimer;
    case OPT_CAT_PRISM_COUNTER: return &g_wstrPrismCounter;
    case OPT_CAT_MINIMAP:       return &g_wstrMinimap;
    case OPT_CAT_SPEEDOMETER:   return &g_wstrSpeedometer;
    case OPT_CAT_GAMEPLAY:      return &g_wstrCatGameplay;
    case OPT_CAT_GHOST:         return &g_wstrGhost;
    case OPT_CAT_ROOT:
    default:
        Game_GetLocalizedWString(tmp, 8);
        *outFreeHeap = true;
        return tmp;
    }
}

const EdgeWString* GetOptLabelWstr(OptItem item, EdgeWString* tmp, bool* outFreeHeap) {
    *outFreeHeap = false;
    switch (item) {
    case OPT_CAT_BTN_DISPLAY:         return &g_wstrCatDisplay;
    case OPT_CAT_BTN_GRAPHICS:        return &g_wstrCatGraphics;
    case OPT_CAT_BTN_CUSTOMIZE_THEME: return &g_wstrCustomizeTheme;
    case OPT_CAT_BTN_AUDIO:           return &g_wstrCatAudio;
    case OPT_CAT_BTN_UI:            return &g_wstrCatUi;
    case OPT_CAT_BTN_TIMER:         return &g_wstrTimer;
    case OPT_CAT_BTN_PRISM_COUNTER: return &g_wstrPrismCounter;
    case OPT_CAT_BTN_MINIMAP:       return &g_wstrMinimap;
    case OPT_CAT_BTN_SPEEDOMETER:   return &g_wstrSpeedometer;
    case OPT_CAT_BTN_GAMEPLAY:      return &g_wstrCatGameplay;
    case OPT_CAT_BTN_GHOST:         return &g_wstrGhost;
    case OPT_PREVIEW_LEVEL:    return &g_wstrPreviewLevel;
    case OPT_PRISM_VFX:        return &g_wstrPrismVfx;
    case OPT_CHROMA_AB:        return &g_wstrChromaAb;
    case OPT_AA:               return &g_wstrAntiAlias;
    case OPT_MOTION_BLUR:      return &g_wstrMotionBlur;
    case OPT_BLUR_MODE:        return &g_wstrBlurMode;
    case OPT_UI_SCALE:         return &g_wstrUiScale;
    case OPT_AUTO_SCALE:       return &g_wstrAuto;
    case OPT_CAM_DIST:         return &g_wstrCamDist;
    case OPT_DOLLY_ZOOM:       return &g_wstrCamFov;
    case OPT_CAM_FOLLOW:       return &g_wstrCamFollow;
    case OPT_FINISH_EFFECT:           return &g_wstrFinishEffect;
    case OPT_FINISH_PLATFORM:         return &g_wstrFinishPlatform;
    case OPT_COLOR_THEME:             return &g_wstrColorTheme;
    case OPT_WINTER_THEME:            return &g_wstrWinterTheme;
    case OPT_CUBE_DISTORTION:         return &g_wstrCubeDistortion;
    case OPT_THEME_TERRAIN:           return &g_wstrThemeTerrain;
    case OPT_THEME_WALL_GRADIENT:     return &g_wstrThemeWallGrad;
    case OPT_THEME_PLANETS:           return &g_wstrThemePlanets;
    case OPT_THEME_STARS:             return &g_wstrThemeStars;
    case OPT_THEME_PLAYER_CUBE:       return &g_wstrThemePlayerCube;
    case OPT_THEME_DARK_CUBE:         return &g_wstrThemeDarkCube;
    case OPT_THEME_PRISMS:            return &g_wstrThemePrisms;
    case OPT_THEME_MOVING_PLATFORMS:  return &g_wstrThemeMovPlat;
    case OPT_THEME_PLATFORM_BORDERS:  return &g_wstrThemePlatEdge;
    case OPT_THEME_FALLING_PLATFORMS: return &g_wstrThemeFallPlat;
    case OPT_THEME_BUMPERS:           return &g_wstrThemeBumpers;
    case OPT_THEME_SWITCHES:          return &g_wstrThemeSwitches;
    case OPT_THEME_HINT_TILE:         return &g_wstrThemeHintTile;
    case OPT_THEME_HINT_GHOST:        return &g_wstrThemeHintGhost;
    case OPT_CUBE_SHATTER:            return &g_wstrCubeShatter;
    case OPT_OVERLAP_EFFECT:          return &g_wstrOverlapEffect;
    case OPT_THEME_SHRINKERS:         return &g_wstrThemeShrinkers;
    case OPT_MUSIC_START:      return &g_wstrMusicStart;
    case OPT_MUSIC_PLAYLIST:   return &g_wstrMusicPlaylist;
    case OPT_MUTE_UNFOCUSED:   return &g_wstrMuteUnfocused;
    case OPT_SKIP_INTRO:       return &g_wstrSkipIntro;
    case OPT_ROLL_CANCEL:      return &g_wstrRollCancel;
    case OPT_CHECKPOINT_NOTIF: return &g_wstrCheckpointNotif;
    case OPT_GHOST_PB:         return &g_wstrGhostPb;
    case OPT_GHOST_ANY_PCT:    return &g_wstrGhostAnyPct;
    case OPT_GHOST_100_PCT:    return &g_wstrGhost100Pct;
    case OPT_GHOST_EDGE_TIMER: return &g_wstrEdgeTimer;
    case OPT_GHOST_INDICATOR:  return &g_wstrGhostIndicator;
    case OPT_TIME_FMT:         return &g_wstrTimeFmt;
    case OPT_HUD_AUTO_STACK:   return &g_wstrHudAutoStack;
    case OPT_EDGE_TIMER:       return &g_wstrEdgeTimer;
    case OPT_TIMER:            return &g_wstrMinimapEnable;
    case OPT_TIMER_SIZE:       return &g_wstrTimerSizeLbl;
    case OPT_TIMER_POS:        return &g_wstrTimerPosLbl;
    case OPT_TIMER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_X: return &g_wstrHudOffXLbl;
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_Y: return &g_wstrHudOffYLbl;
    case OPT_PRISM_COUNTER_TYPE: return &g_wstrMinimapEnable;
    case OPT_PRISM_COUNTER_SIZE:
    case OPT_SPEEDOMETER_SIZE:   return &g_wstrTimerSizeLbl;
    case OPT_PRISM_COUNTER_POS:  return &g_wstrTimerPosLbl;
    case OPT_TIMER_BG_OPACITY:
    case OPT_PRISM_BG_OPACITY:
    case OPT_MINIMAP_BG_OPACITY:
    case OPT_SPEEDOMETER_BG_OPACITY: return &g_wstrBgOpacity;
    case OPT_TIMER_SHADOW_OPACITY:
    case OPT_PRISM_SHADOW_OPACITY:
    case OPT_SPEEDOMETER_SHADOW_OPACITY: return &g_wstrShadowOpacity;
    case OPT_MINIMAP_ENABLE:
    case OPT_SPEEDOMETER_ENABLE:   return &g_wstrMinimapEnable;
    case OPT_MINIMAP_WIDTH:        return &g_wstrMinimapWidth;
    case OPT_MINIMAP_HEIGHT:       return &g_wstrMinimapHeight;
    case OPT_MINIMAP_RANGE:        return &g_wstrMinimapRange;
    case OPT_MINIMAP_POS:
    case OPT_SPEEDOMETER_POS:      return &g_wstrTimerPosLbl;
    case OPT_RESET_NORMAL_SCORE: return &g_wstrResetNormalScore;
    case OPT_RESET_TURBO_SCORE:  return &g_wstrResetTurboScore;
    case OPT_DISPLAY_MODE:     return &g_wstrDisplayMode;
    case OPT_SOUNDS:
        Game_GetLocalizedWString(tmp, 0xa);
        *outFreeHeap = true;
        return tmp;
    case OPT_MUSIC:
        Game_GetLocalizedWString(tmp, 6);
        *outFreeHeap = true;
        return tmp;
    case OPT_UP_KEY:
        Game_GetLocalizedWString(tmp, 0x42);
        *outFreeHeap = true;
        return tmp;
    case OPT_BACK:
    default:
        Game_GetLocalizedWString(tmp, 0);
        *outFreeHeap = true;
        return tmp;
    }
}

OptCtrlKind GetOptCtrlKind(OptItem item) {
    switch (item) {
    case OPT_CHROMA_AB:
    case OPT_AUTO_SCALE:
    case OPT_CUBE_DISTORTION:
    case OPT_THEME_WALL_GRADIENT:
    case OPT_THEME_STARS:
    case OPT_MUSIC_START:
    case OPT_MUSIC_PLAYLIST:
    case OPT_MUTE_UNFOCUSED:
    case OPT_UP_KEY:
    case OPT_SKIP_INTRO:
    case OPT_ROLL_CANCEL:
    case OPT_GHOST_EDGE_TIMER:
    case OPT_GHOST_INDICATOR:
    case OPT_TIME_FMT:
    case OPT_HUD_AUTO_STACK:
    case OPT_MINIMAP_ENABLE:
    case OPT_SPEEDOMETER_ENABLE:
        return CTRL_TOGGLE;
    case OPT_DISPLAY_MODE:
    case OPT_AA:
    case OPT_MOTION_BLUR:
    case OPT_BLUR_MODE:
    case OPT_PREVIEW_LEVEL:
    case OPT_CAM_DIST:
    case OPT_DOLLY_ZOOM:
    case OPT_CAM_FOLLOW:
    case OPT_CHECKPOINT_NOTIF:
    case OPT_COLOR_THEME:
    case OPT_WINTER_THEME:
    case OPT_FINISH_EFFECT:
    case OPT_FINISH_PLATFORM:
    case OPT_THEME_TERRAIN:
    case OPT_THEME_PLANETS:
    case OPT_THEME_PLAYER_CUBE:
    case OPT_THEME_DARK_CUBE:
    case OPT_THEME_PRISMS:
    case OPT_THEME_MOVING_PLATFORMS:
    case OPT_THEME_PLATFORM_BORDERS:
    case OPT_THEME_FALLING_PLATFORMS:
    case OPT_THEME_BUMPERS:
    case OPT_THEME_SWITCHES:
    case OPT_THEME_HINT_TILE:
    case OPT_THEME_HINT_GHOST:
    case OPT_CUBE_SHATTER:
    case OPT_OVERLAP_EFFECT:
    case OPT_THEME_SHRINKERS:
    case OPT_EDGE_TIMER:
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT:
    case OPT_TIMER:
    case OPT_TIMER_POS:
    case OPT_PRISM_COUNTER_TYPE:
    case OPT_PRISM_COUNTER_POS:
    case OPT_MINIMAP_POS:
    case OPT_SPEEDOMETER_POS:
        return CTRL_POPUP;
    case OPT_RESET_NORMAL_SCORE:
    case OPT_RESET_TURBO_SCORE:
        return CTRL_CONFIRM_POPUP;
    case OPT_PRISM_VFX:
    case OPT_UI_SCALE:
    case OPT_SOUNDS:
    case OPT_MUSIC:
    case OPT_TIMER_SIZE:
    case OPT_PRISM_COUNTER_SIZE:
    case OPT_SPEEDOMETER_SIZE:
    case OPT_TIMER_BG_OPACITY:
    case OPT_PRISM_BG_OPACITY:
    case OPT_SPEEDOMETER_BG_OPACITY:
    case OPT_TIMER_SHADOW_OPACITY:
    case OPT_PRISM_SHADOW_OPACITY:
    case OPT_SPEEDOMETER_SHADOW_OPACITY:
    case OPT_MINIMAP_WIDTH:
    case OPT_MINIMAP_HEIGHT:
    case OPT_MINIMAP_RANGE:
    case OPT_MINIMAP_BG_OPACITY:
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y:
        return CTRL_SLIDER;
    default:
        return CTRL_NAV;
    }
}



const EdgeWString* GetHudPosWstr(uint8_t pos) {
    switch (pos) {
    case HUD_POS_TL: return &g_wstrTimerPosTL;
    case HUD_POS_TC: return &g_wstrTimerPosTC;
    case HUD_POS_TR: return &g_wstrTimerPosTR;
    case HUD_POS_CL: return &g_wstrTimerPosCL;
    case HUD_POS_CR: return &g_wstrTimerPosCR;
    case HUD_POS_BL: return &g_wstrTimerPosBL;
    case HUD_POS_BC: return &g_wstrTimerPosBC;
    case HUD_POS_BR: return &g_wstrTimerPosBR;
    default:         return &g_wstrTimerPosTL;
    }
}


uint8_t* GetCustomThemeFieldPtr(OptItem item) {
    switch (item) {
    case OPT_THEME_TERRAIN:           return &g_customTheme.terrain;
    case OPT_THEME_WALL_GRADIENT:     return &g_customTheme.wallGradient;
    case OPT_THEME_PLANETS:           return &g_customTheme.planets;
    case OPT_THEME_STARS:             return &g_customTheme.stars;
    case OPT_THEME_PLAYER_CUBE:       return &g_customTheme.playerCube;
    case OPT_THEME_DARK_CUBE:         return &g_customTheme.darkCube;
    case OPT_CUBE_DISTORTION:         return &g_customTheme.cubeDistortion;
    case OPT_THEME_PRISMS:            return &g_customTheme.prisms;
    case OPT_THEME_MOVING_PLATFORMS:  return &g_customTheme.movingPlatforms;
    case OPT_THEME_PLATFORM_BORDERS:  return &g_customTheme.platformBorders;
    case OPT_THEME_FALLING_PLATFORMS: return &g_customTheme.fallingPlatforms;
    case OPT_THEME_BUMPERS:           return &g_customTheme.bumpers;
    case OPT_THEME_SWITCHES:          return &g_customTheme.switches;
    case OPT_THEME_HINT_TILE:         return &g_customTheme.hintTile;
    case OPT_THEME_HINT_GHOST:        return &g_customTheme.hintGhost;
    case OPT_CUBE_SHATTER:            return &g_customTheme.cubeShatter;
    case OPT_OVERLAP_EFFECT:          return &g_customTheme.overlapEffect;
    case OPT_THEME_SHRINKERS:         return &g_customTheme.shrinkers;
    case OPT_FINISH_PLATFORM:         return &g_customTheme.finishPlatform;
    case OPT_FINISH_EFFECT:           return &g_customTheme.finishEffect;
    default:                          return nullptr;
    }
}


const EdgeWString* GetPopupChoiceWstr(OptItem item, int idx, EdgeWString* tmp, bool* outFreeHeap) {
    *outFreeHeap = false;
    switch (item) {
    case OPT_DISPLAY_MODE:
        idx = std::clamp(idx, 0, 2);
        if (idx == 1) return &g_wstrWindowed;
        if (idx == 2) return &g_wstrBorderless;
        return &g_wstrFullscreen;
    case OPT_AA: {
        int cnt = GetPopupChoiceCount(OPT_AA);
        idx = std::clamp(idx, 0, cnt - 1);
        int samples = g_aaLevels[idx];
        if (samples <= 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        tmp->clear_sso();
        uint32_t n = 0;
        if (samples >= 10) {
            tmp->buf[n++] = static_cast<wchar_t>(L'0' + (samples / 10));
        }
        tmp->buf[n++] = static_cast<wchar_t>(L'0' + (samples % 10));
        tmp->buf[n++] = L'x';
        tmp->buf[n] = L'\0';
        tmp->size = n;
        return tmp;
    }
    case OPT_CAM_DIST:
        idx = std::clamp(idx, 0, 7);
        return (g_distPresets[idx] < 0.0f) ? &g_wstrMobile : FmtFloatWstr(g_distPresets[idx], tmp);
    case OPT_DOLLY_ZOOM:
        idx = std::clamp(idx, 0, 10);
        if (g_fovPresets[idx] == -1.0f) return &g_wstrPc;
        if (g_fovPresets[idx] == -2.0f) return &g_wstrMobile;
        return FmtFloatWstr(g_fovPresets[idx], tmp);
    case OPT_CAM_FOLLOW:
        idx = std::clamp(idx, 0, 2);
        if (idx == 1) return &g_wstrClamped;
        if (idx == 2) return &g_wstrTight;
        return &g_wstrDefault;
    case OPT_CHECKPOINT_NOTIF:
        idx = std::clamp(idx, 0, 3);
        if (idx == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (idx == 1) return &g_wstrCkptFlash;
        if (idx == 2) return &g_wstrCkptArrow;
        return &g_wstrTimerBoth;
    case OPT_COLOR_THEME:
        idx = std::clamp(idx, 0, 3);
        if (idx == 1) return &g_wstrMobile;
        if (idx == 2) return &g_wstrJava;
        if (idx == 3) return &g_wstrCustom;
        return &g_wstrPc;
    case OPT_PREVIEW_LEVEL:
        idx = std::clamp(idx, 0, 3);
        if (idx == 1) return &g_wstrPreviewLight2;
        if (idx == 2) return &g_wstrPreviewDark1;
        if (idx == 3) return &g_wstrPreviewDark2;
        return &g_wstrPreviewLight1;
    case OPT_FINISH_EFFECT:
    case OPT_FINISH_PLATFORM:
    case OPT_THEME_TERRAIN:
    case OPT_THEME_PLANETS:
    case OPT_THEME_PLAYER_CUBE:
    case OPT_THEME_DARK_CUBE:
    case OPT_THEME_PRISMS:
    case OPT_THEME_MOVING_PLATFORMS:
    case OPT_THEME_PLATFORM_BORDERS:
    case OPT_THEME_FALLING_PLATFORMS:
    case OPT_THEME_BUMPERS:
    case OPT_THEME_SWITCHES:
    case OPT_THEME_HINT_TILE:
    case OPT_THEME_HINT_GHOST:
    case OPT_CUBE_SHATTER:
    case OPT_OVERLAP_EFFECT:
    case OPT_THEME_SHRINKERS:
        idx = std::clamp(idx, 0, 2);
        if (idx == 1) return &g_wstrMobile;
        if (idx == 2) return &g_wstrJava;
        return &g_wstrPc;
    case OPT_EDGE_TIMER:
        idx = std::clamp(idx, 0, 2);
        if (idx == 1) return &g_wstrEdgeTimer2DScaled;
        if (idx == 2) return &g_wstrEdgeTimer3D;
        return &g_wstrEdgeTimer2D;
    case OPT_WINTER_THEME:
        idx = std::clamp(idx, 0, 2);
        if (idx == 0) return &g_wstrAutoMode;
        Game_GetLocalizedWString(tmp, (idx == 2) ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_MOTION_BLUR:
        idx = std::clamp(idx, 0, 3);
        if (idx == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (idx == 1) return &g_wstrLow;
        if (idx == 2) return &g_wstrMedium;
        return &g_wstrHigh;
    case OPT_BLUR_MODE:
        idx = std::clamp(idx, 0, 2);
        if (idx == 0) return &g_wstrCamera;
        if (idx == 1) return &g_wstrObject;
        return &g_wstrTimerBoth;
    case OPT_TIMER:
        idx = std::clamp(idx, 0, 3);
        if (idx == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (idx == 1) return &g_wstrTimerLevel;
        if (idx == 2) return &g_wstrTimerRank;
        return &g_wstrTimerBoth;
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT:
        idx = std::clamp(idx, 0, 4);
        if (idx == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (idx == 1) return &g_wstrDefault;
        if (idx == 2) return &g_wstrGhostSolid;
        if (idx == 3) return &g_wstrGhostMobile;
        return &g_wstrGhostJava;
    case OPT_PRISM_COUNTER_TYPE:
        idx = std::clamp(idx, 0, 2);
        if (idx == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (idx == 1) return &g_wstrShort;
        return &g_wstrFull;
    case OPT_TIMER_POS:
    case OPT_PRISM_COUNTER_POS:
    case OPT_MINIMAP_POS:
    case OPT_SPEEDOMETER_POS:
        return GetHudPosWstr(HudPosUiIdxToPos(std::clamp(idx, 0, static_cast<int>(HUD_POS_COUNT) - 1)));
    case OPT_RESET_NORMAL_SCORE:
    case OPT_RESET_TURBO_SCORE:
        Game_GetLocalizedWString(tmp, (idx == 1) ? 0x1c : 0x1d); // yes / no
        *outFreeHeap = true;
        return tmp;
    default:
        return nullptr;
    }
}


float GetMinimapDisplayMultiplier(OptItem item) {
    switch (item) {
    case OPT_MINIMAP_WIDTH: {
        if (g_minimapWidthOverride != 0) return g_minimapWidth;
        int32_t iniW = (g_iniMinimapWidth > 0) ? g_iniMinimapWidth : kDefMinimapWidth;
        return static_cast<float>(iniW) / static_cast<float>(kDefMinimapWidth);
    }
    case OPT_MINIMAP_HEIGHT: {
        if (g_minimapHeightOverride != 0) return g_minimapHeight;
        int32_t iniH = (g_iniMinimapHeight > 0) ? g_iniMinimapHeight : kDefMinimapHeight;
        return static_cast<float>(iniH) / static_cast<float>(kDefMinimapHeight);
    }
    case OPT_MINIMAP_RANGE: {
        if (g_minimapRangeOverride != 0) return g_minimapRange;
        float cw = (g_iniMinimapCellW > 0.001f) ? g_iniMinimapCellW : kDefMinimapCellW;
        float ch = (g_iniMinimapCellH > 0.001f) ? g_iniMinimapCellH : kDefMinimapCellH;
        float avg = 0.5f * (cw + ch);
        return (avg > 0.001f) ? (kDefMinimapCellW / avg) : 1.0f;
    }
    default:
        return 1.0f;
    }
}

static void FmtSignedIntWstr(int32_t val, EdgeWString* out) {
    out->clear_sso();
    val = std::clamp(val, -9999, 9999);
    uint32_t n = 0;
    if (val < 0) {
        out->buf[n++] = L'-';
        val = -val;
    }
    wchar_t digits[8]{};
    int d = 0;
    do {
        digits[d++] = static_cast<wchar_t>(L'0' + (val % 10));
        val /= 10;
    } while (val > 0 && d < 7);
    while (d > 0) {
        out->buf[n++] = digits[--d];
    }
    out->buf[n] = L'\0';
    out->size = n;
}


const EdgeWString* GetOptValueWstr(OptItem item, EdgeWString* tmp, bool* outFreeHeap) {
    *outFreeHeap = false;
    uint8_t* sm = GetScreenMgr();
    switch (item) {
    case OPT_DISPLAY_MODE: {
        uint8_t mode = GetDisplayMode();
        if (mode == DISPLAY_MODE_WINDOWED) return &g_wstrWindowed;
        if (mode == DISPLAY_MODE_BORDERLESS) return &g_wstrBorderless;
        return &g_wstrFullscreen;
    }
    case OPT_PREVIEW_LEVEL:
        if (!IsGraphicsPreviewFileValid()) return &g_wstrPreviewMissing;
        if (g_previewLevelTheme == 1) return &g_wstrPreviewLight2;
        if (g_previewLevelTheme == 2) return &g_wstrPreviewDark1;
        if (g_previewLevelTheme == 3) return &g_wstrPreviewDark2;
        return &g_wstrPreviewLight1;
    case OPT_PRISM_VFX:
        if (g_prismVfx == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        return (g_prismVfx == 3) ? &g_wstrLong : ((g_prismVfx == 2) ? &g_wstrMedium : &g_wstrShort);
    case OPT_CHROMA_AB:
        Game_GetLocalizedWString(tmp, g_chromaAb ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_MOTION_BLUR:
        if (g_motionBlur == 0u) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (g_motionBlur == 1u) return &g_wstrLow;
        if (g_motionBlur == 2u) return &g_wstrMedium;
        return &g_wstrHigh;
    case OPT_BLUR_MODE:
        if (g_blurMode == 0u) return &g_wstrCamera;
        if (g_blurMode == 1u) return &g_wstrObject;
        return &g_wstrTimerBoth;
    case OPT_WINTER_THEME:
        if (g_winterTheme == 0u) return &g_wstrAutoMode;
        Game_GetLocalizedWString(tmp, (g_winterTheme == 2u) ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_AA:
        if (g_aaSamples <= 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        tmp->clear_sso();
        {
            uint32_t n = 0;
            int v = g_aaSamples;
            if (v >= 10) {
                tmp->buf[n++] = static_cast<wchar_t>(L'0' + (v / 10));
            }
            tmp->buf[n++] = static_cast<wchar_t>(L'0' + (v % 10));
            tmp->buf[n++] = L'x';
            tmp->buf[n] = L'\0';
            tmp->size = n;
        }
        return tmp;
    case OPT_UI_SCALE:
        return FmtFloatWstr(GetEffectiveUiScaleForDisplay(), tmp);
    case OPT_AUTO_SCALE:
        Game_GetLocalizedWString(tmp, g_autoScale ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_CAM_DIST:
        return (g_camDist < 0.0f) ? &g_wstrMobile : FmtFloatWstr(g_camDist, tmp);
    case OPT_DOLLY_ZOOM:
        if (std::memcmp(&g_camFov, "\x00\x00\x80\xbf", 4) == 0 || g_camFov == -1.0f) return &g_wstrPc;
        if (g_camFov == -2.0f) return &g_wstrMobile;
        return FmtFloatWstr(g_camFov, tmp);
    case OPT_CAM_FOLLOW:
        if (g_camFollow == 1u) return &g_wstrClamped;
        if (g_camFollow == 2u) return &g_wstrTight;
        return &g_wstrDefault;
    case OPT_COLOR_THEME:
        if (g_colorTheme == 1) return &g_wstrMobile;
        if (g_colorTheme == 2) return &g_wstrJava;
        if (g_colorTheme == 3) return &g_wstrCustom;
        return &g_wstrPc;
    case OPT_THEME_WALL_GRADIENT:
        return g_customTheme.wallGradient ? &g_wstrMobile : &g_wstrThemePcJava;
    case OPT_THEME_STARS:
        return g_customTheme.stars ? &g_wstrThemeMobileJava : &g_wstrPc;
    case OPT_CUBE_DISTORTION:
        Game_GetLocalizedWString(tmp, g_customTheme.cubeDistortion ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_FINISH_EFFECT:
    case OPT_FINISH_PLATFORM:
    case OPT_THEME_TERRAIN:
    case OPT_THEME_PLANETS:
    case OPT_THEME_PLAYER_CUBE:
    case OPT_THEME_DARK_CUBE:
    case OPT_THEME_PRISMS:
    case OPT_THEME_MOVING_PLATFORMS:
    case OPT_THEME_PLATFORM_BORDERS:
    case OPT_THEME_FALLING_PLATFORMS:
    case OPT_THEME_BUMPERS:
    case OPT_THEME_SWITCHES:
    case OPT_THEME_HINT_TILE:
    case OPT_THEME_HINT_GHOST:
    case OPT_CUBE_SHATTER:
    case OPT_OVERLAP_EFFECT:
    case OPT_THEME_SHRINKERS:
        if (const uint8_t* field = GetCustomThemeFieldPtr(item)) {
            if (*field == 1) return &g_wstrMobile;
            if (*field == 2) return &g_wstrJava;
        }
        return &g_wstrPc;
    case OPT_SOUNDS:
        FmtInt0to100Wstr((sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x2b0) : 100, tmp);
        return tmp;
    case OPT_MUSIC:
        FmtInt0to100Wstr((sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x2ac) : 100, tmp);
        return tmp;
    case OPT_MUSIC_START:
        return g_musicStart ? &g_wstrFall : &g_wstrLand;
    case OPT_MUSIC_PLAYLIST:
        return (g_musicPlaylist != 0) ? &g_wstrJava : &g_wstrPc;
    case OPT_MUTE_UNFOCUSED:
        Game_GetLocalizedWString(tmp, g_muteUnfocused ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_UP_KEY: {
        uint8_t upVal = (sm != nullptr) ? sm[0x2b4] : 0;
        Game_GetLocalizedWString(tmp, (upVal != 0) ? 0x44 : 0x43);
        *outFreeHeap = true;
        return tmp;
    }
    case OPT_SKIP_INTRO:
        Game_GetLocalizedWString(tmp, g_skipIntro ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_ROLL_CANCEL:
        Game_GetLocalizedWString(tmp, g_rollCancel ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_CHECKPOINT_NOTIF:
        if (g_checkpointNotif == 0u) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (g_checkpointNotif == 1u) return &g_wstrCkptFlash;
        if (g_checkpointNotif == 2u) return &g_wstrCkptArrow;
        return &g_wstrTimerBoth;
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT: {
        uint8_t st = (item == OPT_GHOST_PB) ? g_ghostPb : ((item == OPT_GHOST_ANY_PCT) ? g_ghostAnyPct : g_ghost100Pct);
        if (st == 0u) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (st == 1u) return &g_wstrDefault;
        if (st == 2u) return &g_wstrGhostSolid;
        if (st == 3u) return &g_wstrGhostMobile;
        return &g_wstrGhostJava;
    }
    case OPT_GHOST_EDGE_TIMER:
        Game_GetLocalizedWString(tmp, g_ghostEdgeTimer ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_GHOST_INDICATOR:
        Game_GetLocalizedWString(tmp, g_ghostIndicator ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_TIME_FMT:
        return g_timeFmt ? &g_wstrNew : &g_wstrDef;
    case OPT_HUD_AUTO_STACK:
        Game_GetLocalizedWString(tmp, g_hudAutoStack ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_EDGE_TIMER:
        if (g_edgeTimerMode == 1) return &g_wstrEdgeTimer2DScaled;
        if (g_edgeTimerMode == 2) return &g_wstrEdgeTimer3D;
        return &g_wstrEdgeTimer2D;
    case OPT_TIMER:
        if (g_timerMode == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (g_timerMode == 1) return &g_wstrTimerLevel;
        if (g_timerMode == 2) return &g_wstrTimerRank;
        return &g_wstrTimerBoth;
    case OPT_TIMER_SIZE:
        return GetTimerSizeValWstr(g_timerSize);
    case OPT_TIMER_POS:
        return GetHudPosWstr(g_timerPos);
    case OPT_PRISM_COUNTER_TYPE:
        if (g_prismCounterType == 0) {
            Game_GetLocalizedWString(tmp, 0xc);
            *outFreeHeap = true;
            return tmp;
        }
        if (g_prismCounterType == 1) return &g_wstrShort;
        return &g_wstrFull;
    case OPT_PRISM_COUNTER_SIZE:
        return GetTimerSizeValWstr(g_prismCounterSize);
    case OPT_PRISM_COUNTER_POS:
        return GetHudPosWstr(g_prismCounterPos);
    case OPT_TIMER_BG_OPACITY:
        FmtInt0to100Wstr(std::clamp(g_timerBgOpacity, 0, 100), tmp);
        return tmp;
    case OPT_PRISM_BG_OPACITY:
        FmtInt0to100Wstr(std::clamp(g_prismBgOpacity, 0, 100), tmp);
        return tmp;
    case OPT_TIMER_SHADOW_OPACITY:
        FmtInt0to100Wstr(std::clamp(g_timerShadowOpacity, 0, 100), tmp);
        return tmp;
    case OPT_PRISM_SHADOW_OPACITY:
        FmtInt0to100Wstr(std::clamp(g_prismShadowOpacity, 0, 100), tmp);
        return tmp;
    case OPT_MINIMAP_ENABLE:
        Game_GetLocalizedWString(tmp, GetMinimapDisplayEnabled() ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_MINIMAP_WIDTH:
    case OPT_MINIMAP_HEIGHT:
    case OPT_MINIMAP_RANGE:
        return FmtFloatWstr(GetMinimapDisplayMultiplier(item), tmp);
    case OPT_MINIMAP_BG_OPACITY:
        FmtInt0to100Wstr(std::clamp(g_minimapBgOpacity, 0, 100), tmp);
        return tmp;
    case OPT_MINIMAP_POS:
        return GetHudPosWstr(GetMinimapDisplayPos());
    case OPT_SPEEDOMETER_ENABLE:
        Game_GetLocalizedWString(tmp, g_speedometerEnable ? 0xb : 0xc);
        *outFreeHeap = true;
        return tmp;
    case OPT_SPEEDOMETER_SIZE:
        return GetTimerSizeValWstr(g_speedometerSize);
    case OPT_SPEEDOMETER_BG_OPACITY:
        FmtInt0to100Wstr(std::clamp(g_speedometerBgOpacity, 0, 100), tmp);
        return tmp;
    case OPT_SPEEDOMETER_SHADOW_OPACITY:
        FmtInt0to100Wstr(std::clamp(g_speedometerShadowOpacity, 0, 100), tmp);
        return tmp;
    case OPT_SPEEDOMETER_POS:
        return GetHudPosWstr(g_speedometerPos);
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y: {
        int32_t disp = 0;
        GetHudOffsetSliderInfo(item, nullptr, nullptr, &disp);
        FmtSignedIntWstr(disp, tmp);
        return tmp;
    }
    default:
        return nullptr;
    }
}


} // namespace edgemod
