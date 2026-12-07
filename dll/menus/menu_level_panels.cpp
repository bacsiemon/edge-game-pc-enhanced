#include "config/mod_state.h"
#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

using namespace edgemod;

static inline uint32_t RgbToRgbaOpaque(uint32_t rgb) {
    return ((rgb & 0xff0000u) >> 16) | (rgb & 0x00ff00u) | ((rgb & 0x0000ffu) << 16) | 0xff000000u;
}

static uint8_t __stdcall LevelSelectTileFlag_Impl(int mode, int idx) {
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr) {
        uint8_t* lvlInfo = reinterpret_cast<uint8_t*(__thiscall*)(void*, int, int)>(0x4a4620)(sm + 0x24c, mode, idx);
        if (lvlInfo != nullptr) {
            int32_t levelId = *reinterpret_cast<int32_t*>(lvlInfo + 0x3c);
            uint8_t* saveInfo = reinterpret_cast<uint8_t*(__thiscall*)(void*, int32_t)>(0x4920e0)(sm + 0x298, levelId);
            if (saveInfo != nullptr && saveInfo[0] != 0) {
                return 2; // unlocked & completed (raised white tile)
            }
        }
    }
    return 1; // unlocked & not played (raised white/#BFBFBF diagonal tile when unselected)
}

static uint8_t __stdcall LevelSelectTileDotCount_Impl(int mode, int idx) {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || mode < 0 || (mode > 2 && !IsCustomLevelType(mode))) return 0;
    if (!reinterpret_cast<uint8_t(__thiscall*)(void*, int, int)>(0x4a45d0)(sm + 0x24c, mode, idx)) return 0;
    const uint8_t* lvlInfo = reinterpret_cast<const uint8_t*(__thiscall*)(void*, int, int)>(0x4a4620)(sm + 0x24c, mode, idx);
    if (lvlInfo == nullptr) return 0;
    int32_t levelId = *reinterpret_cast<const int32_t*>(lvlInfo + 0x3c);
    const uint8_t* saveInfo = reinterpret_cast<const uint8_t*(__thiscall*)(void*, int32_t)>(0x4920e0)(sm + 0x298, levelId);
    if (saveInfo == nullptr || saveInfo[0] == 0) return 0;

    int32_t bestRank    = *reinterpret_cast<const int32_t*>(saveInfo + 0x0c);
    int32_t bestPrisms  = *reinterpret_cast<const int32_t*>(saveInfo + 0x08);
    int32_t totalPrisms = *reinterpret_cast<const int16_t*>(lvlInfo + 0x70);
    if (bestRank >= 5) return 3;             // S+ rank
    if (bestRank >= 4) return 2;             // S rank
    if (bestPrisms >= totalPrisms) return 1; // All prisms collected
    return 0;
}

static void __cdecl LsTileInnerQuad_Impl(
    uint8_t* ls, int32_t tileIdx, const uint8_t* ebpFrame,
    int32_t innerX, int32_t innerY, int32_t w, int32_t h, const uint8_t* innerRgba
) {
    uint8_t drawRgba[4] = {innerRgba[0], innerRgba[1], innerRgba[2], innerRgba[3]};
    bool isHovered = false;
    uint32_t hoverRainbowRgb = 0xffffffu;

    const bool isFocusedHover = IsMenuInputKeyboardMode()
        ? (tileIdx == *reinterpret_cast<const int32_t*>(ls + 0x38))
        : (tileIdx == GetLevelSelectHoveredTile());
    if (ls != nullptr &&
        *reinterpret_cast<const int32_t*>(ls + 4) >= 8 &&
        *reinterpret_cast<const int32_t*>(ls + 8) < 0 &&
        isFocusedHover) {
        isHovered = true;
        int32_t frame = *reinterpret_cast<const int32_t*>(ebpFrame - 0x54);
        hoverRainbowRgb = GetSmoothSlowMenuRainbow(frame);
        if (drawRgba[0] == 0xffu && drawRgba[1] == 0xffu && drawRgba[2] == 0xffu) {
            uint32_t subtleRgb = Game_ColorLerp(0xffffffu, hoverRainbowRgb, 25);
            drawRgba[0] = static_cast<uint8_t>((subtleRgb >> 16) & 0xffu);
            drawRgba[1] = static_cast<uint8_t>((subtleRgb >> 8) & 0xffu);
            drawRgba[2] = static_cast<uint8_t>(subtleRgb & 0xffu);
        }
    }

    Game_DrawQuad(innerX, innerY, w, h, drawRgba);

    if (isHovered) {
        int32_t frame = *reinterpret_cast<const int32_t*>(ebpFrame - 0x54);
        Game_DrawRainbowRectBorder(frame, innerX - 2, innerY - 2, w + 4, h + 4, 2, 255);
    }

    if (ls == nullptr || tileIdx < 0 || tileIdx >= *reinterpret_cast<int32_t*>(ls + 0x18)) return;
    const uint8_t* tileFlags = *reinterpret_cast<const uint8_t* const*>(ls + 0x4c);
    if (tileFlags == nullptr || tileFlags[tileIdx * 2] != 1) return;

    // Unlocked & not played: draw lower-right diagonal #BFBFBF triangle inside the 30x30 inner square.
    // [ebp-0x74] holds #BFBFBF already faded by LevelSelect::render's enter/exit fadePct (esi).
    uint32_t triRgb = *reinterpret_cast<const uint32_t*>(ebpFrame - 0x74);

    // If this tile is in its post-selection rainbow trail fade ([ls+4] >= 8 && [ls+8] < 0 and innerRgba != white),
    // blend triRgb toward flashColors[tileIdx] at the same ratio as innerRgba for a seamless transition.
    if (*reinterpret_cast<int32_t*>(ls + 0x4) >= 8 &&
        *reinterpret_cast<int32_t*>(ls + 0x8) < 0 &&
        (innerRgba[0] != 0xffu || innerRgba[1] != 0xffu || innerRgba[2] != 0xffu)) {
        const uint32_t* colors = *reinterpret_cast<const uint32_t* const*>(ls + 0x30);
        if (colors != nullptr) {
            uint32_t flashCol = colors[tileIdx];
            int fr = static_cast<int>((flashCol >> 16) & 0xffu);
            int fg = static_cast<int>((flashCol >> 8) & 0xffu);
            int fb = static_cast<int>(flashCol & 0xffu);
            int dr = 255 - fr, dg = 255 - fg, db = 255 - fb;
            int maxD = dr, curD = 255 - static_cast<int>(innerRgba[0]);
            if (dg > maxD) { maxD = dg; curD = 255 - static_cast<int>(innerRgba[1]); }
            if (db > maxD) { maxD = db; curD = 255 - static_cast<int>(innerRgba[2]); }
            if (maxD > 0 && curD > 0) {
                int pct = (curD * 100 + maxD / 2) / maxD;
                if (pct > 100) pct = 100;
                triRgb = Game_ColorLerp(triRgb, flashCol, pct);
            }
        }
    } else if (isHovered) {
        triRgb = Game_ColorLerp(triRgb, hoverRainbowRgb, 25);
    }

    uint8_t triRgba[4] = {
        static_cast<uint8_t>((triRgb >> 16) & 0xffu),
        static_cast<uint8_t>((triRgb >> 8) & 0xffu),
        static_cast<uint8_t>(triRgb & 0xffu),
        0xffu
    };

    float xL = static_cast<float>(innerX);
    float xR = static_cast<float>(innerX + w);
    float yT = static_cast<float>(innerY);
    float yB = static_cast<float>(innerY + h);
    Game_DrawTriangle(xR, yT, xR, yB, xL, yB, triRgba, triRgba, triRgba);
}

static void __declspec(naked) hk_lsTileInnerQuad() {
    __asm {
        // Entry stack: [esp+0]=ret (0x4b8252), [esp+4]=innerX, [esp+8]=innerY,
        //              [esp+12]=w, [esp+16]=h, [esp+20]=innerRgba.
        // Each push shifts esp down by 4, so [esp+20] walks innerRgba -> h -> w -> innerY -> innerX.
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push ebp
        push ebx
        push edi
        call LsTileInnerQuad_Impl
        add esp, 32
        ret
    }
}

static void __declspec(naked) hk_lsScrollTotalH() {
    __asm {
        add ecx, 5
        mov eax, ecx
        cdq
        mov edi, 6
        idiv edi
        imul edi, eax, 0x2d
        mov eax, 0x4b61ff
        jmp eax
    }
}

static void __declspec(naked) hk_lsScrollSelY() {
    __asm {
        mov eax, DWORD PTR [esi + 0x38]
        cdq
        mov ecx, 6
        idiv ecx
        mov ecx, eax
        imul eax, eax, 0x2d
        mov edx, 0x4b621d
        jmp edx
    }
}

static void __declspec(naked) hk_lsScrollbarMaxH() {
    __asm {
        add ecx, 5
        mov eax, ecx
        cdq
        mov edi, 6
        idiv edi
        imul edi, eax, 0x2d
        mov eax, 0x4b6498
        jmp eax
    }
}

static void __declspec(naked) hk_lsHitTestTileXY() {
    __asm {
        mov eax, esi
        cdq
        mov ecx, 6
        idiv ecx
        imul eax, eax, 0x2d
        sub eax, DWORD PTR [edi + 0x50]
        mov ecx, DWORD PTR [ebp - 0x4]
        lea ecx, [eax + ecx + 0xac]
        imul edx, edx, 0x2d
        mov eax, DWORD PTR [ebp - 0x8]
        lea eax, [edx + eax + 0x38]
        mov edx, ecx
        mov ecx, 0x4b66a2
        jmp ecx
    }
}

static void __declspec(naked) hk_lsRenderTileXY() {
    __asm {
        push edi
        call GetSmoothLevelSelectScrollY
        add esp, 4
        push eax
        mov eax, ebx
        cdq
        mov ecx, 6
        idiv ecx
        pop ecx
        imul eax, eax, 0x2d
        sub eax, ecx
        mov ecx, DWORD PTR [ebp - 0x48]
        lea eax, [eax + ecx + 0xaa]
        imul edx, edx, 0x2d
        mov ecx, DWORD PTR [ebp - 0x4c]
        lea ecx, [edx + ecx + 0x36]
        mov edx, 0x4b80c1
        jmp edx
    }
}

static void __declspec(naked) hk_lsPrismDotY() {
    __asm {
        mov eax, DWORD PTR [edi + 0x3c]
        movsx eax, WORD PTR [eax + 0x70]
        cmp eax, 10
        jle single_row
        lea eax, [ecx + edx + 0x6d]
        jmp done
    single_row:
        lea eax, [ecx + edx + 0x75]
    done:
        mov ecx, DWORD PTR [ebp - 0x4c]
        mov edx, 0x4b874a
        jmp edx
    }
}

static int32_t __cdecl GetPauseHeaderCoverH() {
    return 0x53 + GetPauseContentShiftY();
}

static void __declspec(naked) hk_pauseHdrResetSlideY() {
    __asm {
        call GetPauseHeaderCoverH
        lea edx, [ebp - 0x40]
        push edx
        push eax
        xor esi, esi
        mov ecx, DWORD PTR [ebp - 0x44]
        mov edx, DWORD PTR [ebp - 0x48]
        mov eax, 0x4ae267
        jmp eax
    }
}

static void __declspec(naked) hk_pauseP0HitY() {
    __asm {
        push 0x4ace62
        push eax
        push ecx
        push edx
        call GetPauseContentShiftY
        lea esi, [eax + 0x55]
        pop edx
        pop ecx
        pop eax
        ret
    }
}

static void __declspec(naked) hk_pauseP2HitY() {
    __asm {
        push 0x4ac88a
        push eax
        push ecx
        push edx
        call GetPauseContentShiftY
        pop edx
        lea edx, [edx + eax + 0x81]
        pop ecx
        pop eax
        ret
    }
}

static void __cdecl RenderPauseHeaderTimerAndPrisms_Impl(uint8_t* ebpFrame) {
    if (ebpFrame == nullptr) return;
    const uint8_t* ws        = *reinterpret_cast<const uint8_t* const*>(ebpFrame - 0x64);
    const uint8_t* level     = *reinterpret_cast<const uint8_t* const*>(ebpFrame - 0x5c);
    const uint8_t* pauseMenu = *reinterpret_cast<const uint8_t* const*>(ebpFrame - 0x58);
    int32_t xBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x48);
    int32_t yBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x44);
    int32_t frame = *reinterpret_cast<const int32_t*>(ebpFrame - 0x54);

    EdgeWString pauseWs;
    Game_GetLocalizedWString(&pauseWs, 0x15);
    int pauseW = MeasureTextWidth(&pauseWs, 0x3000, 0);
    pauseWs.free_if_heap();

    int lvlW = 0;
    if (pauseMenu != nullptr) {
        const auto* lvlWs = reinterpret_cast<const EdgeWString*>(pauseMenu + 0x24);
        lvlW = MeasureTextWidth(lvlWs, 0x8000, 0);
    }

    constexpr int kMaxPrismGridW = 10 * 12 + 9 * 6; // 174
    int leftRight = xBase + 2 + (std::max)(pauseW, lvlW);
    int rightEdge = xBase + 362;
    int rightLeft = std::clamp(leftRight + 14, rightEdge - kMaxPrismGridW, rightEdge - 140);
    int timerW = rightEdge - rightLeft;

    if (ws == nullptr || level == nullptr) {
        RenderPauseHeaderTimer(rightLeft, yBase + 18, timerW);
        return;
    }

    int32_t collected = *reinterpret_cast<const int32_t*>(ws + 0x11c);
    int32_t total = *reinterpret_cast<const int16_t*>(level + 0x7c);
    if (total <= 0) {
        RenderPauseHeaderTimer(rightLeft, yBase + 18, timerW);
        return;
    }

    if (total <= 20) {
        const bool twoRows = (total > 10);
        RenderPauseHeaderTimer(rightLeft, yBase + (twoRows ? 6 : 8), timerW);

        int cols = twoRows ? 10 : total;
        int gridW = cols * 12 + (cols - 1) * 6;
        int gridLeft = rightEdge - gridW;
        int yTop = twoRows ? (yBase + 56) : (yBase + 60);
        for (int i = 0; i < total; ++i) {
            int r = i / 10;
            int c = i % 10;
            uint32_t rgb = (i < collected) ? GetSmoothMenuRainbow(frame - i) : 0x7d7d7du;
            uint32_t rgba = RgbToRgbaOpaque(rgb);
            Game_DrawQuad(gridLeft + c * 18, yTop + r * 16, 12, 12, &rgba);
        }
        return;
    }

    RenderPauseHeaderTimer(rightLeft, yBase + 8, timerW);

    wchar_t wbuf[32];
    EdgeWString wsTxt;
    edgemod::FormatPrismRatioWstr(collected, total, wbuf, 32, &wsTxt);
    int tw = MeasureTextWidth(&wsTxt, 0x2000, 1);

    int centerY = yBase + 65;

    uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
    uint32_t savedCol = *pFontCol;

    uint32_t rainbowRgb = GetSmoothMenuRainbow(frame);
    uint32_t iconRgba = RgbToRgbaOpaque((collected > 0) ? rainbowRgb : 0x7d7d7du);
    Game_DrawQuad(rightEdge - tw - 18, centerY - 6, 12, 12, &iconRgba);

    *pFontCol = RgbToRgbaOpaque((collected >= total) ? rainbowRgb : 0xffffffu);
    Game_DrawText(&wsTxt, rightEdge, centerY, 0x2000, 0x2000, 1, 0, 0x0a);

    *pFontCol = savedCol;
}

static void __declspec(naked) hk_pausePrismGridOrCount() {
    __asm {
        mov DWORD PTR [ebp - 0x5c], eax
        pushad
        push ebp
        call RenderPauseHeaderTimerAndPrisms_Impl
        add esp, 4
        popad
        mov eax, 0x4ae412
        jmp eax
    }
}

static void __cdecl RenderLevelSelectPrismCount_Impl(uint8_t* ls, uint8_t* ebpFrame, int32_t fadePct) {
    if (ls == nullptr || ebpFrame == nullptr) return;
    const uint8_t* lvlInfo = *reinterpret_cast<const uint8_t* const*>(ls + 0x3c);
    const uint8_t* saveInfo = *reinterpret_cast<const uint8_t* const*>(ls + 0x40);
    if (lvlInfo == nullptr) return;
    int32_t total = *reinterpret_cast<const int16_t*>(lvlInfo + 0x70);
    int32_t collected = (saveInfo != nullptr) ? *reinterpret_cast<const int32_t*>(saveInfo + 0x8) : 0;

    int32_t xBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x4c);
    int32_t yBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x48);
    int32_t frame = *reinterpret_cast<const int32_t*>(ebpFrame - 0x54);
    int32_t cardSlideX = *reinterpret_cast<const int32_t*>(ebpFrame - 0x58);
    if (cardSlideX < 253) return;

    wchar_t wbuf[32];
    EdgeWString wsTxt;
    edgemod::FormatPrismRatioWstr(collected, total, wbuf, 32, &wsTxt);
    int tw = MeasureTextWidth(&wsTxt, 0x2000, 1);

    int rightX = xBase + 253;
    int centerY = yBase + 0x79;

    uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
    uint32_t savedCol = *pFontCol;

    uint32_t rainbowRgb = GetSmoothMenuRainbow(frame);
    uint32_t rawIconRgb = (collected > 0) ? rainbowRgb : 0x7d7d7du;
    uint32_t iconRgba = RgbToRgbaOpaque(Game_ColorLerp(0xffffffu, rawIconRgb, fadePct));
    Game_DrawQuad(rightX - tw - 16, centerY - 5, 10, 10, &iconRgba);

    uint32_t rawTextRgb = (collected >= total) ? rainbowRgb : 0x3b3b3bu;
    *pFontCol = RgbToRgbaOpaque(Game_ColorLerp(0xffffffu, rawTextRgb, fadePct));
    Game_DrawText(&wsTxt, rightX, centerY, 0x2000, 0x2000, 1, 0, 0x0a);

    *pFontCol = savedCol;
}

static uint32_t DarkenRgb(uint32_t rgb, int darken256) {
    auto scaleChan = [darken256](uint32_t c) -> uint32_t {
        int out = static_cast<int>(c) - ((static_cast<int>(c) * darken256 + 128) >> 8);
        return static_cast<uint32_t>(std::clamp(out, 0, 255));
    };
    uint32_t r = scaleChan((rgb >> 16) & 0xffu);
    uint32_t g = scaleChan((rgb >> 8) & 0xffu);
    uint32_t b = scaleChan(rgb & 0xffu);
    return (r << 16) | (g << 8) | b;
}

static void DrawSolidRectBorder(int x, int y, int w, int h, int thickness, uint32_t rgba) {
    if (w <= 0 || h <= 0 || thickness <= 0) return;
    if (w <= 2 * thickness || h <= 2 * thickness) {
        Game_DrawQuad(x, y, w, h, &rgba);
    } else {
        Game_DrawQuad(x, y, w, thickness, &rgba);
        Game_DrawQuad(x, y + h - thickness, w, thickness, &rgba);
        Game_DrawQuad(x, y + thickness, thickness, h - 2 * thickness, &rgba);
        Game_DrawQuad(x + w - thickness, y + thickness, thickness, h - 2 * thickness, &rgba);
    }
}

// Level Select rank list: panel right of the menu border (next to the score card)
// showing the time required for each rank, S+ .. C (LevelInfo::rankTimes @ +0x5c, 22 Hz ticks).
struct RankTimeParts {
    wchar_t buf[3][16];
    EdgeWString ws[3];
    int segW[3];
    int count;
    int totalW;
};

static void BuildRankTimeParts(uint32_t ticks, int scale, int primeGap, RankTimeParts& out) {
    out.count = 0;
    out.totalW = 0;
    auto pushSeg = [&](const wchar_t* fmt, auto... args) {
        int idx = out.count++;
        int n = std::swprintf(out.buf[idx], 16, fmt, args...);
        if (n < 0) { out.buf[idx][0] = L'\0'; n = 0; }
        std::memset(&out.ws[idx], 0, sizeof(EdgeWString));
        out.ws[idx].ptr = out.buf[idx];
        out.ws[idx].size = static_cast<uint32_t>(n);
        out.ws[idx].cap = 15;
        out.segW[idx] = MeasureTextWidth(&out.ws[idx], scale, 1);
        out.totalW += out.segW[idx];
    };
    if (ticks == 0) {
        pushSeg(L"--");
        return;
    }
    uint32_t secTotal = ticks / 22u;
    uint32_t cs = ((ticks - secTotal * 22u) * 100u) / 22u;
    uint32_t mins = secTotal / 60u;
    uint32_t secs = secTotal % 60u;
    if (g_timeFmt != 0) {
        pushSeg(L"%u:%.2u.%.2u", mins, secs, cs);
        return;
    }
    // At 1x scale (0x1000) with extraX=1, font.bin's `"` strokes fuse into a solid block and
    // ASCII space is 11px wide; render `'` and `''` with crisp 2px gaps between segments.
    pushSeg(L"%u'", mins);
    pushSeg(L"%.2u''", secs);
    pushSeg(L"%.2u", cs);
    out.totalW += 2 * primeGap;
}

// Card fade / slide captured at 0x4b869c (inside the menu scissor); the panel itself is drawn at
// 0x4b8785, after that scissor is popped, so it is not clipped to the menu rectangle.
static int32_t        g_lsRankFade         = -1;
static int32_t        g_lsRankSlide        = 0;
static const uint8_t* g_lsRankAnimLs       = nullptr;
static double         g_lsRankRollStartSec = -1.0;
static bool           g_lsRankWasExiting   = false;

static void __cdecl RenderLevelSelectRankList_Impl(uint8_t* ls, uint8_t* ebpFrame) {
    int32_t fadePct = g_lsRankFade;
    const int32_t cardSlide = g_lsRankSlide;
    g_lsRankFade = -1;
    if (fadePct < 0) return;
    if (ls == nullptr || ebpFrame == nullptr) return;
    const uint8_t* lvlInfo = *reinterpret_cast<const uint8_t* const*>(ls + 0x3c);
    if (lvlInfo == nullptr) return;
    const uint8_t* saveInfo = *reinterpret_cast<const uint8_t* const*>(ls + 0x40);

    int32_t xBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x4c);
    int32_t yBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x48);
    int32_t frame = *reinterpret_cast<const int32_t*>(ebpFrame - 0x54);
    int32_t menuW = *reinterpret_cast<const int32_t*>(0x589ddc);
    fadePct = std::clamp(fadePct, 0, 100);

    const bool isExiting = (*reinterpret_cast<const int32_t*>(ls + 0x8) >= 0);
    if (ls != g_lsRankAnimLs) {
        g_lsRankAnimLs       = ls;
        g_lsRankRollStartSec = -1.0;
        g_lsRankWasExiting   = false;
    }
    if (isExiting) {
        g_lsRankWasExiting = true;
    } else if (g_lsRankWasExiting) {
        g_lsRankWasExiting   = false;
        g_lsRankRollStartSec = -1.0;
    }

    // Continue sliding out right after the score card stops at cardSlide == 271 (rolling widgets).
    constexpr double kRollDurSec = 0.18;
    float rollEase = 0.0f;
    uint8_t alpha = 0;
    if (!isExiting) {
        if (cardSlide < 271) {
            g_lsRankRollStartSec = -1.0;
            return;
        }
        const double nowSec = GetMarqueeTimeSec();
        if (g_lsRankRollStartSec < 0.0) {
            g_lsRankRollStartSec = nowSec;
        }
        const float u = std::clamp(static_cast<float>((nowSec - g_lsRankRollStartSec) / kRollDurSec), 0.0f, 1.0f);
        const float inv = 1.0f - u;
        rollEase = 1.0f - inv * inv * inv; // cubic ease-out carrying score card momentum
        alpha = static_cast<uint8_t>(std::lround(std::clamp(u * 1.4f, 0.0f, 1.0f) * 255.0f));
    } else {
        if (g_lsRankRollStartSec < 0.0) return;
        const double nowSec = GetMarqueeTimeSec();
        const float u = std::clamp(static_cast<float>((nowSec - g_lsRankRollStartSec) / kRollDurSec), 0.0f, 1.0f);
        const float inv = 1.0f - u;
        rollEase = 1.0f - inv * inv * inv;
        const float introA = std::clamp(u * 1.4f, 0.0f, 1.0f);
        alpha = static_cast<uint8_t>(std::lround(introA * (static_cast<float>(fadePct) / 100.0f) * 255.0f));
    }
    if (alpha == 0 || rollEase <= 0.0001f) return;

    // Exact engine rankTimes[0..4] order (S+, S, A, B, C) without sorting, matching
    // WorldScreen::updatePostWin (0x47c8eb..0x47c953) and HUD timer ComputeTimerStats.
    static const wchar_t* const kLabels[5] = {L"S+", L"S", L"A", L"B", L"C"};
    static const uint32_t kRankRgb[5] = {0, 0, 0x55ff77u, 0x55ccffu, 0xffaa33u};
    uint32_t times[5];
    std::memcpy(times, lvlInfo + 0x5c, sizeof(times));

    int32_t bestRank = 0;
    if (saveInfo != nullptr && saveInfo[0] != 0) {
        bestRank = *reinterpret_cast<const int32_t*>(saveInfo + 0xc);
    }

    constexpr int kScale = 0x1000;
    constexpr int kBorder = 2;
    constexpr int kPadX = 8;
    constexpr int kGap = 10;
    constexpr int kPrimeGap = 2;
    constexpr int kRowH = 17;
    constexpr int kPanelH = 0x61; // exact score card height (97px)
    constexpr int kMinPanelW = 0x58; // score card width (88px)

    static bool          s_rankCacheValid = false;
    static uint32_t      s_rankCacheTimes[5]{};
    static uint8_t       s_rankCacheFmt   = 0xffu;
    static RankTimeParts s_rankCacheParts[5]{};
    static EdgeWString   s_rankCacheLws[5]{};
    static int           s_rankCacheLabelW = 0;
    static int           s_rankCacheTimeW  = 0;

    if (!s_rankCacheValid || s_rankCacheFmt != g_timeFmt ||
        std::memcmp(s_rankCacheTimes, times, sizeof(times)) != 0) {
        s_rankCacheLabelW = 0;
        s_rankCacheTimeW  = 0;
        for (int i = 0; i < 5; ++i) {
            BuildRankTimeParts(times[i], kScale, kPrimeGap, s_rankCacheParts[i]);
            s_rankCacheLws[i].set_literal(kLabels[i], static_cast<uint32_t>(std::wcslen(kLabels[i])));
            s_rankCacheLabelW = (std::max)(s_rankCacheLabelW, MeasureTextWidth(&s_rankCacheLws[i], kScale, 1));
            s_rankCacheTimeW  = (std::max)(s_rankCacheTimeW, s_rankCacheParts[i].totalW);
        }
        std::memcpy(s_rankCacheTimes, times, sizeof(times));
        s_rankCacheFmt   = g_timeFmt;
        s_rankCacheValid = true;
    }
    const RankTimeParts* tparts = s_rankCacheParts;
    EdgeWString* lws            = s_rankCacheLws;
    const int labelW            = s_rankCacheLabelW;
    const int timeW             = s_rankCacheTimeW;

    // Exact vertical size & alignment matching the score card (y = yBase + 0x2d, h = 0x61 = 97px).
    const int panelW = (std::max)(kMinPanelW, 2 * (kBorder + kPadX) + timeW + kGap + labelW);
    const int panelH = kPanelH;
    const int menuRight = xBase + menuW + 6;
    constexpr int kPanelGap = 9; // gap outside the expanded right rainbow border
    const int finalX = menuRight + kPanelGap;
    const int panelY = yBase + 0x2d;

    uint8_t* sm = GetScreenMgr();
    int32_t virtW = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x24) : 0;
    if (virtW > 0 && finalX + panelW > virtW) return; // not enough room outside the menu border

    // Roll out from behind the menu's right edge, clipped right of menuRight.
    const int clipW = (virtW > menuRight) ? (virtW - menuRight) : (panelW + kPanelGap + 4);
    ScopedUiScissor clip(menuRight, panelY, clipW, panelH);
    if (clip.empty) return;

    const float slideOff = (1.0f - rollEase) * static_cast<float>(panelW + kPanelGap);
    ScopedUiMatrixTranslate slideTx(-slideOff, 0.0f);

    uint8_t* renderer = GetRenderer();
    if (renderer != nullptr) {
        Game_SetBlend(renderer, 0);
    }

    auto makeRgba = [alpha](uint32_t rgb) -> uint32_t {
        return ((rgb & 0xff0000u) >> 16) | (rgb & 0x00ff00u) | ((rgb & 0x0000ffu) << 16)
             | (static_cast<uint32_t>(alpha) << 24);
    };

    const int innerX = finalX + kBorder;
    const int innerY = panelY + kBorder;
    const int innerW = panelW - 2 * kBorder;
    const int innerH = panelH - 2 * kBorder;

    const uint32_t rainbowRgb = GetSmoothMenuRainbow(frame);
    uint32_t bodyRgba = makeRgba(0xffffffu);

    // Match the score card's rank-tiered 2px outer border.
    if (bestRank >= 5) {
        DrawShadedRainbowRectBorder(frame, finalX, panelY, panelW, panelH, kBorder, alpha);
        if (renderer != nullptr) Game_SetBlend(renderer, 0);
    } else {
        uint32_t borderRgb = (bestRank == 4) ? DarkenRgb(rainbowRgb, 46) : 0x3b3b3bu;
        DrawSolidRectBorder(finalX, panelY, panelW, panelH, kBorder, makeRgba(borderRgb));
    }
    Game_DrawQuad(innerX, innerY, innerW, innerH, &bodyRgba);

    const int firstRowTop = innerY + (innerH - 5 * kRowH) / 2;
    const int firstCy = firstRowTop + kRowH / 2;

    // Highlight the player's achieved rank row with a crisp 1px border (rainbow-pixel for S+,
    // darkened rank color for S/A/B/C).
    if (bestRank >= 1 && bestRank <= 5) {
        const int rowIdx = 5 - bestRank;
        const int rx = innerX + 3;
        const int ry = firstRowTop + rowIdx * kRowH;
        const int rw = innerW - 6;
        const int rh = kRowH;
        if (bestRank >= 5) {
            DrawShadedRainbowRectBorder(frame + 2, rx, ry, rw, rh, 1, alpha);
            if (renderer != nullptr) Game_SetBlend(renderer, 0);
        } else {
            const uint32_t rowRankRgb = (rowIdx < 2) ? rainbowRgb : kRankRgb[rowIdx];
            DrawSolidRectBorder(rx, ry, rw, rh, 1, makeRgba(DarkenRgb(rowRankRgb, 46)));
        }
    }

    uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
    uint32_t savedCol = *pFontCol;
    for (int i = 0; i < 5; ++i) {
        const bool achieved = bestRank >= (5 - i);
        const uint32_t rankRgb = (i < 2) ? rainbowRgb : kRankRgb[i];
        const uint32_t timeRgb = achieved ? 0x3b3b3bu : 0x7d7d7du;
        const int cy = firstCy + i * kRowH;
        // Time aligned left (dark text); font 1 digits are 2px shorter than uppercase letters
        // at the same baseline, so raise by 1px to share the exact horizontal midline with rank text.
        *pFontCol = makeRgba(timeRgb);
        int tx = innerX + kPadX;
        for (int s = 0; s < tparts[i].count; ++s) {
            Game_DrawText(&tparts[i].ws[s], tx, cy - 1, kScale, kScale, 1, 0, 0x06);
            tx += tparts[i].segW[s] + kPrimeGap;
        }
        // Rank aligned right, matching timer rank colors
        *pFontCol = makeRgba(rankRgb);
        Game_DrawText(&lws[i], innerX + innerW - kPadX, cy, kScale, kScale, 1, 0, 0x0a);
    }
    *pFontCol = savedCol;
}

static void __declspec(naked) hk_lsPrismGridOrCount() {
    __asm {
        mov DWORD PTR g_lsRankFade, ebx
        mov eax, DWORD PTR [ebp - 0x58]
        mov DWORD PTR g_lsRankSlide, eax
        mov eax, DWORD PTR [edi + 0x3c]
        xor ecx, ecx
        mov DWORD PTR [ebp - 0x50], ecx
        movsx edx, WORD PTR [eax + 0x70]
        test edx, edx
        jle skip_ls_prisms
        cmp edx, 20
        jle vanilla_ls_prisms
        pushad
        push ebx
        push ebp
        push edi
        call RenderLevelSelectPrismCount_Impl
        add esp, 12
        popad
    skip_ls_prisms:
        mov eax, 0x4b877a
        jmp eax
    vanilla_ls_prisms:
        xor edx, edx
        mov eax, 0x4b86b0
        jmp eax
    }
}

static void __declspec(naked) hk_lsRankListPostScissor() {
    __asm {
        pushad
        push ebp
        push edi
        call RenderLevelSelectRankList_Impl
        add esp, 8
        popad
        push 0
        mov edx, 0x4a7270
        call edx
        mov edx, 0x4b878c
        jmp edx
    }
}

static void __cdecl RenderScoresPrismCount_Impl(
    uint8_t* ebpFrame, int32_t flipScale, int32_t cardCenterRelX, int32_t cardTopRelY
) {
    if (ebpFrame == nullptr) return;
    const uint8_t* entry = *reinterpret_cast<const uint8_t* const*>(ebpFrame - 0x54);
    const uint8_t* scoresMenu = *reinterpret_cast<const uint8_t* const*>(ebpFrame - 0x5c);
    if (entry == nullptr || scoresMenu == nullptr) return;

    int32_t total = *reinterpret_cast<const int32_t*>(entry + 0x78);
    int32_t collected = *reinterpret_cast<const int32_t*>(entry + 0x7c);
    int32_t textFlipScale = *reinterpret_cast<const int32_t*>(ebpFrame - 0x70);
    int32_t xBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x4c);
    int32_t yBase = *reinterpret_cast<const int32_t*>(ebpFrame - 0x48);
    int32_t cardIdx = *reinterpret_cast<const int32_t*>(ebpFrame - 0x50);
    int32_t frame = *reinterpret_cast<const int32_t*>(ebpFrame - 0xa4);
    int32_t exitTimer = *reinterpret_cast<const int32_t*>(scoresMenu + 0x8);

    int centerX = cardCenterRelX + xBase;
    int centerY = cardTopRelY + yBase + 0x3b;

    uint32_t accentRgb = (exitTimer < 0)
        ? GetSmoothMenuRainbow(frame - cardIdx)
        : *reinterpret_cast<const uint32_t*>(ebpFrame - 0x84);
    uint32_t neutralRgb = (exitTimer < 0)
        ? *reinterpret_cast<const uint32_t*>(ebpFrame - 0xa8)
        : ((static_cast<uint32_t>(ebpFrame[-0xa0]) << 16)
           | (static_cast<uint32_t>(ebpFrame[-0x98]) << 8)
           | static_cast<uint32_t>(ebpFrame[-0x78]));

    int iconW = (12 * flipScale) >> 12;
    if (iconW > 0) {
        uint32_t iconRgba = RgbToRgbaOpaque((collected > 0) ? accentRgb : neutralRgb);
        Game_DrawQuad(centerX - iconW / 2, centerY - 19, iconW, 12, &iconRgba);
    }

    if (textFlipScale > 0) {
        wchar_t wbuf[32];
        EdgeWString wsTxt;
        edgemod::FormatPrismRatioWstr(collected, total, wbuf, 32, &wsTxt);
        int baseScaleX = 0x2000;
        int fullW = MeasureTextWidth(&wsTxt, 0x2000, 0);
        if (fullW > 74) {
            baseScaleX = (0x2000 * 74) / fullW;
        }
        int drawScaleX = (textFlipScale * baseScaleX) >> 12;
        if (drawScaleX > 0) {
            uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
            uint32_t savedCol = *pFontCol;
            uint32_t textRgb = (collected >= total)
                ? 0xffffffu
                : *reinterpret_cast<const uint32_t*>(ebpFrame - 0x110);
            *pFontCol = RgbToRgbaOpaque(textRgb);
            Game_DrawText(&wsTxt, centerX, centerY + 10, drawScaleX, 0x2000, 0, 0, 0x03);
            *pFontCol = savedCol;
        }
    }
}

static void __declspec(naked) hk_scoresPrismGridOrCount() {
    __asm {
        mov DWORD PTR [ebp - 0x64], 0
        mov DWORD PTR [ebp - 0x54], eax
        mov ecx, DWORD PTR [eax + 0x78]
        test ecx, ecx
        jle skip_scores_prisms
        cmp ecx, 20
        jle vanilla_scores_prisms
        pushad
        push edi
        push esi
        push ebx
        push ebp
        call RenderScoresPrismCount_Impl
        add esp, 16
        popad
    skip_scores_prisms:
        mov eax, 0x4b0cc7
        jmp eax
    vanilla_scores_prisms:
        mov eax, 0x4b09a5
        jmp eax
    }
}


static int32_t GetLevelSelectBestRank(const uint8_t* ls) {
    if (ls == nullptr) return 0;
    const uint8_t* saveInfo = *reinterpret_cast<const uint8_t* const*>(ls + 0x40);
    if (saveInfo == nullptr) return 0;
    return *reinterpret_cast<const int32_t*>(saveInfo + 0xc);
}

static uint32_t DarkenFadedRgb(uint32_t fadedRgb, const void* darkBorderRgba, int darken256) {
    // Front-end border rgba is ColorLerp(0xf4f4f4, 0x3b3b3b, fadePct), so r = 244 - 185 * fade.
    constexpr int kBg = 0xf4;
    constexpr int kSpan = kBg - 0x3b;
    int rRef = (darkBorderRgba != nullptr) ? static_cast<int>(reinterpret_cast<const uint8_t*>(darkBorderRgba)[0]) : 0x3b;
    int fade256 = std::clamp(((kBg - rRef) * 256 + (kSpan / 2)) / kSpan, 0, 256);
    int wBg = (kBg * (256 - fade256)) >> 8;
    auto darkenChan = [wBg, darken256](int c) -> uint32_t {
        int rawScaled = (std::max)(0, c - wBg);
        int out = c - ((rawScaled * darken256 + 128) >> 8);
        return static_cast<uint32_t>(std::clamp(out, 0, 255));
    };
    uint32_t r = darkenChan((fadedRgb >> 16) & 0xffu);
    uint32_t g = darkenChan((fadedRgb >> 8) & 0xffu);
    uint32_t b = darkenChan(fadedRgb & 0xffu);
    return (r << 16) | (g << 8) | b;
}

static void DrawRainbowHorizLine(int frame, int x, int y, int w, int thickness, int alpha) {
    if (w <= 0 || thickness <= 0 || alpha <= 0) return;
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint8_t* horizArr = *reinterpret_cast<uint8_t**>(sm + 0x58);
    if (horizArr == nullptr) return;
    int16_t count = *reinterpret_cast<const int16_t*>(horizArr + 0x8);
    if (count <= 0) return;
    void* const* textures = *reinterpret_cast<void* const* const*>(horizArr + 0x20);
    if (textures == nullptr) return;
    void* tex = textures[static_cast<uint32_t>(frame) % static_cast<uint32_t>(count)];
    if (tex == nullptr) return;
    uint8_t* renderer = GetRenderer();
    if (renderer != nullptr) Game_SetBlend(renderer, 0);
    reinterpret_cast<void(__thiscall*)(void*, int, int, int, int, int, int, int)>(0x4a7e30)(
        tex, 0, 0, w, thickness, x, y, alpha);
    int shadeAlpha = (alpha * 38 + 127) / 255; // ~15% black tint matching outer rainbow border
    if (shadeAlpha > 0) {
        uint32_t shadeRgba = static_cast<uint32_t>(shadeAlpha) << 24;
        Game_DrawQuad(x, y, w, thickness, &shadeRgba);
    }
    if (renderer != nullptr) Game_SetBlend(renderer, 3);
}

static void __cdecl DrawCardOuterQuadByRank_Impl(
    int32_t bestRank, uint32_t cyclingRgb, int x, int y, int w, int h, const void* rgba
) {
    if (bestRank >= 5) {
        // S+: preserve 2px pixel-rainbow outer border on the exact 88x97 card rect and fade
        // the interior smoothly between #f4f4f4 and #ffffff during menu enter/exit transitions.
        if (w > 4 && h > 4) {
            constexpr int kBg = 0xf4;
            constexpr int kSpan = kBg - 0x3b;
            int rRef = (rgba != nullptr) ? static_cast<int>(reinterpret_cast<const uint8_t*>(rgba)[0]) : 0x3b;
            int fadePct = std::clamp(((kBg - rRef) * 100 + (kSpan / 2)) / kSpan, 0, 100);
            uint32_t fillRgba = RgbToRgbaOpaque(Game_ColorLerp(0xf4f4f4u, 0xffffffu, fadePct));
            Game_DrawQuad(x + 2, y + 2, w - 4, h - 4, &fillRgba);
        }
    } else if (bestRank == 4) {
        // S: solid 2px border & dividers using the smooth cycling S color darkened ~18%.
        uint32_t cycRgba = RgbToRgbaOpaque(DarkenFadedRgb(cyclingRgb, rgba, 46));
        Game_DrawQuad(x, y, w, h, &cycRgba);
    } else {
        Game_DrawQuad(x, y, w, h, rgba);
    }
}

static int g_lsCardRbFrame = 0;
static int g_lsCardRbAlpha = 255;

static void __cdecl DrawLsCardRainbowBorder_Impl(
    const uint8_t* ls, int frame, int x, int y, int w, int h, int /*thickness*/, int alpha
) {
    if (GetLevelSelectBestRank(ls) < 5) return;
    g_lsCardRbFrame = frame;
    g_lsCardRbAlpha = alpha;
    DrawShadedRainbowRectBorder(frame, x + 2, y + 2, w - 4, h - 4, 2, alpha);
}

static void __declspec(naked) hk_lsCardRainbowBorder() {
    __asm {
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [ebp - 0x98]
        call DrawLsCardRainbowBorder_Impl
        add esp, 32
        ret
    }
}

static void __cdecl DrawLsCardOuterQuad_Impl(
    const uint8_t* ls, uint32_t cyclingRgb, int x, int y, int w, int h, const void* rgba
) {
    DrawCardOuterQuadByRank_Impl(GetLevelSelectBestRank(ls), cyclingRgb, x, y, w, h, rgba);
}

static void __declspec(naked) hk_lsCardOuterQuad() {
    __asm {
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [ebp - 0xa0]
        push DWORD PTR [ebp - 0x98]
        call DrawLsCardOuterQuad_Impl
        add esp, 28
        ret
    }
}

static void __cdecl DrawLsCardHeaderAndDividers_Impl(
    const uint8_t* ls, int x, int y, int w, int h, const void* rgba
) {
    Game_DrawQuad(x, y, w, h, rgba);
    if (GetLevelSelectBestRank(ls) >= 5) {
        DrawRainbowHorizLine(g_lsCardRbFrame + 4, x, y + h, w, 2, g_lsCardRbAlpha);
        DrawRainbowHorizLine(g_lsCardRbFrame + 5, x, y + 42, w, 2, g_lsCardRbAlpha);
    }
}

static void __declspec(naked) hk_lsCardHeader() {
    __asm {
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [ebp - 0x98]
        call DrawLsCardHeaderAndDividers_Impl
        add esp, 24
        ret
    }
}

static int g_scCardRbFrame = 0;
static int g_scCardRbAlpha = 255;

static void __cdecl DrawScoresCardRainbowBorder_Impl(
    int32_t bestRank, int32_t flipScale, int32_t centerX,
    int frame, int /*rx*/, int ry, int /*rw*/, int rh, int /*thickness*/, int alpha
) {
    if (bestRank < 5) return;
    int qx = centerX - ((0x2c * flipScale) >> 12);
    int qw = (0x58 * flipScale) >> 12;
    int qy = ry + 2;
    g_scCardRbFrame = frame;
    g_scCardRbAlpha = alpha;
    DrawShadedRainbowRectBorder(frame, qx, qy, qw, rh - 4, 2, alpha);
}

static void __declspec(naked) hk_scoresCardRainbowBorder() {
    __asm {
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        push DWORD PTR [esp + 28]
        mov eax, esi
        add eax, DWORD PTR [ebp - 0x4c]
        push eax
        push ebx
        push DWORD PTR [ebp - 0x9c]
        call DrawScoresCardRainbowBorder_Impl
        add esp, 40
        ret
    }
}

static void __declspec(naked) hk_scoresCardOuterQuad() {
    __asm {
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [ebp - 0x84]
        push DWORD PTR [ebp - 0x9c]
        call DrawCardOuterQuadByRank_Impl
        add esp, 28
        ret
    }
}

static void __cdecl DrawScoresCardHeaderAndDividers_Impl(
    int32_t bestRank, uint8_t isBackFace, int x, int y, int w, int h, const void* rgba
) {
    Game_DrawQuad(x, y, w, h, rgba);
    if (bestRank >= 5) {
        DrawRainbowHorizLine(g_scCardRbFrame + 4, x, y + h, w, 2, g_scCardRbAlpha);
        if (isBackFace == 0) {
            DrawRainbowHorizLine(g_scCardRbFrame + 5, x, y + 42, w, 2, g_scCardRbAlpha);
        }
    }
}

static void __declspec(naked) hk_scoresCardHeader() {
    __asm {
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        movzx eax, BYTE PTR [ebp - 0x91]
        push eax
        push DWORD PTR [ebp - 0x9c]
        call DrawScoresCardHeaderAndDividers_Impl
        add esp, 28
        ret
    }
}

static void __cdecl DrawScoresCardWhiteCell_Impl(
    int32_t alpha, int x, int y, int w, int h, const void* rgba
) {
    if (rgba != nullptr) {
        const auto* b = reinterpret_cast<const uint8_t*>(rgba);
        if (b[0] >= 0xf8 && b[1] >= 0xf8 && b[2] >= 0xf8) {
            int fadePct = std::clamp((alpha * 100 + 127) / 255, 0, 100);
            uint32_t cellRgba = RgbToRgbaOpaque(Game_ColorLerp(0xf4f4f4u, 0xffffffu, fadePct));
            Game_DrawQuad(x, y, w, h, &cellRgba);
            return;
        }
    }
    Game_DrawQuad(x, y, w, h, rgba);
}

static void __declspec(naked) hk_scoresCardWhiteCell() {
    __asm {
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [esp + 20]
        push DWORD PTR [ebp - 0x118]
        call DrawScoresCardWhiteCell_Impl
        add esp, 24
        ret
    }
}

} // namespace

void RegisterMenuLevelPanels() {
    using namespace edgemod;

    // 8. Unlock All Levels & Modes (without triggering Steam achievements)
    {
        // ProgressMgr::isModeAndBonusSlotUnlocked (0x4944fa): after valid check, return 1
        const uint8_t exMode[2] = {0x85, 0xf6};
        const uint8_t rpMode[2] = {0xeb, 0x30}; // jmp short 0x49452c
        RegBytes(0x4944fa, exMode, rpMode, 2);

        // ModeSelect::onEnter (0x4b8a56): call 0x494450 (ret 4) -> add esp, 4; mov al, 1
        const uint8_t exMs[5] = {0xe8, 0xf5, 0xb9, 0xfd, 0xff};
        const uint8_t rpMs[5] = {0x83, 0xc4, 0x04, 0xb0, 0x01};
        RegBytes(0x4b8a56, exMs, rpMs, 5);

        // LevelSelect::refreshTiles (0x4b5fcd): call 0x494990 (ret 8) -> return 2 if completed, 1 if unlocked & unplayed
        const uint8_t exLs[5] = {0xe8, 0xbe, 0xe9, 0xfd, 0xff};
        RegRelCall(0x4b5fcd, exLs, 5, 5, &LevelSelectTileFlag_Impl);

        // LevelSelect::refreshTiles (0x4b5fdf): call 0x4942c0 (ret 8) -> return 0..3 badge dots (1=all prisms, 2=S, 3=S+)
        const uint8_t exLsDot[5] = {0xe8, 0xdc, 0xe2, 0xfd, 0xff};
        RegRelCall(0x4b5fdf, exLsDot, 5, 5, &LevelSelectTileDotCount_Impl);

        // ScoresMenu::buildRows (0x4b1625): call 0x494990 (ret 8) -> add esp, 8; mov al, byte ptr [edi] (LevelSaveInfo::completed)
        const uint8_t exSc[5] = {0xe8, 0x66, 0x33, 0xfe, 0xff};
        const uint8_t rpSc[5] = {0x83, 0xc4, 0x08, 0x8a, 0x07};
        RegBytes(0x4b1625, exSc, rpSc, 5);

        // LevelSelect::renderCard (0x4b6cb0..0x4b6cca): show score card only when LevelSaveInfo::completed != 0
        const uint8_t exLsCard[26] = {
            0x8b, 0x42, 0x38,
            0x85, 0xc0,
            0x78, 0x13,
            0x3b, 0x42, 0x18,
            0x7d, 0x0e,
            0x8b, 0x5a, 0x4c,
            0x8a, 0x04, 0x43,
            0x88, 0x85, 0x73, 0xff, 0xff, 0xff,
            0xeb, 0x07
        };
        const uint8_t rpLsCard[26] = {
            0x8b, 0x42, 0x40,                   // mov eax, [edx+40h] (LevelSaveInfo*)
            0x85, 0xc0,                         // test eax, eax
            0x74, 0x13,                         // je 0x4b6cca (0x4b6cb7 + 0x13 = 0x4b6cca)
            0x8a, 0x00,                         // mov al, byte ptr [eax] (completed)
            0x88, 0x85, 0x73, 0xff, 0xff, 0xff, // mov [ebp-8Dh], al
            0xeb, 0x10,                         // jmp 0x4b6cd1 (0x4b6cc1 + 0x10 = 0x4b6cd1)
            0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90
        };
        RegBytes(0x4b6cb0, exLsCard, rpLsCard, 26);

        // LevelSelect::render (0x4b824d): wrap inner 30x30 quad draw to add bottom-right #BFBFBF diagonal triangle for unlocked-unplayed tiles (flag == 1)
        const uint8_t exLsInner[5] = {0xe8, 0x1e, 0x04, 0xfd, 0xff};
        RegRelCall(0x4b824d, exLsInner, 5, 5, &hk_lsTileInnerQuad);

    }

    // Pause Header, Level Select & Scores prism/rank panels
    {
            static const uint8_t exPausePrism[13] = {
                0x89, 0x45, 0xa4, 0x66, 0x3b, 0x48, 0x7c, 0x0f, 0x8d, 0x9e, 0x00, 0x00, 0x00
            };
            RegRelJmp(0x4ae367, exPausePrism, 13, 5, &hk_pausePrismGridOrCount, 0x90, 0x4ae374);

            static const uint8_t exPauseHdrStart[12] = {
                0x8b, 0x4d, 0xbc, 0x8b, 0x55, 0xb8, 0x8d, 0x45, 0xc0, 0x50, 0x6a, 0x37
            };
            RegRelJmp(0x4ae25b, exPauseHdrStart, 12, 5, &hk_pauseHdrResetSlideY, 0x90, 0x4ae267);

            static const uint8_t exP0HitY[5] = {0xbe, 0x55, 0x00, 0x00, 0x00};
            RegRelJmp(0x4ace5d, exP0HitY, 5, 5, &hk_pauseP0HitY, 0x90, 0x4ace62);

            static const uint8_t exP2HitY[6] = {0x81, 0xc2, 0x81, 0x00, 0x00, 0x00};
            RegRelJmp(0x4ac884, exP2HitY, 6, 5, &hk_pauseP2HitY, 0x90, 0x4ac88a);

            static const uint8_t exLsRankList[7] = {0x6a, 0x00, 0xe8, 0xe4, 0xea, 0xfe, 0xff};
            RegRelJmp(0x4b8785, exLsRankList, 7, 5, &hk_lsRankListPostScissor, 0x90, 0x4b878c);

            static const uint8_t exLsPrism[20] = {
                0x8b, 0x47, 0x3c, 0x33, 0xc9, 0x33, 0xd2, 0x89, 0x4d, 0xb0,
                0x66, 0x3b, 0x50, 0x70, 0x0f, 0x8d, 0xca, 0x00, 0x00, 0x00
            };
            RegRelJmp(0x4b869c, exLsPrism, 20, 5, &hk_lsPrismGridOrCount, 0x90, 0x4b86b0);

            static const uint8_t exScoresPrism[20] = {
                0x83, 0x78, 0x78, 0x00, 0xc7, 0x45, 0x9c, 0x00, 0x00, 0x00,
                0x00, 0x89, 0x45, 0xac, 0x0f, 0x8e, 0x22, 0x03, 0x00, 0x00
            };
            RegRelJmp(0x4b0991, exScoresPrism, 20, 5, &hk_scoresPrismGridOrCount, 0x90, 0x4b09a5);

            // Score card 2px border/divider styling by rank (vanilla 88x97 size, 2px thickness):
            // S+ (rank 5): 2px pixel-rainbow outer border & 2px pixel-rainbow dividers.
            // S  (rank 4): 2px smooth cycling color (matching S text/header) border & dividers.
            // A..D (< 4):  unchanged vanilla 2px #3b3b3b border & dividers.
            static const uint8_t exLsCardRb[5] = {0xe8, 0xf2, 0xf1, 0xfd, 0xff};
            RegRelCall(0x4b6d39, exLsCardRb, 5, 5, reinterpret_cast<void*>(&hk_lsCardRainbowBorder));
            static const uint8_t exLsCardBg[5] = {0xe8, 0xcf, 0x18, 0xfd, 0xff};
            RegRelCall(0x4b6d9c, exLsCardBg, 5, 5, reinterpret_cast<void*>(&hk_lsCardOuterQuad));
            static const uint8_t exLsCardHdr[5] = {0xe8, 0x74, 0x18, 0xfd, 0xff};
            RegRelCall(0x4b6df7, exLsCardHdr, 5, 5, reinterpret_cast<void*>(&hk_lsCardHeader));
            static const uint8_t exScCardRb[5] = {0xe8, 0x47, 0x60, 0xfe, 0xff};
            RegRelCall(0x4afee4, exScCardRb, 5, 5, reinterpret_cast<void*>(&hk_scoresCardRainbowBorder));
            static const uint8_t exScCardBg[5] = {0xe8, 0x14, 0x87, 0xfd, 0xff};
            RegRelCall(0x4aff57, exScCardBg, 5, 5, reinterpret_cast<void*>(&hk_scoresCardOuterQuad));
            static const uint8_t exScCardHdr[5] = {0xe8, 0xaf, 0x86, 0xfd, 0xff};
            RegRelCall(0x4affbc, exScCardHdr, 5, 5, reinterpret_cast<void*>(&hk_scoresCardHeader));
            // Fade ScoresMenu hardcoded #ffffff time/rank cells cleanly into #f4f4f4 during enter/exit.
            static const uint8_t exScTimeCell[5] = {0xe8, 0x79, 0x85, 0xfd, 0xff};
            RegRelCall(0x4b00f2, exScTimeCell, 5, 5, reinterpret_cast<void*>(&hk_scoresCardWhiteCell));
            static const uint8_t exScRankCell[5] = {0xe8, 0x21, 0x85, 0xfd, 0xff};
            RegRelCall(0x4b014a, exScRankCell, 5, 5, reinterpret_cast<void*>(&hk_scoresCardWhiteCell));

    }

    // Level Select 6-column grid hooks
    {
                static const uint8_t exTotH[22] = {0x83, 0xc1, 0x04, 0xb8, 0x67, 0x66, 0x66, 0x66, 0xf7, 0xe9, 0xd1, 0xfa, 0x8b, 0xfa, 0xc1, 0xef, 0x1f, 0x03, 0xfa, 0x6b, 0xff, 0x2d};
                RegRelJmp(0x4b61e9, exTotH, 22, 5, &hk_lsScrollTotalH, 0x90, 0x4b61ff);

                static const uint8_t exSelY[22] = {0xb8, 0x67, 0x66, 0x66, 0x66, 0xf7, 0x6e, 0x38, 0xd1, 0xfa, 0x8b, 0xca, 0xc1, 0xe9, 0x1f, 0x03, 0xca, 0x8b, 0xc1, 0x6b, 0xc0, 0x2d};
                RegRelJmp(0x4b6207, exSelY, 22, 5, &hk_lsScrollSelY, 0x90, 0x4b621d);

                static const uint8_t exMaxH[22] = {0x83, 0xc1, 0x04, 0xb8, 0x67, 0x66, 0x66, 0x66, 0xf7, 0xe9, 0xd1, 0xfa, 0x8b, 0xfa, 0xc1, 0xef, 0x1f, 0x03, 0xfa, 0x6b, 0xff, 0x2d};
                RegRelJmp(0x4b6482, exMaxH, 22, 5, &hk_lsScrollbarMaxH, 0x90, 0x4b6498);

                static const uint8_t exHit[48] = {
                    0xb8, 0x67, 0x66, 0x66, 0x66, 0xf7, 0xee, 0xd1, 0xfa, 0x8b, 0xc2, 0xc1, 0xe8, 0x1f, 0x03, 0xc2,
                    0x8b, 0xd0, 0x6b, 0xd2, 0x2d, 0x2b, 0x57, 0x50, 0x8d, 0x04, 0x80, 0x8d, 0x94, 0x0a, 0xac, 0x00,
                    0x00, 0x00, 0x8b, 0xce, 0x2b, 0xc8, 0x8b, 0x45, 0xf8, 0x6b, 0xc9, 0x2d, 0x8d, 0x44, 0x01, 0x31
                };
                RegRelJmp(0x4b6672, exHit, 48, 5, &hk_lsHitTestTileXY, 0x90, 0x4b66a2);

                static const uint8_t exRen[49] = {
                    0xb8, 0x67, 0x66, 0x66, 0x66, 0xf7, 0xeb, 0xd1, 0xfa, 0x8b, 0xc2, 0xc1, 0xe8, 0x1f, 0x03, 0xc2,
                    0x8d, 0x0c, 0x80, 0x6b, 0xc0, 0x2d, 0x2b, 0x47, 0x50, 0x8b, 0xd3, 0x2b, 0xd1, 0x8b, 0x4d, 0xb4,
                    0x6b, 0xd2, 0x2d, 0x8d, 0x4c, 0x0a, 0x2f, 0x8b, 0x55, 0xb8, 0x8d, 0x84, 0x10, 0xaa, 0x00, 0x00, 0x00
                };
                RegRelJmp(0x4b8090, exRen, 49, 5, &hk_lsRenderTileXY, 0x90, 0x4b80c1);

                static const uint8_t exPrismY[7] = {0x8d, 0x44, 0x11, 0x6d, 0x8b, 0x4d, 0xb4};
                RegRelJmp(0x4b8743, exPrismY, 7, 5, &hk_lsPrismDotY, 0x90, 0x4b874a);

    }
}
