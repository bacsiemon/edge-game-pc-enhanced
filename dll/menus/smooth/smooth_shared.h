#pragma once

#include "config/mod_state.h"
#include <cmath>

namespace edgemod {

// State defined in menus/smooth/smooth_core.cpp and shared across smooth_* modules
struct MsModelTracker {
    uint8_t* animNode;
    float    prevAnim;
    float    tgtAnim;
    uint8_t* nodeTimer;
    float    prevNodeT;
    float    tgtNodeT;
};

extern float          g_uiAlpha;
extern uint8_t        g_justTicked;
extern uint8_t*       g_subPtr;
extern int32_t        g_subPrev4;
extern int32_t        g_subPrev8;
extern int32_t        g_subPrev4c;
extern int32_t        g_endPrev3c;
extern int32_t        g_endPrev40;
extern int32_t        g_msPrevC;
extern MsModelTracker g_mmTrackers[4];
extern uint8_t*       g_wsPtr;
extern int32_t        g_wsPrev2108;
extern int32_t        g_wsTgt2108;
extern uint32_t       g_wsPrevTst2b;
extern int32_t        g_wsPrevTst34;
extern int32_t        g_wsPrevTstX;
extern int32_t        g_wsPrevTstY;
extern uint32_t       g_rbTmp;

// Extended smoothing state defined in menus/smooth/smooth_menus.cpp
extern uint8_t* g_extSubPtr;
extern float    g_extEffA;
extern float    g_extEffB;
extern uint8_t* g_extWsPtr;
extern uint8_t  g_wsPrevEc[2];
extern int32_t  g_wsPrevEt[2];
extern int32_t  g_wsPrevEr[2];
extern int32_t  g_wsPrevX[2];
extern int32_t  g_wsPrevY[2];
extern int32_t  g_wsPrevElapsed;
extern int32_t  g_wsPrevTotalEdge;
extern int32_t  g_wsPrevBuffTicks;

// Helpers defined in menus/smooth/smooth_core.cpp
void     __cdecl GetActiveSub(uint8_t* sm, uint8_t** outSub, uint32_t* outVtable);
float    __cdecl SmoothCounterPair(int32_t cur, int32_t prev, bool isOut);
int32_t  __cdecl ClampPct0_100(float val);
int32_t  __cdecl DivPct8(float val);
int32_t  __cdecl DivPct4M4(float val);
int32_t  __cdecl CalcSubFadePct(const uint8_t* sub, int32_t mode);
float    __cdecl GetSmoothWsFrame(const uint8_t* ws);
uint32_t __cdecl CalcSmoothRainbow(float frame, float ticksPerColor);
uint32_t __cdecl GetSmoothMenuRainbow(int32_t frame);
uint32_t __cdecl GetSmoothSlowMenuRainbow(int32_t frame);
uint32_t __cdecl GetSmoothSlotRainbow(int32_t frame);
int32_t  __cdecl CalcLevelLoadNameFadePct(const uint8_t* menu);
// Push/pop 2D MatrixStack translation (in mode 1, +tx moves right, +ty moves UP / -ty moves DOWN).
void     __cdecl PushUiMatrixTranslate(uint8_t* mstack, float tx, float ty, uint32_t* outSavedMode);
void     __cdecl PopUiMatrixTranslate(uint8_t* mstack, uint32_t savedMode);

struct ScopedUiMatrixTranslate {
    uint8_t* mstack = nullptr;
    uint32_t savedMode = 0;

    ScopedUiMatrixTranslate(float tx, float ty) {
        if (std::fabs(tx) > 0.0005f || std::fabs(ty) > 0.0005f) {
            uint8_t* ms = GetMatrixStack();
            if (ms != nullptr) {
                PushUiMatrixTranslate(ms, tx, ty, &savedMode);
                mstack = ms;
            }
        }
    }

    ~ScopedUiMatrixTranslate() {
        if (mstack != nullptr) {
            PopUiMatrixTranslate(mstack, savedMode);
        }
    }

    ScopedUiMatrixTranslate(const ScopedUiMatrixTranslate&) = delete;
    ScopedUiMatrixTranslate& operator=(const ScopedUiMatrixTranslate&) = delete;
};

// Hooks called from smooth_core into smooth_menus
void __cdecl OnSavePrev_Ext();
void __cdecl OnInterpolate_Ext(uint8_t* sm);

// Helpers defined in smooth_menus called from smooth_core / smooth_debrief / time format
void    __cdecl SetSepGlyph();
int32_t __cdecl CalcSubExitOverlayAlpha_Impl(const uint8_t* sub);

} // namespace edgemod
