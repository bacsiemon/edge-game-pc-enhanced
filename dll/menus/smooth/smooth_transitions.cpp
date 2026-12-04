#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>

namespace {

using namespace edgemod;

// ------------------------------------------------------------------
// PauseMenu, EndLevel, PauseConfirm, ModelNode, Scroll & Submenu helpers
// ------------------------------------------------------------------
constexpr int32_t kPauseOpenTicks        = 8;
constexpr int32_t kPauseCloseTicks       = 7;
constexpr float   kPauseMenuBaseVisibleH = 280.0f;

static float   g_pauseLastProgress       = 1.0f;
static float   g_pauseCloseStartProgress = 1.0f;
static int32_t g_pauseCloseTotalTicks    = kPauseCloseTicks;
static float   g_pauseRenderBgOffsetY    = 0.0f;
static float   g_pauseRenderMenuOffsetY  = 0.0f;

static int32_t GetPauseVirtH() {
    uint8_t* sm = GetScreenMgr();
    int32_t h = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x28) : 720;
    return (h > 0) ? h : 720;
}

static float ComputePauseSlideProgress(const uint8_t* pm) {
    int32_t cur8 = *reinterpret_cast<const int32_t*>(pm + 0x8);
    if (cur8 >= 0) {
        int32_t total = (g_pauseCloseTotalTicks > 0) ? g_pauseCloseTotalTicks : kPauseCloseTicks;
        int32_t startVal = total + 1;
        int32_t prev8 = (g_subPtr == pm && g_subPrev8 >= 0) ? g_subPrev8 : startVal;
        float sm = SmoothCounterPair(cur8, prev8, true);
        float t = std::clamp((static_cast<float>(startVal) - sm) / static_cast<float>(total), 0.0f, 1.0f);
        float e = g_pauseCloseStartProgress * (1.0f - t * t);
        g_pauseLastProgress = e;
        return e;
    }

    int32_t cur4 = *reinterpret_cast<const int32_t*>(pm + 0x4);
    if (cur4 >= kPauseOpenReadyTick) {
        g_pauseLastProgress = 1.0f;
        return 1.0f;
    }
    int32_t prev4 = (g_subPtr == pm) ? g_subPrev4 : ((cur4 > 0) ? (cur4 - 1) : 0);
    float sm = SmoothCounterPair(cur4, prev4, false);
    float t = std::clamp(sm / static_cast<float>(kPauseOpenTicks), 0.0f, 1.0f);
    float inv = 1.0f - t;
    float e = 1.0f - inv * inv * inv;
    g_pauseLastProgress = e;
    return e;
}

static void __fastcall PauseOnEnter_Impl(uint8_t* pm, void*) {
    reinterpret_cast<void(__thiscall*)(void*)>(0x495ed0)(pm);
    *reinterpret_cast<int32_t*>(pm + 0x4) = 1;
    g_pauseLastProgress = 0.0f;
    g_pauseCloseStartProgress = 1.0f;
    g_pauseCloseTotalTicks = kPauseCloseTicks;
}

static void __cdecl PauseStartClose_Impl(uint8_t* pm) {
    float startProg = std::clamp(g_pauseLastProgress, 0.0f, 1.0f);
    g_pauseCloseStartProgress = startProg;
    int32_t ticks = std::clamp(
        static_cast<int32_t>(std::lround(startProg * static_cast<float>(kPauseCloseTicks))),
        2, kPauseCloseTicks
    );
    g_pauseCloseTotalTicks = ticks;
    *reinterpret_cast<int32_t*>(pm + 0x8) = ticks + 1;
}

static void __declspec(naked) hk_pauseStartClose() {
    __asm {
        push eax
        push ecx
        push edx
        push esi
        call PauseStartClose_Impl
        add esp, 4
        pop edx
        pop ecx
        pop eax
        ret
    }
}

static void __fastcall PauseDrawStrip_Impl(void* pm, void*, int32_t frame) {
    float extraOffsetY = g_pauseRenderBgOffsetY - g_pauseRenderMenuOffsetY;
    // Negate screen-space offset: 2D MatrixStack +Y moves UP, -Y moves DOWN.
    ScopedUiMatrixTranslate matGuard(0.0f, -extraOffsetY);
    reinterpret_cast<void(__thiscall*)(void*, int32_t)>(0x496070)(pm, frame);
}

static void __fastcall PauseSetScissor_Impl(void* renderer, void*, int32_t* rect) {
    int32_t virtH = GetPauseVirtH();
    int32_t bgBottom = static_cast<int32_t>(std::ceil(static_cast<float>(virtH) + g_pauseRenderBgOffsetY));
    rect[1] = 0;
    rect[3] = std::clamp(bgBottom, 1, virtH);
    reinterpret_cast<void(__thiscall*)(void*, int32_t*)>(0x4060d0)(renderer, rect);
}

static void __fastcall PauseRenderWrap_Impl(uint8_t* pm, void*, int32_t frame) {
    int32_t virtH = GetPauseVirtH();
    float e = ComputePauseSlideProgress(pm);
    float bgDist = static_cast<float>(virtH);
    float menuDist = (std::min)(bgDist, kPauseMenuBaseVisibleH + static_cast<float>(GetPauseContentShiftY()));
    g_pauseRenderBgOffsetY = -(1.0f - e) * bgDist;
    g_pauseRenderMenuOffsetY = -(1.0f - e) * menuDist;

    {
        // Negate screen-space offset: 2D MatrixStack +Y moves UP, -Y moves DOWN.
        ScopedUiMatrixTranslate matGuard(0.0f, -g_pauseRenderMenuOffsetY);
        reinterpret_cast<void(__thiscall*)(void*, int32_t)>(0x4ad100)(pm, frame);
    }
    g_pauseRenderBgOffsetY = 0.0f;
    g_pauseRenderMenuOffsetY = 0.0f;
}

static float __cdecl PauseSmoothX_Impl(const uint8_t* pm) {
    int32_t cur4c = *reinterpret_cast<const int32_t*>(pm + 0x4c);
    float x = static_cast<float>(cur4c);
    if (g_subPtr == pm && cur4c != g_subPrev4c) {
        x = static_cast<float>(g_subPrev4c) + static_cast<float>(cur4c - g_subPrev4c) * g_uiAlpha;
    }
    return -x;
}

static void __declspec(naked) hk_pauseSmoothX_P0() {
    __asm {
        push ecx
        push eax
        call PauseSmoothX_Impl
        add esp, 4
        sub esp, 4
        fstp DWORD PTR [esp]
        movss xmm2, DWORD PTR [esp]
        add esp, 4
        pop ecx
        movss xmm1, DWORD PTR ds:[0x577c74] // 1.0f
        xorps xmm0, xmm0
        mov eax, 0x4ad20e
        jmp eax
    }
}

static void __declspec(naked) hk_pauseSmoothX_P1() {
    __asm {
        push ecx
        push edx
        push edi
        call PauseSmoothX_Impl
        add esp, 4
        sub esp, 4
        fstp DWORD PTR [esp]
        movss xmm2, DWORD PTR [esp]
        add esp, 4
        pop edx
        pop ecx
        movss xmm1, DWORD PTR ds:[0x577c74]
        xorps xmm0, xmm0
        lea ecx, [ebp - 0xa4]
        push ecx
        mov ecx, DWORD PTR [ebp - 0x50]
        mov eax, 0x4ad4a9
        jmp eax
    }
}

static void __declspec(naked) hk_pauseP2X() {
    __asm {
        push eax
        push ecx
        push edx
        push edi
        call PauseSmoothX_Impl
        add esp, 4
        sub esp, 4
        fstp DWORD PTR [esp]
        movss xmm2, DWORD PTR [esp]
        add esp, 4
        pop edx
        pop ecx
        pop eax
        xorps xmm0, xmm0
        movss xmm1, DWORD PTR ds:[0x577c74]
        ret
    }
}

static bool __cdecl PauseSkipPageCheck(const uint8_t* pm, int32_t expectedVal) {
    if (*reinterpret_cast<const int32_t*>(pm + 0x4c) != expectedVal) return false;
    if (g_subPtr != pm || g_subPrev4c == expectedVal) return true;
    return false;
}

static void __declspec(naked) hk_pauseP0Skip() {
    __asm {
        push 0x170
        push edi
        call PauseSkipPageCheck
        add esp, 8
        test al, al
        jne p0_skip
        mov eax, 0x4ad1ea
        jmp eax
    p0_skip:
        mov eax, 0x4ad44c
        jmp eax
    }
}

static void __declspec(naked) hk_pauseP1Skip() {
    __asm {
        push ebx
        push edi
        call PauseSkipPageCheck
        add esp, 8
        test al, al
        jne p1_skip
        mov eax, 0x4ad468
        jmp eax
    p1_skip:
        mov eax, 0x4adf61
        jmp eax
    }
}

static void __declspec(naked) hk_pauseP2Skip() {
    __asm {
        push ebx
        push edi
        call PauseSkipPageCheck
        add esp, 8
        test al, al
        jne p2_skip
        mov eax, 0x4adf7d
        jmp eax
    p2_skip:
        mov eax, 0x4ae25b
        jmp eax
    }
}

static void __declspec(naked) hk_pauseSmoothSlideY() {
    __asm {
        call GetPauseContentShiftY
        mov esi, eax
        xor ebx, ebx
        mov eax, 0x4ad1a0
        jmp eax
    }
}

static void __cdecl PauseConfirmSmooth_Impl(const uint8_t* pc, int32_t* outY, int32_t* outFadePct) {
    int32_t cur4 = *reinterpret_cast<const int32_t*>(pc + 0x4);
    if (cur4 <= 3) {
        int32_t prev4 = (g_subPtr == pc) ? g_subPrev4 : cur4;
        float sm = SmoothCounterPair(cur4, prev4, false);
        float t = (3.0f - sm) / 3.0f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        *outY = static_cast<int32_t>(std::lrint(t * -44.0f));
    } else {
        *outY = 0;
    }

    int32_t cur8 = *reinterpret_cast<const int32_t*>(pc + 0x8);
    if (cur8 < 0) {
        *outFadePct = 100;
    } else {
        int32_t prev8 = (g_subPtr == pc) ? g_subPrev8 : cur8;
        *outFadePct = DivPct8(SmoothCounterPair(cur8, prev8, true));
    }
}

static void __declspec(naked) hk_pauseConfirmSmooth() {
    __asm {
        add esp, 0x14
        sub esp, 8
        lea eax, [esp + 4]
        push eax
        lea eax, [esp + 4]
        push eax
        push esi
        call PauseConfirmSmooth_Impl
        add esp, 12
        pop ebx
        pop edi
        mov eax, 0x4ae7e2
        jmp eax
    }
}

static uint8_t __cdecl EndFlashAlpha_Impl(const uint8_t* el) {
    int32_t cur3c = *reinterpret_cast<const int32_t*>(el + 0x3c);
    int32_t prev3c = (g_subPtr == el) ? g_endPrev3c : cur3c;
    float a = SmoothCounterPair(cur3c, prev3c, false) * 51.0f;
    if (a < 0.0f) a = 0.0f;
    if (a > 255.0f) a = 255.0f;
    return static_cast<uint8_t>(std::lrint(a));
}

static int32_t __cdecl EndFadePct_Impl(const uint8_t* el) {
    int32_t cur40 = *reinterpret_cast<const int32_t*>(el + 0x40);
    if (cur40 > 7) return 100;
    int32_t prev40 = (g_subPtr == el) ? g_endPrev40 : cur40;
    return ClampPct0_100(SmoothCounterPair(cur40, prev40, false) * (100.0f / 7.0f));
}

static void __declspec(naked) hk_endFlashAlpha() {
    __asm {
        add esp, 0x4
        cmp DWORD PTR [esi + 0x3c], 5
        jg efa_skip
        push esi
        call EndFlashAlpha_Impl
        add esp, 4
        mov cl, al
        mov eax, 0x4a9a0b
        jmp eax
    efa_skip:
        mov eax, 0x4a9a5f
        jmp eax
    }
}

static void __declspec(naked) hk_endFadePct() {
    __asm {
        push ebx
        push edi
        push esi
        call EndFadePct_Impl
        add esp, 4
        mov ebx, eax
        mov eax, 0x4a9a86
        jmp eax
    }
}

static int32_t __cdecl CalcSubSlideY_Impl(const uint8_t* sub, int32_t mode, int32_t rowArg) {
    (void)rowArg;
    int32_t cur8 = *reinterpret_cast<const int32_t*>(sub + 0x8);
    bool isOut = false;
    float sm = 0.0f;
    if (cur8 >= 0 && cur8 < 4 && (mode == 0 || *reinterpret_cast<const int32_t*>(sub + 0xc) != 2)) {
        isOut = true;
        int32_t prev8 = (g_subPtr == sub) ? g_subPrev8 : cur8;
        sm = SmoothCounterPair(cur8, prev8, true);
    } else {
        int32_t cur4 = *reinterpret_cast<const int32_t*>(sub + 0x4);
        if (cur4 >= 4) return 0;
        uint8_t* mgr = GetScreenMgr();
        int32_t prevScr = *reinterpret_cast<int32_t*>(mgr + 0x54);
        if (mode == 0) {
            if (prevScr == 1 || prevScr == 0x12 || (prevScr >= 0x14 && prevScr <= 0x16)) return 0;
        } else {
            if (prevScr == 2) return 0;
        }
        int32_t prev4 = (g_subPtr == sub) ? g_subPrev4 : cur4;
        sm = SmoothCounterPair(cur4, prev4, false);
    }

    float pctRem = (4.0f - sm);
    if (pctRem < 0.0f) pctRem = 0.0f;
    if (pctRem > 4.0f) pctRem = 4.0f;
    pctRem /= 4.0f;

    int32_t sel = *reinterpret_cast<const int32_t*>(sub + 0x10);
    if (mode == 1 || mode == 3) {
        int basePt[2] = {0, 0};
        reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
        int panelH = reinterpret_cast<int(__cdecl*)()>(0x496060)();
        int menuW = *reinterpret_cast<const int32_t*>(0x589ddc);
        MenuRowRect r = (mode == 1)
            ? GetModeSelectRowRect(sel, basePt[0], basePt[1], panelH, menuW)
            : GetScoresSelectRowRect(sel, basePt[0], basePt[1], panelH, menuW);
        return static_cast<int32_t>(static_cast<float>((basePt[1] + 2) - r.y) * pctRem);
    }

    int32_t base = 0;
    if (mode == 0) {
        base = sel * -50 - 82;
    } else if (mode == 2) {
        base = sel * -50 - 82;
    } else {
        int32_t r = sel;
        base = r * -50 - 82;
    }
    int32_t off = static_cast<int32_t>(static_cast<float>(base) * pctRem);
    if (!isOut) off += 4;
    return off;
}

static void __declspec(naked) hk_subSlide_MainMenu() {
    __asm {
        push edx
        push 0
        push 0
        push edi
        call CalcSubSlideY_Impl
        add esp, 12
        pop edx
        mov ecx, 0x4b99ab
        jmp ecx
    }
}

static void __declspec(naked) hk_subSlide_ModeSelect() {
    __asm {
        push edi
        push 1
        push ebx
        call CalcSubSlideY_Impl
        add esp, 12
        mov ecx, eax
        mov eax, 0x4b8f4a
        jmp eax
    }
}

static void __declspec(naked) hk_subSlide_Options() {
    __asm {
        push 0
        push 2
        push edi
        call CalcSubSlideY_Impl
        add esp, 12
        mov ecx, 0x4b299d
        jmp ecx
    }
}

static void __declspec(naked) hk_subSlide_s4b1aa0() {
    __asm {
        push 0
        push 3
        push ebx
        call CalcSubSlideY_Impl
        add esp, 12
        mov ecx, eax
        mov eax, 0x4b1b84
        jmp eax
    }
}

static void __cdecl InterpModelNodeT_Impl(const uint8_t* timerPtr, float* outT) {
    float cur = *reinterpret_cast<const float*>(timerPtr + 0x10);
    for (int i = 0; i < 4; ++i) {
        if (g_mmTrackers[i].nodeTimer == timerPtr) {
            float prev = g_mmTrackers[i].prevNodeT;
            if (prev == cur) break;
            if (cur < prev) {
                float minT = *reinterpret_cast<const float*>(timerPtr);
                float maxT = *reinterpret_cast<const float*>(timerPtr + 0x4);
                float span = maxT - minT;
                if (span <= 0.0f) break;
                float diff = cur + span - prev;
                if (diff > 10.0f) break;
                float val = prev + diff * g_uiAlpha;
                if (val >= maxT) val -= span;
                *outT = val;
                return;
            } else {
                float diff = cur - prev;
                if (diff > 10.0f) break;
                *outT = prev + diff * g_uiAlpha;
                return;
            }
        }
    }
    *outT = cur;
}

static void __declspec(naked) hk_interpModelNodeT() {
    __asm {
        push ecx
        push edx
        lea ecx, [ebp + 0x8]
        push ecx
        push eax
        call InterpModelNodeT_Impl
        add esp, 8
        pop edx
        pop ecx
        ret
    }
}

static int32_t __cdecl CalcMsScroll_Impl(const uint8_t* ms, int32_t period, float* outFracX) {
    int32_t cur = *reinterpret_cast<const int32_t*>(ms + 0xc);
    float effScroll = static_cast<float>(cur);
    if (ms == GetMenuScreen()) {
        int32_t diff = cur - g_msPrevC;
        if (diff >= 0 && diff <= 20) {
            effScroll = static_cast<float>(g_msPrevC) + static_cast<float>(diff) * g_uiAlpha;
        } else if (period > 0) {
            int32_t wrappedDiff = diff + period;
            if (wrappedDiff >= 0 && wrappedDiff <= 20) {
                effScroll = static_cast<float>(cur - wrappedDiff) + static_cast<float>(wrappedDiff) * g_uiAlpha;
            }
        }
    }
    int32_t intScroll = static_cast<int32_t>(std::floor(effScroll));
    if (outFracX != nullptr) {
        *outFracX = std::clamp(effScroll - static_cast<float>(intScroll), 0.0f, 0.9999f);
    }
    return intScroll;
}

static void __fastcall RenderMenuFooter_Impl(
    uint8_t* ms, void* /*edx*/, uint32_t /*bgColor*/, uint32_t /*textColor*/
) {
    if (ms == nullptr) return;
    uint8_t* sm = GetScreenMgr();
    uint8_t* renderer = GetRenderer();
    if (sm == nullptr || renderer == nullptr) return;

    int basePt[2] = {0, 0};
    GetMenuBasePt_Impl(basePt);
    const int bx = basePt[0];
    const int virtH = *reinterpret_cast<const int*>(sm + 0x28);
    const int menuW = *reinterpret_cast<const int*>(0x589ddc);

    // Keep footer content inside the 2px rainbow border ([bx - 4, bx + menuW + 4) x [virtH - 15, virtH - 2)),
    // raised 2px so the bottom rainbow bar sits cleanly underneath the footer text.
    // On ConfirmExitGameMenu (whose rainbow box shrinks to the top dialog), span the full [bx - 6, bx + menuW + 6)
    // background down to virtH so the floating footer aligns with the dialog above it.
    const uint8_t* sub = GetRenderingMenuSubmenu();
    const uint32_t vtbl = (sub != nullptr) ? *reinterpret_cast<const uint32_t*>(sub) : 0u;
    const bool isConfirmExit = (vtbl == 0x58cc18u);

    const int bgX = isConfirmExit ? (bx - 6) : (bx - 4);
    const int bgW = isConfirmExit ? (menuW + 12) : (menuW + 8);
    const int fy  = virtH - 0xf;
    const int bgH = isConfirmExit ? 0xf : 0xd;
    const int scH = 0xd;

    uint32_t bgRgba = 0xfff4f4f4u; // soft off-white background matching front-end menu panel
    Game_DrawQuad(bgX, fy, bgW, bgH, &bgRgba);

    int32_t scissor[4] = {bx - 4, fy, menuW + 8, scH};
    reinterpret_cast<void(__thiscall*)(void*, int32_t*)>(0x4060d0)(renderer, scissor);

    // #7d7d7d gray credits text matching header fill gray
    *reinterpret_cast<uint32_t*>(0x5f4268) = 0xff7d7d7du;

    using GetCfgMgrPtrFn = void**(__cdecl*)();
    using GetCfgFloatFn  = float(__thiscall*)(void*, int32_t);
    using GetCfgIntFn    = int32_t(__thiscall*)(void*, int32_t);
    void* cfgMgr = *reinterpret_cast<GetCfgMgrPtrFn>(0x4764c0)();
    const int32_t scaleX = static_cast<int32_t>(
        static_cast<double>(reinterpret_cast<GetCfgFloatFn>(0x4408c0)(cfgMgr, *reinterpret_cast<const int32_t*>(ms + 0x30))) * 4096.0
    );
    const int32_t scaleY = static_cast<int32_t>(
        static_cast<double>(reinterpret_cast<GetCfgFloatFn>(0x4408c0)(cfgMgr, *reinterpret_cast<const int32_t*>(ms + 0x34))) * 4096.0
    );

    const auto* tickerWs = reinterpret_cast<const EdgeWString*>(ms + 0x10);
    const int32_t textW = MeasureTextWidth(tickerWs, scaleX, 0);
    const int32_t gap = reinterpret_cast<GetCfgIntFn>(0x4408f0)(cfgMgr, *reinterpret_cast<const int32_t*>(ms + 0x2c));
    const int32_t period = textW + gap;

    float fracX = 0.0f;
    const int32_t intScroll = CalcMsScroll_Impl(ms, period, &fracX);
    const int32_t textY = virtH - 0xd;

    if (period > 0) {
        ScopedUiMatrixTranslate matGuard(-fracX, 0.0f);
        int32_t xOff = menuW - intScroll;
        if (intScroll >= period && (xOff - period + textW) > -6) {
            Game_DrawText(tickerWs, bx + xOff - period, textY, scaleX, scaleY, 0, 0, 0x14);
        }
        while (xOff < menuW + 6) {
            Game_DrawText(tickerWs, bx + xOff, textY, scaleX, scaleY, 0, 0, 0x14);
            xOff += period;
        }
    }

    reinterpret_cast<void(__thiscall*)(void*)>(0x405b90)(renderer);
}


// ------------------------------------------------------------------
// Rainbow Rect Border, PauseConfirm fade2/bars, State 0x17 Loading, OptionsMenu RB
// ------------------------------------------------------------------
static void __cdecl Game_DrawRainbowRectBorder_Impl(
    int frame, int x, int y, int w, int h, int thickness, int alpha
) {
    if (w <= 0 || h <= 0 || thickness <= 0 || alpha <= 0) return;
    uint8_t* renderer = GetRenderer();
    uint8_t* sm = GetScreenMgr();
    if (renderer == nullptr || sm == nullptr) return;
    uint8_t* hGrp = *reinterpret_cast<uint8_t**>(sm + 0x58);
    uint8_t* vGrp = *reinterpret_cast<uint8_t**>(sm + 0x5c);
    if (hGrp == nullptr || vGrp == nullptr) return;
    int16_t cnt = *reinterpret_cast<int16_t*>(hGrp + 8);
    if (cnt <= 0) return;
    uint8_t** hSprites = *reinterpret_cast<uint8_t***>(hGrp + 0x20);
    uint8_t** vSprites = *reinterpret_cast<uint8_t***>(vGrp + 0x20);
    if (hSprites == nullptr || vSprites == nullptr) return;

    uint32_t u = static_cast<uint32_t>(frame);
    uint32_t ucnt = static_cast<uint32_t>(cnt);
    Game_SetBlend(renderer, 0);
    DrawSmoothRainbowSprite(hSprites, ucnt, u + 0u, w, thickness, x, y, alpha);
    DrawSmoothRainbowSprite(hSprites, ucnt, u + 1u, w, thickness, x, y + h - thickness, alpha);
    DrawSmoothRainbowSprite(vSprites, ucnt, u + 2u, thickness, h, x, y, alpha);
    DrawSmoothRainbowSprite(vSprites, ucnt, u + 3u, thickness, h, x + w - thickness, y, alpha);
    Game_SetBlend(renderer, 3);
}

static int32_t __cdecl PauseConfirmFade2_Impl(const uint8_t* pc) {
    int32_t cur8 = *reinterpret_cast<const int32_t*>(pc + 0x8);
    if (cur8 >= 0) {
        int32_t prev8 = (g_subPtr == pc) ? g_subPrev8 : cur8;
        return DivPct8(SmoothCounterPair(cur8, prev8, true));
    }
    int32_t cur4 = *reinterpret_cast<const int32_t*>(pc + 0x4);
    int32_t prev4 = (g_subPtr == pc) ? g_subPrev4 : cur4;
    float sm4 = SmoothCounterPair(cur4, prev4, false);
    return ClampPct0_100((sm4 - 14.0f) * (100.0f / 3.0f));
}

static void __declspec(naked) hk_pauseConfirmFade2() {
    __asm {
        push ecx
        push edx
        push esi
        call PauseConfirmFade2_Impl
        add esp, 4
        pop edx
        pop ecx
        mov edi, eax
        mov eax, 0x4ae9de
        jmp eax
    }
}

static void __cdecl DrawPauseConfirmBar_Impl(int frame, int barW, int fadePct, bool restoreBlend) {
    int alpha = restoreBlend ? 255 : ((fadePct * 255) / 100);
    if (barW <= 0 || alpha <= 0) return;
    uint8_t* renderer = GetRenderer();
    uint8_t* sm = GetScreenMgr();
    if (renderer == nullptr || sm == nullptr) return;
    uint8_t* hGrp = *reinterpret_cast<uint8_t**>(sm + 0x58);
    if (hGrp == nullptr) return;
    int16_t cnt = *reinterpret_cast<int16_t*>(hGrp + 8);
    if (cnt <= 0) return;
    uint8_t** hSprites = *reinterpret_cast<uint8_t***>(hGrp + 0x20);
    if (hSprites == nullptr) return;

    int32_t virtH = *reinterpret_cast<const int32_t*>(sm + 0x28);
    int32_t savedSrc = *reinterpret_cast<const int32_t*>(renderer + 0x18);
    int32_t savedDst = *reinterpret_cast<const int32_t*>(renderer + 0x1c);
    Game_SetBlend(renderer, 0);
    DrawSmoothRainbowSprite(hSprites, static_cast<uint32_t>(cnt), static_cast<uint32_t>(frame), barW, 2, 0, virtH - 12, alpha);
    if (restoreBlend) {
        Game_SetD3DBlend(renderer, savedSrc, savedDst);
    } else {
        Game_SetBlend(renderer, 3);
    }
}

static void __declspec(naked) hk_pauseConfirmBar1() {
    __asm {
        push 0
        push edi
        push DWORD PTR [ebx + 0x24]
        push DWORD PTR [ebp - 0x44]
        call DrawPauseConfirmBar_Impl
        add esp, 16
        mov eax, 0x4aeb47
        jmp eax
    }
}

static void __declspec(naked) hk_pauseConfirmBar2() {
    __asm {
        push 1
        push 100
        push eax
        push DWORD PTR [ebp - 0x44]
        call DrawPauseConfirmBar_Impl
        add esp, 16
        mov eax, 0x4aeb83
        jmp eax
    }
}

static uint32_t __cdecl LoadingFlashColor_Impl(const uint8_t* ms) {
    float f = static_cast<float>(*reinterpret_cast<const uint32_t*>(ms + 0x4)) + g_uiAlpha;
    float ph = std::fmod(f, 2.0f);
    if (ph < 0.0f) ph += 2.0f;
    float t = (ph < 1.0f) ? ph : (2.0f - ph);
    return Game_ColorLerp(0xffffffu, 0xdddddfu, ClampPct0_100(t * 100.0f));
}

static void __declspec(naked) hk_loadingFlashColor() {
    __asm {
        push esi
        call LoadingFlashColor_Impl
        add esp, 4
        mov edx, 0x49c5db
        jmp edx
    }
}

// OptionsMenu raw rainbow hooks (RenderMainOptionsBody_Impl applies ApplyMenuSlotRainbowStyle itself)
static void __declspec(naked) hk_optRb_4b2a67() {
    __asm {
        push DWORD PTR [ebp - 0x6c]
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov edx, eax
        mov edi, OFFSET g_rbTmp
        mov ecx, 0x4b2a87
        jmp ecx
    }
}
static void __declspec(naked) hk_optRb_4b2b5b() {
    __asm {
        mov ebx, eax
        push DWORD PTR [ebp - 0x6c]
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ecx, eax
        mov edx, 0x4b2b76
        jmp edx
    }
}
static void __declspec(naked) hk_optRb_4b2bf2() {
    __asm {
        push DWORD PTR [ebp - 0x6c]
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4b2c0b
        jmp ecx
    }
}
static void __declspec(naked) hk_optRb_4b2cb9() {
    __asm {
        push DWORD PTR [ebp - 0x6c]
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ecx, 0x4b2cd2
        jmp ecx
    }
}

// ------------------------------------------------------------------
// Submenu fade pct & 21 rainbow site wrappers
// ------------------------------------------------------------------
#define DEFINE_SUB_FADE_SIMPLE_HOOK(Name, ModeImm, RegName, ResumeImm) \
    static void __declspec(naked) Name() { \
        __asm { push ModeImm } \
        __asm { push RegName } \
        __asm { call CalcSubFadePct } \
        __asm { add esp, 8 } \
        __asm { mov esi, eax } \
        __asm { mov eax, ResumeImm } \
        __asm { jmp eax } \
    }

DEFINE_SUB_FADE_SIMPLE_HOOK(hk_subFade_4af68a, 0, edi, 0x4af6ab)
DEFINE_SUB_FADE_SIMPLE_HOOK(hk_subFade_4b3df4, 0, ebx, 0x4b3e15)
DEFINE_SUB_FADE_SIMPLE_HOOK(hk_subFade_4b57b1, 0, ebx, 0x4b57d2)
DEFINE_SUB_FADE_SIMPLE_HOOK(hk_subFade_4b29a0, 1, edi, 0x4b2a13)
DEFINE_SUB_FADE_SIMPLE_HOOK(hk_subFade_4b8f4d, 1, ebx, 0x4b8fb1)
DEFINE_SUB_FADE_SIMPLE_HOOK(hk_subFade_4b99fc, 2, edi, 0x4b9a5e)

static void __declspec(naked) hk_subFade_4b7b54() {
    __asm {
        mov DWORD PTR [edi + 0x68], esi
        push 3
        push edi
        call CalcSubFadePct
        add esp, 8
        mov esi, eax
        mov eax, 0x4b7b7e
        jmp eax
    }
}

static void __cdecl Calc4b1b87(uint8_t* ebxSub, int32_t* outFadePct, uint32_t* outEbp64, int32_t* outEbp68) {
    *outEbp64 = 0xffffff;
    int32_t mode = 1;
    if (*reinterpret_cast<int32_t*>(ebxSub + 0x4) >= 8 &&
        *reinterpret_cast<int32_t*>(ebxSub + 0x8) >= 0 &&
        *reinterpret_cast<int32_t*>(ebxSub + 0xc) == 0x10) {
        *outEbp68 = 0;
        *outEbp64 = 0;
        mode = 4;
    }
    *outFadePct = CalcSubFadePct(ebxSub, mode);
}

static void __declspec(naked) hk_subFade_4b1b87() {
    __asm {
        sub esp, 4
        mov eax, esp
        lea ecx, [ebp - 0x68]
        push ecx
        lea ecx, [ebp - 0x64]
        push ecx
        push eax
        push ebx
        call Calc4b1b87
        add esp, 16
        pop esi
        mov eax, 0x4b1c1b
        jmp eax
    }
}

static void __declspec(naked) hk_rb_4b9b06() {
    __asm {
        mov ebx, eax
        push DWORD PTR [ebp - 0x68]
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, 0x4b9b21
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b9b8b() {
    __asm {
        push ebx
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, eax
        mov eax, OFFSET g_rbTmp
        mov edx, 0x4b9ba8
        jmp edx
    }
}
static void __declspec(naked) hk_rb_4b9ca2() {
    __asm {
        push ebx
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, eax
        mov edx, 0x4b9cb8
        jmp edx
    }
}
static void __declspec(naked) hk_rb_4b9002() {
    __asm {
        push DWORD PTR [ebp - 0x68]
        call GetSmoothSlotRainbow
        add esp, 4
        mov edx, eax
        mov edi, OFFSET g_rbTmp
        mov ecx, 0x4b9022
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b90e3() {
    __asm {
        mov ebx, eax
        push DWORD PTR [ebp - 0x68]
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, eax
        mov edx, 0x4b90fe
        jmp edx
    }
}
static void __declspec(naked) hk_rb_4b9171() {
    __asm {
        push DWORD PTR [ebp - 0x68]
        call GetSmoothSlotRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4b918a
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b9238() {
    __asm {
        push DWORD PTR [ebp - 0x68]
        call GetSmoothSlotRainbow
        add esp, 4
        mov ecx, 0x4b9251
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b7bf2() {
    __asm {
        push DWORD PTR [ebp - 0x54]
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ebx, OFFSET g_rbTmp
        mov ecx, 0x4b7c12
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b7d4d() {
    __asm {
        push ecx
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4b7d63
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b7e1b() {
    __asm {
        push DWORD PTR [ebp - 0x54]
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ecx, 0x4b7e34
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b3e47() {
    __asm {
        add esp, 0x18
        push edi
        call GetSmoothMenuRainbow
        add esp, 4
        mov edi, OFFSET g_rbTmp
        cmp DWORD PTR [ebx + 0x4], 0x8
        mov ecx, 0x4b3e6b
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4af6e1() {
    __asm {
        add esp, 0x18
        push DWORD PTR [ebp - 0xa4]
        call GetSmoothMenuRainbow
        add esp, 4
        mov eax, OFFSET g_rbTmp
        cmp DWORD PTR [edi + 0x4], 0x8
        mov ecx, 0x4af704
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4b5813() {
    __asm {
        push edi
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ecx, eax
        mov ebx, OFFSET g_rbTmp
        mov edx, 0x4b5832
        jmp edx
    }
}
static void __declspec(naked) hk_rb_4b58d9() {
    __asm {
        push edi
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ecx, eax
        mov edx, 0x4b58ec
        jmp edx
    }
}
static void __declspec(naked) hk_rb_4b5957() {
    __asm {
        push edi
        call GetSmoothSlowMenuRainbow
        add esp, 4
        mov ecx, eax
        mov edx, 0x4b596a
        jmp edx
    }
}
static void __declspec(naked) hk_rb_4ad2d8() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x54]
        lea eax, [eax + edi + 3]
        push eax
        call GetSmoothSlotRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4ad2ef
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4ae11c() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x54]
        add eax, 3
        push eax
        call GetSmoothSlotRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4ae132
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4ae14d() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x54]
        add eax, 3
        push eax
        call GetSmoothSlotRainbow
        add esp, 4
        mov edx, eax
        mov ecx, 0x4ae163
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4ae27c() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x54]
        inc eax
        push eax
        call GetSmoothMenuRainbow
        add esp, 4
        add esp, 0x14
        push 0x44
        push ebx
        push ebx
        push 0x3000
        mov BYTE PTR [ebp - 0x3d], 0xff
        push 0x3000
        mov edx, eax
        mov ecx, 0x4ae2a5
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4ae2f9() {
    __asm {
        mov eax, DWORD PTR [ebp - 0x54]
        add eax, 2
        push eax
        call GetSmoothMenuRainbow
        add esp, 4
        push 0x44
        push ebx
        push ebx
        push 0x8000
        mov BYTE PTR [ebp - 0x3d], 0xff
        push 0x8000
        add edi, 0x24
        mov edx, eax
        mov ecx, 0x4ae324
        jmp ecx
    }
}
static void __declspec(naked) hk_rb_4ae39c() {
    __asm {
        push ecx
        mov eax, DWORD PTR [ebp - 0x54]
        sub eax, ebx
        push eax
        call GetSmoothMenuRainbow
        add esp, 4
        pop ecx
        mov edx, eax
        mov edi, DWORD PTR [ebp - 0x60]
        mov eax, 0x4ae3b4
        jmp eax
    }
}

} // namespace

void RegisterUiSmoothTransitions() {
    // Pause P2 X & Skip
    {
        const uint8_t exP2S[9] = {0x39, 0x5f, 0x4c, 0x0f, 0x84, 0xde, 0x02, 0x00, 0x00};
        RegRelJmp(0x4adf74, exP2S, 9, 9, &hk_pauseP2Skip, 0x90);
        const uint8_t exP2X[11] = {0x8b, 0x4f, 0x4c, 0xf3, 0x0f, 0x10, 0x0d, 0x74, 0x7c, 0x57, 0x00};
        RegRelCall(0x4adf88, exP2X, 11, 20, &hk_pauseP2X);
    }

    // ModelNode timer, MenuScreen footer (white bg, #7d7d7d text, expanded width, sub-pixel scroll)
    {
        const uint8_t exMnt[6] = {0xd9, 0x40, 0x10, 0xd9, 0x5d, 0x08};
        RegRelCall(0x425715, exMnt, 6, 6, &hk_interpModelNodeT);
        const uint8_t exFooter[8] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x20, 0x53, 0x56};
        RegRelJmp(0x49c400, exFooter, 8, 5, reinterpret_cast<void*>(&RenderMenuFooter_Impl), 0x90);
    }

    // DrawRainbowRectBorder, State 0x17 loading pulse, OptionsMenu rainbow highlights
    {
        const uint8_t exRrb[10] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x8b, 0x0d, 0x70, 0x87};
        RegRelJmp(0x495f30, exRrb, 10, 5, reinterpret_cast<void*>(&Game_DrawRainbowRectBorder_Impl), 0x90);

        const uint8_t exLfc[10] = {0x8b, 0x46, 0x04, 0x24, 0x01, 0x0f, 0xb6, 0xc0, 0xf7, 0xd8};
        RegRelJmp(0x49c5c5, exLfc, 10, 5, &hk_loadingFlashColor, 0x90, 0x49c5db);

        const uint8_t exOpt1[10] = {0x8b, 0x4d, 0x94, 0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe1};
        RegRelJmp(0x4b2a67, exOpt1, 10, 5, &hk_optRb_4b2a67, 0x90, 0x4b2a87);
        const uint8_t exOpt2[10] = {0x8b, 0x4d, 0x94, 0x8b, 0xd8, 0xb8, 0x4f, 0xec, 0xc4, 0x4e};
        RegRelJmp(0x4b2b5b, exOpt2, 10, 5, &hk_optRb_4b2b5b, 0x90, 0x4b2b76);
        RegRelJmp(0x4b2bf2, exOpt1, 10, 5, &hk_optRb_4b2bf2, 0x90, 0x4b2c0b);
        RegRelJmp(0x4b2cb9, exOpt1, 10, 5, &hk_optRb_4b2cb9, 0x90, 0x4b2cd2);
    }

    // Submenu selection bar vertical Y slides
    {
        const uint8_t exMm[10] = {0x8b, 0x47, 0x08, 0xc7, 0x45, 0xac, 0x00, 0x00, 0x00, 0x00};
        RegRelJmp(0x4b9901, exMm, 10, 5, &hk_subSlide_MainMenu, 0x90, 0x4b99ab);
        const uint8_t exMs[7] = {0x8b, 0x43, 0x08, 0x85, 0xc0, 0x78, 0x55};
        RegRelJmp(0x4b8e93, exMs, 7, 5, &hk_subSlide_ModeSelect, 0x90, 0x4b8f4a);
        const uint8_t exOpt[8] = {0x89, 0x75, 0xa0, 0x8d, 0x4e, 0x02, 0x3b, 0xde};
        RegRelJmp(0x4b2907, exOpt, 8, 5, &hk_subSlide_Options, 0x90, 0x4b299d);
        const uint8_t ex4b[10] = {0x8b, 0x43, 0x08, 0xc7, 0x45, 0x98, 0x00, 0x00, 0x00, 0x00};
        RegRelJmp(0x4b1ac4, ex4b, 10, 5, &hk_subSlide_s4b1aa0, 0x90, 0x4b1b84);
    }

    // Menu rainbow highlights
    {
        const uint8_t ex4b9b06[8] = {0x8b, 0x4d, 0x98, 0x8b, 0xd8, 0xb8, 0x4f, 0xec};
        RegRelJmp(0x4b9b06, ex4b9b06, 8, 5, &hk_rb_4b9b06, 0x90, 0x4b9b21);
        const uint8_t ex4b9b8b[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe3, 0xc1};
        RegRelJmp(0x4b9b8b, ex4b9b8b, 8, 5, &hk_rb_4b9b8b, 0x90, 0x4b9ba8);
        const uint8_t ex4b9ca2[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe3, 0xc1};
        RegRelJmp(0x4b9ca2, ex4b9ca2, 8, 5, &hk_rb_4b9ca2, 0x90, 0x4b9cb8);
        const uint8_t ex4b9002[10] = {0x8b, 0x4d, 0x98, 0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe1};
        RegRelJmp(0x4b9002, ex4b9002, 10, 5, &hk_rb_4b9002, 0x90, 0x4b9022);
        const uint8_t ex4b90e3[8] = {0x8b, 0x4d, 0x98, 0x8b, 0xd8, 0xb8, 0x4f, 0xec};
        RegRelJmp(0x4b90e3, ex4b90e3, 8, 5, &hk_rb_4b90e3, 0x90, 0x4b90fe);
        const uint8_t ex4b9171[10] = {0x8b, 0x4d, 0x98, 0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe1};
        RegRelJmp(0x4b9171, ex4b9171, 10, 5, &hk_rb_4b9171, 0x90, 0x4b918a);
        const uint8_t ex4b9238[10] = {0x8b, 0x4d, 0x98, 0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe1};
        RegRelJmp(0x4b9238, ex4b9238, 10, 5, &hk_rb_4b9238, 0x90, 0x4b9251);
        const uint8_t ex4b7bf2[10] = {0x8b, 0x4d, 0xac, 0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe1};
        RegRelJmp(0x4b7bf2, ex4b7bf2, 10, 5, &hk_rb_4b7bf2, 0x90, 0x4b7c12);
        const uint8_t ex4b7d4d[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe1, 0xc1};
        RegRelJmp(0x4b7d4d, ex4b7d4d, 8, 5, &hk_rb_4b7d4d, 0x90, 0x4b7d63);
        const uint8_t ex4b7e1b[8] = {0x8b, 0x4d, 0xac, 0xb8, 0x4f, 0xec, 0xc4, 0x4e};
        RegRelJmp(0x4b7e1b, ex4b7e1b, 8, 5, &hk_rb_4b7e1b, 0x90, 0x4b7e34);
        const uint8_t ex4b3e47[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe7, 0xc1};
        RegRelJmp(0x4b3e47, ex4b3e47, 8, 5, &hk_rb_4b3e47, 0x90, 0x4b3e6b);
        const uint8_t ex4af6e1[10] = {0x8b, 0x8d, 0x5c, 0xff, 0xff, 0xff, 0xb8, 0x4f, 0xec, 0xc4};
        RegRelJmp(0x4af6e1, ex4af6e1, 10, 5, &hk_rb_4af6e1, 0x90, 0x4af704);
        const uint8_t ex4b5813[8] = {0xb8, 0x4f, 0xec, 0xc4, 0x4e, 0xf7, 0xe7, 0xc1};
        RegRelJmp(0x4b5813, ex4b5813, 8, 5, &hk_rb_4b5813, 0x90, 0x4b5832);
        const uint8_t ex4b58d9[6] = {0xf7, 0xe7, 0xc1, 0xea, 0x02, 0x6b};
        RegRelJmp(0x4b58d9, ex4b58d9, 6, 5, &hk_rb_4b58d9, 0x90, 0x4b58ec);
        RegRelJmp(0x4b5957, ex4b58d9, 6, 5, &hk_rb_4b5957, 0x90, 0x4b596a);
        const uint8_t ex4ad2d8[8] = {0x8b, 0x45, 0xac, 0x33, 0xd2, 0x8d, 0x44, 0x38};
        RegRelJmp(0x4ad2d8, ex4ad2d8, 8, 5, &hk_rb_4ad2d8, 0x90, 0x4ad2ef);
        const uint8_t ex4ae11c[8] = {0x8b, 0x45, 0xac, 0x33, 0xd2, 0x83, 0xc0, 0x03};
        RegRelJmp(0x4ae11c, ex4ae11c, 8, 5, &hk_rb_4ae11c, 0x90, 0x4ae132);
        RegRelJmp(0x4ae14d, ex4ae11c, 8, 5, &hk_rb_4ae14d, 0x90, 0x4ae163);
        const uint8_t ex4ae27c[6] = {0x8b, 0x45, 0xac, 0x40, 0x33, 0xd2};
        RegRelJmp(0x4ae27c, ex4ae27c, 6, 5, &hk_rb_4ae27c, 0x90, 0x4ae2a5);
        const uint8_t ex4ae2f9[8] = {0x8b, 0x45, 0xac, 0x33, 0xd2, 0x83, 0xc0, 0x02};
        RegRelJmp(0x4ae2f9, ex4ae2f9, 8, 5, &hk_rb_4ae2f9, 0x90, 0x4ae324);
        const uint8_t ex4ae39c[8] = {0x8b, 0x45, 0xac, 0x33, 0xd2, 0xbf, 0x0d, 0x00};
        RegRelJmp(0x4ae39c, ex4ae39c, 8, 5, &hk_rb_4ae39c, 0x90, 0x4ae3b4);
    }

    // 8 submenu fade pct blocks
    {
        const uint8_t exEdi[8] = {0x8b, 0x47, 0x04, 0xbe, 0x64, 0x00, 0x00, 0x00};
        const uint8_t exEbx[8] = {0x8b, 0x43, 0x04, 0xbe, 0x64, 0x00, 0x00, 0x00};
        RegRelJmp(0x4af68a, exEdi, 8, 5, &hk_subFade_4af68a, 0x90, 0x4af6ab);
        RegRelJmp(0x4b3df4, exEbx, 8, 5, &hk_subFade_4b3df4, 0x90, 0x4b3e15);
        RegRelJmp(0x4b57b1, exEbx, 8, 5, &hk_subFade_4b57b1, 0x90, 0x4b57d2);
        RegRelJmp(0x4b29a0, exEdi, 8, 5, &hk_subFade_4b29a0, 0x90, 0x4b2a13);
        RegRelJmp(0x4b8f4d, exEbx, 8, 5, &hk_subFade_4b8f4d, 0x90, 0x4b8fb1);

        const uint8_t ex4b99fc[8] = {0xbe, 0x64, 0x00, 0x00, 0x00, 0x83, 0xf8, 0x08};
        RegRelJmp(0x4b99fc, ex4b99fc, 8, 5, &hk_subFade_4b99fc, 0x90, 0x4b9a5e);

        const uint8_t ex4b7b54[8] = {0x8b, 0x47, 0x04, 0x89, 0x77, 0x68, 0xbe, 0x64};
        RegRelJmp(0x4b7b54, ex4b7b54, 8, 5, &hk_subFade_4b7b54, 0x90, 0x4b7b7e);

        const uint8_t ex4b1b87[10] = {0x8b, 0x43, 0x04, 0xbe, 0x64, 0x00, 0x00, 0x00, 0xc7, 0x45};
        RegRelJmp(0x4b1b87, ex4b1b87, 10, 5, &hk_subFade_4b1b87, 0x90, 0x4b1c1b);
    }

    // Pause slide, Pause X, PauseConfirm, EndLevel flash/fade, Pause skips
    {
        RegU32(0x58cf4c, 0x4ad100, reinterpret_cast<uint32_t>(&PauseRenderWrap_Impl));

        const uint8_t exOnEnter[5] = {0xe8, 0x63, 0x7a, 0xfe, 0xff};
        RegRelCall(0x4ae468, exOnEnter, 5, 5, reinterpret_cast<void*>(&PauseOnEnter_Impl));

        const uint8_t exClose[7] = {0xc7, 0x46, 0x08, 0x04, 0x00, 0x00, 0x00};
        RegRelCall(0x4aca3d, exClose, 7, 7, &hk_pauseStartClose);
        RegRelCall(0x4acb9f, exClose, 7, 7, &hk_pauseStartClose);

        const uint8_t exScissor[5] = {0xe8, 0xf8, 0x8e, 0xf5, 0xff};
        RegRelCall(0x4ad1d3, exScissor, 5, 5, reinterpret_cast<void*>(&PauseSetScissor_Impl));

        const uint8_t exStrip[5] = {0xe8, 0x32, 0x8f, 0xfe, 0xff};
        RegRelCall(0x4ad139, exStrip, 5, 5, reinterpret_cast<void*>(&PauseDrawStrip_Impl));

        const uint8_t readyTick = static_cast<uint8_t>(kPauseOpenReadyTick);
        const uint8_t exReadyEnter[4] = {0x83, 0x7e, 0x04, 0x05};
        const uint8_t rpReadyEnter[4] = {0x83, 0x7e, 0x04, readyTick};
        RegBytes(0x4acd74, exReadyEnter, rpReadyEnter, 4);

        const uint8_t exReadyInc[3] = {0x83, 0xf8, 0x05};
        const uint8_t rpReadyInc[3] = {0x83, 0xf8, readyTick};
        RegBytes(0x4acd99, exReadyInc, rpReadyInc, 3);

        const uint8_t exReadyHit[4] = {0x83, 0x79, 0x04, 0x05};
        const uint8_t rpReadyHit[4] = {0x83, 0x79, 0x04, readyTick};
        RegBytes(0x4ace36, exReadyHit, rpReadyHit, 4);

        const uint8_t exPs[8] = {0x8b, 0x57, 0x04, 0x33, 0xdb, 0x33, 0xc0, 0x83};
        RegRelJmp(0x4ad147, exPs, 8, 5, &hk_pauseSmoothSlideY, 0x90, 0x4ad1a0);

        const uint8_t exP0x[8] = {0x8b, 0x48, 0x4c, 0xf3, 0x0f, 0x10, 0x0d, 0x74};
        RegRelJmp(0x4ad1fa, exP0x, 8, 5, &hk_pauseSmoothX_P0, 0x90, 0x4ad20e);

        const uint8_t exP1x[8] = {0x8b, 0x47, 0x4c, 0xf3, 0x0f, 0x10, 0x0d, 0x74};
        RegRelJmp(0x4ad48b, exP1x, 8, 5, &hk_pauseSmoothX_P1, 0x90, 0x4ad4a9);

        const uint8_t exP0S[13] = {0x81, 0x7f, 0x4c, 0x40, 0x01, 0x00, 0x00, 0x0f, 0x84, 0x62, 0x02, 0x00, 0x00};
        RegRelJmp(0x4ad1dd, exP0S, 13, 13, &hk_pauseP0Skip, 0x90);

        const uint8_t exP1S[9] = {0x39, 0x5f, 0x4c, 0x0f, 0x84, 0xf9, 0x0a, 0x00, 0x00};
        RegRelJmp(0x4ad45f, exP1S, 9, 9, &hk_pauseP1Skip, 0x90);

        const uint8_t exPc[8] = {0x8b, 0x46, 0x04, 0x83, 0xc4, 0x14, 0xbb, 0xd4};
        RegRelJmp(0x4ae793, exPc, 8, 5, &hk_pauseConfirmSmooth, 0x90, 0x4ae7e2);

        const uint8_t exPcF2[10] = {0x3b, 0xc7, 0x7c, 0x0f, 0x6b, 0xc0, 0x64, 0x99, 0x83, 0xe2};
        RegRelJmp(0x4ae9a3, exPcF2, 10, 5, &hk_pauseConfirmFade2, 0x90, 0x4ae9de);

        const uint8_t exPcB1[12] = {0x8b, 0x0d, 0x70, 0x87, 0x5f, 0x00, 0x6a, 0x00, 0xe8, 0xf0, 0x72, 0xf5};
        RegRelJmp(0x4aeae3, exPcB1, 12, 5, &hk_pauseConfirmBar1, 0x90, 0x4aeb47);

        const uint8_t exPcB2[12] = {0x8b, 0x53, 0x28, 0x8b, 0x4b, 0x58, 0x0f, 0xbf, 0x71, 0x08, 0x83, 0xea};
        RegRelJmp(0x4aeb5a, exPcB2, 12, 5, &hk_pauseConfirmBar2, 0x90, 0x4aeb83);

        const uint8_t exEf[8] = {0x8b, 0x46, 0x3c, 0x83, 0xc4, 0x04, 0x83, 0xf8};
        RegRelJmp(0x4a99de, exEf, 8, 5, &hk_endFlashAlpha, 0x90, 0x4a9a0b);

        const uint8_t exEfd[8] = {0x8b, 0x46, 0x40, 0x53, 0x57, 0xbb, 0x64, 0x00};
        RegRelJmp(0x4a9a5f, exEfd, 8, 5, &hk_endFadePct, 0x90, 0x4a9a86);
    }
}
