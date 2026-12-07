#include "menus/options/options_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

EDGE_STATIC_WSTR(g_wstrSubmenuArrow, ">");

// --- PauseMenu Page 1 (state 0x12) hooks ---
static void __cdecl PauseEnterP1_Impl(uint8_t* pauseMenu) {
    ResetOptUiState(false);
    g_pauseOptScroll.Reset();
    g_pauseOptCat = OPT_CAT_ROOT;
    g_pauseSubSwipeX = 0;
    g_pauseSubSwipePrevX = 0;
    g_pauseSubCatAtDepth[0] = OPT_CAT_ROOT;
    g_pauseSubCatAtDepth[1] = OPT_CAT_DISPLAY;
    g_pauseSubCatAtDepth[2] = OPT_CAT_TIMER;
    g_pauseSubRow[0] = 0;
    g_pauseSubRow[1] = 0;
    g_pauseSubRow[2] = 0;
    int prev = *reinterpret_cast<int*>(pauseMenu + 0x44);
    *reinterpret_cast<int*>(pauseMenu + 0x50) = 0;
    *reinterpret_cast<int*>(pauseMenu + 0x48) = prev;
    *reinterpret_cast<int*>(pauseMenu + 0x44) = 1;
}

static void __declspec(naked) hk_pauseEnterP1() {
    __asm {
        push esi
        call PauseEnterP1_Impl
        add esp, 4
        pop esi
        pop ebx
        ret
    }
}

static void __cdecl PauseP1Cancel_Impl(uint8_t* pauseMenu) {
    uint8_t* sm = GetScreenMgr();
    Game_PlaySfx(sm, 0xb);
    if (g_optUi.popupOpen && g_optUi.popupInPause) {
        if (sm != nullptr && sm[0xc8] != 0) {
            SetMenuInputKeyboardMode(true);
        }
        CloseOptPopup();
        return;
    }
    ResetOptUiState(true);
    int parentCat = GetOptParentCategory(g_pauseOptCat);
    if (parentCat >= 0) {
        int depth = GetOptCategoryDepth(g_pauseOptCat);
        g_pauseSubRow[depth] = *reinterpret_cast<int*>(pauseMenu + 0x50);
        g_pauseSubCatAtDepth[depth] = g_pauseOptCat;
        int parentRow = GetOptParentRowForCategory(g_pauseOptCat, true);
        g_pauseOptCat = parentCat;
        g_pauseSubRow[depth - 1] = parentRow;
        *reinterpret_cast<int*>(pauseMenu + 0x50) = parentRow;
        return;
    }
    int prev = *reinterpret_cast<int*>(pauseMenu + 0x44);
    *reinterpret_cast<int*>(pauseMenu + 0x48) = prev;
    *reinterpret_cast<int*>(pauseMenu + 0x44) = 0;
}

static void __declspec(naked) hk_pauseP1Cancel() {
    __asm {
        push esi
        call PauseP1Cancel_Impl
        add esp, 4
        pop esi
        ret
    }
}

static uint32_t __cdecl PauseIsAdj_Impl(int row) {
    OptItem items[kMaxOptRows];
    int cnt = GetOptItems(g_pauseOptCat, true, items);
    if (row < 0 || row >= cnt) return 0;
    return IsOptItemAdjustable(items[row]) ? 1u : 0u;
}

static void __declspec(naked) hk_pauseIsAdj() {
    __asm {
        push ecx
        push edx
        push DWORD PTR [esp + 12]
        call PauseIsAdj_Impl
        add esp, 4
        pop edx
        pop ecx
        ret 4
    }
}

static void __cdecl PauseP1StepCursor_Impl(uint8_t* pauseMenu, int delta) {
    if (g_optUi.popupOpen && g_optUi.popupInPause) {
        SetMenuInputKeyboardMode(true);
        SyncOptPopupMousePos();
        g_optUi.popupNeedsInitialSync = false;
        g_optUi.popupSlotPressed = false;
        if (!g_optUi.popupSlotVisible) {
            g_optUi.popupSlotVisible = true;
            return;
        }
        if (g_optUi.popupIsGrid) {
            StepHudPosGridPopup(0, (delta < 0) ? -1 : 1);
            return;
        }
        int cnt = g_optUi.popupChoiceCount;
        if (cnt > 0) {
            g_optUi.popupHighlight = (g_optUi.popupHighlight + delta + cnt) % cnt;
        }
        return;
    }
    CommitPendingUiScale();
    int nRows = GetOptRowCount(g_pauseOptCat, true);
    int& sel = *reinterpret_cast<int*>(pauseMenu + 0x50);
    sel += delta;
    if (sel < 0) sel = nRows - 1;
    else if (sel >= nRows) sel = 0;
    EnsureOptRowVisible(true, g_pauseOptCat, sel);
}

static void __declspec(naked) hk_pauseP1Up() {
    __asm {
        push -1
        push esi
        call PauseP1StepCursor_Impl
        add esp, 8
        mov eax, 0x4acd93
        jmp eax
    }
}

static void __declspec(naked) hk_pauseP1Down() {
    __asm {
        push 1
        push esi
        call PauseP1StepCursor_Impl
        add esp, 8
        mov eax, 0x4acd93
        jmp eax
    }
}

int ComputePauseOptRowH(int yBase, int nRows) {
    uint8_t* sm = GetScreenMgr();
    int virtH = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x28) : 720;
    int topY = yBase + 0x75 + GetPauseContentShiftY();
    if (nRows > 0 && (topY + nRows * kPauseOptRowH) > (virtH - 8)) {
        return std::clamp((virtH - 8 - topY) / nRows, 24, kPauseOptRowH);
    }
    return kPauseOptRowH;
}

static int __cdecl PauseP1HitTest_Impl(uint8_t* pauseMenu, const int* pt) {
    if (*reinterpret_cast<int*>(pauseMenu + 4) < kPauseOpenReadyTick || *reinterpret_cast<int*>(pauseMenu + 8) >= 0) {
        return -1;
    }
    if (*reinterpret_cast<int*>(pauseMenu + 0x44) != 1 || *reinterpret_cast<int*>(pauseMenu + 0x4c) < kMenuWideW) {
        return -1;
    }
    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int subStride = kMenuWideW;
    int targetSub = GetOptCategoryDepth(g_pauseOptCat) * subStride;
    if (g_pauseSubSwipeX != targetSub) {
        return -1;
    }

    OptItem items[kMaxOptRows];
    int nRows = GetOptItems(g_pauseOptCat, true, items);
    const int pauseShiftY = GetPauseContentShiftY();
    OptScrollMetrics scrollM{};
    ComputeOptScrollMetrics(true, g_pauseOptCat, nRows, basePt[0], basePt[1] + pauseShiftY, kMenuWideW, g_pauseOptScroll.renderY, &scrollM);

    int rowH = scrollM.scrollable ? scrollM.rowH : ComputePauseOptRowH(basePt[1], nRows);
    int rowTops[kMaxOptRows];
    if (scrollM.scrollable) {
        int scrollOff = static_cast<int>(std::lround(g_pauseOptScroll.renderY));
        for (int row = 0; row < nRows; ++row) {
            rowTops[row] = (row == scrollM.backIdx)
                ? scrollM.backTop
                : (scrollM.listTop + row * scrollM.stride - scrollOff);
        }
    } else {
        for (int row = 0; row < nRows; ++row) {
            rowTops[row] = basePt[1] + 0x75 + pauseShiftY + row * rowH;
        }
    }

    int minX = basePt[0] + 2;
    int maxX = basePt[0] + kMenuWideW - 2;
    int valXScreen = basePt[0] + kPauseOptValRelX;
    int rightBoundScreen = scrollM.scrollable ? scrollM.rightBound : (basePt[0] + kMenuWideW - kMenuTextLeftPad);
    int& sel = *reinterpret_cast<int*>(pauseMenu + 0x50);
    return HandleOptMouseHitTest(
        true, g_pauseOptCat, sel, pt,
        nRows, items, rowTops, rowH,
        minX, maxX, valXScreen, rightBoundScreen,
        scrollM.scrollable ? &scrollM : nullptr
    );
}

static void __declspec(naked) hk_pauseP1HitTest() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call PauseP1HitTest_Impl
        add esp, 8
        ret 12
    }
}

static void __declspec(naked) hk_pauseP1HitCmp() {
    __asm {
        push ecx
        push edx
        push eax
        call GetPauseOptRowCount
        mov ecx, eax
        pop eax
        cmp eax, ecx
        pop edx
        pop ecx
        jl hit_next
        mov eax, 0x4acfe6
        jmp eax
    hit_next:
        mov eax, 0x4acfa0
        jmp eax
    }
}

static void __cdecl PauseUpdateSwipe_Impl(uint8_t* pm) {
    int page = *reinterpret_cast<int*>(pm + 0x44);
    int& scrollX = *reinterpret_cast<int*>(pm + 0x4c);
    if (page != 0 && scrollX < kMenuWideW) {
        scrollX += 0x44;
    } else if (page == 0 && scrollX > 0) {
        scrollX -= 0x44;
    }
    if (scrollX < 0) scrollX = 0;
    else if (scrollX > kMenuWideW) scrollX = kMenuWideW;

    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int subStride = kMenuWideW;
    int targetSub = GetOptCategoryDepth(g_pauseOptCat) * subStride;
    if (g_pauseSubSwipeX < targetSub) {
        g_pauseSubSwipeX += 0x44;
        if (g_pauseSubSwipeX > targetSub) g_pauseSubSwipeX = targetSub;
    } else if (g_pauseSubSwipeX > targetSub) {
        g_pauseSubSwipeX -= 0x44;
        if (g_pauseSubSwipeX < targetSub) g_pauseSubSwipeX = targetSub;
    }

    if (page == 1 && *reinterpret_cast<int*>(pm + 4) >= kPauseOpenReadyTick && *reinterpret_cast<int*>(pm + 8) < 0 &&
        scrollX >= kMenuWideW && g_pauseSubSwipeX == targetSub) {
        int selRow = *reinterpret_cast<int*>(pm + 0x50);
        UpdateOptControlsPerFrame(
            true, g_pauseOptCat, selRow,
            basePt[0] + kPauseOptValRelX,
            basePt[0] + kMenuWideW - kMenuTextLeftPad
        );
    } else if (page != 1 && (g_optUi.popupInPause || g_optUi.dragInPause || g_optUi.uiScalePending)) {
        ResetOptUiState(true);
    }
}

static void __declspec(naked) hk_pauseUpdateSwipe() {
    __asm {
        push esi
        call PauseUpdateSwipe_Impl
        add esp, 4
        pop edi
        pop esi
        ret 4
    }
}

static void __cdecl PauseP1Action_Impl(uint8_t* pauseMenu) {
    uint8_t* sm = GetScreenMgr();
    bool isLr = (sm != nullptr && (sm[0xb3] != 0 || sm[0xb6] != 0));
    if (g_optUi.popupOpen && g_optUi.popupInPause) {
        if (isLr) {
            if (g_optUi.popupIsGrid) {
                SetMenuInputKeyboardMode(true);
                SyncOptPopupMousePos();
                g_optUi.popupNeedsInitialSync = false;
                g_optUi.popupSlotPressed = false;
                Game_PlaySfx(sm, 2);
                if (!g_optUi.popupSlotVisible) {
                    g_optUi.popupSlotVisible = true;
                } else {
                    StepHudPosGridPopup((sm[0xb3] != 0) ? -1 : 1, 0);
                }
            }
            return;
        }
        if (sm != nullptr && sm[0xc5] != 0) {
            SetMenuInputKeyboardMode(true);
            SyncOptPopupMousePos();
            if (!g_optUi.popupSlotVisible) {
                g_optUi.popupNeedsInitialSync = false;
                g_optUi.popupSlotPressed = false;
                g_optUi.popupSlotVisible = true;
                Game_PlaySfx(sm, 2);
                return;
            }
        }
        ApplyPopupChoice(g_optUi.popupItem, g_optUi.popupHighlight, 0xc);
        return;
    }
    if (g_optUi.suppressNextClickAction && !isLr) {
        g_optUi.suppressNextClickAction = false;
        return;
    }

    int row = *reinterpret_cast<int*>(pauseMenu + 0x50);
    OptItem items[kMaxOptRows];
    int cnt = GetOptItems(g_pauseOptCat, true, items);
    if (row < 0 || row >= cnt) return;
    OptItem item = items[row];
    int targetCat = GetOptTargetCategory(item);
    if (targetCat >= 0) {
        ResetOptUiState(true);
        g_pauseOptScroll.Reset();
        int curDepth = GetOptCategoryDepth(g_pauseOptCat);
        int nextDepth = GetOptCategoryDepth(targetCat);
        Game_PlaySfx(sm, 0xc);
        g_pauseSubRow[curDepth] = row;
        g_pauseOptCat = targetCat;
        g_pauseSubCatAtDepth[nextDepth] = targetCat;
        g_pauseSubRow[nextDepth] = 0;
        *reinterpret_cast<int*>(pauseMenu + 0x50) = 0;
        return;
    }
    if (item == OPT_BACK) {
        PauseP1Cancel_Impl(pauseMenu);
        return;
    }

    OptCtrlKind kind = GetOptCtrlKind(item);
    if (kind == CTRL_TOGGLE) {
        ExecuteOptToggle(item, 2);
    } else if (kind == CTRL_POPUP) {
        if (isLr) {
            StepPopupQuick(item, sm[0xb3] != 0, 2);
        } else {
            OpenPopupForRow(item, row, true);
        }
    } else if (kind == CTRL_SLIDER) {
        int dir = (sm != nullptr && sm[0xb3] != 0) ? -1 : 1;
        HandleSliderDirectionalPress(item, true, isLr, dir);
    }
}

static void __declspec(naked) hk_pausePage1Dispatch() {
    __asm {
        push esi
        call PauseP1Action_Impl
        add esp, 4
        pop esi
        pop ebx
        ret
    }
}

static void DrawPauseOptionsPane(int cat, int selRow, int xBase, int yBase, int slideY, int frame, int xOffset, bool isActivePane) {
    OptItem items[kMaxOptRows];
    int nRows = GetOptItems(cat, true, items);
    int paneLeft  = xBase + kMenuWideW + xOffset;
    int paneW     = kMenuWideW;
    int innerLeft = paneLeft + 2;
    int innerW    = paneW - 4;

    OptScrollMetrics scrollM{};
    ComputeOptScrollMetrics(true, cat, nRows, paneLeft, yBase + slideY, paneW, g_pauseOptScroll.renderY, &scrollM);
    if (scrollM.scrollable && isActivePane) {
        AdvanceOptScrollRenderY(g_pauseOptScroll, scrollM.maxScroll);
        ComputeOptScrollMetrics(true, cat, nRows, paneLeft, yBase + slideY, paneW, g_pauseOptScroll.renderY, &scrollM);
    }

    int rowH = scrollM.scrollable ? scrollM.rowH : ComputePauseOptRowH(yBase, nRows);
    int panelBodyH = scrollM.scrollable ? (scrollM.viewH + scrollM.backH) : (nRows * rowH);

    uint32_t whiteRgba = 0xffffffffu;
    Game_DrawQuad(innerLeft, yBase + slideY + 0x55, innerW, 0x20 + panelBodyH, &whiteRgba);
    uint32_t hdrBgRgba = 0xffcbcbcbu;
    Game_DrawQuad(innerLeft, yBase + slideY + 0x55, innerW, 0x20, &hdrBgRgba);

    const int labelX     = paneLeft + kMenuTextLeftPad;
    const int rightBound = scrollM.scrollable ? scrollM.rightBound : (paneLeft + kMenuWideW - kMenuTextLeftPad);
    const int valX       = paneLeft + kPauseOptValRelX;

    uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
    *pFontCol = 0xff3b3b3bu;
    EdgeWString hdrTmp;
    bool hdrFree = false;
    const EdgeWString* hdrWs = GetOptHeaderWstr(cat, &hdrTmp, &hdrFree);
    DrawTextAutoFit(hdrWs, labelX, yBase + slideY + 0x6b, 0x2000, 0x2000, 0, 0, 0x44, rightBound - labelX);
    if (hdrFree) hdrTmp.free_if_heap();

    uint32_t rawRainbowRgb = GetSmoothSlowMenuRainbow(frame + 3);
    uint32_t rainbowRgb = isActivePane
        ? ApplyMenuSlotRainbowStyle(rawRainbowRgb)
        : Game_ColorLerp(0xffffffu, rawRainbowRgb, 25);
    uint32_t rainbowRgba = RgbToRgbaOpaque(rainbowRgb);
    const void* dividerCol = reinterpret_cast<const void*>(0x5f93a4);

    auto drawPauseRow = [&](int row, int divAbsY, int rH) {
        int rDy = (kPauseOptRowH - rH) / 2;
        Game_DrawQuad(paneLeft, divAbsY, paneW, 1, dividerCol);

        *pFontCol = 0xff3b3b3bu;
        OptCtrlKind kind = GetOptCtrlKind(items[row]);
        bool hasIndicator = (kind == CTRL_TOGGLE || kind == CTRL_POPUP || kind == CTRL_SLIDER);
        int lblTxtAbsY = divAbsY + 0x1a - rDy;
        int valTxtAbsY = hasIndicator ? (divAbsY + 0x15 - rDy) : (divAbsY + 0x1a - rDy);

        EdgeWString lblTmp, valTmp;
        bool lblFree = false, valFree = false;
        const EdgeWString* lblWs = GetOptLabelWstr(items[row], &lblTmp, &lblFree);
        const EdgeWString* valWs = GetOptValueWstr(items[row], &valTmp, &valFree);
        bool hasArrow = IsOptSubmenuItem(items[row]);

        uint32_t bgRgb = (selRow == row) ? rainbowRgb : 0xffffffu;
        uint32_t fgRgb = 0x3b3b3bu;

        int lblMaxW = (valWs != nullptr) ? ((valX - kOptColGap) - labelX)
                                         : (hasArrow ? ((rightBound - 16) - labelX) : (rightBound - labelX));
        DrawTextAutoFit(lblWs, labelX, lblTxtAbsY, 0x2000, 0x2000, 0, 0, 0x44, lblMaxW);
        if (valWs != nullptr) {
            DrawOptColSeparator(valX, divAbsY + 1, rH, bgRgb, fgRgb, selRow == row);
            DrawTextAutoFit(valWs, valX, valTxtAbsY, 0x2000, 0x2000, 0, 0, 0x44, rightBound - valX);
        } else if (hasArrow) {
            Game_DrawText(&g_wstrSubmenuArrow, rightBound, lblTxtAbsY, 0x2000, 0x2000, 0, 0, 0x48);
        }
        if (lblFree) lblTmp.free_if_heap();
        if (valFree) valTmp.free_if_heap();

        if (hasIndicator) {
            uint32_t activeRgba  = RgbToRgbaOpaque(fgRgb);
            uint32_t dimRgba     = RgbToRgbaOpaque(LerpRgb(bgRgb, fgRgb, 0.32f));
            uint32_t defMarkRgba = RgbToRgbaOpaque(LerpRgb(bgRgb, fgRgb, 0.72f));
            int indY = divAbsY + (std::max)(0x16, 0x1d - (kPauseOptRowH - rH));
            DrawOptRowControlIndicator(items[row], valX, rightBound, indY, activeRgba, dimRgba, defMarkRgba);
        }
    };

    if (!scrollM.scrollable) {
        if (selRow >= 0 && selRow < nRows) {
            Game_DrawQuad(innerLeft, yBase + slideY + 0x76 + selRow * rowH, innerW, rowH, &rainbowRgba);
        }
        for (int row = 0; row < nRows; ++row) {
            drawPauseRow(row, yBase + slideY + 0x75 + row * rowH, rowH);
        }
        Game_DrawQuad(paneLeft, yBase + slideY + 0x75 + nRows * rowH, paneW, 1, dividerCol);

        if (isActivePane && IsMenuRenderInteractive() && selRow >= 0 && selRow < nRows) {
            Game_DrawRainbowRectBorder(
                frame, innerLeft, yBase + slideY + 0x76 + selRow * rowH, innerW, rowH, 2, 255
            );
        }
    } else {
        int scrollInnerW = scrollM.hasScrollbar ? (scrollM.sbX - 2 - innerLeft) : innerW;
        {
            ScopedUiScissor clip(innerLeft, scrollM.listTop, scrollInnerW, scrollM.viewH);
            if (!clip.empty) {
                ScopedUiMatrixTranslate scrollMat(0.0f, g_pauseOptScroll.renderY);
                if (selRow >= 0 && selRow < scrollM.nScrollRows) {
                    int hlY = scrollM.listTop + selRow * scrollM.stride + 1;
                    Game_DrawQuad(innerLeft, hlY, scrollInnerW, rowH, &rainbowRgba);
                }
                for (int row = 0; row < scrollM.nScrollRows; ++row) {
                    int divAbsY = scrollM.listTop + row * scrollM.stride;
                    float visTop = static_cast<float>(divAbsY) - g_pauseOptScroll.renderY;
                    float visBot = static_cast<float>(divAbsY + rowH) - g_pauseOptScroll.renderY;
                    if (visBot <= static_cast<float>(scrollM.listTop) || visTop >= static_cast<float>(scrollM.listBottom)) {
                        continue;
                    }
                    drawPauseRow(row, divAbsY, rowH);
                }
                if (isActivePane && IsMenuRenderInteractive() && selRow >= 0 && selRow < scrollM.nScrollRows) {
                    Game_DrawRainbowRectBorder(
                        frame, innerLeft, scrollM.listTop + selRow * scrollM.stride + 1, scrollInnerW, rowH, 2, 255
                    );
                }
            }
        }
        Game_DrawQuad(paneLeft, scrollM.listTop, paneW, 1, dividerCol);
        if (scrollM.hasScrollbar) {
            DrawOptScrollbar(scrollM, 100);
        }
        if (selRow == scrollM.backIdx) {
            Game_DrawQuad(innerLeft, scrollM.backTop + 1, innerW, scrollM.backH, &rainbowRgba);
        }
        drawPauseRow(scrollM.backIdx, scrollM.backTop, scrollM.backH);
        Game_DrawQuad(paneLeft, scrollM.backTop + scrollM.backH, paneW, 1, dividerCol);
        if (isActivePane && IsMenuRenderInteractive() && selRow == scrollM.backIdx) {
            Game_DrawRainbowRectBorder(
                frame, innerLeft, scrollM.backTop + 1, innerW, scrollM.backH, 2, 255
            );
        }
    }
}

static void __cdecl RenderPauseOptionsBody_Impl(uint8_t* ebpFrame, int slideY) {
    int xBase = *reinterpret_cast<int*>(ebpFrame - 0x48);
    int yBase = *reinterpret_cast<int*>(ebpFrame - 0x44);
    int frame = *reinterpret_cast<int*>(ebpFrame - 0x54);
    uint8_t* pauseMenu = *reinterpret_cast<uint8_t**>(ebpFrame - 0x58);
    int curSelRow = *reinterpret_cast<int*>(pauseMenu + 0x50);
    int scrollX = *reinterpret_cast<int*>(pauseMenu + 0x4c);
    void* mstack = *reinterpret_cast<void**>(ebpFrame - 0x50);

    int subStride = kMenuWideW;

    float subSwipeX = static_cast<float>(g_pauseSubSwipeX);
    if (g_pauseSubSwipeX != g_pauseSubSwipePrevX) {
        subSwipeX = static_cast<float>(g_pauseSubSwipePrevX)
            + static_cast<float>(g_pauseSubSwipeX - g_pauseSubSwipePrevX) * g_uiAlpha;
    }

    if (subSwipeX > 0.0f) {
        reinterpret_cast<void(__thiscall*)(void*)>(0x41f750)(mstack);
        float mat[16] = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            -subSwipeX, 0.0f, 0.0f, 1.0f
        };
        reinterpret_cast<void(__thiscall*)(void*, const float*)>(0x41f520)(mstack, mat);
    }

    int activeDepth = GetOptCategoryDepth(g_pauseOptCat);
    for (int d = 0; d < 3; ++d) {
        float paneStart = static_cast<float>(d * subStride);
        float paneEnd = static_cast<float>((d + 1) * subStride);
        if (subSwipeX < paneEnd && (subSwipeX + static_cast<float>(subStride)) > paneStart) {
            int paneSel = (activeDepth == d) ? curSelRow : g_pauseSubRow[d];
            DrawPauseOptionsPane(g_pauseSubCatAtDepth[d], paneSel, xBase, yBase, slideY, frame, d * subStride, activeDepth == d);
        }
    }
    if (subSwipeX > 0.0f) {
        reinterpret_cast<void(__thiscall*)(void*)>(0x41f610)(mstack);
    }

    if (g_optUi.popupOpen && g_optUi.popupInPause && g_optUi.popupRow >= 0) {
        int xOffset = activeDepth * subStride;
        int popNRows = GetOptRowCount(g_pauseOptCat, true);
        int paneLeft = xBase + kMenuWideW + xOffset;
        OptScrollMetrics popM{};
        ComputeOptScrollMetrics(true, g_pauseOptCat, popNRows, paneLeft, yBase + slideY, kMenuWideW, g_pauseOptScroll.renderY, &popM);

        int popRowH = popM.scrollable
            ? ((g_optUi.popupRow == popM.backIdx) ? popM.backH : popM.rowH)
            : ComputePauseOptRowH(yBase, popNRows);
        int popRightBound = (popM.scrollable ? popM.rightBound : (xBase + (2 * kMenuWideW) - kMenuTextLeftPad + xOffset))
            - static_cast<int>(std::lround(subSwipeX));
        int popRowTopY = popM.scrollable
            ? ((g_optUi.popupRow == popM.backIdx)
                ? popM.backTop
                : (popM.listTop + g_optUi.popupRow * popM.stride - static_cast<int>(std::lround(g_pauseOptScroll.renderY))))
            : (yBase + slideY + 0x75 + g_optUi.popupRow * popRowH);
        uint32_t rainbowRgb = GetSmoothSlowMenuRainbow(frame + 3);
        DrawOptPopupOverlay(g_optUi.popupItem, popRightBound, popRowTopY, popRowH, true, scrollX, rainbowRgb);
    }
}

static void __declspec(naked) hk_renderPauseOptionsBody() {
    __asm {
        pushad
        push esi
        push ebp
        call RenderPauseOptionsBody_Impl
        add esp, 8
        popad
        mov ecx, DWORD PTR [ebp - 0x50]
        mov eax, 0x4adf59
        jmp eax
    }
}


int __cdecl GetActiveOptionsCategory(bool inPause) {
    return inPause ? g_pauseOptCat : g_mainOptCat;
}

bool __cdecl IsOptionsPopupOpen(bool inPause) {
    return g_optUi.popupOpen && g_optUi.popupInPause == inPause;
}

bool __cdecl IsOptionsSliderDragging(bool inPause) {
    return g_optUi.dragActive && g_optUi.dragInPause == inPause;
}

bool __cdecl IsOptionsScrollbarDragging(bool inPause) {
    return GetOptScrollState(inPause).dragActive;
}

void __cdecl OnOptionsMouseWheel(int32_t wheelDelta) {
    if (wheelDelta == 0) return;
    const uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (state == 9u && IsOptCategoryScrollable(g_mainOptCat)) {
        g_optWheelAccum.fetch_add(wheelDelta, std::memory_order_acq_rel);
    } else if (state == 0x12u && IsOptCategoryScrollable(g_pauseOptCat)) {
        g_optWheelAccum.fetch_add(wheelDelta, std::memory_order_acq_rel);
    }
}

uint32_t __cdecl GetOptionsScrollRevision(bool inPause) {
    return GetOptScrollState(inPause).revision;
}

bool __cdecl IsOptionsMenuReadyForHover(const uint8_t* menuObj, bool inPause) {
    if (menuObj == nullptr) return false;
    int enterFrames = *reinterpret_cast<const int*>(menuObj + 4);
    int exitTimer   = *reinterpret_cast<const int*>(menuObj + 8);
    if (exitTimer >= 0) return false;
    if (!inPause) {
        return enterFrames >= 8;
    }
    if (enterFrames < kPauseOpenReadyTick) return false;
    int page    = *reinterpret_cast<const int*>(menuObj + 0x44);
    int scrollX = *reinterpret_cast<const int*>(menuObj + 0x4c);
    if (page != 1 || scrollX < kMenuWideW) return false;
    return g_pauseSubSwipeX == GetOptCategoryDepth(g_pauseOptCat) * kMenuWideW;
}

int __cdecl HitTestOptionsSlot(bool inPause, int mx, int my) {
    int basePt[2] = {0, 0};
    GetMenuBasePt_Impl(basePt);
    int menuW = *reinterpret_cast<const int*>(0x589ddc);
    int cat = inPause ? g_pauseOptCat : g_mainOptCat;
    int nRows = GetOptRowCount(cat, inPause);
    if (nRows <= 0) return -1;

    const int pauseShiftY = inPause ? GetPauseContentShiftY() : 0;
    OptScrollState& scrollSt = GetOptScrollState(inPause);
    OptScrollMetrics scrollM{};
    ComputeOptScrollMetrics(inPause, cat, nRows, basePt[0], basePt[1] + pauseShiftY, menuW, scrollSt.renderY, &scrollM);

    if (scrollM.scrollable) {
        int paneW = inPause ? kMenuWideW : menuW;
        int minX = basePt[0] + 2;
        int maxX = basePt[0] + paneW - 2;
        if (mx < minX || mx >= maxX) return -1;
        if (scrollM.hasScrollbar && mx >= scrollM.sbX - 2 && mx <= scrollM.sbX + scrollM.sbW + 2 &&
            my >= scrollM.listTop && my < scrollM.listBottom) {
            return -1;
        }
        int backTop = scrollM.backTop - scrollM.slotPad;
        if (my >= backTop && my < backTop + scrollM.backH + 2 * scrollM.slotPad) {
            return scrollM.backIdx;
        }
        if (scrollM.hasScrollbar && mx >= scrollM.sbX - 2) return -1;
        if (my < scrollM.listTop || my >= scrollM.listBottom) return -1;
        int scrollOff = static_cast<int>(std::lround(scrollSt.renderY));
        for (int row = 0; row < scrollM.nScrollRows; ++row) {
            int top = scrollM.listTop + row * scrollM.stride - scrollOff - scrollM.slotPad;
            if (my >= top && my < top + scrollM.rowH + 2 * scrollM.slotPad) return row;
        }
        return -1;
    }

    if (!inPause) {
        int minX = basePt[0] + 2;
        int maxX = basePt[0] + menuW - 2;
        if (mx < minX || mx >= maxX) return -1;
        int virtH = reinterpret_cast<int(__cdecl*)()>(0x496060)();
        int stride = 0x32;
        int backTopRel = 0;
        int rowH = kMainOptRowH;
        ComputeMainOptLayout(nRows, virtH, &stride, &backTopRel, &rowH);
        int backIdx = nRows - 1;
        int slotPad = (std::max)(0, (stride - rowH) / 2);
        for (int row = 0; row < nRows; ++row) {
            int top = basePt[1] + ((row == backIdx) ? backTopRel : (0x56 + stride * row)) - slotPad;
            if (my >= top && my < top + rowH + 2 * slotPad) return row;
        }
        return -1;
    }

    int minX = basePt[0] + 2;
    int maxX = basePt[0] + kMenuWideW - 2;
    if (mx < minX || mx >= maxX) return -1;
    int rowH = ComputePauseOptRowH(basePt[1], nRows);
    for (int row = 0; row < nRows; ++row) {
        int top = basePt[1] + 0x75 + pauseShiftY + row * rowH;
        if (my >= top && my < top + rowH) return row;
    }
    return -1;
}

} // namespace edgemod

void RegisterOptionsPauseMenu() {
    using namespace edgemod;

    // 3. Nested PauseMenu Page 1 (state 0x12)
    {
        static const uint8_t exPEnter[9] = {0x8b, 0x46, 0x44, 0x89, 0x5e, 0x50, 0x89, 0x46, 0x48};
        RegRelJmp(0x4acae1, exPEnter, 9, 5, &hk_pauseEnterP1, 0x90, 0x4acaf3);

        static const uint8_t exPCancel[8] = {0x8b, 0x0d, 0x80, 0x90, 0x5f, 0x00, 0x6a, 0x0b};
        RegRelJmp(0x4acb6d, exPCancel, 8, 5, &hk_pauseP1Cancel, 0x90, 0x4acb88);

        static const uint8_t exPAdj[8] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x85, 0xc0};
        RegRelJmp(0x4acbb0, exPAdj, 8, 5, &hk_pauseIsAdj, 0x90, 0x4acbc8);

        static const uint8_t exPUp[9] = {0xff, 0x4e, 0x50, 0x0f, 0x89, 0x24, 0x01, 0x00, 0x00};
        RegRelJmp(0x4acc66, exPUp, 9, 5, &hk_pauseP1Up, 0x90, 0x4acc76);

        static const uint8_t exPDn[7] = {0x01, 0x7e, 0x50, 0x83, 0x7e, 0x50, 0x06};
        RegRelJmp(0x4accb7, exPDn, 7, 5, &hk_pauseP1Down, 0x90, 0x4acccb);

        static const uint8_t exPHitEntry[6] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x18};
        RegRelJmp(0x4acf60, exPHitEntry, 6, 5, &hk_pauseP1HitTest, 0x90);

        static const uint8_t exPHit[5] = {0x83, 0xf8, 0x06, 0x7c, 0xba};
        RegRelJmp(0x4acfe1, exPHit, 5, 5, &hk_pauseP1HitCmp, 0x90, 0x4acfe6);

        static const uint8_t exPSwipe[7] = {0x8b, 0x46, 0x44, 0x85, 0xc0, 0x74, 0x17};
        RegRelJmp(0x4acdd7, exPSwipe, 7, 5, &hk_pauseUpdateSwipe, 0x90, 0x4ace23);

        const uint8_t exDisp[19] = {
            0x8b, 0x46, 0x50, 0x83, 0xf8, 0x05, 0x0f, 0x87, 0x7c, 0x01, 0x00, 0x00, 0xff, 0x24, 0x85, 0x14, 0xcb, 0x4a, 0x00
        };
        RegRelJmp(0x4ac989, exDisp, 19, 19, &hk_pausePage1Dispatch, 0xCC);

        static const uint8_t exPRen[10] = {0x8b, 0x45, 0xbc, 0x8d, 0x55, 0xc0, 0x52, 0x8b, 0x55, 0xb8};
        RegRelJmp(0x4ad519, exPRen, 10, 5, &hk_renderPauseOptionsBody, 0x90, 0x4adf53);

    }
}
