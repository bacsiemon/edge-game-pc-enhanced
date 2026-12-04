#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

using namespace edgemod;

static float    g_etRemTmp       = 0.0f;
static float    g_etTicksTmp     = 0.0f;
static uint32_t g_hudMatOrig[16]{};

// ------------------------------------------------------------------
// WorldScreen HUD flash, rainbow triangle, Toast, Minimap
// ------------------------------------------------------------------
static uint8_t __cdecl HudFlashSmooth_Impl(uint8_t* ws, void* renderer, uint8_t* outRgba) {
    int32_t cur = *reinterpret_cast<int32_t*>(ws + 0x211c);
    if (cur <= 0) return 0;
    float eff = static_cast<float>(cur);
    if (g_wsPtr == ws) {
        eff -= g_uiAlpha;
        if (eff < 0.0f) eff = 0.0f;
        if (eff > 3.0f) eff = 3.0f;
    }
    float alphaF = (eff > 2.0f) ? ((eff - 2.0f) * 100.0f + 100.0f) : (eff * 50.0f);
    if (alphaF < 0.0f) alphaF = 0.0f;
    if (alphaF > 200.0f) alphaF = 200.0f;
    int32_t alphaU8 = static_cast<int32_t>(std::lrint(alphaF));
    if (alphaU8 <= 0) return 0;

    Game_SetBlend(renderer, 1);
    uint32_t rb = CalcSmoothRainbow(GetSmoothWsFrame(ws), 1.0f);
    uint32_t col = Game_ColorLerp(rb, 0xffffff, 0x4b);
    outRgba[0] = static_cast<uint8_t>((col >> 16) & 0xff);
    outRgba[1] = static_cast<uint8_t>((col >> 8) & 0xff);
    outRgba[2] = static_cast<uint8_t>(col & 0xff);
    outRgba[3] = static_cast<uint8_t>(alphaU8);
    return 1;
}

static void __declspec(naked) hk_hudFlashSmooth() {
    __asm {
        lea eax, [ebp - 0x8]
        push eax
        push ebx
        push edi
        call HudFlashSmooth_Impl
        add esp, 12
        test al, al
        je hfs_skip
        mov eax, 0x47b4ea
        jmp eax
    hfs_skip:
        mov eax, 0x47b507
        jmp eax
    }
}

static void __cdecl HudRainbowSmooth_Impl(const uint8_t* ws, uint32_t* outRgb, int32_t* outAlpha) {
    float fFrame = GetSmoothWsFrame(ws);
    *outRgb = CalcSmoothRainbow(fFrame, 10.0f);
    float mod200 = std::fmod(fFrame, 200.0f);
    if (mod200 < 0.0f) mod200 += 200.0f;
    float tri = (mod200 < 100.0f) ? mod200 : (200.0f - mod200);
    *outAlpha = static_cast<int32_t>(std::lrint(tri * 0.5f)) + 200;
}

static void __declspec(naked) hk_hudRainbowSmooth() {
    __asm {
        sub esp, 8
        lea eax, [esp + 4]
        push eax
        lea eax, [esp + 4]
        push eax
        push edi
        call HudRainbowSmooth_Impl
        add esp, 12
        pop ecx // rgb
        pop eax // alpha
        mov edx, 0x47b5af
        jmp edx
    }
}

static void __cdecl ToastRenderSmooth_Impl(const uint8_t* toast) {
    bool active = (g_wsPtr != nullptr && toast == (g_wsPtr + 0x2158));
    if (*reinterpret_cast<const int32_t*>(toast + 0x34) <= 0) {
        if (!active || g_wsPrevTst34 <= 0 || g_wsPrevTst2b == 0) return;
    }
    uint32_t cur2b = toast[0x2b];
    float smAlpha = static_cast<float>(cur2b);
    if (active && cur2b != g_wsPrevTst2b) {
        smAlpha = static_cast<float>(g_wsPrevTst2b)
                + static_cast<float>(static_cast<int32_t>(cur2b) - static_cast<int32_t>(g_wsPrevTst2b)) * g_uiAlpha;
    }
    smAlpha = std::clamp(smAlpha, 0.0f, 255.0f);
    int32_t mainAlpha = static_cast<int32_t>(std::lrint(smAlpha));
    if (mainAlpha <= 0) return;
    int32_t shadowAlpha = static_cast<int32_t>(std::lrint(smAlpha * (170.0f / 255.0f)));

    uint8_t fg[4] = {toast[0x28], toast[0x29], toast[0x2a], static_cast<uint8_t>(mainAlpha)};
    if (active && *reinterpret_cast<const int32_t*>(g_wsPtr + 0x218c) > 0) {
        uint8_t* sm = GetScreenMgr();
        uint32_t state = (sm != nullptr) ? *reinterpret_cast<const uint32_t*>(sm + 0x50) : 0u;
        if (state == 0x11u || state == 0x12u) {
            uint32_t rb = CalcSmoothRainbow(GetVisualWsFrame(g_wsPtr), 1.0f);
            fg[0] = static_cast<uint8_t>((rb >> 16) & 0xffu);
            fg[1] = static_cast<uint8_t>((rb >> 8) & 0xffu);
            fg[2] = static_cast<uint8_t>(rb & 0xffu);
        }
    }

    int32_t curX = *reinterpret_cast<const int32_t*>(toast + 0x1c);
    int32_t curY = *reinterpret_cast<const int32_t*>(toast + 0x20);
    int32_t scale = *reinterpret_cast<const int32_t*>(toast + 0x24);

    float tx = 0.0f;
    float ty = 0.0f;
    if (active && g_wsPrevTst34 > 0) {
        int32_t dx = curX - g_wsPrevTstX;
        int32_t dy = curY - g_wsPrevTstY;
        if (dx > -200 && dx < 200 && dy > -200 && dy < 200 && (dx != 0 || dy != 0)) {
            float invA = 1.0f - g_uiAlpha;
            tx = -static_cast<float>(dx) * invA;
            ty = static_cast<float>(dy) * invA;
        }
    }

    ScopedUiMatrixTranslate matGuard(tx, ty);
    const EdgeWString* textWs = reinterpret_cast<const EdgeWString*>(toast);
    uint32_t* pTextCol = reinterpret_cast<uint32_t*>(0x5f4268);
    if (shadowAlpha > 0) {
        const uint8_t* bg = reinterpret_cast<const uint8_t*>(0x5f88e0);
        uint32_t shCol = static_cast<uint32_t>(bg[0])
                       | (static_cast<uint32_t>(bg[1]) << 8)
                       | (static_cast<uint32_t>(bg[2]) << 16)
                       | (static_cast<uint32_t>(shadowAlpha) << 24);
        *pTextCol = shCol;
        Game_DrawText(textWs, curX + 3, curY + 3, scale, scale, 0, 0, 0x18);
    }

    uint32_t mainCol = static_cast<uint32_t>(fg[0])
                     | (static_cast<uint32_t>(fg[1]) << 8)
                     | (static_cast<uint32_t>(fg[2]) << 16)
                     | (static_cast<uint32_t>(fg[3]) << 24);
    *pTextCol = mainCol;
    Game_DrawText(textWs, curX, curY, scale, scale, 0, 0, 0x18);
}

static void __declspec(naked) hk_toastRenderSmooth() {
    __asm {
        push esi
        call ToastRenderSmooth_Impl
        add esp, 4
        mov eax, 0x49540a
        jmp eax
    }
}


// ------------------------------------------------------------------
// 3. WorldScreen HUD Edge Time & Instructions Demo
// ------------------------------------------------------------------
static void __cdecl HudTimerSetup_Impl(const uint8_t* ws, int32_t slot, int32_t xInt, int32_t yInt, float aspect, uint8_t* ebpFrame) {
    int32_t curT = *reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x78);
    *reinterpret_cast<int32_t*>(ebpFrame - 0xc) = 5;
    float effT = static_cast<float>(curT);
    if (g_extWsPtr == ws && g_wsPrevEc[slot] != 0) {
        int32_t prevT = g_wsPrevEt[slot];
        int32_t d = curT - prevT;
        if (d >= 0 && d <= 2) {
            effT = static_cast<float>(prevT) + static_cast<float>(d) * g_uiAlpha;
        }
    }
    g_etTicksTmp = effT;

    float bounceF = 5.0f;
    if (curT > 10) {
        float rem = std::fmod(effT + 0.0001f, 22.0f);
        if (rem < 0.0f) rem = 0.0f;
        if (rem < 1.0f) bounceF = 8.0f;
        else if (rem < 2.0f) bounceF = 8.0f - (rem - 1.0f);
        else if (rem < 3.0f) bounceF = 7.0f - (rem - 2.0f) * 2.0f;
    }

    float xF = static_cast<float>(xInt);
    float yF = static_cast<float>(yInt);
    if (g_extWsPtr == ws) {
        float invA = 1.0f - g_uiAlpha;
        if (g_wsPrevEc[slot] != 0) {
            xF -= static_cast<float>(*reinterpret_cast<const int32_t*>(ws + slot * 8 + 0x2148) - g_wsPrevX[slot]) * invA;
            yF -= static_cast<float>(*reinterpret_cast<const int32_t*>(ws + slot * 8 + 0x214c) - g_wsPrevY[slot]) * invA;
        } else {
            yF += static_cast<float>(*reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x80)) * invA;
        }
    }
    yF = -yF;

    float s = bounceF / 5.0f;
    float* mat = reinterpret_cast<float*>(ebpFrame - 0x5c);
    std::memset(mat, 0, 64);
    mat[0] = 1.0f; mat[5] = 1.0f; mat[10] = 1.0f; mat[15] = 1.0f;
    mat[12] = xF; mat[13] = yF;
    std::memcpy(g_hudMatOrig, mat, 64);

    float adj = (s - 1.0f) * aspect;
    mat[0] = s;
    mat[5] = s;
    mat[12] = xF + 2.0f * adj;
    mat[13] = yF + 20.0f * adj;

    void* mstack = GetMatrixStack();
    *reinterpret_cast<void**>(ebpFrame - 0x18) = mstack;
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(mstack);
    reinterpret_cast<void(__thiscall*)(void*, void*)>(0x41f520)(mstack, mat);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
}

static void __declspec(naked) hk_hudTimerSetup() {
    __asm {
        push ebp
        push DWORD PTR [ebp - 0x4]
        push ebx
        push DWORD PTR [ebp - 0x8]
        push DWORD PTR [ebp + 0x8]
        push esi
        call HudTimerSetup_Impl
        add esp, 24
        ret
    }
}

static void __cdecl HudTimerDigitsAndColor_Impl(
    const uint8_t* ws, int32_t slot, int32_t* outSec, int32_t* outCs, uint32_t* outCol
) {
    float t = g_etTicksTmp + 0.0001f;
    int32_t sec = static_cast<int32_t>(t / 22.0f);
    *outSec = sec;
    float rem = t - static_cast<float>(sec) * 22.0f;
    if (rem < 0.0f) rem = 0.0f;
    g_etRemTmp = rem;
    int32_t cs = static_cast<int32_t>((rem * 100.0f) / 22.0f);
    if (cs > 99) cs = 99;
    *outCs = cs;

    uint32_t col = CalcSmoothRainbow(GetVisualWsFrame(ws), 1.0f);
    if (slot == 1 && ws[0x48] != 0) {
        float pulse = 0.5f - 0.5f * std::cos(GetVisualWsFrame(ws) * 0.25f);
        col = Game_ColorLerp(0x999999u, 0xaaaaaau, ClampPct0_100(pulse * 100.0f));
    }
    if (*reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x78) != 0x55da && rem < 1.0f) {
        col = Game_ColorLerp(0xffffff, col, ClampPct0_100(rem * 100.0f));
    }
    *outCol = col;
}

} // namespace

namespace edgemod {

void __cdecl GetEdgeTimerSmoothState(
    const uint8_t* ws, int32_t slot, float* outEffTicks, float* outEffRise, uint32_t* outRgb
) {
    if (ws == nullptr || slot < 0 || slot > 1) {
        if (outEffTicks) *outEffTicks = 0.0f;
        if (outEffRise)  *outEffRise  = 0.0f;
        if (outRgb)      *outRgb      = 0xffffffu;
        return;
    }

    int32_t curT = *reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x78);
    float effT = static_cast<float>(curT);
    if (g_extWsPtr == ws && g_wsPrevEc[slot] != 0) {
        int32_t prevT = g_wsPrevEt[slot];
        int32_t d = curT - prevT;
        if (d >= 0 && d <= 2) {
            effT = static_cast<float>(prevT) + static_cast<float>(d) * g_uiAlpha;
        }
    }

    int32_t curRise = *reinterpret_cast<const int32_t*>(ws + slot * 4 + 0x80);
    float effRise = static_cast<float>(curRise);
    if (g_extWsPtr == ws) {
        int32_t prevRise = (g_wsPrevEc[slot] != 0) ? g_wsPrevEr[slot] : 0;
        int32_t dRise = curRise - prevRise;
        if (dRise >= -2 && dRise <= 2) {
            effRise = static_cast<float>(prevRise) + static_cast<float>(dRise) * g_uiAlpha;
        }
    }

    float t = effT + 0.0001f;
    int32_t sec = static_cast<int32_t>(t / 22.0f);
    float rem = t - static_cast<float>(sec) * 22.0f;
    if (rem < 0.0f) rem = 0.0f;

    uint32_t col = CalcSmoothRainbow(GetVisualWsFrame(ws), 1.0f);
    if (slot == 1 && ws[0x48] != 0) {
        float pulse = 0.5f - 0.5f * std::cos(GetVisualWsFrame(ws) * 0.25f);
        col = Game_ColorLerp(0x999999u, 0xaaaaaau, ClampPct0_100(pulse * 100.0f));
    }
    if (curT != 0x55da && rem < 1.0f) {
        col = Game_ColorLerp(0xffffffu, col, ClampPct0_100(rem * 100.0f));
    }

    if (outEffTicks) *outEffTicks = effT;
    if (outEffRise)  *outEffRise  = effRise;
    if (outRgb)      *outRgb      = col;
}

} // namespace edgemod

namespace {

static void __declspec(naked) hk_hudTimerDigitsAndColor() {
    __asm {
        sub esp, 8
        lea eax, [esp + 4]
        push eax
        lea eax, [esp + 4]
        push eax
        lea eax, [ebp - 0x8]
        push eax
        push DWORD PTR [ebp + 0x8]
        push esi
        call HudTimerDigitsAndColor_Impl
        add esp, 20
        pop ebx
        pop edi
        ret
    }
}

static void __cdecl HudRestoreMat_Impl(uint8_t* ws, float aspect, uint32_t col, int32_t* outIntAsp) {
    void* mstack = GetMatrixStack();
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f610)(mstack);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(mstack);
    reinterpret_cast<void(__thiscall*)(void*, void*)>(0x41f520)(mstack, g_hudMatOrig);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
    SetSepGlyph();

    int32_t iAsp = static_cast<int32_t>(aspect);
    *outIntAsp = iAsp;
    auto drawDigit = reinterpret_cast<void(__thiscall*)(void*, int32_t, int32_t, int32_t, int32_t, uint32_t, int32_t, int32_t)>(0x479f00);
    if (g_timeFmt != 0) {
        int32_t yOff = static_cast<int32_t>(aspect * 4.0f);
        drawDigit(ws, 0xa, 0, iAsp, yOff, col, 0xff, 0xaa);
    } else {
        double mul = *reinterpret_cast<const double*>(0x579c48);
        int32_t xOff = static_cast<int32_t>(static_cast<double>(aspect) * mul);
        drawDigit(ws, 0xa, xOff, 0, iAsp, col, 0xff, 0xaa);
    }
}

static void __declspec(naked) hk_hudRestoreMat() {
    __asm {
        push ecx
        lea eax, [ebp + 0x8]
        push eax
        push edi
        push DWORD PTR [ebp - 0x4]
        push esi
        call HudRestoreMat_Impl
        add esp, 16
        pop ecx
        movss xmm0, DWORD PTR [ebp - 0x4]
        ret
    }
}

static void __declspec(naked) hk_demoSepPush() {
    __asm {
        push eax
        lea ecx, [esi + 0xa]
        mov eax, 1
        cmp BYTE PTR g_timeFmt, 0
        je dsp_go
        lea ecx, [esi + 0xb]
        mov eax, 4
    dsp_go:
        xchg DWORD PTR [esp + 4], eax
        xchg DWORD PTR [esp], eax
        ret
    }
}

static void __cdecl EdgeDemoSetup_Impl(
    int32_t tick, int32_t* pFrameCol, int32_t* outSec, int32_t* outCs, int32_t* outRemInt
) {
    SetSepGlyph();
    float tF = static_cast<float>(tick);
    if (g_extSubPtr != nullptr && *reinterpret_cast<uint32_t*>(g_extSubPtr) == 0x58d2fc) {
        tF = g_extEffB;
    }
    tF += 0.0001f;
    int32_t sec = static_cast<int32_t>(tF / 22.0f);
    float rem = tF - static_cast<float>(sec) * 22.0f;
    if (rem < 0.0f) rem = 0.0f;
    *outSec = sec;
    *outRemInt = static_cast<int32_t>(rem);
    int32_t cs = static_cast<int32_t>((rem * 100.0f) / 22.0f);
    if (cs > 99) cs = 99;
    *outCs = cs;

    uint32_t col = GetSmoothMenuRainbow(*pFrameCol);
    if (tick != 0x55da && rem < 1.0f) {
        col = Game_ColorLerp(0xffffff, col, ClampPct0_100(rem * 100.0f));
    }
    *pFrameCol = static_cast<int32_t>(col);
}

static void __declspec(naked) hk_edgeDemoSetup() {
    __asm {
        push edi
        mov ebx, ecx
        sub esp, 8
        lea eax, [esp + 4] // remInt
        push eax
        lea eax, [ebp - 0x8]
        push eax           // cs
        lea eax, [esp + 8] // sec
        push eax
        lea eax, [ebp + 0x14]
        push eax
        push DWORD PTR [ebp + 0x10]
        call EdgeDemoSetup_Impl
        add esp, 20
        pop edi
        pop esi
        mov eax, 0x47a341
        jmp eax
    }
}


} // namespace

void RegisterUiSmoothWorldHud() {
    // WorldScreen flash, rainbow triangle, Toast
    {
        const uint8_t exHf[9] = {0x83, 0xbf, 0x1c, 0x21, 0x00, 0x00, 0x00, 0x0f, 0x8e};
        RegRelJmp(0x47b45c, exHf, 9, 5, &hk_hudFlashSmooth, 0x90, 0x47b4ea);

        const uint8_t exHr[8] = {0x8b, 0x47, 0x04, 0x33, 0xd2, 0xb9, 0x82, 0x00};
        RegRelJmp(0x47b531, exHr, 8, 5, &hk_hudRainbowSmooth, 0x90, 0x47b5af);

        const uint8_t exTst[8] = {0x83, 0x7e, 0x34, 0x00, 0x0f, 0x8e, 0x89, 0x00};
        RegRelJmp(0x495377, exTst, 8, 5, &hk_toastRenderSmooth, 0x90, 0x4953c1);
    }

    // WorldScreen HUD Edge Time & Instructions Demo
    {
        const uint8_t exHts[7] = {0x8b, 0x44, 0xbe, 0x78, 0x83, 0xf8, 0x0a};
        RegRelCall(0x47ac9c, exHts, 7, 0x47ad55 - 0x47ac9c, &hk_hudTimerSetup);

        const uint8_t exHtd[6] = {0x8b, 0x44, 0x8e, 0x78, 0x99, 0xb9};
        RegRelCall(0x47ad62, exHtd, 6, 0x47adde - 0x47ad62, &hk_hudTimerDigitsAndColor);

        const uint8_t exHrm[10] = {0xf3, 0x0f, 0x10, 0x45, 0xfc, 0x68, 0xaa, 0x00, 0x00, 0x00};
        RegRelCall(0x47af27, exHrm, 10, 0x47af5a - 0x47af27, &hk_hudRestoreMat);

        const uint8_t exEds[8] = {0x8b, 0x75, 0x10, 0xb8, 0xe9, 0xa2, 0x8b, 0x2e};
        RegRelJmp(0x47a2d8, exEds, 8, 5, &hk_edgeDemoSetup, 0x90, 0x47a341);

        const uint8_t exDsp[5] = {0x6a, 0x01, 0x8d, 0x4e, 0x0a};
        RegRelCall(0x47a43e, exDsp, 5, 5, &hk_demoSepPush);

    }
}
