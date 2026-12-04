#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

uint8_t* g_extSubPtr       = nullptr;
float    g_extEffA         = 0.0f;
float    g_extEffB         = 0.0f;
uint8_t* g_extWsPtr        = nullptr;
uint8_t  g_wsPrevEc[2]     = {0, 0};
int32_t  g_wsPrevEt[2]     = {0, 0};
int32_t  g_wsPrevEr[2]     = {0, 0};
int32_t  g_wsPrevX[2]      = {0, 0};
int32_t  g_wsPrevY[2]      = {0, 0};
int32_t  g_wsPrevElapsed   = 0;
int32_t  g_wsPrevTotalEdge = 0;
int32_t  g_wsPrevBuffTicks = 0;

} // namespace edgemod

namespace {

using namespace edgemod;

int32_t  g_extPrevA    = 0;
int32_t  g_extLastA    = 0;
int32_t  g_extPrevB    = 0;
int32_t  g_extLastB    = 0;
uint8_t  g_lsFlashPrev[256]{};
const uint8_t* g_creditsActiveObj = nullptr;
float    g_creditsSubFracY = 0.0f;

static void SnapSubState(uint8_t* sub, uint32_t vt) {
    g_extSubPtr = sub;
    if (vt == 0x58d2fc /* InstructionsMenu */) {
        g_extPrevA = *reinterpret_cast<int32_t*>(sub + 0x28);
        g_extPrevB = *reinterpret_cast<int32_t*>(sub + 0x34);
    } else if (vt == 0x58d118 /* ScoresMenu */) {
        g_extPrevA = *reinterpret_cast<int32_t*>(sub + 0x6c);
        g_extPrevB = *reinterpret_cast<int32_t*>(sub + 0x74);
    } else if (vt == 0x58d51c /* LevelSelectMenu */) {
        g_extPrevA = *reinterpret_cast<int32_t*>(sub + 0x58);
        g_extPrevB = *reinterpret_cast<int32_t*>(sub + 0x28);
        uint8_t* flashArr = *reinterpret_cast<uint8_t**>(sub + 0x2c);
        if (flashArr != nullptr) {
            uint32_t cnt = *reinterpret_cast<uint32_t*>(sub + 0x18);
            if (cnt > 256) cnt = 256;
            for (uint32_t i = 0; i < cnt; ++i) {
                g_lsFlashPrev[i] = static_cast<uint8_t>(reinterpret_cast<uint32_t*>(flashArr)[i]);
            }
        }
    } else if (vt == 0x58ce58 /* DebriefMenu */) {
        g_extPrevA = *reinterpret_cast<int32_t*>(sub + 0x44);
    } else if (vt == 0x58cc18 /* ConfirmExitGameMenu */) {
        g_extPrevA = *reinterpret_cast<int32_t*>(sub + 0x18);
    }
}

static void ExtUpdPair(int slot, int32_t cur, bool snapDec, bool snapJump2) {
    int32_t& prev = (slot == 0) ? g_extPrevA : g_extPrevB;
    int32_t& last = (slot == 0) ? g_extLastA : g_extLastB;
    float&   eff  = (slot == 0) ? g_extEffA  : g_extEffB;

    if (g_justTicked) {
        last = cur;
        bool doSnap = false;
        if (snapDec && cur < prev) doSnap = true;
        if (!doSnap && snapJump2) {
            int32_t d = cur - prev;
            if (d > 2 || d < -2) doSnap = true;
        }
        if (doSnap) prev = cur;
    } else if (cur != last) {
        last = cur;
        prev = cur;
    }
    eff = static_cast<float>(prev) + static_cast<float>(cur - prev) * g_uiAlpha;
}


} // namespace

namespace edgemod {

void __cdecl OnSavePrev_Ext() {
    if (g_subPtr != nullptr) {
        SnapSubState(g_subPtr, *reinterpret_cast<uint32_t*>(g_subPtr));
    }
    if (g_wsPtr != nullptr) {
        g_extWsPtr = g_wsPtr;
        g_wsPrevEc[0] = g_wsPtr[0x6c];
        g_wsPrevEc[1] = g_wsPtr[0x6d];
        g_wsPrevEt[0] = *reinterpret_cast<int32_t*>(g_wsPtr + 0x78);
        g_wsPrevEt[1] = *reinterpret_cast<int32_t*>(g_wsPtr + 0x7c);
        g_wsPrevEr[0] = *reinterpret_cast<int32_t*>(g_wsPtr + 0x80);
        g_wsPrevEr[1] = *reinterpret_cast<int32_t*>(g_wsPtr + 0x84);
        g_wsPrevX[0]  = *reinterpret_cast<int32_t*>(g_wsPtr + 0x2148);
        g_wsPrevY[0]  = *reinterpret_cast<int32_t*>(g_wsPtr + 0x214c);
        g_wsPrevX[1]  = *reinterpret_cast<int32_t*>(g_wsPtr + 0x2150);
        g_wsPrevY[1]  = *reinterpret_cast<int32_t*>(g_wsPtr + 0x2154);
        g_wsPrevElapsed = *reinterpret_cast<int32_t*>(g_wsPtr + 0x10c);
        int32_t commEdge = *reinterpret_cast<int32_t*>(g_wsPtr + 0x108);
        int32_t actEdge  = (g_wsPtr[0x6c] != 0) ? *reinterpret_cast<int32_t*>(g_wsPtr + 0x78) : 0;
        g_wsPrevTotalEdge = commEdge + actEdge;
        uint8_t* cube = *reinterpret_cast<uint8_t* const*>(g_wsPtr + 0x34);
        if (cube != nullptr) {
            g_wsPrevBuffTicks = *reinterpret_cast<const int32_t*>(cube + 0x168);
        } else {
            g_wsPrevBuffTicks = 0;
        }
    }
}

void __cdecl OnInterpolate_Ext(uint8_t* sm) {
    uint8_t* sub = nullptr;
    uint32_t vt  = 0;
    GetActiveSub(sm, &sub, &vt);
    if (sub == nullptr) return;
    if (g_extSubPtr != sub) SnapSubState(sub, vt);

    if (vt == 0x58d2fc) {
        ExtUpdPair(0, *reinterpret_cast<int32_t*>(sub + 0x28), false, false);
        ExtUpdPair(1, *reinterpret_cast<int32_t*>(sub + 0x34), true, false);
    } else if (vt == 0x58d118) {
        ExtUpdPair(0, *reinterpret_cast<int32_t*>(sub + 0x6c), false, false);
        ExtUpdPair(1, *reinterpret_cast<int32_t*>(sub + 0x74), false, true);
    } else if (vt == 0x58d51c) {
        ExtUpdPair(0, *reinterpret_cast<int32_t*>(sub + 0x58), false, false);
        ExtUpdPair(1, *reinterpret_cast<int32_t*>(sub + 0x28), true, false);
    } else if (vt == 0x58ce58) {
        ExtUpdPair(0, *reinterpret_cast<int32_t*>(sub + 0x44), false, false);
    } else if (vt == 0x58cc18) {
        ExtUpdPair(0, *reinterpret_cast<int32_t*>(sub + 0x18), false, false);
    }
}

void __cdecl SetSepGlyph() {
    uint32_t* glyphs = reinterpret_cast<uint32_t*>(0x5f3b88);
    if (g_timeFmt != 0) {
        glyphs[0] = 0x01010400;
        glyphs[1] = 0;
        glyphs[2] = 0;
    } else {
        glyphs[0] = 0x06010000;
        glyphs[1] = 0x05010001;
        glyphs[2] = 0x04010002;
    }
}

} // namespace edgemod

namespace {

// ------------------------------------------------------------------
// 1. ScoresMenu, CreditsMenu, InstructionsMenu, LevelSelect, Exit overlays, ConfirmExitGame
// ------------------------------------------------------------------
static bool IsPointInScoresFlipBtn(int mx, int my) {
    int basePt[2] = {0, 0};
    GetMenuBasePt_Impl(basePt);
    const int bx = basePt[0];
    const int by = basePt[1];
    const int panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
    // Exact symmetric mirror of back button's padded hitbox ([bx + 0x0b, +0x70) x [by + panelH - 0x3f, +0x39))
    const int left = bx + 0xf5;
    const int top  = by + panelH - 0x3f;
    return mx >= left && mx < left + 0x70 && my >= top && my < top + 0x39;
}

static void __fastcall ScoresUpdateWrap_Impl(uint8_t* scoresMenu, void*, float dt) {
    if (scoresMenu != nullptr) {
        SyncScoresManualFlipMenu(scoresMenu);
        const int32_t enterFrames = *reinterpret_cast<const int32_t*>(scoresMenu + 0x4);
        const int32_t exitTimer   = *reinterpret_cast<const int32_t*>(scoresMenu + 0x8);
        uint8_t* sm = GetScreenMgr();
        if (sm != nullptr && enterFrames >= 8 && exitTimer < 0 && sm[0xc5] != 0) {
            TriggerScoresCardFlip(scoresMenu);
        }
    }
    reinterpret_cast<void(__thiscall*)(void*, float)>(0x4af0a0)(scoresMenu, dt);
}

static void __fastcall ScoresTouchDownWrap_Impl(uint8_t* scoresMenu, void*, const int32_t* pt) {
    if (scoresMenu != nullptr && pt != nullptr && IsPointInScoresFlipBtn(pt[0], pt[1])) {
        *reinterpret_cast<int32_t*>(scoresMenu + 0x10) = 2;
        return;
    }
    reinterpret_cast<void(__thiscall*)(void*, const int32_t*)>(0x4af1d0)(scoresMenu, pt);
}

static void __fastcall ScoresTouchMoveWrap_Impl(uint8_t* scoresMenu, void*, const int32_t* pt) {
    if (scoresMenu != nullptr && pt != nullptr && IsPointInScoresFlipBtn(pt[0], pt[1])) {
        *reinterpret_cast<int32_t*>(scoresMenu + 0x10) = 2;
        return;
    }
    reinterpret_cast<void(__thiscall*)(void*, const int32_t*)>(0x4af2f0)(scoresMenu, pt);
}

static void __fastcall ScoresTouchUpWrap_Impl(uint8_t* scoresMenu, void*, const int32_t* pt) {
    if (scoresMenu != nullptr && pt != nullptr && IsPointInScoresFlipBtn(pt[0], pt[1])) {
        *reinterpret_cast<int32_t*>(scoresMenu + 0x10) = 0;
        TriggerScoresCardFlip(scoresMenu);
        return;
    }
    reinterpret_cast<void(__thiscall*)(void*, const int32_t*)>(0x4af410)(scoresMenu, pt);
}

static void __fastcall ScoresRenderWrap_Impl(uint8_t* scoresMenu, void*, uint32_t arg1) {
    if (scoresMenu != nullptr) {
        SyncScoresManualFlipMenu(scoresMenu);
    }
    int32_t saved6c = *reinterpret_cast<int32_t*>(scoresMenu + 0x6c);
    if (g_extSubPtr == scoresMenu) {
        *reinterpret_cast<int32_t*>(scoresMenu + 0x6c) = static_cast<int32_t>(std::lrint(g_extEffA));
    }
    reinterpret_cast<void(__thiscall*)(void*, uint32_t)>(0x4af660)(scoresMenu, arg1);
    *reinterpret_cast<int32_t*>(scoresMenu + 0x6c) = saved6c;
}

static void __fastcall CreditsRenderWrap_Impl(uint8_t* cm, void*, uint32_t arg1) {
    g_creditsActiveObj = cm;
    g_creditsSubFracY = 0.0f;
    float saved4c = *reinterpret_cast<float*>(cm + 0x4c);
    if (cm[0x48] != 0 && cm[0x49] == 0 && *reinterpret_cast<int32_t*>(cm + 0x4) >= 5) {
        float speed = *reinterpret_cast<float*>(cm + 0x50);
        float eff = saved4c + speed * g_uiAlpha;
        if (speed < 0.0f) {
            float minY = *reinterpret_cast<const float*>(0x58b9c8);
            if (eff < minY) eff = minY;
        }
        *reinterpret_cast<float*>(cm + 0x4c) = eff;
        g_creditsSubFracY = eff - static_cast<float>(static_cast<int32_t>(eff));
    }
    reinterpret_cast<void(__thiscall*)(void*, uint32_t)>(0x4a1a70)(cm, arg1);
    if (cm[0x48] == 0) {
        // White completion screen ("well done!") skips 0x4960c0 in vanilla; draw the matching 2px rainbow border.
        DrawMenuRainbowBorder_Impl(static_cast<int>(arg1));
    }
    *reinterpret_cast<float*>(cm + 0x4c) = saved4c;
    g_creditsSubFracY = 0.0f;
    g_creditsActiveObj = nullptr;
}

static int32_t __cdecl CreditsIntroFadePct_Impl(const uint8_t* cm) {
    float sp = *reinterpret_cast<const float*>(cm + 0x4c);
    if (sp >= 8.0f) return -1;
    return ClampPct0_100(sp * 12.5f);
}

static void __declspec(naked) hk_creditsIntroFade() {
    __asm {
        push ebx
        call CreditsIntroFadePct_Impl
        add esp, 4
        test eax, eax
        jl cif_done
        mov edx, 0x4a1ac4
        jmp edx
    cif_done:
        mov cl, BYTE PTR [ebx + 0x18]
        mov edx, 0x4a1b1d
        jmp edx
    }
}

static int __cdecl CreditsDrawText_Impl(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int shadowFlag, int a7, int alignFlags
) {
    ScopedUiMatrixTranslate matGuard(0.0f, g_creditsSubFracY);
    return Game_DrawText(ws, x, y, scaleX, scaleY, shadowFlag, a7, alignFlags);
}

static int __cdecl CreditsDrawGameOver_Impl(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int shadowFlag, int a7, int alignFlags
) {
    if (g_creditsActiveObj != nullptr && g_creditsActiveObj[0x49] == 0) {
        return CreditsDrawText_Impl(ws, x, y, scaleX, scaleY, shadowFlag, a7, alignFlags);
    }
    return Game_DrawText(ws, x, y, scaleX, scaleY, shadowFlag, a7, alignFlags);
}

static uint32_t __cdecl CreditsHalfSpeedRb_Impl(int32_t frame, int32_t idx) {
    float f = (static_cast<float>(frame) + g_uiAlpha) * 0.5f + static_cast<float>(idx);
    return CalcSmoothRainbow(f, 1.0f);
}

static void __declspec(naked) hk_creditsHdrRb() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x40]
        lea ecx, [eax + 1]
        mov DWORD PTR [ebp - 0x40], ecx
        push eax
        push DWORD PTR [ebp - 0x58]
        call CreditsHalfSpeedRb_Impl
        add esp, 8
        mov edx, eax
        mov eax, DWORD PTR [ebp - 0x4c]
        mov ecx, 0x4a1c45
        jmp ecx
    }
}

static void __declspec(naked) hk_creditsEndRb() {
    __asm {
        push DWORD PTR [ebp - 0x40]
        push DWORD PTR [ebp - 0x58]
        call CreditsHalfSpeedRb_Impl
        add esp, 8
        mov edx, eax
        mov BYTE PTR [ebp - 0x3d], 0xff
        mov ecx, 0x4a1d04
        jmp ecx
    }
}

static void __declspec(naked) hk_creditsCompRb() {
    __asm {
        push ecx
        push edi
        call GetSmoothMenuRainbow
        add esp, 4
        pop ecx
        mov edx, 0x4a1e0b
        jmp edx
    }
}

struct ScoresManualFlipState {
    const uint8_t* menuObj    = nullptr;
    int32_t        lastEnter  = 999;
    bool           showPrisms = false; // false = scores/times, true = prisms
    bool           animating  = false;
    double         startSec   = 0.0;
    int32_t        anchorRow  = 0;
};

static ScoresManualFlipState g_scoresFlip{};

static void __cdecl ScoresCardFlip_Impl(uint8_t* sm, int32_t cardIdx, uint8_t* outBack, int32_t* outScale70, int32_t* outScaleTxt) {
    (void)sm;
    int32_t scale = 4096;
    if (!g_scoresFlip.animating) {
        *outBack = g_scoresFlip.showPrisms ? 1 : 0;
    } else {
        constexpr double kHalfDurTicks = 5.5;  // ~0.37s total flip per card at 30 Hz equivalent
        constexpr double kStaggerTicks = 0.75; // crisp diagonal cascade across visible cards
        const int relIdx = std::clamp(cardIdx - g_scoresFlip.anchorRow * 3, 0, 14);
        const double elapsedTicks = (GetMarqueeTimeSec() - g_scoresFlip.startSec) * 30.0;
        const double localT = elapsedTicks - static_cast<double>(relIdx) * kStaggerTicks;
        if (localT <= 0.0) {
            *outBack = g_scoresFlip.showPrisms ? 0 : 1;
            scale = 4096;
        } else if (localT < kHalfDurTicks) {
            *outBack = g_scoresFlip.showPrisms ? 0 : 1;
            const double u = 1.0 - localT / kHalfDurTicks;
            scale = static_cast<int32_t>(std::lrint(std::clamp(u, 0.0, 1.0) * 4096.0));
        } else if (localT < 2.0 * kHalfDurTicks) {
            *outBack = g_scoresFlip.showPrisms ? 1 : 0;
            const double u = (localT - kHalfDurTicks) / kHalfDurTicks;
            scale = static_cast<int32_t>(std::lrint(std::clamp(u, 0.0, 1.0) * 4096.0));
        } else {
            *outBack = g_scoresFlip.showPrisms ? 1 : 0;
            scale = 4096;
        }
        if (elapsedTicks > 14.0 * kStaggerTicks + 2.0 * kHalfDurTicks + 1.0) {
            g_scoresFlip.animating = false;
        }
    }
    *outScale70 = (scale >= 0x3e8) ? scale : 0;
    *outScaleTxt = (scale >= 0x100) ? scale : 0x100;
}

static void __declspec(naked) hk_scoresCardFlip() {
    __asm {
        sub esp, 4
        push esp
        lea eax, [ebp - 0x70]
        push eax
        lea eax, [ebp - 0x91]
        push eax
        push DWORD PTR [ebp - 0x50]
        push DWORD PTR [ebp - 0x5c]
        call ScoresCardFlip_Impl
        add esp, 20
        pop ebx
        mov eax, 0x4afe40
        jmp eax
    }
}

static void __declspec(naked) hk_scoresDotRainbow() {
    __asm {
        mov eax, DWORD PTR [ebp - 0xa4]
        sub eax, ecx
        sub eax, DWORD PTR [ebp - 0x50]
        push eax
        call GetSmoothMenuRainbow
        add esp, 4
        bswap eax
        shr eax, 8
        or eax, 0xff000000
        mov DWORD PTR [ebp - 0xb4], eax
        mov DWORD PTR [ebp - 0x88], eax
        mov edx, DWORD PTR [ebp - 0x9c]
        mov eax, 0x4b0ab5
        jmp eax
    }
}

static void __declspec(naked) hk_instrSubScrollY() {
    __asm {
        mov edx, DWORD PTR [ebp - 0x44]
        cmp g_extSubPtr, edx
        jne iss_raw
        cvtss2si edx, g_extEffA
        sub edi, edx
        ret
    iss_raw:
        sub edi, DWORD PTR [edx + 0x28]
        ret
    }
}

static void __declspec(naked) hk_instrSRainbow() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x70]
        inc eax
        push ecx
        push eax
        call GetSmoothMenuRainbow
        add esp, 4
        pop ecx
        mov edx, eax
        ret
    }
}

static void __declspec(naked) hk_drawBtnRainbow() {
    __asm {
        sub esp, 8
        movss DWORD PTR [esp], xmm0
        movss DWORD PTR [esp + 4], xmm1
        push eax
        push edx
        push DWORD PTR [ebp + 0x18]
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ecx, eax
        pop edx
        pop eax
        movss xmm0, DWORD PTR [esp]
        movss xmm1, DWORD PTR [esp + 4]
        add esp, 8
        ret
    }
}

// ScoresSelectMenu rainbow hooks
static void __declspec(naked) hk_rb_4b1c71() {
    __asm {
        push edi
        call GetSmoothSlotRainbow
        add esp, 4
        mov edi, OFFSET g_rbTmp
        mov ecx, 0x4b1c8e
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b1d5a() {
    __asm {
        push edi
        call GetSmoothSlotRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4b1d70
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b1dfd() {
    __asm {
        push edi
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, 0x4b1e13
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b1f6a() {
    __asm {
        push edi
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, 0x4b1f80
        jmp ecx
    }
}

// LevelSelectMenu hooks
static int32_t __cdecl GetLsThumbY(const uint8_t* ls) {
    if (g_extSubPtr == ls) return static_cast<int32_t>(std::lrint(g_extEffA));
    return *reinterpret_cast<const int32_t*>(ls + 0x58);
}
static void __declspec(naked) hk_lsThumbEdx() {
    __asm {
        push eax
        push ecx
        push edi
        call GetLsThumbY
        add esp, 4
        pop ecx
        mov edx, eax
        pop eax
        lea ecx, [ebp - 0x40]
        ret
    }
}
static void __declspec(naked) hk_lsThumbEcx() {
    __asm {
        push edx
        push edi
        call GetLsThumbY
        add esp, 4
        pop edx
        mov ecx, eax
        sar edx, 5
        ret
    }
}

static int32_t __cdecl LsTileFlashPct_Impl(const uint8_t* ls, int32_t curTimer, uint32_t tileIdx, int32_t* outPct) {
    if (*reinterpret_cast<const int32_t*>(ls + 0x8) >= 0) return 0;
    float eff = static_cast<float>(curTimer);
    if (g_extSubPtr == ls && tileIdx < 256) {
        int32_t prev = g_lsFlashPrev[tileIdx];
        if (curTimer <= prev) {
            eff = static_cast<float>(prev) + static_cast<float>(curTimer - prev) * g_uiAlpha;
        }
    }
    if (eff <= 0.0f) return 0;
    int32_t pct = ClampPct0_100((eff * 100.0f) / 15.0f);
    if (pct <= 0) return 0;
    *outPct = pct;
    return 1;
}
static void __declspec(naked) hk_lsTileFlashPct() {
    __asm {
        sub esp, 4
        push esp
        push ebx
        push eax
        push edi
        call LsTileFlashPct_Impl
        add esp, 16
        pop ecx
        test eax, eax
        je ltf_skip
        mov edx, 0x4b81c5
        jmp edx
    ltf_skip:
        mov edx, 0x4b8205
        jmp edx
    }
}

static void __cdecl RenderLsTileBadgeDots_Impl(
    const uint8_t* ls,
    uint32_t tileIdx,
    int32_t frame,
    int32_t fadePct,
    int32_t tileX,
    int32_t tileY
) {
    if (ls == nullptr) return;
    int32_t count = *reinterpret_cast<const int32_t*>(ls + 0x18);
    if (tileIdx >= static_cast<uint32_t>(count)) return;
    const uint8_t* tileFlags = *reinterpret_cast<const uint8_t* const*>(ls + 0x4c);
    if (tileFlags == nullptr) return;

    int32_t dotCount = static_cast<int32_t>(tileFlags[tileIdx * 2 + 1]);
    if (dotCount <= 0) return;
    if (dotCount > 3) dotCount = 3;

    // Vanilla dot 0 is 4x4 at (tileX + 3, tileY + 3).
    // Dots sit at left (+3), center (+15), and right (+27) with an 8px gap (12px pitch),
    // fitting symmetrically inside the 30x30 inner square [tileX+2..tileX+32) with 1px side margins.
    // Group is horizontally centered in the 30px inner square (1/2/3 dots -> x = 15 / 12 / 9).
    const int32_t kDotPitch = 6; // 4px dot + 2px gap
    const int32_t groupX = 2 + (30 - (4 + (dotCount - 1) * kDotPitch)) / 2;
    for (int32_t i = 0; i < dotCount; ++i) {
        float f = (static_cast<float>(frame) + g_uiAlpha) / 3.0f
                - static_cast<float>(tileIdx >> 1)
                - static_cast<float>(i)
                + 130.0f;
        uint32_t rawRgb = CalcSmoothRainbow(f, 1.0f);
        uint32_t fadedRgb = Game_ColorLerp(0xffffffu, rawRgb, fadePct);
        uint8_t rgba[4] = {
            static_cast<uint8_t>((fadedRgb >> 16) & 0xffu),
            static_cast<uint8_t>((fadedRgb >> 8) & 0xffu),
            static_cast<uint8_t>(fadedRgb & 0xffu),
            0xffu
        };
        Game_DrawQuad(tileX + groupX + i * kDotPitch, tileY + 3, 4, 4, rgba);
    }
}

static void __declspec(naked) hk_lsTileBadgeRainbow() {
    __asm {
        push DWORD PTR [ebp - 0x60] // tileY
        push DWORD PTR [ebp - 0x44] // tileX
        push esi                    // fadePct
        push DWORD PTR [ebp - 0x54] // frame
        push ebx                    // tileIdx
        push edi                    // ls
        call RenderLsTileBadgeDots_Impl
        add esp, 24
        mov eax, 0x4b82d9
        jmp eax
    }
}

static float GetLsEff28(const uint8_t* ls) {
    float v = (g_extSubPtr == ls) ? g_extEffB : static_cast<float>(*reinterpret_cast<const int32_t*>(ls + 0x28));
    return v > 0.0f ? v : 0.0f;
}

static int32_t __cdecl LsInfoCardPct7_Impl(const uint8_t* ls, int32_t fallbackPct) {
    if (*reinterpret_cast<const int32_t*>(ls + 0x8) >= 0) return fallbackPct;
    return ClampPct0_100(GetLsEff28(ls) * (100.0f / 7.0f));
}
static void __declspec(naked) hk_lsInfoCardPct7() {
    __asm {
        push esi
        push edi
        call LsInfoCardPct7_Impl
        add esp, 8
        mov ebx, eax
        mov eax, 0x4b8566
        jmp eax
    }
}

static int32_t __cdecl LsInfoCardSlideX_Impl(const uint8_t* ls) {
    float t = GetLsEff28(ls) / 5.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return static_cast<int32_t>(std::lrint(t * 321.0f - 50.0f));
}
static void __declspec(naked) hk_lsInfoCardSlideX() {
    __asm {
        push edi
        call LsInfoCardSlideX_Impl
        add esp, 4
        mov DWORD PTR [ebp - 0x58], eax
        add esp, 0x20
        push 0xffffff
        push ebx
        mov edx, DWORD PTR [ebp - 0x48]
        add edx, 0x2d
        mov ecx, 0x4b868c
        jmp ecx
    }
}

static void __declspec(naked) hk_rb_4b86fc() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x54]
        sub eax, ecx
        push eax
        call GetSmoothMenuRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4b8711
        jmp ecx
    }
}

static void __declspec(naked) hk_rb_4b6c3e() {
    __asm {
        push ebx
        call GetSmoothMenuRainbow
        add esp, 4
        mov ecx, 0x4b6c54
        jmp ecx
    }
}

} // namespace

namespace edgemod {

int32_t __cdecl CalcSubExitOverlayAlpha_Impl(const uint8_t* sub) {
    int32_t cur8 = *reinterpret_cast<const int32_t*>(sub + 0x8);
    int32_t prev8 = (g_subPtr == sub) ? g_subPrev8 : cur8;
    float a = 255.0f - SmoothCounterPair(cur8, prev8, true) * 31.875f;
    if (a < 0.0f) a = 0.0f;
    if (a > 255.0f) a = 255.0f;
    return static_cast<int32_t>(std::lrint(a));
}

} // namespace edgemod

namespace {

#define DEFINE_SUB_EXIT_OVERLAY_HOOK(Name, ResumeImm) \
    static void __declspec(naked) Name() { \
        __asm { push edi } \
        __asm { call CalcSubExitOverlayAlpha_Impl } \
        __asm { add esp, 4 } \
        __asm { mov ecx, eax } \
        __asm { mov eax, ResumeImm } \
        __asm { jmp eax } \
    }

DEFINE_SUB_EXIT_OVERLAY_HOOK(hk_subExitOv_4b9689, 0x4b96a5)
DEFINE_SUB_EXIT_OVERLAY_HOOK(hk_subExitOv_4b896b, 0x4b8987)

// ConfirmExitGameMenu
static int32_t __cdecl CegBoxHeight_Impl(const uint8_t* ceg) {
    int32_t cur8 = *reinterpret_cast<const int32_t*>(ceg + 0x8);
    float sm = 0.0f;
    if (cur8 >= 0) {
        int32_t prev8 = (g_subPtr == ceg) ? g_subPrev8 : cur8;
        sm = SmoothCounterPair(cur8, prev8, true);
        if (sm >= 4.0f) return 0x7e;
    } else {
        int32_t cur4 = *reinterpret_cast<const int32_t*>(ceg + 0x4);
        int32_t prev4 = (g_subPtr == ceg) ? g_subPrev4 : cur4;
        if (cur4 >= 4 && prev4 >= 4) return 0x7e;
        sm = SmoothCounterPair(cur4, prev4, false);
    }
    float t = 1.0f - sm * 0.25f;
    if (t < 0.0f) t = 0.0f;
    int32_t fy = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
    return static_cast<int32_t>(std::lrint(static_cast<float>(fy - 0x7e) * t)) + 0x7e;
}
static void __declspec(naked) hk_cegBoxHeight() {
    __asm {
        push ebx
        call CegBoxHeight_Impl
        add esp, 4
        mov DWORD PTR [ebp - 0x54], eax
        mov eax, 0x4a8e9b
        jmp eax
    }
}

static int32_t __cdecl CegFadePct_Impl(const uint8_t* ceg) {
    int32_t cur4 = *reinterpret_cast<const int32_t*>(ceg + 0x4);
    if (cur4 < 8) {
        uint8_t* mgr = GetScreenMgr();
        int32_t prev = *reinterpret_cast<int32_t*>(mgr + 0x54);
        if (prev == 2 || prev == 9) {
            int32_t prev4 = (g_subPtr == ceg) ? g_subPrev4 : cur4;
            return DivPct8(SmoothCounterPair(cur4, prev4, false));
        }
        if (cur4 <= 4) return 100;
        return CalcSubFadePct(ceg, 1);
    }
    int32_t cur8 = *reinterpret_cast<const int32_t*>(ceg + 0x8);
    if (cur8 < 0) return CalcSubFadePct(ceg, 1);
    int32_t prev8 = (g_subPtr == ceg) ? g_subPrev8 : cur8;
    return DivPct4M4(SmoothCounterPair(cur8, prev8, true));
}
static void __declspec(naked) hk_cegFadePct() {
    __asm {
        push ebx
        call CegFadePct_Impl
        add esp, 4
        mov esi, eax
        mov eax, 0x4a8f3f
        jmp eax
    }
}

static uint8_t __cdecl CegBlackoutAlpha_Impl(const uint8_t* ceg) {
    float eff = (g_extSubPtr == ceg) ? g_extEffA : static_cast<float>(*reinterpret_cast<const int32_t*>(ceg + 0x18));
    float a = eff * 31.875f;
    if (a < 0.0f) a = 0.0f;
    if (a > 255.0f) a = 255.0f;
    return static_cast<uint8_t>(std::lrint(a));
}
static void __declspec(naked) hk_cegBlackoutAlpha() {
    __asm {
        push DWORD PTR [ebp - 0x48]
        call CegBlackoutAlpha_Impl
        add esp, 4
        mov edx, 0x4a9511
        jmp edx
    }
}

static void __declspec(naked) hk_rb_4a8f84() {
    __asm {
        push edi
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, eax
        mov ebx, OFFSET g_rbTmp
        mov eax, 0x4a8fa3
        jmp eax
    }
}
#define DEFINE_RB_CEG_ECX_HOOK(Name, ResumeImm) \
    static void __declspec(naked) Name() { \
        __asm { push edi } \
        __asm { call GetSmoothSlotRainbow } \
        __asm { add esp, 4 } \
        __asm { mov ecx, eax } \
        __asm { mov eax, ResumeImm } \
        __asm { jmp eax } \
    }

#define DEFINE_RB_CEG_EAX_HOOK(Name, ResumeImm) \
    static void __declspec(naked) Name() { \
        __asm { push edi } \
        __asm { call GetSmoothSlotRainbow } \
        __asm { add esp, 4 } \
        __asm { mov edx, ResumeImm } \
        __asm { jmp edx } \
    }

DEFINE_RB_CEG_ECX_HOOK(hk_rb_4a9045, 0x4a905d)
DEFINE_RB_CEG_ECX_HOOK(hk_rb_4a90f8, 0x4a9110)
DEFINE_RB_CEG_EAX_HOOK(hk_rb_4a926b, 0x4a9283)
DEFINE_RB_CEG_EAX_HOOK(hk_rb_4a9390, 0x4a93a8)


} // namespace

void RegisterUiSmoothMenus() {
    // ScoresMenu vtable[1..5] (manual flip button/hotkey + smooth scroll) & CreditsMenu vtable[2]
    RegU32(0x58d11c, 0x4af0a0, reinterpret_cast<uint32_t>(&ScoresUpdateWrap_Impl));
    RegU32(0x58d120, 0x4af660, reinterpret_cast<uint32_t>(&ScoresRenderWrap_Impl));
    RegU32(0x58d124, 0x4af1d0, reinterpret_cast<uint32_t>(&ScoresTouchDownWrap_Impl));
    RegU32(0x58d128, 0x4af2f0, reinterpret_cast<uint32_t>(&ScoresTouchMoveWrap_Impl));
    RegU32(0x58d12c, 0x4af410, reinterpret_cast<uint32_t>(&ScoresTouchUpWrap_Impl));
    RegU32(0x58b9d8, 0x4a1a70, reinterpret_cast<uint32_t>(&CreditsRenderWrap_Impl));
    {
        const uint8_t exCif[10] = {0xf3, 0x0f, 0x2c, 0x43, 0x4c, 0x83, 0xf8, 0x08, 0x7d, 0x65};
        RegRelJmp(0x4a1aae, exCif, 10, 5, &hk_creditsIntroFade, 0x90, 0x4a1ac4);

        const uint8_t exCdt1[5] = {0xe8, 0xf2, 0x4f, 0x00, 0x00};
        RegRelCall(0x4a1c89, exCdt1, 5, 5, reinterpret_cast<void*>(&CreditsDrawText_Impl));

        const uint8_t exCdt2[5] = {0xe8, 0x10, 0x4f, 0x00, 0x00};
        RegRelCall(0x4a1d6b, exCdt2, 5, 5, reinterpret_cast<void*>(&CreditsDrawGameOver_Impl));

        const uint8_t exChdr[10] = {0x8b, 0x45, 0xa8, 0xd1, 0xe8, 0x03, 0x45, 0xc0, 0x33, 0xd2};
        RegRelJmp(0x4a1c27, exChdr, 10, 5, &hk_creditsHdrRb, 0x90, 0x4a1c45);
        RegRelJmp(0x4a1ce8, exChdr, 10, 5, &hk_creditsEndRb, 0x90, 0x4a1d04);

        const uint8_t exCcomp[10] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe7, 0xc1, 0xea, 0x02};
        RegRelJmp(0x4a1df3, exCcomp, 10, 5, &hk_creditsCompRb, 0x90, 0x4a1e0b);
    }

    // ScoresMenu card flip & dots
    {
        const uint8_t exFlip[8] = {0x8b, 0x55, 0xa4, 0x8b, 0x72, 0x74, 0x2b, 0x75};
        RegRelJmp(0x4afdb0, exFlip, 8, 5, &hk_scoresCardFlip, 0x90, 0x4afe40);
        const uint8_t exDot[8] = {0x8b, 0x85, 0x5c, 0xff, 0xff, 0xff, 0x2b, 0xc1};
        RegRelJmp(0x4b0a6b, exDot, 8, 5, &hk_scoresDotRainbow, 0x90, 0x4b0ab5);
    }

    // InstructionsMenu & drawButton & ScoresSelectMenu
    {
        const uint8_t exIss[6] = {0x8b, 0x55, 0xbc, 0x2b, 0x7a, 0x28};
        RegRelCall(0x4b4246, exIss, 6, 6, &hk_instrSubScrollY);
        const uint8_t exIsr[7] = {0x8b, 0x14, 0x95, 0xb8, 0x9b, 0x58, 0x00};
        RegRelCall(0x4b4e4c, exIsr, 7, 7, &hk_instrSRainbow);
        const uint8_t exDbr[7] = {0x8b, 0x0c, 0x8d, 0xb8, 0x9b, 0x58, 0x00};
        RegRelCall(0x48873f, exDbr, 7, 7, &hk_drawBtnRainbow);

        const uint8_t exMulEdi[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe7, 0xc1};
        RegRelJmp(0x4b1c71, exMulEdi, 8, 5, &hk_rb_4b1c71, 0x90, 0x4b1c8e);
        RegRelJmp(0x4b1d5a, exMulEdi, 8, 5, &hk_rb_4b1d5a, 0x90, 0x4b1d70);
        RegRelJmp(0x4b1dfd, exMulEdi, 8, 5, &hk_rb_4b1dfd, 0x90, 0x4b1e13);
        RegRelJmp(0x4b1f6a, exMulEdi, 8, 5, &hk_rb_4b1f6a, 0x90, 0x4b1f80);
    }

    // LevelSelectMenu & fullscreen exit overlays
    {
        const uint8_t exLte[6] = {0x8b, 0x57, 0x58, 0x8d, 0x4d, 0xc0};
        RegRelCall(0x4b8453, exLte, 6, 6, &hk_lsThumbEdx);
        const uint8_t exLce[6] = {0x8b, 0x4f, 0x58, 0xc1, 0xfa, 0x05};
        RegRelCall(0x4b84a1, exLce, 6, 6, &hk_lsThumbEcx);

        const uint8_t exFlash[12] = {0x85, 0xc0, 0x7e, 0x5e, 0x83, 0x7f, 0x08, 0x00, 0x7d, 0x58, 0x6b, 0xc0};
        RegRelJmp(0x4b81a3, exFlash, 12, 5, &hk_lsTileFlashPct, 0x90, 0x4b81c5);

        const uint8_t exBadge[12] = {0x8b, 0xc3, 0x99, 0x2b, 0xc2, 0x8b, 0xc8, 0xb8, 0xab, 0xaa, 0xaa, 0xaa};
        RegRelJmp(0x4b825f, exBadge, 12, 5, &hk_lsTileBadgeRainbow, 0x90, 0x4b82d9);

        const uint8_t exPct7[8] = {0x8b, 0x4f, 0x28, 0x6b, 0xc9, 0x64, 0xb8, 0x93};
        RegRelJmp(0x4b8527, exPct7, 8, 5, &hk_lsInfoCardPct7, 0x90, 0x4b8566);

        const uint8_t exSlideX[10] = {0x8b, 0x4d, 0xb0, 0x69, 0xc9, 0x11, 0x01, 0x00, 0x00, 0xb8};
        RegRelJmp(0x4b865e, exSlideX, 10, 5, &hk_lsInfoCardSlideX, 0x90, 0x4b868c);

        const uint8_t ex86fc[8] = {0x8b, 0x45, 0xac, 0x2b, 0xc1, 0x33, 0xd2, 0xb9};
        RegRelJmp(0x4b86fc, ex86fc, 8, 5, &hk_rb_4b86fc, 0x90, 0x4b8711);

        const uint8_t ex6c3e[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe3, 0xc1};
        RegRelJmp(0x4b6c3e, ex6c3e, 8, 5, &hk_rb_4b6c3e, 0x90, 0x4b6c54);

        const uint8_t exExOv[11] = {0x69, 0xc9, 0xff, 0x00, 0x00, 0x00, 0xb8, 0x1f, 0x85, 0xeb, 0x51};
        RegRelJmp(0x4b9689, exExOv, 11, 5, &hk_subExitOv_4b9689, 0x90, 0x4b96a5);
        RegRelJmp(0x4b896b, exExOv, 11, 5, &hk_subExitOv_4b896b, 0x90, 0x4b8987);
    }

    // ConfirmExitGameMenu
    {
        const uint8_t exCbh[10] = {0x8b, 0x43, 0x08, 0xc7, 0x45, 0xac, 0x7e, 0x00, 0x00, 0x00};
        RegRelJmp(0x4a8df1, exCbh, 10, 5, &hk_cegBoxHeight, 0x90, 0x4a8e98);
        const uint8_t exCfp[8] = {0xbe, 0x64, 0x00, 0x00, 0x00, 0x83, 0xf8, 0x08};
        RegRelJmp(0x4a8ee3, exCfp, 8, 5, &hk_cegFadePct, 0x90, 0x4a8f3f);

        const uint8_t exMulEdi[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe7, 0xc1};
        RegRelJmp(0x4a8f84, exMulEdi, 8, 5, &hk_rb_4a8f84, 0x90, 0x4a8fa3);
        RegRelJmp(0x4a9045, exMulEdi, 8, 5, &hk_rb_4a9045, 0x90, 0x4a905d);
        RegRelJmp(0x4a90f8, exMulEdi, 8, 5, &hk_rb_4a90f8, 0x90, 0x4a9110);
        RegRelJmp(0x4a926b, exMulEdi, 8, 5, &hk_rb_4a926b, 0x90, 0x4a9283);
        RegRelJmp(0x4a9390, exMulEdi, 8, 5, &hk_rb_4a9390, 0x90, 0x4a93a8);

        const uint8_t exCba[8] = {0x0f, 0x57, 0xc0, 0xf3, 0x0f, 0x2a, 0xc0, 0x0f};
        RegRelJmp(0x4a94f3, exCba, 8, 5, &hk_cegBlackoutAlpha, 0x90, 0x4a9511);
    }
}

namespace edgemod {

void __cdecl SyncScoresManualFlipMenu(const uint8_t* scoresMenu) {
    if (scoresMenu == nullptr) return;
    const int32_t enterFrames = *reinterpret_cast<const int32_t*>(scoresMenu + 0x4);
    if (scoresMenu != g_scoresFlip.menuObj || enterFrames < g_scoresFlip.lastEnter) {
        g_scoresFlip = {};
        g_scoresFlip.menuObj = scoresMenu;
    }
    g_scoresFlip.lastEnter = enterFrames;
}

bool __cdecl IsScoresShowingPrisms() {
    return g_scoresFlip.showPrisms;
}

void __cdecl TriggerScoresCardFlip(uint8_t* scoresMenu) {
    if (scoresMenu == nullptr) return;
    const int32_t enterFrames = *reinterpret_cast<const int32_t*>(scoresMenu + 0x4);
    const int32_t exitTimer   = *reinterpret_cast<const int32_t*>(scoresMenu + 0x8);
    if (enterFrames < 8 || exitTimer >= 0) return;

    const int32_t scrollY = *reinterpret_cast<const int32_t*>(scoresMenu + 0x6c);
    g_scoresFlip.menuObj    = scoresMenu;
    g_scoresFlip.anchorRow  = (std::max)(0, scrollY / 0x66);
    g_scoresFlip.showPrisms = !g_scoresFlip.showPrisms;
    g_scoresFlip.animating  = true;
    g_scoresFlip.startSec   = GetMarqueeTimeSec();

    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr) {
        Game_PlaySfx(sm, 2);
    }
}

} // namespace edgemod
