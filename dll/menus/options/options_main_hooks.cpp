#include "menus/options/options_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

EDGE_STATIC_WSTR(g_wstrSubmenuArrow, ">");

// --- Main OptionsMenu (state 9) hooks ---
static PreviewHoverKind OptItemToPreviewHoverKind(OptItem item) {
    switch (item) {
    case OPT_PREVIEW_LEVEL:           return PREVIEW_HOVER_LEVEL;
    case OPT_EDGE_TIMER:              return PREVIEW_HOVER_EDGE_TIMER;
    case OPT_COLOR_THEME:             return PREVIEW_HOVER_THEME;
    case OPT_THEME_TERRAIN:           return PREVIEW_HOVER_TERRAIN;
    case OPT_THEME_WALL_GRADIENT:     return PREVIEW_HOVER_WALL_GRADIENT;
    case OPT_THEME_PLANETS:           return PREVIEW_HOVER_PLANETS;
    case OPT_THEME_STARS:             return PREVIEW_HOVER_STARS;
    case OPT_THEME_PLAYER_CUBE:       return PREVIEW_HOVER_PLAYER_CUBE;
    case OPT_THEME_DARK_CUBE:         return PREVIEW_HOVER_DARK_CUBE;
    case OPT_THEME_HINT_GHOST:        return PREVIEW_HOVER_HINT_GHOST;
    case OPT_CUBE_DISTORTION:         return PREVIEW_HOVER_CUBE_DISTORTION;
    case OPT_CUBE_SHATTER:            return PREVIEW_HOVER_CUBE_SHATTER;
    case OPT_OVERLAP_EFFECT:          return PREVIEW_HOVER_OVERLAP_EFFECT;
    case OPT_THEME_PRISMS:            return PREVIEW_HOVER_PRISMS;
    case OPT_THEME_MOVING_PLATFORMS:  return PREVIEW_HOVER_MOVING_PLATFORMS;
    case OPT_THEME_PLATFORM_BORDERS:  return PREVIEW_HOVER_PLATFORM_BORDERS;
    case OPT_THEME_FALLING_PLATFORMS: return PREVIEW_HOVER_FALLING_PLATFORMS;
    case OPT_THEME_BUMPERS:           return PREVIEW_HOVER_BUMPERS;
    case OPT_THEME_SWITCHES:          return PREVIEW_HOVER_SWITCHES;
    case OPT_THEME_HINT_TILE:         return PREVIEW_HOVER_HINT_TILE;
    case OPT_THEME_SHRINKERS:         return PREVIEW_HOVER_SHRINKERS;
    case OPT_FINISH_PLATFORM:         return PREVIEW_HOVER_FINISH_PLATFORM;
    case OPT_FINISH_EFFECT:           return PREVIEW_HOVER_FINISH_EFFECT;
    case OPT_GHOST_PB:                return PREVIEW_HOVER_GHOST_PB;
    case OPT_GHOST_ANY_PCT:           return PREVIEW_HOVER_GHOST_ANY_PCT;
    case OPT_GHOST_100_PCT:           return PREVIEW_HOVER_GHOST_100_PCT;
    case OPT_GHOST_EDGE_TIMER:        return PREVIEW_HOVER_GHOST_EDGE_TIMER;
    default:                          return PREVIEW_HOVER_NONE;
    }
}

static void SyncMainOptionsGraphicsPreview(const uint8_t* optionsMenu) {
    bool inMainGhost = (g_mainOptCat == OPT_CAT_GHOST);
    bool inMainGraphics = (g_mainOptCat == OPT_CAT_GRAPHICS || g_mainOptCat == OPT_CAT_CUSTOMIZE_THEME || inMainGhost);
    if (!inMainGraphics || optionsMenu == nullptr) {
        SetGraphicsPreviewHoverState(false, PREVIEW_HOVER_NONE, false, PREVIEW_HOVER_NONE, false, -1, false);
        return;
    }
    int enterFrames = *reinterpret_cast<const int*>(optionsMenu + 4);
    int exitTimer   = *reinterpret_cast<const int*>(optionsMenu + 8);
    int selRow      = *reinterpret_cast<const int*>(optionsMenu + 0x10);
    bool popupOpen  = (g_optUi.popupOpen && !g_optUi.popupInPause);
    PreviewHoverKind popupKind = popupOpen ? OptItemToPreviewHoverKind(g_optUi.popupItem) : PREVIEW_HOVER_NONE;
    PreviewHoverKind hoveredKind = PREVIEW_HOVER_NONE;
    if (popupOpen) {
        hoveredKind = popupKind;
    } else if (enterFrames >= 8 && exitTimer < 0 && IsCurrentMenuSlotVisible()) {
        OptItem items[kMaxOptRows];
        int nRows = GetOptItems(g_mainOptCat, false, items);
        if (selRow >= 0 && selRow < nRows) {
            hoveredKind = OptItemToPreviewHoverKind(items[selRow]);
        }
    }
    SetGraphicsPreviewHoverState(
        true, hoveredKind, popupOpen, popupKind, g_optUi.popupSlotVisible, g_optUi.popupHighlight, inMainGhost
    );
}

static void __cdecl OptionsOnEnter_Impl(uint8_t* optionsMenu) {
    reinterpret_cast<void(__thiscall*)(void*)>(0x495ed0)(optionsMenu);
    ResetOptUiState(false);
    g_mainOptScroll.Reset();
    g_mainOptPendingReturnCat = -1;
    g_mainOptCat = OPT_CAT_ROOT;
    SetGraphicsPreviewHoverState(false, PREVIEW_HOVER_NONE, false, PREVIEW_HOVER_NONE, false, -1);
    UnloadGraphicsPreviewIfActive();
    *reinterpret_cast<int*>(optionsMenu + 0x10) = 0;
}

static void __declspec(naked) hk_optOnEnter() {
    __asm {
        push ecx
        call OptionsOnEnter_Impl
        add esp, 4
        ret
    }
}

static int __cdecl OptionsHitTest_Impl(uint8_t* optionsMenu, const int* pt) {
    if (*reinterpret_cast<int*>(optionsMenu + 4) < 8 || *reinterpret_cast<int*>(optionsMenu + 8) >= 0) {
        return -1;
    }
    int basePt[2] = {0, 0};
    reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
    int virtH = reinterpret_cast<int(__cdecl*)()>(0x496060)();
    int menuW = *reinterpret_cast<const int*>(0x589ddc);
    OptItem items[kMaxOptRows];
    int nRows = GetOptItems(g_mainOptCat, false, items);
    int backIdx = nRows - 1;

    OptScrollMetrics scrollM{};
    ComputeOptScrollMetrics(false, g_mainOptCat, nRows, basePt[0], basePt[1], menuW, g_mainOptScroll.renderY, &scrollM);

    int minX = basePt[0] + 2;
    int maxX = basePt[0] + menuW - 2;
    int valXScreen = basePt[0] + kMainOptValRelX;
    int rightBoundScreen = scrollM.scrollable ? scrollM.rightBound : (basePt[0] + menuW - kMenuTextLeftPad);
    int rowTops[kMaxOptRows];
    int hitRowH = 0;

    if (scrollM.scrollable) {
        int scrollOff = static_cast<int>(std::lround(g_mainOptScroll.renderY));
        for (int row = 0; row < nRows; ++row) {
            int yPos = (row == backIdx) ? scrollM.backTop : (scrollM.listTop + scrollM.stride * row - scrollOff);
            rowTops[row] = yPos - scrollM.slotPad;
        }
        hitRowH = scrollM.rowH + 2 * scrollM.slotPad;
    } else {
        int stride = 0x32;
        int backTopRel = 0;
        int rowH = kMainOptRowH;
        ComputeMainOptLayout(nRows, virtH, &stride, &backTopRel, &rowH);
        int slotPad = (std::max)(0, (stride - rowH) / 2);
        for (int row = 0; row < nRows; ++row) {
            int yRel = (row == backIdx) ? backTopRel : (0x56 + stride * row);
            rowTops[row] = basePt[1] + yRel - slotPad;
        }
        hitRowH = rowH + 2 * slotPad;
    }

    int& sel = *reinterpret_cast<int*>(optionsMenu + 0x10);
    return HandleOptMouseHitTest(
        false, g_mainOptCat, sel, pt,
        nRows, items, rowTops, hitRowH,
        minX, maxX, valXScreen, rightBoundScreen,
        scrollM.scrollable ? &scrollM : nullptr
    );
}

static void __declspec(naked) hk_optHitTest() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call OptionsHitTest_Impl
        add esp, 8
        ret 4
    }
}

static void __cdecl OptionsCancel_Impl(uint8_t* optionsMenu) {
    if (*reinterpret_cast<int*>(optionsMenu + 8) >= 0) return;
    Game_PlaySfx(GetScreenMgr(), 0xb);
    if (g_optUi.popupOpen && !g_optUi.popupInPause) {
        CloseOptPopup();
        return;
    }
    ResetOptUiState(true);
    int parentCat = GetOptParentCategory(g_mainOptCat);
    if (parentCat >= 0) {
        g_mainOptPendingReturnCat = parentCat;
        *reinterpret_cast<int*>(optionsMenu + 4) = 8;
        *reinterpret_cast<int*>(optionsMenu + 8) = 8;
        *reinterpret_cast<int*>(optionsMenu + 0xc) = 2; // vanilla fade-out style (no flash/slide)
        return;
    }
    reinterpret_cast<void(__thiscall*)(void*, int)>(0x495f10)(optionsMenu, 2);
}

static void __declspec(naked) hk_optOnCancel() {
    __asm {
        push ecx
        call OptionsCancel_Impl
        add esp, 4
        ret
    }
}

static uint32_t __cdecl OptionsIsAdj_Impl(int row) {
    OptItem items[kMaxOptRows];
    int cnt = GetOptItems(g_mainOptCat, false, items);
    if (row < 0 || row >= cnt) return 0;
    return IsOptItemAdjustable(items[row]) ? 1u : 0u;
}

static void __declspec(naked) hk_optIsAdj() {
    __asm {
        push ecx
        push edx
        push DWORD PTR [esp + 12]
        call OptionsIsAdj_Impl
        add esp, 4
        pop edx
        pop ecx
        ret 4
    }
}

static void __cdecl OptionsAction_Impl(uint8_t* optionsMenu) {
    if (*reinterpret_cast<int*>(optionsMenu + 8) >= 0) return;
    uint8_t* sm = GetScreenMgr();
    bool isLr = (sm != nullptr && (sm[0xb3] != 0 || sm[0xb6] != 0));
    if (g_optUi.popupOpen && !g_optUi.popupInPause) {
        if (!isLr) {
            ApplyPopupChoice(g_optUi.popupItem, g_optUi.popupHighlight, 0xc);
        }
        return;
    }
    if (g_optUi.suppressNextClickAction && !isLr) {
        g_optUi.suppressNextClickAction = false;
        return;
    }

    int row = *reinterpret_cast<int*>(optionsMenu + 0x10);
    OptItem items[kMaxOptRows];
    int cnt = GetOptItems(g_mainOptCat, false, items);
    if (row < 0 || row >= cnt) return;
    OptItem item = items[row];
    int targetCat = GetOptTargetCategory(item);
    if (targetCat >= 0) {
        ResetOptUiState(true);
        Game_PlaySfx(sm, 0xc);
        *reinterpret_cast<int*>(optionsMenu + 4) = 8;
        *reinterpret_cast<int*>(optionsMenu + 8) = 8;
        *reinterpret_cast<int*>(optionsMenu + 0xc) = kOptCatEnterBase + targetCat;
        return;
    }
    if (item == OPT_BACK) {
        OptionsCancel_Impl(optionsMenu);
        return;
    }

    OptCtrlKind kind = GetOptCtrlKind(item);
    if (kind == CTRL_TOGGLE) {
        ExecuteOptToggle(item, 2);
    } else if (kind == CTRL_POPUP) {
        if (isLr) {
            StepPopupQuick(item, sm[0xb3] != 0, 2);
        } else {
            OpenPopupForRow(item, row, false);
        }
    } else if (kind == CTRL_CONFIRM_POPUP) {
        if (!isLr) {
            OpenPopupForRow(item, row, false);
        }
    } else if (kind == CTRL_SLIDER) {
        int dir = (sm != nullptr && sm[0xb3] != 0) ? -1 : 1;
        HandleSliderDirectionalPress(item, false, isLr, dir);
    }
}

static void __declspec(naked) hk_optOnAction() {
    __asm {
        push ecx
        call OptionsAction_Impl
        add esp, 4
        ret
    }
}

static void __cdecl OptionsUpdate_Impl(uint8_t* optionsMenu, float dt) {
    int& enterFrames = *reinterpret_cast<int*>(optionsMenu + 4);
    int& exitTimer = *reinterpret_cast<int*>(optionsMenu + 8);
    int& selRow = *reinterpret_cast<int*>(optionsMenu + 0x10);

    if (enterFrames >= 8 && exitTimer < 0) {
        uint8_t* sm = GetScreenMgr();
        int nRows = GetOptRowCount(g_mainOptCat, false);
        if (g_optUi.popupOpen && !g_optUi.popupInPause) {
            if (sm[0xad] != 0) {
                SetMenuInputKeyboardMode(true);
                SyncOptPopupMousePos();
                g_optUi.popupNeedsInitialSync = false;
                g_optUi.popupSlotPressed = false;
                Game_PlaySfx(sm, 2);
                if (!g_optUi.popupSlotVisible) {
                    g_optUi.popupSlotVisible = true;
                } else if (g_optUi.popupIsGrid) {
                    StepHudPosGridPopup(0, -1);
                } else if (g_optUi.popupChoiceCount > 0) {
                    g_optUi.popupHighlight = (g_optUi.popupHighlight + g_optUi.popupChoiceCount - 1) % g_optUi.popupChoiceCount;
                }
            } else if (sm[0xb0] != 0) {
                SetMenuInputKeyboardMode(true);
                SyncOptPopupMousePos();
                g_optUi.popupNeedsInitialSync = false;
                g_optUi.popupSlotPressed = false;
                Game_PlaySfx(sm, 2);
                if (!g_optUi.popupSlotVisible) {
                    g_optUi.popupSlotVisible = true;
                } else if (g_optUi.popupIsGrid) {
                    StepHudPosGridPopup(0, 1);
                } else if (g_optUi.popupChoiceCount > 0) {
                    g_optUi.popupHighlight = (g_optUi.popupHighlight + 1) % g_optUi.popupChoiceCount;
                }
            } else if (g_optUi.popupIsGrid && (sm[0xb3] != 0 || sm[0xb6] != 0)) {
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
            } else if (sm[0xc8] != 0) {
                SetMenuInputKeyboardMode(true);
                SyncOptPopupMousePos();
                OptionsCancel_Impl(optionsMenu);
            } else if (sm[0xc5] != 0) {
                SetMenuInputKeyboardMode(true);
                SyncOptPopupMousePos();
                g_optUi.popupNeedsInitialSync = false;
                g_optUi.popupSlotPressed = false;
                if (!g_optUi.popupSlotVisible) {
                    g_optUi.popupSlotVisible = true;
                    Game_PlaySfx(sm, 2);
                } else {
                    ApplyPopupChoice(g_optUi.popupItem, g_optUi.popupHighlight, 0xc);
                }
            }
        } else {
            if (sm[0xad] != 0) {
                CommitPendingUiScale();
                Game_PlaySfx(sm, 2);
                if (--selRow < 0) selRow = nRows - 1;
                EnsureOptRowVisible(false, g_mainOptCat, selRow);
            } else if (sm[0xb0] != 0) {
                CommitPendingUiScale();
                Game_PlaySfx(sm, 2);
                if (++selRow >= nRows) selRow = 0;
                EnsureOptRowVisible(false, g_mainOptCat, selRow);
            } else {
                bool lr = (sm[0xb3] != 0 || sm[0xb6] != 0);
                if (lr && OptionsIsAdj_Impl(selRow) != 0) {
                    OptionsAction_Impl(optionsMenu);
                } else if (sm[0xc8] != 0) {
                    OptionsCancel_Impl(optionsMenu);
                } else if (sm[0xc5] != 0) {
                    OptionsAction_Impl(optionsMenu);
                }
            }
        }

        int basePt[2] = {0, 0};
        reinterpret_cast<void(__cdecl*)(int*)>(0x496030)(basePt);
        int menuW = *reinterpret_cast<const int*>(0x589ddc);
        UpdateOptControlsPerFrame(false, g_mainOptCat, selRow, basePt[0] + kMainOptValRelX, basePt[0] + menuW - kMenuTextLeftPad);
    }

    if (enterFrames < 8) {
        ++enterFrames;
    }
    int& exitDest = *reinterpret_cast<int*>(optionsMenu + 0xc);
    if (exitTimer >= 0 && exitDest >= kOptCatEnterBase) {
        if (exitTimer == 0) {
            ResetOptUiState(false);
            g_mainOptScroll.Reset();
            g_mainOptCat = exitDest - kOptCatEnterBase;
            selRow = 0;
            enterFrames = 0;
            exitTimer = -1;
            exitDest = 0;
            uint8_t* sm = GetScreenMgr();
            if (sm != nullptr) {
                *reinterpret_cast<uint32_t*>(sm + 0x54) = 2; // child fade-in from arrived header
            }
        } else {
            --exitTimer;
        }
    } else if (exitTimer >= 0 && g_mainOptPendingReturnCat >= 0) {
        if (exitTimer == 0) {
            ResetOptUiState(false);
            g_mainOptScroll.Reset();
            int prevCat = g_mainOptCat;
            int targetCat = g_mainOptPendingReturnCat;
            g_mainOptPendingReturnCat = -1;
            g_mainOptCat = targetCat;
            selRow = GetOptParentRowForCategory(prevCat, false);
            enterFrames = 0;
            exitTimer = -1;
            exitDest = 0;
            uint8_t* sm = GetScreenMgr();
            if (sm != nullptr) {
                *reinterpret_cast<uint32_t*>(sm + 0x54) = 0x0a; // parent return: slide bar down from header
            }
        } else {
            --exitTimer;
        }
    } else {
        reinterpret_cast<void(__thiscall*)(void*, float)>(0x495e70)(optionsMenu, dt);
    }
    SyncMainOptionsGraphicsPreview(optionsMenu);
}

static void __declspec(naked) hk_optUpdate() {
    __asm {
        push DWORD PTR [esp + 4]
        push ecx
        call OptionsUpdate_Impl
        add esp, 8
        ret 4
    }
}

static void __cdecl RenderMainOptionsBody_Impl(uint8_t* ebpFrame, uint32_t barOuterRgb) {
    uint8_t* menuObj = *reinterpret_cast<uint8_t**>(ebpFrame - 0x5c);
    int selRow = *reinterpret_cast<int*>(menuObj + 0x10);
    bool drawUnselected = (ebpFrame[-0x41] != 0);
    int xBase = *reinterpret_cast<int*>(ebpFrame - 0x4c);
    int yBase = *reinterpret_cast<int*>(ebpFrame - 0x48);
    uint32_t selRgb = *reinterpret_cast<uint32_t*>(ebpFrame - 0x50);
    uint32_t normRgb = *reinterpret_cast<uint32_t*>(ebpFrame - 0x64);
    uint32_t barInnerRgb = *reinterpret_cast<uint32_t*>(ebpFrame - 0x68);
    int barSlideY = *reinterpret_cast<int*>(ebpFrame - 0x60);

    OptItem items[kMaxOptRows];
    int nRows = GetOptItems(g_mainOptCat, false, items);
    int backIdx = nRows - 1;
    int virtH = reinterpret_cast<int(__cdecl*)()>(0x496060)();
    int menuW = *reinterpret_cast<const int*>(0x589ddc);

    OptScrollMetrics scrollM{};
    ComputeOptScrollMetrics(false, g_mainOptCat, nRows, xBase, yBase, menuW, g_mainOptScroll.renderY, &scrollM);
    if (scrollM.scrollable) {
        AdvanceOptScrollRenderY(g_mainOptScroll, scrollM.maxScroll);
        ComputeOptScrollMetrics(false, g_mainOptCat, nRows, xBase, yBase, menuW, g_mainOptScroll.renderY, &scrollM);
    }

    int stride = 0x32;
    int backTopRel = 0;
    int rowH = kMainOptRowH;
    if (scrollM.scrollable) {
        stride = scrollM.stride;
        rowH   = scrollM.rowH;
    } else {
        ComputeMainOptLayout(nRows, virtH, &stride, &backTopRel, &rowH);
    }
    int slotPad = scrollM.scrollable ? scrollM.slotPad : (std::max)(0, (stride - rowH) / 2);

    // Header text uses pre-computed RGBA at [ebp - 0x40]
    const int rightBound = scrollM.scrollable ? scrollM.rightBound : (xBase + menuW - kMenuTextLeftPad);
    const int labelX     = xBase + kMenuTextLeftPad;
    const int valX       = xBase + kMainOptValRelX;

    uint32_t hdrRgba = *reinterpret_cast<uint32_t*>(ebpFrame - 0x40);
    *reinterpret_cast<uint32_t*>(0x5f4268) = hdrRgba;
    EdgeWString hdrTmp;
    bool hdrFree = false;
    const EdgeWString* hdrWs = GetOptHeaderWstr(g_mainOptCat, &hdrTmp, &hdrFree);
    DrawTextAutoFit(hdrWs, labelX, yBase + 0xb, 0x2000, 0x2000, 1, 0, 4, rightBound - labelX);
    if (hdrFree) hdrTmp.free_if_heap();

    // Highlight bar
    uint32_t rawBarInnerRgb = barInnerRgb;
    uint32_t rawBarOuterRgb = barOuterRgb;
    uint32_t effBarInnerRgb = (barInnerRgb == 0xffffffu)
        ? 0xf4f4f4u
        : ((barInnerRgb == 0x808080u) ? barInnerRgb : ApplyMenuSlotRainbowStyle(barInnerRgb));
    uint32_t effBarOuterRgb = (barOuterRgb == barInnerRgb)
        ? effBarInnerRgb
        : barOuterRgb;

    auto drawRowHighlight = [&](int topY, int rH, int rowW) {
        if (effBarInnerRgb != effBarOuterRgb) {
            uint32_t outerRgba = RgbToRgbaOpaque(effBarOuterRgb);
            Game_DrawQuad(xBase + 2, topY - slotPad - 2, rowW, rH + 2 * slotPad + 4, &outerRgba);
            uint32_t innerRgba = RgbToRgbaOpaque(effBarInnerRgb);
            Game_DrawQuad(xBase + 4, topY - slotPad, rowW - 4, rH + 2 * slotPad, &innerRgba);
        } else {
            uint32_t fillRgba = RgbToRgbaOpaque(effBarInnerRgb);
            Game_DrawQuad(xBase + 2, topY - slotPad, rowW, rH + 2 * slotPad, &fillRgba);
        }
    };

    auto drawRowContent = [&](int row, int rowTopY, int rH) {
        if (selRow != row && !drawUnselected) return;
        uint32_t fgRgb = (selRow == row) ? selRgb : normRgb;
        uint32_t bgRgb = (selRow == row) ? effBarInnerRgb : 0xffffffu;
        uint32_t rgba = RgbToRgbaOpaque(fgRgb);
        *reinterpret_cast<uint32_t*>(ebpFrame - 0x40) = rgba;
        *reinterpret_cast<uint32_t*>(0x5f4268) = rgba;

        int rDy = (kMainOptRowH - rH) / 2;
        OptCtrlKind kind = GetOptCtrlKind(items[row]);
        bool hasIndicator = (kind == CTRL_TOGGLE || kind == CTRL_POPUP || kind == CTRL_SLIDER);
        int lblTextY = rowTopY + 0xc - rDy;
        int valTextY = hasIndicator ? (rowTopY + 0x7 - rDy) : (rowTopY + 0xc - rDy);

        EdgeWString lblTmp, valTmp;
        bool lblFree = false, valFree = false;
        const EdgeWString* lblWs = GetOptLabelWstr(items[row], &lblTmp, &lblFree);
        const EdgeWString* valWs = GetOptValueWstr(items[row], &valTmp, &valFree);
        bool hasArrow = IsOptSubmenuItem(items[row]);

        int lblMaxW = (valWs != nullptr) ? ((valX - kOptColGap) - labelX)
                                         : (hasArrow ? ((rightBound - 16) - labelX) : (rightBound - labelX));
        DrawTextAutoFit(lblWs, labelX, lblTextY, 0x2000, 0x2000, 1, 0, 0x14, lblMaxW);
        if (valWs != nullptr) {
            DrawOptColSeparator(valX, rowTopY, rH, bgRgb, fgRgb, selRow == row);
            DrawTextAutoFit(valWs, valX, valTextY, 0x2000, 0x2000, 1, 0, 0x14, rightBound - valX);
        } else if (hasArrow) {
            Game_DrawText(&g_wstrSubmenuArrow, rightBound, lblTextY, 0x2000, 0x2000, 1, 0, 0x18);
        }
        if (lblFree) lblTmp.free_if_heap();
        if (valFree) valTmp.free_if_heap();

        if (hasIndicator) {
            uint32_t activeRgba  = RgbToRgbaOpaque(fgRgb);
            uint32_t dimRgba     = RgbToRgbaOpaque(LerpRgb(bgRgb, fgRgb, 0.28f));
            uint32_t defMarkRgba = RgbToRgbaOpaque(LerpRgb(bgRgb, fgRgb, 0.65f));
            int indY = rowTopY + (std::max)(0x16, 0x20 - (kMainOptRowH - rH));
            DrawOptRowControlIndicator(items[row], valX, rightBound, indY, activeRgba, dimRgba, defMarkRgba);
        }
    };

    auto getRowTopY = [&](int row) -> int {
        int y = scrollM.scrollable
            ? ((row == backIdx) ? scrollM.backTop : (scrollM.listTop + stride * row))
            : (yBase + ((row == backIdx) ? backTopRel : (0x56 + stride * row)));
        if (selRow == row) y += barSlideY;
        return y;
    };

    if (!scrollM.scrollable) {
        if (selRow >= 0 && selRow < nRows) {
            drawRowHighlight(getRowTopY(selRow), rowH, menuW - 4);
        }
        for (int row = 0; row < nRows; ++row) {
            drawRowContent(row, getRowTopY(row), rowH);
        }
        if (IsMenuRenderInteractive() && selRow >= 0 && selRow < nRows) {
            Game_DrawRainbowRectBorder(
                GetCurrentMenuRenderFrame(),
                xBase + 2, getRowTopY(selRow) - slotPad, menuW - 4, rowH + 2 * slotPad, 2, 255
            );
        }
    } else {
        int scrollRowW = scrollM.hasScrollbar ? (scrollM.sbX - 2 - (xBase + 2)) : (menuW - 4);
        {
            ScopedUiScissor clip(xBase + 2, scrollM.listTop, scrollRowW, scrollM.viewH);
            if (!clip.empty) {
                ScopedUiMatrixTranslate scrollMat(0.0f, g_mainOptScroll.renderY);
                if (selRow >= 0 && selRow < scrollM.nScrollRows) {
                    drawRowHighlight(getRowTopY(selRow), rowH, scrollRowW);
                }
                for (int row = 0; row < scrollM.nScrollRows; ++row) {
                    int topY = getRowTopY(row);
                    float visTop = static_cast<float>(topY - slotPad) - g_mainOptScroll.renderY;
                    float visBot = static_cast<float>(topY + rowH + slotPad) - g_mainOptScroll.renderY;
                    if (visBot <= static_cast<float>(scrollM.listTop) || visTop >= static_cast<float>(scrollM.listBottom)) {
                        continue;
                    }
                    drawRowContent(row, topY, rowH);
                }
                if (IsMenuRenderInteractive() && selRow >= 0 && selRow < scrollM.nScrollRows) {
                    Game_DrawRainbowRectBorder(
                        GetCurrentMenuRenderFrame(),
                        xBase + 2, getRowTopY(selRow) - slotPad, scrollRowW, rowH + 2 * slotPad, 2, 255
                    );
                }
            }
        }
        if (scrollM.hasScrollbar && drawUnselected) {
            int sbFade = std::clamp((0xf4 - static_cast<int>(normRgb & 0xffu)) * 100 / (0xf4 - 0x80), 0, 100);
            DrawOptScrollbar(scrollM, sbFade);
        }
        if (selRow == backIdx) {
            drawRowHighlight(getRowTopY(backIdx), scrollM.backH, menuW - 4);
        }
        drawRowContent(backIdx, getRowTopY(backIdx), scrollM.backH);
        if (IsMenuRenderInteractive() && selRow == backIdx) {
            Game_DrawRainbowRectBorder(
                GetCurrentMenuRenderFrame(),
                xBase + 2, getRowTopY(backIdx) - slotPad, menuW - 4, scrollM.backH + 2 * slotPad, 2, 255
            );
        }
    }

    if (g_optUi.popupOpen && !g_optUi.popupInPause &&
        g_optUi.popupRow >= 0 && g_optUi.popupRow < nRows) {
        int popRow = g_optUi.popupRow;
        int popRowTopY = getRowTopY(popRow);
        if (scrollM.scrollable && popRow != backIdx) {
            popRowTopY -= static_cast<int>(std::lround(g_mainOptScroll.renderY));
        }
        int popRowH = (scrollM.scrollable && popRow == backIdx) ? scrollM.backH : rowH;
        uint32_t hiBarRgb = (rawBarInnerRgb == 0xffffffu) ? rawBarOuterRgb : rawBarInnerRgb;
        DrawOptPopupOverlay(g_optUi.popupItem, rightBound, popRowTopY, popRowH, false, 0, hiBarRgb);
    }
}

static void __declspec(naked) hk_renderMainOptionsBody() {
    __asm {
        add esp, 0x28
        pushad
        push ebx
        push ebp
        call RenderMainOptionsBody_Impl
        add esp, 8
        popad
        mov eax, 0x4b37a3
        jmp eax
    }
}


} // namespace edgemod

void RegisterOptionsMainMenu() {
    using namespace edgemod;

    // 1. Nested OptionsMenu (state 9): enter, hitTest, cancel, adjustable, action, update, render
    {
        static const uint8_t exEnter[8] = {0x56, 0x8b, 0xf1, 0xe8, 0xf8, 0x38, 0xfe, 0xff};
        RegRelJmp(0x4b25d0, exEnter, 8, 5, &hk_optOnEnter, 0x90, 0x4b25ef);

        static const uint8_t exHit[8] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x53, 0x56};
        RegRelJmp(0x4b25f0, exHit, 8, 5, &hk_optHitTest, 0x90, 0x4b2687);

        static const uint8_t exCancel[9] = {0x56, 0x8b, 0xf1, 0x8b, 0x0d, 0x80, 0x90, 0x5f, 0x00};
        RegRelJmp(0x4b2690, exCancel, 9, 5, &hk_optOnCancel, 0x90, 0x4b26aa);

        static const uint8_t exAdj[8] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x85, 0xc0};
        RegRelJmp(0x4b26b0, exAdj, 8, 5, &hk_optIsAdj, 0x90, 0x4b26c8);

        static const uint8_t exAct[9] = {0x56, 0x8b, 0xf1, 0x8b, 0x46, 0x10, 0x83, 0xf8, 0x06};
        RegRelJmp(0x4b26f0, exAct, 9, 5, &hk_optOnAction, 0x90, 0x4b278f);

        static const uint8_t exUpd[8] = {0x55, 0x8b, 0xec, 0x56, 0x8b, 0xf1, 0x83, 0x7e};
        RegRelJmp(0x4b27b0, exUpd, 8, 5, &hk_optUpdate, 0x90, 0x4b286a);

        static const uint8_t exRen[10] = {0x8b, 0x45, 0xc0, 0x6a, 0x08, 0xa3, 0x68, 0x42, 0x5f, 0x00};
        RegRelJmp(0x4b2d7b, exRen, 10, 5, &hk_renderMainOptionsBody, 0x90, 0x4b37a3);
    }
}
