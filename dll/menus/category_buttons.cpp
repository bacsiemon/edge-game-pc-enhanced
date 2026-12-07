#include "config/mod_state.h"
#include "hud/hud_layout.h"
#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using namespace edgemod;

constexpr uint32_t kVtblModeSel   = 0x58d578u;
constexpr uint32_t kVtblScoresSel = 0x58d20cu;

struct CatScrollState {
    const uint8_t* lastMenuPtr   = nullptr;
    float          targetY       = 0.0f;
    float          renderY       = 0.0f;
    float          maxScroll     = 0.0f;
    double         lastRenderSec = 0.0;
    bool           dragActive    = false;
    int            dragTrackY    = 0;
    int            dragTrackH    = 0;
    int            dragThumbH    = 0;
    int            dragGrabOffY  = 0;
    uint32_t       revision      = 0;
    ULONGLONG      clickSuppressUntil = 0;
};

struct CatScrollMetrics {
    bool  scrollable   = false;
    bool  hasScrollbar = false;
    int   viewTop      = 0;
    int   viewBot      = 0;
    int   viewH        = 0;
    int   contentH     = 0;
    float maxScroll    = 0.0f;
    int   cardX        = 0;
    int   cardW        = 0;
    int   cardH        = 62;
    int   gap          = 10;
    int   stride       = 72;
    int   continueY    = 0;
    int   lbY          = 0;
    int   lbH          = 44;
    int   turboTop     = 0;
    int   turboH       = 0x32;
    int   backTop      = 0;
    int   backH        = 0x32;
    int   sbX          = 0;
    int   sbY          = 0;
    int   sbW          = 17;
    int   sbH          = 0;
    int   thumbY       = 0;
    int   thumbH       = 0;
    float thumbYf      = 0.0f;
};

static CatScrollState       g_msScroll{};
static CatScrollState       g_ssScroll{};
static std::atomic<int32_t> g_catWheelAccum{0};
static void*                g_catSliderSprite = nullptr;

static double GetMonotonicSec() {
    static LARGE_INTEGER freq = []() {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return (freq.QuadPart > 0) ? (static_cast<double>(now.QuadPart) / static_cast<double>(freq.QuadPart)) : 0.0;
}

static void* GetCatSliderSprite() {
    if (g_catSliderSprite == nullptr) {
        EdgeString name{};
        std::memset(&name, 0, sizeof(name));
        std::memcpy(name.buf, "slider", 7);
        name.size = 6;
        name.cap  = 15;
        g_catSliderSprite = reinterpret_cast<void*(__cdecl*)(const void*)>(0x4a88c0)(&name);
    }
    return g_catSliderSprite;
}

static CatScrollState& GetCatScrollState(bool isScores) {
    return isScores ? g_ssScroll : g_msScroll;
}

static void ResetScrollState(CatScrollState& st, bool resetPos) {
    st.dragActive    = false;
    st.lastRenderSec = 0.0;
    if (resetPos) {
        st.targetY   = 0.0f;
        st.renderY   = 0.0f;
        st.maxScroll = 0.0f;
        ++st.revision;
    }
}

static void ComputeCatLayoutMetrics(
    bool isScores, int bx, int by, int panelH, int menuW, float scrollY, CatScrollMetrics* out
) {
    *out = CatScrollMetrics{};
    const int customCnt = GetCustomCategoryCount();
    const int catCnt    = 3 + customCnt;

    out->backH    = 0x32;
    out->backTop  = by + panelH - 0x3e;
    out->turboH   = 0x32;
    out->turboTop = out->backTop - out->turboH;
    out->cardX    = bx + 10;
    out->cardW    = menuW - 20;

    if (!isScores) {
        if (customCnt == 0) {
            const int topMin = by + 44;
            const int avail  = (std::max)(0, (out->turboTop - 8) - topMin);
            int cardH = 62;
            int gap   = 10;
            if (4 * cardH + 3 * gap > avail) {
                gap = (std::max)(4, (avail - 4 * cardH) / 3);
                if (4 * cardH + 3 * gap > avail) {
                    gap   = 4;
                    cardH = (std::max)(44, (avail - 3 * gap) / 4);
                }
            }
            const int totalH = 4 * cardH + 3 * gap;
            const int startY = (totalH <= avail && (by + 50 + totalH) <= (out->turboTop - 8))
                ? (by + 50)
                : (topMin + (std::max)(0, (avail - totalH) / 2));

            out->cardH     = cardH;
            out->gap       = gap;
            out->stride    = cardH + gap;
            out->continueY = startY;
            out->viewTop   = startY;
            out->viewBot   = startY + totalH;
            out->viewH     = (std::max)(0, out->viewBot - out->viewTop);
            out->contentH  = totalH;
            return;
        }

        // Custom categories present: scroll "continue" and all category cards together.
        const int cardCnt = 1 + catCnt;
        const int cardH   = 62;
        const int gap     = 10;
        const int stride  = cardH + gap;
        const int startY  = by + 50;
        const int viewTop = startY;
        const int viewBot = out->turboTop - 8;
        const int viewH   = (std::max)(0, viewBot - viewTop);
        const int contentH = cardCnt * cardH + (cardCnt - 1) * gap;

        out->cardH     = cardH;
        out->gap       = gap;
        out->stride    = stride;
        out->continueY = startY;
        out->viewTop   = viewTop;
        out->viewBot   = viewBot;
        out->viewH     = viewH;
        out->contentH  = contentH;

        if (contentH > viewH && viewH > 0) {
            out->scrollable   = true;
            out->hasScrollbar = true;
            out->maxScroll    = static_cast<float>(contentH - viewH);
            out->sbW          = 17;
            out->sbX          = bx + menuW - 10 - out->sbW;
            out->sbY          = viewTop;
            out->sbH          = viewH;
            out->cardW        = (std::max)(80, (out->sbX - 6) - out->cardX);
            out->thumbH       = (std::min)(30, out->sbH);
            float frac        = std::clamp(scrollY / out->maxScroll, 0.0f, 1.0f);
            out->thumbYf      = frac * static_cast<float>((std::max)(0, out->sbH - out->thumbH));
            out->thumbY       = out->sbY + static_cast<int>(std::lround(out->thumbYf));
        }
        return;
    }

    // ScoresSelect
    if (customCnt == 0) {
        const int topMin = by + 44;
        const int avail  = (std::max)(0, (out->turboTop - 8) - topMin);
        int cardH = 62;
        int gap   = 10;
        int lbGap = 12;
        int lbH   = 44;
        if (3 * cardH + 2 * gap + lbGap + lbH > avail) {
            gap   = 6;
            lbGap = 8;
            lbH   = 40;
            if (3 * cardH + 2 * gap + lbGap + lbH > avail) {
                gap   = 4;
                lbGap = 6;
                lbH   = 36;
                cardH = (std::max)(44, (avail - 2 * gap - lbGap - lbH) / 3);
            }
        }
        const int totalH = 3 * cardH + 2 * gap + lbGap + lbH;
        const int startY = (totalH <= avail && (by + 50 + totalH) <= (out->turboTop - 8))
            ? (by + 50)
            : (topMin + (std::max)(0, (avail - totalH) / 2));

        out->cardH    = cardH;
        out->gap      = gap;
        out->stride   = cardH + gap;
        out->lbH      = lbH;
        out->lbY      = startY + 3 * cardH + 2 * gap + lbGap;
        out->viewTop  = startY;
        out->viewBot  = startY + 3 * cardH + 2 * gap;
        out->viewH    = (std::max)(0, out->viewBot - out->viewTop);
        out->contentH = out->viewH;
        return;
    }

    // Custom categories present in ScoresSelect
    const int cardH    = 62;
    const int gap      = 10;
    const int stride   = cardH + gap;
    const int lbH      = 44;
    const int lbGap    = 12;
    const int startY   = by + 50;
    const int contentH = catCnt * cardH + (catCnt - 1) * gap;
    const int bottomLimit = (g_turboMode == 0) ? (out->turboTop - 4 - lbH - 8) : (out->turboTop - 8);
    const int viewH    = (std::max)(0, bottomLimit - startY);

    out->cardH    = cardH;
    out->gap      = gap;
    out->stride   = stride;
    out->lbH      = lbH;
    out->viewTop  = startY;
    out->viewBot  = bottomLimit;
    out->viewH    = viewH;
    out->contentH = contentH;

    if (contentH <= viewH) {
        out->lbY = startY + contentH + lbGap;
    } else {
        out->lbY          = out->turboTop - 4 - lbH;
        out->scrollable   = (viewH > 0);
        out->hasScrollbar = (viewH > 0);
        out->maxScroll    = static_cast<float>(contentH - viewH);
        out->sbW          = 17;
        out->sbX          = bx + menuW - 10 - out->sbW;
        out->sbY          = startY;
        out->sbH          = viewH;
        out->cardW        = (std::max)(80, (out->sbX - 6) - out->cardX);
        out->thumbH       = (std::min)(30, out->sbH);
        float frac        = std::clamp(scrollY / out->maxScroll, 0.0f, 1.0f);
        out->thumbYf      = frac * static_cast<float>((std::max)(0, out->sbH - out->thumbH));
        out->thumbY       = out->sbY + static_cast<int>(std::lround(out->thumbYf));
    }
}

static MenuRowRect GetLayoutRowRect(
    bool isScores, int row, int bx, int by, int panelH, int menuW,
    const CatScrollMetrics& m, float scrollY, bool applyScroll, bool* outIsScrollable
) {
    if (outIsScrollable != nullptr) *outIsScrollable = false;
    const int customCnt = GetCustomCategoryCount();
    const int catCnt    = 3 + customCnt;
    const int scrollOff = applyScroll ? static_cast<int>(std::lround(scrollY)) : 0;

    if (!isScores) {
        const int turboRow = 4 + customCnt;
        const int backRow  = 5 + customCnt;
        if (row == backRow)  return {bx + 2, m.backTop, menuW - 4, m.backH, false};
        if (row == turboRow) return {bx + 2, m.turboTop, menuW - 4, m.turboH, false};
        const int cardCnt = 1 + catCnt;
        int k = std::clamp(row, 0, cardCnt - 1);
        if (outIsScrollable != nullptr) *outIsScrollable = m.scrollable;
        return {m.cardX, m.viewTop + k * m.stride - scrollOff, m.cardW, m.cardH, true};
    }

    const int lbRow    = (g_turboMode == 0) ? (3 + customCnt) : -1;
    const int turboRow = (g_turboMode == 0) ? (4 + customCnt) : (3 + customCnt);
    const int backRow  = (g_turboMode == 0) ? (5 + customCnt) : (4 + customCnt);
    if (row == backRow)  return {bx + 2, m.backTop, menuW - 4, m.backH, false};
    if (row == turboRow) return {bx + 2, m.turboTop, menuW - 4, m.turboH, false};
    if (row == lbRow)    return {bx + 2, m.lbY, menuW - 4, m.lbH, false};

    int k = std::clamp(row, 0, catCnt - 1);
    if (outIsScrollable != nullptr) *outIsScrollable = m.scrollable;
    return {m.cardX, m.viewTop + k * m.stride - scrollOff, m.cardW, m.cardH, true};
}

static void AdvanceCatScrollRenderY(CatScrollState& st, float maxScroll) {
    double nowSec = GetMonotonicSec();
    float dt = (st.lastRenderSec > 0.0)
        ? std::clamp(static_cast<float>(nowSec - st.lastRenderSec), 0.0f, 0.05f)
        : 0.0f;
    st.lastRenderSec = nowSec;

    st.maxScroll = maxScroll;
    st.targetY   = std::clamp(st.targetY, 0.0f, maxScroll);
    st.renderY   = std::clamp(st.renderY, 0.0f, maxScroll);

    int prevPx = static_cast<int>(std::floor(st.renderY));
    if (std::fabs(st.targetY - st.renderY) <= 0.02f) {
        st.renderY = st.targetY;
    } else if (dt > 0.0f) {
        float rate  = st.dragActive ? 30.0f : 14.0f;
        float alpha = 1.0f - std::exp(-dt * rate);
        st.renderY += (st.targetY - st.renderY) * alpha;
        if (std::fabs(st.targetY - st.renderY) <= 0.02f) {
            st.renderY = st.targetY;
        }
    }
    if (static_cast<int>(std::floor(st.renderY)) != prevPx) {
        ++st.revision;
    }
}

static void EnsureCategoryRowVisible(bool isScores, int selRow, bool snapRender = false) {
    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
    int menuW  = *reinterpret_cast<const int32_t*>(0x589ddc);

    CatScrollState& st = GetCatScrollState(isScores);
    CatScrollMetrics m{};
    ComputeCatLayoutMetrics(isScores, basePt[0], basePt[1], panelH, menuW, st.targetY, &m);
    st.maxScroll = m.maxScroll;
    if (!m.scrollable || m.maxScroll <= 0.5f) {
        st.targetY = 0.0f;
        if (snapRender) {
            if (std::fabs(st.renderY) > 0.001f) {
                ++st.revision;
            }
            st.renderY = 0.0f;
        }
        return;
    }

    st.targetY = std::clamp(st.targetY, 0.0f, m.maxScroll);

    const int customCnt = GetCustomCategoryCount();
    int k = -1;
    if (!isScores) {
        if (selRow >= 0 && selRow <= 3 + customCnt) k = selRow;
    } else {
        if (selRow >= 0 && selRow <= 2 + customCnt) k = selRow;
    }
    if (k >= 0) {
        float rowTop = static_cast<float>(k * m.stride);
        float rowBot = rowTop + static_cast<float>(m.cardH);
        if (rowTop < st.targetY) {
            st.targetY = rowTop;
            ++st.revision;
        } else if (rowBot > st.targetY + static_cast<float>(m.viewH)) {
            st.targetY = rowBot - static_cast<float>(m.viewH);
            ++st.revision;
        }
        st.targetY = std::clamp(st.targetY, 0.0f, m.maxScroll);
    }

    if (snapRender) {
        if (std::fabs(st.renderY - st.targetY) > 0.001f) {
            ++st.revision;
        }
        st.renderY = st.targetY;
    }
}

static bool HandleCatScrollInput(bool isScores, uint8_t* menu, const CatScrollMetrics& m) {
    CatScrollState& st = GetCatScrollState(isScores);
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return false;

    if (!m.scrollable || !m.hasScrollbar) {
        st.dragActive = false;
        g_catWheelAccum.exchange(0, std::memory_order_acq_rel);
        return false;
    }

    int32_t wheelDelta = g_catWheelAccum.exchange(0, std::memory_order_acq_rel);
    if (wheelDelta != 0 && !st.dragActive) {
        float step = 48.0f * (static_cast<float>(wheelDelta) / 120.0f);
        float oldT = st.targetY;
        st.targetY = std::clamp(st.targetY - step, 0.0f, m.maxScroll);
        if (std::fabs(st.targetY - oldT) > 0.01f) {
            ++st.revision;
        }
    }

    bool mouseValid = (sm[0xa8] != 0);
    int mx = *reinterpret_cast<const int32_t*>(sm + 0xa0);
    int my = *reinterpret_cast<const int32_t*>(sm + 0xa4);
    bool isPress   = (sm[0xcb] != 0);
    bool isRelease = (sm[0xca] == 0 && sm[0xcc] != 0);
    bool isDown    = (sm[0] != 0 || sm[0xca] != 0);

    if (st.dragActive) {
        if (mouseValid) {
            float trackRange = static_cast<float>((std::max)(1, st.dragTrackH - st.dragThumbH));
            float frac = std::clamp(
                static_cast<float>(my - st.dragGrabOffY - st.dragTrackY) / trackRange,
                0.0f, 1.0f
            );
            st.targetY = frac * m.maxScroll;
            ++st.revision;
        }
        if (isRelease || !isDown) {
            st.dragActive = false;
            st.clickSuppressUntil = GetTickCount64() + 200;
        }
        sm[0xc5] = 0; // suppress activation while dragging scrollbar
        return true;
    }

    if (mouseValid &&
        mx >= m.sbX - 2 && mx <= m.sbX + m.sbW + 2 &&
        my >= m.viewTop && my < m.viewBot) {
        if (isPress) {
            st.dragActive  = true;
            st.dragTrackY  = m.sbY;
            st.dragTrackH  = m.sbH;
            st.dragThumbH  = m.thumbH;
            st.maxScroll   = m.maxScroll;
            if (my >= m.thumbY && my < m.thumbY + m.thumbH) {
                st.dragGrabOffY = my - m.thumbY;
            } else {
                st.dragGrabOffY = m.thumbH / 2;
                float trackRange = static_cast<float>((std::max)(1, st.dragTrackH - st.dragThumbH));
                float frac = std::clamp(
                    static_cast<float>(my - st.dragGrabOffY - st.dragTrackY) / trackRange,
                    0.0f, 1.0f
                );
                st.targetY = frac * m.maxScroll;
            }
            ++st.revision;
            sm[0xc5] = 0;
            return true;
        }
    }
    return false;
}

struct ScopedCatScissor {
    void* dev = nullptr;
    HRESULT(__stdcall* setRS)(void*, uint32_t, uint32_t) = nullptr;
    HRESULT(__stdcall* setScissor)(void*, const RECT*) = nullptr;
    bool hasOldScissor = false;
    RECT oldRect{};
    bool active = false;
    bool empty = false;

    ScopedCatScissor(int x, int y, int w, int h) {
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

        auto** vt  = *reinterpret_cast<void***>(dev);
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

    ~ScopedCatScissor() {
        if (!active || dev == nullptr) return;
        if (hasOldScissor) {
            setScissor(dev, &oldRect);
        } else {
            setRS(dev, 0xae, 0);
        }
    }
};

} // namespace

namespace edgemod {

int32_t __cdecl GetModeSelectRowCount() {
    return 6 + GetCustomCategoryCount();
}

int32_t __cdecl GetScoresSelectRowCount() {
    const int customCnt = GetCustomCategoryCount();
    return ((g_turboMode != 0) ? 5 : 6) + customCnt;
}

MenuRowRect __cdecl GetModeSelectRowRect(int row, int bx, int by, int panelH, int menuW) {
    CatScrollMetrics m{};
    ComputeCatLayoutMetrics(false, bx, by, panelH, menuW, g_msScroll.renderY, &m);
    return GetLayoutRowRect(false, row, bx, by, panelH, menuW, m, g_msScroll.renderY, true, nullptr);
}

MenuRowRect __cdecl GetScoresSelectRowRect(int row, int bx, int by, int panelH, int menuW) {
    CatScrollMetrics m{};
    ComputeCatLayoutMetrics(true, bx, by, panelH, menuW, g_ssScroll.renderY, &m);
    return GetLayoutRowRect(true, row, bx, by, panelH, menuW, m, g_ssScroll.renderY, true, nullptr);
}

bool __cdecl IsModeSelectRowVisible(const uint8_t* menu, int row) {
    if (menu == nullptr) return false;
    const int customCnt = GetCustomCategoryCount();
    if (row >= 1 && row <= 3 + customCnt && menu[0x14] == 0) return false;
    return row >= 0 && row < GetModeSelectRowCount();
}

void __cdecl OnCategoryButtonsMouseWheel(int32_t wheelDelta) {
    if (wheelDelta == 0) return;
    const uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if ((state == 3u || state == 0xbu) && GetCustomCategoryCount() > 0) {
        g_catWheelAccum.fetch_add(wheelDelta, std::memory_order_acq_rel);
    }
}

bool __cdecl IsCategoryButtonsScrollbarDragging(uint32_t vtbl) {
    if (vtbl == kVtblModeSel)   return g_msScroll.dragActive;
    if (vtbl == kVtblScoresSel) return g_ssScroll.dragActive;
    return false;
}

uint32_t __cdecl GetCategoryButtonsScrollRevision(uint32_t vtbl) {
    if (vtbl == kVtblModeSel)   return g_msScroll.revision;
    if (vtbl == kVtblScoresSel) return g_ssScroll.revision;
    return 0u;
}

void __cdecl ResetCategoryButtonsScroll(uint32_t vtbl) {
    if (vtbl == kVtblModeSel)   ResetScrollState(g_msScroll, true);
    if (vtbl == kVtblScoresSel) ResetScrollState(g_ssScroll, true);
}

int32_t __cdecl HitTestCategoryMenuSlot(const uint8_t* menu, uint32_t vtbl, int mx, int my) {
    if (menu == nullptr) return -1;
    const bool isScores = (vtbl == kVtblScoresSel);
    if (!isScores && vtbl != kVtblModeSel) return -1;

    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
    int menuW  = *reinterpret_cast<const int32_t*>(0x589ddc);

    if (mx < basePt[0] || mx >= basePt[0] + menuW) return -1;

    const CatScrollState& st = GetCatScrollState(isScores);
    CatScrollMetrics m{};
    ComputeCatLayoutMetrics(isScores, basePt[0], basePt[1], panelH, menuW, st.renderY, &m);

    if (m.hasScrollbar && mx >= m.sbX - 2 && mx <= m.sbX + m.sbW + 2 &&
        my >= m.viewTop && my < m.viewBot) {
        return -1;
    }

    const int count = isScores ? GetScoresSelectRowCount() : GetModeSelectRowCount();
    for (int i = 0; i < count; ++i) {
        if (!isScores && !IsModeSelectRowVisible(menu, i)) continue;
        bool isScrollableRow = false;
        MenuRowRect r = GetLayoutRowRect(isScores, i, basePt[0], basePt[1], panelH, menuW, m, st.renderY, true, &isScrollableRow);
        if (isScrollableRow) {
            if (my < m.viewTop || my >= m.viewBot) continue;
            if (m.hasScrollbar && mx >= m.sbX - 2) continue;
        }
        if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
            return i;
        }
    }
    return -1;
}

bool __cdecl DrawHoveredCategoryMenuBorder(const uint8_t* menu, uint32_t vtbl, int sel, int frame) {
    if (menu == nullptr || sel < 0) return false;
    const bool isScores = (vtbl == kVtblScoresSel);
    if (!isScores && vtbl != kVtblModeSel) return false;

    const int count = isScores ? GetScoresSelectRowCount() : GetModeSelectRowCount();
    if (sel >= count) return true;
    if (!isScores && !IsModeSelectRowVisible(menu, sel)) return true;

    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
    int menuW  = *reinterpret_cast<const int32_t*>(0x589ddc);

    const CatScrollState& st = GetCatScrollState(isScores);
    CatScrollMetrics m{};
    ComputeCatLayoutMetrics(isScores, basePt[0], basePt[1], panelH, menuW, st.renderY, &m);

    bool isScrollableRow = false;
    MenuRowRect r = GetLayoutRowRect(isScores, sel, basePt[0], basePt[1], panelH, menuW, m, st.renderY, !m.scrollable, &isScrollableRow);
    if (isScrollableRow && m.scrollable) {
        const int clipW = m.hasScrollbar ? (m.sbX - 2 - (basePt[0] + 2)) : (menuW - 4);
        ScopedCatScissor clip(basePt[0] + 2, m.viewTop - 2, clipW, m.viewH + 4);
        if (!clip.empty) {
            ScopedUiMatrixTranslate scrollMat(0.0f, st.renderY);
            Game_DrawRainbowRectBorder(frame, r.x, r.y, r.w, r.h, 2, 255);
        }
    } else {
        Game_DrawRainbowRectBorder(frame, r.x, r.y, r.w, r.h, 2, 255);
    }
    return true;
}

} // namespace edgemod

namespace {

using namespace edgemod;

static inline void DrawQuadRgb(int x, int y, int w, int h, uint32_t rgb) {
    if (w <= 0 || h <= 0) return;
    uint8_t rgba[4] = {
        static_cast<uint8_t>((rgb >> 16) & 0xffu),
        static_cast<uint8_t>((rgb >> 8) & 0xffu),
        static_cast<uint8_t>(rgb & 0xffu),
        0xffu
    };
    Game_DrawQuad(x, y, w, h, rgba);
}

static inline void SetTextRgb(uint32_t rgb) {
    uint8_t rgba[4] = {
        static_cast<uint8_t>((rgb >> 16) & 0xffu),
        static_cast<uint8_t>((rgb >> 8) & 0xffu),
        static_cast<uint8_t>(rgb & 0xffu),
        0xffu
    };
    std::memcpy(reinterpret_cast<void*>(0x5f4268), rgba, 4);
}

static inline const wchar_t* GetWStrPtr(const EdgeWString* ws) {
    if (ws == nullptr || ws->size == 0) return L"";
    const wchar_t* p = (ws->cap >= 8) ? ws->ptr : ws->buf;
    return (p != nullptr) ? p : L"";
}

struct CategoryProgress {
    int completed = 0;
    int sOrBetter = 0;
    int sPlus     = 0;
    int total     = 0;
};

static CategoryProgress QueryCategoryProgress(int levelType) {
    CategoryProgress out{};
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return out;

    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    static uint32_t s_cacheState = 0xffffffffu;
    static uint8_t  s_cacheTurbo = 0xffu;
    static std::vector<CategoryProgress> s_cacheVals;
    static std::vector<uint8_t>          s_cacheHas;

    // Progress cannot change while staying inside ModeSelect (3) or ScoresSelect (0xb) with same turbo mode.
    bool cacheable = (state == 3u || state == 0xbu) && levelType >= 0 && levelType < 256;
    if (!cacheable || state != s_cacheState || g_turboMode != s_cacheTurbo) {
        s_cacheState = cacheable ? state : 0xffffffffu;
        s_cacheTurbo = g_turboMode;
        s_cacheHas.clear();
    }
    if (cacheable && static_cast<size_t>(levelType) < s_cacheHas.size() && s_cacheHas[levelType] != 0u) {
        return s_cacheVals[levelType];
    }

    using GetCountFn    = int(__thiscall*)(void*, int);
    using GetInfoFn     = uint8_t*(__thiscall*)(void*, int, int);
    using GetSaveInfoFn = uint8_t*(__thiscall*)(void*, int32_t);
    auto getCount    = reinterpret_cast<GetCountFn>(0x4a4550);
    auto getInfo     = reinterpret_cast<GetInfoFn>(0x4a4620);
    auto getSaveInfo = reinterpret_cast<GetSaveInfoFn>(0x4920e0);

    out.total = (std::max)(0, getCount(sm + 0x24c, levelType));
    for (int i = 0; i < out.total; ++i) {
        const uint8_t* lvlInfo = getInfo(sm + 0x24c, levelType, i);
        if (lvlInfo == nullptr) continue;
        int32_t levelId = *reinterpret_cast<const int32_t*>(lvlInfo + 0x3c);
        const uint8_t* saveInfo = getSaveInfo(sm + 0x298, levelId);
        if (saveInfo != nullptr && saveInfo[0] != 0) {
            ++out.completed;
            int32_t rank = *reinterpret_cast<const int32_t*>(saveInfo + 0x0c);
            if (rank >= 4) ++out.sOrBetter;
            if (rank >= 5) ++out.sPlus;
        }
    }
    if (cacheable) {
        size_t need = static_cast<size_t>(levelType) + 1u;
        if (s_cacheHas.size() < need) {
            s_cacheHas.resize(need, 0u);
            s_cacheVals.resize(need);
        }
        s_cacheVals[levelType] = out;
        s_cacheHas[levelType] = 1u;
    }
    return out;
}

static void BuildContinueSubtitle(wchar_t* outBuf, size_t cap) {
    if (outBuf == nullptr || cap == 0) return;
    outBuf[0] = L'\0';

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;

    using GetCountFn   = int(__thiscall*)(void*, int);
    using GetInfoFn    = uint8_t*(__thiscall*)(void*, int, int);
    using GetLastIdxFn = int(__thiscall*)(void*, int);
    auto getCount   = reinterpret_cast<GetCountFn>(0x4a4550);
    auto getInfo    = reinterpret_cast<GetInfoFn>(0x4a4620);
    auto getLastIdx = reinterpret_cast<GetLastIdxFn>(0x492060);

    int mode  = GetEffectiveLastPlayedType();
    int count = getCount(sm + 0x24c, mode);
    if (count <= 0) {
        mode  = 0;
        count = getCount(sm + 0x24c, 0);
    }
    int idx = (count > 0) ? std::clamp(getLastIdx(sm + 0x298, mode), 0, count - 1) : 0;

    static const wchar_t* const kModeNames[3] = {L"normal", L"extended", L"bonus"};
    const wchar_t* modeLabel = (mode >= 3 && IsCustomLevelType(mode))
        ? GetCustomCategoryShortNameW(mode)
        : kModeNames[std::clamp(mode, 0, 2)];

    const int32_t dispNum = GetDisplayLevelNumber(mode, idx);
    const uint8_t* lvlInfo = (count > 0) ? getInfo(sm + 0x24c, mode, idx) : nullptr;
    if (lvlInfo != nullptr) {
        const EdgeWString* nameWs = reinterpret_cast<const EdgeWString*>(lvlInfo + 0x40);
        const wchar_t* lvlName = GetWStrPtr(nameWs);
        if (lvlName[0] != L'\0') {
            std::swprintf(outBuf, cap, L"%ls %02d: %ls", modeLabel, dispNum, lvlName);
            return;
        }
    }
    std::swprintf(outBuf, cap, L"%ls %02d", modeLabel, dispNum);
}

static void DrawCategoryProgressBar(
    int x, int y, int w, int h, const CategoryProgress& prog, int frame, int fadePct, int cardIdx
) {
    if (w < 6 || h < 6) return;

    auto rgbToOpaqueRgba = [](uint32_t rgb) -> uint32_t {
        return ((rgb & 0xff0000u) >> 16)
             | (rgb & 0x00ff00u)
             | ((rgb & 0x0000ffu) << 16)
             | 0xff000000u;
    };

    static std::vector<HudQuad2D> s_barQuads;
    s_barQuads.clear();
    s_barQuads.push_back({
        static_cast<float>(x), static_cast<float>(y),
        static_cast<float>(w), static_cast<float>(h),
        rgbToOpaqueRgba(Game_ColorLerp(0xFFFFFFu, 0x3B3B3Bu, fadePct))
    });

    const int innerX = x + 1;
    const int innerY = y + 1;
    const int innerW = w - 2;
    const int innerH = h - 2;

    uint8_t* mstack = GetMatrixStack();
    auto flushBarQuads = [&]() {
        if (s_barQuads.empty()) return;
        if (mstack != nullptr) {
            reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
        }
        DrawBatchedHudQuads2D(s_barQuads.data(), s_barQuads.size());
        s_barQuads.clear();
    };

    if (prog.total <= 0) {
        flushBarQuads();
        return;
    }

    auto calcFillW = [&](int cnt) -> int {
        if (cnt <= 0) return 0;
        if (cnt >= prog.total) return innerW;
        return std::clamp((innerW * cnt + prog.total / 2) / prog.total, 2, innerW);
    };

    const int wComp  = calcFillW(prog.completed);
    const int wS     = (std::min)(wComp, calcFillW(prog.sOrBetter));
    const int wSPlus = (std::min)(wS, calcFillW(prog.sPlus));

    if (wComp > wS) {
        for (int dx = wS; dx < wComp; dx += 2) {
            int sw  = (std::min)(2, wComp - dx);
            int pct = (wComp > 1) ? ((dx * 100) / (wComp - 1)) : 100;
            uint32_t base = Game_ColorLerp(0xAAAAAAu, 0xFFFFFFu, pct);
            s_barQuads.push_back({
                static_cast<float>(innerX + dx), static_cast<float>(innerY),
                static_cast<float>(sw), static_cast<float>(innerH),
                rgbToOpaqueRgba(Game_ColorLerp(0xFFFFFFu, base, fadePct))
            });
        }
    }

    if (wS > wSPlus) {
        const uint32_t* kPal = reinterpret_cast<const uint32_t*>(0x589bb8);
        const float tFrame = static_cast<float>(frame) + std::clamp(g_uiAlpha, 0.0f, 1.0f);
        for (int dx = wSPlus; dx < wS; dx += 2) {
            int sw = (std::min)(2, wS - dx);
            float pos = std::fmod(
                tFrame * 0.22f + (static_cast<float>(dx) / static_cast<float>(innerW)) * 13.0f,
                13.0f
            );
            if (pos < 0.0f) pos += 13.0f;
            int i0 = static_cast<int>(pos) % 13;
            int i1 = (i0 + 1) % 13;
            int fracPct = std::clamp(static_cast<int>((pos - std::floor(pos)) * 100.0f), 0, 100);
            uint32_t base = Game_ColorLerp(kPal[i0], kPal[i1], fracPct);
            s_barQuads.push_back({
                static_cast<float>(innerX + dx), static_cast<float>(innerY),
                static_cast<float>(sw), static_cast<float>(innerH),
                rgbToOpaqueRgba(Game_ColorLerp(0xFFFFFFu, base, fadePct))
            });
        }
    }

    if (wSPlus > 0 && fadePct > 0 && fadePct < 100) {
        s_barQuads.push_back({
            static_cast<float>(innerX), static_cast<float>(innerY),
            static_cast<float>(wSPlus), static_cast<float>(innerH),
            0xffffffffu
        });
    }

    flushBarQuads();

    if (wSPlus > 0 && fadePct > 0) {
        uint8_t* renderer = GetRenderer();
        uint8_t* sm       = GetScreenMgr();
        uint8_t* hGrp     = (sm != nullptr) ? *reinterpret_cast<uint8_t**>(sm + 0x58) : nullptr;
        int16_t  cnt      = (hGrp != nullptr) ? *reinterpret_cast<const int16_t*>(hGrp + 8) : 0;
        uint8_t** hSprites = (hGrp != nullptr) ? *reinterpret_cast<uint8_t***>(hGrp + 0x20) : nullptr;
        int alpha = std::clamp((fadePct * 255) / 100, 0, 255);
        if (renderer != nullptr && hSprites != nullptr && cnt > 0 && alpha > 0) {
            int32_t savedSrc = *reinterpret_cast<const int32_t*>(renderer + 0x18);
            int32_t savedDst = *reinterpret_cast<const int32_t*>(renderer + 0x1c);
            Game_SetBlend(renderer, 0);
            const uint32_t ucnt = static_cast<uint32_t>(cnt);
            uint32_t idx = static_cast<uint32_t>(frame) + static_cast<uint32_t>(cardIdx);
            DrawSmoothRainbowSprite(hSprites, ucnt, idx, wSPlus, innerH, innerX, innerY, alpha);
            Game_SetD3DBlend(renderer, savedSrc, savedDst);
        }
    }

    if (wSPlus > 0 && wS > wSPlus) {
        DrawQuadRgb(innerX + wSPlus, innerY, 1, innerH, 0xFFFFFFu);
    }
    if (wS > 0 && wComp > wS) {
        DrawQuadRgb(innerX + wS, innerY, 1, innerH, 0xFFFFFFu);
    }
}

static int ComputeUniformCounterReserveW() {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return 42;

    using GetCountFn = int(__thiscall*)(void*, int);
    auto getCount = reinterpret_cast<GetCountFn>(0x4a4550);
    const int totalTypes = 3 + GetCustomCategoryCount();
    int maxTotal = 0;
    for (int type = 0; type < totalTypes; ++type) {
        maxTotal = (std::max)(maxTotal, getCount(sm + 0x24c, type));
    }

    int digits = 2;
    for (int t = maxTotal; t >= 100 && digits < 6; t /= 10) {
        ++digits;
    }

    wchar_t buf[20]{};
    int pos = 0;
    for (int i = 0; i < digits; ++i) buf[pos++] = L'8';
    buf[pos++] = L'/';
    for (int i = 0; i < digits; ++i) buf[pos++] = L'8';
    buf[pos] = L'\0';

    EdgeWString ws{};
    ws.set_literal(buf, static_cast<uint32_t>(pos));
    const int measured = MeasureTextWidth(&ws, 0x1000, 0);
    return (std::max)(42, measured + 8);
}

static void DrawCatScrollbar(const CatScrollMetrics& m, int fadePct) {
    if (!m.hasScrollbar || m.sbH <= 0 || fadePct <= 0) return;

    int clampedFade = std::clamp(fadePct, 0, 100);
    uint32_t barRgb = (clampedFade >= 100) ? 0x7d7d7du : Game_ColorLerp(0xffffffu, 0x7d7d7du, clampedFade);
    DrawQuadRgb(m.sbX + 4, m.sbY, 9, m.sbH, barRgb);
    if (m.thumbH <= 0) return;

    int thumbBaseY = m.sbY + static_cast<int>(std::floor(m.thumbYf));
    float thumbSubY = m.thumbYf - std::floor(m.thumbYf);

    ScopedUiMatrixTranslate handleMat(0.0f, -thumbSubY);
    DrawQuadRgb(m.sbX, thumbBaseY, m.sbW, m.thumbH, barRgb);

    int spriteAlpha = (clampedFade * 255) / 100;
    void* spr = GetCatSliderSprite();
    void* renderer = GetRenderer();
    if (spr != nullptr && renderer != nullptr && spriteAlpha > 0) {
        Game_SetBlend(renderer, 0);
        reinterpret_cast<void(__thiscall*)(void*, int, int, int, int)>(0x4a7bb0)(
            spr, m.sbX, thumbBaseY, spriteAlpha, 0x14
        );
        Game_SetBlend(renderer, 3);
    }
}

static void DrawCategoryCard(
    const MenuRowRect& r, const EdgeWString* titleWs, int levelType,
    bool isSelected, bool isExitConfirm, int frame, int fadePct,
    uint32_t selBorderRgb, uint32_t selFillRgb, int cardIdx,
    bool solidHeader, int counterReserveW
) {
    const int fullInnerH = r.h - 4;
    const int titleOffY  = (fullInnerH * 30) / 100;
    const int bottomOffY = (fullInnerH * 70) / 100;

    const int innerCardX = r.x + 2;
    const int innerCardY = r.y + 2;
    const int innerCardW = r.w - 4;

    const int hdrFade = solidHeader ? 100 : fadePct;

    const uint32_t borderRgb = (isExitConfirm && isSelected && !solidHeader)
        ? selBorderRgb
        : Game_ColorLerp(0xFFFFFFu, 0x7D7D7Du, hdrFade);
    DrawQuadRgb(r.x, r.y, r.w, r.h, borderRgb);

    if (fullInnerH > 0) {
        uint32_t bodyBase = 0xFFFFFFu;
        if (isSelected) {
            if (isExitConfirm) {
                bodyBase = (selFillRgb == 0x808080u) ? 0x808080u : GetSmoothSlowMenuRainbow(frame);
            } else if (!IsMenuRenderForceWhite()) {
                uint32_t rb = ApplyMenuSlotRainbowStyle(GetSmoothSlowMenuRainbow(frame));
                if (rb != 0xFFFFFFu) {
                    bodyBase = rb;
                }
            }
        }
        const uint32_t cardBgRgb = Game_ColorLerp(0xFFFFFFu, bodyBase, fadePct);
        DrawQuadRgb(innerCardX, innerCardY, innerCardW, fullInnerH, cardBgRgb);
    }

    SetTextRgb(Game_ColorLerp(0xFFFFFFu, 0x000000u, hdrFade));
    DrawTextAutoFit(titleWs, innerCardX + 12, innerCardY + titleOffY, 0x1800, 0x1800, 0, 0, 0x06, innerCardW - 24);

    if (fadePct > 0 && fullInnerH >= bottomOffY + 6) {
        const int bottomCenterY = innerCardY + bottomOffY;
        if (levelType >= 0) {
            const CategoryProgress prog = QueryCategoryProgress(levelType);
            const int barX = innerCardX + 12;
            const int barH = (fullInnerH >= 48) ? 10 : 8;
            const int barY = bottomCenterY - barH / 2;
            const int barW = (std::max)(80, innerCardW - 24 - counterReserveW);

            DrawCategoryProgressBar(barX, barY, barW, barH, prog, frame, fadePct, cardIdx);

            wchar_t cntBuf[32]{};
            std::swprintf(cntBuf, 32, L"%d/%d", prog.completed, prog.total);
            EdgeWString cntWs{};
            cntWs.set_literal(cntBuf, static_cast<uint32_t>(std::wcslen(cntBuf)));
            SetTextRgb(Game_ColorLerp(0xFFFFFFu, 0x3B3B3Bu, fadePct));
            Game_DrawText(&cntWs, innerCardX + innerCardW - 12, bottomCenterY - 2, 0x1000, 0x1000, 0, 0, 0x0a);
        } else {
            wchar_t subBuf[160]{};
            BuildContinueSubtitle(subBuf, 160);
            EdgeWString subWs{};
            subWs.set_literal(subBuf, static_cast<uint32_t>(std::wcslen(subBuf)));
            SetTextRgb(Game_ColorLerp(0xFFFFFFu, 0x3B3B3Bu, fadePct));
            DrawTextAutoFit(&subWs, innerCardX + 12, bottomCenterY, 0x1800, 0x1800, 0, 0, 0x06, innerCardW - 24);
        }
    }
}

static void DrawRowHighlightBox(
    const MenuRowRect& r, int y, uint32_t selBorderRgb, uint32_t selFillRgb
) {
    if (selBorderRgb != selFillRgb) {
        DrawQuadRgb(r.x, y - 2, r.w, r.h + 4, selBorderRgb);
        DrawQuadRgb(r.x + 2, y, r.w - 4, r.h, selFillRgb);
    } else {
        DrawQuadRgb(r.x, y, r.w, r.h, selFillRgb);
    }
}

static void DrawMorphingCardHeader(
    const MenuRowRect& r, const EdgeWString* titleWs, int bx, int by, int menuW,
    float t, uint32_t selBorderRgb, uint32_t selFillRgb, uint32_t selTextRgb
) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (r.isCard) {
        const int titleOffY  = ((r.h - 4) * 30) / 100;
        const int startX     = bx - 4;
        const int startY     = by - 2;
        const int startW     = menuW + 8;
        const int startH     = 0x26;
        const int endH       = r.h;

        auto lerpI = [&](int a, int b) -> int {
            return static_cast<int>(std::lrint(static_cast<float>(a) + static_cast<float>(b - a) * t));
        };

        const int drawX = lerpI(startX, r.x);
        const int drawY = lerpI(startY, r.y);
        const int drawW = lerpI(startW, r.w);
        const int drawH = lerpI(startH, endH);
        const int tPct  = std::clamp(static_cast<int>(std::lrint(t * 100.0f)), 0, 100);

        const uint32_t borderRgb = Game_ColorLerp(0x808080u, 0x7D7D7Du, tPct);
        const uint32_t fillRgb   = 0xFFFFFFu;
        const uint32_t textRgb   = Game_ColorLerp(0x808080u, 0x000000u, tPct);

        DrawQuadRgb(drawX, drawY, drawW, drawH, borderRgb);
        DrawQuadRgb(drawX + 2, drawY + 2, drawW - 4, drawH - 4, fillRgb);

        const int textX     = lerpI(bx + kMenuTextLeftPad, r.x + 14);
        const int textY     = lerpI(startY + startH / 2, r.y + 2 + titleOffY);
        const int textScale = lerpI(0x2000, 0x1800);
        const int textMaxW  = lerpI(menuW - 2 * kMenuTextLeftPad, r.w - 28);
        SetTextRgb(textRgb);
        DrawTextAutoFit(titleWs, textX, textY, textScale, textScale, 0, 0, 0x06, textMaxW);
    } else {
        const int drawY = static_cast<int>(std::lrint(
            static_cast<float>(by + 2) + static_cast<float>(r.y - (by + 2)) * t
        ));
        DrawRowHighlightBox(r, drawY, selBorderRgb, selFillRgb);
        SetTextRgb(selTextRgb);
        DrawTextAutoFit(titleWs, bx + kMenuTextLeftPad, drawY + (r.h - 18) / 2, 0x2000, 0x2000, 1, 0, 0x04, menuW - 2 * kMenuTextLeftPad);
    }
}

static void DrawStandardRow(
    const MenuRowRect& r, const EdgeWString* titleWs, int bx, bool isSelected,
    uint32_t selBorderRgb, uint32_t selFillRgb, uint32_t selTextRgb, uint32_t normalTextRgb
) {
    if (isSelected) {
        DrawRowHighlightBox(r, r.y, selBorderRgb, selFillRgb);
        SetTextRgb(selTextRgb);
    } else {
        SetTextRgb(normalTextRgb);
    }
    DrawTextAutoFit(titleWs, bx + kMenuTextLeftPad, r.y + (r.h - 18) / 2, 0x2000, 0x2000, 1, 0, 0x04, kMenuWideW - 2 * kMenuTextLeftPad);
}

static void DrawTurboToggleRow(
    const MenuRowRect& r, int bx, int menuW, bool isSelected,
    uint32_t selBorderRgb, uint32_t selFillRgb, uint32_t selTextRgb, uint32_t normalTextRgb
) {
    if (isSelected) {
        DrawRowHighlightBox(r, r.y, selBorderRgb, selFillRgb);
    }

    const int rightBound = bx + menuW - kMenuTextLeftPad;
    const int labelX     = bx + kMenuTextLeftPad;
    const int valX       = bx + 0xf0;
    const int rDy        = (0x2a - r.h) / 2;
    const int lblTextY   = r.y + 0xc - rDy;
    const int valTextY   = r.y + 0x7 - rDy;
    const int indY       = r.y + (std::max)(0x16, 0x20 - rDy);

    const uint32_t fgRgb  = isSelected ? selTextRgb : normalTextRgb;
    const uint32_t bgRgb  = isSelected ? selFillRgb : 0xffffffu;
    const uint32_t dimRgb = Game_ColorLerp(bgRgb, fgRgb, 28);

    SetTextRgb(fgRgb);
    EDGE_STATIC_WSTR(kTurboLabel, "turbo mode");
    DrawTextAutoFit(&kTurboLabel, labelX, lblTextY, 0x2000, 0x2000, 1, 0, 0x14, (valX - kOptColGap) - labelX);

    DrawOptColSeparator(valX, r.y, r.h, bgRgb, fgRgb, isSelected);

    EdgeWString valWs{};
    valWs.clear_sso();
    Game_GetLocalizedWString(&valWs, (g_turboMode != 0) ? 0xb : 0xc);
    DrawTextAutoFit(&valWs, valX, valTextY, 0x2000, 0x2000, 1, 0, 0x14, rightBound - valX);
    valWs.free_if_heap();

    constexpr int kToggleW = 22;
    constexpr int kKnobW   = 11;
    DrawQuadRgb(valX, indY - 1, kToggleW, 5, dimRgb);
    DrawQuadRgb(valX + (g_turboMode ? (kToggleW - kKnobW) : 0), indY - 1, kKnobW, 5, fgRgb);
}

static bool FillModeSelectTitle(const uint8_t* sm, int row, EdgeWString* outWs) {
    const int customCnt = GetCustomCategoryCount();
    if (row == 0) {
        int strId = 7; // "new game"
        if (sm != nullptr) {
            auto hasAny = reinterpret_cast<uint8_t(__thiscall*)(void*, int)>(0x494450);
            if (hasAny(const_cast<uint8_t*>(sm) + 0x2e8, 0) != 0 ||
                hasAny(const_cast<uint8_t*>(sm) + 0x2e8, 1) != 0 ||
                hasAny(const_cast<uint8_t*>(sm) + 0x2e8, 2) != 0) {
                strId = 2; // "continue"
            } else {
                for (int c = 0; c < customCnt; ++c) {
                    if (hasAny(const_cast<uint8_t*>(sm) + 0x2e8, 3 + c) != 0) {
                        strId = 2;
                        break;
                    }
                }
            }
        }
        Game_GetLocalizedWString(outWs, strId);
        return true;
    }
    if (row == 1) { Game_GetLocalizedWString(outWs, 1); return true; }
    if (row == 2) { Game_GetLocalizedWString(outWs, 0x3f); return true; }
    if (row == 3) { Game_GetLocalizedWString(outWs, 0x2c); return true; }
    if (row >= 4 && row < 4 + customCnt) {
        const wchar_t* nameW = GetCustomCategoryNameW(3 + (row - 4));
        outWs->set_literal(nameW, static_cast<uint32_t>(std::wcslen(nameW)));
        return false;
    }
    Game_GetLocalizedWString(outWs, 0); // "back"
    return true;
}

static bool FillScoresSelectTitle(int row, EdgeWString* outWs) {
    const int customCnt = GetCustomCategoryCount();
    const int lbRow     = (g_turboMode == 0) ? (3 + customCnt) : -1;
    const int backRow   = (g_turboMode == 0) ? (5 + customCnt) : (4 + customCnt);

    if (row == 0) { Game_GetLocalizedWString(outWs, 0x3b); return true; }
    if (row == 1) { Game_GetLocalizedWString(outWs, 0x46); return true; }
    if (row == 2) { Game_GetLocalizedWString(outWs, 0x37); return true; }
    if (row >= 3 && row < 3 + customCnt) {
        const wchar_t* nameW = GetCustomCategoryNameW(3 + (row - 3));
        outWs->set_literal(nameW, static_cast<uint32_t>(std::wcslen(nameW)));
        return false;
    }
    if (row == lbRow)   { Game_GetLocalizedWString(outWs, 0x3a); return true; }
    if (row == backRow) { Game_GetLocalizedWString(outWs, 0); return true; }
    Game_GetLocalizedWString(outWs, 0);
    return true;
}

static void __cdecl RenderModeSelectRows_Impl(
    const uint8_t* menu, int frame, int bx, int by,
    uint32_t selBorderRgb, uint32_t selFillRgb, uint32_t selTextRgb, uint32_t normalTextRgb
) {
    if (menu == nullptr) return;
    const int32_t sel    = *reinterpret_cast<const int32_t*>(menu + 0x10);
    const int32_t panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
    const int32_t menuW  = *reinterpret_cast<const int32_t*>(0x589ddc);

    uint8_t* sm = GetScreenMgr();
    const int32_t prevScreen  = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x54) : 2;
    const int32_t enterFrames = *reinterpret_cast<const int32_t*>(menu + 0x4);
    const int32_t exitTimer   = *reinterpret_cast<const int32_t*>(menu + 0x8);
    const int32_t exitDest    = *reinterpret_cast<const int32_t*>(menu + 0xc);

    CatScrollState& st = g_msScroll;
    CatScrollMetrics m{};
    ComputeCatLayoutMetrics(false, bx, by, panelH, menuW, st.renderY, &m);
    AdvanceCatScrollRenderY(st, m.maxScroll);
    ComputeCatLayoutMetrics(false, bx, by, panelH, menuW, st.renderY, &m);

    float sm4 = 8.0f, sm8 = -1.0f;
    GetSmoothSubmenuCounters(menu, &sm4, &sm8);

    const bool isEnterChild  = (enterFrames < 8 && prevScreen != 2);
    const bool isExitChild   = (enterFrames >= 8 && exitTimer >= 0 && exitDest != 2);
    const bool isExitConfirm = isExitChild;

    const int customCnt = GetCustomCategoryCount();
    const int rowCount  = GetModeSelectRowCount();
    const int turboRow  = 4 + customCnt;

    if (isEnterChild && sm4 < 4.0f) {
        if (sel >= 0 && sel < rowCount && sel != turboRow && IsModeSelectRowVisible(menu, sel)) {
            MenuRowRect r = GetLayoutRowRect(false, sel, bx, by, panelH, menuW, m, st.renderY, true, nullptr);
            EdgeWString ws{};
            ws.clear_sso();
            const bool freeWs = FillModeSelectTitle(sm, sel, &ws);
            DrawMorphingCardHeader(r, &ws, bx, by, menuW, sm4 / 4.0f, selBorderRgb, selFillRgb, selTextRgb);
            if (freeWs) ws.free_if_heap();
        }
        return;
    }

    if (isExitChild && sm8 <= 4.0f) {
        if (sel >= 0 && sel < rowCount && sel != turboRow && IsModeSelectRowVisible(menu, sel)) {
            MenuRowRect r = GetLayoutRowRect(false, sel, bx, by, panelH, menuW, m, st.renderY, true, nullptr);
            EdgeWString ws{};
            ws.clear_sso();
            const bool freeWs = FillModeSelectTitle(sm, sel, &ws);
            DrawMorphingCardHeader(r, &ws, bx, by, menuW, sm8 / 4.0f, selBorderRgb, selFillRgb, selTextRgb);
            if (freeWs) ws.free_if_heap();
        }
        return;
    }

    int32_t fadePct = GetSmoothSubmenuFadePct(menu, 1);
    bool morphActive = false;
    if (isEnterChild) {
        fadePct = std::clamp(static_cast<int32_t>(std::lrint((sm4 - 4.0f) * 25.0f)), 0, 100);
        morphActive = true;
    } else if (isExitChild) {
        fadePct = std::clamp(static_cast<int32_t>(std::lrint((sm8 - 4.0f) * 25.0f)), 0, 100);
        morphActive = true;
    }

    const int counterReserveW = ComputeUniformCounterReserveW();

    auto drawRow = [&](int i, bool applyScroll) {
        if (!IsModeSelectRowVisible(menu, i)) return;
        MenuRowRect r = GetLayoutRowRect(false, i, bx, by, panelH, menuW, m, st.renderY, applyScroll, nullptr);
        const bool isSel = (sel == i);
        if (i == turboRow) {
            DrawTurboToggleRow(r, bx, menuW, isSel, selBorderRgb, selFillRgb, selTextRgb, normalTextRgb);
            return;
        }
        int levelType = -1;
        if (i >= 1 && i <= 3) levelType = i - 1;
        else if (i >= 4 && i < 4 + customCnt) levelType = 3 + (i - 4);

        EdgeWString ws{};
        ws.clear_sso();
        const bool freeWs = FillModeSelectTitle(sm, i, &ws);
        if (r.isCard) {
            const bool solidHdr = (morphActive && isSel);
            DrawCategoryCard(
                r, &ws, levelType,
                isSel, isExitConfirm, frame, fadePct, selBorderRgb, selFillRgb, i,
                solidHdr, counterReserveW
            );
        } else {
            DrawStandardRow(r, &ws, bx, isSel, selBorderRgb, selFillRgb, selTextRgb, normalTextRgb);
        }
        if (freeWs) ws.free_if_heap();
    };

    if (!m.scrollable || menu[0x14] == 0) {
        for (int i = 0; i < rowCount; ++i) {
            drawRow(i, false);
        }
    } else {
        const int clipW = m.hasScrollbar ? (m.sbX - 2 - (bx + 2)) : (menuW - 4);
        {
            ScopedCatScissor clip(bx + 2, m.viewTop, clipW, m.viewH);
            if (!clip.empty) {
                ScopedUiMatrixTranslate scrollMat(0.0f, st.renderY);
                for (int i = 0; i <= 3 + customCnt; ++i) {
                    MenuRowRect unscrolled = GetLayoutRowRect(false, i, bx, by, panelH, menuW, m, st.renderY, false, nullptr);
                    float visTop = static_cast<float>(unscrolled.y) - st.renderY;
                    float visBot = visTop + static_cast<float>(unscrolled.h);
                    if (visBot <= static_cast<float>(m.viewTop) || visTop >= static_cast<float>(m.viewBot)) {
                        continue;
                    }
                    drawRow(i, false);
                }
            }
        }
        if (m.hasScrollbar) {
            DrawCatScrollbar(m, fadePct);
        }
        drawRow(turboRow, false);
        drawRow(rowCount - 1, false);
    }
}

static void __cdecl RenderScoresSelectRows_Impl(
    const uint8_t* menu, int frame, int bx, int by,
    uint32_t selBorderRgb, uint32_t selFillRgb, uint32_t selTextRgb, uint32_t normalTextRgb
) {
    if (menu == nullptr) return;
    const int32_t sel    = *reinterpret_cast<const int32_t*>(menu + 0x10);
    const int32_t panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
    const int32_t menuW  = *reinterpret_cast<const int32_t*>(0x589ddc);

    uint8_t* sm = GetScreenMgr();
    const int32_t prevScreen  = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x54) : 2;
    const int32_t enterFrames = *reinterpret_cast<const int32_t*>(menu + 0x4);
    const int32_t exitTimer   = *reinterpret_cast<const int32_t*>(menu + 0x8);
    const int32_t exitDest    = *reinterpret_cast<const int32_t*>(menu + 0xc);

    CatScrollState& st = g_ssScroll;
    CatScrollMetrics m{};
    ComputeCatLayoutMetrics(true, bx, by, panelH, menuW, st.renderY, &m);
    AdvanceCatScrollRenderY(st, m.maxScroll);
    ComputeCatLayoutMetrics(true, bx, by, panelH, menuW, st.renderY, &m);

    float sm4 = 8.0f, sm8 = -1.0f;
    GetSmoothSubmenuCounters(menu, &sm4, &sm8);

    const bool isEnterChild  = (enterFrames < 8 && prevScreen != 2);
    const bool isExitChild   = (enterFrames >= 8 && exitTimer >= 0 && exitDest != 2);
    const bool isExitConfirm = isExitChild;

    const int customCnt = GetCustomCategoryCount();
    const int rowCount  = GetScoresSelectRowCount();
    const int turboRow  = (g_turboMode != 0) ? (3 + customCnt) : (4 + customCnt);

    if (isEnterChild && sm4 < 4.0f) {
        if (sel >= 0 && sel < rowCount && sel != turboRow) {
            MenuRowRect r = GetLayoutRowRect(true, sel, bx, by, panelH, menuW, m, st.renderY, true, nullptr);
            EdgeWString ws{};
            ws.clear_sso();
            const bool freeWs = FillScoresSelectTitle(sel, &ws);
            DrawMorphingCardHeader(r, &ws, bx, by, menuW, sm4 / 4.0f, selBorderRgb, selFillRgb, selTextRgb);
            if (freeWs) ws.free_if_heap();
        }
        return;
    }

    if (isExitChild && sm8 <= 4.0f) {
        if (sel >= 0 && sel < rowCount && sel != turboRow) {
            MenuRowRect r = GetLayoutRowRect(true, sel, bx, by, panelH, menuW, m, st.renderY, true, nullptr);
            EdgeWString ws{};
            ws.clear_sso();
            const bool freeWs = FillScoresSelectTitle(sel, &ws);
            DrawMorphingCardHeader(r, &ws, bx, by, menuW, sm8 / 4.0f, selBorderRgb, selFillRgb, selTextRgb);
            if (freeWs) ws.free_if_heap();
        }
        return;
    }

    const int32_t fadeMode = (enterFrames >= 8 && exitTimer >= 0 && exitDest == 0x10) ? 4 : 1;
    int32_t fadePct = GetSmoothSubmenuFadePct(menu, fadeMode);
    bool morphActive = false;
    if (isEnterChild) {
        fadePct = std::clamp(static_cast<int32_t>(std::lrint((sm4 - 4.0f) * 25.0f)), 0, 100);
        morphActive = true;
    } else if (isExitChild && exitDest != 0x10) {
        fadePct = std::clamp(static_cast<int32_t>(std::lrint((sm8 - 4.0f) * 25.0f)), 0, 100);
        morphActive = true;
    }

    const int counterReserveW = ComputeUniformCounterReserveW();

    auto drawRow = [&](int i, bool applyScroll) {
        MenuRowRect r = GetLayoutRowRect(true, i, bx, by, panelH, menuW, m, st.renderY, applyScroll, nullptr);
        const bool isSel = (sel == i);
        if (i == turboRow) {
            DrawTurboToggleRow(r, bx, menuW, isSel, selBorderRgb, selFillRgb, selTextRgb, normalTextRgb);
            return;
        }
        const int levelType = (i >= 0 && i < 3 + customCnt) ? i : -1;
        EdgeWString ws{};
        ws.clear_sso();
        const bool freeWs = FillScoresSelectTitle(i, &ws);
        if (r.isCard) {
            const bool solidHdr = (morphActive && isSel);
            DrawCategoryCard(
                r, &ws, levelType,
                isSel, isExitConfirm, frame, fadePct, selBorderRgb, selFillRgb, i,
                solidHdr, counterReserveW
            );
        } else {
            DrawStandardRow(r, &ws, bx, isSel, selBorderRgb, selFillRgb, selTextRgb, normalTextRgb);
        }
        if (freeWs) ws.free_if_heap();
    };

    if (!m.scrollable) {
        for (int i = 0; i < rowCount; ++i) {
            drawRow(i, false);
        }
    } else {
        const int clipW = m.hasScrollbar ? (m.sbX - 2 - (bx + 2)) : (menuW - 4);
        {
            ScopedCatScissor clip(bx + 2, m.viewTop, clipW, m.viewH);
            if (!clip.empty) {
                ScopedUiMatrixTranslate scrollMat(0.0f, st.renderY);
                for (int i = 0; i < 3 + customCnt; ++i) {
                    MenuRowRect unscrolled = GetLayoutRowRect(true, i, bx, by, panelH, menuW, m, st.renderY, false, nullptr);
                    float visTop = static_cast<float>(unscrolled.y) - st.renderY;
                    float visBot = visTop + static_cast<float>(unscrolled.h);
                    if (visBot <= static_cast<float>(m.viewTop) || visTop >= static_cast<float>(m.viewBot)) {
                        continue;
                    }
                    drawRow(i, false);
                }
            }
        }
        if (m.hasScrollbar) {
            DrawCatScrollbar(m, fadePct);
        }
        for (int i = 3 + customCnt; i < rowCount; ++i) {
            drawRow(i, false);
        }
    }
}

static bool IsCatClickSuppressed(const CatScrollState& st) {
    if (st.dragActive) return true;
    const uint8_t* sm = GetScreenMgr();
    if (sm != nullptr && sm[0xcb] != 0) return false; // a fresh press always re-enables clicks
    return GetTickCount64() < st.clickSuppressUntil;
}

static int32_t __cdecl HitTestModeSelect_Impl(uint8_t* menu, const int32_t* pt) {
    if (menu == nullptr || pt == nullptr) return -1;
    if (IsCatClickSuppressed(g_msScroll)) return -1;
    int32_t hit = HitTestCategoryMenuSlot(menu, kVtblModeSel, pt[0], pt[1]);
    if (hit >= 0) {
        int32_t& curSel = *reinterpret_cast<int32_t*>(menu + 0x10);
        if (curSel != hit) {
            uint8_t* sm = GetScreenMgr();
            if (sm != nullptr) Game_PlaySfx(sm, 2);
            curSel = hit;
        }
    }
    return hit;
}

static int32_t __cdecl HitTestScoresSelect_Impl(uint8_t* menu, const int32_t* pt) {
    if (menu == nullptr || pt == nullptr) return -1;
    if (IsCatClickSuppressed(g_ssScroll)) return -1;
    int32_t hit = HitTestCategoryMenuSlot(menu, kVtblScoresSel, pt[0], pt[1]);
    if (hit >= 0) {
        int32_t& curSel = *reinterpret_cast<int32_t*>(menu + 0x10);
        if (curSel != hit) {
            uint8_t* sm = GetScreenMgr();
            if (sm != nullptr) Game_PlaySfx(sm, 2);
            curSel = hit;
        }
    }
    return hit;
}

static void __cdecl ToggleTurboModeInMenu(uint8_t* menu, int isScoresSelect) {
    g_turboMode = (g_turboMode != 0) ? 0 : 1;
    if (isScoresSelect != 0 && menu != nullptr) {
        const int customCnt = GetCustomCategoryCount();
        *reinterpret_cast<int32_t*>(menu + 0x10) = ((g_turboMode != 0) ? 3 : 4) + customCnt;
    }
    EnsureTurboScoresLoaded();
    SaveModSettingsPublic();
    if (uint8_t* sm = GetScreenMgr()) {
        Game_PlaySfx(sm, 2);
    }
}

static void __cdecl ModeSelectActivate_Impl(uint8_t* menu) {
    if (menu == nullptr) return;
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;

    const int32_t sel       = *reinterpret_cast<const int32_t*>(menu + 0x10);
    const int     customCnt = GetCustomCategoryCount();
    const int     turboRow  = 4 + customCnt;
    const int     backRow   = 5 + customCnt;

    auto setSubmenuDest = [&](int destState) {
        reinterpret_cast<void(__thiscall*)(void*, int)>(0x495f10)(menu, destState);
    };
    auto startLevel = [&](int levelType, int levelIdx) {
        reinterpret_cast<void(__thiscall*)(void*, int, int)>(0x4824a0)(sm, levelType, levelIdx);
    };

    if (menu[0x14] == 0) {
        if (sel == 0) {
            Game_PlaySfx(sm, 1);
            startLevel(0, 0);
            setSubmenuDest(0x10);
            return;
        }
    } else {
        if (sel == 0) {
            Game_PlaySfx(sm, 1);
            int mode = GetEffectiveLastPlayedType();
            int cnt  = reinterpret_cast<int(__thiscall*)(void*, int)>(0x4a4550)(sm + 0x24c, mode);
            if (cnt <= 0) {
                mode = 0;
            }
            int idx = reinterpret_cast<int(__thiscall*)(void*, int)>(0x492060)(sm + 0x298, mode);
            startLevel(mode, idx);
            setSubmenuDest(0x10);
            return;
        }
        if (sel == 1) {
            Game_PlaySfx(sm, 0xc);
            setSubmenuDest(4);
            return;
        }
        if (sel == 2) {
            Game_PlaySfx(sm, 0xc);
            setSubmenuDest(6);
            return;
        }
        if (sel == 3) {
            Game_PlaySfx(sm, 0xc);
            SetPendingCustomLevelSelectType(2);
            setSubmenuDest(5);
            return;
        }
        if (sel >= 4 && sel < 4 + customCnt) {
            Game_PlaySfx(sm, 0xc);
            SetPendingCustomLevelSelectType(3 + (sel - 4));
            setSubmenuDest(5);
            return;
        }
    }

    if (sel == turboRow) {
        ToggleTurboModeInMenu(menu, 0);
        return;
    }
    if (sel == backRow) {
        Game_PlaySfx(sm, 0xb);
        setSubmenuDest(2);
    }
}

static void __cdecl ModeSelectOnEnterPost_Impl(uint8_t* menu) {
    if (menu == nullptr) return;
    uint8_t* sm = GetScreenMgr();
    const int32_t prevScr = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x54) : 2;
    int32_t sel = 0;
    if (prevScr == 4) {
        sel = 1;
    } else if (prevScr == 6) {
        sel = 2;
    } else if (prevScr == 5) {
        int32_t pending = GetPendingCustomLevelSelectType();
        sel = (pending >= 3 && IsCustomLevelType(pending)) ? (4 + (pending - 3)) : 3;
    } else if (prevScr == 7) {
        sel = 3;
    } else if (prevScr == 8) {
        sel = 4;
    }

    const int customCnt = GetCustomCategoryCount();
    const int count     = GetModeSelectRowCount();
    if (menu[0x14] == 0 && sel >= 1 && sel <= 3 + customCnt) {
        sel = 0;
    }
    if (sel < 0 || sel >= count) {
        sel = 0;
    }
    *reinterpret_cast<int32_t*>(menu + 0x10) = sel;

    g_msScroll.lastMenuPtr = menu;
    ResetScrollState(g_msScroll, prevScr == 2);
    EnsureCategoryRowVisible(false, sel, true);
}

static void __cdecl ScoresSelectOnEnterPost_Impl(uint8_t* menu) {
    if (menu == nullptr) return;
    uint8_t* sm = GetScreenMgr();
    const int32_t prevScr = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x54) : 2;
    int32_t sel = 0;
    if (prevScr == 0xc) {
        sel = 0;
    } else if (prevScr == 0xe) {
        sel = 1;
    } else if (prevScr == 0xd) {
        int32_t pending = GetPendingCustomScoresType();
        sel = (pending >= 3 && IsCustomLevelType(pending)) ? (3 + (pending - 3)) : 2;
    }

    const int count = GetScoresSelectRowCount();
    if (sel < 0 || sel >= count) {
        sel = 0;
    }
    *reinterpret_cast<int32_t*>(menu + 0x10) = sel;

    g_ssScroll.lastMenuPtr = menu;
    ResetScrollState(g_ssScroll, prevScr == 2);
    EnsureCategoryRowVisible(true, sel, true);
}

static void __cdecl ModeSelectUpdate_Impl(uint8_t* menu, float dt) {
    if (menu == nullptr) return;
    int32_t& enterFrames = *reinterpret_cast<int32_t*>(menu + 4);
    int32_t& exitTimer   = *reinterpret_cast<int32_t*>(menu + 8);
    int32_t& sel         = *reinterpret_cast<int32_t*>(menu + 0x10);
    const int customCnt  = GetCustomCategoryCount();
    const int count      = GetModeSelectRowCount();
    const int turboRow   = 4 + customCnt;
    if (sel < 0 || sel >= count) sel = 0;

    uint8_t* sm = GetScreenMgr();
    if (g_msScroll.lastMenuPtr != menu || enterFrames == 0) {
        const int32_t prevScr = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x54) : 2;
        g_msScroll.lastMenuPtr = menu;
        ResetScrollState(g_msScroll, prevScr == 2);
        EnsureCategoryRowVisible(false, sel, true);
    }

    if (enterFrames >= 8 && exitTimer < 0 && sm != nullptr) {
        int basePt[2] = {0, 0};
        reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
        int panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
        int menuW  = *reinterpret_cast<const int32_t*>(0x589ddc);
        CatScrollMetrics m{};
        ComputeCatLayoutMetrics(false, basePt[0], basePt[1], panelH, menuW, g_msScroll.renderY, &m);
        bool scrollbarCaptured = HandleCatScrollInput(false, menu, m);

        if (!scrollbarCaptured) {
            if (sm[0xad] != 0) {
                Game_PlaySfx(sm, 2);
                do {
                    sel = (sel > 0) ? (sel - 1) : (count - 1);
                } while (sel >= 1 && sel <= 3 + customCnt && menu[0x14] == 0);
                EnsureCategoryRowVisible(false, sel);
            } else if (sm[0xb0] != 0) {
                Game_PlaySfx(sm, 2);
                do {
                    sel = (sel + 1 < count) ? (sel + 1) : 0;
                } while (sel >= 1 && sel <= 3 + customCnt && menu[0x14] == 0);
                EnsureCategoryRowVisible(false, sel);
            } else if ((sm[0xb3] != 0 || sm[0xb6] != 0) && sel == turboRow) {
                ToggleTurboModeInMenu(menu, 0);
            } else if (sm[0xc8] != 0) {
                reinterpret_cast<void(__thiscall*)(void*)>(0x4b8ab0)(menu);
            } else if (sm[0xc5] != 0) {
                ModeSelectActivate_Impl(menu);
            }
        }
    } else {
        g_catWheelAccum.exchange(0, std::memory_order_acq_rel);
        g_msScroll.dragActive = false;
    }

    if (enterFrames < 8) {
        ++enterFrames;
    }
    reinterpret_cast<void(__thiscall*)(void*, float)>(0x495e70)(menu, dt);
}

static void __cdecl ScoresSelectUpdate_Impl(uint8_t* menu, float dt) {
    if (menu == nullptr) return;
    int32_t& enterFrames = *reinterpret_cast<int32_t*>(menu + 4);
    int32_t& exitTimer   = *reinterpret_cast<int32_t*>(menu + 8);
    int32_t& sel         = *reinterpret_cast<int32_t*>(menu + 0x10);
    const int customCnt  = GetCustomCategoryCount();
    const int count      = GetScoresSelectRowCount();
    const int turboRow   = ((g_turboMode != 0) ? 3 : 4) + customCnt;
    if (sel < 0 || sel >= count) sel = count - 1;

    uint8_t* sm = GetScreenMgr();
    if (g_ssScroll.lastMenuPtr != menu || enterFrames == 0) {
        const int32_t prevScr = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x54) : 2;
        g_ssScroll.lastMenuPtr = menu;
        ResetScrollState(g_ssScroll, prevScr == 2);
        EnsureCategoryRowVisible(true, sel, true);
    }

    if (enterFrames >= 8 && exitTimer < 0 && sm != nullptr) {
        int basePt[2] = {0, 0};
        reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
        int panelH = reinterpret_cast<int32_t(__cdecl*)()>(0x496060)();
        int menuW  = *reinterpret_cast<const int32_t*>(0x589ddc);
        CatScrollMetrics m{};
        ComputeCatLayoutMetrics(true, basePt[0], basePt[1], panelH, menuW, g_ssScroll.renderY, &m);
        bool scrollbarCaptured = HandleCatScrollInput(true, menu, m);

        if (!scrollbarCaptured) {
            if (sm[0xad] != 0) {
                Game_PlaySfx(sm, 2);
                sel = (sel > 0) ? (sel - 1) : (count - 1);
                EnsureCategoryRowVisible(true, sel);
            } else if (sm[0xb0] != 0) {
                Game_PlaySfx(sm, 2);
                sel = (sel + 1 < count) ? (sel + 1) : 0;
                EnsureCategoryRowVisible(true, sel);
            } else if ((sm[0xb3] != 0 || sm[0xb6] != 0) && sel == turboRow) {
                ToggleTurboModeInMenu(menu, 1);
            } else if (sm[0xc8] != 0) {
                reinterpret_cast<void(__thiscall*)(void*)>(0x4b1a10)(menu);
            } else if (sm[0xc5] != 0) {
                reinterpret_cast<void(__thiscall*)(void*)>(0x4b23d0)(menu);
            }
        }
    } else {
        g_catWheelAccum.exchange(0, std::memory_order_acq_rel);
        g_ssScroll.dragActive = false;
    }

    if (enterFrames < 8) {
        ++enterFrames;
    }
    reinterpret_cast<void(__thiscall*)(void*, float)>(0x495e70)(menu, dt);
}

static int32_t __cdecl ScoresSelectActivate_Impl(uint8_t* menu) {
    if (menu == nullptr) return -1;
    const int32_t sel       = *reinterpret_cast<const int32_t*>(menu + 0x10);
    const int     customCnt = GetCustomCategoryCount();

    // Vanilla jump table 0x4b2498: 0 -> 0xc (normal), 1 -> 0xe (extended), 2 -> 0xd (bonus), 3 -> URL, 4 -> back (2)
    if (sel == 0 || sel == 1) {
        return sel;
    }
    if (sel == 2) {
        SetPendingCustomScoresType(2);
        return 2;
    }
    if (sel >= 3 && sel < 3 + customCnt) {
        SetPendingCustomScoresType(3 + (sel - 3));
        return 2; // route through state 0xd (Bonus ScoresMenu slot)
    }

    if (g_turboMode == 0) {
        if (sel == 3 + customCnt) return 3; // leaderboards URL
        if (sel == 4 + customCnt) {
            ToggleTurboModeInMenu(menu, 1);
            return -1;
        }
        if (sel == 5 + customCnt) return 4; // back -> MainMenu (2)
    } else {
        if (sel == 3 + customCnt) {
            ToggleTurboModeInMenu(menu, 1);
            return -1;
        }
        if (sel == 4 + customCnt) return 4; // back -> MainMenu (2)
    }
    return -1;
}

static EdgeWString* __cdecl GetLocalizedOrTurbo_Impl(EdgeWString* out, int32_t strId) {
    if (g_turboMode != 0 && out != nullptr) {
        out->set_literal(L"turbo", 5);
        return out;
    }
    Game_GetLocalizedWString(out, strId);
    return out;
}

static void __declspec(naked) hk_modeSelectHitTest() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call HitTestModeSelect_Impl
        add esp, 8
        ret 4
    }
}

static void __declspec(naked) hk_scoresSelectHitTest() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call HitTestScoresSelect_Impl
        add esp, 8
        ret 4
    }
}

static void __declspec(naked) hk_modeSelectRenderRows() {
    __asm {
        push DWORD PTR [ebp - 0x6c] // normalTextRgb
        push DWORD PTR [ebp - 0x60] // selTextRgb
        push DWORD PTR [ebp - 0x58] // selFillRgb
        push ebx                    // selBorderRgb
        push DWORD PTR [ebp - 0x50] // by
        push DWORD PTR [ebp - 0x54] // bx
        push DWORD PTR [ebp - 0x68] // frame
        push DWORD PTR [ebp - 0x74] // menu
        call RenderModeSelectRows_Impl
        add esp, 32
        mov edi, DWORD PTR [ebp - 0x74]
        mov eax, 0x4b963d
        jmp eax
    }
}

static void __declspec(naked) hk_scoresSelectRenderRows() {
    __asm {
        push DWORD PTR [ebp - 0x70] // normalTextRgb
        push DWORD PTR [ebp - 0x50] // selTextRgb
        push DWORD PTR [ebp - 0x48] // selFillRgb
        push ebx                    // selBorderRgb
        push DWORD PTR [ebp - 0x5c] // by
        push DWORD PTR [ebp - 0x60] // bx
        push DWORD PTR [ebp - 0x74] // frame
        push DWORD PTR [ebp - 0x6c] // menu
        call RenderScoresSelectRows_Impl
        add esp, 32
        mov eax, 0x4b237e
        jmp eax
    }
}

static void __declspec(naked) hk_modeSelectUpdate() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call ModeSelectUpdate_Impl
        add esp, 8
        ret 4
    }
}

static void __declspec(naked) hk_modeSelectActivate() {
    __asm {
        push ecx
        call ModeSelectActivate_Impl
        add esp, 4
        ret
    }
}

static void __declspec(naked) hk_scoresSelectUpdate() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call ScoresSelectUpdate_Impl
        add esp, 8
        ret 4
    }
}

static void __declspec(naked) hk_scoresSelectActivate() {
    __asm {
        push esi
        call ScoresSelectActivate_Impl
        add esp, 4
        cmp eax, 4
        ja ss_act_done
        mov ecx, 0x4b23ef
        jmp ecx
    ss_act_done:
        mov ecx, 0x4b2486
        jmp ecx
    }
}

static void __declspec(naked) hk_modeSelectOnEnterSel() {
    __asm {
        push esi
        call ModeSelectOnEnterPost_Impl
        add esp, 4
        pop esi
        ret
    }
}

static void __declspec(naked) hk_scoresSelectOnEnterSel() {
    __asm {
        push esi
        call ScoresSelectOnEnterPost_Impl
        add esp, 4
        pop esi
        ret
    }
}

} // namespace

void RegisterCategoryButtons() {
    using namespace edgemod;

    // 1. ModeSelect::hitTest (0x4b8b60)
    static const uint8_t exMsHit[8] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x53, 0x56};
    RegRelJmp(0x4b8b60, exMsHit, 8, 8, &hk_modeSelectHitTest, 0x90);

    // 2. ScoresSelect::hitTest (0x4b1970)
    static const uint8_t exSsHit[8] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x53, 0x56};
    RegRelJmp(0x4b1970, exSsHit, 8, 8, &hk_scoresSelectHitTest, 0x90);

    // 3. ModeSelect::render rows (0x4b93f6..0x4b963d)
    static const uint8_t exMsRen[10] = {0x8b, 0x7d, 0x8c, 0x83, 0x7f, 0x10, 0x05, 0x75, 0x0a, 0xe8};
    RegRelJmp(0x4b93f6, exMsRen, 10, 5, &hk_modeSelectRenderRows, 0x90, 0x4b963d);

    // 4. ScoresSelect::render rows (0x4b2166..0x4b237e)
    static const uint8_t exSsRen[10] = {0x8b, 0x55, 0x94, 0x8b, 0x72, 0x10, 0x83, 0xfe, 0x04, 0x75};
    RegRelJmp(0x4b2166, exSsRen, 10, 5, &hk_scoresSelectRenderRows, 0x90, 0x4b237e);

    // 5. ModeSelect::update (0x4b8d30) & full ModeSelect::activate (0x4b8c10) for custom categories + turbo mode + smooth scroll
    static const uint8_t exMsUpd[8] = {0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1, 0x83, 0x7e};
    RegRelJmp(0x4b8d30, exMsUpd, 8, 8, &hk_modeSelectUpdate, 0x90);

    static const uint8_t exMsActFull[7] = {0x56, 0x8b, 0xf1, 0x80, 0x7e, 0x14, 0x00};
    RegRelJmp(0x4b8c10, exMsActFull, sizeof(exMsActFull), sizeof(exMsActFull), &hk_modeSelectActivate, 0x90);

    // 6. ScoresSelect::update (0x4b24b0) & activate switch (0x4b23e3) for custom categories + turbo mode + leaderboards hiding
    static const uint8_t exSsUpd[8] = {0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1, 0x83, 0x7e};
    RegRelJmp(0x4b24b0, exSsUpd, 8, 8, &hk_scoresSelectUpdate, 0x90);

    static const uint8_t exSsAct[8] = {0x8b, 0x46, 0x10, 0x83, 0xf8, 0x04, 0x0f, 0x87};
    RegRelJmp(0x4b23e3, exSsAct, 8, 5, &hk_scoresSelectActivate, 0x90, 0x4b23ef);

    // 6b. ModeSelect::onEnter (0x4b8a5e) & ScoresSelect::onEnter (0x4b1938) selection + scroll snap
    static const uint8_t exMsEnterSel[8] = {0xa1, 0x80, 0x90, 0x5f, 0x00, 0x8b, 0x40, 0x54};
    RegRelJmp(0x4b8a5e, exMsEnterSel, sizeof(exMsEnterSel), sizeof(exMsEnterSel), &hk_modeSelectOnEnterSel, 0x90);

    static const uint8_t exSsEnterSel[8] = {0xa1, 0x80, 0x90, 0x5f, 0x00, 0x8b, 0x40, 0x54};
    RegRelJmp(0x4b1938, exSsEnterSel, sizeof(exSsEnterSel), sizeof(exSsEnterSel), &hk_scoresSelectOnEnterSel, 0x90);

    // 7. Replace "level" label calls with "turbo" while g_turboMode != 0 (Debrief, Pause, ScoresMenu, LevelSelect)
    static const uint8_t exDebLbl[5] = {0xe8, 0xc3, 0x61, 0xff, 0xff};
    RegRelCall(0x4a9ba8, exDebLbl, 5, 5, &GetLocalizedOrTurbo_Impl);

    static const uint8_t exPauLbl[5] = {0xe8, 0x95, 0x1a, 0xff, 0xff};
    RegRelCall(0x4ae2d6, exPauLbl, 5, 5, &GetLocalizedOrTurbo_Impl);

    static const uint8_t exScoLblF[5] = {0xe8, 0x2a, 0xfd, 0xfe, 0xff};
    RegRelCall(0x4b0041, exScoLblF, 5, 5, &GetLocalizedOrTurbo_Impl);

    static const uint8_t exScoLblB[5] = {0xe8, 0x76, 0xf1, 0xfe, 0xff};
    RegRelCall(0x4b0bf5, exScoLblB, 5, 5, &GetLocalizedOrTurbo_Impl);

    static const uint8_t exLsLblU[5] = {0xe8, 0x28, 0x8e, 0xfe, 0xff};
    RegRelCall(0x4b6f43, exLsLblU, 5, 5, &GetLocalizedOrTurbo_Impl);

    static const uint8_t exLsLblC[5] = {0xe8, 0x40, 0x8c, 0xfe, 0xff};
    RegRelCall(0x4b712b, exLsLblC, 5, 5, &GetLocalizedOrTurbo_Impl);
}
