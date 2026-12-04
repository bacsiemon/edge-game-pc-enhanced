#include "menus/options/options_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace edgemod {

float GetEffectiveUiScaleForDisplay() {
    return g_optUi.uiScalePending ? g_optUi.uiScalePreview : GetEffectiveUiScale();
}

void CommitPendingUiScale() {
    if (!g_optUi.uiScalePending) return;
    g_optUi.uiScalePending = false;
    g_uiScale = g_optUi.uiScalePreview;
    SaveModSettings();
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr) {
        ApplyUiScale(sm);
    }
}


void EndSliderHold(bool commitSave) {
    if (g_optUi.holdActive && g_optUi.holdDirty && commitSave) {
        if (g_optUi.holdItem == OPT_SOUNDS || g_optUi.holdItem == OPT_MUSIC) {
            uint8_t* sm = GetScreenMgr();
            if (sm != nullptr) Game_SaveUserSettings(sm + 0x298);
        } else if (g_optUi.holdItem != OPT_UI_SCALE) {
            SaveModSettings();
        }
    }
    g_optUi.holdActive        = false;
    g_optUi.holdInPause       = false;
    g_optUi.holdItem          = OPT_NONE;
    g_optUi.holdDir           = 0;
    g_optUi.holdAccum         = 0.0;
    g_optUi.holdRepeatStarted = false;
    g_optUi.holdDirty         = false;
}


bool GetHudOffsetSliderInfo(
    OptItem item, int32_t* outMin, int32_t* outMax, int32_t* outDispVal
) {
    uint8_t widgetKind = 0; // 0=timer, 1=prism, 2=minimap, 3=speedometer
    bool isX = true;
    switch (item) {
    case OPT_TIMER_OFFSET_X:         widgetKind = 0; isX = true;  break;
    case OPT_TIMER_OFFSET_Y:         widgetKind = 0; isX = false; break;
    case OPT_PRISM_COUNTER_OFFSET_X: widgetKind = 1; isX = true;  break;
    case OPT_PRISM_COUNTER_OFFSET_Y: widgetKind = 1; isX = false; break;
    case OPT_MINIMAP_OFFSET_X:       widgetKind = 2; isX = true;  break;
    case OPT_MINIMAP_OFFSET_Y:       widgetKind = 2; isX = false; break;
    case OPT_SPEEDOMETER_OFFSET_X:   widgetKind = 3; isX = true;  break;
    case OPT_SPEEDOMETER_OFFSET_Y:   widgetKind = 3; isX = false; break;
    default: return false;
    }

    uint8_t* sm = GetScreenMgr();
    int32_t virtW = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x24) : 1280;
    int32_t virtH = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x28) : 720;
    if (virtW <= 0) virtW = 1280;
    if (virtH <= 0) virtH = 720;
    bool inPause = (sm != nullptr && *reinterpret_cast<const uint32_t*>(sm + 0x50) == 0x12u);

    float boxW = 0.0f;
    float boxH = 0.0f;
    GetHudWidgetDisplaySize(widgetKind, inPause, &boxW, &boxH);

    float pxPerUnit = static_cast<float>(virtH) / 100.0f;
    if (pxPerUnit <= 0.001f) pxPerUnit = 7.2f;

    int32_t alignX = 0;
    int32_t alignY = 0;
    int32_t rawVal = 0;
    if (widgetKind == 0) {
        HudPosToAlignXY(g_timerPos, &alignX, &alignY);
        rawVal = isX ? g_timerOffX : g_timerOffY;
    } else if (widgetKind == 1) {
        HudPosToAlignXY(g_prismCounterPos, &alignX, &alignY);
        rawVal = isX ? g_prismOffX : g_prismOffY;
    } else if (widgetKind == 2) {
        EffectiveMinimapMetrics eff{};
        GetEffectiveMinimapMetrics(&eff);
        alignX = eff.alignX;
        alignY = eff.alignY;
        if (isX) {
            if (g_minimapOffXOverride != 0) rawVal = g_minimapOffX;
            else if (g_minimapPosOverride != 0) rawVal = 0;
            else rawVal = static_cast<int32_t>(std::lround(static_cast<float>(g_iniMinimapOffX) / pxPerUnit));
        } else {
            if (g_minimapOffYOverride != 0) rawVal = g_minimapOffY;
            else if (g_minimapPosOverride != 0) rawVal = 0;
            else rawVal = static_cast<int32_t>(std::lround(static_cast<float>(g_iniMinimapOffY) / pxPerUnit));
        }
    } else {
        HudPosToAlignXY(g_speedometerPos, &alignX, &alignY);
        rawVal = isX ? g_speedometerOffX : g_speedometerOffY;
    }

    float availPx = isX
        ? (std::max)(0.0f, static_cast<float>(virtW) - boxW)
        : (std::max)(0.0f, static_cast<float>(virtH) - boxH);
    float availUnits = availPx / pxPerUnit;
    int32_t align = isX ? alignX : alignY;
    int32_t lo = 0;
    int32_t hi = 0;
    if (align == 0) {
        lo = 0;
        hi = (std::max)(0, static_cast<int32_t>(std::ceil(availUnits - 1e-4f)));
    } else if (align == 1) {
        int32_t half = (std::max)(0, static_cast<int32_t>(std::ceil(availUnits * 0.5f - 1e-4f)));
        lo = -half;
        hi = half;
    } else {
        lo = -(std::max)(0, static_cast<int32_t>(std::ceil(availUnits - 1e-4f)));
        hi = 0;
    }

    if (outMin != nullptr) *outMin = lo;
    if (outMax != nullptr) *outMax = hi;
    if (outDispVal != nullptr) *outDispVal = std::clamp(rawVal, lo, hi);
    return true;
}

static void SetHudOffsetSliderValue(OptItem item, int32_t newVal, int sfxId, bool save) {
    int32_t lo = 0, hi = 0, curDisp = 0;
    if (!GetHudOffsetSliderInfo(item, &lo, &hi, &curDisp)) return;
    newVal = std::clamp(newVal, lo, hi);
    uint8_t* sm = GetScreenMgr();

    if (item == OPT_MINIMAP_OFFSET_X || item == OPT_MINIMAP_OFFSET_Y) {
        bool isX = (item == OPT_MINIMAP_OFFSET_X);
        int32_t& valRef = isX ? g_minimapOffX : g_minimapOffY;
        uint8_t& ovrRef = isX ? g_minimapOffXOverride : g_minimapOffYOverride;
        bool changed = (newVal != curDisp);
        if (ovrRef == 0 || changed || valRef != newVal) {
            valRef = newVal;
            ovrRef = 1;
            if (isX) g_lastIniMinimapOffX = g_iniMinimapOffX;
            else     g_lastIniMinimapOffY = g_iniMinimapOffY;
            if (changed && sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            SyncLiveWorldMinimapFields();
            if (save) SaveModSettings();
        }
        return;
    }

    int32_t* pVal = nullptr;
    switch (item) {
    case OPT_TIMER_OFFSET_X:         pVal = &g_timerOffX; break;
    case OPT_TIMER_OFFSET_Y:         pVal = &g_timerOffY; break;
    case OPT_PRISM_COUNTER_OFFSET_X: pVal = &g_prismOffX; break;
    case OPT_PRISM_COUNTER_OFFSET_Y: pVal = &g_prismOffY; break;
    case OPT_SPEEDOMETER_OFFSET_X:   pVal = &g_speedometerOffX; break;
    case OPT_SPEEDOMETER_OFFSET_Y:   pVal = &g_speedometerOffY; break;
    default: return;
    }
    bool changed = (newVal != curDisp);
    if (changed || *pVal != newVal) {
        *pVal = newVal;
        if (changed && sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
        if (save) SaveModSettings();
    }
}

float GetSliderNormalized(OptItem item) {
    uint8_t* sm = GetScreenMgr();
    switch (item) {
    case OPT_PRISM_VFX:
        return static_cast<float>(std::clamp<int>(g_prismVfx, 0, 3)) / 3.0f;
    case OPT_UI_SCALE: {
        float cur = GetEffectiveUiScaleForDisplay();
        if (cur <= g_uiScalePresets[0]) return 0.0f;
        if (cur >= g_uiScalePresets[8]) return 1.0f;
        for (int i = 0; i < 8; ++i) {
            if (cur <= g_uiScalePresets[i + 1]) {
                float t = (cur - g_uiScalePresets[i]) / (g_uiScalePresets[i + 1] - g_uiScalePresets[i]);
                return (static_cast<float>(i) + t) / 8.0f;
            }
        }
        return 1.0f;
    }
    case OPT_SOUNDS: {
        int v = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x2b0) : 100;
        return static_cast<float>(std::clamp(v, 0, 100)) / 100.0f;
    }
    case OPT_MUSIC: {
        int v = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x2ac) : 100;
        return static_cast<float>(std::clamp(v, 0, 100)) / 100.0f;
    }
    case OPT_TIMER_SIZE:
        return static_cast<float>(NearestTimerSizeIdx(g_timerSize)) / 7.0f;
    case OPT_PRISM_COUNTER_SIZE:
        return static_cast<float>(NearestTimerSizeIdx(g_prismCounterSize)) / 7.0f;
    case OPT_SPEEDOMETER_SIZE:
        return static_cast<float>(NearestTimerSizeIdx(g_speedometerSize)) / 7.0f;
    case OPT_TIMER_BG_OPACITY:
        return static_cast<float>(std::clamp(g_timerBgOpacity, 0, 100)) / 100.0f;
    case OPT_PRISM_BG_OPACITY:
        return static_cast<float>(std::clamp(g_prismBgOpacity, 0, 100)) / 100.0f;
    case OPT_SPEEDOMETER_BG_OPACITY:
        return static_cast<float>(std::clamp(g_speedometerBgOpacity, 0, 100)) / 100.0f;
    case OPT_TIMER_SHADOW_OPACITY:
        return static_cast<float>(std::clamp(g_timerShadowOpacity, 0, 100)) / 100.0f;
    case OPT_PRISM_SHADOW_OPACITY:
        return static_cast<float>(std::clamp(g_prismShadowOpacity, 0, 100)) / 100.0f;
    case OPT_SPEEDOMETER_SHADOW_OPACITY:
        return static_cast<float>(std::clamp(g_speedometerShadowOpacity, 0, 100)) / 100.0f;
    case OPT_MINIMAP_WIDTH:
    case OPT_MINIMAP_HEIGHT:
    case OPT_MINIMAP_RANGE: {
        float cur = std::clamp(GetMinimapDisplayMultiplier(item), 0.5f, 2.5f);
        return (cur - 0.5f) / 2.0f;
    }
    case OPT_MINIMAP_BG_OPACITY:
        return static_cast<float>(std::clamp(g_minimapBgOpacity, 0, 100)) / 100.0f;
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y: {
        int32_t lo = 0, hi = 0, disp = 0;
        if (!GetHudOffsetSliderInfo(item, &lo, &hi, &disp) || hi <= lo) return 0.0f;
        return static_cast<float>(disp - lo) / static_cast<float>(hi - lo);
    }
    default:
        return 0.0f;
    }
}

float GetSliderDefaultNormalized(OptItem item) {
    switch (item) {
    case OPT_PRISM_VFX:            return 1.0f / 3.0f; // short
    case OPT_UI_SCALE:             return 2.0f / 8.0f; // 1.0
    case OPT_SOUNDS:               return 1.0f;        // 100
    case OPT_MUSIC:                return 1.0f;        // 100
    case OPT_TIMER_SIZE:           return 3.0f / 7.0f; // 1.0
    case OPT_PRISM_COUNTER_SIZE:   return 3.0f / 7.0f; // 1.0
    case OPT_SPEEDOMETER_SIZE:     return 3.0f / 7.0f; // 1.0
    case OPT_TIMER_BG_OPACITY:     return 0.7f;        // 70
    case OPT_PRISM_BG_OPACITY:     return 0.7f;        // 70
    case OPT_SPEEDOMETER_BG_OPACITY: return 0.7f;      // 70
    case OPT_TIMER_SHADOW_OPACITY: return 0.0f;        // 0
    case OPT_PRISM_SHADOW_OPACITY: return 0.0f;        // 0
    case OPT_SPEEDOMETER_SHADOW_OPACITY: return 0.0f;  // 0
    case OPT_MINIMAP_WIDTH:        return 2.0f / 8.0f; // 1.0
    case OPT_MINIMAP_HEIGHT:       return 2.0f / 8.0f; // 1.0
    case OPT_MINIMAP_RANGE:        return 2.0f / 8.0f; // 1.0
    case OPT_MINIMAP_BG_OPACITY:   return 0.7f;        // 70
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y: {
        int32_t lo = 0, hi = 0;
        if (!GetHudOffsetSliderInfo(item, &lo, &hi, nullptr) || hi <= lo) return 0.0f;
        return std::clamp(static_cast<float>(0 - lo) / static_cast<float>(hi - lo), 0.0f, 1.0f);
    }
    default:                       return 0.0f;
    }
}

static void SetPrismVfxValue(int idx, int sfxId, bool save) {
    idx = std::clamp(idx, 0, 3);
    if (idx == static_cast<int>(g_prismVfx)) {
        if (save) {
            SaveModSettings();
        }
        return;
    }
    g_prismVfx = static_cast<uint8_t>(idx);
    if (g_prismVfx <= 1) {
        g_prismOverrideSec = 0.0f;
    } else if (g_prismOverrideSec > 0.0f) {
        g_prismOverrideSec = (g_prismVfx == 3) ? 1.0f : 0.5f;
    }
    uint8_t* sm = GetScreenMgr();
    if (sm != nullptr) {
        if (sfxId > 0) {
            Game_PlaySfx(sm, sfxId);
        }
        SyncGraphicsRuntime(sm, false);
        TriggerPrismVfxPreviewInternal();
    }
    if (save) {
        SaveModSettings();
    }
}

bool StepSlider(OptItem item, int stepDelta, int sfxId, bool save) {
    if (stepDelta == 0) return false;
    uint8_t* sm = GetScreenMgr();
    switch (item) {
    case OPT_PRISM_VFX: {
        int next = std::clamp(static_cast<int>(g_prismVfx) + stepDelta, 0, 3);
        if (next != static_cast<int>(g_prismVfx)) {
            SetPrismVfxValue(next, sfxId, save);
            return true;
        }
        return false;
    }
    case OPT_UI_SCALE: {
        float cur = GetEffectiveUiScaleForDisplay();
        int nearest = 2;
        float bestDiff = std::fabs(cur - g_uiScalePresets[2]);
        for (int i = 0; i < 9; ++i) {
            float d = std::fabs(cur - g_uiScalePresets[i]);
            if (d < bestDiff) { bestDiff = d; nearest = i; }
        }
        int nextIdx = std::clamp(nearest + stepDelta, 0, 8);
        float newVal = g_uiScalePresets[nextIdx];
        bool changed = (std::fabs(newVal - cur) > 0.001f);
        if (changed && sm != nullptr && sfxId > 0) {
            Game_PlaySfx(sm, sfxId);
        }
        g_optUi.uiScalePreview = newVal;
        g_optUi.uiScalePending = true;
        return changed;
    }
    case OPT_SOUNDS: {
        int cur = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x2b0) : 100;
        int next = (stepDelta > 0)
            ? std::clamp((cur / 5) * 5 + 5 * stepDelta, 0, 100)
            : std::clamp(((cur + 4) / 5) * 5 + 5 * stepDelta, 0, 100);
        if (next != cur) {
            SetSfxVolume(next, sfxId, save);
            return true;
        }
        return false;
    }
    case OPT_MUSIC: {
        int cur = (sm != nullptr) ? *reinterpret_cast<int*>(sm + 0x2ac) : 100;
        int next = (stepDelta > 0)
            ? std::clamp((cur / 5) * 5 + 5 * stepDelta, 0, 100)
            : std::clamp(((cur + 4) / 5) * 5 + 5 * stepDelta, 0, 100);
        if (next != cur) {
            SetMusicVolume(next, sfxId, save);
            return true;
        }
        return false;
    }
    case OPT_TIMER_SIZE:
    case OPT_PRISM_COUNTER_SIZE:
    case OPT_SPEEDOMETER_SIZE: {
        float& valRef = (item == OPT_TIMER_SIZE)         ? g_timerSize
                      : (item == OPT_PRISM_COUNTER_SIZE) ? g_prismCounterSize
                                                         : g_speedometerSize;
        int curIdx = NearestTimerSizeIdx(valRef);
        int nextIdx = std::clamp(curIdx + stepDelta, 0, 7);
        if (nextIdx != curIdx) {
            valRef = g_timerSizePresets[nextIdx];
            if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            if (save) SaveModSettings();
            return true;
        }
        return false;
    }
    case OPT_TIMER_BG_OPACITY:
    case OPT_PRISM_BG_OPACITY:
    case OPT_MINIMAP_BG_OPACITY:
    case OPT_SPEEDOMETER_BG_OPACITY:
    case OPT_TIMER_SHADOW_OPACITY:
    case OPT_PRISM_SHADOW_OPACITY:
    case OPT_SPEEDOMETER_SHADOW_OPACITY: {
        int32_t& valRef = (item == OPT_TIMER_BG_OPACITY)       ? g_timerBgOpacity
                        : (item == OPT_PRISM_BG_OPACITY)       ? g_prismBgOpacity
                        : (item == OPT_MINIMAP_BG_OPACITY)     ? g_minimapBgOpacity
                        : (item == OPT_SPEEDOMETER_BG_OPACITY) ? g_speedometerBgOpacity
                        : (item == OPT_TIMER_SHADOW_OPACITY)   ? g_timerShadowOpacity
                        : (item == OPT_PRISM_SHADOW_OPACITY)   ? g_prismShadowOpacity
                                                               : g_speedometerShadowOpacity;
        int cur = std::clamp<int>(valRef, 0, 100);
        int next = (stepDelta > 0)
            ? std::clamp((cur / 10) * 10 + 10 * stepDelta, 0, 100)
            : std::clamp(((cur + 9) / 10) * 10 + 10 * stepDelta, 0, 100);
        if (next != cur) {
            valRef = next;
            if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            if (save) SaveModSettings();
            return true;
        }
        return false;
    }
    case OPT_MINIMAP_WIDTH:
    case OPT_MINIMAP_HEIGHT:
    case OPT_MINIMAP_RANGE: {
        float& valRef = (item == OPT_MINIMAP_WIDTH)  ? g_minimapWidth
                      : (item == OPT_MINIMAP_HEIGHT) ? g_minimapHeight
                                                     : g_minimapRange;
        uint8_t& ovrRef = (item == OPT_MINIMAP_WIDTH)  ? g_minimapWidthOverride
                        : (item == OPT_MINIMAP_HEIGHT) ? g_minimapHeightOverride
                                                       : g_minimapRangeOverride;
        float cur = GetMinimapDisplayMultiplier(item);
        int curIdx = NearestMinimapPresetIdx(cur);
        int nextIdx = std::clamp(curIdx + stepDelta, 0, 8);
        float newVal = g_uiScalePresets[nextIdx];
        if (nextIdx != curIdx || std::fabs(newVal - cur) > 0.001f) {
            valRef = newVal;
            ovrRef = 1;
            if (item == OPT_MINIMAP_WIDTH)  g_lastIniMinimapWidth  = g_iniMinimapWidth;
            else if (item == OPT_MINIMAP_HEIGHT) g_lastIniMinimapHeight = g_iniMinimapHeight;
            else {
                g_lastIniMinimapCellW = g_iniMinimapCellW;
                g_lastIniMinimapCellH = g_iniMinimapCellH;
            }
            if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            SyncLiveWorldMinimapFields();
            if (save) SaveModSettings();
            return true;
        }
        return false;
    }
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y: {
        int32_t lo = 0, hi = 0, curDisp = 0;
        if (GetHudOffsetSliderInfo(item, &lo, &hi, &curDisp)) {
            int32_t next = std::clamp(curDisp + stepDelta, lo, hi);
            if (next != curDisp) {
                SetHudOffsetSliderValue(item, next, sfxId, save);
                return true;
            }
        }
        return false;
    }
    default:
        return false;
    }
}

void HandleSliderDirectionalPress(OptItem item, bool inPause, bool isLr, int dir) {
    if (!isLr) {
        EndSliderHold(true);
        StepSlider(item, dir, 2, true);
        return;
    }
    if (g_optUi.holdActive && g_optUi.holdInPause == inPause &&
        g_optUi.holdItem == item && g_optUi.holdDir == dir) {
        return; // hold timer owns repeat steps
    }
    EndSliderHold(true);
    StepSlider(item, dir, 2, true);
    double nowSec = GetMarqueeTimeSec();
    g_optUi.holdActive        = true;
    g_optUi.holdInPause       = inPause;
    g_optUi.holdItem          = item;
    g_optUi.holdDir           = dir;
    g_optUi.holdStartSec      = nowSec;
    g_optUi.holdLastUpdateSec = nowSec;
    g_optUi.holdAccum         = 0.0;
    g_optUi.holdLastSfxSec    = nowSec;
    g_optUi.holdRepeatStarted = false;
    g_optUi.holdDirty         = false;
}

double GetSliderHoldRateNotchesPerSec(OptItem item, double heldSec) {
    constexpr double kBaseRate = 4.0;
    if (heldSec <= 1.0) return kBaseRate;
    double u = std::clamp((heldSec - 1.0) / 1.5, 0.0, 1.0);
    double u2 = u * u;
    switch (item) {
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y:
        return kBaseRate + 41.0 * u2; // 4 -> 45 notches/sec
    case OPT_SOUNDS:
    case OPT_MUSIC:
    case OPT_TIMER_BG_OPACITY:
    case OPT_PRISM_BG_OPACITY:
    case OPT_MINIMAP_BG_OPACITY:
    case OPT_SPEEDOMETER_BG_OPACITY:
    case OPT_TIMER_SHADOW_OPACITY:
    case OPT_PRISM_SHADOW_OPACITY:
    case OPT_SPEEDOMETER_SHADOW_OPACITY:
        return kBaseRate + 10.0 * u2; // 4 -> 14 notches/sec
    default:
        return kBaseRate + 4.0 * u2;  // 4 -> 8 notches/sec (discrete presets)
    }
}

void SetSliderFromNormalized(OptItem item, float norm, bool isDrag) {
    norm = std::clamp(norm, 0.0f, 1.0f);
    uint8_t* sm = GetScreenMgr();
    switch (item) {
    case OPT_PRISM_VFX: {
        int idx = std::clamp(static_cast<int>(std::lround(norm * 3.0f)), 0, 3);
        SetPrismVfxValue(idx, 2, !isDrag);
        break;
    }
    case OPT_UI_SCALE: {
        int idx = std::clamp(static_cast<int>(std::lround(norm * 8.0f)), 0, 8);
        float newVal = g_uiScalePresets[idx];
        float oldVal = GetEffectiveUiScaleForDisplay();
        if (std::fabs(newVal - oldVal) > 0.001f) {
            Game_PlaySfx(sm, 2);
        }
        g_optUi.uiScalePreview = newVal;
        g_optUi.uiScalePending = true;
        break;
    }
    case OPT_SOUNDS: {
        int v = std::clamp(static_cast<int>(std::lround((norm * 100.0f) / 5.0f)) * 5, 0, 100);
        SetSfxVolume(v, 2, !isDrag);
        break;
    }
    case OPT_MUSIC: {
        int v = std::clamp(static_cast<int>(std::lround((norm * 100.0f) / 5.0f)) * 5, 0, 100);
        SetMusicVolume(v, 2, !isDrag);
        break;
    }
    case OPT_TIMER_SIZE:
    case OPT_PRISM_COUNTER_SIZE:
    case OPT_SPEEDOMETER_SIZE: {
        float& valRef = (item == OPT_TIMER_SIZE)         ? g_timerSize
                      : (item == OPT_PRISM_COUNTER_SIZE) ? g_prismCounterSize
                                                         : g_speedometerSize;
        int idx = std::clamp(static_cast<int>(std::lround(norm * 7.0f)), 0, 7);
        float newVal = g_timerSizePresets[idx];
        if (std::fabs(newVal - valRef) > 0.001f) {
            valRef = newVal;
            if (sm != nullptr) Game_PlaySfx(sm, 2);
        }
        if (!isDrag) {
            SaveModSettings();
        }
        break;
    }
    case OPT_TIMER_BG_OPACITY:
    case OPT_PRISM_BG_OPACITY:
    case OPT_MINIMAP_BG_OPACITY:
    case OPT_SPEEDOMETER_BG_OPACITY:
    case OPT_TIMER_SHADOW_OPACITY:
    case OPT_PRISM_SHADOW_OPACITY:
    case OPT_SPEEDOMETER_SHADOW_OPACITY: {
        int32_t& valRef = (item == OPT_TIMER_BG_OPACITY)       ? g_timerBgOpacity
                        : (item == OPT_PRISM_BG_OPACITY)       ? g_prismBgOpacity
                        : (item == OPT_MINIMAP_BG_OPACITY)     ? g_minimapBgOpacity
                        : (item == OPT_SPEEDOMETER_BG_OPACITY) ? g_speedometerBgOpacity
                        : (item == OPT_TIMER_SHADOW_OPACITY)   ? g_timerShadowOpacity
                        : (item == OPT_PRISM_SHADOW_OPACITY)   ? g_prismShadowOpacity
                                                               : g_speedometerShadowOpacity;
        int v = std::clamp(static_cast<int>(std::lround((norm * 100.0f) / 10.0f)) * 10, 0, 100);
        if (v != valRef) {
            valRef = v;
            if (sm != nullptr) Game_PlaySfx(sm, 2);
        }
        if (!isDrag) {
            SaveModSettings();
        }
        break;
    }
    case OPT_MINIMAP_WIDTH:
    case OPT_MINIMAP_HEIGHT:
    case OPT_MINIMAP_RANGE: {
        float& valRef = (item == OPT_MINIMAP_WIDTH)  ? g_minimapWidth
                      : (item == OPT_MINIMAP_HEIGHT) ? g_minimapHeight
                                                     : g_minimapRange;
        uint8_t& ovrRef = (item == OPT_MINIMAP_WIDTH)  ? g_minimapWidthOverride
                        : (item == OPT_MINIMAP_HEIGHT) ? g_minimapHeightOverride
                                                       : g_minimapRangeOverride;
        int idx = std::clamp(static_cast<int>(std::lround(norm * 8.0f)), 0, 8);
        float newVal = g_uiScalePresets[idx];
        float cur = GetMinimapDisplayMultiplier(item);
        if (ovrRef == 0 || std::fabs(newVal - cur) > 0.001f || std::fabs(newVal - valRef) > 0.001f) {
            valRef = newVal;
            ovrRef = 1;
            if (item == OPT_MINIMAP_WIDTH)  g_lastIniMinimapWidth  = g_iniMinimapWidth;
            else if (item == OPT_MINIMAP_HEIGHT) g_lastIniMinimapHeight = g_iniMinimapHeight;
            else {
                g_lastIniMinimapCellW = g_iniMinimapCellW;
                g_lastIniMinimapCellH = g_iniMinimapCellH;
            }
            if (sm != nullptr && std::fabs(newVal - cur) > 0.001f) Game_PlaySfx(sm, 2);
            SyncLiveWorldMinimapFields();
        }
        if (!isDrag) {
            SaveModSettings();
        }
        break;
    }
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y: {
        int32_t lo = 0, hi = 0;
        if (GetHudOffsetSliderInfo(item, &lo, &hi, nullptr)) {
            int32_t v = std::clamp(
                lo + static_cast<int32_t>(std::lround(norm * static_cast<float>(hi - lo))),
                lo, hi
            );
            SetHudOffsetSliderValue(item, v, 2, !isDrag);
        }
        break;
    }
    default:
        break;
    }
}

void ResetSliderToDefault(OptItem item, int sfxId) {
    uint8_t* sm = GetScreenMgr();
    switch (item) {
    case OPT_PRISM_VFX:
        SetPrismVfxValue(1, sfxId, true);
        break;
    case OPT_UI_SCALE: {
        float cur = GetEffectiveUiScaleForDisplay();
        g_optUi.uiScalePending = false;
        g_uiScale = 1.0f;
        ApplyOptionScaleChange((std::fabs(cur - 1.0f) > 0.001f) ? sfxId : 0);
        break;
    }
    case OPT_SOUNDS:
        SetSfxVolume(100, sfxId, true);
        break;
    case OPT_MUSIC:
        SetMusicVolume(100, sfxId, true);
        break;
    case OPT_TIMER_SIZE:
    case OPT_PRISM_COUNTER_SIZE:
    case OPT_SPEEDOMETER_SIZE: {
        float& valRef = (item == OPT_TIMER_SIZE)         ? g_timerSize
                      : (item == OPT_PRISM_COUNTER_SIZE) ? g_prismCounterSize
                                                         : g_speedometerSize;
        if (std::fabs(valRef - 1.0f) > 0.001f) {
            valRef = 1.0f;
            if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            SaveModSettings();
        }
        break;
    }
    case OPT_TIMER_BG_OPACITY:
    case OPT_PRISM_BG_OPACITY:
    case OPT_MINIMAP_BG_OPACITY:
    case OPT_SPEEDOMETER_BG_OPACITY:
    case OPT_TIMER_SHADOW_OPACITY:
    case OPT_PRISM_SHADOW_OPACITY:
    case OPT_SPEEDOMETER_SHADOW_OPACITY: {
        int defVal = (item == OPT_TIMER_BG_OPACITY || item == OPT_PRISM_BG_OPACITY ||
                      item == OPT_MINIMAP_BG_OPACITY || item == OPT_SPEEDOMETER_BG_OPACITY) ? 70 : 0;
        int32_t& valRef = (item == OPT_TIMER_BG_OPACITY)       ? g_timerBgOpacity
                        : (item == OPT_PRISM_BG_OPACITY)       ? g_prismBgOpacity
                        : (item == OPT_MINIMAP_BG_OPACITY)     ? g_minimapBgOpacity
                        : (item == OPT_SPEEDOMETER_BG_OPACITY) ? g_speedometerBgOpacity
                        : (item == OPT_TIMER_SHADOW_OPACITY)   ? g_timerShadowOpacity
                        : (item == OPT_PRISM_SHADOW_OPACITY)   ? g_prismShadowOpacity
                                                               : g_speedometerShadowOpacity;
        if (valRef != defVal) {
            valRef = defVal;
            if (sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            SaveModSettings();
        }
        break;
    }
    case OPT_MINIMAP_WIDTH:
    case OPT_MINIMAP_HEIGHT:
    case OPT_MINIMAP_RANGE: {
        float& valRef = (item == OPT_MINIMAP_WIDTH)  ? g_minimapWidth
                      : (item == OPT_MINIMAP_HEIGHT) ? g_minimapHeight
                                                     : g_minimapRange;
        uint8_t& ovrRef = (item == OPT_MINIMAP_WIDTH)  ? g_minimapWidthOverride
                        : (item == OPT_MINIMAP_HEIGHT) ? g_minimapHeightOverride
                                                       : g_minimapRangeOverride;
        float cur = GetMinimapDisplayMultiplier(item);
        if (ovrRef == 0 || std::fabs(valRef - 1.0f) > 0.001f) {
            bool changed = (std::fabs(cur - 1.0f) > 0.001f);
            valRef = 1.0f;
            ovrRef = 1;
            if (item == OPT_MINIMAP_WIDTH)  g_lastIniMinimapWidth  = g_iniMinimapWidth;
            else if (item == OPT_MINIMAP_HEIGHT) g_lastIniMinimapHeight = g_iniMinimapHeight;
            else {
                g_lastIniMinimapCellW = g_iniMinimapCellW;
                g_lastIniMinimapCellH = g_iniMinimapCellH;
            }
            if (changed && sm != nullptr && sfxId > 0) Game_PlaySfx(sm, sfxId);
            SyncLiveWorldMinimapFields();
            SaveModSettings();
        }
        break;
    }
    case OPT_TIMER_OFFSET_X:
    case OPT_TIMER_OFFSET_Y:
    case OPT_PRISM_COUNTER_OFFSET_X:
    case OPT_PRISM_COUNTER_OFFSET_Y:
    case OPT_MINIMAP_OFFSET_X:
    case OPT_MINIMAP_OFFSET_Y:
    case OPT_SPEEDOMETER_OFFSET_X:
    case OPT_SPEEDOMETER_OFFSET_Y:
        SetHudOffsetSliderValue(item, 0, sfxId, true);
        break;
    default:
        break;
    }
}


} // namespace edgemod
