#include "menus/options/options_internal.h"
#include "hud/hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

void ComputeOptScrollMetrics(
    bool inPause, int cat, int nRows, int paneLeft, int topOriginY, int menuW, float scrollY, OptScrollMetrics* out
) {
    if (out == nullptr) return;
    *out = OptScrollMetrics{};
    if (!IsOptCategoryScrollable(cat) || nRows < 2) return;

    out->scrollable = true;
    out->nRows = nRows;
    out->nScrollRows = nRows - 1;
    out->backIdx = nRows - 1;

    if (!inPause) {
        int virtH = reinterpret_cast<int(__cdecl*)()>(0x496060)();
        out->rowH = 0x26;
        out->stride = 0x2a;
        out->slotPad = 2;
        out->listTop = topOriginY + 0x56;
        out->backH = kMainOptRowH;
        out->backTop = topOriginY + (std::max)(0x56 + out->stride, virtH - 0x3b);
        out->listBottom = (std::max)(out->listTop + out->stride, out->backTop - 6);
        out->viewH = out->listBottom - out->listTop;
        out->contentH = out->nScrollRows * out->stride;
        out->maxScroll = static_cast<float>((std::max)(0, out->contentH - out->viewH));
        out->hasScrollbar = (out->maxScroll > 0.5f);
        out->sbW = 18;
        out->sbX = paneLeft + menuW - 22;
        out->sbY = out->listTop;
        out->sbH = out->viewH;
        out->rightBound = out->hasScrollbar ? (out->sbX - 6) : (paneLeft + menuW - kMenuTextLeftPad);
    } else {
        uint8_t* sm = GetScreenMgr();
        int scrH = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x28) : 720;
        out->rowH = kPauseOptRowH;
        out->stride = kPauseOptRowH;
        out->slotPad = 0;
        out->listTop = topOriginY + 0x75;
        out->backH = kPauseOptRowH;
        int maxBottom = scrH - 8;
        int availH = (std::max)(2 * kPauseOptRowH, maxBottom - out->listTop);
        int maxVisScroll = (std::max)(kPauseOptRowH, availH - out->backH);
        out->contentH = out->nScrollRows * out->stride;
        out->viewH = (std::min)(out->contentH, maxVisScroll);
        out->listBottom = out->listTop + out->viewH;
        out->backTop = out->listBottom;
        out->maxScroll = static_cast<float>((std::max)(0, out->contentH - out->viewH));
        out->hasScrollbar = (out->maxScroll > 0.5f);
        out->sbW = 18;
        out->sbX = paneLeft + kMenuWideW - 22;
        out->sbY = out->listTop;
        out->sbH = out->viewH;
        out->rightBound = out->hasScrollbar ? (out->sbX - 6) : (paneLeft + kMenuWideW - kMenuTextLeftPad);
    }

    if (out->hasScrollbar && out->contentH > 0) {
        out->thumbH = (std::min)(30, out->sbH);
        float frac = std::clamp(scrollY / out->maxScroll, 0.0f, 1.0f);
        out->thumbYf = frac * static_cast<float>((std::max)(0, out->sbH - out->thumbH));
        out->thumbY = out->sbY + static_cast<int>(std::lround(out->thumbYf));
    }
}

void EnsureOptRowVisible(bool inPause, int cat, int selRow) {
    if (!IsOptCategoryScrollable(cat)) return;
    int nRows = GetOptRowCount(cat, inPause);
    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int menuW = *reinterpret_cast<const int*>(0x589ddc);
    int topOriginY = inPause ? (basePt[1] + GetPauseContentShiftY()) : basePt[1];
    OptScrollState& st = GetOptScrollState(inPause);
    OptScrollMetrics m{};
    ComputeOptScrollMetrics(inPause, cat, nRows, basePt[0], topOriginY, menuW, st.targetY, &m);
    if (!m.scrollable || m.maxScroll <= 0.5f || selRow < 0 || selRow >= m.nScrollRows) return;

    float rowTop = static_cast<float>(selRow * m.stride);
    float rowBot = rowTop + static_cast<float>(m.stride);
    if (rowTop < st.targetY) {
        st.targetY = rowTop;
    } else if (rowBot > st.targetY + static_cast<float>(m.viewH)) {
        st.targetY = rowBot - static_cast<float>(m.viewH);
    }
    st.targetY = std::clamp(st.targetY, 0.0f, m.maxScroll);
}

void AdvanceOptScrollRenderY(OptScrollState& st, float maxScroll) {
    double nowSec = GetMarqueeTimeSec();
    float dt = (st.lastRenderSec > 0.0)
        ? std::clamp(static_cast<float>(nowSec - st.lastRenderSec), 0.0f, 0.05f)
        : 0.0f;
    st.lastRenderSec = nowSec;

    st.maxScroll = maxScroll;
    st.targetY = std::clamp(st.targetY, 0.0f, maxScroll);
    st.renderY = std::clamp(st.renderY, 0.0f, maxScroll);

    int prevPx = static_cast<int>(std::floor(st.renderY));
    if (std::fabs(st.targetY - st.renderY) <= 0.02f) {
        st.renderY = st.targetY;
    } else if (dt > 0.0f) {
        float rate = st.dragActive ? 30.0f : 14.0f;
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

struct EdgeStdString24 {
    char buf[16];
    uint32_t size;
    uint32_t cap;
};

static void* g_optSliderSprite = nullptr;

static void* GetOptSliderSprite() {
    if (g_optSliderSprite == nullptr) {
        EdgeStdString24 name{};
        std::memcpy(name.buf, "slider", 7);
        name.size = 6;
        name.cap = 15;
        g_optSliderSprite = reinterpret_cast<void*(__cdecl*)(const void*)>(0x4a88c0)(&name);
    }
    return g_optSliderSprite;
}

void DrawOptScrollbar(const OptScrollMetrics& m, int fadePct) {
    if (!m.hasScrollbar || m.sbH <= 0) return;

    int clampedFade = std::clamp(fadePct, 0, 100);
    uint32_t barRgb = (clampedFade >= 100) ? 0x7d7d7du : Game_ColorLerp(0xffffffu, 0x7d7d7du, clampedFade);
    uint32_t barCol = RgbToRgbaOpaque(barRgb);

    Game_DrawQuad(m.sbX + 4, m.sbY, 9, m.sbH, &barCol);
    if (m.thumbH <= 0) return;

    int thumbBaseY = m.sbY + static_cast<int>(std::floor(m.thumbYf));
    float thumbSubY = m.thumbYf - std::floor(m.thumbYf);

    ScopedUiMatrixTranslate handleMat(0.0f, -thumbSubY);
    Game_DrawQuad(m.sbX, thumbBaseY, m.sbW, m.thumbH, &barCol);

    int spriteAlpha = (clampedFade * 255) / 100;
    void* spr = GetOptSliderSprite();
    void* renderer = *reinterpret_cast<void**>(0x5f8770);
    if (spr != nullptr && renderer != nullptr && spriteAlpha > 0) {
        Game_SetBlend(renderer, 0);
        reinterpret_cast<void(__thiscall*)(void*, int, int, int, int)>(0x4a7bb0)(
            spr, m.sbX, thumbBaseY, spriteAlpha, 0x14
        );
        Game_SetBlend(renderer, 3);
    }
}

void DrawOptColSeparator(
    int valX, int rowTopY, int rowH, uint32_t bgRgb, uint32_t fgRgb, bool selected
) {
    if (rowH <= 8) return;
    int topPad = (std::min)(6, rowH / 5);
    int botPad = (std::min)(5, rowH / 6);
    int sepH = (std::max)(8, rowH - topPad - botPad);
    uint32_t sepRgba = RgbToRgbaOpaque(LerpRgb(bgRgb, fgRgb, selected ? 0.30f : 0.20f));
    Game_DrawQuad(valX - kOptSepOffsetX, rowTopY + topPad, 1, sepH, &sepRgba);
}

void DrawOptRowControlIndicator(
    OptItem item, int trackX, int rightBound, int trackY,
    uint32_t activeRgba, uint32_t dimRgba, uint32_t defMarkRgba
) {
    OptCtrlKind kind = GetOptCtrlKind(item);
    int trackW = rightBound - trackX;
    if (trackW <= 8) return;

    HudQuad2D quads[32]{};
    size_t qn = 0;
    auto pushQ = [&](int x, int y, int w, int h, uint32_t rgba) {
        if (qn < 32 && w > 0 && h > 0) {
            quads[qn++] = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), rgba};
        }
    };

    if (kind == CTRL_SLIDER) {
        pushQ(trackX, trackY, trackW, 2, dimRgba);
        float norm = std::clamp(GetSliderNormalized(item), 0.0f, 1.0f);
        float defNorm = std::clamp(GetSliderDefaultNormalized(item), 0.0f, 1.0f);
        int fillPos = std::clamp(static_cast<int>(std::lround(norm * static_cast<float>(trackW))), 0, trackW);
        bool anchoredFill = (item == OPT_TIMER_OFFSET_X || item == OPT_TIMER_OFFSET_Y ||
                             item == OPT_PRISM_COUNTER_OFFSET_X || item == OPT_PRISM_COUNTER_OFFSET_Y ||
                             item == OPT_MINIMAP_OFFSET_X || item == OPT_MINIMAP_OFFSET_Y ||
                             item == OPT_SPEEDOMETER_OFFSET_X || item == OPT_SPEEDOMETER_OFFSET_Y);
        if (anchoredFill) {
            int origPos = std::clamp(static_cast<int>(std::lround(defNorm * static_cast<float>(trackW))), 0, trackW);
            int fStart = (std::min)(origPos, fillPos);
            int fLen = (std::max)(origPos, fillPos) - fStart;
            if (fLen > 0) {
                pushQ(trackX + fStart, trackY, fLen, 2, activeRgba);
            }
        } else if (fillPos > 0) {
            pushQ(trackX, trackY, fillPos, 2, activeRgba);
        }
        int defX = std::clamp(trackX + static_cast<int>(std::lround(defNorm * static_cast<float>(trackW))) - 1, trackX, rightBound - 2);
        pushQ(defX, trackY - 2, 2, 6, defMarkRgba);
        int knobX = std::clamp(trackX + fillPos - 2, trackX, rightBound - 4);
        pushQ(knobX, trackY - 3, 4, 8, activeRgba);
    } else if (kind == CTRL_POPUP) {
        int count = GetPopupChoiceCount(item);
        if (count <= 0) return;
        int cur = GetPopupCurrentChoice(item);
        int dotSize = (count * 6 <= trackW) ? 3 : 2;
        int gap = (count * 6 <= trackW) ? 3 : 2;
        int pitch = dotSize + gap;
        for (int i = 0; i < count; ++i) {
            int dx = trackX + i * pitch;
            if (dx + dotSize > rightBound) break;
            if (i == cur) {
                pushQ(dx, trackY - 1, dotSize, dotSize + 1, activeRgba);
            } else {
                pushQ(dx, trackY, dotSize, dotSize, dimRgba);
            }
        }
    } else if (kind == CTRL_TOGGLE) {
        int state = GetToggleState(item);
        constexpr int kToggleW = 22;
        constexpr int kKnobW = 11;
        pushQ(trackX, trackY - 1, kToggleW, 5, dimRgba);
        pushQ(trackX + (state ? (kToggleW - kKnobW) : 0), trackY - 1, kKnobW, 5, activeRgba);
    }

    if (qn > 0) {
        uint8_t* mstack = GetMatrixStack();
        if (mstack != nullptr) {
            reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
        }
        DrawBatchedHudQuads2D(quads, qn);
    }
}

void DrawOptPopupOverlay(
    OptItem item, int rightBoundDraw, int rowTopY, int rowH,
    bool inPause, int scrollXForScreen, uint32_t hiBarRgb
) {
    int nChoices = GetPopupChoiceCount(item);
    if (nChoices <= 0) return;
    g_optUi.popupChoiceCount = nChoices;
    if (g_optUi.popupHighlight < 0 || g_optUi.popupHighlight >= nChoices) {
        g_optUi.popupHighlight = GetPopupCurrentChoice(item);
    }

    const bool isGrid = IsHudPosGridPopup(item) && (nChoices == static_cast<int>(HUD_POS_COUNT));
    const bool isConfirm = (GetOptCtrlKind(item) == CTRL_CONFIRM_POPUP);
    int popupW = 0;
    int popupH = 0;
    int itemH = 0;
    int padX = 0;
    int padY = 4;
    int cellW = 0;
    int cellH = 0;
    int cellGap = 0;

    if (isGrid) {
        cellW = inPause ? 42 : 46;
        cellH = inPause ? 24 : 26;
        cellGap = 4;
        padX = inPause ? 5 : 6;
        padY = inPause ? 5 : 6;
        popupW = 2 * padX + 3 * cellW + 2 * cellGap;
        popupH = 2 * padY + 3 * cellH + 2 * cellGap;
        itemH = cellH;
    } else {
        popupW = inPause ? (isConfirm ? 104 : 132)
                         : (isConfirm ? 116 : 148);
        itemH = (nChoices >= 9) ? 20 : 22;
        padY = 4;
        popupH = 2 * padY + nChoices * itemH;
    }

    uint8_t* sm = GetScreenMgr();
    int scrH = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x28)
                               : (reinterpret_cast<int(__cdecl*)()>(0x496060)() + 0x11);
    int belowY = rowTopY + rowH + 2;
    int aboveY = rowTopY - popupH - 2;
    int popupY = belowY;
    if (belowY + popupH > scrH - 8 && aboveY >= 4) {
        popupY = aboveY;
    } else if (popupY + popupH > scrH - 4) {
        popupY = (std::max)(4, scrH - popupH - 4);
    }
    int drawX = rightBoundDraw - popupW;

    g_optUi.popupRectX   = drawX - scrollXForScreen;
    g_optUi.popupRectY   = popupY;
    g_optUi.popupRectW   = popupW;
    g_optUi.popupRectH   = popupH;
    g_optUi.popupItemH   = itemH;
    g_optUi.popupPadY    = padY;
    g_optUi.popupIsGrid  = isGrid;
    g_optUi.popupCellW   = cellW;
    g_optUi.popupCellH   = cellH;
    g_optUi.popupCellGap = cellGap;
    g_optUi.popupPadX    = padX;

    uint32_t brdCol = RgbToRgbaOpaque(0x3b3b3bu);
    uint32_t bgCol  = RgbToRgbaOpaque(0xffffffu);
    uint32_t popHiRgb = g_optUi.popupSlotPressed
        ? hiBarRgb
        : Game_ColorLerp(0xffffffu, hiBarRgb, 25);
    uint32_t hiCol  = RgbToRgbaOpaque(popHiRgb);
    Game_DrawQuad(drawX - 2, popupY - 2, popupW + 4, popupH + 4, &brdCol);
    Game_DrawQuad(drawX, popupY, popupW, popupH, &bgCol);

    uint32_t textCol = RgbToRgbaOpaque(0x3b3b3bu);
    uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
    uint32_t savedFontCol = *pFontCol;
    int defChoice = GetPopupDefaultChoice(item);

    if (isGrid) {
        int curChoice = GetPopupCurrentChoice(item);
        uint32_t cellIdleBg   = RgbToRgbaOpaque(0xf2f2f2u);
        uint32_t cellIdleBrd  = RgbToRgbaOpaque(0xd4d4d4u);
        uint32_t cellCurBg    = RgbToRgbaOpaque(0xe0e0e0u);
        uint32_t cellCurBrd   = RgbToRgbaOpaque(0x666666u);
        uint32_t centerBrd    = RgbToRgbaOpaque(0xdcdcdcu);
        uint32_t centerCube   = RgbToRgbaOpaque(0xb0b0b0u);

        int hiCellX = 0;
        int hiCellY = 0;
        bool hasHiCell = false;

        HudQuad2D gridQuads[64]{};
        size_t gqn = 0;
        auto pushGridQ = [&](int x, int y, int w, int h, uint32_t rgba) {
            if (gqn < 64 && w > 0 && h > 0) {
                gridQuads[gqn++] = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), rgba};
            }
        };

        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                int cx = drawX + padX + c * (cellW + cellGap);
                int cy = popupY + padY + r * (cellH + cellGap);
                int uiIdx = kHudGridCellToUiIdx[r][c];
                if (uiIdx < 0) {
                    int bx = cx + 2;
                    int by = cy + 2;
                    int bw = cellW - 4;
                    int bh = cellH - 4;
                    pushGridQ(bx, by, bw, 1, centerBrd);
                    pushGridQ(bx, by + bh - 1, bw, 1, centerBrd);
                    pushGridQ(bx, by + 1, 1, bh - 2, centerBrd);
                    pushGridQ(bx + bw - 1, by + 1, 1, bh - 2, centerBrd);
                    pushGridQ(cx + (cellW - 6) / 2, cy + (cellH - 6) / 2, 6, 6, centerCube);
                    continue;
                }

                bool isHi = g_optUi.popupSlotVisible && (uiIdx == g_optUi.popupHighlight);
                bool isCur = (uiIdx == curChoice);
                if (isHi) {
                    pushGridQ(cx, cy, cellW, cellH, hiCol);
                    hiCellX = cx;
                    hiCellY = cy;
                    hasHiCell = true;
                } else {
                    uint32_t fillCol = isCur ? cellCurBg : cellIdleBg;
                    uint32_t rimCol  = isCur ? cellCurBrd : cellIdleBrd;
                    pushGridQ(cx, cy, cellW, cellH, fillCol);
                    pushGridQ(cx, cy, cellW, 1, rimCol);
                    pushGridQ(cx, cy + cellH - 1, cellW, 1, rimCol);
                    pushGridQ(cx, cy + 1, 1, cellH - 2, rimCol);
                    pushGridQ(cx + cellW - 1, cy + 1, 1, cellH - 2, rimCol);
                }

                if (uiIdx == defChoice) {
                    pushGridQ(cx + 4, cy + 4, 4, 4, textCol);
                }
            }
        }
        if (gqn > 0) {
            uint8_t* mstack = GetMatrixStack();
            if (mstack != nullptr) {
                reinterpret_cast<void(__thiscall*)(void*)>(0x41f660)(mstack);
            }
            DrawBatchedHudQuads2D(gridQuads, gqn);
        }

        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                int uiIdx = kHudGridCellToUiIdx[r][c];
                if (uiIdx < 0) continue;
                int cx = drawX + padX + c * (cellW + cellGap);
                int cy = popupY + padY + r * (cellH + cellGap);
                *pFontCol = textCol;
                EdgeWString cTmp;
                bool cFree = false;
                const EdgeWString* cWs = GetPopupChoiceWstr(item, uiIdx, &cTmp, &cFree);
                if (cWs != nullptr) {
                    int textW = MeasureTextWidth(cWs, 0x2000, 0);
                    int tx = (textW > 0) ? (cx + (cellW - textW) / 2) : (cx + 8);
                    int ty = cy + (cellH - 18) / 2;
                    DrawTextAutoFit(cWs, tx, ty, 0x2000, 0x2000, 0, 0, 0x14, cellW - 6);
                }
                if (cFree) cTmp.free_if_heap();
            }
        }
        *pFontCol = savedFontCol;

        if (hasHiCell) {
            Game_DrawRainbowRectBorder(
                GetCurrentMenuRenderFrame(),
                hiCellX, hiCellY, cellW, cellH, 2, 255
            );
        }
        return;
    }

    if (!isConfirm) {
        int curChoice = GetPopupCurrentChoice(item);
        bool curIsHi = g_optUi.popupSlotVisible && (curChoice == g_optUi.popupHighlight);
        if (curChoice >= 0 && curChoice < nChoices && !curIsHi) {
            uint32_t curBg  = RgbToRgbaOpaque(0xe0e0e0u);
            uint32_t curBrd = RgbToRgbaOpaque(0x666666u);
            int curX = drawX + 2;
            int curW = popupW - 4;
            int curY = popupY + padY + curChoice * itemH;
            Game_DrawQuad(curX, curY, curW, itemH, &curBg);
            Game_DrawQuad(curX, curY, curW, 1, &curBrd);
            Game_DrawQuad(curX, curY + itemH - 1, curW, 1, &curBrd);
            Game_DrawQuad(curX, curY + 1, 1, itemH - 2, &curBrd);
            Game_DrawQuad(curX + curW - 1, curY + 1, 1, itemH - 2, &curBrd);
        }
    }

    if (g_optUi.popupSlotVisible && g_optUi.popupHighlight >= 0 && g_optUi.popupHighlight < nChoices) {
        Game_DrawQuad(drawX, popupY + padY + g_optUi.popupHighlight * itemH, popupW, itemH, &hiCol);
    }

    for (int i = 0; i < nChoices; ++i) {
        int choiceTopY = popupY + padY + i * itemH;
        if (i == defChoice) {
            Game_DrawQuad(drawX + 8, choiceTopY + (itemH - 4) / 2, 4, 4, &textCol);
        }
        *pFontCol = textCol;
        EdgeWString cTmp;
        bool cFree = false;
        const EdgeWString* cWs = GetPopupChoiceWstr(item, i, &cTmp, &cFree);
        if (cWs != nullptr) {
            int choiceTextY = choiceTopY + (itemH - 18) / 2;
            DrawTextAutoFit(cWs, drawX + 18, choiceTextY, 0x2000, 0x2000, 0, 0, 0x14, popupW - 24);
        }
        if (cFree) cTmp.free_if_heap();
    }
    *pFontCol = savedFontCol;

    if (g_optUi.popupSlotVisible && g_optUi.popupHighlight >= 0 && g_optUi.popupHighlight < nChoices) {
        Game_DrawRainbowRectBorder(
            GetCurrentMenuRenderFrame(),
            drawX, popupY + padY + g_optUi.popupHighlight * itemH, popupW, itemH, 2, 255
        );
    }
}

void UpdateOptControlsPerFrame(bool inPause, int cat, int selRow, int valXScreen, int rightBoundScreen) {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    int trackW = rightBoundScreen - valXScreen;

    OptScrollState& scrollSt = GetOptScrollState(inPause);
    int32_t wheelDelta = g_optWheelAccum.exchange(0, std::memory_order_acq_rel);
    bool scrollableCat = IsOptCategoryScrollable(cat);
    if (!scrollableCat) {
        scrollSt.dragActive = false;
    } else {
        int basePt[2] = {0, 0};
        reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
        int menuW = *reinterpret_cast<const int*>(0x589ddc);
        int nRows = GetOptRowCount(cat, inPause);
        int topOriginY = inPause ? (basePt[1] + GetPauseContentShiftY()) : basePt[1];
        OptScrollMetrics m{};
        ComputeOptScrollMetrics(inPause, cat, nRows, basePt[0], topOriginY, menuW, scrollSt.renderY, &m);
        scrollSt.maxScroll = m.maxScroll;

        if (scrollSt.dragActive) {
            if ((sm[0] != 0 || sm[0xca] != 0) && m.hasScrollbar) {
                int my = *reinterpret_cast<int*>(sm + 0xa4);
                float trackRange = static_cast<float>((std::max)(1, scrollSt.dragTrackH - scrollSt.dragThumbH));
                float frac = std::clamp(
                    static_cast<float>(my - scrollSt.dragGrabOffsetY - scrollSt.dragTrackY) / trackRange,
                    0.0f, 1.0f
                );
                scrollSt.targetY = frac * m.maxScroll;
                ++scrollSt.revision;
            } else {
                scrollSt.EndDrag();
            }
        } else if (wheelDelta != 0 && m.hasScrollbar &&
                   !(g_optUi.popupOpen && g_optUi.popupInPause == inPause) &&
                   !(g_optUi.dragActive && g_optUi.dragInPause == inPause)) {
            float stepPx = static_cast<float>(m.stride) * 2.0f;
            float nextY = std::clamp(
                scrollSt.targetY - (static_cast<float>(wheelDelta) / 120.0f) * stepPx,
                0.0f, m.maxScroll
            );
            if (std::fabs(nextY - scrollSt.targetY) > 0.01f) {
                scrollSt.targetY = nextY;
                ++scrollSt.revision;
            }
        }
    }

    if (g_optUi.dragActive && g_optUi.dragInPause == inPause) {
        if (sm[0] != 0 || sm[0xca] != 0) {
            int mx = *reinterpret_cast<int*>(sm + 0xa0);
            float norm = (g_optUi.dragTrackW > 0)
                ? std::clamp(static_cast<float>(mx - g_optUi.dragTrackX) / static_cast<float>(g_optUi.dragTrackW), 0.0f, 1.0f)
                : 0.0f;
            SetSliderFromNormalized(g_optUi.dragItem, norm, true);
        } else {
            g_optUi.dragActive = false;
            if (g_optUi.uiScalePending) {
                CommitPendingUiScale();
            } else if (g_optUi.dragItem == OPT_SOUNDS || g_optUi.dragItem == OPT_MUSIC) {
                Game_SaveUserSettings(sm + 0x298);
            } else {
                SaveModSettings();
            }
        }
    }

    if (g_optUi.holdActive && g_optUi.holdInPause == inPause) {
        OptItem curItem = OPT_NONE;
        OptItem holdItems[kMaxOptRows];
        int holdNRows = GetOptItems(cat, inPause, holdItems);
        if (selRow >= 0 && selRow < holdNRows) {
            curItem = holdItems[selRow];
        }
        bool leftDown  = (sm[0xb2] != 0);
        bool rightDown = (sm[0xb5] != 0);
        bool vertDown  = (sm[0xac] != 0 || sm[0xaf] != 0);
        int  curDir    = (!vertDown && leftDown && !rightDown) ? -1
                       : ((!vertDown && rightDown && !leftDown) ? 1 : 0);
        bool blocked   = (g_optUi.popupOpen && g_optUi.popupInPause == inPause)
                      || (g_optUi.dragActive && g_optUi.dragInPause == inPause);
        if (blocked || curDir == 0 || curItem != g_optUi.holdItem || curDir != g_optUi.holdDir ||
            GetOptCtrlKind(curItem) != CTRL_SLIDER) {
            EndSliderHold(true);
        } else {
            double nowSec = GetMarqueeTimeSec();
            double dt = std::clamp(nowSec - g_optUi.holdLastUpdateSec, 0.0, 0.1);
            g_optUi.holdLastUpdateSec = nowSec;
            double heldSec = nowSec - g_optUi.holdStartSec;
            constexpr double kTapDelaySec = 0.35;
            if (heldSec >= kTapDelaySec) {
                if (!g_optUi.holdRepeatStarted) {
                    g_optUi.holdRepeatStarted = true;
                    g_optUi.holdAccum = 1.0;
                } else {
                    double rate = GetSliderHoldRateNotchesPerSec(curItem, heldSec);
                    g_optUi.holdAccum += dt * rate;
                }
                int steps = (std::min)(static_cast<int>(g_optUi.holdAccum), 6);
                if (steps > 0) {
                    g_optUi.holdAccum -= static_cast<double>(steps);
                    bool playSfx = ((nowSec - g_optUi.holdLastSfxSec) >= 0.075);
                    if (StepSlider(curItem, curDir * steps, playSfx ? 2 : 0, false)) {
                        g_optUi.holdDirty = true;
                        if (playSfx) g_optUi.holdLastSfxSec = nowSec;
                    } else {
                        if (g_optUi.holdDirty) {
                            if (curItem == OPT_SOUNDS || curItem == OPT_MUSIC) {
                                Game_SaveUserSettings(sm + 0x298);
                            } else if (curItem != OPT_UI_SCALE) {
                                SaveModSettings();
                            }
                            g_optUi.holdDirty = false;
                        }
                        g_optUi.holdAccum = 0.0;
                    }
                }
            }
        }
    }

    if (g_optUi.uiScalePending && !g_optUi.dragActive &&
        sm[0xb2] == 0 && sm[0xb5] == 0 && sm[0xb3] == 0 && sm[0xb6] == 0) {
        CommitPendingUiScale();
    }

    if (g_optUi.popupOpen && g_optUi.popupInPause == inPause) {
        if (sm[0xa8] != 0 && g_optUi.popupItemH > 0) {
            int mx = *reinterpret_cast<int*>(sm + 0xa0);
            int my = *reinterpret_cast<int*>(sm + 0xa4);
            bool moved = (mx != g_optUi.lastMouseX || my != g_optUi.lastMouseY);
            if (moved) {
                g_optUi.lastMouseX = mx;
                g_optUi.lastMouseY = my;
                SetMenuInputKeyboardMode(false);
            }
            bool insidePopup = false;
            int hitIdx = -1;
            if (g_optUi.popupIsGrid) {
                hitIdx = HitTestHudPosGridPopup(mx, my);
                insidePopup = (hitIdx >= 0);
            } else {
                insidePopup =
                    mx >= g_optUi.popupRectX && mx < g_optUi.popupRectX + g_optUi.popupRectW &&
                    my >= g_optUi.popupRectY + g_optUi.popupPadY &&
                    my < g_optUi.popupRectY + g_optUi.popupRectH - g_optUi.popupPadY;
                if (insidePopup) {
                    hitIdx = (my - (g_optUi.popupRectY + g_optUi.popupPadY)) / g_optUi.popupItemH;
                }
            }
            if (moved || g_optUi.popupNeedsInitialSync) {
                bool silent = g_optUi.popupNeedsInitialSync && !moved;
                g_optUi.popupNeedsInitialSync = false;
                if (insidePopup && hitIdx >= 0 && hitIdx < g_optUi.popupChoiceCount) {
                    bool changed = (!g_optUi.popupSlotVisible || hitIdx != g_optUi.popupHighlight);
                    g_optUi.popupHighlight = hitIdx;
                    g_optUi.popupSlotVisible = true;
                    if (changed && !silent) {
                        Game_PlaySfx(sm, 2);
                    }
                } else if (!IsMenuInputKeyboardMode()) {
                    g_optUi.popupSlotVisible = false;
                }
            }
            bool mouseDown = (sm[0] != 0 || sm[0xca] != 0);
            g_optUi.popupSlotPressed = g_optUi.popupSlotVisible && mouseDown && insidePopup;
        } else {
            if (g_optUi.popupItemH > 0 && !IsMenuInputKeyboardMode() && sm[0] == 0 && sm[0xca] == 0) {
                g_optUi.popupSlotVisible = false;
            }
            g_optUi.popupSlotPressed = false;
        }
    }

    (void)trackW;
    bool resetDown = ((GetAsyncKeyState('R') & 0x8000) != 0)
                  || ((GetAsyncKeyState(VK_BACK) & 0x8000) != 0)
                  || ((GetAsyncKeyState(VK_DELETE) & 0x8000) != 0);
    if (resetDown && !g_optUi.prevResetKeyDown && !g_optUi.popupOpen && !g_optUi.dragActive && IsCurrentMenuSlotVisible()) {
        OptItem items[kMaxOptRows];
        int nRows = GetOptItems(cat, inPause, items);
        if (selRow >= 0 && selRow < nRows && GetOptCtrlKind(items[selRow]) == CTRL_SLIDER) {
            EndSliderHold(false);
            ResetSliderToDefault(items[selRow], 2);
        }
    }
    g_optUi.prevResetKeyDown = resetDown;
}

int HandleOptMouseHitTest(
    bool inPause, int cat, int& selRow, const int* pt,
    int nRows, const OptItem* items, const int* rowTops, int rowH,
    int minX, int maxX, int valXScreen, int rightBoundScreen,
    const OptScrollMetrics* scrollM
) {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || pt == nullptr) return -1;
    int px = pt[0];
    int py = pt[1];
    bool isPress = (sm[0xcb] != 0);
    bool isRelease = (sm[0xca] == 0 && sm[0xcc] != 0);
    OptScrollState& scrollSt = GetOptScrollState(inPause);

    if (g_optUi.popupOpen && g_optUi.popupInPause == inPause) {
        if (g_optUi.popupItemH > 0 &&
            px >= g_optUi.popupRectX && px < g_optUi.popupRectX + g_optUi.popupRectW &&
            py >= g_optUi.popupRectY && py < g_optUi.popupRectY + g_optUi.popupRectH) {
            int idx = -1;
            if (g_optUi.popupIsGrid) {
                idx = HitTestHudPosGridPopup(px, py);
                if (idx < 0) {
                    // Clicked on center cell or gap inside grid popup: ignore without closing
                    g_optUi.popupSlotPressed = false;
                    return -1;
                }
            } else {
                int relY = py - (g_optUi.popupRectY + g_optUi.popupPadY);
                idx = std::clamp(relY / g_optUi.popupItemH, 0, g_optUi.popupChoiceCount - 1);
            }
            bool changed = (!g_optUi.popupSlotVisible || idx != g_optUi.popupHighlight);
            g_optUi.popupHighlight = idx;
            g_optUi.popupSlotVisible = true;
            g_optUi.popupNeedsInitialSync = false;
            g_optUi.popupSlotPressed = !isRelease;
            if (isPress) {
                SetMenuInputKeyboardMode(false);
                g_optUi.suppressNextClickAction = false;
            }
            if (changed) {
                Game_PlaySfx(sm, 2);
            }
            return g_optUi.popupRow;
        }
        if (isPress) {
            CloseOptPopup();
            g_optUi.suppressNextClickAction = true;
            Game_PlaySfx(sm, 0xb);
        }
        return -1;
    }

    if (g_optUi.dragActive && g_optUi.dragInPause == inPause) {
        float norm = (g_optUi.dragTrackW > 0)
            ? std::clamp(static_cast<float>(px - g_optUi.dragTrackX) / static_cast<float>(g_optUi.dragTrackW), 0.0f, 1.0f)
            : 0.0f;
        SetSliderFromNormalized(g_optUi.dragItem, norm, !isRelease);
        if (isRelease) {
            g_optUi.dragActive = false;
            if (g_optUi.uiScalePending) {
                CommitPendingUiScale();
            } else if (g_optUi.dragItem == OPT_SOUNDS || g_optUi.dragItem == OPT_MUSIC) {
                Game_SaveUserSettings(sm + 0x298);
            } else {
                SaveModSettings();
            }
            g_optUi.suppressNextClickAction = true;
            return -1;
        }
        return g_optUi.dragRow;
    }

    if (scrollSt.dragActive) {
        if (scrollM != nullptr && scrollM->hasScrollbar) {
            float trackRange = static_cast<float>((std::max)(1, scrollSt.dragTrackH - scrollSt.dragThumbH));
            float frac = std::clamp(
                static_cast<float>(py - scrollSt.dragGrabOffsetY - scrollSt.dragTrackY) / trackRange,
                0.0f, 1.0f
            );
            scrollSt.targetY = frac * scrollM->maxScroll;
            ++scrollSt.revision;
        }
        if (isRelease) {
            scrollSt.EndDrag();
            g_optUi.suppressNextClickAction = true;
            return -1;
        }
        return -1;
    }

    // Drag may already have been ended by the per-frame update before the release
    // event arrives; swallow that click so the option under the cursor isn't activated.
    if (!isPress && GetTickCount64() < scrollSt.clickSuppressUntil) {
        return -1;
    }

    if (scrollM != nullptr && scrollM->scrollable && scrollM->hasScrollbar &&
        px >= scrollM->sbX - 2 && px <= scrollM->sbX + scrollM->sbW + 2 &&
        py >= scrollM->listTop && py < scrollM->listBottom) {
        if (isPress) {
            scrollSt.dragActive = true;
            scrollSt.dragTrackY = scrollM->sbY;
            scrollSt.dragTrackH = scrollM->sbH;
            scrollSt.dragThumbH = scrollM->thumbH;
            scrollSt.maxScroll = scrollM->maxScroll;
            if (py >= scrollM->thumbY && py < scrollM->thumbY + scrollM->thumbH) {
                scrollSt.dragGrabOffsetY = py - scrollM->thumbY;
            } else {
                scrollSt.dragGrabOffsetY = scrollM->thumbH / 2;
                float trackRange = static_cast<float>((std::max)(1, scrollSt.dragTrackH - scrollSt.dragThumbH));
                float frac = std::clamp(
                    static_cast<float>(py - scrollSt.dragGrabOffsetY - scrollSt.dragTrackY) / trackRange,
                    0.0f, 1.0f
                );
                scrollSt.targetY = frac * scrollM->maxScroll;
            }
            ++scrollSt.revision;
            g_optUi.suppressNextClickAction = true;
        } else if (isRelease) {
            g_optUi.suppressNextClickAction = true;
        }
        return -1;
    }

    if (isPress) {
        g_optUi.suppressNextClickAction = false;
    }

    int hitRow = -1;
    if (px >= minX && px < maxX) {
        for (int row = 0; row < nRows; ++row) {
            int rH = rowH;
            if (scrollM != nullptr && scrollM->scrollable) {
                if (row == scrollM->backIdx) {
                    rH = scrollM->backH + 2 * scrollM->slotPad;
                } else if (py < scrollM->listTop || py >= scrollM->listBottom ||
                           (scrollM->hasScrollbar && px >= scrollM->sbX - 2)) {
                    continue;
                }
            }
            if (py >= rowTops[row] && py < rowTops[row] + rH) {
                hitRow = row;
                break;
            }
        }
    }
    if (hitRow < 0) return -1;

    if (selRow != hitRow) {
        CommitPendingUiScale();
        Game_PlaySfx(sm, 2);
        selRow = hitRow;
    }

    OptItem item = items[hitRow];
    if (GetOptCtrlKind(item) == CTRL_SLIDER) {
        if (px >= valXScreen - 8) {
            int tw = rightBoundScreen - valXScreen;
            g_optUi.dragTrackX = valXScreen;
            g_optUi.dragTrackW = (tw > 1) ? tw : 1;
            g_optUi.dragItem = item;
            g_optUi.dragRow = hitRow;
            g_optUi.dragInPause = inPause;
            g_optUi.dragActive = !isRelease;
            float norm = std::clamp(static_cast<float>(px - valXScreen) / static_cast<float>(g_optUi.dragTrackW), 0.0f, 1.0f);
            SetSliderFromNormalized(item, norm, !isRelease);
            if (isRelease) {
                g_optUi.dragActive = false;
                if (g_optUi.uiScalePending) {
                    CommitPendingUiScale();
                } else if (item == OPT_SOUNDS || item == OPT_MUSIC) {
                    Game_SaveUserSettings(sm + 0x298);
                } else {
                    SaveModSettings();
                }
                g_optUi.suppressNextClickAction = true;
                return -1;
            }
            return hitRow;
        }
        // Clicked on label side of slider: focus row without mutating value
        if (isRelease) {
            g_optUi.suppressNextClickAction = true;
            return -1;
        }
        return hitRow;
    }

    (void)cat;
    return hitRow;
}

void ComputeMainOptLayout(int nRows, int virtH, int* outStride, int* outBackTopRel, int* outRowH) {
    int backIdx = nRows - 1;
    int rowH = kMainOptRowH;
    if (nRows > 0 && (0x56 + nRows * rowH) > (virtH - 4)) {
        rowH = std::clamp((virtH - 4 - 0x56) / nRows, 24, kMainOptRowH);
    }
    int stride = 0x32;
    int backTopRel = virtH - 0x3b;
    if (backIdx > 0 && (0x56 + stride * backIdx) > backTopRel) {
        int avail = backTopRel - 0x56;
        stride = (avail > 0) ? (avail / backIdx) : rowH;
        if (stride < rowH) stride = rowH;
    }
    int minBackRel = 0x56 + stride * backIdx;
    if (backTopRel < minBackRel) backTopRel = minBackRel;
    if (backTopRel + rowH > virtH - 2 && backIdx > 0) {
        int maxLastTop = (std::max)(0x56, virtH - 2 - rowH);
        stride = (maxLastTop - 0x56) / backIdx;
        if (stride < rowH) stride = rowH;
        backTopRel = 0x56 + stride * backIdx;
    }
    *outStride = stride;
    *outBackTopRel = backTopRel;
    if (outRowH != nullptr) *outRowH = rowH;
}

static uint8_t* GetMenuSubForState(uint32_t expectedState, uint32_t expectedVtbl) {
    if (expectedState > 0x17u) return nullptr;
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || *reinterpret_cast<const uint32_t*>(sm + 0x50) != expectedState) {
        return nullptr;
    }
    uint8_t* ms = GetMenuScreen();
    if (ms == nullptr) return nullptr;
    uint8_t* sub = *reinterpret_cast<uint8_t**>(ms + expectedState * 8u + 0x44u);
    if (sub == nullptr || *reinterpret_cast<const uint32_t*>(sub) != expectedVtbl) {
        return nullptr;
    }
    return sub;
}

static OptItem GetActiveOptItemInCat(int cat, bool inPause, int selRow) {
    if (g_optUi.popupOpen && g_optUi.popupInPause == inPause) {
        return g_optUi.popupItem;
    }
    if (g_optUi.dragActive && g_optUi.dragInPause == inPause) {
        return g_optUi.dragItem;
    }
    OptItem items[kMaxOptRows];
    int nRows = GetOptItems(cat, inPause, items);
    if (selRow >= 0 && selRow < nRows) {
        return items[selRow];
    }
    return OPT_NONE;
}

static bool IsHudCornerPreviewContext(int cat, OptItem activeItem) {
    if (cat == OPT_CAT_UI && activeItem == OPT_HUD_AUTO_STACK) return true;
    if (cat == OPT_CAT_TIMER && (activeItem == OPT_TIMER_POS || activeItem == OPT_TIMER_OFFSET_X || activeItem == OPT_TIMER_OFFSET_Y)) return true;
    if (cat == OPT_CAT_PRISM_COUNTER && (activeItem == OPT_PRISM_COUNTER_POS || activeItem == OPT_PRISM_COUNTER_OFFSET_X || activeItem == OPT_PRISM_COUNTER_OFFSET_Y)) return true;
    if (cat == OPT_CAT_MINIMAP && (activeItem == OPT_MINIMAP_POS || activeItem == OPT_MINIMAP_OFFSET_X || activeItem == OPT_MINIMAP_OFFSET_Y)) return true;
    if (cat == OPT_CAT_SPEEDOMETER && (activeItem == OPT_SPEEDOMETER_POS || activeItem == OPT_SPEEDOMETER_OFFSET_X || activeItem == OPT_SPEEDOMETER_OFFSET_Y)) return true;
    return false;
}

static void ResolveHoveredPosPreviewOffset(
    uint8_t curPos, uint8_t hovPos, int32_t curOffX, int32_t curOffY,
    int32_t* outOffX, int32_t* outOffY
) {
    int32_t curAx = 0, curAy = 0, hovAx = 0, hovAy = 0;
    HudPosToAlignXY(curPos, &curAx, &curAy);
    HudPosToAlignXY(hovPos, &hovAx, &hovAy);
    if (outOffX != nullptr) *outOffX = (hovAx == curAx) ? curOffX : 0;
    if (outOffY != nullptr) *outOffY = (hovAy == curAy) ? curOffY : 0;
}

bool GetHudTimerMenuPreview(
    uint32_t state, uint8_t* outMode, float* outSize, uint8_t* outPos,
    int32_t* outOffX, int32_t* outOffY,
    bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused
) {
    if (outMode == nullptr || outSize == nullptr || outPos == nullptr ||
        outForceSample == nullptr || outDockBesideMenu == nullptr) {
        return false;
    }
    *outMode = g_timerMode;
    *outSize = g_timerSize;
    *outPos  = g_timerPos;
    if (outOffX != nullptr) *outOffX = g_timerOffX;
    if (outOffY != nullptr) *outOffY = g_timerOffY;
    *outForceSample = false;
    *outDockBesideMenu = false;
    if (outIsFocused != nullptr) *outIsFocused = false;

    if (state == 9u || state == 0x12u) {
        const bool inPause = (state == 0x12u);
        uint8_t* sub = inPause
            ? GetMenuSubForState(0x12u, 0x58cf44u)
            : GetMenuSubForState(9u, 0x58d24cu);
        if (sub == nullptr || *reinterpret_cast<const int*>(sub + 8) >= 0) {
            return false;
        }
        if (inPause && *reinterpret_cast<const int*>(sub + 0x44) != 1) {
            return false;
        }

        const int cat = inPause ? g_pauseOptCat : g_mainOptCat;
        const int selRow = inPause
            ? *reinterpret_cast<const int*>(sub + 0x50)
            : *reinterpret_cast<const int*>(sub + 0x10);
        OptItem activeItem = GetActiveOptItemInCat(cat, inPause, selRow);

        if (cat == OPT_CAT_TIMER) {
            *outForceSample = !inPause;
            const bool isPosOrOff = (activeItem == OPT_TIMER_POS || activeItem == OPT_TIMER_OFFSET_X || activeItem == OPT_TIMER_OFFSET_Y);
            *outDockBesideMenu = !isPosOrOff;
            if (outIsFocused != nullptr) *outIsFocused = isPosOrOff;
            if (g_optUi.popupOpen && g_optUi.popupInPause == inPause && g_optUi.popupItem == OPT_TIMER) {
                *outMode = static_cast<uint8_t>(std::clamp(g_optUi.popupHighlight, 0, 3));
            } else if (g_optUi.popupOpen && g_optUi.popupInPause == inPause && g_optUi.popupItem == OPT_TIMER_POS) {
                uint8_t hovPos = HudPosUiIdxToPos(std::clamp(g_optUi.popupHighlight, 0, static_cast<int>(HUD_POS_COUNT) - 1));
                *outPos  = hovPos;
                ResolveHoveredPosPreviewOffset(g_timerPos, hovPos, g_timerOffX, g_timerOffY, outOffX, outOffY);
                *outMode = (g_timerMode == 0) ? 3u : g_timerMode;
            } else if (activeItem == OPT_TIMER_SIZE || isPosOrOff ||
                       activeItem == OPT_TIMER_BG_OPACITY || activeItem == OPT_TIMER_SHADOW_OPACITY) {
                *outMode = (g_timerMode == 0) ? 3u : g_timerMode;
            } else {
                *outMode = g_timerMode;
            }
            return (*outMode != 0);
        }

        // Companion corner preview when positioning Prism Counter, Minimap, Speedometer, or toggling avoid overlap
        if (IsHudCornerPreviewContext(cat, activeItem)) {
            *outForceSample = !inPause;
            *outDockBesideMenu = false;
            *outMode = g_timerMode;
            return (*outMode != 0);
        }

        return false;
    }

    return (*outMode != 0);
}

bool GetHudPrismCounterMenuPreview(
    uint32_t state, uint8_t* outType, float* outSize, uint8_t* outPos,
    int32_t* outOffX, int32_t* outOffY,
    bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused
) {
    if (outType == nullptr || outSize == nullptr || outPos == nullptr ||
        outForceSample == nullptr || outDockBesideMenu == nullptr) {
        return false;
    }
    *outType = g_prismCounterType;
    *outSize = g_prismCounterSize;
    *outPos  = g_prismCounterPos;
    if (outOffX != nullptr) *outOffX = g_prismOffX;
    if (outOffY != nullptr) *outOffY = g_prismOffY;
    *outForceSample = false;
    *outDockBesideMenu = false;
    if (outIsFocused != nullptr) *outIsFocused = false;

    if (state == 9u || state == 0x12u) {
        const bool inPause = (state == 0x12u);
        uint8_t* sub = inPause
            ? GetMenuSubForState(0x12u, 0x58cf44u)
            : GetMenuSubForState(9u, 0x58d24cu);
        if (sub == nullptr || *reinterpret_cast<const int*>(sub + 8) >= 0) {
            return false;
        }
        if (inPause && *reinterpret_cast<const int*>(sub + 0x44) != 1) {
            return false;
        }

        const int cat = inPause ? g_pauseOptCat : g_mainOptCat;
        const int selRow = inPause
            ? *reinterpret_cast<const int*>(sub + 0x50)
            : *reinterpret_cast<const int*>(sub + 0x10);
        OptItem activeItem = GetActiveOptItemInCat(cat, inPause, selRow);

        if (cat == OPT_CAT_PRISM_COUNTER) {
            *outForceSample = !inPause;
            const bool isPosOrOff = (activeItem == OPT_PRISM_COUNTER_POS || activeItem == OPT_PRISM_COUNTER_OFFSET_X || activeItem == OPT_PRISM_COUNTER_OFFSET_Y);
            *outDockBesideMenu = !isPosOrOff;
            if (outIsFocused != nullptr) *outIsFocused = isPosOrOff;
            if (g_optUi.popupOpen && g_optUi.popupInPause == inPause && g_optUi.popupItem == OPT_PRISM_COUNTER_TYPE) {
                *outType = static_cast<uint8_t>(std::clamp(g_optUi.popupHighlight, 0, 2));
            } else if (g_optUi.popupOpen && g_optUi.popupInPause == inPause && g_optUi.popupItem == OPT_PRISM_COUNTER_POS) {
                uint8_t hovPos = HudPosUiIdxToPos(std::clamp(g_optUi.popupHighlight, 0, static_cast<int>(HUD_POS_COUNT) - 1));
                *outPos  = hovPos;
                ResolveHoveredPosPreviewOffset(g_prismCounterPos, hovPos, g_prismOffX, g_prismOffY, outOffX, outOffY);
                *outType = (g_prismCounterType == 0) ? 2u : g_prismCounterType;
            } else if (activeItem == OPT_PRISM_COUNTER_SIZE || isPosOrOff ||
                       activeItem == OPT_PRISM_BG_OPACITY || activeItem == OPT_PRISM_SHADOW_OPACITY) {
                *outType = (g_prismCounterType == 0) ? 2u : g_prismCounterType;
            } else {
                *outType = g_prismCounterType;
            }
            return (*outType != 0);
        }

        // Companion corner preview when positioning Timer, Minimap, Speedometer, or toggling avoid overlap
        if (IsHudCornerPreviewContext(cat, activeItem)) {
            *outForceSample = !inPause;
            *outDockBesideMenu = false;
            *outType = g_prismCounterType;
            return (*outType != 0);
        }

        return false;
    }

    return (*outType != 0);
}

bool __cdecl GetMinimapMenuPreview(
    uint32_t state, uint8_t* outPos, bool* outHoveringPosPopup,
    bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused
) {
    if (outPos == nullptr || outForceSample == nullptr || outDockBesideMenu == nullptr) {
        return false;
    }
    *outPos = GetMinimapDisplayPos();
    if (outHoveringPosPopup != nullptr) *outHoveringPosPopup = false;
    *outForceSample = false;
    *outDockBesideMenu = false;
    if (outIsFocused != nullptr) *outIsFocused = false;
    if (state != 9u && state != 0x12u) return false;
    const bool inPause = (state == 0x12u);
    uint8_t* sub = inPause
        ? GetMenuSubForState(0x12u, 0x58cf44u)
        : GetMenuSubForState(9u, 0x58d24cu);
    if (sub == nullptr || *reinterpret_cast<const int*>(sub + 8) >= 0) {
        return false;
    }
    if (inPause && *reinterpret_cast<const int*>(sub + 0x44) != 1) {
        return false;
    }

    const int cat = inPause ? g_pauseOptCat : g_mainOptCat;
    const int selRow = inPause
        ? *reinterpret_cast<const int*>(sub + 0x50)
        : *reinterpret_cast<const int*>(sub + 0x10);
    OptItem activeItem = GetActiveOptItemInCat(cat, inPause, selRow);

    if (cat == OPT_CAT_MINIMAP) {
        *outForceSample = !inPause;
        const bool isPosOrOff = (activeItem == OPT_MINIMAP_POS || activeItem == OPT_MINIMAP_OFFSET_X || activeItem == OPT_MINIMAP_OFFSET_Y);
        *outDockBesideMenu = !isPosOrOff;
        if (outIsFocused != nullptr) *outIsFocused = isPosOrOff;
        if (g_optUi.popupOpen && g_optUi.popupInPause == inPause && g_optUi.popupItem == OPT_MINIMAP_POS) {
            *outPos = HudPosUiIdxToPos(std::clamp(g_optUi.popupHighlight, 0, static_cast<int>(HUD_POS_COUNT) - 1));
            if (outHoveringPosPopup != nullptr) *outHoveringPosPopup = true;
            return true;
        }
        if (activeItem == OPT_MINIMAP_ENABLE || activeItem == OPT_BACK) {
            return GetMinimapDisplayEnabled();
        }
        return true;
    }

    // Companion corner preview when positioning Timer, Prism Counter, Speedometer, or toggling avoid overlap
    if (IsHudCornerPreviewContext(cat, activeItem)) {
        *outForceSample = !inPause;
        *outDockBesideMenu = false;
        return GetMinimapDisplayEnabled();
    }

    return false;
}

bool GetHudSpeedometerMenuPreview(
    uint32_t state, uint8_t* outEnable, float* outSize, uint8_t* outPos,
    int32_t* outOffX, int32_t* outOffY,
    bool* outForceSample, bool* outDockBesideMenu, bool* outIsFocused
) {
    if (outEnable == nullptr || outSize == nullptr || outPos == nullptr ||
        outForceSample == nullptr || outDockBesideMenu == nullptr) {
        return false;
    }
    *outEnable = g_speedometerEnable;
    *outSize   = g_speedometerSize;
    *outPos    = g_speedometerPos;
    if (outOffX != nullptr) *outOffX = g_speedometerOffX;
    if (outOffY != nullptr) *outOffY = g_speedometerOffY;
    *outForceSample = false;
    *outDockBesideMenu = false;
    if (outIsFocused != nullptr) *outIsFocused = false;

    if (state == 9u || state == 0x12u) {
        const bool inPause = (state == 0x12u);
        uint8_t* sub = inPause
            ? GetMenuSubForState(0x12u, 0x58cf44u)
            : GetMenuSubForState(9u, 0x58d24cu);
        if (sub == nullptr || *reinterpret_cast<const int*>(sub + 8) >= 0) {
            return false;
        }
        if (inPause && *reinterpret_cast<const int*>(sub + 0x44) != 1) {
            return false;
        }

        const int cat = inPause ? g_pauseOptCat : g_mainOptCat;
        const int selRow = inPause
            ? *reinterpret_cast<const int*>(sub + 0x50)
            : *reinterpret_cast<const int*>(sub + 0x10);
        OptItem activeItem = GetActiveOptItemInCat(cat, inPause, selRow);

        if (cat == OPT_CAT_SPEEDOMETER) {
            *outForceSample = !inPause;
            const bool isPosOrOff = (activeItem == OPT_SPEEDOMETER_POS || activeItem == OPT_SPEEDOMETER_OFFSET_X || activeItem == OPT_SPEEDOMETER_OFFSET_Y);
            *outDockBesideMenu = !isPosOrOff;
            if (outIsFocused != nullptr) *outIsFocused = isPosOrOff;
            if (g_optUi.popupOpen && g_optUi.popupInPause == inPause && g_optUi.popupItem == OPT_SPEEDOMETER_POS) {
                uint8_t hovPos = HudPosUiIdxToPos(std::clamp(g_optUi.popupHighlight, 0, static_cast<int>(HUD_POS_COUNT) - 1));
                *outPos = hovPos;
                ResolveHoveredPosPreviewOffset(g_speedometerPos, hovPos, g_speedometerOffX, g_speedometerOffY, outOffX, outOffY);
                *outEnable = 1u;
            } else if (activeItem == OPT_SPEEDOMETER_SIZE || isPosOrOff ||
                       activeItem == OPT_SPEEDOMETER_BG_OPACITY || activeItem == OPT_SPEEDOMETER_SHADOW_OPACITY) {
                *outEnable = 1u;
            } else {
                *outEnable = g_speedometerEnable;
            }
            return (*outEnable != 0);
        }

        // Companion corner preview when positioning Timer, Prism Counter, Minimap, or toggling avoid overlap
        if (IsHudCornerPreviewContext(cat, activeItem)) {
            *outForceSample = !inPause;
            *outDockBesideMenu = false;
            *outEnable = g_speedometerEnable;
            return (*outEnable != 0);
        }

        return false;
    }

    return (*outEnable != 0);
}



} // namespace edgemod
