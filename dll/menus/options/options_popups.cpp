#include "menus/options/options_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

// ------------------------------------------------------------------
// 2. Options toggle actions
// ------------------------------------------------------------------
void ApplyOptionScaleChange(int sfxId) {
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr) {
        if (sfxId > 0) Game_PlaySfx(sm, sfxId);
        ApplyUiScale(sm);
    }
    SaveModSettings();
}

static void AutoScaleAction_Impl(int sfxId) {
    g_autoScale ^= 1u;
    ApplyOptionScaleChange(sfxId);
}

static void TimeFmtAction_Impl(int sfxId) {
    g_timeFmt ^= 1u;
    ApplyOptionScaleChange(sfxId);
}

static void SkipIntroAction_Impl(int sfxId) {
    g_skipIntro ^= 1u;
    ApplyOptionScaleChange(sfxId);
}

static void RollCancelAction_Impl(int sfxId) {
    g_rollCancel ^= 1u;
    if (uint8_t* sm = GetScreenMgr()) {
        if (sfxId > 0) Game_PlaySfx(sm, sfxId);
    }
    SaveModSettings();
}

static void GhostEdgeTimerAction_Impl(int sfxId) {
    g_ghostEdgeTimer ^= 1u;
    if (uint8_t* sm = GetScreenMgr()) {
        if (sfxId > 0) Game_PlaySfx(sm, sfxId);
    }
    SaveModSettings();
}

static void GhostIndicatorAction_Impl(int sfxId) {
    g_ghostIndicator ^= 1u;
    if (uint8_t* sm = GetScreenMgr()) {
        if (sfxId > 0) Game_PlaySfx(sm, sfxId);
    }
    SaveModSettings();
}


static void ChromaAbAction_Impl(int sfxId) {
    uint8_t* sm = GetScreenMgr();
    g_chromaAb ^= 1u;
    if (sm != nullptr) {
        if (sfxId > 0) Game_PlaySfx(sm, sfxId);
        SyncGraphicsRuntime(sm, false);
    }
    SaveModSettings();
}

static void CubeDistortionAction_Impl(int sfxId) {
    uint8_t* sm = GetScreenMgr();
    g_customTheme.cubeDistortion = (g_customTheme.cubeDistortion != 0u) ? 0u : 1u;
    g_customThemeInited = 1u;
    SyncEffectiveThemeGlobals();
    if (sm != nullptr && sfxId > 0) {
        Game_PlaySfx(sm, sfxId);
    }
    SaveModSettings();
}

static void MusicStartAction_Impl(int sfxId) {
    g_musicStart ^= 1u;
    ApplyOptionScaleChange(sfxId);
}

static void MusicPlaylistAction_Impl(int sfxId) {
    uint8_t* sm = GetScreenMgr();
    g_musicPlaylist ^= 1u;
    if (sm != nullptr && sfxId > 0) {
        Game_PlaySfx(sm, sfxId);
    }
    SaveModSettings();
    OnMusicPlaylistChanged();
}

static void MuteUnfocusedAction_Impl(int sfxId) {
    uint8_t* sm = GetScreenMgr();
    g_muteUnfocused ^= 1u;
    if (sm != nullptr && sfxId > 0) {
        Game_PlaySfx(sm, sfxId);
    }
    SaveModSettings();
    SyncFocusAudioMute();
}


void SyncOptPopupMousePos() {
    const uint8_t* sm = GetScreenMgr();
    if (sm != nullptr && sm[0xa8] != 0) {
        g_optUi.lastMouseX = *reinterpret_cast<const int*>(sm + 0xa0);
        g_optUi.lastMouseY = *reinterpret_cast<const int*>(sm + 0xa4);
    } else {
        g_optUi.lastMouseX = -99999;
        g_optUi.lastMouseY = -99999;
    }
}

void CloseOptPopup() {
    g_optUi.popupOpen = false;
    g_optUi.popupIsGrid = false;
    g_optUi.popupSlotPressed = false;
}


void ResetOptUiState(bool commitUiScale) {
    EndSliderHold(commitUiScale);
    CloseOptPopup();
    g_optUi.popupSlotVisible = false;
    g_optUi.popupNeedsInitialSync = false;
    g_optUi.dragActive = false;
    g_optUi.suppressNextClickAction = false;
    g_mainOptScroll.dragActive = false;
    g_pauseOptScroll.dragActive = false;
    g_optWheelAccum.store(0, std::memory_order_release);
    if (commitUiScale) {
        CommitPendingUiScale();
    } else {
        g_optUi.uiScalePending = false;
    }
}


bool IsHudPosGridPopup(OptItem item) {
    return item == OPT_TIMER_POS || item == OPT_PRISM_COUNTER_POS ||
           item == OPT_MINIMAP_POS || item == OPT_SPEEDOMETER_POS;
}

static constexpr int kHudUiIdxToRow[HUD_POS_COUNT] = {0, 0, 0, 1, 1, 2, 2, 2};
static constexpr int kHudUiIdxToCol[HUD_POS_COUNT] = {0, 1, 2, 0, 2, 0, 1, 2};

void StepHudPosGridPopup(int dCol, int dRow) {
    if (g_optUi.popupChoiceCount != static_cast<int>(HUD_POS_COUNT)) return;
    int cur = std::clamp(g_optUi.popupHighlight, 0, static_cast<int>(HUD_POS_COUNT) - 1);
    int r = kHudUiIdxToRow[cur];
    int c = kHudUiIdxToCol[cur];
    if (dCol != 0) {
        do {
            c = (c + dCol + 3) % 3;
        } while (kHudGridCellToUiIdx[r][c] < 0);
    }
    if (dRow != 0) {
        do {
            r = (r + dRow + 3) % 3;
        } while (kHudGridCellToUiIdx[r][c] < 0);
    }
    g_optUi.popupHighlight = kHudGridCellToUiIdx[r][c];
}

int HitTestHudPosGridPopup(int mx, int my) {
    if (g_optUi.popupCellW <= 0 || g_optUi.popupCellH <= 0) return -1;
    int rx = mx - (g_optUi.popupRectX + g_optUi.popupPadX);
    int ry = my - (g_optUi.popupRectY + g_optUi.popupPadY);
    if (rx < 0 || ry < 0) return -1;
    int pitchX = g_optUi.popupCellW + g_optUi.popupCellGap;
    int pitchY = g_optUi.popupCellH + g_optUi.popupCellGap;
    int col = rx / pitchX;
    int row = ry / pitchY;
    if (col < 0 || col >= 3 || row < 0 || row >= 3) return -1;
    if ((rx % pitchX) >= g_optUi.popupCellW) return -1;
    if ((ry % pitchY) >= g_optUi.popupCellH) return -1;
    return kHudGridCellToUiIdx[row][col];
}


int GetToggleState(OptItem item) {
    uint8_t* sm = GetScreenMgr();
    switch (item) {
    case OPT_CHROMA_AB:       return g_chromaAb ? 1 : 0;
    case OPT_AUTO_SCALE:      return g_autoScale ? 1 : 0;
    case OPT_CUBE_DISTORTION:     return g_customTheme.cubeDistortion ? 1 : 0;
    case OPT_THEME_WALL_GRADIENT: return g_customTheme.wallGradient ? 1 : 0;
    case OPT_THEME_STARS:         return g_customTheme.stars ? 1 : 0;
    case OPT_MUSIC_START:     return g_musicStart ? 1 : 0;
    case OPT_MUSIC_PLAYLIST:  return g_musicPlaylist ? 1 : 0;
    case OPT_MUTE_UNFOCUSED:  return g_muteUnfocused ? 1 : 0;
    case OPT_UP_KEY:      return (sm != nullptr && sm[0x2b4] != 0) ? 1 : 0;
    case OPT_SKIP_INTRO:  return g_skipIntro ? 1 : 0;
    case OPT_ROLL_CANCEL:      return g_rollCancel ? 1 : 0;
    case OPT_GHOST_EDGE_TIMER: return g_ghostEdgeTimer ? 1 : 0;
    case OPT_GHOST_INDICATOR:  return g_ghostIndicator ? 1 : 0;
    case OPT_TIME_FMT:         return g_timeFmt ? 1 : 0;
    case OPT_HUD_AUTO_STACK: return g_hudAutoStack ? 1 : 0;
    case OPT_MINIMAP_ENABLE: return GetMinimapDisplayEnabled() ? 1 : 0;
    case OPT_SPEEDOMETER_ENABLE: return g_speedometerEnable ? 1 : 0;
    default:              return 0;
    }
}

int GetPopupChoiceCount(OptItem item) {
    switch (item) {
    case OPT_DISPLAY_MODE:            return 3;
    case OPT_AA:
        if (g_aaLevelCount <= 0) ProbeSupportedAaLevels();
        return (g_aaLevelCount > 0) ? g_aaLevelCount : 1;
    case OPT_MOTION_BLUR:             return 4;
    case OPT_BLUR_MODE:               return 3;
    case OPT_PREVIEW_LEVEL:           return 4;
    case OPT_CAM_DIST:                return 8;
    case OPT_DOLLY_ZOOM:              return 11;
    case OPT_CAM_FOLLOW:              return 3;
    case OPT_CHECKPOINT_NOTIF:        return 4;
    case OPT_COLOR_THEME:             return 4;
    case OPT_WINTER_THEME:            return 3;
    case OPT_FINISH_EFFECT:
    case OPT_FINISH_PLATFORM:
    case OPT_THEME_TERRAIN:
    case OPT_THEME_PLANETS:
    case OPT_THEME_PLAYER_CUBE:
    case OPT_THEME_DARK_CUBE:
    case OPT_THEME_PRISMS:
    case OPT_THEME_MOVING_PLATFORMS:
    case OPT_THEME_PLATFORM_BORDERS:
    case OPT_THEME_FALLING_PLATFORMS:
    case OPT_THEME_BUMPERS:
    case OPT_THEME_SWITCHES:
    case OPT_THEME_HINT_TILE:
    case OPT_THEME_HINT_GHOST:
    case OPT_CUBE_SHATTER:
    case OPT_OVERLAP_EFFECT:
    case OPT_THEME_SHRINKERS:         return 3;
    case OPT_EDGE_TIMER:              return 3;
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT:           return 5;
    case OPT_TIMER:                   return 4;
    case OPT_TIMER_POS:               return static_cast<int>(HUD_POS_COUNT);
    case OPT_PRISM_COUNTER_TYPE:      return 3;
    case OPT_PRISM_COUNTER_POS:       return static_cast<int>(HUD_POS_COUNT);
    case OPT_MINIMAP_POS:             return static_cast<int>(HUD_POS_COUNT);
    case OPT_SPEEDOMETER_POS:         return static_cast<int>(HUD_POS_COUNT);
    case OPT_RESET_NORMAL_SCORE:
    case OPT_RESET_TURBO_SCORE:       return 2;
    default:                          return 0;
    }
}

int GetPopupCurrentChoice(OptItem item) {
    if (const uint8_t* field = GetCustomThemeFieldPtr(item)) {
        return (*field <= 2u) ? static_cast<int>(*field) : 0;
    }
    switch (item) {
    case OPT_DISPLAY_MODE:       return static_cast<int>(GetDisplayMode());
    case OPT_AA: {
        int cnt = GetPopupChoiceCount(OPT_AA);
        int best = 0;
        for (int i = 0; i < cnt; ++i) {
            if (g_aaLevels[i] == g_aaSamples) return i;
            if (g_aaLevels[i] < g_aaSamples) best = i;
        }
        return best;
    }
    case OPT_CAM_DIST: {
        if (g_camDist < 0.0f) return 0;
        int best = 4;
        float bestDiff = 1e9f;
        for (int i = 1; i < 8; ++i) {
            float d = std::fabs(g_camDist - g_distPresets[i]);
            if (d < bestDiff) { bestDiff = d; best = i; }
        }
        return best;
    }
    case OPT_DOLLY_ZOOM: {
        if (std::memcmp(&g_camFov, "\x00\x00\x80\xbf", 4) == 0 || g_camFov == -1.0f) return 0;
        if (g_camFov == -2.0f) return 1;
        int best = 2;
        float bestDiff = 1e9f;
        for (int i = 2; i < 11; ++i) {
            float d = std::fabs(g_camFov - g_fovPresets[i]);
            if (d < bestDiff) { bestDiff = d; best = i; }
        }
        return best;
    }
    case OPT_CAM_FOLLOW:         return (g_camFollow <= 2u) ? static_cast<int>(g_camFollow) : 0;
    case OPT_CHECKPOINT_NOTIF:   return (g_checkpointNotif <= 3u) ? static_cast<int>(g_checkpointNotif) : 0;
    case OPT_COLOR_THEME:        return (g_colorTheme <= 3u) ? static_cast<int>(g_colorTheme) : 0;
    case OPT_WINTER_THEME:       return (g_winterTheme <= 2u) ? static_cast<int>(g_winterTheme) : 0;
    case OPT_PREVIEW_LEVEL:      return (g_previewLevelTheme <= 3u) ? static_cast<int>(g_previewLevelTheme) : 0;
    case OPT_MOTION_BLUR:        return (g_motionBlur <= 3u) ? static_cast<int>(g_motionBlur) : 0;
    case OPT_BLUR_MODE:          return (g_blurMode <= 2u) ? static_cast<int>(g_blurMode) : 2;
    case OPT_EDGE_TIMER:         return (g_edgeTimerMode <= 2u) ? static_cast<int>(g_edgeTimerMode) : 0;
    case OPT_GHOST_PB:           return (g_ghostPb <= 4u) ? static_cast<int>(g_ghostPb) : 0;
    case OPT_GHOST_ANY_PCT:      return (g_ghostAnyPct <= 4u) ? static_cast<int>(g_ghostAnyPct) : 0;
    case OPT_GHOST_100_PCT:      return (g_ghost100Pct <= 4u) ? static_cast<int>(g_ghost100Pct) : 0;
    case OPT_TIMER:              return std::clamp<int>(g_timerMode, 0, 3);
    case OPT_TIMER_POS:          return HudPosToUiIdx(g_timerPos);
    case OPT_PRISM_COUNTER_TYPE: return std::clamp<int>(g_prismCounterType, 0, 2);
    case OPT_PRISM_COUNTER_POS:  return HudPosToUiIdx(g_prismCounterPos);
    case OPT_MINIMAP_POS:        return HudPosToUiIdx(GetMinimapDisplayPos());
    case OPT_SPEEDOMETER_POS:    return HudPosToUiIdx(g_speedometerPos);
    case OPT_RESET_NORMAL_SCORE:
    case OPT_RESET_TURBO_SCORE:  return 0; // default highlight on "no"
    default:                     return 0;
    }
}

int GetPopupDefaultChoice(OptItem item) {
    switch (item) {
    case OPT_DISPLAY_MODE:       return 0; // fullscreen
    case OPT_AA: {
        int cnt = GetPopupChoiceCount(OPT_AA);
        int defAa = GetLegacyDefaultAa(1);
        int best = 0;
        for (int i = 0; i < cnt; ++i) {
            if (g_aaLevels[i] == defAa) return i;
            if (g_aaLevels[i] < defAa) best = i;
        }
        return best;
    }
    case OPT_CAM_DIST:           return 4; // 1
    case OPT_DOLLY_ZOOM:         return 0; // pc (-1)
    case OPT_CAM_FOLLOW:         return 0; // default
    case OPT_CHECKPOINT_NOTIF:   return 0; // off
    case OPT_PREVIEW_LEVEL:      return 0; // light 1
    case OPT_COLOR_THEME:        return 0; // pc
    case OPT_WINTER_THEME:       return 0; // auto
    case OPT_FINISH_EFFECT:      return 0; // pc
    case OPT_FINISH_PLATFORM:    return 0; // pc
    case OPT_MOTION_BLUR:        return 0; // off
    case OPT_BLUR_MODE:          return 2; // both
    case OPT_EDGE_TIMER:         return 0; // 2D
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT:      return 0; // off
    case OPT_TIMER:              return 3; // both
    case OPT_TIMER_POS:          return HudPosToUiIdx(HUD_POS_TR); // TR
    case OPT_PRISM_COUNTER_TYPE: return 2; // full
    case OPT_PRISM_COUNTER_POS:  return HudPosToUiIdx(HUD_POS_TR); // TR
    case OPT_MINIMAP_POS:        return HudPosToUiIdx(HUD_POS_TL); // TL
    case OPT_SPEEDOMETER_POS:    return HudPosToUiIdx(HUD_POS_BR); // BR
    case OPT_RESET_NORMAL_SCORE:
    case OPT_RESET_TURBO_SCORE:  return 0; // no
    default:                     return 0;
    }
}


void OpenPopupForRow(OptItem item, int row, bool inPause) {
    CommitPendingUiScale();
    int cnt = GetPopupChoiceCount(item);
    if (cnt <= 0) return;
    bool kbd = IsMenuInputKeyboardMode();
    g_optUi.popupOpen = true;
    g_optUi.popupInPause = inPause;
    g_optUi.popupItem = item;
    g_optUi.popupRow = row;
    g_optUi.popupChoiceCount = cnt;
    g_optUi.popupHighlight = GetPopupCurrentChoice(item);
    g_optUi.popupItemH = 0;
    g_optUi.popupIsGrid = IsHudPosGridPopup(item);
    g_optUi.popupCellW = 0;
    g_optUi.popupCellH = 0;
    g_optUi.popupCellGap = 0;
    g_optUi.popupPadX = 0;
    g_optUi.popupSlotVisible = kbd;
    g_optUi.popupSlotPressed = false;
    g_optUi.popupNeedsInitialSync = !kbd;
    SyncOptPopupMousePos();
    Game_PlaySfx(GetScreenMgr(), 2);
}

void ApplyPopupChoice(OptItem item, int idx, int sfxId) {
    int cnt = GetPopupChoiceCount(item);
    if (cnt <= 0) {
        CloseOptPopup();
        return;
    }
    idx = std::clamp(idx, 0, cnt - 1);
    uint8_t* sm = GetScreenMgr();
    switch (item) {
    case OPT_DISPLAY_MODE:
        ApplyDisplayMode(static_cast<uint8_t>(idx), true);
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        break;
    case OPT_RESET_NORMAL_SCORE:
        if (idx == 1) {
            ResetNormalScores_Impl();
            Game_PlaySfx(sm, 0x1);
        } else {
            Game_PlaySfx(sm, 0xb);
        }
        break;
    case OPT_RESET_TURBO_SCORE:
        if (idx == 1) {
            ResetTurboScores();
            Game_PlaySfx(sm, 0x1);
        } else {
            Game_PlaySfx(sm, 0xb);
        }
        break;
    case OPT_AA:
        g_aaSamples = g_aaLevels[idx];
        if (sm != nullptr) {
            if (sfxId > 0) Game_PlaySfx(sm, sfxId);
            SyncGraphicsRuntime(sm, true);
        }
        SaveModSettings();
        break;
    case OPT_PREVIEW_LEVEL:
        g_previewLevelTheme = static_cast<uint8_t>(std::clamp(idx, 0, 3));
        OnGraphicsPreviewThemeChanged();
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_CAM_DIST:
        g_camDist = g_distPresets[idx];
        ApplyOptionScaleChange(sfxId);
        break;
    case OPT_DOLLY_ZOOM:
        g_camFov = g_fovPresets[idx];
        ApplyOptionScaleChange(sfxId);
        break;
    case OPT_CAM_FOLLOW:
        g_camFollow = static_cast<uint8_t>(std::clamp(idx, 0, 2));
        ResetCamFollowState();
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_CHECKPOINT_NOTIF:
        g_checkpointNotif = static_cast<uint8_t>(std::clamp(idx, 0, 3));
        if (g_checkpointNotif != 2u && g_checkpointNotif != 3u) {
            ResetCheckpointNotifState();
        }
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_COLOR_THEME: {
        uint8_t prev = (g_colorTheme <= 3u) ? g_colorTheme : 0u;
        uint8_t next = static_cast<uint8_t>(std::clamp(idx, 0, 3));
        if (next == 3u && g_customThemeInited == 0u) {
            g_customTheme = MakePresetThemeSettings((prev <= 2u) ? prev : 0u);
            g_customThemeInited = 1u;
        }
        g_colorTheme = next;
        SyncEffectiveThemeGlobals();
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    }
    case OPT_FINISH_EFFECT:
    case OPT_FINISH_PLATFORM:
    case OPT_THEME_TERRAIN:
    case OPT_THEME_PLANETS:
    case OPT_THEME_PLAYER_CUBE:
    case OPT_THEME_DARK_CUBE:
    case OPT_THEME_PRISMS:
    case OPT_THEME_MOVING_PLATFORMS:
    case OPT_THEME_PLATFORM_BORDERS:
    case OPT_THEME_FALLING_PLATFORMS:
    case OPT_THEME_BUMPERS:
    case OPT_THEME_SWITCHES:
    case OPT_THEME_HINT_TILE:
    case OPT_THEME_HINT_GHOST:
    case OPT_CUBE_SHATTER:
    case OPT_OVERLAP_EFFECT:
    case OPT_THEME_SHRINKERS:
        if (uint8_t* field = GetCustomThemeFieldPtr(item)) {
            *field = static_cast<uint8_t>(std::clamp(idx, 0, 2));
            g_customThemeInited = 1u;
            SyncEffectiveThemeGlobals();
            if (item == OPT_FINISH_EFFECT && IsGraphicsPreviewActive()) {
                TriggerGraphicsPreviewFinishEffect();
            } else if (item == OPT_CUBE_SHATTER && IsGraphicsPreviewActive()) {
                TriggerGraphicsPreviewCubeShatter();
            }
            if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            SaveModSettings();
        }
        break;
    case OPT_EDGE_TIMER:
        g_edgeTimerMode = static_cast<uint8_t>(idx);
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_WINTER_THEME:
        g_winterTheme = static_cast<uint8_t>(std::clamp(idx, 0, 2));
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_GHOST_PB:
    case OPT_GHOST_ANY_PCT:
    case OPT_GHOST_100_PCT: {
        uint8_t val = static_cast<uint8_t>(std::clamp(idx, 0, 4));
        if (item == OPT_GHOST_PB) g_ghostPb = val;
        else if (item == OPT_GHOST_ANY_PCT) g_ghostAnyPct = val;
        else g_ghost100Pct = val;
        OnPbGhostModeChanged();
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    }
    case OPT_MOTION_BLUR:
        g_motionBlur = static_cast<uint8_t>(std::clamp(idx, 0, 3));
        ResetMotionBlurHistory();
        if (g_motionBlur == 0u) {
            ReleaseMotionBlurResources();
        }
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_BLUR_MODE:
        g_blurMode = static_cast<uint8_t>(std::clamp(idx, 0, 2));
        ResetMotionBlurHistory();
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_TIMER:
        g_timerMode = static_cast<uint8_t>(idx);
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_TIMER_POS: {
        uint8_t newPos = HudPosUiIdxToPos(idx);
        int32_t oldAx = 0, oldAy = 0, newAx = 0, newAy = 0;
        HudPosToAlignXY(g_timerPos, &oldAx, &oldAy);
        HudPosToAlignXY(newPos, &newAx, &newAy);
        if (newAx != oldAx) g_timerOffX = 0;
        if (newAy != oldAy) g_timerOffY = 0;
        g_timerPos = newPos;
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    }
    case OPT_PRISM_COUNTER_TYPE:
        g_prismCounterType = static_cast<uint8_t>(idx);
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    case OPT_PRISM_COUNTER_POS: {
        uint8_t newPos = HudPosUiIdxToPos(idx);
        int32_t oldAx = 0, oldAy = 0, newAx = 0, newAy = 0;
        HudPosToAlignXY(g_prismCounterPos, &oldAx, &oldAy);
        HudPosToAlignXY(newPos, &newAx, &newAy);
        if (newAx != oldAx) g_prismOffX = 0;
        if (newAy != oldAy) g_prismOffY = 0;
        g_prismCounterPos = newPos;
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    }
    case OPT_MINIMAP_POS: {
        EffectiveMinimapMetrics eff{};
        GetEffectiveMinimapMetrics(&eff);
        uint8_t newPos = HudPosUiIdxToPos(idx);
        int32_t newAx = 0, newAy = 0;
        HudPosToAlignXY(newPos, &newAx, &newAy);
        if (newAx != eff.alignX) {
            g_minimapOffX = 0;
            g_minimapOffXOverride = 0;
        }
        if (newAy != eff.alignY) {
            g_minimapOffY = 0;
            g_minimapOffYOverride = 0;
        }
        g_minimapPos = newPos;
        g_minimapPosOverride = 1;
        g_lastIniMinimapAlignX = g_iniMinimapAlignX;
        g_lastIniMinimapAlignY = g_iniMinimapAlignY;
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SyncLiveWorldMinimapFields();
        SaveModSettings();
        break;
    }
    case OPT_SPEEDOMETER_POS: {
        uint8_t newPos = HudPosUiIdxToPos(idx);
        int32_t oldAx = 0, oldAy = 0, newAx = 0, newAy = 0;
        HudPosToAlignXY(g_speedometerPos, &oldAx, &oldAy);
        HudPosToAlignXY(newPos, &newAx, &newAy);
        if (newAx != oldAx) g_speedometerOffX = 0;
        if (newAy != oldAy) g_speedometerOffY = 0;
        g_speedometerPos = newPos;
        if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        SaveModSettings();
        break;
    }
    default:
        break;
    }
    CloseOptPopup();
}

void StepPopupQuick(OptItem item, bool left, int sfxId) {
    int cnt = GetPopupChoiceCount(item);
    if (cnt <= 0) return;
    int cur = GetPopupCurrentChoice(item);
    int next = left ? ((cur + cnt - 1) % cnt) : ((cur + 1) % cnt);
    ApplyPopupChoice(item, next, sfxId);
}


static void ToggleUpKeyWithSfx(int sfxId) {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    sm[0x2b4] ^= 1u;
    if (sfxId > 0) Game_PlaySfx(sm, sfxId);
    Game_SaveUserSettings(sm + 0x298);
}

static void MinimapEnableAction_Impl(int sfxId) {
    bool next = !GetMinimapDisplayEnabled();
    g_minimapEnable = next ? 1u : 0u;
    g_minimapEnableOverride = 1;
    g_lastIniMinimapVisible = g_iniMinimapVisible;
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
    SyncLiveWorldMinimapFields();
    SaveModSettings();
}

static void SpeedometerEnableAction_Impl(int sfxId) {
    g_speedometerEnable = g_speedometerEnable ? 0u : 1u;
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
    SaveModSettings();
}

void ExecuteOptToggle(OptItem item, int sfxId) {
    switch (item) {
    case OPT_CHROMA_AB:          ChromaAbAction_Impl(sfxId); break;
    case OPT_AUTO_SCALE:         AutoScaleAction_Impl(sfxId); break;
    case OPT_CUBE_DISTORTION:    CubeDistortionAction_Impl(sfxId); break;
    case OPT_THEME_WALL_GRADIENT:
    case OPT_THEME_STARS:
        if (uint8_t* field = GetCustomThemeFieldPtr(item)) {
            *field = (*field != 0u) ? 0u : 1u;
            g_customThemeInited = 1u;
            SyncEffectiveThemeGlobals();
            if (uint8_t* sm = GetScreenMgr()) {
                if (sfxId > 0) Game_PlaySfx(sm, sfxId);
            }
            SaveModSettings();
        }
        break;
    case OPT_MUSIC_START:     MusicStartAction_Impl(sfxId); break;
    case OPT_MUSIC_PLAYLIST:  MusicPlaylistAction_Impl(sfxId); break;
    case OPT_MUTE_UNFOCUSED:  MuteUnfocusedAction_Impl(sfxId); break;
    case OPT_UP_KEY:          ToggleUpKeyWithSfx(sfxId); break;
    case OPT_SKIP_INTRO:      SkipIntroAction_Impl(sfxId); break;
    case OPT_ROLL_CANCEL:      RollCancelAction_Impl(sfxId); break;
    case OPT_GHOST_EDGE_TIMER: GhostEdgeTimerAction_Impl(sfxId); break;
    case OPT_GHOST_INDICATOR:  GhostIndicatorAction_Impl(sfxId); break;
    case OPT_TIME_FMT:         TimeFmtAction_Impl(sfxId); break;
    case OPT_HUD_AUTO_STACK:
        g_hudAutoStack = g_hudAutoStack ? 0u : 1u;
        if (uint8_t* sm = GetScreenMgr()) {
            if (sfxId > 0) Game_PlaySfx(sm, sfxId);
        }
        SaveModSettings();
        break;
    case OPT_MINIMAP_ENABLE:     MinimapEnableAction_Impl(sfxId); break;
    case OPT_SPEEDOMETER_ENABLE: SpeedometerEnableAction_Impl(sfxId); break;
    default: break;
    }
}

} // namespace edgemod
