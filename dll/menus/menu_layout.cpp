#include "config/mod_state.h"
#include "graphics/graphics_api.h"
#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace edgemod {

double GetMarqueeTimeSec() {
    static LARGE_INTEGER s_freq{};
    if (s_freq.QuadPart == 0) {
        QueryPerformanceFrequency(&s_freq);
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return (s_freq.QuadPart > 0)
        ? (static_cast<double>(now.QuadPart) / static_cast<double>(s_freq.QuadPart))
        : 0.0;
}

static double GetMarqueeElapsedSec(uint64_t key) {
    struct MarqueeSlot {
        uint64_t key;
        double   startSec;
        double   lastSeenSec;
    };
    constexpr int kSlots = 16;
    static MarqueeSlot s_slots[kSlots]{};

    double now = GetMarqueeTimeSec();
    int oldestIdx = 0;
    for (int i = 0; i < kSlots; ++i) {
        if (s_slots[i].key == key && (now - s_slots[i].lastSeenSec) < 0.25) {
            s_slots[i].lastSeenSec = now;
            return now - s_slots[i].startSec;
        }
        if (i > 0 && s_slots[i].lastSeenSec < s_slots[oldestIdx].lastSeenSec) {
            oldestIdx = i;
        }
    }
    s_slots[oldestIdx].key = key;
    s_slots[oldestIdx].startSec = now;
    s_slots[oldestIdx].lastSeenSec = now;
    return 0.0;
}

int __cdecl MeasureTextWidth(const EdgeWString* ws, int scaleX, int extraX) {
    if (ws == nullptr || ws->size == 0 || scaleX <= 0) {
        return 0;
    }

    const uint8_t* mapHead     = *reinterpret_cast<const uint8_t* const*>(0x5f9214);
    const uint8_t* glyphWidths = *reinterpret_cast<const uint8_t* const*>(0x5f91f4);
    int16_t numGlyphs          = *reinterpret_cast<const int16_t*>(0x5f91ec);
    uint8_t spaceW             = *reinterpret_cast<const uint8_t*>(0x5f91e8);
    uint8_t glyphH             = *reinterpret_cast<const uint8_t*>(0x5f91e9);
    const wchar_t* s           = (ws->cap >= 8) ? ws->ptr : ws->buf;
    if (mapHead == nullptr || glyphWidths == nullptr || numGlyphs <= 0 || glyphH == 0 || s == nullptr) {
        return 0;
    }

    int origW = 0;
    int curW = 0;
    uint32_t len = ws->size;
    int kern = (scaleX + 0xfff) >> 12;

    for (uint32_t i = 0; i < len; ++i) {
        uint16_t ch = static_cast<uint16_t>(s[i]);
        if (ch == L'\n') {
            if (curW > origW) origW = curW;
            curW = 0;
        } else {
            const uint8_t* node = *reinterpret_cast<const uint8_t* const*>(mapHead + 4);
            const uint8_t* lb = mapHead;
            while (node != nullptr && node[0x15] == 0) {
                uint16_t key = *reinterpret_cast<const uint16_t*>(node + 0xc);
                if (key < ch) {
                    node = *reinterpret_cast<const uint8_t* const*>(node + 8);
                } else {
                    lb = node;
                    node = *reinterpret_cast<const uint8_t* const*>(node + 0);
                }
            }
            int32_t gIdx = -1;
            if (lb != mapHead && *reinterpret_cast<const uint16_t*>(lb + 0xc) == ch) {
                gIdx = *reinterpret_cast<const int32_t*>(lb + 0x10);
            }
            if (gIdx >= 0 && gIdx < numGlyphs) {
                curW += ((static_cast<int>(glyphWidths[gIdx]) * scaleX + 0xfff) >> 12) + extraX;
                if (i + 1 < len) curW += kern;
            } else {
                curW += ((static_cast<int>(spaceW) * scaleX + 0xfff) >> 12) + extraX;
            }
        }
    }
    if (curW > origW) origW = curW;
    return origW;
}

int __cdecl DrawTextAutoFit(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int extraX, int extraY, int alignFlags, int maxWidth
) {
    if (ws == nullptr || ws->size == 0 || maxWidth <= 0 || scaleX <= 0 || scaleY <= 0) {
        return Game_DrawText(ws, x, y, scaleX, scaleY, extraX, extraY, alignFlags);
    }

    const wchar_t* s = (ws->cap >= 8) ? ws->ptr : ws->buf;
    if (s == nullptr) {
        return Game_DrawText(ws, x, y, scaleX, scaleY, extraX, extraY, alignFlags);
    }
    uint32_t len = ws->size;
    int origW = MeasureTextWidth(ws, scaleX, extraX);
    if (origW <= 0 || origW <= maxWidth) {
        return Game_DrawText(ws, x, y, scaleX, scaleY, extraX, extraY, alignFlags);
    }

    uint8_t* renderer = GetRenderer();
    uint8_t* mstack   = GetMatrixStack();
    void* dev         = (renderer != nullptr) ? *reinterpret_cast<void**>(renderer + 0xcc) : nullptr;
    if (renderer == nullptr || mstack == nullptr || dev == nullptr) {
        return Game_DrawText(ws, x, y, scaleX, scaleY, extraX, extraY, alignFlags);
    }

    uint64_t key = 14695981039346656037ull;
    for (uint32_t i = 0; i < len; ++i) {
        key ^= static_cast<uint64_t>(static_cast<uint16_t>(s[i]));
        key *= 1099511628211ull;
    }
    key ^= (static_cast<uint64_t>(static_cast<uint32_t>(maxWidth)) << 8)
         | static_cast<uint64_t>(alignFlags & 0x09);
    key *= 1099511628211ull;
    if (key == 0) key = 1;

    int overflow = origW - maxWidth;
    constexpr double kPauseSec      = 1.2;
    constexpr double kSpeedPxPerSec = 42.0;
    constexpr double kMinTravelSec  = 0.65;
    double travelSec = static_cast<double>(overflow) / kSpeedPxPerSec;
    if (travelSec < kMinTravelSec) travelSec = kMinTravelSec;
    double halfCycle = kPauseSec + travelSec;
    double fullCycle = 2.0 * halfCycle;
    double t = std::fmod(GetMarqueeElapsedSec(key), fullCycle);
    if (t < 0.0) t += fullCycle;
    double frac = 0.0;
    if (t < kPauseSec) {
        frac = 0.0;
    } else if (t < halfCycle) {
        frac = (t - kPauseSec) / travelSec;
    } else if (t < halfCycle + kPauseSec) {
        frac = 1.0;
    } else {
        frac = 1.0 - (t - halfCycle - kPauseSec) / travelSec;
    }
    float scrollPx = static_cast<float>(frac * static_cast<double>(overflow));

    int clipLeft = x;
    if (alignFlags & 0x01)      clipLeft = x - (maxWidth / 2);
    else if (alignFlags & 0x08) clipLeft = x - maxWidth;
    int drawX = clipLeft;
    int drawAlignFlags = (alignFlags & ~0x09) | 0x04;

    float worldScaleX = 1.0f;
    float worldTransX = 0.0f;
    const uint8_t* beginPtr = *reinterpret_cast<const uint8_t* const*>(mstack + 0x8);
    const uint8_t* endPtr   = *reinterpret_cast<const uint8_t* const*>(mstack + 0xc);
    if (beginPtr != nullptr && endPtr != nullptr && endPtr >= beginPtr + 0x40) {
        const float* topMat = reinterpret_cast<const float*>(endPtr - 0x40);
        worldScaleX = topMat[0];
        worldTransX = topMat[12];
    }

    int32_t scrLeft  = static_cast<int32_t>(std::floor(static_cast<float>(clipLeft) * worldScaleX + worldTransX));
    int32_t scrRight = static_cast<int32_t>(std::ceil(static_cast<float>(clipLeft + maxWidth) * worldScaleX + worldTransX));
    if (scrRight <= scrLeft) return 0;

    int32_t ltrb[4]{};
    int32_t drawW = 0, drawH = 0;
    VirtualRectToUiScissorLtrb(renderer, scrLeft, 0, scrRight - scrLeft, 0x4000, ltrb, &drawW, &drawH);

    auto** vt        = *reinterpret_cast<void***>(dev);
    auto setRS       = reinterpret_cast<HRESULT(__stdcall*)(void*, uint32_t, uint32_t)>(vt[0xe4 / 4]);
    auto getRS       = reinterpret_cast<HRESULT(__stdcall*)(void*, uint32_t, DWORD*)>(vt[0xe8 / 4]);
    auto setScissor  = reinterpret_cast<HRESULT(__stdcall*)(void*, const RECT*)>(vt[0x12c / 4]);
    auto getScissor  = reinterpret_cast<HRESULT(__stdcall*)(void*, RECT*)>(vt[0x130 / 4]);

    DWORD oldScissorEn = 0;
    RECT oldRect{};
    bool hasOldScissor = false;
    if (getRS(dev, 0xae, &oldScissorEn) >= 0 && oldScissorEn != 0 && getScissor(dev, &oldRect) >= 0) {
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
        return 0;
    }

    setScissor(dev, &clipRect);
    setRS(dev, 0xae, 1);

    float mat[16] = {
         1.0f,     0.0f, 0.0f, 0.0f,
         0.0f,     1.0f, 0.0f, 0.0f,
         0.0f,     0.0f, 1.0f, 0.0f,
        -scrollPx, 0.0f, 0.0f, 1.0f
    };
    uint32_t& stackMode = *reinterpret_cast<uint32_t*>(mstack + 0x4);
    uint32_t savedMode = stackMode;
    stackMode = 1;
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(mstack);
    reinterpret_cast<void(__thiscall*)(void*, const float*)>(0x41f520)(mstack, mat);
    Game_DrawText(ws, drawX, y, scaleX, scaleY, extraX, extraY, drawAlignFlags);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f610)(mstack);
    reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
    stackMode = savedMode;

    if (hasOldScissor) {
        setScissor(dev, &oldRect);
    } else {
        setRS(dev, 0xae, 0);
    }
    return maxWidth;
}

int* __cdecl GetMenuBasePt_Impl(int* outPt) {
    uint8_t* sm = GetScreenMgr();
    int virtW = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x24) : 640;
    int origX = static_cast<int>(static_cast<double>(virtW) * 0.125);
    int expand = std::clamp(origX - 6, 0, 48);
    if (outPt != nullptr) {
        outPt[0] = origX - expand;
        outPt[1] = 4;
    }
    return outPt;
}

bool __cdecl IsFrontEndOffWhiteMenuActive() {
    const uint8_t* sub = GetRenderingMenuSubmenu();
    if (sub == nullptr) return false;
    uint32_t vtbl = *reinterpret_cast<const uint32_t*>(sub);
    constexpr uint32_t kVtblCredits = 0x58b9d0u;
    constexpr uint32_t kVtblDebrief = 0x58ce58u;
    constexpr uint32_t kVtblPause   = 0x58cf44u;
    if (vtbl == kVtblPause || vtbl == kVtblDebrief) return false;
    if (vtbl == kVtblCredits && sub[0x18] == 0 && sub[0x48] != 0) return false;
    return true;
}

void __cdecl DrawShadedRainbowRectBorder(int frame, int x, int y, int w, int h, int thickness, int alpha) {
    if (w <= 0 || h <= 0 || thickness <= 0 || alpha <= 0) return;
    Game_DrawRainbowRectBorder(frame, x, y, w, h, thickness, alpha);
    int shadeAlpha = (alpha * 38 + 127) / 255; // ~15% black shade pass
    if (shadeAlpha <= 0) return;
    uint32_t shadeRgba = static_cast<uint32_t>(shadeAlpha) << 24;
    uint8_t* renderer = GetRenderer();
    int32_t savedSrc = 0, savedDst = 0;
    if (renderer != nullptr) {
        savedSrc = *reinterpret_cast<const int32_t*>(renderer + 0x18);
        savedDst = *reinterpret_cast<const int32_t*>(renderer + 0x1c);
        Game_SetBlend(renderer, 0);
    }
    if (w <= 2 * thickness || h <= 2 * thickness) {
        Game_DrawQuad(x, y, w, h, &shadeRgba);
    } else {
        Game_DrawQuad(x, y, w, thickness, &shadeRgba);
        Game_DrawQuad(x, y + h - thickness, w, thickness, &shadeRgba);
        Game_DrawQuad(x, y + thickness, thickness, h - 2 * thickness, &shadeRgba);
        Game_DrawQuad(x + w - thickness, y + thickness, thickness, h - 2 * thickness, &shadeRgba);
    }
    if (renderer != nullptr) Game_SetD3DBlend(renderer, savedSrc, savedDst);
}

void __stdcall DrawMenuStrip_Impl(int unusedArg) {
    (void)unusedArg;
    int basePt[2] = {0, 0};
    GetMenuBasePt_Impl(basePt);
    uint8_t* sm = GetScreenMgr();
    int virtH = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x28) : 480;
    int menuW = *reinterpret_cast<const int*>(0x589ddc);

    // Keep PauseMenu and DebriefMenu on the original dark #3b3b3b strip.
    // ConfirmExitGameMenu and post-game black CreditsMenu (sub[0x18]==0 && sub[0x48]!=0) draw their
    // own expanded backgrounds without any #3b3b3b sidebars.
    // All white front-end MenuScreen panels (including CreditsMenu completion screen sub[0x48]==0)
    // replace the outer dark border with soft off-white #f4f4f4 up to the footer.
    const uint8_t* sub = GetRenderingMenuSubmenu();
    uint32_t vtbl = (sub != nullptr) ? *reinterpret_cast<const uint32_t*>(sub) : 0u;
    constexpr uint32_t kVtblCredits     = 0x58b9d0u;
    constexpr uint32_t kVtblConfirmExit = 0x58cc18u;
    constexpr uint32_t kVtblDebrief     = 0x58ce58u;
    constexpr uint32_t kVtblPause       = 0x58cf44u;
    constexpr uint32_t kFrontEndPanelBg = 0xfff4f4f4u;

    const bool isPostGameCredits      = (vtbl == kVtblCredits && sub[0x18] == 0);
    const bool isPostGameBlackCredits = (isPostGameCredits && sub[0x48] != 0);
    const bool keepDarkStrip = (sub == nullptr) || (vtbl == kVtblPause) || (vtbl == kVtblDebrief);

    // Light ~10% dim veil over the 3D menu sky backdrop so the off-white menu panel,
    // rainbow frame, and floating rank-times box stay crisp against the white lower sky.
    // Skip during Graphics Live Preview (true-color showcase) and post-game space credits.
    if (!keepDarkStrip && !isPostGameCredits && !IsGraphicsPreviewActive()) {
        uint8_t* renderer = GetRenderer();
        int virtW = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x24) : 640;
        if (renderer != nullptr && virtW > 0 && virtH > 0) {
            int32_t savedSrc = *reinterpret_cast<const int32_t*>(renderer + 0x18);
            int32_t savedDst = *reinterpret_cast<const int32_t*>(renderer + 0x1c);
            uint32_t dimRgba = (26u << 24); // ~10% black tint
            Game_SetBlend(renderer, 0);
            Game_DrawQuad(0, 0, virtW, virtH, &dimRgba);
            Game_SetD3DBlend(renderer, savedSrc, savedDst);
        }
    }

    if (vtbl == kVtblConfirmExit || isPostGameBlackCredits) {
        return;
    }
    if (keepDarkStrip) {
        uint32_t col = 0xff3b3b3bu;
        Game_DrawQuad(basePt[0] - 6, 0, menuW + 12, virtH, &col);
    } else {
        uint32_t col = kFrontEndPanelBg;
        Game_DrawQuad(basePt[0] - 6, 0, menuW + 12, virtH, &col);
    }
}

void __cdecl DrawMenuRainbowBorder_Impl(int frame) {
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

    int basePt[2] = {0, 0};
    GetMenuBasePt_Impl(basePt);
    int bx = basePt[0];
    int virtH = *reinterpret_cast<int*>(sm + 0x28);
    int menuW = *reinterpret_cast<const int*>(0x589ddc);
    uint32_t u = static_cast<uint32_t>(frame);
    uint32_t ucnt = static_cast<uint32_t>(cnt);

    // Expand outer bounds to [bx - 6, bx + menuW + 6) x [0, virtH) at 2px thickness,
    // enclosing the entire panel including the bottom credits footer, with a ~15% black
    // shade pass matching S+ score cards so pale rainbow pixels remain continuous.
    int32_t savedSrc = *reinterpret_cast<const int32_t*>(renderer + 0x18);
    int32_t savedDst = *reinterpret_cast<const int32_t*>(renderer + 0x1c);
    Game_SetBlend(renderer, 0);
    DrawSmoothRainbowSprite(hSprites, ucnt, u + 0u, menuW + 12, 2, bx - 6, 0, 255);
    DrawSmoothRainbowSprite(hSprites, ucnt, u + 1u, menuW + 12, 2, bx - 6, virtH - 2, 255);
    DrawSmoothRainbowSprite(vSprites, ucnt, u + 2u, 2, virtH, bx - 6, 0, 255);
    DrawSmoothRainbowSprite(vSprites, ucnt, u + 3u, 2, virtH, bx + menuW + 4, 0, 255);
    uint32_t shadeRgba = (38u << 24);
    Game_DrawQuad(bx - 6, 0, menuW + 12, 2, &shadeRgba);
    Game_DrawQuad(bx - 6, virtH - 2, menuW + 12, 2, &shadeRgba);
    if (virtH > 4) {
        Game_DrawQuad(bx - 6, 2, 2, virtH - 4, &shadeRgba);
        Game_DrawQuad(bx + menuW + 4, 2, 2, virtH - 4, &shadeRgba);
    }
    Game_SetD3DBlend(renderer, savedSrc, savedDst);
}

int32_t __cdecl GetPauseContentShiftY() {
    const uint8_t* level = GetLevel();
    if (level == nullptr) return 0;
    int16_t total = *reinterpret_cast<const int16_t*>(level + 0x7c);
    return (total > 10 && total <= 20) ? 12 : 0;
}

void __cdecl FormatPrismRatioWstr(int32_t collected, int32_t total, wchar_t* wbuf, size_t cap, EdgeWString* out) {
    if (collected < 0) collected = 0;
    if (total < 0) total = 0;
    int n = std::swprintf(wbuf, cap, L"%d/%d", collected, total);
    if (n < 0) {
        wbuf[0] = L'\0';
        n = 0;
    }
    std::memset(out, 0, sizeof(*out));
    out->ptr = wbuf;
    out->size = static_cast<uint32_t>(n);
    out->cap = static_cast<uint32_t>(cap - 1);
}

} // namespace edgemod

namespace {

using namespace edgemod;

EDGE_STATIC_WSTR(g_wstrSubmenuArrow, ">");

static inline uint32_t RgbToRgbaOpaque(uint32_t rgb) {
    return ((rgb & 0xff0000u) >> 16) | (rgb & 0x00ff00u) | ((rgb & 0x0000ffu) << 16) | 0xff000000u;
}

static void __cdecl SkipMenuHeaderOutline_Impl(int, int, int, int, const uint32_t*) {}

static void __cdecl DrawExpandedMenuHeaderFill_Impl(int x, int y, int w, int h, const uint32_t* rgba) {
    // Expand vanilla header fill (bx + 4, 8, menuW - 8, 30) flush to the expanded 2px rainbow border:
    // (bx - 4, 2, menuW + 8, 38), covering both the removed outer dark strip and 2px header outline.
    Game_DrawQuad(x - 8, y - 6, w + 16, h + 8, rgba);
}

static uint32_t __cdecl ColorLerp_Impl(uint32_t fromRgb, uint32_t toRgb, int32_t pct) {
    if (pct == 100) return toRgb;
    if (fromRgb == 0xffffffu && IsFrontEndOffWhiteMenuActive()) {
        fromRgb = 0xf4f4f4u;
    }
    int r0 = static_cast<int>((fromRgb >> 16) & 0xffu);
    int g0 = static_cast<int>((fromRgb >> 8)  & 0xffu);
    int b0 = static_cast<int>(fromRgb & 0xffu);
    int r1 = static_cast<int>((toRgb >> 16) & 0xffu);
    int g1 = static_cast<int>((toRgb >> 8)  & 0xffu);
    int b1 = static_cast<int>(toRgb & 0xffu);
    int r = r0 + ((r1 - r0) * pct) / 100;
    int g = g0 + ((g1 - g0) * pct) / 100;
    int b = b0 + ((b1 - b0) * pct) / 100;
    return (static_cast<uint32_t>(r & 0xff) << 16)
         | (static_cast<uint32_t>(g & 0xff) << 8)
         |  static_cast<uint32_t>(b & 0xff);
}

static void __cdecl DrawFrontEndPanelBg_Impl(int x, int y, int w, int h, const uint32_t* rgba) {
    if (rgba != nullptr) {
        const auto* b = reinterpret_cast<const uint8_t*>(rgba);
        if (b[0] >= 0xf8 && b[1] >= 0xf8 && b[2] >= 0xf8) {
            uint32_t offWhite = 0x00f4f4f4u | (static_cast<uint32_t>(b[3]) << 24);
            Game_DrawQuad(x, y, w, h, &offWhite);
            return;
        }
    }
    Game_DrawQuad(x, y, w, h, rgba);
}

static void __cdecl DrawConfirmExitBg_Impl(int x, int y, int w, int h, const uint32_t* rgba) {
    (void)y;
    DrawFrontEndPanelBg_Impl(x - 6, 0, w + 12, h + 4, rgba);
}

static void __cdecl DrawConfirmExitRainbow_Impl(
    int frame, int x, int y, int w, int h, int thickness, int alpha
) {
    (void)y;
    DrawShadedRainbowRectBorder(frame, x - 6, 0, w + 12, h + 4, thickness, alpha);
}

static void __cdecl DrawExpandedCreditsFadeBg_Impl(int x, int y, int w, int h, const uint32_t* rgba) {
    if (rgba != nullptr) {
        const auto* b = reinterpret_cast<const uint8_t*>(rgba);
        // Scale completion-screen fade origin from #ffffff to #f4f4f4 so transition to black has no bright pop.
        uint8_t col[4] = {
            static_cast<uint8_t>((static_cast<int>(b[0]) * 244 + 127) / 255),
            static_cast<uint8_t>((static_cast<int>(b[1]) * 244 + 127) / 255),
            static_cast<uint8_t>((static_cast<int>(b[2]) * 244 + 127) / 255),
            b[3]
        };
        Game_DrawQuad(x - 6, y, w + 12, h, col);
        return;
    }
    Game_DrawQuad(x - 6, y, w + 12, h, rgba);
}

static void __cdecl DrawExpandedCreditsBg_Impl(int x, int y, int w, int h, const uint32_t* rgba) {
    // Post-game black credits draw full-height (y == 0); expand to cover old 6px side strip cleanly.
    // Main Menu -> Credits draws inside the front-end panel (y != 0) and uses soft off-white #f4f4f4.
    if (y == 0) {
        Game_DrawQuad(x - 6, 0, w + 12, h, rgba);
    } else {
        DrawFrontEndPanelBg_Impl(x, y, w, h, rgba);
    }
}

static void __fastcall SetExpandedMenuScissor_Impl(void* renderer, void* /*edx*/, int32_t* rect) {
    int32_t expanded[4] = {rect[0] - 4, rect[1], rect[2] + 8, rect[3]};
    reinterpret_cast<void(__thiscall*)(void*, int32_t*)>(0x4060d0)(renderer, expanded);
}

static void __cdecl DrawLsInfoDivider_Impl(int x, int y, int w, int h, const uint32_t* rgba) {
    // Replace Level Select's lower gray info banner with a flush 1px hairline centered in the gap
    // between the score card bottom (y + h) and the level tile grid (y + h + 12).
    Game_DrawQuad(x - 6, y + h + 5, w + 12, 1, rgba);
}

static void __cdecl DrawScoresWellHairlines_Impl(int x, int y, int w, int h, const uint32_t* rgba) {
    if (rgba == nullptr || h <= 0) return;
    const auto* b = reinterpret_cast<const uint8_t*>(rgba);
    // Replace ScoresMenu's #a0a0a0 gray well with subtle top/bottom scroll viewport hairlines
    // fading cleanly into the #f4f4f4 front-end panel.
    int mapped = std::clamp(244 - (244 - static_cast<int>(b[0])) / 3, 0, 244);
    uint8_t col[4] = {
        static_cast<uint8_t>(mapped),
        static_cast<uint8_t>(mapped),
        static_cast<uint8_t>(mapped),
        b[3]
    };
    Game_DrawQuad(x - 4, y, w + 8, 1, col);
    Game_DrawQuad(x - 4, y + h - 1, w + 8, 1, col);
}

static int32_t ParseEdgeWstrInt(const EdgeWString* ws) {
    if (ws == nullptr || ws->size == 0) return 0;
    const wchar_t* s = (ws->cap >= 8) ? ws->ptr : ws->buf;
    if (s == nullptr) return 0;
    int32_t val = 0;
    for (uint32_t i = 0; i < ws->size; ++i) {
        if (s[i] >= L'0' && s[i] <= L'9') {
            val = val * 10 + static_cast<int32_t>(s[i] - L'0');
        }
    }
    return val;
}

static void __declspec(naked) hk_scoresSkipSlot0PrismCard() {
    __asm {
        add esp, 0x14               // clean 5 args pushed for 0x4afb44 (DrawQuad)
        // Compute [ebp-0x118] = (esi * 255) / 100 (button alpha 0..255), matching 0x4afca2..0x4afce0
        imul esi, esi, 0xff
        mov eax, 0x51eb851f
        imul esi
        sar edx, 5
        mov eax, edx
        shr eax, 0x1f
        add eax, edx
        mov DWORD PTR [ebp - 0x118], eax
        // Compute [ebp-0xa0] = [ebp-0x78] >> 16 and [ebp-0x98] = [ebp-0x78] >> 8
        // (R/G bytes of faded #3b3b3b used by level cards in the loop)
        mov ecx, DWORD PTR [ebp - 0x78]
        mov eax, ecx
        sar eax, 0x10
        mov DWORD PTR [ebp - 0xa0], eax
        mov eax, ecx
        sar eax, 8
        mov DWORD PTR [ebp - 0x98], eax
        mov eax, 0x4afd94
        jmp eax
    }
}

static void __declspec(naked) hk_scoresCardGridXY() {
    __asm {
        // In: eax = card rank, ecx = scoresMenu, esi = cardIdx (0..N-1)
        // Out: [ebp-0x9c] = rank, [ebp-0x114] = cardIdx + 1,
        //      edi = (cardIdx / 3) * 0x66 - [ecx + 0x6c],
        //      esi = (cardIdx % 3) * 0x72 + 0x1a, [ebp-0x40] = esi
        mov DWORD PTR [ebp - 0x9c], eax
        lea eax, [esi + 1]
        mov DWORD PTR [ebp - 0x114], eax
        mov eax, esi
        xor edx, edx
        push ecx
        mov ecx, 3
        div ecx
        pop ecx
        imul edi, eax, 0x66
        sub edi, DWORD PTR [ecx + 0x6c]
        imul esi, edx, 0x72
        add esi, 0x1a
        mov DWORD PTR [ebp - 0x40], esi
        mov eax, 0x4afe85
        jmp eax
    }
}

static void __cdecl ScoresDrawButtonsAndPrisms_Impl(
    const uint8_t* scoresMenu,
    int frame, const EdgeWString* backWs, int x, int y, int w, int h,
    int alpha, int pressed, uint32_t borderCol, uint32_t textCol
) {
    using DrawBtnFn = void(__cdecl*)(int, const EdgeWString*, int, int, int, int, int, int, uint32_t, uint32_t);
    auto drawBtn = reinterpret_cast<DrawBtnFn>(0x4961b0);

    // 1. Original bottom-left "back" button
    drawBtn(frame, backWs, x, y, w, h, alpha, pressed, borderCol, textCol);

    if (scoresMenu == nullptr) return;
    int basePt[2] = {0, 0};
    GetMenuBasePt_Impl(basePt);
    const int bx = basePt[0];
    const int by = basePt[1];

    // 2. Symmetric bottom-right toggling "prisms" / "scores" button (16px right margin: bx + 0xfa)
    EDGE_STATIC_WSTR(kWstrPrisms, "prisms");
    EDGE_STATIC_WSTR(kWstrScores, "scores");
    const EdgeWString* flipWs = IsScoresShowingPrisms() ? &kWstrScores : &kWstrPrisms;
    const int flipPressed = (*reinterpret_cast<const int32_t*>(scoresMenu + 0x10) == 2) ? 1 : 0;
    drawBtn(frame, flipWs, bx + 0xfa, y, w, h, alpha, flipPressed, 0x3b3b3bu, 0x3b3b3bu);

    // 3. Left-aligned HUD-style prism counter in top band (y = 40..90, vertical center cy = by + 61 = 65)
    const int32_t collected = ParseEdgeWstrInt(reinterpret_cast<const EdgeWString*>(scoresMenu + 0x1c));
    const int32_t total     = ParseEdgeWstrInt(reinterpret_cast<const EdgeWString*>(scoresMenu + 0x38));
    if (total <= 0 && collected <= 0) return;

    wchar_t cntBuf[32];
    EdgeWString cntWs;
    FormatPrismRatioWstr(collected, total, cntBuf, 32, &cntWs);

    const int fadePct = std::clamp((alpha * 100 + 127) / 255, 0, 100);
    const uint32_t rainbowRgb = GetSmoothMenuRainbow(frame);
    const uint32_t rawIconRgb = (collected > 0) ? rainbowRgb : 0x7d7d7du;
    const uint32_t rawTextRgb = (total > 0 && collected >= total) ? rainbowRgb : 0x3b3b3bu;
    const uint32_t iconRgba = RgbToRgbaOpaque(Game_ColorLerp(0xffffffu, rawIconRgb, fadePct));
    const uint32_t textRgba = RgbToRgbaOpaque(Game_ColorLerp(0xffffffu, rawTextRgb, fadePct));

    constexpr int kDot = 10;
    constexpr int kIconGap = 8;
    const int leftX = bx + kMenuTextLeftPad;
    const int cy    = by + 61;

    Game_DrawQuad(leftX, cy - kDot / 2, kDot, kDot, &iconRgba);

    uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
    uint32_t savedCol = *pFontCol;
    *pFontCol = textRgba;
    Game_DrawText(&cntWs, leftX + kDot + kIconGap, cy, 0x2000, 0x2000, 1, 0, 0x06);
    *pFontCol = savedCol;
}

static void __declspec(naked) hk_scoresDrawButtonsAndPrisms() {
    __asm {
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push edi
        call ScoresDrawButtonsAndPrisms_Impl
        add esp, 44
        ret
    }
}

static int __cdecl MainMenuRowStrId_Impl(int row) {
    static constexpr int kRowStrIds[6] = {0x4, 0x9, 0x8, 0x5, 0x3, 0x1a};
    return (row >= 0 && row < 6) ? kRowStrIds[row] : 0x1b;
}

static void __declspec(naked) hk_mainMenuGetRowStrId() {
    __asm {
        push DWORD PTR [esp + 4]
        call MainMenuRowStrId_Impl
        add esp, 4
        ret
    }
}

static void __declspec(naked) hk_mainMenuRenderRowStrId() {
    __asm {
        push ecx
        push edx
        push ebx
        call MainMenuRowStrId_Impl
        add esp, 4
        pop edx
        pop ecx
        push 0x4b9f1c
        ret
    }
}

static void __cdecl MainMenuAction_Impl(uint8_t* mainMenu) {
    if (mainMenu == nullptr) return;
    int row = *reinterpret_cast<int*>(mainMenu + 0x10);
    static constexpr int kDest[6] = {3, 0xb, 9, 8, 0xa, 0xf};
    if (row < 0 || row >= 6) return;
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr) {
        Game_PlaySfx(sm, 0xc);
    }
    reinterpret_cast<void(__thiscall*)(void*, int)>(0x495f10)(mainMenu, kDest[row]);
}

static void __declspec(naked) hk_mainMenuAction() {
    __asm {
        push ecx
        call MainMenuAction_Impl
        add esp, 4
        ret
    }
}

static int __cdecl MainMenuFocusRow_Impl(uint32_t prevScr) {
    switch (prevScr) {
    case 0xb: return 1; // scores
    case 0x9: return 2; // options
    case 0x8: return 3; // instructions
    case 0xa: return 4; // credits
    case 0xf: return 5; // exit game
    default:  return 0; // edge challenge
    }
}

static void __declspec(naked) hk_mainMenuFocus() {
    __asm {
        push ecx
        push edx
        push eax
        call MainMenuFocusRow_Impl
        add esp, 4
        mov DWORD PTR [esi + 0x10], eax
        pop edx
        pop ecx
        mov eax, 0x4ba30e
        jmp eax
    }
}

static int __cdecl MenuListDrawRowText_Impl(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int extraX, int extraY, int alignFlags, int hasSub
) {
    int xBase  = x - 0x1e;
    int drawX  = xBase + kMenuTextLeftPad;
    int menuW  = *reinterpret_cast<const int*>(0x589ddc);
    int arrowX = xBase + menuW - kMenuTextLeftPad;
    int maxW   = (hasSub != 0) ? ((arrowX - 16) - drawX) : ((xBase + menuW - kMenuTextLeftPad) - drawX);
    int res    = DrawTextAutoFit(ws, drawX, y, scaleX, scaleY, extraX, extraY, alignFlags, maxW);
    if (hasSub != 0) {
        Game_DrawText(&g_wstrSubmenuArrow, arrowX, y, scaleX, scaleY, extraX, extraY, (alignFlags & ~0x0d) | 0x08);
    }
    return res;
}

static int __cdecl MainMenuDrawRowText_Impl(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int extraX, int extraY, int alignFlags, int row
) {
    int hasSub = (row == 0 || row == 1 || row == 2) ? 1 : 0; // edge challenge, scores, options
    return MenuListDrawRowText_Impl(ws, x, y, scaleX, scaleY, extraX, extraY, alignFlags, hasSub);
}

static void __declspec(naked) hk_mainMenuDrawRowText() {
    __asm {
        push ebx
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        call MainMenuDrawRowText_Impl
        add esp, 36
        ret
    }
}

static int __cdecl PauseP0DrawRowText_Impl(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int extraX, int extraY, int alignFlags, int row, int xBase
) {
    bool hasSub = (row == 3); // options (Pause P0 jtbl 0x4ae430: 0=resume, 1=last checkpoint, 2=retry, 3=options, 4=main menu)
    int drawX = x + (kMenuTextLeftPad - 0x18);
    int arrowX = xBase + kMenuWideW - kMenuTextLeftPad;
    int maxW = hasSub ? ((arrowX - 16) - drawX) : (kMenuWideW - 2 * kMenuTextLeftPad);
    int res = DrawTextAutoFit(ws, drawX, y, scaleX, scaleY, extraX, extraY, alignFlags, maxW);
    if (hasSub) {
        Game_DrawText(&g_wstrSubmenuArrow, arrowX, y, scaleX, scaleY, extraX, extraY, (alignFlags & ~0x0d) | 0x08);
    }
    return res;
}

static void __declspec(naked) hk_pauseP0DrawRowText() {
    __asm {
        push DWORD PTR [ebp - 0x48]
        push edi
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        push DWORD PTR [esp + 40]
        call PauseP0DrawRowText_Impl
        add esp, 40
        ret
    }
}

template <int MaxW, int ShiftX = 0, int ShiftY = 0>
static int __cdecl DrawTextAutoFitConst(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int extraX, int extraY, int alignFlags
) {
    return DrawTextAutoFit(ws, x + ShiftX, y + ShiftY, scaleX, scaleY, extraX, extraY, alignFlags, MaxW);
}

static void __declspec(naked) hk_drawButtonText() {
    __asm {
        lea eax, [edi - 10]
        push eax
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        push DWORD PTR [esp + 36]
        call DrawTextAutoFit
        add esp, 36
        ret
    }
}

static int __cdecl DrawMenuCategoryHeaderText_Impl(
    const uint8_t* menuObj,
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int extraX, int extraY, int alignFlags
) {
    int drawX = x + (kMenuTextLeftPad - 0x1e);
    int drawY = y + 1;
    if (menuObj != nullptr) {
        int32_t levelType = *reinterpret_cast<const int32_t*>(menuObj + 0x14);
        if (levelType >= 3 && IsCustomLevelType(levelType)) {
            const wchar_t* customName = GetCustomCategoryNameW(levelType);
            if (customName != nullptr && customName[0] != L'\0') {
                EdgeWString customWs{};
                customWs.set_literal(customName, static_cast<uint32_t>(std::wcslen(customName)));
                return DrawTextAutoFit(&customWs, drawX, drawY, scaleX, scaleY, extraX, extraY, alignFlags, 348);
            }
        }
    }
    return DrawTextAutoFit(ws, drawX, drawY, scaleX, scaleY, extraX, extraY, alignFlags, 348);
}

static void __declspec(naked) hk_categoryHeaderDraw330() {
    // At 0x4b7fcc (LevelSelectMenu) and 0x4afabc (ScoresMenu): edi = menu this, stack has 8 Font::drawText args
    __asm {
        lea eax, [esp + 4]
        push DWORD PTR [eax + 0x1c]
        push DWORD PTR [eax + 0x18]
        push DWORD PTR [eax + 0x14]
        push DWORD PTR [eax + 0x10]
        push DWORD PTR [eax + 0x0c]
        push DWORD PTR [eax + 0x08]
        push DWORD PTR [eax + 0x04]
        push DWORD PTR [eax + 0x00]
        push edi
        call DrawMenuCategoryHeaderText_Impl
        add esp, 36
        ret
    }
}

static uint32_t __cdecl ModeSelectRow0StrId_Impl() {
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr) {
        void* pm = sm + 0x2e8;
        using HasAnyFn = uint8_t(__thiscall*)(void*, int);
        auto fn = reinterpret_cast<HasAnyFn>(0x494450);
        if (fn(pm, 0) != 0 || fn(pm, 1) != 0 || fn(pm, 2) != 0) {
            return 2; // "continue"
        }
        int32_t customCnt = GetCustomCategoryCount();
        for (int32_t c = 0; c < customCnt; ++c) {
            if (fn(pm, 3 + c) != 0) {
                return 2; // "continue"
            }
        }
    }
    return 7; // "new game"
}

static void __declspec(naked) hk_modeSelectRow0StrId() {
    // 0x4b8b02..0x4b8b14 (ModeSelect::getRowStringId case 0):
    // Function prologue only pushed ebp; return 2 ("continue") if any level completed else 7 ("new game").
    __asm {
        call ModeSelectRow0StrId_Impl
        pop ebp
        ret 4
    }
}

static void __cdecl FontInitWithMiddleDot_Impl() {
    // Run original Font::init glyph mapping (0x4a5bb0) first.
    reinterpret_cast<void(__cdecl*)()>(0x4a5bb0)();

    // Populate unused font.bin glyph slot 0x89 with a crisp 1x1 centered small dot (y=4,
    // vertically centered on lowercase x-height 2..6 and the 13px footer bar) and map U+00B7.
    constexpr int kDotGlyph = 0x89;
    int16_t glyphCount = *reinterpret_cast<int16_t*>(0x5f91ec);
    uint8_t*  numRects = *reinterpret_cast<uint8_t**>(0x5f91f0);
    uint8_t*  advances = *reinterpret_cast<uint8_t**>(0x5f91f4);
    uint8_t** rectX    = *reinterpret_cast<uint8_t***>(0x5f91f8);
    uint8_t** rectY    = *reinterpret_cast<uint8_t***>(0x5f91fc);
    uint8_t** rectW    = *reinterpret_cast<uint8_t***>(0x5f9200);
    uint8_t** rectH    = *reinterpret_cast<uint8_t***>(0x5f9204);
    if (glyphCount <= kDotGlyph || !numRects || !advances || !rectX || !rectY || !rectW || !rectH) {
        return;
    }

    using EngineNewArrFn = void*(__cdecl*)(size_t);
    using EngineDelArrFn = void(__cdecl*)(void*);
    auto engineNewArr = reinterpret_cast<EngineNewArrFn>(0x4ba506);
    auto engineDelArr = reinterpret_cast<EngineDelArrFn>(0x4baac2);

    auto* xBuf = static_cast<uint8_t*>(engineNewArr(1));
    auto* yBuf = static_cast<uint8_t*>(engineNewArr(1));
    auto* wBuf = static_cast<uint8_t*>(engineNewArr(1));
    auto* hBuf = static_cast<uint8_t*>(engineNewArr(1));
    if (!xBuf || !yBuf || !wBuf || !hBuf) {
        if (xBuf) engineDelArr(xBuf);
        if (yBuf) engineDelArr(yBuf);
        if (wBuf) engineDelArr(wBuf);
        if (hBuf) engineDelArr(hBuf);
        return;
    }

    xBuf[0] = 0;
    yBuf[0] = 4;
    wBuf[0] = 1;
    hBuf[0] = 1;

    if (rectX[kDotGlyph]) engineDelArr(rectX[kDotGlyph]);
    if (rectY[kDotGlyph]) engineDelArr(rectY[kDotGlyph]);
    if (rectW[kDotGlyph]) engineDelArr(rectW[kDotGlyph]);
    if (rectH[kDotGlyph]) engineDelArr(rectH[kDotGlyph]);

    rectX[kDotGlyph]    = xBuf;
    rectY[kDotGlyph]    = yBuf;
    rectW[kDotGlyph]    = wBuf;
    rectH[kDotGlyph]    = hBuf;
    numRects[kDotGlyph] = 1;
    advances[kDotGlyph] = 1;

    reinterpret_cast<void(__cdecl*)(uint32_t, int)>(0x4a5b90)(0x00b7u, kDotGlyph);
}

static EdgeWString* __fastcall LoadMenuFooterTicker_Impl(
    void* locMgr, void* /*edx*/, EdgeWString* outWstr, const EdgeString* keyStr
) {
    using LocGetFn = EdgeWString*(__thiscall*)(void*, EdgeWString*, const EdgeString*);
    EdgeWString* res = reinterpret_cast<LocGetFn>(0x4f1e00)(locMgr, outWstr, keyStr);
    if (outWstr == nullptr) {
        return res;
    }

    const wchar_t* origPtr = (outWstr->cap >= 8) ? outWstr->ptr : outWstr->buf;
    std::wstring orig;
    if (origPtr != nullptr && outWstr->size > 0) {
        orig.assign(origPtr, outWstr->size);
        while (!orig.empty() && orig.back() == L'\0') {
            orig.pop_back();
        }
    }

    // Separate each text group (leading mod credit + original ticker groups separated by 2+ spaces)
    // with a centered small dot (U+00B7, registered in FontInitWithMiddleDot_Impl).
    static constexpr const wchar_t* kLead = L"EDGE enhanced by bacsiemon";
    static constexpr const wchar_t* kSep  = L"  \u00b7  ";

    std::wstring combined = kLead;
    size_t i = 0;
    while (i < orig.size()) {
        while (i < orig.size() && orig[i] == L' ') {
            ++i;
        }
        if (i >= orig.size()) {
            break;
        }
        size_t start = i;
        while (i < orig.size()) {
            if (orig[i] == L' ' && (i + 1) < orig.size() && orig[i + 1] == L' ') {
                break;
            }
            ++i;
        }
        size_t end = i;
        while (end > start && orig[end - 1] == L' ') {
            --end;
        }
        if (end > start) {
            combined.append(kSep);
            combined.append(orig, start, end - start);
        }
    }

    using EngineNewFn = void*(__cdecl*)(size_t);
    auto* heapBuf = static_cast<wchar_t*>(
        reinterpret_cast<EngineNewFn>(0x4ba640)((combined.size() + 1) * sizeof(wchar_t))
    );
    if (heapBuf != nullptr) {
        std::memcpy(heapBuf, combined.c_str(), (combined.size() + 1) * sizeof(wchar_t));
        outWstr->free_if_heap();
        outWstr->ptr  = heapBuf;
        outWstr->size = static_cast<uint32_t>(combined.size());
        outWstr->cap  = static_cast<uint32_t>(combined.size());
    }

    return res;
}

} // namespace

void RegisterMenuLayout() {
    using namespace edgemod;

    // 2. MainMenu 6 rows (edge challenge, scores, options, instructions, credits, exit game), Instructions -> MainMenu, Credits -> MainMenu
    {
        // MainMenu row count 5 -> 6
        const uint8_t exHit5[5] = {0x83, 0xfe, 0x05, 0x7c, 0xd6};
        const uint8_t rpHit6[5] = {0x83, 0xfe, 0x06, 0x7c, 0xd6};
        RegBytes(0x4b97c5, exHit5, rpHit6, 5);

        const uint8_t exRenCmp5[10] = {0x43, 0x83, 0xfb, 0x05, 0x0f, 0x8c, 0xd0, 0xfe, 0xff, 0xff};
        const uint8_t rpRenCmp6[10] = {0x43, 0x83, 0xfb, 0x06, 0x0f, 0x8c, 0xd0, 0xfe, 0xff, 0xff};
        RegBytes(0x4b9fd8, exRenCmp5, rpRenCmp6, 10);

        const uint8_t exUpWrap[7] = {0xc7, 0x46, 0x10, 0x04, 0x00, 0x00, 0x00};
        const uint8_t rpUpWrap[7] = {0xc7, 0x46, 0x10, 0x05, 0x00, 0x00, 0x00};
        RegBytes(0x4ba1a4, exUpWrap, rpUpWrap, 7);

        const uint8_t exDnWrap[6] = {0x83, 0x7e, 0x10, 0x05, 0x7c, 0x2e};
        const uint8_t rpDnWrap[6] = {0x83, 0x7e, 0x10, 0x06, 0x7c, 0x2e};
        RegBytes(0x4ba1bd, exDnWrap, rpDnWrap, 6);

        // MainMenu row string IDs, action dispatch, and return focus
        const uint8_t exGetStrId[9] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x83, 0xf8, 0x04};
        RegRelJmp(0x4b9800, exGetStrId, 9, 5, &hk_mainMenuGetRowStrId, 0x90, 0x4b983c);

        // NOTE: keep totalSpan=5 at 0x4b9ee3 so 0x4b9eb5's jump target at 0x4b9eef stays intact!
        const uint8_t exRenStrId[12] = {0x83, 0xfb, 0x04, 0x77, 0x2f, 0xff, 0x24, 0x9d, 0x40, 0xa0, 0x4b, 0x00};
        RegRelJmp(0x4b9ee3, exRenStrId, 12, 5, &hk_mainMenuRenderRowStrId, 0x90, 0x4b9f1c);

        const uint8_t exAct[12] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x20, 0xa1, 0xa0, 0x44, 0x5f, 0x00, 0x33};
        RegRelJmp(0x4ba060, exAct, 12, 5, &hk_mainMenuAction, 0x90, 0x4ba125);

        const uint8_t exFocus[45] = {
            0x83, 0xf8, 0x0b, 0x75, 0x09, 0xc7, 0x46, 0x10, 0x01, 0x00, 0x00, 0x00, 0xeb, 0x22,
            0x83, 0xf8, 0x09, 0x75, 0x09, 0xc7, 0x46, 0x10, 0x02, 0x00, 0x00, 0x00, 0xeb, 0x14,
            0x33, 0xc9, 0x83, 0xf8, 0x0f, 0x0f, 0x95, 0xc1, 0x49, 0x83, 0xe1, 0x04, 0x89, 0x4e, 0x10, 0xeb, 0x03
        };
        RegRelJmp(0x4ba2de, exFocus, 45, 5, &hk_mainMenuFocus, 0x90, 0x4ba30b);

        // InstructionsMenu returns to MainMenu (2) instead of ModeSelect (3)
        const uint8_t exInstr3[2] = {0x6a, 0x03};
        const uint8_t rpInstr2[2] = {0x6a, 0x02};
        RegBytes(0x4b3860, exInstr3, rpInstr2, 2);
        RegBytes(0x4b3a15, exInstr3, rpInstr2, 2);

        auto b3c = [](uint32_t va, uint8_t op1, uint8_t op2, uint8_t eo, uint8_t en) {
            uint8_t ex[3] = {op1, op2, eo}, rp[3] = {op1, op2, en};
            RegBytes(va, ex, rp, 3);
        };
        b3c(0x4a17e1, 0x83, 0xe0, 0x07, 0x00);
        b3c(0x4a18f5, 0x83, 0xe2, 0x07, 0x00);
        b3c(0x4a192a, 0x83, 0xe0, 0x07, 0x00);
        b3c(0x4a1977, 0x83, 0xe0, 0x07, 0x00);
        b3c(0x4a1999, 0x83, 0xe2, 0x07, 0x00);
        {
            const uint8_t ex[2] = {0x6a, 0x09}, rp[2] = {0x6a, 0x02};
            RegBytes(0x4a19ae, ex, rp, 2);
            RegBytes(0x4a1a5d, ex, rp, 2);
        }
    }

    // ModeSelect row 0 (continue vs new game)
    {
        // ModeSelect::getRowStringId case 0 (0x4b8b02..0x4b8b14): show "new game" when no level completed, "continue" otherwise
        const uint8_t exMsRow0[18] = {
            0x0f, 0xb6, 0x41, 0x14, 0xf7, 0xd8, 0x1b, 0xc0,
            0x83, 0xe0, 0xfb, 0x83, 0xc0, 0x07, 0x5d, 0xc2, 0x04, 0x00
        };
        RegRelJmp(0x4b8b02, exMsRow0, 18, 5, &hk_modeSelectRow0StrId, 0x90, 0x4b8b14);
    }

    // 10. Global Menu Widening (320px -> 368px leftward, preserving right edge & rainbow border)
    {
        // Shared menu width constant (.rdata 0x589ddc: 320 -> 368)
        static const uint8_t exMenuW[4] = {0x40, 0x01, 0x00, 0x00};
        static const uint8_t rpMenuW[4] = {0x70, 0x01, 0x00, 0x00};
        RegBytes(0x589ddc, exMenuW, rpMenuW, 4);

        // Shared base point, dark background strip, and rainbow border hooks
        static const uint8_t exBasePt[8] = {0x55, 0x8b, 0xec, 0xa1, 0x80, 0x90, 0x5f, 0x00};
        RegRelJmp(0x496030, exBasePt, 8, 5, reinterpret_cast<void*>(&GetMenuBasePt_Impl), 0x90);

        static const uint8_t exStrip[8] = {0x55, 0x8b, 0xec, 0x51, 0x8d, 0x45, 0xfc, 0x50};
        RegRelJmp(0x496070, exStrip, 8, 5, reinterpret_cast<void*>(&DrawMenuStrip_Impl), 0x90);

        static const uint8_t exBorder[8] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0xa1, 0x80};
        RegRelJmp(0x4960c0, exBorder, 8, 5, reinterpret_cast<void*>(&DrawMenuRainbowBorder_Impl), 0x90);

        auto patchPush32 = [](uint32_t va, uint8_t oldLo, uint8_t newLo) {
            uint8_t ex[5] = {0x68, oldLo, 0x01, 0x00, 0x00};
            uint8_t rp[5] = {0x68, newLo, 0x01, 0x00, 0x00};
            RegBytes(va, ex, rp, 5);
        };
        auto patchMovEbp32 = [](uint32_t va, int8_t disp, uint8_t oldLo, uint8_t newLo) {
            uint8_t ex[7] = {0xc7, 0x45, static_cast<uint8_t>(disp), oldLo, 0x01, 0x00, 0x00};
            uint8_t rp[7] = {0xc7, 0x45, static_cast<uint8_t>(disp), newLo, 0x01, 0x00, 0x00};
            RegBytes(va, ex, rp, 7);
        };

        // Header outline (0x13c -> 0x16c) & Instruction dividers (0x13c -> 0x16c)
        for (uint32_t va : {
            0x4b9d01u, 0x4b2d13u, 0x4b92d9u, 0x4b2046u, 0x4af9a3u,
            0x4b59efu, 0x4b7ec1u, 0x4b85c1u, 0x4b85f9u,
            0x4b40efu, 0x4b4654u, 0x4b467du, 0x4b47d0u, 0x4b47feu,
            0x4b494du, 0x4b497au, 0x4b4ac2u, 0x4b4aefu, 0x4b4c3du,
            0x4b4c6bu, 0x4b4dddu, 0x4b4e06u, 0x4b4fdau,
            0x4a914bu, 0x4ad318u, 0x4ae04au, 0x4ae073u
        }) {
            patchPush32(va, 0x3c, 0x6c);
        }

        // Header fill (0x138 -> 0x168)
        for (uint32_t va : {
            0x4b9d39u, 0x4b2d4bu, 0x4b9311u, 0x4b207eu, 0x4af9edu,
            0x4b5a2au, 0x4b7f02u, 0x4b4126u, 0x4a9186u
        }) {
            patchPush32(va, 0x38, 0x68);
        }

        // Front-end menus: suppress 2px #3b3b3b header outline and expand #7d7d7d header fill flush to rainbow border
        {
            struct CallSite { uint32_t va; uint8_t exp[5]; };
            const CallSite outlineSites[9] = {
                {0x4b9d12u, {0xe8, 0x59, 0xe9, 0xfc, 0xff}}, // MainMenu
                {0x4b2d24u, {0xe8, 0x47, 0x59, 0xfd, 0xff}}, // OptionsMenu
                {0x4b92eau, {0xe8, 0x81, 0xf3, 0xfc, 0xff}}, // ModeSelectMenu
                {0x4b2057u, {0xe8, 0x14, 0x66, 0xfd, 0xff}}, // ScoresSelectMenu
                {0x4af9b7u, {0xe8, 0xb4, 0x8c, 0xfd, 0xff}}, // ScoresMenu
                {0x4b5a03u, {0xe8, 0x68, 0x2c, 0xfd, 0xff}}, // ConfirmResetMenu
                {0x4b7ed5u, {0xe8, 0x96, 0x07, 0xfd, 0xff}}, // LevelSelectMenu
                {0x4b40ffu, {0xe8, 0x6c, 0x45, 0xfd, 0xff}}, // InstructionsMenu
                {0x4a915fu, {0xe8, 0x0c, 0xf5, 0xfd, 0xff}}, // ConfirmExitGameMenu
            };
            for (const auto& s : outlineSites) {
                RegRelCall(s.va, s.exp, 5, 5, reinterpret_cast<void*>(&SkipMenuHeaderOutline_Impl));
            }
            const CallSite fillSites[9] = {
                {0x4b9d4au, {0xe8, 0x21, 0xe9, 0xfc, 0xff}}, // MainMenu
                {0x4b2d5cu, {0xe8, 0x0f, 0x59, 0xfd, 0xff}}, // OptionsMenu
                {0x4b9322u, {0xe8, 0x49, 0xf3, 0xfc, 0xff}}, // ModeSelectMenu
                {0x4b208fu, {0xe8, 0xdc, 0x65, 0xfd, 0xff}}, // ScoresSelectMenu
                {0x4af9feu, {0xe8, 0x6d, 0x8c, 0xfd, 0xff}}, // ScoresMenu
                {0x4b5a3bu, {0xe8, 0x30, 0x2c, 0xfd, 0xff}}, // ConfirmResetMenu
                {0x4b7f13u, {0xe8, 0x58, 0x07, 0xfd, 0xff}}, // LevelSelectMenu
                {0x4b4136u, {0xe8, 0x35, 0x45, 0xfd, 0xff}}, // InstructionsMenu
                {0x4a9197u, {0xe8, 0xd4, 0xf4, 0xfd, 0xff}}, // ConfirmExitGameMenu
            };
            for (const auto& s : fillSites) {
                RegRelCall(s.va, s.exp, 5, 5, reinterpret_cast<void*>(&DrawExpandedMenuHeaderFill_Impl));
            }
            // Soft off-white (#f4f4f4) front-end panel background so pure-white tiles/cards/buttons read as layered surfaces.
            const CallSite panelBgSites[9] = {
                {0x4a1dbcu, {0xe8, 0xaf, 0x68, 0xfe, 0xff}}, // CreditsMenu (completion screen)
                {0x4af982u, {0xe8, 0xe9, 0x8c, 0xfd, 0xff}}, // ScoresMenu
                {0x4b201fu, {0xe8, 0x4c, 0x66, 0xfd, 0xff}}, // ScoresSelectMenu
                {0x4b28fcu, {0xe8, 0x6f, 0x5d, 0xfd, 0xff}}, // OptionsMenu
                {0x4b40c8u, {0xe8, 0xa3, 0x45, 0xfd, 0xff}}, // InstructionsMenu
                {0x4b59ceu, {0xe8, 0x9d, 0x2c, 0xfd, 0xff}}, // ConfirmResetMenu
                {0x4b7ea0u, {0xe8, 0xcb, 0x07, 0xfd, 0xff}}, // LevelSelectMenu
                {0x4b92b2u, {0xe8, 0xb9, 0xf3, 0xfc, 0xff}}, // ModeSelectMenu
                {0x4b99f1u, {0xe8, 0x7a, 0xec, 0xfc, 0xff}}, // MainMenu
            };
            for (const auto& s : panelBgSites) {
                RegRelCall(s.va, s.exp, 5, 5, reinterpret_cast<void*>(&DrawFrontEndPanelBg_Impl));
            }
            // Route front-end menu fade-to-white lerps to #f4f4f4 so buttons, headers, tiles, and score cards
            // vanish cleanly into the off-white panel instead of flashing #ffffff during transitions.
            static const uint8_t exColorLerp[7] = {0x55, 0x8b, 0xec, 0x53, 0x8b, 0x5d, 0x10};
            RegRelJmp(0x488530u, exColorLerp, 7, 5, reinterpret_cast<void*>(&ColorLerp_Impl), 0x90);
            // ConfirmExitGameMenu animated panel & 2px rainbow border expanded to match outer bounds
            static const uint8_t exCegBg[5] = {0xe8, 0x93, 0xf7, 0xfd, 0xff};
            RegRelCall(0x4a8ed8u, exCegBg, 5, 5, reinterpret_cast<void*>(&DrawConfirmExitBg_Impl));
            static const uint8_t exCegRb[5] = {0xe8, 0x68, 0xca, 0xfe, 0xff};
            RegRelCall(0x4a94c3u, exCegRb, 5, 5, reinterpret_cast<void*>(&DrawConfirmExitRainbow_Impl));

            // Post-game black CreditsMenu fade & background expanded across old 6px side strips
            static const uint8_t exCredFade[5] = {0xe8, 0x69, 0x6b, 0xfe, 0xff};
            RegRelCall(0x4a1b02u, exCredFade, 5, 5, reinterpret_cast<void*>(&DrawExpandedCreditsFadeBg_Impl));
            static const uint8_t exCredBg[5] = {0xe8, 0xbc, 0x6a, 0xfe, 0xff};
            RegRelCall(0x4a1bafu, exCredBg, 5, 5, reinterpret_cast<void*>(&DrawExpandedCreditsBg_Impl));

            // Level Select: remove gray tile-grid well & top info banner fills, switch level title to #3b3b3b,
            // and add a flush 1px divider below the info section.
            static const uint8_t exLsGridBg[5]  = {0xe8, 0x38, 0x06, 0xfd, 0xff};
            static const uint8_t exLsScissor[5] = {0xe8, 0xa9, 0xdb, 0xf4, 0xff};
            static const uint8_t exLsTitle[5]   = {0x68, 0xff, 0xff, 0xff, 0x00};
            static const uint8_t rpLsTitle[5]   = {0x68, 0x3b, 0x3b, 0x3b, 0x00};
            static const uint8_t exLsTopBg[5]   = {0xe8, 0x99, 0x00, 0xfd, 0xff};
            static const uint8_t exLsBotBg[5]   = {0xe8, 0x61, 0x00, 0xfd, 0xff};
            RegRelCall(0x4b8033u, exLsGridBg, 5, 5, reinterpret_cast<void*>(&SkipMenuHeaderOutline_Impl));
            RegRelCall(0x4b8522u, exLsScissor, 5, 5, reinterpret_cast<void*>(&SetExpandedMenuScissor_Impl));
            RegBytes(0x4b858au, exLsTitle, rpLsTitle, 5);
            RegRelCall(0x4b85d2u, exLsTopBg, 5, 5, reinterpret_cast<void*>(&SkipMenuHeaderOutline_Impl));
            RegRelCall(0x4b860au, exLsBotBg, 5, 5, reinterpret_cast<void*>(&DrawLsInfoDivider_Impl));

            // Scores Menu: remove #a0a0a0 gray card well (add flush 1px top/bottom scroll hairlines),
            // remove slot 0 prism card from the 3-col grid, draw HUD-style prism counter at top-left,
            // and add bottom-right toggling "prisms" / "scores" manual card-flip button.
            static const uint8_t exScScissor[5] = {0xe8, 0xc1, 0x65, 0xf5, 0xff};
            static const uint8_t exScWell[5]    = {0xe8, 0x27, 0x8b, 0xfd, 0xff};
            static const uint8_t exScInc[1]     = {0x41};
            static const uint8_t rpScInc[1]     = {0x90};
            static const uint8_t exScSkip[9]    = {0x8b, 0x8d, 0x74, 0xff, 0xff, 0xff, 0x8b, 0x55, 0xb4};
            static const uint8_t exScGrid[12]   = {0x46, 0x89, 0x85, 0x64, 0xff, 0xff, 0xff, 0xb8, 0x56, 0x55, 0x55, 0x55};
            static const uint8_t exScBtn[5]     = {0xe8, 0x04, 0x54, 0xfe, 0xff};
            RegRelCall(0x4afb0au, exScScissor, 5, 5, reinterpret_cast<void*>(&SetExpandedMenuScissor_Impl));
            RegRelCall(0x4afb44u, exScWell, 5, 5, reinterpret_cast<void*>(&DrawScoresWellHairlines_Impl));
            RegBytes(0x4af037u, exScInc, rpScInc, 1);
            RegRelJmp(0x4afb49u, exScSkip, 9, 5, &hk_scoresSkipSlot0PrismCard, 0x90, 0x4afd94u);
            RegRelJmp(0x4afe56u, exScGrid, 12, 5, &hk_scoresCardGridXY, 0x90, 0x4afe85u);
            RegRelCall(0x4b0da7u, exScBtn, 5, 5, &hk_scoresDrawButtonsAndPrisms);
        }

        // Full menu width pushes (0x140 -> 0x170)
        for (uint32_t va : {0x4afb36u, 0x4abd41u, 0x4ad296u, 0x4ae022u, 0x4ae0f6u, 0x4ae267u}) {
            patchPush32(va, 0x40, 0x70);
        }

        // Stack-slot width writes (header scissor, scroll rect, Pause P0 hit rect)
        patchMovEbp32(0x4b9d91u, -0x0c, 0x38, 0x68);
        patchMovEbp32(0x4afb00u, -0x0c, 0x40, 0x70);
        patchMovEbp32(0x4b4229u, -0x0c, 0x40, 0x70);
        patchMovEbp32(0x4ace74u, -0x10, 0x3c, 0x6c);

        // Debrief, Scores, and Instructions 0x140 -> 0x170 adjustments
        {
            const uint8_t exDebHit[6] = {0x8d, 0x8b, 0x40, 0x01, 0x00, 0x00};
            const uint8_t rpDebHit[6] = {0x8d, 0x8b, 0x70, 0x01, 0x00, 0x00};
            RegBytes(0x4a95b4, exDebHit, rpDebHit, 6);

            const uint8_t exDebTxt[5] = {0x05, 0x40, 0x01, 0x00, 0x00};
            const uint8_t rpDebTxt[5] = {0x05, 0x70, 0x01, 0x00, 0x00};
            RegBytes(0x4a9de2, exDebTxt, rpDebTxt, 5);

            const uint8_t exScTouch[6] = {0x81, 0xc3, 0x40, 0x01, 0x00, 0x00};
            const uint8_t rpScTouch[6] = {0x81, 0xc3, 0x70, 0x01, 0x00, 0x00};
            RegBytes(0x4af356, exScTouch, rpScTouch, 6);
            RegBytes(0x4b3942, exScTouch, rpScTouch, 6);
        }

        // Pause Page 2 pane shift (+0x30) & centered Yes/No boxes (+0x18 within pane)
        {
            auto patchAddEax = [](uint32_t va, uint8_t oldLo, uint8_t oldHi, uint8_t newLo, uint8_t newHi) {
                uint8_t ex[5] = {0x05, oldLo, oldHi, 0x00, 0x00};
                uint8_t rp[5] = {0x05, newLo, newHi, 0x00, 0x00};
                RegBytes(va, ex, rp, 5);
            };
            auto patchAddReg = [](uint32_t va, uint8_t modrm, uint8_t oldLo, uint8_t oldHi, uint8_t newLo, uint8_t newHi) {
                uint8_t ex[6] = {0x81, modrm, oldLo, oldHi, 0x00, 0x00};
                uint8_t rp[6] = {0x81, modrm, newLo, newHi, 0x00, 0x00};
                RegBytes(va, ex, rp, 6);
            };
            patchAddEax(0x4ae02c, 0x40, 0x01, 0x70, 0x01);
            patchAddReg(0x4ae054, 0xc1, 0x42, 0x01, 0x72, 0x01);
            patchAddReg(0x4ae07d, 0xc2, 0x42, 0x01, 0x72, 0x01);
            patchAddEax(0x4ae0bb, 0x58, 0x01, 0x7c, 0x01);
            patchAddEax(0x4ae100, 0x40, 0x01, 0x70, 0x01);
            patchAddReg(0x4ae140, 0xc2, 0x4c, 0x01, 0x94, 0x01);
            patchAddReg(0x4ae171, 0xc2, 0xf8, 0x01, 0x40, 0x02);
            patchAddEax(0x4ae1ca, 0x87, 0x01, 0xcf, 0x01);
            patchAddEax(0x4ae224, 0x33, 0x02, 0x7b, 0x02);

            const uint8_t exHitY[3] = {0x83, 0xc1, 0x0c};
            const uint8_t rpHitY[3] = {0x83, 0xc1, 0x24};
            RegBytes(0x4ac87e, exHitY, rpHitY, 3);
            patchAddReg(0x4ac8cc, 0xc1, 0xb8, 0x00, 0xd0, 0x00);

            // Pause P0 parent slots match Options tab slot size (0x26 stride, 0x25 fill, +0x6e text Y)
            {
                static const uint8_t exP0BoxH[5] = {0x68, 0xa8, 0x00, 0x00, 0x00};
                static const uint8_t rpP0BoxH[5] = {0x68, 0xc1, 0x00, 0x00, 0x00};
                RegBytes(0x4ad291, exP0BoxH, rpP0BoxH, 5);

                static const uint8_t exP0Mul[7] = {0x8b, 0xc7, 0xc1, 0xe0, 0x05, 0x03, 0xc7};
                static const uint8_t rpP0Mul[7] = {0x6b, 0xc7, 0x26, 0x90, 0x90, 0x90, 0x90};
                RegBytes(0x4ad2b9, exP0Mul, rpP0Mul, 7);

                static const uint8_t exP0FillH[2] = {0x6a, 0x20};
                static const uint8_t rpP0FillH[2] = {0x6a, 0x25};
                RegBytes(0x4ad310, exP0FillH, rpP0FillH, 2);

                static const uint8_t exP0TxtY[4] = {0x8d, 0x54, 0x31, 0x6b};
                static const uint8_t rpP0TxtY[4] = {0x8d, 0x54, 0x31, 0x6e};
                RegBytes(0x4ad403, exP0TxtY, rpP0TxtY, 4);

                static const uint8_t exP0HitStride[7] = {0xc7, 0x45, 0xfc, 0x21, 0x00, 0x00, 0x00};
                static const uint8_t rpP0HitStride[7] = {0xc7, 0x45, 0xfc, 0x26, 0x00, 0x00, 0x00};
                RegBytes(0x4ace6a, exP0HitStride, rpP0HitStride, 7);

                static const uint8_t exP0HitH[7] = {0xc7, 0x45, 0xf4, 0x20, 0x00, 0x00, 0x00};
                static const uint8_t rpP0HitH[7] = {0xc7, 0x45, 0xf4, 0x25, 0x00, 0x00, 0x00};
                RegBytes(0x4ace7b, exP0HitH, rpP0HitH, 7);
            }
        }

        // Alignment fixes for widened (320 -> 368, +0x30) sibling & debrief menus
        {
            auto patchOp1Imm8 = [](uint32_t va, uint8_t op, uint8_t modrm, uint8_t oldV, uint8_t newV) {
                uint8_t ex[3] = {op, modrm, oldV};
                uint8_t rp[3] = {op, modrm, newV};
                RegBytes(va, ex, rp, 3);
            };
            auto patchAddImm32 = [](uint32_t va, uint8_t modrm, uint32_t oldV, uint32_t newV) {
                uint8_t ex[6] = {0x81, modrm,
                                 static_cast<uint8_t>(oldV), static_cast<uint8_t>(oldV >> 8),
                                 static_cast<uint8_t>(oldV >> 16), static_cast<uint8_t>(oldV >> 24)};
                uint8_t rp[6] = {0x81, modrm,
                                 static_cast<uint8_t>(newV), static_cast<uint8_t>(newV >> 8),
                                 static_cast<uint8_t>(newV >> 16), static_cast<uint8_t>(newV >> 24)};
                RegBytes(va, ex, rp, 6);
            };
            auto patchAddEaxImm32 = [](uint32_t va, uint32_t oldV, uint32_t newV) {
                uint8_t ex[5] = {0x05, static_cast<uint8_t>(oldV), static_cast<uint8_t>(oldV >> 8),
                                 static_cast<uint8_t>(oldV >> 16), static_cast<uint8_t>(oldV >> 24)};
                uint8_t rp[5] = {0x05, static_cast<uint8_t>(newV), static_cast<uint8_t>(newV >> 8),
                                 static_cast<uint8_t>(newV >> 16), static_cast<uint8_t>(newV >> 24)};
                RegBytes(va, ex, rp, 5);
            };
            auto patchLeaImm32 = [](uint32_t va, uint8_t modrm, uint32_t oldV, uint32_t newV) {
                uint8_t ex[6] = {0x8d, modrm,
                                 static_cast<uint8_t>(oldV), static_cast<uint8_t>(oldV >> 8),
                                 static_cast<uint8_t>(oldV >> 16), static_cast<uint8_t>(oldV >> 24)};
                uint8_t rp[6] = {0x8d, modrm,
                                 static_cast<uint8_t>(newV), static_cast<uint8_t>(newV >> 8),
                                 static_cast<uint8_t>(newV >> 16), static_cast<uint8_t>(newV >> 24)};
                RegBytes(va, ex, rp, 6);
            };
            auto patchLeaSibImm32 = [](uint32_t va, uint8_t modrm, uint8_t sib, uint32_t oldV, uint32_t newV) {
                uint8_t ex[7] = {0x8d, modrm, sib,
                                 static_cast<uint8_t>(oldV), static_cast<uint8_t>(oldV >> 8),
                                 static_cast<uint8_t>(oldV >> 16), static_cast<uint8_t>(oldV >> 24)};
                uint8_t rp[7] = {0x8d, modrm, sib,
                                 static_cast<uint8_t>(newV), static_cast<uint8_t>(newV >> 8),
                                 static_cast<uint8_t>(newV >> 16), static_cast<uint8_t>(newV >> 24)};
                RegBytes(va, ex, rp, 7);
            };
            auto patchLeaSibImm8 = [](uint32_t va, uint8_t modrm, uint8_t sib, uint8_t oldV, uint8_t newV) {
                uint8_t ex[4] = {0x8d, modrm, sib, oldV};
                uint8_t rp[4] = {0x8d, modrm, sib, newV};
                RegBytes(va, ex, rp, 4);
            };

            struct ArrowVtx { uint32_t va; uint8_t op; uint8_t modrm; uint32_t oldV; };
            static constexpr ArrowVtx kArrowTable[] = {
                // ScoresMenu scroll arrows (+0x18)
                {0x4b0dfe, 0x8d, 0x90, 0x87}, {0x4b0e1a, 0x8d, 0x90, 0xb9}, {0x4b0e3a, 0x05, 0x00, 0xa0},
                {0x4b0e91, 0x8d, 0x90, 0x8c}, {0x4b0ead, 0x8d, 0x90, 0xb4}, {0x4b0ecd, 0x05, 0x00, 0xa0},
                {0x4b0f1b, 0x8d, 0x90, 0x94}, {0x4b0f37, 0x8d, 0x90, 0xac}, {0x4b0f57, 0x05, 0x00, 0xa0},
                {0x4b0fbb, 0x8d, 0x88, 0xa0}, {0x4b0fdb, 0x8d, 0x90, 0xb9}, {0x4b0ff4, 0x05, 0x00, 0x87},
                {0x4b1054, 0x8d, 0x90, 0xa0}, {0x4b106d, 0x8d, 0x88, 0xb4}, {0x4b1086, 0x05, 0x00, 0x8c},
                {0x4b10dd, 0x8d, 0x90, 0xa0}, {0x4b10f6, 0x8d, 0x88, 0xac}, {0x4b110f, 0x05, 0x00, 0x94},
                // InstructionsMenu scroll arrows (+0x18)
                {0x4b5110, 0x8d, 0x90, 0x87}, {0x4b512c, 0x8d, 0x90, 0xb9}, {0x4b514c, 0x05, 0x00, 0xa0},
                {0x4b519f, 0x8d, 0x90, 0x8c}, {0x4b51bb, 0x8d, 0x90, 0xb4}, {0x4b51db, 0x05, 0x00, 0xa0},
                {0x4b522a, 0x8d, 0x90, 0x94}, {0x4b5246, 0x8d, 0x90, 0xac}, {0x4b5266, 0x05, 0x00, 0xa0},
                {0x4b52ca, 0x8d, 0x88, 0xa0}, {0x4b52ea, 0x8d, 0x90, 0xb9}, {0x4b5303, 0x05, 0x00, 0x87},
                {0x4b535f, 0x8d, 0x90, 0xa0}, {0x4b5378, 0x8d, 0x88, 0xb4}, {0x4b5391, 0x05, 0x00, 0x8c},
                {0x4b53e9, 0x8d, 0x88, 0xa0}, {0x4b5402, 0x8d, 0x90, 0xac}, {0x4b541b, 0x05, 0x00, 0x94},
            };
            for (const auto& v : kArrowTable) {
                if (v.op == 0x05) patchAddEaxImm32(v.va, v.oldV, v.oldV + 0x18u);
                else              patchLeaImm32(v.va, v.modrm, v.oldV, v.oldV + 0x18u);
            }

            // ScoresMenu: arrow hitTests (+0x18); 3-col cards & slot-0 removal handled by hk_scoresCardGridXY
            patchAddImm32(0x4af243, 0xc1, 0x82, 0x9a);
            patchAddEaxImm32(0x4af2a3, 0x82, 0x9a);
            patchAddImm32(0x4af48d, 0xc1, 0x82, 0x9a);
            patchAddEaxImm32(0x4af4ca, 0x82, 0x9a);

            {
                static const uint8_t exBoxW[5] = {0x68, 0xf3, 0x00, 0x00, 0x00};
                static const uint8_t rpBoxW[5] = {0x68, 0x24, 0x01, 0x00, 0x00};
                RegBytes(0x4b801f, exBoxW, rpBoxW, 5);

                static const uint8_t exSciW[7] = {0xc7, 0x45, 0xf4, 0xf3, 0x00, 0x00, 0x00};
                static const uint8_t rpSciW[7] = {0xc7, 0x45, 0xf4, 0x24, 0x01, 0x00, 0x00};
                RegBytes(0x4b805a, exSciW, rpSciW, 7);
            }
            patchOp1Imm8(0x4b6348, 0x83, 0xf8, 0x05, 0x06);
            patchOp1Imm8(0x4b6351, 0x83, 0xc0, 0xfb, 0xfa);
            patchOp1Imm8(0x4b637c, 0x83, 0xe8, 0x05, 0x06);
            patchOp1Imm8(0x4b6398, 0x83, 0xe9, 0x05, 0x06);
            patchOp1Imm8(0x4b63a3, 0x83, 0xc0, 0x05, 0x06);
            patchOp1Imm8(0x4b63c8, 0x83, 0xc2, 0x05, 0x06);
            patchAddEaxImm32(0x4b67aa, 0xca, 0xfa);
            patchLeaImm32(0x4b6894, 0xb9, 0x115, 0x14a);
            patchOp1Imm8(0x4b802b, 0x83, 0xc2, 0x22, 0x26);
            patchOp1Imm8(0x4b803e, 0x83, 0xc0, 0x22, 0x26);
            patchAddImm32(0x4b8435, 0xc1, 0x126, 0x157);
            patchAddImm32(0x4b846f, 0xc2, 0x122, 0x153);
            patchAddImm32(0x4b84be, 0xc1, 0x122, 0x153);
            patchOp1Imm8(0x4b86df, 0x83, 0xc2, 0x37, 0x7f);
            patchLeaSibImm8(0x4b8753, 0x44, 0x0a, 0x2f, 0x77);
            patchAddImm32(0x4b88f5, 0xc1, 0xcf, 0xff);

            // InstructionsMenu: scroll arrow hitTests (+0x18), center 316px images (0x2 -> 0x1a) & "10.14" (0xdc -> 0xf4)
            patchLeaImm32(0x4b3a2d, 0x8b, 0x82, 0x9a);
            patchLeaImm32(0x4b3cb7, 0x8b, 0x82, 0x9a);
            patchAddEaxImm32(0x4b3d04, 0x82, 0x9a);
            patchOp1Imm8(0x4b4364, 0x83, 0xc1, 0x02, 0x1a);
            patchOp1Imm8(0x4b4459, 0x83, 0xc2, 0x02, 0x1a);
            patchOp1Imm8(0x4b4547, 0x83, 0xc2, 0x02, 0x1a);
            patchAddImm32(0x4b4569, 0xc2, 0xdc, 0xf4);

            // DebriefMenu: right-aligned times, rank card & text (+0x30)
            patchAddEaxImm32(0x4aa1b3, 0x13a, 0x16a);
            patchAddEaxImm32(0x4aa667, 0x13a, 0x16a);
            patchAddImm32(0x4aa9ef, 0xc2, 0x13a, 0x16a);
            patchAddEaxImm32(0x4ab0a1, 0x9c, 0xcc);
            patchAddEaxImm32(0x4ab100, 0x9d, 0xcd);
            patchAddImm32(0x4ab179, 0xc1, 0xe2, 0x112);
            patchAddEaxImm32(0x4ab31d, 0xe2, 0x112);
            patchAddImm32(0x4ab4d1, 0xc2, 0xdc, 0x10c);
            patchLeaSibImm32(0x4ab540, 0x84, 0x10, 0xdc, 0x10c);
            patchAddImm32(0x4ab580, 0xc2, 0xe2, 0x112);

            // ScoresSelect (+0x30 right values), ExitConfirm (prompt +0x18, right btn +0x30), Credits back (+0x30), ConfirmDialog (+0x18)
            patchAddImm32(0x4b3026, 0xc1, 0xe6, 0x116);
            patchAddImm32(0x4b31ad, 0xc1, 0xe6, 0x116);
            patchAddImm32(0x4b330c, 0xc2, 0xe6, 0x116);
            patchAddImm32(0x4b3448, 0xc2, 0xe6, 0x116);
            patchAddImm32(0x4b359d, 0xc1, 0xe6, 0x116);
            patchAddEaxImm32(0x4b56fb, 0xca, 0xfa);
            patchAddImm32(0x4b5b96, 0xc1, 0xa0, 0xb8);
            patchAddImm32(0x4b5d3a, 0xc1, 0xcf, 0xff);
            patchAddEaxImm32(0x4a16e7, 0xca, 0xfa);
            patchAddEaxImm32(0x4a1767, 0xca, 0xfa);
            patchAddEaxImm32(0x4a18a4, 0xca, 0xfa);
            patchAddImm32(0x4a1eea, 0xc1, 0xcf, 0xff);
            patchOp1Imm8(0x4a8b72, 0x8d, 0x4f, 0xf8, 0x10);
            patchLeaImm32(0x4a8bc2, 0x8f, 0xa4, 0xbc);
            patchOp1Imm8(0x4a922d, 0x83, 0xc1, 0x0a, 0x0b);
            patchOp1Imm8(0x4a9231, 0x83, 0xc2, 0x1e, static_cast<uint8_t>(kMenuTextLeftPad));
            patchOp1Imm8(0x4a92a8, 0x83, 0xc2, 0x0c, 0x24);
            patchOp1Imm8(0x4a9352, 0x83, 0xc0, 0x47, 0x5f);
            patchAddImm32(0x4a93cd, 0xc1, 0xb8, 0xd0);
            patchAddImm32(0x4a9476, 0xc2, 0xf3, 0x10b);
        }
    }

    // 11. Menu text auto-fit when overflow or column overlap is detected
    {
        struct AutoFitSite { uint32_t va; uint8_t exp[5]; void* fn; };
        const AutoFitSite sites[19] = {
            {0x4b9dc6, {0xe8, 0xb5, 0xce, 0xfe, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<342, kMenuTextLeftPad - 0x1e, 1>)},
            {0x4b9fbe, {0xe8, 0xbd, 0xcc, 0xfe, 0xff}, reinterpret_cast<void*>(&hk_mainMenuDrawRowText)},
            {0x4b93dc, {0xe8, 0x9f, 0xd8, 0xfe, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<348, kMenuTextLeftPad - 0x1e, 1>)},
            {0x4b214c, {0xe8, 0x2f, 0x4b, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<348, kMenuTextLeftPad - 0x1e, 1>)},
            {0x4a936d, {0xe8, 0x0e, 0xd9, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<106>)},
            {0x4a948f, {0xe8, 0xec, 0xd7, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<106>)},
            {0x4b7fcc, {0xe8, 0xaf, 0xec, 0xfe, 0xff}, reinterpret_cast<void*>(&hk_categoryHeaderDraw330)},
            {0x4b8659, {0xe8, 0x22, 0xe6, 0xfe, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<256>)},
            {0x4ad41d, {0xe8, 0x5e, 0x98, 0xff, 0xff}, reinterpret_cast<void*>(&hk_pauseP0DrawRowText)},
            {0x4ae0d0, {0xe8, 0xab, 0x8b, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<346>)},
            {0x4ae1df, {0xe8, 0x9c, 0x8a, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<106>)},
            {0x4ae239, {0xe8, 0x42, 0x8a, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<106>)},
            {0x496274, {0xe8, 0x07, 0x0a, 0x01, 0x00}, reinterpret_cast<void*>(&hk_drawButtonText)},
            {0x4a9fa2, {0xe8, 0xd9, 0xcc, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<286>)},
            {0x4aa358, {0xe8, 0x23, 0xc9, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<286>)},
            {0x4abe08, {0xe8, 0x73, 0xae, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<348, kMenuTextLeftPad - 0x16>)},
            {0x4afabc, {0xe8, 0xbf, 0x71, 0xff, 0xff}, reinterpret_cast<void*>(&hk_categoryHeaderDraw330)},
            {0x4b41ec, {0xe8, 0x8f, 0x2a, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<348, kMenuTextLeftPad - 0x1e, 1>)},
            {0x4b5aeb, {0xe8, 0x90, 0x11, 0xff, 0xff}, reinterpret_cast<void*>(&DrawTextAutoFitConst<348, kMenuTextLeftPad - 0x1e, 1>)},
        };
        for (const auto& s : sites) {
            RegRelCall(s.va, s.exp, 5, 5, s.fn);
        }
    }

    // 12. Main menu footer ticker: register centered small dot glyph (U+00B7) & lead with mod credit
    {
        static const uint8_t exFontInit[5] = {0xe8, 0x49, 0xf3, 0xff, 0xff};
        RegRelCall(0x4a6862, exFontInit, 5, 5, reinterpret_cast<void*>(&FontInitWithMiddleDot_Impl));

        static const uint8_t exTickerLoad[5] = {0xe8, 0x25, 0x3a, 0x05, 0x00};
        RegRelCall(0x49e3d6, exTickerLoad, 5, 5, reinterpret_cast<void*>(&LoadMenuFooterTicker_Impl));
    }
}
