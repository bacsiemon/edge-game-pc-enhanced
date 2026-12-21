#include "menus/options/options_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace edgemod {

namespace {

constexpr int    kTooltipScale     = 0x1800; // 1.5x crisp secondary text (matches category_buttons)
constexpr int    kTooltipExtraX    = 0;
constexpr int    kTooltipBorder    = 2;      // matches 2px #3b3b3b border of popups & rank panel
constexpr int    kTooltipPadX      = 12;
constexpr int    kTooltipPadY      = 10;
constexpr int    kTooltipLineGap   = 4;
constexpr int    kTooltipMaxCardW     = 272;
constexpr int    kTooltipPreviewMaxW  = 420; // wider 1-2 line banner when center-top docked over 3D preview
constexpr int    kTooltipMinCardW     = 96;
constexpr int    kTooltipMinAvailW    = 140;
constexpr int    kTooltipNotchSize    = 6;   // left protrusion outside cardX (outer half-height = 8)
constexpr int    kTooltipBorderGap    = 4;   // gap from menuRight (2px rainbow border) to notch tip
constexpr int    kTooltipPreviewTopY  = 12;
constexpr int    kTooltipPreviewPadX  = 10;
constexpr int    kTooltipScreenPad    = 8;

uint8_t* GetOptionsSubForState(uint32_t expectedState) {
    uint32_t expectedVtbl = (expectedState == 0x12u) ? 0x58cf44u : 0x58d24cu;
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

const wchar_t* GetGhostStyleChoiceTooltip(int idx) {
    switch (idx) {
    case 0: return L"Hide this ghost.";
    case 1: return L"Translucent ghost cube.";
    case 2: return L"Opaque cube.";
    case 3: return L"Glowing hologram.";
    case 4: return L"Interlaced scanline wave.";
    default: return nullptr;
    }
}

const wchar_t* GetOptRowTooltipText(OptItem item) {
    switch (item) {
    // Display
    case OPT_AUTO_SCALE:
        return L"Automatically scales the UI to match your window resolution.";

    // Graphics
    case OPT_PREVIEW_LEVEL:
        return L"Sets the theme of the preview level.";
    case OPT_AA:
        return L"Smooths jagged 3D edges using MSAA. Higher values look sharper at a small GPU cost.";
    case OPT_CHROMA_AB:
        return L"Enables a slight color distortion effect near the edges of the screen.";
    case OPT_PRISM_VFX:
        return L"Controls the duration of the flash effect when collecting a prism.";
    case OPT_MOTION_BLUR:
        return L"Blurs fast camera and object motion.";
    case OPT_BLUR_MODE:
        return L"Chooses which sources contribute to motion blur.";
    case OPT_EDGE_TIMER:
        return L"Style of the floating timer shown while balancing on a ledge.";
    case OPT_COLOR_THEME:
        return L"Sets the overall visual style.";
    case OPT_WINTER_THEME:
        return L"Controls winter-themed level variants (1st contact, darkcube, hangout, and custom _winter levels). Applies on next level load or restart.";

    // Graphics -> Customize Theme
    case OPT_THEME_TERRAIN:
        return L"Floor checkerboard and level wall colors.";
    case OPT_THEME_WALL_GRADIENT:
        return L"PC/Java uses a fixed 4-tile wall fade. Mobile stretches shading across the full level height.";
    case OPT_THEME_PLANETS:
        return L"Background planet block color palette.";
    case OPT_THEME_STARS:
        return L"PC uses a glowing sky dome and bright stars. Mobile/Java uses a pitch-black sky with neutral gray stars.";
    case OPT_THEME_PLAYER_CUBE:
        return L"Player cube color palette and lighting.";
    case OPT_THEME_DARK_CUBE:
        return L"Dark Cube shading and lighting style.";
    case OPT_THEME_HINT_GHOST:
        return L"Visual style of in-level ? hint ghosts.";
    case OPT_CUBE_DISTORTION:
        return L"Java horizontal wave glitch on the idle Player Cube and Ghost Dark Cube.";
    case OPT_CUBE_SHATTER:
        return L"Animation played when the cube is crushed.";
    case OPT_OVERLAP_EFFECT:
        return L"Visual effect when passing through a Dark Cube or solid ghost.";
    case OPT_THEME_PRISMS:
        return L"Prism color and shading style.";
    case OPT_THEME_MOVING_PLATFORMS:
        return L"Moving platform body texture and color style.";
    case OPT_THEME_PLATFORM_BORDERS:
        return L"Rainbow edge color palette on active moving platforms.";
    case OPT_THEME_FALLING_PLATFORMS:
        return L"Falling platform color shading.";
    case OPT_THEME_BUMPERS:
        return L"Bumper face texture, idle shading, and push flash style.";
    case OPT_THEME_SWITCHES:
        return L"Floor switch and ghost/holo switch styling.";
    case OPT_THEME_HINT_TILE:
        return L"Color cycling style of ? hint switches.";
    case OPT_THEME_SHRINKERS:
        return L"Shrinker and enlarger pad visual style.";
    case OPT_FINISH_PLATFORM:
        return L"Goal tile colors and center glow animation.";
    case OPT_FINISH_EFFECT:
        return L"Animation played when completing a level.";

    // Audio
    case OPT_MUSIC_START:
        return L"Choose when level music begins: on cube landing (land) or during the drop-in (fall).";
    case OPT_MUSIC_PLAYLIST:
        return L"Switches between the Steam PC soundtrack and the Java soundtrack. Editable in EDGE/music/playlist.xml.";
    case OPT_MUTE_UNFOCUSED:
        return L"Mutes all audio while the game window is minimized or in the background.";

    // UI
    case OPT_TIME_FMT:
        return L"Switches time display between classic 0'00\"00 (def) and standard 0:00.00 (new).";
    case OPT_HUD_AUTO_STACK:
        return L"Automatically shifts HUD widgets apart so they never cover each other.";

    // UI -> Timer (enable only shows when popup is open)
    case OPT_TIMER_OFFSET_X:
        return L"Shifts the timer horizontally from its anchor (in % of screen height).";
    case OPT_TIMER_OFFSET_Y:
        return L"Shifts the timer vertically from its anchor (in % of screen height).";

    // UI -> Prism Counter (enable only shows when popup is open)
    case OPT_PRISM_COUNTER_OFFSET_X:
        return L"Shifts the prism counter horizontally from its anchor (in % of screen height).";
    case OPT_PRISM_COUNTER_OFFSET_Y:
        return L"Shifts the prism counter vertically from its anchor (in % of screen height).";

    // UI -> Minimap
    case OPT_MINIMAP_RANGE:
        return L"Zooms the minimap view in or out. Higher values show more of the level at once.";
    case OPT_MINIMAP_OFFSET_X:
        return L"Shifts the minimap horizontally from its anchor (in % of screen height).";
    case OPT_MINIMAP_OFFSET_Y:
        return L"Shifts the minimap vertically from its anchor (in % of screen height).";

    // UI -> Speedometer
    case OPT_SPEEDOMETER_ENABLE:
        return L"Shows your live horizontal speed and active prism speed-boost meter.";
    case OPT_SPEEDOMETER_OFFSET_X:
        return L"Shifts the speedometer horizontally from its anchor (in % of screen height).";
    case OPT_SPEEDOMETER_OFFSET_Y:
        return L"Shifts the speedometer vertically from its anchor (in % of screen height).";

    // Gameplay
    case OPT_UP_KEY:
        return L"Changes which diagonal direction the Up key moves the cube.";
    case OPT_SKIP_INTRO:
        return L"Skips the developer logos on launch and jumps straight to the Main Menu.";
    case OPT_ROLL_CANCEL:
        return L"Allows cancellation of early flat rolls or low wall grabs (< 45 deg) when turning 90 degrees.";
    case OPT_CHECKPOINT_NOTIF:
        return L"Visual cue when reaching a new checkpoint.";
    case OPT_CAT_BTN_GHOST:
        return L"Customize the ghost cubes that replay your best runs.";
    case OPT_CAM_DIST:
        return L"Adjusts how far the camera sits from the cube.";
    case OPT_DOLLY_ZOOM:
        return L"Adjusts camera FOV while keeping cube size consistent.";
    case OPT_CAM_FOLLOW:
        return L"Controls how tightly the camera tracks cube movement.";
    case OPT_RESET_NORMAL_SCORE:
        return L"Permanently clears all Normal mode scores, ranks, prisms, and Normal ghosts.";
    case OPT_RESET_TURBO_SCORE:
        return L"Permanently clears all Turbo mode scores, ranks, prisms, and Turbo ghosts.";

    // Gameplay -> Ghost
    case OPT_GHOST_PB:
        return L"Replays your highest-ranked Personal Best run. Gold color.";
    case OPT_GHOST_ANY_PCT:
        return L"Replays your fastest raw clear time (regardless of prisms). Cyan color.";
    case OPT_GHOST_100_PCT:
        return L"Replays your fastest run with all prisms collected. Magenta color.";
    case OPT_GHOST_EDGE_TIMER:
        return L"Shows floating edge timers for active ghosts.";
    case OPT_GHOST_INDICATOR:
        return L"Shows arrows at the screen edges pointing toward active ghosts outside your view.";

    default:
        return nullptr;
    }
}

const wchar_t* GetOptPopupChoiceTooltipText(OptItem item, int idx) {
    if (idx < 0) return nullptr;
    switch (item) {
    case OPT_BLUR_MODE:
        switch (idx) {
        case 0: return L"Blurs camera movement only.";
        case 1: return L"Blurs moving cubes, platforms, and debris only.";
        case 2: return L"Blurs both camera and object motion.";
        default: return nullptr;
        }
    case OPT_EDGE_TIMER:
        switch (idx) {
        case 0: return L"Fixed-size 2D overlay.";
        case 1: return L"2D overlay that scales with camera zoom.";
        case 2: return L"Android-style 3D world-space digits locked to the cube.";
        default: return nullptr;
        }
    case OPT_COLOR_THEME:
        switch (idx) {
        case 0: return L"Original Steam PC look.";
        case 1: return L"Android/iOS palette and effects.";
        case 2: return L"Classic J2ME mobile palette and effects.";
        case 3: return L"Mix and match each visual element individually.";
        default: return nullptr;
        }
    case OPT_WINTER_THEME:
        switch (idx) {
        case 0: return L"Automatically enabled from December 1 to January 2.";
        case 1: return L"Always uses the standard versions of levels.";
        case 2: return L"Always loads winter level variants year-round.";
        default: return nullptr;
        }
    case OPT_THEME_HINT_GHOST:
        switch (idx) {
        case 0: return L"Translucent glowing cube.";
        case 1: return L"Glowing hologram.";
        case 2: return L"Interlaced scanline wave.";
        default: return nullptr;
        }
    case OPT_CUBE_SHATTER:
        switch (idx) {
        case 0: return L"Flying cube debris.";
        case 1: return L"80-shard explosion burst.";
        case 2: return L"Drops straight through the floor.";
        default: return nullptr;
        }
    case OPT_OVERLAP_EFFECT:
        switch (idx) {
        case 0: return L"Smooth transparency fade.";
        case 1: return L"3x3x3 mini-cube dissolve shell.";
        case 2: return L"Stays fully opaque.";
        default: return nullptr;
        }
    case OPT_TIMER:
        switch (idx) {
        case 0: return L"Hide the timer HUD.";
        case 1: return L"Shows elapsed level time only.";
        case 2: return L"Shows the rank progress bar and next target (including personal best).";
        case 3: return L"Shows both level time and rank progress bar.";
        default: return nullptr;
        }
    case OPT_PRISM_COUNTER_TYPE:
        switch (idx) {
        case 0: return L"Hide the prism counter.";
        case 1: return L"Compact collected/total count.";
        case 2: return L"Individual prism icons (switches to count/total above 20).";
        default: return nullptr;
        }
    case OPT_CAM_DIST:
        return (idx == 0)
            ? L"Closer Android/iOS camera distance."
            : L"Distance multiplier relative to default PC framing.";
    case OPT_DOLLY_ZOOM:
        if (idx == 0) return L"Default value. Respects level camera effects.";
        if (idx == 1) return L"Flat orthographic framing. Respects level camera effects.";
        return L"Fixed value. Ignores level camera effects.";
    case OPT_CAM_FOLLOW:
        switch (idx) {
        case 0: return L"Default camera lag.";
        case 1: return L"Limits maximum camera lag without hard-locking.";
        case 2: return L"Fast velocity-ramped tracking.";
        default: return nullptr;
        }
    case OPT_CHECKPOINT_NOTIF:
        switch (idx) {
        case 0: return L"No checkpoint indicator.";
        case 1: return L"White flash on the player cube.";
        case 2: return L"Spinning 3D rainbow arrow above the cube.";
        case 3: return L"Both white cube flash and spinning 3D rainbow arrow.";
        default: return nullptr;
        }
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT:
        return GetGhostStyleChoiceTooltip(idx);
    default:
        return nullptr;
    }
}

int MeasureWideSpan(const wchar_t* ptr, size_t len) {
    if (ptr == nullptr || len == 0) return 0;
    std::wstring tmp(ptr, len);
    EdgeWString ws{};
    ws.set_literal(tmp.c_str(), static_cast<uint32_t>(tmp.size()));
    return MeasureTextWidth(&ws, kTooltipScale, kTooltipExtraX);
}

void WrapTooltipLines(
    const wchar_t* text, int maxTextW, std::vector<std::wstring>& outLines, int* outMaxLineW
) {
    outLines.clear();
    int widest = 0;
    if (text == nullptr || text[0] == L'\0' || maxTextW <= 0) {
        if (outMaxLineW != nullptr) *outMaxLineW = 0;
        return;
    }

    std::wstring curLine;
    const wchar_t* p = text;
    while (*p != L'\0') {
        while (*p == L' ') ++p;
        if (*p == L'\0') break;
        const wchar_t* wordStart = p;
        while (*p != L'\0' && *p != L' ' && *p != L'\n') ++p;
        std::wstring word(wordStart, static_cast<size_t>(p - wordStart));

        if (curLine.empty()) {
            curLine = word;
        } else {
            std::wstring cand = curLine + L" " + word;
            int candW = MeasureWideSpan(cand.c_str(), cand.size());
            if (candW <= maxTextW) {
                curLine = std::move(cand);
            } else {
                int curW = MeasureWideSpan(curLine.c_str(), curLine.size());
                if (curW > widest) widest = curW;
                outLines.push_back(std::move(curLine));
                curLine = std::move(word);
            }
        }
        if (*p == L'\n') {
            int curW = MeasureWideSpan(curLine.c_str(), curLine.size());
            if (curW > widest) widest = curW;
            outLines.push_back(std::move(curLine));
            curLine.clear();
            ++p;
        }
    }
    if (!curLine.empty()) {
        int curW = MeasureWideSpan(curLine.c_str(), curLine.size());
        if (curW > widest) widest = curW;
        outLines.push_back(std::move(curLine));
    }
    if (outMaxLineW != nullptr) *outMaxLineW = widest;
}

bool ComputeOptionRowScreenBand(
    bool inPause, int cat, int row, int nRows, int baseX, int baseY, int menuW,
    int* outTopY, int* outRowH, bool* outClippedOut
) {
    if (row < 0 || row >= nRows || nRows <= 0) return false;
    int backIdx = nRows - 1;
    if (outClippedOut != nullptr) *outClippedOut = false;

    if (!inPause) {
        int virtH = reinterpret_cast<int(__cdecl*)()>(0x496060)();
        OptScrollMetrics scrollM{};
        ComputeOptScrollMetrics(false, cat, nRows, baseX, baseY, menuW, g_mainOptScroll.renderY, &scrollM);
        if (scrollM.scrollable) {
            if (row == backIdx) {
                *outTopY = scrollM.backTop;
                *outRowH = scrollM.backH;
            } else {
                int y = scrollM.listTop + scrollM.stride * row - static_cast<int>(std::lround(g_mainOptScroll.renderY));
                *outTopY = y;
                *outRowH = scrollM.rowH;
                int midY = y + scrollM.rowH / 2;
                if (outClippedOut != nullptr && (midY < scrollM.listTop || midY > scrollM.listBottom)) {
                    *outClippedOut = true;
                }
            }
        } else {
            int stride = 0x32;
            int backTopRel = 0;
            int rowH = kMainOptRowH;
            ComputeMainOptLayout(nRows, virtH, &stride, &backTopRel, &rowH);
            int yRel = (row == backIdx) ? backTopRel : (0x56 + stride * row);
            *outTopY = baseY + yRel;
            *outRowH = rowH;
        }
        return true;
    }

    int pauseShiftY = GetPauseContentShiftY();
    OptScrollMetrics scrollM{};
    ComputeOptScrollMetrics(true, cat, nRows, baseX, baseY + pauseShiftY, kMenuWideW, g_pauseOptScroll.renderY, &scrollM);
    if (scrollM.scrollable) {
        if (row == backIdx) {
            *outTopY = scrollM.backTop;
            *outRowH = scrollM.backH;
        } else {
            int y = scrollM.listTop + scrollM.stride * row - static_cast<int>(std::lround(g_pauseOptScroll.renderY));
            *outTopY = y;
            *outRowH = scrollM.rowH;
            int midY = y + scrollM.rowH / 2;
            if (outClippedOut != nullptr && (midY < scrollM.listTop || midY > scrollM.listBottom)) {
                *outClippedOut = true;
            }
        }
    } else {
        int rowH = ComputePauseOptRowH(baseY, nRows);
        *outTopY = baseY + 0x75 + pauseShiftY + row * rowH;
        *outRowH = rowH;
    }
    return true;
}

struct OptTooltipLayout {
    bool     valid = false;
    bool     hasNotch = true;
    int      cardX = 0;
    int      cardY = 0;
    int      cardW = 0;
    int      cardH = 0;
    int      notchY = 0;
    int      lineStep = 18;
    const std::vector<std::wstring>* linesPtr = nullptr;
};

OptTooltipLayout ResolveTooltipLayout(uint32_t expectedState) {
    OptTooltipLayout out{};
    if (expectedState != 9u && expectedState != 0x12u) {
        return out;
    }
    const bool inPause = (expectedState == 0x12u);
    uint8_t* sub = GetOptionsSubForState(expectedState);
    if (sub == nullptr || !IsOptionsMenuReadyForHover(sub, inPause)) {
        return out;
    }

    const int cat = inPause ? g_pauseOptCat : g_mainOptCat;
    if ((g_optUi.dragActive && g_optUi.dragInPause == inPause) ||
        (g_optUi.holdActive && g_optUi.holdInPause == inPause) ||
        GetOptScrollState(inPause).dragActive) {
        return out;
    }

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return out;
    int virtW = *reinterpret_cast<const int*>(sm + 0x24);
    int virtH = *reinterpret_cast<const int*>(sm + 0x28);
    if (virtW <= 0 || virtH <= 0) return out;

    int basePt[2] = {0, 0};
    GetMenuBasePt_Impl(basePt);
    int menuW = *reinterpret_cast<const int*>(0x589ddc);
    int menuRight = basePt[0] + menuW + 6;
    const bool topDocked = (!inPause && IsGraphicsPreviewActive());
    int paneLeft  = topDocked ? (menuRight + kTooltipPreviewPadX) : (menuRight + kTooltipBorderGap + kTooltipNotchSize);
    int paneRight = topDocked ? (virtW - kTooltipPreviewPadX) : (virtW - kTooltipScreenPad);
    int availW    = paneRight - paneLeft;
    if (availW < kTooltipMinAvailW) {
        return out;
    }

    OptItem items[kMaxOptRows];
    int nRows = GetOptItems(cat, inPause, items);
    if (nRows <= 0) return out;

    const wchar_t* text = nullptr;
    int anchorY = 0;

    if (g_optUi.popupOpen && g_optUi.popupInPause == inPause) {
        OptItem activeItem = g_optUi.popupItem;
        int rowTopY = 0, rowH = 0;
        bool clipped = false;
        if (!ComputeOptionRowScreenBand(inPause, cat, g_optUi.popupRow, nRows, basePt[0], basePt[1], menuW, &rowTopY, &rowH, &clipped)) {
            return out;
        }
        anchorY = rowTopY + rowH / 2;

        if (g_optUi.popupSlotVisible && g_optUi.popupHighlight >= 0 && !g_optUi.popupIsGrid) {
            const wchar_t* choiceText = GetOptPopupChoiceTooltipText(activeItem, g_optUi.popupHighlight);
            if (choiceText != nullptr) {
                text = choiceText;
                if (g_optUi.popupRectH > 0 && g_optUi.popupItemH > 0) {
                    anchorY = g_optUi.popupRectY + g_optUi.popupPadY
                            + g_optUi.popupHighlight * g_optUi.popupItemH
                            + g_optUi.popupItemH / 2;
                }
            }
        }
        if (text == nullptr) {
            text = GetOptRowTooltipText(activeItem);
        }
    } else {
        if (!IsCurrentMenuSlotVisible()) {
            return out;
        }
        int selRow = inPause
            ? *reinterpret_cast<const int*>(sub + 0x50)
            : *reinterpret_cast<const int*>(sub + 0x10);
        if (selRow < 0 || selRow >= nRows) return out;
        text = GetOptRowTooltipText(items[selRow]);
        if (text == nullptr) return out;

        int rowTopY = 0, rowH = 0;
        bool clipped = false;
        if (!ComputeOptionRowScreenBand(inPause, cat, selRow, nRows, basePt[0], basePt[1], menuW, &rowTopY, &rowH, &clipped)) {
            return out;
        }
        if (clipped) return out;
        anchorY = rowTopY + rowH / 2;
    }

    if (text == nullptr) return out;

    int maxCardW = (std::min)(topDocked ? kTooltipPreviewMaxW : kTooltipMaxCardW, availW);
    int maxTextW = (std::max)(40, maxCardW - 2 * kTooltipPadX);

    uint8_t rawGlyphH = *reinterpret_cast<const uint8_t*>(0x5f91e9);
    static const wchar_t* s_wrapTextPtr = nullptr;
    static std::wstring   s_wrapTextCopy;
    static int            s_wrapMaxTextW = -1;
    static uint8_t        s_wrapGlyphH   = 0;
    static int            s_wrapWidestW  = 0;
    static std::vector<std::wstring> s_wrapLines;

    bool cacheHit = (s_wrapMaxTextW == maxTextW && s_wrapGlyphH == rawGlyphH &&
                     ((s_wrapTextPtr == text) || (s_wrapTextCopy == text)));
    if (!cacheHit) {
        s_wrapLines.clear();
        s_wrapWidestW = 0;
        WrapTooltipLines(text, maxTextW, s_wrapLines, &s_wrapWidestW);
        s_wrapTextPtr  = text;
        s_wrapTextCopy = text;
        s_wrapMaxTextW = maxTextW;
        s_wrapGlyphH   = rawGlyphH;
    }
    if (s_wrapLines.empty()) return out;
    int widestLineW = s_wrapWidestW;
    int glyphH = (rawGlyphH > 0) ? static_cast<int>(rawGlyphH) : 9;
    int charH = (std::max)(8, (glyphH * kTooltipScale + 0xfff) >> 12);
    int lineStep = charH + kTooltipLineGap;
    int nLines = static_cast<int>(s_wrapLines.size());
    int textBlockH = nLines * charH + (nLines - 1) * kTooltipLineGap;

    int cardW = std::clamp(widestLineW + 2 * kTooltipPadX, (std::min)(kTooltipMinCardW, maxCardW), maxCardW);
    int cardH = textBlockH + 2 * kTooltipPadY;
    int maxCardY = (std::max)(kTooltipScreenPad, virtH - cardH - kTooltipScreenPad);
    int cardX = paneLeft;
    int cardY = topDocked
        ? std::clamp(kTooltipPreviewTopY, kTooltipScreenPad, maxCardY)
        : std::clamp(anchorY - cardH / 2, kTooltipScreenPad, maxCardY);
    const int notchOuterHalfH = kTooltipNotchSize + kTooltipBorder;
    int notchMinY = cardY + notchOuterHalfH;
    int notchMaxY = cardY + cardH - notchOuterHalfH;
    int notchY = (notchMinY <= notchMaxY) ? std::clamp(anchorY, notchMinY, notchMaxY) : (cardY + cardH / 2);

    out.valid    = true;
    out.hasNotch = !topDocked;
    out.cardX    = cardX;
    out.cardY    = cardY;
    out.cardW    = cardW;
    out.cardH    = cardH;
    out.notchY   = notchY;
    out.lineStep = lineStep;
    out.linesPtr = &s_wrapLines;
    return out;
}

struct OptTooltipState {
    uint32_t         ownerState = 0;
    OptTooltipLayout cur{};

    void Reset() {
        cur.valid = false;
        cur.linesPtr = nullptr;
    }
};

OptTooltipState g_tooltip{};

} // namespace

void __cdecl UpdateOptionsTooltipForState(uint32_t expectedState) {
    uint8_t* sm = GetScreenMgr();
    uint32_t curState = (sm != nullptr) ? *reinterpret_cast<const uint32_t*>(sm + 0x50) : 0u;
    if (curState != expectedState) {
        if (g_tooltip.ownerState == expectedState) {
            g_tooltip.Reset();
            g_tooltip.ownerState = 0;
        }
        return;
    }

    OptTooltipLayout next = ResolveTooltipLayout(expectedState);
    g_tooltip.ownerState = expectedState;
    if (!next.valid) {
        g_tooltip.Reset();
        return;
    }
    g_tooltip.cur = std::move(next);
}

bool __cdecl GetActiveOptionsTooltipRect(
    uint32_t expectedState, float* outX, float* outY, float* outW, float* outH
) {
    if (g_tooltip.ownerState != expectedState || !g_tooltip.cur.valid) {
        return false;
    }
    const int notchPad = g_tooltip.cur.hasNotch ? kTooltipNotchSize : 0;
    if (outX != nullptr) *outX = static_cast<float>(g_tooltip.cur.cardX - notchPad);
    if (outY != nullptr) *outY = static_cast<float>(g_tooltip.cur.cardY);
    if (outW != nullptr) *outW = static_cast<float>(g_tooltip.cur.cardW + notchPad);
    if (outH != nullptr) *outH = static_cast<float>(g_tooltip.cur.cardH);
    return true;
}

void __cdecl RenderOptionsTooltipOverlay(uint8_t* renderer, uint32_t expectedState) {
    if (g_tooltip.ownerState != expectedState || !g_tooltip.cur.valid ||
        g_tooltip.cur.linesPtr == nullptr || g_tooltip.cur.linesPtr->empty()) {
        return;
    }
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr || *reinterpret_cast<const uint32_t*>(sm + 0x50) != expectedState) {
        return;
    }

    const int cardX  = g_tooltip.cur.cardX;
    const int cardY  = g_tooltip.cur.cardY;
    const int cardW  = g_tooltip.cur.cardW;
    const int cardH  = g_tooltip.cur.cardH;
    const int notchY = g_tooltip.cur.notchY;
    const int notchOuterHalfH = kTooltipNotchSize + kTooltipBorder; // 8px
    const int notchInnerHalfH = notchOuterHalfH - 3;                // 5px (~2.12px perpendicular 45-deg border)

    // Match DrawOptPopupOverlay / RenderLevelSelectRankList_Impl palette:
    // crisp #ffffff fill, 2px #3b3b3b border, and #3b3b3b text.
    const uint32_t bgRgba   = RgbToRgbaOpaque(0xffffffu);
    const uint32_t brdRgba  = RgbToRgbaOpaque(0x3b3b3bu);
    const uint32_t textRgba = RgbToRgbaOpaque(0x3b3b3bu);

    const float innerLeftX = static_cast<float>(cardX + kTooltipBorder);
    const float ny         = static_cast<float>(notchY);

    // 1. Outer 2px border rect + optional outer 45-deg notch
    Game_DrawQuad(cardX, cardY, cardW, cardH, &brdRgba);
    if (g_tooltip.cur.hasNotch) {
        Game_DrawTriangle(
            innerLeftX, ny - static_cast<float>(notchOuterHalfH),
            innerLeftX, ny + static_cast<float>(notchOuterHalfH),
            innerLeftX - static_cast<float>(notchOuterHalfH), ny,
            &brdRgba, &brdRgba, &brdRgba
        );
    }

    // 2. Inner crisp white card + optional inner notch
    Game_DrawQuad(
        cardX + kTooltipBorder, cardY + kTooltipBorder,
        cardW - 2 * kTooltipBorder, cardH - 2 * kTooltipBorder,
        &bgRgba
    );
    if (g_tooltip.cur.hasNotch) {
        Game_DrawTriangle(
            innerLeftX, ny - static_cast<float>(notchInnerHalfH),
            innerLeftX, ny + static_cast<float>(notchInnerHalfH),
            innerLeftX - static_cast<float>(notchInnerHalfH), ny,
            &bgRgba, &bgRgba, &bgRgba
        );
    }

    // 3. Wrapped body text
    uint32_t* pFontCol = reinterpret_cast<uint32_t*>(0x5f4268);
    const uint32_t savedFontCol = *pFontCol;
    *pFontCol = textRgba;
    const int textX = cardX + kTooltipPadX;
    int textY = cardY + kTooltipPadY;
    for (const std::wstring& line : *g_tooltip.cur.linesPtr) {
        EdgeWString ws{};
        ws.set_literal(line.c_str(), static_cast<uint32_t>(line.size()));
        Game_DrawText(&ws, textX, textY, kTooltipScale, kTooltipScale, kTooltipExtraX, 0, 0x14);
        textY += g_tooltip.cur.lineStep;
    }
    *pFontCol = savedFontCol;
    (void)renderer;
}

} // namespace edgemod
