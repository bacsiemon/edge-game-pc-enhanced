#pragma once

#include "config/mod_state.h"
#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace edgemod {

inline void SaveModSettings() {
    SaveModSettingsPublic();
}

constexpr int kMaxOptRows      = 24;
constexpr int kOptCatEnterBase = 0x100; // sentinel exitDest = 0x100 + targetCat
constexpr int kMainOptRowH     = 0x2a;  // expanded uniformly from 0x28 (40px) -> 42px
constexpr int kPauseOptRowH    = 0x26;  // expanded uniformly from 0x21 (33px) -> 38px
constexpr int kMainOptValRelX  = 0xf0;  // 116px value column (rightBound - valX)
constexpr int kPauseOptValRelX = 0x101; // 99px value column (rightBound - valX)

enum OptCategory : int {
    OPT_CAT_ROOT = 0,
    OPT_CAT_DISPLAY,
    OPT_CAT_GRAPHICS,
    OPT_CAT_CUSTOMIZE_THEME,
    OPT_CAT_AUDIO,
    OPT_CAT_UI,
    OPT_CAT_TIMER,
    OPT_CAT_PRISM_COUNTER,
    OPT_CAT_MINIMAP,
    OPT_CAT_SPEEDOMETER,
    OPT_CAT_GAMEPLAY,
    OPT_CAT_GHOST
};

enum OptItem : int {
    OPT_NONE = 0,
    OPT_CAT_BTN_DISPLAY,
    OPT_CAT_BTN_GRAPHICS,
    OPT_CAT_BTN_CUSTOMIZE_THEME,
    OPT_CAT_BTN_AUDIO,
    OPT_CAT_BTN_UI,
    OPT_CAT_BTN_TIMER,
    OPT_CAT_BTN_PRISM_COUNTER,
    OPT_CAT_BTN_MINIMAP,
    OPT_CAT_BTN_SPEEDOMETER,
    OPT_CAT_BTN_GAMEPLAY,
    OPT_CAT_BTN_GHOST,
    OPT_DISPLAY_MODE,
    OPT_PREVIEW_LEVEL,
    OPT_PRISM_VFX,
    OPT_CHROMA_AB,
    OPT_AA,
    OPT_MOTION_BLUR,
    OPT_BLUR_MODE,
    OPT_UI_SCALE,
    OPT_AUTO_SCALE,
    OPT_CAM_DIST,
    OPT_DOLLY_ZOOM,
    OPT_CAM_FOLLOW,
    OPT_FINISH_EFFECT,
    OPT_FINISH_PLATFORM,
    OPT_COLOR_THEME,
    OPT_WINTER_THEME,
    OPT_CUBE_DISTORTION,
    OPT_THEME_TERRAIN,
    OPT_THEME_WALL_GRADIENT,
    OPT_THEME_PLANETS,
    OPT_THEME_STARS,
    OPT_THEME_PLAYER_CUBE,
    OPT_THEME_DARK_CUBE,
    OPT_THEME_PRISMS,
    OPT_THEME_MOVING_PLATFORMS,
    OPT_THEME_PLATFORM_BORDERS,
    OPT_THEME_FALLING_PLATFORMS,
    OPT_THEME_BUMPERS,
    OPT_THEME_SWITCHES,
    OPT_THEME_HINT_TILE,
    OPT_THEME_HINT_GHOST,
    OPT_CUBE_SHATTER,
    OPT_OVERLAP_EFFECT,
    OPT_THEME_SHRINKERS,
    OPT_SOUNDS,
    OPT_MUSIC,
    OPT_MUSIC_START,
    OPT_MUSIC_PLAYLIST,
    OPT_MUTE_UNFOCUSED,
    OPT_UP_KEY,
    OPT_SKIP_INTRO,
    OPT_ROLL_CANCEL,
    OPT_CHECKPOINT_NOTIF,
    OPT_GHOST_PB,
    OPT_GHOST_ANY_PCT,
    OPT_GHOST_100_PCT,
    OPT_GHOST_EDGE_TIMER,
    OPT_GHOST_INDICATOR,
    OPT_TIME_FMT,
    OPT_HUD_AUTO_STACK,
    OPT_EDGE_TIMER,
    OPT_TIMER,
    OPT_TIMER_SIZE,
    OPT_TIMER_POS,
    OPT_TIMER_OFFSET_X,
    OPT_TIMER_OFFSET_Y,
    OPT_TIMER_BG_OPACITY,
    OPT_TIMER_SHADOW_OPACITY,
    OPT_PRISM_COUNTER_TYPE,
    OPT_PRISM_COUNTER_SIZE,
    OPT_PRISM_COUNTER_POS,
    OPT_PRISM_COUNTER_OFFSET_X,
    OPT_PRISM_COUNTER_OFFSET_Y,
    OPT_PRISM_BG_OPACITY,
    OPT_PRISM_SHADOW_OPACITY,
    OPT_MINIMAP_ENABLE,
    OPT_MINIMAP_WIDTH,
    OPT_MINIMAP_HEIGHT,
    OPT_MINIMAP_RANGE,
    OPT_MINIMAP_BG_OPACITY,
    OPT_MINIMAP_POS,
    OPT_MINIMAP_OFFSET_X,
    OPT_MINIMAP_OFFSET_Y,
    OPT_SPEEDOMETER_ENABLE,
    OPT_SPEEDOMETER_SIZE,
    OPT_SPEEDOMETER_BG_OPACITY,
    OPT_SPEEDOMETER_SHADOW_OPACITY,
    OPT_SPEEDOMETER_POS,
    OPT_SPEEDOMETER_OFFSET_X,
    OPT_SPEEDOMETER_OFFSET_Y,
    OPT_RESET_NORMAL_SCORE,
    OPT_RESET_TURBO_SCORE,
    OPT_BACK
};

enum OptCtrlKind : int {
    CTRL_NAV = 0,
    CTRL_TOGGLE,
    CTRL_POPUP,
    CTRL_CONFIRM_POPUP,
    CTRL_SLIDER
};

struct OptUiState {
    bool    popupOpen;
    bool    popupInPause;
    OptItem popupItem;
    int     popupRow;
    int     popupHighlight;
    int     popupChoiceCount;
    int     popupRectX;
    int     popupRectY;
    int     popupRectW;
    int     popupRectH;
    int     popupItemH;
    int     popupPadY;
    bool    popupIsGrid;
    int     popupCellW;
    int     popupCellH;
    int     popupCellGap;
    int     popupPadX;
    bool    popupSlotVisible;
    bool    popupSlotPressed;
    bool    popupNeedsInitialSync;

    bool    dragActive;
    bool    dragInPause;
    OptItem dragItem;
    int     dragRow;
    int     dragTrackX;
    int     dragTrackW;
    bool    suppressNextClickAction;

    bool    uiScalePending;
    float   uiScalePreview;

    bool    holdActive;
    bool    holdInPause;
    OptItem holdItem;
    int     holdDir;
    double  holdStartSec;
    double  holdLastUpdateSec;
    double  holdAccum;
    double  holdLastSfxSec;
    bool    holdRepeatStarted;
    bool    holdDirty;

    int     lastMouseX;
    int     lastMouseY;
    bool    prevResetKeyDown;
};

struct OptScrollState {
    float    targetY = 0.0f;
    float    renderY = 0.0f;
    float    maxScroll = 0.0f;
    double   lastRenderSec = 0.0;
    bool     dragActive = false;
    int      dragGrabOffsetY = 0;
    int      dragTrackY = 0;
    int      dragTrackH = 1;
    int      dragThumbH = 28;
    uint32_t revision = 0;
    ULONGLONG clickSuppressUntil = 0;

    void EndDrag() {
        dragActive = false;
        clickSuppressUntil = GetTickCount64() + 200;
    }

    void Reset() {
        targetY = 0.0f;
        renderY = 0.0f;
        maxScroll = 0.0f;
        lastRenderSec = 0.0;
        dragActive = false;
        clickSuppressUntil = 0;
        ++revision;
    }
};

struct OptScrollMetrics {
    bool  scrollable = false;
    int   nRows = 0;
    int   nScrollRows = 0;
    int   backIdx = 0;
    int   stride = 0;
    int   rowH = 0;
    int   slotPad = 0;
    int   listTop = 0;
    int   listBottom = 0;
    int   viewH = 0;
    int   contentH = 0;
    int   backTop = 0;
    int   backH = 0;
    float maxScroll = 0.0f;
    bool  hasScrollbar = false;
    int   sbX = 0, sbY = 0, sbW = 10, sbH = 0;
    int   thumbY = 0, thumbH = 0;
    float thumbYf = 0.0f;
    int   rightBound = 0;
};

// Shared Options UI state (defined in options_catalog.cpp)
extern const float          g_distPresets[8];
extern const float          g_fovPresets[11];
extern int                  g_mainOptCat;
extern int                  g_mainOptPendingReturnCat;
extern int                  g_pauseOptCat;
extern int                  g_pauseSubCatAtDepth[3];
extern int                  g_pauseSubRow[3];
extern OptUiState           g_optUi;
extern OptScrollState       g_mainOptScroll;
extern OptScrollState       g_pauseOptScroll;
extern std::atomic<int32_t> g_optWheelAccum;

inline bool IsOptCategoryScrollable(int cat) {
    return cat == OPT_CAT_CUSTOMIZE_THEME;
}

inline OptScrollState& GetOptScrollState(bool inPause) {
    return inPause ? g_pauseOptScroll : g_mainOptScroll;
}

inline uint32_t RgbToRgbaOpaque(uint32_t rgb) {
    return ((rgb & 0xff0000u) >> 16) | (rgb & 0x00ff00u) | ((rgb & 0x0000ffu) << 16) | 0xff000000u;
}

inline uint32_t LerpRgb(uint32_t rgbA, uint32_t rgbB, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    int r0 = static_cast<int>((rgbA >> 16) & 0xffu);
    int g0 = static_cast<int>((rgbA >> 8)  & 0xffu);
    int b0 = static_cast<int>(rgbA & 0xffu);
    int r1 = static_cast<int>((rgbB >> 16) & 0xffu);
    int g1 = static_cast<int>((rgbB >> 8)  & 0xffu);
    int b1 = static_cast<int>(rgbB & 0xffu);
    int r = static_cast<int>(std::lround(static_cast<float>(r0) + static_cast<float>(r1 - r0) * t));
    int g = static_cast<int>(std::lround(static_cast<float>(g0) + static_cast<float>(g1 - g0) * t));
    int b = static_cast<int>(std::lround(static_cast<float>(b0) + static_cast<float>(b1 - b0) * t));
    return (static_cast<uint32_t>(std::clamp(r, 0, 255)) << 16)
         | (static_cast<uint32_t>(std::clamp(g, 0, 255)) << 8)
         | static_cast<uint32_t>(std::clamp(b, 0, 255));
}

// Shared Options item/popup/slider helpers
float              GetEffectiveUiScaleForDisplay();
float              GetMinimapDisplayMultiplier(OptItem item);
uint8_t*           GetCustomThemeFieldPtr(OptItem item);
void               ApplyOptionScaleChange(int sfxId);
bool               GetHudOffsetSliderInfo(
    OptItem item, int32_t* outMin, int32_t* outMax, int32_t* outDispVal
);
int                GetOptTargetCategory(OptItem item);
bool               IsOptSubmenuItem(OptItem item);
int                GetOptParentCategory(int cat);
int                GetOptCategoryDepth(int cat);
int                GetOptParentRowForCategory(int cat, bool inPause);
int                GetOptItems(int cat, bool inPause, OptItem* outItems);
int                GetOptRowCount(int cat, bool inPause);
int __cdecl        GetPauseOptRowCount();
bool               IsOptItemAdjustable(OptItem item);
const EdgeWString* GetOptHeaderWstr(int cat, EdgeWString* tmp, bool* outFreeHeap);
const EdgeWString* GetOptLabelWstr(OptItem item, EdgeWString* tmp, bool* outFreeHeap);
OptCtrlKind        GetOptCtrlKind(OptItem item);
const EdgeWString* GetOptValueWstr(OptItem item, EdgeWString* tmp, bool* outFreeHeap);
void               CommitPendingUiScale();
void               SyncOptPopupMousePos();
void               CloseOptPopup();
void               EndSliderHold(bool commitSave);
void               ResetOptUiState(bool commitUiScale);
const EdgeWString* GetHudPosWstr(uint8_t pos);
bool               IsHudPosGridPopup(OptItem item);
void               StepHudPosGridPopup(int dCol, int dRow);
int                HitTestHudPosGridPopup(int mx, int my);
int                GetToggleState(OptItem item);
int                GetPopupChoiceCount(OptItem item);
int                GetPopupCurrentChoice(OptItem item);
int                GetPopupDefaultChoice(OptItem item);
const EdgeWString* GetPopupChoiceWstr(OptItem item, int idx, EdgeWString* tmp, bool* outFreeHeap);
void               OpenPopupForRow(OptItem item, int row, bool inPause);
void               ApplyPopupChoice(OptItem item, int idx, int sfxId);
void               StepPopupQuick(OptItem item, bool left, int sfxId);
float              GetSliderNormalized(OptItem item);
float              GetSliderDefaultNormalized(OptItem item);
bool               StepSlider(OptItem item, int stepDelta, int sfxId, bool save = true);
void               HandleSliderDirectionalPress(OptItem item, bool inPause, bool isLr, int dir);
double             GetSliderHoldRateNotchesPerSec(OptItem item, double heldSec);
void               SetSliderFromNormalized(OptItem item, float norm, bool isDrag);
void               ResetSliderToDefault(OptItem item, int sfxId);
void               ExecuteOptToggle(OptItem item, int sfxId);

constexpr int kHudGridCellToUiIdx[3][3] = {
    {0, 1, 2},
    {3, -1, 4},
    {5, 6, 7}
};

// Widgets, scrolling, rendering, input & preview queries (options_widgets.cpp)
void ComputeOptScrollMetrics(
    bool inPause, int cat, int nRows, int paneLeft, int topOriginY, int menuW, float scrollY, OptScrollMetrics* out
);
void EnsureOptRowVisible(bool inPause, int cat, int selRow);
void AdvanceOptScrollRenderY(OptScrollState& st, float maxScroll);
void DrawOptScrollbar(const OptScrollMetrics& m, int fadePct);
void DrawOptRowControlIndicator(
    OptItem item, int trackX, int rightBound, int trackY,
    uint32_t activeRgba, uint32_t dimRgba, uint32_t defMarkRgba
);
void DrawOptPopupOverlay(
    OptItem item, int rightBoundDraw, int rowTopY, int rowH,
    bool inPause, int scrollXForScreen, uint32_t hiBarRgb
);
void UpdateOptControlsPerFrame(bool inPause, int cat, int selRow, int valXScreen, int rightBoundScreen);
int HandleOptMouseHitTest(
    bool inPause, int cat, int& selRow, const int* pt,
    int nRows, const OptItem* items, const int* rowTops, int rowH,
    int minX, int maxX, int valXScreen, int rightBoundScreen,
    const OptScrollMetrics* scrollM = nullptr
);
void ComputeMainOptLayout(int nRows, int virtH, int* outStride, int* outBackTopRel, int* outRowH);

// Hooks helper (options_hooks.cpp)
int ComputePauseOptRowH(int yBase, int nRows);

} // namespace edgemod
