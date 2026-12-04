#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

using namespace edgemod;

static float g_debNrSubFracX = 0.0f;

static inline void StoreRgbaBytes(uint8_t* dst, uint32_t rgb) {
    dst[0] = static_cast<uint8_t>((rgb >> 16) & 0xff);
    dst[1] = static_cast<uint8_t>((rgb >> 8) & 0xff);
    dst[2] = static_cast<uint8_t>(rgb & 0xff);
    dst[3] = 0xff;
}

// ------------------------------------------------------------------
// 2. DebriefMenu (Stages 1..15)
// ------------------------------------------------------------------
static float GetDebEff44(const uint8_t* deb) {
    return (g_extSubPtr == deb) ? g_extEffA : static_cast<float>(*reinterpret_cast<const int32_t*>(deb + 0x44));
}

static uint32_t __cdecl DebTitleRb_Impl(const uint8_t* deb, int32_t exitFadePct) {
    uint32_t rb = CalcSmoothRainbow(GetDebEff44(deb), 1.0f);
    return Game_ColorLerp(0xffffff, rb, exitFadePct);
}
static void __declspec(naked) hk_debTitleRb() {
    __asm {
        push ebx
        push esi
        call DebTitleRb_Impl
        add esp, 8
        add esp, 0x14
        mov edx, 0x4a9b45
        jmp edx
    }
}

static uint32_t __cdecl DebColorStage_Impl(
    const uint8_t* deb, uint8_t* ebpFrame, int32_t startTick, uint32_t targetCol,
    bool whiteEnter, int32_t rbOff, int32_t exitFadePct
) {
    float eff = GetDebEff44(deb);
    uint32_t tgt = targetCol;
    if (tgt == 0) {
        tgt = CalcSmoothRainbow(eff + static_cast<float>(rbOff), 1.0f);
    }
    uint32_t finalCol = tgt;
    if (*reinterpret_cast<const int32_t*>(deb + 0x8) < 0) {
        int32_t fadePct = static_cast<int32_t>(std::lrint((eff - static_cast<float>(startTick)) * 20.0f));
        if (fadePct < 100) {
            if (fadePct < 0) fadePct = 0;
            uint32_t fromCol = whiteEnter ? 0xffffff : 0x3b3b3b;
            finalCol = Game_ColorLerp(fromCol, tgt, fadePct);
        }
    }
    uint32_t outRgb = Game_ColorLerp(0xffffff, finalCol, exitFadePct);
    StoreRgbaBytes(ebpFrame - 0xdc, outRgb);
    return outRgb;
}

static uint32_t __cdecl DebNrScale_Impl(const uint8_t* deb, int32_t* outScale) {
    g_debNrSubFracX = 0.0f;
    float eff = GetDebEff44(deb);
    if (eff < 14.0f) eff = 14.0f;
    if (eff > 19.0f) eff = 19.0f;
    *outScale = static_cast<int32_t>(std::lrint(((19.0f - eff) / 5.0f) * 40960.0f)) + 0x1000;
    return *reinterpret_cast<const uint32_t*>(0x589ddc);
}
static void __declspec(naked) hk_debNrScale() {
    __asm {
        sub esp, 4
        push esp
        push DWORD PTR [ebp - 0xec]
        call DebNrScale_Impl
        add esp, 8
        pop esi
        ret
    }
}

static int32_t __cdecl CalcDebNrMarqueeDelta(const uint8_t* deb, int32_t width) {
    if (width <= 0) {
        g_debNrSubFracX = 0.0f;
        return 0;
    }
    double eff = static_cast<double>(GetDebEff44(deb));
    double f = eff * 4.0 - 76.0;
    if (f <= 0.0) {
        g_debNrSubFracX = 0.0f;
        return 0;
    }
    double rem = std::fmod(f, static_cast<double>(width));
    if (rem < 0.0) rem += static_cast<double>(width);
    double fl = std::floor(rem);
    g_debNrSubFracX = static_cast<float>(rem - fl);
    int32_t d = static_cast<int32_t>(fl);
    if (d < 0) d = 0;
    if (d >= width) d %= width;
    return d;
}

static int __cdecl DebNrDrawText_Impl(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int shadowFlag, int a7, int alignFlags
) {
    ScopedUiMatrixTranslate matGuard(-g_debNrSubFracX, 0.0f);
    return Game_DrawText(ws, x, y, scaleX, scaleY, shadowFlag, a7, alignFlags);
}

static void __declspec(naked) hk_debNrMarquee() {
    __asm {
        mov DWORD PTR [ebp - 0xdc], ecx
        lea edi, [eax + 0xa]
        cmp DWORD PTR [edx + 0x44], 19
        jl dnm_skip
        push ecx
        push edx
        call CalcDebNrMarqueeDelta
        add esp, 8
        sub edi, eax
    dnm_skip:
        mov eax, 0x4aaf37
        jmp eax
    }
}

static int32_t __cdecl DebRankSlideX_Impl(const uint8_t* deb) {
    float eff = GetDebEff44(deb);
    if (eff < 25.0f) eff = 25.0f;
    if (eff > 30.0f) eff = 30.0f;
    return static_cast<int32_t>(std::lrint(((eff - 30.0f) / 5.0f) * 145.0f));
}

static int32_t __cdecl DebBoxHeight_Impl(const uint8_t* deb) {
    float eff = GetDebEff44(deb);
    float t = eff - 34.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 5.0f) t = 5.0f;
    int32_t h = static_cast<int32_t>(std::lrint((t / 5.0f) * 119.0f));
    return h < 10 ? 10 : h;
}

static int32_t __cdecl DebBarWidth_Impl(const uint8_t* deb) {
    float eff = GetDebEff44(deb);
    float t = eff - 35.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 7.0f) t = 7.0f;
    int32_t full = (static_cast<int32_t>(*reinterpret_cast<const uint8_t*>(0x5f91e8)) << 15) + 10;
    return static_cast<int32_t>(std::lrint((t / 7.0f) * static_cast<float>(full)));
}

static void __cdecl DebRankStamp_Impl(const uint8_t* deb, int32_t* outEsi, int32_t* outSy, int32_t* outEdiPct) {
    float eff = GetDebEff44(deb);
    if (eff > 43.0f) eff = 43.0f;
    if (eff < 42.0f) eff = 42.0f;
    float t = eff - 38.0f; // [4.0, 5.0]
    *outEsi = static_cast<int32_t>(t);
    float norm = t / 5.0f;
    int32_t sy = static_cast<int32_t>(std::lrint(norm * 28672.0f));
    int32_t minSy = 0x1000 / static_cast<int32_t>(*reinterpret_cast<const uint8_t*>(0x5f91e9));
    if (sy < minSy) sy = minSy;
    *outSy = sy;
    *outEdiPct = ClampPct0_100(norm * 100.0f);
}

static void __cdecl DebRankOverlay_Impl(const uint8_t* deb, uint8_t* ebpFrame, int32_t exitFadePct, int32_t ediVal) {
    float eff = GetDebEff44(deb);
    const uint8_t* rankPtr = *reinterpret_cast<const uint8_t* const*>(ebpFrame - 0xf8);
    uint32_t rank = *reinterpret_cast<const uint32_t*>(rankPtr + 0x114);
    int32_t cur8 = *reinterpret_cast<const int32_t*>(deb + 0x8);
    if (rank < 4) {
        if (cur8 >= 0 || *reinterpret_cast<const int32_t*>(deb + 0x44) < 43) {
            *reinterpret_cast<uint32_t*>(ebpFrame - 0xe0) = 0xff000000u;
            return;
        }
        static const uint8_t kRankP[4] = {50, 20, 8, 2};
        float p = static_cast<float>(kRankP[rank]);
        float t = eff - 43.0f;
        if (t < 0.0f) t = 0.0f;
        float ph = std::fmod(t, p);
        if (ph < 0.0f) ph += p;
        float norm = (ph / p) * 2.0f;
        if (norm > 1.0f) norm = 2.0f - norm;
        uint32_t col = Game_ColorLerp(0, 0xffffff, ClampPct0_100(norm * 100.0f));
        StoreRgbaBytes(ebpFrame - 0xe0, col);
        return;
    }
    int32_t rbOff = *reinterpret_cast<const int32_t*>(ebpFrame - 0xf4);
    int32_t pct = exitFadePct;
    if (cur8 < 0) {
        ++rbOff;
        pct = ediVal;
    }
    uint32_t rb = CalcSmoothRainbow(eff + static_cast<float>(rbOff), 1.0f);
    uint32_t col = Game_ColorLerp(0, rb, pct);
    StoreRgbaBytes(ebpFrame - 0xe0, col);
}

static int32_t __cdecl DebBtnQuadAlpha_Impl(const uint8_t* deb, int32_t exitPct) {
    float eff = GetDebEff44(deb);
    float pct = (eff - 41.0f) * 20.0f;
    if (*reinterpret_cast<const int32_t*>(deb + 0x8) >= 0) {
        pct = static_cast<float>(exitPct);
    } else {
        if (pct < 0.0f) pct = 0.0f;
        if (pct > 100.0f) pct = 100.0f;
    }
    return static_cast<int32_t>(std::lrint((pct * pct * 255.0f) / 10000.0f));
}

static uint32_t __cdecl DebriefFillExitRgba_Impl(const uint8_t* deb, uint8_t* ebpFrame) {
    int32_t alpha = CalcSubExitOverlayAlpha_Impl(deb);
    const uint8_t* bg = reinterpret_cast<const uint8_t*>(0x5f88e0);
    ebpFrame[-0xe0] = bg[0];
    ebpFrame[-0xdf] = bg[1];
    ebpFrame[-0xde] = bg[2];
    ebpFrame[-0xdd] = static_cast<uint8_t>(alpha);
    return reinterpret_cast<uint32_t>(GetScreenMgr());
}

// Debrief Stage 2..13 naked bridges
static void __declspec(naked) hk_debColor_4a9bdd() {
    __asm {
        push ebx
        push 1
        push 1
        push 0
        push 1
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        mov edx, 0x4a9c9f
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4a9cf5() {
    __asm {
        push ebx
        push 2
        push 1
        push 0
        push 2
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        mov edx, 0x4a9db0
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4a9e80() {
    __asm {
        cmp eax, 3
        jl dc_4a9e80_skip
        push ebx
        push 0
        push 1
        push 0x3b3b3b
        push 3
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        mov edx, 0x4a9f24
        jmp edx
    dc_4a9e80_skip:
        mov edx, 0x4a9ff7
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4a9ff7() {
    __asm {
        cmp DWORD PTR [esi + 0x44], 4
        jl dc_4a9ff7_skip
        push ebx
        push 0
        push 1
        push 0xa1a1a1
        push 4
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        mov ecx, DWORD PTR [ebp - 0xdc]
        mov DWORD PTR [ebp - 0xe0], ecx
        mov edx, 0x4aa0bc
        jmp edx
    dc_4a9ff7_skip:
        mov edx, 0x4aa227
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4aa227() {
    __asm {
        mov eax, DWORD PTR [ebp - 0xec]
        cmp DWORD PTR [eax + 0x44], 5
        jl dc_4aa227_skip
        push ebx
        push 0
        push 1
        push 0xa1a1a1
        push 5
        push ebp
        push eax
        call DebColorStage_Impl
        add esp, 28
        mov edx, 0x4aa2d6
        jmp edx
    dc_4aa227_skip:
        mov edx, 0x4aa6db
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4aa401() {
    __asm {
        push ebx
        push edi
        push 1
        push 0
        push 5
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        inc edi
        mov DWORD PTR [ebp - 0xf4], edi
        mov edx, 0x4aa5ab
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4aa50d() {
    __asm {
        push ebx
        push 0
        push 1
        push 0xa1a1a1
        push 5
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        mov edx, 0x4aa5ab
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4aa6db() {
    __asm {
        mov eax, DWORD PTR [ebp - 0xec]
        cmp DWORD PTR [eax + 0x44], 6
        jl dc_4aa6db_skip
        push ebx
        push edi
        push 1
        push 0
        push 6
        push ebp
        push eax
        call DebColorStage_Impl
        add esp, 28
        mov ecx, DWORD PTR [ebp - 0xdc]
        mov DWORD PTR [ebp - 0xf0], ecx
        mov edx, 0x4aa7eb
        jmp edx
    dc_4aa6db_skip:
        mov edx, 0x4aaa64
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4aa87f() {
    __asm {
        push ebx
        push 0
        push 1
        push 0x3b3b3b
        push 6
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        mov ecx, DWORD PTR [ebp - 0xdc]
        mov DWORD PTR [ebp - 0xf0], ecx
        mov edx, 0x4aa943
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4aadbf() {
    __asm {
        mov ecx, DWORD PTR [ebp - 0xec]
        cmp DWORD PTR [ecx + 0x44], 14
        jl dc_4aadbf_skip
        push ebx
        push edi
        push 1
        push 0
        push 14
        push ebp
        push ecx
        call DebColorStage_Impl
        add esp, 28
        mov ecx, DWORD PTR [ebp - 0xdc]
        mov DWORD PTR [ebp - 0xe0], ecx
        mov edx, 0x4aaebe
        jmp edx
    dc_4aadbf_skip:
        mov edx, 0x4ab00e
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4ab722() {
    __asm {
        cmp eax, 39
        jl dc_4ab722_skip
        push ebx
        push 0
        push 1
        push 0x3b3b3b
        push 39
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebColorStage_Impl
        add esp, 28
        mov ecx, DWORD PTR [ebp - 0xdc]
        mov DWORD PTR [ebp - 0xe0], ecx
        mov edx, 0x4ab7c5
        jmp edx
    dc_4ab722_skip:
        mov edx, 0x4ab93a
        jmp edx
    }
}
static void __declspec(naked) hk_debColor_4ab93f() {
    __asm {
        mov edx, DWORD PTR [ebp - 0xec]
        cmp DWORD PTR [edx + 0x44], 40
        jl dc_4ab93f_skip
        push ebx
        push 0
        push 1
        push 0x3b3b3b
        push 40
        push ebp
        push edx
        call DebColorStage_Impl
        add esp, 28
        mov ecx, DWORD PTR [ebp - 0xdc]
        mov DWORD PTR [ebp - 0xe0], ecx
        mov edx, 0x4ab9ed
        jmp edx
    dc_4ab93f_skip:
        mov edx, 0x4abc65
        jmp edx
    }
}

static void __declspec(naked) hk_debRankSlideX() {
    __asm {
        cmp eax, 25
        jl drs_skip
        push DWORD PTR [ebp - 0xec]
        call DebRankSlideX_Impl
        add esp, 4
        mov esi, eax
        push ebx
        push 0x3b3b3b
        push 0xffffff
        mov edx, 0x4aac1b
        jmp edx
    drs_skip:
        mov edx, 0x4aadad
        jmp edx
    }
}
static void __declspec(naked) hk_debBoxHeight() {
    __asm {
        cmp DWORD PTR [eax + 0x44], 34
        jl dbh_skip
        push eax
        call DebBoxHeight_Impl
        add esp, 4
        mov esi, eax
        mov edx, 0x4ab04a
        jmp edx
    dbh_skip:
        mov edx, 0x4ab5a1
        jmp edx
    }
}
static void __declspec(naked) hk_debBarWidth() {
    __asm {
        push DWORD PTR [ebp - 0xec]
        call DebBarWidth_Impl
        add esp, 4
        mov edx, 0x4ab152
        jmp edx
    }
}
static void __declspec(naked) hk_debRankStamp() {
    __asm {
        sub esp, 12
        lea eax, [esp + 8]
        push eax
        lea eax, [esp + 8]
        push eax
        lea eax, [esp + 8]
        push eax
        push DWORD PTR [ebp - 0xec]
        call DebRankStamp_Impl
        add esp, 16
        pop esi
        pop ecx
        pop edi
        mov DWORD PTR [ebp - 0xdc], ecx
        mov eax, 0x4ab201
        jmp eax
    }
}
static void __declspec(naked) hk_debRankOverlay() {
    __asm {
        push edi
        push ebx
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebRankOverlay_Impl
        add esp, 16
        mov edx, DWORD PTR [ebp - 0xec]
        cmp DWORD PTR [edx + 0x8], 0
        jge dro_done
        mov ebx, edi
    dro_done:
        mov eax, 0x4ab480
        jmp eax
    }
}
static void __declspec(naked) hk_debBtnQuadAlpha() {
    __asm {
        push ebx
        push DWORD PTR [ebp - 0xec]
        call DebBtnQuadAlpha_Impl
        add esp, 8
        mov ebx, eax
        xor edi, edi
        xor esi, esi
        mov eax, 0x4abcd1
        jmp eax
    }
}
static void __declspec(naked) hk_debBtnRainbow() {
    __asm {
        mov edx, DWORD PTR [ebp - 0x104]
        lea eax, [esi + edx + 3]
        push eax
        call GetSmoothSlotRainbow
        add esp, 4
        mov edx, eax
        mov eax, 0x4abd10
        jmp eax
    }
}
static void __declspec(naked) hk_debriefFillExitRgba() {
    __asm {
        push ebp
        push DWORD PTR [ebp - 0xec]
        call DebriefFillExitRgba_Impl
        add esp, 8
        mov edx, 0x4abea9
        jmp edx
    }
}


} // namespace

void RegisterUiSmoothDebrief() {
    // DebriefMenu Stages 1..15
    {
        const uint8_t exS1[6] = {0x8b, 0x46, 0x44, 0x99, 0xb9, 0x0d};
        RegRelJmp(0x4a9b24, exS1, 6, 5, &hk_debTitleRb, 0x90, 0x4a9b45);

        const uint8_t exS2[6] = {0x83, 0x7e, 0x08, 0x00, 0x7c, 0x34};
        RegRelJmp(0x4a9bdd, exS2, 6, 5, &hk_debColor_4a9bdd, 0x90, 0x4a9c9f);
        const uint8_t exS3[6] = {0x83, 0x7e, 0x08, 0x00, 0xb9, 0x0d};
        RegRelJmp(0x4a9cf5, exS3, 6, 5, &hk_debColor_4a9cf5, 0x90, 0x4a9db0);
        const uint8_t exS4[6] = {0x83, 0xf8, 0x03, 0x0f, 0x8c, 0x6e};
        RegRelJmp(0x4a9e80, exS4, 6, 5, &hk_debColor_4a9e80, 0x90, 0x4a9f24);
        const uint8_t exS5[6] = {0x8b, 0x76, 0x44, 0x83, 0xfe, 0x04};
        RegRelJmp(0x4a9ff7, exS5, 6, 5, &hk_debColor_4a9ff7, 0x90, 0x4aa0bc);
        const uint8_t exS6a[8] = {0x8b, 0x85, 0x14, 0xff, 0xff, 0xff, 0x8b, 0x48};
        RegRelJmp(0x4aa227, exS6a, 8, 5, &hk_debColor_4aa227, 0x90, 0x4aa2d6);
        const uint8_t exS6bP[8] = {0x83, 0x78, 0x08, 0x00, 0x8b, 0x40, 0x44, 0x7c};
        RegRelJmp(0x4aa401, exS6bP, 8, 5, &hk_debColor_4aa401, 0x90, 0x4aa5ab);
        const uint8_t exS6bN[6] = {0x83, 0x78, 0x08, 0x00, 0x7c, 0x38};
        RegRelJmp(0x4aa50d, exS6bN, 6, 5, &hk_debColor_4aa50d, 0x90, 0x4aa5ab);
        const uint8_t exS7a[8] = {0x8b, 0x85, 0x14, 0xff, 0xff, 0xff, 0x8b, 0x40};
        RegRelJmp(0x4aa6db, exS7a, 8, 5, &hk_debColor_4aa6db, 0x90, 0x4aa7eb);
        const uint8_t exS7b[6] = {0x83, 0x79, 0x08, 0x00, 0x7c, 0x44};
        RegRelJmp(0x4aa87f, exS7b, 6, 5, &hk_debColor_4aa87f, 0x90, 0x4aa943);
        const uint8_t exS8a[8] = {0x8b, 0x8d, 0x14, 0xff, 0xff, 0xff, 0x8b, 0x41};
        RegRelJmp(0x4aadbf, exS8a, 8, 5, &hk_debColor_4aadbf, 0x90, 0x4aaebe);
        const uint8_t exS13a[6] = {0x83, 0xf8, 0x27, 0x0f, 0x8c, 0x0f};
        RegRelJmp(0x4ab722, exS13a, 6, 5, &hk_debColor_4ab722, 0x90, 0x4ab7c5);
        const uint8_t exS13b[8] = {0x8b, 0x95, 0x14, 0xff, 0xff, 0xff, 0x8b, 0x42};
        RegRelJmp(0x4ab93f, exS13b, 8, 5, &hk_debColor_4ab93f, 0x90, 0x4ab9ed);

        const uint8_t exNrS[6] = {0x83, 0xf8, 0x13, 0x7e, 0x05, 0xb8};
        RegRelCall(0x4aaece, exNrS, 6, 0x4aaeff - 0x4aaece, &hk_debNrScale);

        const uint8_t exNrM[8] = {0x83, 0x7a, 0x44, 0x13, 0x89, 0x8d, 0x24, 0xff};
        RegRelJmp(0x4aaf17, exNrM, 8, 5, &hk_debNrMarquee, 0x90, 0x4aaf37);

        const uint8_t exNrDt1[5] = {0xe8, 0xee, 0xbc, 0xff, 0xff};
        RegRelCall(0x4aaf8d, exNrDt1, 5, 5, reinterpret_cast<void*>(&DebNrDrawText_Impl));
        const uint8_t exNrDt2[5] = {0xe8, 0x8d, 0xbc, 0xff, 0xff};
        RegRelCall(0x4aafee, exNrDt2, 5, 5, reinterpret_cast<void*>(&DebNrDrawText_Impl));

        const uint8_t exRsx[9] = {0x83, 0xf8, 0x19, 0x0f, 0x8c, 0xc2, 0x01, 0x00, 0x00};
        RegRelJmp(0x4aabe2, exRsx, 9, 5, &hk_debRankSlideX, 0x90, 0x4aac1b);
        const uint8_t exDbh[6] = {0x8b, 0x40, 0x44, 0x83, 0xf8, 0x22};
        RegRelJmp(0x4ab014, exDbh, 6, 5, &hk_debBoxHeight, 0x90, 0x4ab04a);
        const uint8_t exDbw[7] = {0x0f, 0xb6, 0x35, 0xe8, 0x91, 0x5f, 0x00};
        RegRelJmp(0x4ab12c, exDbw, 7, 5, &hk_debBarWidth, 0x90, 0x4ab152);
        const uint8_t exDrs[6] = {0x83, 0xf9, 0x2b, 0x7e, 0x05, 0xb9};
        RegRelJmp(0x4ab197, exDrs, 6, 5, &hk_debRankStamp, 0x90, 0x4ab201);
        const uint8_t exDro[10] = {0x8b, 0x85, 0x14, 0xff, 0xff, 0xff, 0x83, 0x78, 0x08, 0x00};
        RegRelJmp(0x4ab33d, exDro, 10, 5, &hk_debRankOverlay, 0x90, 0x4ab480);
        const uint8_t exBqa[6] = {0x39, 0x79, 0x08, 0x7d, 0x22, 0x83};
        RegRelJmp(0x4abc79, exBqa, 6, 5, &hk_debBtnQuadAlpha, 0x90, 0x4abcd1);
        const uint8_t exBrb[6] = {0x8b, 0x95, 0xfc, 0xfe, 0xff, 0xff};
        RegRelJmp(0x4abcef, exBrb, 6, 5, &hk_debBtnRainbow, 0x90, 0x4abd0b);
        const uint8_t exExD[7] = {0x0f, 0xb6, 0x15, 0xe0, 0x88, 0x5f, 0x00};
        RegRelJmp(0x4abe4f, exExD, 7, 5, &hk_debriefFillExitRgba, 0x90, 0x4abea9);
    }
}
