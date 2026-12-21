#pragma once

#include "core/engine_abi.h"
#include "graphics/graphics_api.h"
#include <cmath>
#include <windows.h>

namespace edgemod {

inline uint32_t RgbToRgbaOpaque(uint32_t rgb) {
    return ((rgb & 0xff0000u) >> 16) | (rgb & 0x00ff00u) | ((rgb & 0x0000ffu) << 16) | 0xff000000u;
}

// Scoped 2D UI scissor guard (respects active MatrixStack transform and supports nesting)
struct ScopedUiScissor {
    void* dev = nullptr;
    HRESULT(__stdcall* setRS)(void*, uint32_t, uint32_t) = nullptr;
    HRESULT(__stdcall* setScissor)(void*, const RECT*) = nullptr;
    bool hasOldScissor = false;
    RECT oldRect{};
    bool active = false;
    bool empty = false;

    ScopedUiScissor(int x, int y, int w, int h) {
        if (w <= 0 || h <= 0) {
            empty = true;
            return;
        }
        uint8_t* renderer = GetRenderer();
        uint8_t* mstack   = GetMatrixStack();
        dev = (renderer != nullptr) ? *reinterpret_cast<void**>(renderer + 0xcc) : nullptr;
        if (renderer == nullptr || mstack == nullptr || dev == nullptr) {
            return;
        }

        float scaleX = 1.0f, scaleY = 1.0f, transX = 0.0f, transY = 0.0f;
        const uint8_t* beginPtr = *reinterpret_cast<const uint8_t* const*>(mstack + 0x8);
        const uint8_t* endPtr   = *reinterpret_cast<const uint8_t* const*>(mstack + 0xc);
        if (beginPtr != nullptr && endPtr != nullptr && endPtr >= beginPtr + 0x40) {
            const float* topMat = reinterpret_cast<const float*>(endPtr - 0x40);
            scaleX = topMat[0];
            scaleY = topMat[5];
            transX = topMat[12];
            transY = topMat[13];
        }

        int32_t scrLeft   = static_cast<int32_t>(std::floor(static_cast<float>(x) * scaleX + transX));
        int32_t scrTop    = static_cast<int32_t>(std::floor(static_cast<float>(y) * scaleY - transY));
        int32_t scrRight  = static_cast<int32_t>(std::ceil(static_cast<float>(x + w) * scaleX + transX));
        int32_t scrBottom = static_cast<int32_t>(std::ceil(static_cast<float>(y + h) * scaleY - transY));
        if (scrRight <= scrLeft || scrBottom <= scrTop) {
            empty = true;
            return;
        }

        int32_t ltrb[4]{};
        int32_t drawW = 0, drawH = 0;
        VirtualRectToUiScissorLtrb(renderer, scrLeft, scrTop, scrRight - scrLeft, scrBottom - scrTop, ltrb, &drawW, &drawH);

        auto** vt = *reinterpret_cast<void***>(dev);
        setRS      = reinterpret_cast<HRESULT(__stdcall*)(void*, uint32_t, uint32_t)>(vt[0xe4 / 4]);
        auto getRS = reinterpret_cast<HRESULT(__stdcall*)(void*, uint32_t, DWORD*)>(vt[0xe8 / 4]);
        setScissor = reinterpret_cast<HRESULT(__stdcall*)(void*, const RECT*)>(vt[0x12c / 4]);
        auto getSc = reinterpret_cast<HRESULT(__stdcall*)(void*, RECT*)>(vt[0x130 / 4]);

        DWORD oldEn = 0;
        if (getRS(dev, 0xae, &oldEn) >= 0 && oldEn != 0 && getSc(dev, &oldRect) >= 0) {
            hasOldScissor = true;
        }

        RECT clipRect{ltrb[0], ltrb[1], ltrb[2], ltrb[3]};
        if (hasOldScissor) {
            if (oldRect.left   > clipRect.left)   clipRect.left   = oldRect.left;
            if (oldRect.top    > clipRect.top)    clipRect.top    = oldRect.top;
            if (oldRect.right  < clipRect.right)  clipRect.right  = oldRect.right;
            if (oldRect.bottom < clipRect.bottom) clipRect.bottom = oldRect.bottom;
        }
        if (clipRect.left >= clipRect.right || clipRect.top >= clipRect.bottom) {
            empty = true;
            return;
        }

        setScissor(dev, &clipRect);
        setRS(dev, 0xae, 1);
        active = true;
    }

    ~ScopedUiScissor() {
        if (!active || dev == nullptr) return;
        if (hasOldScissor) {
            setScissor(dev, &oldRect);
        } else {
            setRS(dev, 0xae, 0);
        }
    }
};

constexpr int kMenuWideW       = 0x170; // 368px (320 + 48 leftward expansion)
constexpr int kMenuTextLeftPad = 0x0c;  // 12px from strip edge (8px inside 2px rainbow border)
constexpr int kOptSepOffsetX   = 9;     // 1px vertical separator at valX - 9 (8px gap to value)
constexpr int kOptColGap       = 17;    // 8px label pad + 1px separator + 8px value pad

void DrawOptColSeparator(int valX, int rowTopY, int rowH, uint32_t bgRgb, uint32_t fgRgb, bool selected);

double GetMarqueeTimeSec();
int* __cdecl GetMenuBasePt_Impl(int* outPt);
void __stdcall DrawMenuStrip_Impl(int unusedArg);
void __cdecl DrawMenuRainbowBorder_Impl(int frame);
void __cdecl DrawShadedRainbowRectBorder(int frame, int x, int y, int w, int h, int thickness, int alpha);
bool __cdecl IsFrontEndOffWhiteMenuActive();
const uint8_t* __cdecl GetRenderingMenuSubmenu();
bool __cdecl IsScoresShowingPrisms();
void __cdecl TriggerScoresCardFlip(uint8_t* scoresMenu);
void __cdecl SyncScoresManualFlipMenu(const uint8_t* scoresMenu);

// Shared smoothing state & pause visual clock
extern float   g_uiAlpha;
extern uint8_t g_justTicked;
extern int32_t g_pauseSubSwipeX;
extern int32_t g_pauseSubSwipePrevX;
constexpr int32_t kPauseOpenReadyTick = 9;
int32_t __cdecl GetPauseContentShiftY();

float  __cdecl GetVisualWsFrame(const uint8_t* ws);
float  __cdecl GetVisualEntityTick(const uint8_t* ws, int32_t animTick);
double __cdecl GetPauseExtraTicks();
void   __cdecl ResetPauseVisualClock();
void   __cdecl UpdatePausedLevelVisuals(uint8_t* ws, float dt, bool wsFrozen);
void   __cdecl ResetPausedLevelVisualsState();

// Shared formatting & text helpers
void __cdecl FmtInt0to100Wstr(int val, EdgeWString* out);
void __cdecl FormatPrismRatioWstr(int32_t collected, int32_t total, wchar_t* wbuf, size_t cap, EdgeWString* out);
int  __cdecl MeasureTextWidth(const EdgeWString* ws, int scaleX, int extraX);
int  __cdecl DrawTextAutoFit(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int extraX, int extraY, int alignFlags, int maxWidth
);

// Shared layout constant (spacious vanilla stride for nested Options categories)
constexpr int kOptionsRowTextY(int row) {
    return 0x61 + 0x32 * row;
}

// Smooth UI rainbow/scroll/sprite helpers
uint32_t __cdecl GetSmoothMenuRainbow(int frame);
uint32_t __cdecl GetSmoothSlowMenuRainbow(int frame);
int32_t  __cdecl GetSmoothLevelSelectScrollY(const uint8_t* ls);
void     __cdecl DrawSmoothRainbowSprite(
    uint8_t** sprites, uint32_t ucnt, uint32_t idx, int w, int h, int x, int y, int alpha
);

// Menu hover state & helpers (menus/menu_hover.cpp)
uint32_t __cdecl ApplyMenuSlotRainbowStyle(uint32_t rainbowRgb);
bool     __cdecl IsCurrentMenuSlotVisible();
int32_t  __cdecl GetLevelSelectHoveredTile();
bool     __cdecl IsMenuInputKeyboardMode();
void     __cdecl SetMenuInputKeyboardMode(bool isKeyboard);
int32_t  __cdecl GetCurrentMenuRenderFrame();
bool     __cdecl IsMenuRenderInteractive();

// OptionsMenu / PauseMenu P1 layout & control queries
int      __cdecl GetActiveOptionsCategory(bool inPause);
int      __cdecl HitTestOptionsSlot(bool inPause, int mx, int my);
bool     __cdecl IsOptionsPopupOpen(bool inPause);
bool     __cdecl IsOptionsSliderDragging(bool inPause);
bool     __cdecl IsOptionsScrollbarDragging(bool inPause);
bool     __cdecl IsOptionsMenuReadyForHover(const uint8_t* menuObj, bool inPause);
void     __cdecl OnOptionsMouseWheel(int32_t wheelDelta);
uint32_t __cdecl GetOptionsScrollRevision(bool inPause);

// Row-anchored Options tooltip overlay (menus/options/options_tooltips.cpp)
void     __cdecl UpdateOptionsTooltipForState(uint32_t expectedState);
bool     __cdecl GetActiveOptionsTooltipRect(
    uint32_t expectedState, float* outX, float* outY, float* outW, float* outH
);
void     __cdecl RenderOptionsTooltipOverlay(uint8_t* renderer, uint32_t expectedState);

// Android-style level category button cards (menus/category_buttons.cpp)
struct MenuRowRect {
    int  x;
    int  y;
    int  w;
    int  h;
    bool isCard;
};
MenuRowRect __cdecl GetModeSelectRowRect(int row, int bx, int by, int panelH, int menuW);
MenuRowRect __cdecl GetScoresSelectRowRect(int row, int bx, int by, int panelH, int menuW);
int32_t     __cdecl GetModeSelectRowCount();
int32_t     __cdecl GetScoresSelectRowCount();
int32_t     __cdecl GetEffectiveLastPlayedType();
int32_t     __cdecl GetSmoothSubmenuFadePct(const uint8_t* sub, int32_t mode);
void        __cdecl GetSmoothSubmenuCounters(const uint8_t* sub, float* outSm4, float* outSm8);
bool        __cdecl IsMenuRenderForceWhite();
void        __cdecl OnCategoryButtonsMouseWheel(int32_t wheelDelta);
bool        __cdecl IsCategoryButtonsScrollbarDragging(uint32_t vtbl);
bool        __cdecl IsModeSelectRowVisible(const uint8_t* menu, int row);
bool        __cdecl DrawHoveredCategoryMenuBorder(const uint8_t* menu, uint32_t vtbl, int sel, int frame);
uint32_t    __cdecl GetCategoryButtonsScrollRevision(uint32_t vtbl);
int32_t     __cdecl HitTestCategoryMenuSlot(const uint8_t* menu, uint32_t vtbl, int mx, int my);

} // namespace edgemod
