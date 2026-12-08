#include "config/mod_state.h"
#include "menus/smooth/smooth_shared.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace edgemod {

float   g_camFov      = -1.0f;
float   g_iniCamFov   = -99.0f;
float   g_lastIniFov  = -99.0f;
float   g_camDist     = 1.0f;
float   g_iniCamDist  = 0.0f;
float   g_lastIniDist = 0.0f;
uint8_t g_camFollow   = 0;    // 0=default, 1=clamped, 2=tight
uint8_t g_camInited   = 0;
float   g_activeMul   = 1.0f;
bool    g_inRenderCamInterp = false;

uint8_t g_timeFmt     = 0;
uint8_t g_skipIntro   = 0;
uint8_t g_rollCancel     = 0; // 0=off, 1=on
uint8_t g_checkpointNotif = 0; // 0=off, 1=flash, 2=arrow, 3=both
uint8_t g_ghostPb        = 0; // 0=off, 1=default, 2=solid, 3=android hint, 4=java hint
uint8_t g_ghostAnyPct    = 0; // 0=off, 1=default, 2=solid, 3=android hint, 4=java hint
uint8_t g_ghost100Pct    = 0; // 0=off, 1=default, 2=solid, 3=android hint, 4=java hint
uint8_t g_ghostEdgeTimer = 1; // 0=off, 1=on
uint8_t g_ghostIndicator = 1; // 0=off, 1=on (off-screen directional arrow)
uint8_t g_turboMode      = 0; // 0=off, 1=on
uint8_t g_musicStart  = 0;
uint8_t g_musicPlaylist = 0; // 0=pc, 1=java
uint8_t g_muteUnfocused = 0; // 0=off, 1=on
uint8_t g_prismVfx    = 1;
uint8_t g_chromaAb    = 1;
int32_t g_aaSamples   = -1; // sentinel until loaded/migrated
uint8_t g_finishEffect   = 0; // 0=pc, 1=mobile, 2=java
uint8_t g_finishPlatform = 0; // 0=pc, 1=mobile, 2=java
uint8_t g_winterTheme    = 0; // 0=auto (Dec 1 - Jan 2), 1=off, 2=on
uint8_t g_cubeDistortion = 0; // 0=off, 1=on
uint8_t g_hudAutoStack = 1;  // 0=off, 1=on (default: on)
uint8_t g_timerMode   = 3;    // default: both
float   g_timerSize   = 1.0f; // default: 1x
uint8_t g_timerPos    = HUD_POS_TR; // default: TR (top right)
int32_t g_timerOffX   = 0;    // relative horizontal offset (1 unit = 1% of virtH)
int32_t g_timerOffY   = 0;    // relative vertical offset (1 unit = 1% of virtH)
uint8_t g_edgeTimerMode = 0;  // 0=2D, 1=2D scaled, 2=3D
uint8_t g_prismCounterType = 2; // 0=off, 1=short, 2=full
float   g_prismCounterSize = 1.0f; // default: 1x
uint8_t g_prismCounterPos  = HUD_POS_TR; // HudPos (0..7)
int32_t g_prismOffX        = 0;
int32_t g_prismOffY        = 0;
int32_t g_timerBgOpacity   = 70; // 0..100, step 10
int32_t g_prismBgOpacity   = 70; // 0..100, step 10
int32_t g_timerShadowOpacity = 0;  // 0..100, step 10
int32_t g_prismShadowOpacity = 0;  // 0..100, step 10
uint8_t g_speedometerEnable  = 0;  // 0=off, 1=on
float   g_speedometerSize    = 1.0f; // default: 1x
int32_t g_speedometerBgOpacity     = 70; // 0..100, step 10
int32_t g_speedometerShadowOpacity = 0;  // 0..100, step 10
uint8_t g_speedometerPos     = HUD_POS_BR; // HudPos (0..7, default: BR)
int32_t g_speedometerOffX    = 0;
int32_t g_speedometerOffY    = 0;

uint8_t g_minimapEnable         = 1;
uint8_t g_minimapEnableOverride = 0;
float   g_minimapWidth          = 1.0f;
float   g_minimapHeight         = 1.0f;
float   g_minimapRange          = 1.0f;
uint8_t g_minimapWidthOverride  = 0;
uint8_t g_minimapHeightOverride = 0;
uint8_t g_minimapRangeOverride  = 0;
int32_t g_minimapBgOpacity      = 70;
uint8_t g_minimapPos            = HUD_POS_TL; // HudPos (0..7)
uint8_t g_minimapPosOverride    = 0;
int32_t g_minimapOffX           = 0;
int32_t g_minimapOffY           = 0;
uint8_t g_minimapOffXOverride   = 0;
uint8_t g_minimapOffYOverride   = 0;

int8_t  g_iniMinimapVisible      = 1;
int8_t  g_lastIniMinimapVisible  = -1;
int32_t g_iniMinimapWidth        = kDefMinimapWidth;
int32_t g_iniMinimapHeight       = kDefMinimapHeight;
float   g_iniMinimapCellW        = kDefMinimapCellW;
float   g_iniMinimapCellH        = kDefMinimapCellH;
int32_t g_iniMinimapAlignX       = 0;
int32_t g_iniMinimapAlignY       = 0;
int32_t g_iniMinimapOffX         = 0;
int32_t g_iniMinimapOffY         = 0;
int32_t g_lastIniMinimapWidth    = 0;
int32_t g_lastIniMinimapHeight   = 0;
float   g_lastIniMinimapCellW    = 0.0f;
float   g_lastIniMinimapCellH    = 0.0f;
int32_t g_lastIniMinimapAlignX   = -1;
int32_t g_lastIniMinimapAlignY   = -1;
int32_t g_lastIniMinimapOffX     = kIniMinimapOffUnset;
int32_t g_lastIniMinimapOffY     = kIniMinimapOffUnset;

int32_t g_pauseSubSwipeX     = 0;
int32_t g_pauseSubSwipePrevX = 0;

const float g_timerSizePresets[8] = {0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f};

int NearestMinimapPresetIdx(float v) {
    int best = 2; // 1.0x
    float bestDiff = std::fabs(v - g_uiScalePresets[2]);
    for (int i = 0; i < 9; ++i) {
        float d = std::fabs(v - g_uiScalePresets[i]);
        if (d < bestDiff) {
            bestDiff = d;
            best = i;
        }
    }
    return best;
}

int NearestTimerSizeIdx(float v) {
    int best = 3; // 1.0x
    float bestDiff = std::fabs(v - g_timerSizePresets[3]);
    for (int i = 0; i < 8; ++i) {
        float d = std::fabs(v - g_timerSizePresets[i]);
        if (d < bestDiff) {
            bestDiff = d;
            best = i;
        }
    }
    return best;
}


} // namespace edgemod

namespace {

using namespace edgemod;

// ------------------------------------------------------------------
// 1. Unified INI & ttsav persistence (ui_scale_menu_ini + camera + time_fmt + skip_intro)
// ------------------------------------------------------------------
static bool MatchAsciiIc(const EdgeString& s, const char* literal) {
    const char* p = s.c_str();
    for (size_t i = 0;; ++i) {
        char c = p[i];
        if (c >= 'A' && c <= 'Z') c |= 0x20;
        if (c != literal[i]) return false;
        if (literal[i] == '\0') return true;
    }
}

static bool QueryIniKey(void* iniMap, uint8_t* statusObj, const EdgeString* sec, const char* keyName, EdgeString* outVal) {
    reinterpret_cast<void(__thiscall*)(void*)>(0x4458c0)(statusObj);
    EdgeString key;
    key.ctor_cstr(keyName);
    reinterpret_cast<EdgeString*(__thiscall*)(void*, EdgeString*, const EdgeString*, const EdgeString*)>(0x4f5d70)(
        iniMap, outVal, sec, &key
    );
    key.dtor();
    return outVal->size != 0;
}

static bool ParseIniFloat(const EdgeString* val, uint8_t* statusObj, float* out) {
    float v = static_cast<float>(reinterpret_cast<double(__cdecl*)(const EdgeString*, uint8_t*)>(0x4f4fd0)(val, statusObj));
    if (statusObj[8] != 0 || std::isnan(v)) return false;
    *out = v;
    return true;
}

struct CamIniDesc {
    float* gVal;
    float* gIni;
    float* gLastIni;
    float  defFlt;
    float  unsetFlt;
    float  s1;
    float  s2;
    float  minFlt;
    float  maxFlt;
    const char* iniKey;
    const char* kw1;
    const char* kw2;
    const char* savKey;
    const char* savIniKey;
};

const CamIniDesc kDistDesc = {
    &g_camDist, &g_iniCamDist, &g_lastIniDist,
    1.0f, 0.0f, -1.0f, 1.0f, 0.1f, 10.0f,
    "camera_distance", "mobile", "pc", "camDist", "camDistIni"
};

const CamIniDesc kFovDesc = {
    &g_camFov, &g_iniCamFov, &g_lastIniFov,
    -1.0f, -99.0f, -1.0f, -2.0f, 0.0f, 90.0f,
    "camera_fov", "pc", "mobile", "camFov", "camFovIni"
};

static void ParseIniCamOne(void* iniMap, uint8_t* statusObj, const EdgeString* sec, const CamIniDesc& d) {
    *d.gIni = d.unsetFlt;
    if (!g_camInited) {
        *d.gLastIni = d.unsetFlt;
        *d.gVal = d.defFlt;
    }
    EdgeString val;
    if (QueryIniKey(iniMap, statusObj, sec, d.iniKey, &val)) {
        float chosen = 0.0f;
        bool ok = true;
        if (MatchAsciiIc(val, d.kw1)) chosen = d.s1;
        else if (MatchAsciiIc(val, d.kw2)) chosen = d.s2;
        else {
            ok = ParseIniFloat(&val, statusObj, &chosen);
            if (ok) {
                if (chosen < d.minFlt) chosen = d.minFlt;
                if (chosen > d.maxFlt) chosen = d.maxFlt;
            }
        }
        if (ok) {
            *d.gVal = chosen;
            *d.gIni = chosen;
        }
    }
    val.dtor();
}

static void __cdecl ReadIniSettings_Impl(uint8_t* ebpFrame) {
    void* iniMap = ebpFrame - 0x110;
    uint8_t* statusObj = ebpFrame - 0x100;
    reinterpret_cast<void(__thiscall*)(void*)>(0x4458c0)(statusObj);

    g_iniUiScale = 0.0f;
    g_iniAutoScale = -1;

    EdgeString sec;
    sec.ctor_cstr("graphics");
    EdgeString val;

    if (QueryIniKey(iniMap, statusObj, &sec, "ui_scale", &val)) {
        float v = 0.0f;
        if (ParseIniFloat(&val, statusObj, &v) && ClampUiScale(&v)) {
            g_iniUiScale = v;
        }
    }
    val.dtor();

    if (QueryIniKey(iniMap, statusObj, &sec, "ui_auto_scale", &val)) {
        bool b = reinterpret_cast<bool(__cdecl*)(const EdgeString*, uint8_t*)>(0x4f4980)(&val, statusObj);
        if (statusObj[8] == 0) {
            g_iniAutoScale = static_cast<int8_t>(b ? 1 : 0);
            g_autoScale = static_cast<uint32_t>(g_iniAutoScale);
        }
    }
    val.dtor();

    ParseIniCamOne(iniMap, statusObj, &sec, kDistDesc);
    ParseIniCamOne(iniMap, statusObj, &sec, kFovDesc);
    g_camInited = 1;

    sec.dtor();
    reinterpret_cast<void(__thiscall*)(void*)>(0x4458c0)(statusObj);
}

static void __declspec(naked) hk_readIniSettings() {
    __asm {
        push ebp
        call ReadIniSettings_Impl
        add esp, 4
        ret
    }
}

static bool ReadTtsavDouble(void* saveObj, const char* key, double* outVal) {
    if (saveObj == nullptr || key == nullptr || outVal == nullptr) return false;
    if (*reinterpret_cast<const uint8_t*>(static_cast<const uint8_t*>(saveObj) + 8) != 7) return false;
    if (!reinterpret_cast<bool(__thiscall*)(void*, const char*)>(0x51c660)(saveObj, key)) return false;
    void* var = reinterpret_cast<void*(__thiscall*)(void*, const char*)>(0x51c540)(saveObj, key);
    if (var == nullptr) return false;
    if (!reinterpret_cast<bool(__thiscall*)(void*, int)>(0x51b620)(var, 3)) return false;
    double val = reinterpret_cast<double(__thiscall*)(void*)>(0x51b3f0)(var);
    if (!std::isfinite(val)) return false;
    *outVal = val;
    return true;
}

static bool IsValidCamValue(const CamIniDesc& d, float x) {
    if (!std::isfinite(x)) return false;
    if (x == d.s1 || x == d.s2) return true;
    return x >= d.minFlt && x <= d.maxFlt;
}

// ------------------------------------------------------------------
// Standalone %LocalAppData%\Two Tribes\EDGE\edgemod_settings.ini persistence
// ------------------------------------------------------------------
constexpr int32_t kModIniSchemaVersion = 1;

static bool GetModSettingsPathW(wchar_t* outPath, size_t cap, bool createDirs) {
    if (outPath == nullptr || cap == 0) return false;
    outPath[0] = L'\0';

    wchar_t base[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        while (n > 0 && (base[n - 1] == L'\\' || base[n - 1] == L'/')) {
            base[--n] = L'\0';
        }
        wchar_t dir1[MAX_PATH]{};
        wchar_t dir2[MAX_PATH]{};
        int r1 = std::swprintf(dir1, MAX_PATH, L"%ls\\Two Tribes", base);
        int r2 = std::swprintf(dir2, MAX_PATH, L"%ls\\Two Tribes\\EDGE", base);
        int r3 = std::swprintf(outPath, cap, L"%ls\\Two Tribes\\EDGE\\edgemod_settings.ini", base);
        if (r1 > 0 && r2 > 0 && r3 > 0 && static_cast<size_t>(r3) < cap) {
            if (createDirs) {
                CreateDirectoryW(dir1, nullptr);
                CreateDirectoryW(dir2, nullptr);
            }
            return true;
        }
    }

    DWORD exeLen = GetModuleFileNameW(nullptr, base, MAX_PATH);
    if (exeLen > 0 && exeLen < MAX_PATH) {
        wchar_t* slash = std::wcsrchr(base, L'\\');
        wchar_t* fslash = std::wcsrchr(base, L'/');
        if (fslash != nullptr && (slash == nullptr || fslash > slash)) slash = fslash;
        if (slash != nullptr) {
            *slash = L'\0';
            int r = std::swprintf(outPath, cap, L"%ls\\edgemod_settings.ini", base);
            if (r > 0 && static_cast<size_t>(r) < cap) return true;
        }
    }
    outPath[0] = L'\0';
    return false;
}

static bool ModSettingsFileExists() {
    wchar_t path[MAX_PATH]{};
    if (!GetModSettingsPathW(path, MAX_PATH, false)) return false;
    DWORD attr = GetFileAttributesW(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

static bool IsAsciiSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void TrimAsciiInPlace(const char*& p, const char*& end) {
    while (p < end && IsAsciiSpace(*p)) ++p;
    while (end > p && IsAsciiSpace(end[-1])) --end;
}

static bool AsciiEqIc(const char* p, const char* end, const char* lit) {
    size_t i = 0;
    while (p < end) {
        char c = *p++;
        if (c >= 'A' && c <= 'Z') c |= 0x20;
        if (lit[i] == '\0' || c != lit[i]) return false;
        ++i;
    }
    return lit[i] == '\0';
}

static bool ParseAsciiDouble(const char* p, const char* end, double* out) {
    TrimAsciiInPlace(p, end);
    if (p >= end) return false;

    bool neg = false;
    if (*p == '-') {
        neg = true;
        ++p;
    } else if (*p == '+') {
        ++p;
    }
    if (p >= end) return false;

    double val = 0.0;
    bool hasDigits = false;
    while (p < end && *p >= '0' && *p <= '9') {
        hasDigits = true;
        val = val * 10.0 + static_cast<double>(*p - '0');
        ++p;
    }
    if (p < end && *p == '.') {
        ++p;
        double place = 0.1;
        while (p < end && *p >= '0' && *p <= '9') {
            hasDigits = true;
            val += static_cast<double>(*p - '0') * place;
            place *= 0.1;
            ++p;
        }
    }
    if (!hasDigits) return false;

    if (p < end && (*p == 'e' || *p == 'E')) {
        ++p;
        bool expNeg = false;
        if (p < end && (*p == '-' || *p == '+')) {
            expNeg = (*p == '-');
            ++p;
        }
        int expVal = 0;
        bool hasExpDigits = false;
        while (p < end && *p >= '0' && *p <= '9') {
            hasExpDigits = true;
            if (expVal < 1000) expVal = expVal * 10 + (*p - '0');
            ++p;
        }
        if (!hasExpDigits) return false;
        val *= std::pow(10.0, expNeg ? -expVal : expVal);
    }

    if (p != end) return false;
    if (neg) val = -val;
    if (!std::isfinite(val)) return false;
    *out = val;
    return true;
}

static bool ParseAsciiInt(const char* p, const char* end, int32_t* out) {
    double dv = 0.0;
    if (!ParseAsciiDouble(p, end, &dv)) return false;
    if (dv < -2147483648.0 || dv > 2147483647.0) return false;
    *out = static_cast<int32_t>(std::llround(dv));
    return true;
}

static void AppendAsciiFloat(std::string& out, double v) {
    if (!std::isfinite(v)) {
        out.push_back('0');
        return;
    }
    if (std::fabs(v) < 0.0000005) {
        out.push_back('0');
        return;
    }
    if (std::fabs(v - std::round(v)) < 1e-6 && std::fabs(v) < 1e9) {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(std::llround(v)));
        out += buf;
        return;
    }
    bool neg = (v < 0.0);
    double av = std::fabs(v);
    if (av < 1e9) {
        unsigned long long scaled = static_cast<unsigned long long>(std::llround(av * 1000000.0));
        unsigned long long whole = scaled / 1000000ull;
        unsigned long long frac = scaled % 1000000ull;
        if (neg && (whole > 0 || frac > 0)) out.push_back('-');
        char buf[48]{};
        if (frac == 0) {
            std::snprintf(buf, sizeof(buf), "%llu", whole);
            out += buf;
        } else {
            std::snprintf(buf, sizeof(buf), "%llu.%06llu", whole, frac);
            size_t len = std::strlen(buf);
            while (len > 0 && buf[len - 1] == '0') --len;
            if (len > 0 && buf[len - 1] == '.') --len;
            out.append(buf, len);
        }
        return;
    }
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "%.6g", v);
    for (char* q = buf; *q != '\0'; ++q) {
        if (*q == ',') *q = '.';
    }
    out += buf;
}

static void SaveModSettings() {
    wchar_t iniPath[MAX_PATH + 16]{};
    if (!GetModSettingsPathW(iniPath, MAX_PATH, true)) return;

    float uiScale = GetEffectiveUiScale();
    float uiScaleIni = std::isfinite(g_lastIniScale) ? g_lastIniScale : 0.0f;
    uint32_t uiAuto = g_autoScale ? 1u : 0u;
    int32_t uiAutoIni = (g_lastIniAuto == 0 || g_lastIniAuto == 1) ? static_cast<int32_t>(g_lastIniAuto) : -1;

    float camDist = IsValidCamValue(kDistDesc, g_camDist) ? g_camDist : kDistDesc.defFlt;
    float camDistIni = IsValidCamValue(kDistDesc, g_lastIniDist) ? g_lastIniDist : kDistDesc.unsetFlt;
    float camFov = IsValidCamValue(kFovDesc, g_camFov) ? g_camFov : kFovDesc.defFlt;
    float camFovIni = IsValidCamValue(kFovDesc, g_lastIniFov) ? g_lastIniFov : kFovDesc.unsetFlt;

    uint8_t timeFmt = (g_timeFmt != 0) ? 1u : 0u;
    uint8_t skipIntro = (g_skipIntro != 0) ? 1u : 0u;
    uint8_t turboMode = (g_turboMode != 0) ? 1u : 0u;
    uint8_t musicStart = (g_musicStart != 0) ? 1u : 0u;
    uint8_t musicPlaylist = (g_musicPlaylist != 0) ? 1u : 0u;
    uint8_t muteUnfocused = (g_muteUnfocused != 0) ? 1u : 0u;
    uint8_t prismVfx = (g_prismVfx <= 3u) ? g_prismVfx : 1u;
    uint8_t chromaAb = (g_chromaAb != 0) ? 1u : 0u;
    int32_t aaSamples = (g_aaSamples >= 0 && g_aaSamples <= 16) ? g_aaSamples : 0;
    uint8_t themeMode = (g_colorTheme <= 3u) ? g_colorTheme : 0u;
    uint8_t colorTheme = (themeMode <= 2u) ? themeMode : 0u;
    uint8_t customThemeInited = (g_customThemeInited != 0) ? 1u : 0u;
    CustomThemeSettings effTheme = GetEffectiveTheme();
    uint8_t cubeDistortion = (effTheme.cubeDistortion != 0) ? 1u : 0u;
    uint8_t timerMode = (g_timerMode <= 3u) ? g_timerMode : 3u;
    float timerSize = std::isfinite(g_timerSize) ? g_timerSizePresets[NearestTimerSizeIdx(g_timerSize)] : 1.0f;
    uint8_t timerPos = (g_timerPos < HUD_POS_COUNT) ? g_timerPos : HUD_POS_TR;
    uint8_t edgeTimer = (g_edgeTimerMode <= 2u) ? g_edgeTimerMode : 0u;
    uint8_t prismCounterType = (g_prismCounterType <= 2u) ? g_prismCounterType : 2u;
    float prismCounterSize = std::isfinite(g_prismCounterSize) ? g_timerSizePresets[NearestTimerSizeIdx(g_prismCounterSize)] : 1.0f;
    uint8_t prismCounterPos = (g_prismCounterPos < HUD_POS_COUNT) ? g_prismCounterPos : HUD_POS_TR;
    int32_t timerBgOpacity = std::clamp(g_timerBgOpacity, 0, 100);
    int32_t prismBgOpacity = std::clamp(g_prismBgOpacity, 0, 100);
    int32_t timerShadowOpacity = std::clamp(g_timerShadowOpacity, 0, 100);
    int32_t prismShadowOpacity = std::clamp(g_prismShadowOpacity, 0, 100);
    uint8_t minimapEnable = (g_minimapEnable != 0) ? 1u : 0u;
    uint8_t minimapEnableOverride = (g_minimapEnableOverride != 0) ? 1u : 0u;
    int32_t minimapVisibleIni = (g_lastIniMinimapVisible == 0 || g_lastIniMinimapVisible == 1)
        ? static_cast<int32_t>(g_lastIniMinimapVisible) : -1;
    float   minimapWidth = g_uiScalePresets[NearestMinimapPresetIdx(g_minimapWidth)];
    float   minimapHeight = g_uiScalePresets[NearestMinimapPresetIdx(g_minimapHeight)];
    float   minimapRange = g_uiScalePresets[NearestMinimapPresetIdx(g_minimapRange)];
    uint8_t minimapWidthOverride = (g_minimapWidthOverride != 0) ? 1u : 0u;
    uint8_t minimapHeightOverride = (g_minimapHeightOverride != 0) ? 1u : 0u;
    uint8_t minimapRangeOverride = (g_minimapRangeOverride != 0) ? 1u : 0u;
    int32_t minimapWidthIni = (g_lastIniMinimapWidth > 0) ? g_lastIniMinimapWidth : g_iniMinimapWidth;
    int32_t minimapHeightIni = (g_lastIniMinimapHeight > 0) ? g_lastIniMinimapHeight : g_iniMinimapHeight;
    float   minimapCellWIni = (g_lastIniMinimapCellW > 0.0f) ? g_lastIniMinimapCellW : g_iniMinimapCellW;
    float   minimapCellHIni = (g_lastIniMinimapCellH > 0.0f) ? g_lastIniMinimapCellH : g_iniMinimapCellH;
    int32_t minimapBgOpacity = std::clamp(g_minimapBgOpacity, 0, 100);
    uint8_t minimapPos = (g_minimapPos < HUD_POS_COUNT) ? g_minimapPos : HUD_POS_TL;
    uint8_t minimapPosOverride = (g_minimapPosOverride != 0) ? 1u : 0u;
    int32_t minimapAlignXIni = (g_lastIniMinimapAlignX >= 0 && g_lastIniMinimapAlignX <= 2) ? g_lastIniMinimapAlignX : -1;
    int32_t minimapAlignYIni = (g_lastIniMinimapAlignY >= 0 && g_lastIniMinimapAlignY <= 2) ? g_lastIniMinimapAlignY : -1;
    uint8_t speedometerEnable = (g_speedometerEnable != 0) ? 1u : 0u;
    float   speedometerSize = std::isfinite(g_speedometerSize) ? g_timerSizePresets[NearestTimerSizeIdx(g_speedometerSize)] : 1.0f;
    int32_t speedometerBgOpacity = std::clamp(g_speedometerBgOpacity, 0, 100);
    int32_t speedometerShadowOpacity = std::clamp(g_speedometerShadowOpacity, 0, 100);
    uint8_t speedometerPos = (g_speedometerPos < HUD_POS_COUNT) ? g_speedometerPos : HUD_POS_BR;

    std::string out;
    out.reserve(4096);
    out += "; EDGE PC Mod settings (auto-managed)\r\n";
    out += "[edgemod]\r\n";
    auto writeInt = [&](const char* k, int32_t v) {
        char num[24]{};
        std::snprintf(num, sizeof(num), "%d", v);
        out += k;
        out += " = ";
        out += num;
        out += "\r\n";
    };
    auto writeFloat = [&](const char* k, double v) {
        out += k;
        out += " = ";
        AppendAsciiFloat(out, v);
        out += "\r\n";
    };

    writeInt("schema_version", kModIniSchemaVersion);
    writeFloat("ui_scale", uiScale);
    writeFloat("ui_scale_ini", uiScaleIni);
    writeInt("ui_auto", static_cast<int32_t>(uiAuto));
    writeInt("ui_auto_ini", uiAutoIni);
    writeFloat("cam_dist", camDist);
    writeFloat("cam_dist_ini", camDistIni);
    writeFloat("cam_fov", camFov);
    writeFloat("cam_fov_ini", camFovIni);
    writeInt("time_fmt", timeFmt);
    writeInt("skip_intro", skipIntro);
    writeInt("turbo_mode", turboMode);
    writeInt("music_start", musicStart);
    writeInt("music_playlist", musicPlaylist);
    writeInt("mute_unfocused", muteUnfocused);
    writeInt("prism_vfx", prismVfx);
    writeInt("chroma_ab", chromaAb);
    writeInt("aa_samples", aaSamples);
    writeInt("finish_effect", effTheme.finishEffect);
    writeInt("finish_platform", effTheme.finishPlatform);
    writeInt("color_theme", colorTheme);
    writeInt("cube_distortion", cubeDistortion);
    writeInt("theme_mode", themeMode);
    writeInt("theme_custom_inited", customThemeInited);
    writeInt("theme_custom_terrain", std::clamp<int>(g_customTheme.terrain, 0, 2));
    writeInt("theme_custom_wall_gradient", g_customTheme.wallGradient ? 1 : 0);
    writeInt("theme_custom_planets", std::clamp<int>(g_customTheme.planets, 0, 2));
    writeInt("theme_custom_stars", g_customTheme.stars ? 1 : 0);
    writeInt("theme_custom_player_cube", std::clamp<int>(g_customTheme.playerCube, 0, 2));
    writeInt("theme_custom_dark_cube", std::clamp<int>(g_customTheme.darkCube, 0, 2));
    writeInt("theme_custom_cube_distortion", g_customTheme.cubeDistortion ? 1 : 0);
    writeInt("theme_custom_prisms", std::clamp<int>(g_customTheme.prisms, 0, 2));
    writeInt("theme_custom_moving_platforms", std::clamp<int>(g_customTheme.movingPlatforms, 0, 2));
    writeInt("theme_custom_platform_borders", std::clamp<int>(g_customTheme.platformBorders, 0, 2));
    writeInt("theme_custom_falling_platforms", std::clamp<int>(g_customTheme.fallingPlatforms, 0, 2));
    writeInt("theme_custom_bumpers", std::clamp<int>(g_customTheme.bumpers, 0, 2));
    writeInt("theme_custom_switches", std::clamp<int>(g_customTheme.switches, 0, 2));
    writeInt("theme_custom_hint_tile", std::clamp<int>(g_customTheme.hintTile, 0, 2));
    writeInt("theme_custom_hint_ghost", std::clamp<int>(g_customTheme.hintGhost, 0, 2));
    writeInt("theme_custom_cube_shatter", std::clamp<int>(g_customTheme.cubeShatter, 0, 2));
    writeInt("theme_custom_overlap_effect", std::clamp<int>(g_customTheme.overlapEffect, 0, 2));
    writeInt("theme_custom_shrinkers", std::clamp<int>(g_customTheme.shrinkers, 0, 2));
    writeInt("theme_custom_finish_platform", std::clamp<int>(g_customTheme.finishPlatform, 0, 2));
    writeInt("theme_custom_finish_effect", std::clamp<int>(g_customTheme.finishEffect, 0, 2));
    writeInt("preview_level_theme", std::clamp<int>(g_previewLevelTheme, 0, 3));
    writeInt("timer_mode", timerMode);
    writeFloat("timer_size", timerSize);
    writeInt("timer_pos", timerPos);
    writeInt("edge_timer", edgeTimer);
    writeInt("prism_counter_type", prismCounterType);
    writeFloat("prism_counter_size", prismCounterSize);
    writeInt("prism_counter_pos", prismCounterPos);
    writeInt("timer_bg_opacity", timerBgOpacity);
    writeInt("prism_bg_opacity", prismBgOpacity);
    writeInt("timer_shadow_opacity", timerShadowOpacity);
    writeInt("prism_shadow_opacity", prismShadowOpacity);
    writeFloat("minimap_width", minimapWidth);
    writeInt("minimap_width_override", minimapWidthOverride);
    writeInt("minimap_width_ini", minimapWidthIni);
    writeFloat("minimap_height", minimapHeight);
    writeInt("minimap_height_override", minimapHeightOverride);
    writeInt("minimap_height_ini", minimapHeightIni);
    writeFloat("minimap_range", minimapRange);
    writeInt("minimap_range_override", minimapRangeOverride);
    writeFloat("minimap_cell_w_ini", minimapCellWIni);
    writeFloat("minimap_cell_h_ini", minimapCellHIni);
    writeInt("minimap_bg_opacity", minimapBgOpacity);
    writeInt("minimap_enable", minimapEnable);
    writeInt("minimap_enable_override", minimapEnableOverride);
    writeInt("minimap_visible_ini", minimapVisibleIni);
    writeInt("minimap_pos", minimapPos);
    writeInt("minimap_pos_override", minimapPosOverride);
    writeInt("minimap_align_x_ini", minimapAlignXIni);
    writeInt("minimap_align_y_ini", minimapAlignYIni);
    writeInt("speedometer_enable", speedometerEnable);
    writeFloat("speedometer_size", speedometerSize);
    writeInt("speedometer_bg_opacity", speedometerBgOpacity);
    writeInt("speedometer_shadow_opacity", speedometerShadowOpacity);
    writeInt("speedometer_pos", speedometerPos);
    writeInt("display_mode", GetDisplayMode());
    writeInt("window_width", (g_customWinW >= 384) ? g_customWinW : 0);
    writeInt("window_height", (g_customWinH >= 240) ? g_customWinH : 0);
    writeInt("window_width_ini", (g_lastIniWinW >= 0) ? g_lastIniWinW : -1);
    writeInt("window_height_ini", (g_lastIniWinH >= 0) ? g_lastIniWinH : -1);
    writeInt("motion_blur", (g_motionBlur <= 3u) ? g_motionBlur : 0);
    writeInt("blur_mode", (g_blurMode <= 2u) ? g_blurMode : 2);
    writeInt("winter_theme", (g_winterTheme <= 2u) ? g_winterTheme : 0);
    writeInt("camera_follow", (g_camFollow <= 2u) ? g_camFollow : 0);
    writeInt("roll_cancel", (g_rollCancel != 0) ? 1 : 0);
    writeInt("checkpoint_notif", (g_checkpointNotif <= 3u) ? g_checkpointNotif : 0);
    writeInt("ghost_pb", (g_ghostPb <= 4u) ? g_ghostPb : 0);
    writeInt("ghost_any_pct", (g_ghostAnyPct <= 4u) ? g_ghostAnyPct : 0);
    writeInt("ghost_100_pct", (g_ghost100Pct <= 4u) ? g_ghost100Pct : 0);
    writeInt("ghost_edge_timer", (g_ghostEdgeTimer != 0) ? 1 : 0);
    writeInt("ghost_indicator", (g_ghostIndicator != 0) ? 1 : 0);
    writeInt("hud_avoid_overlap", (g_hudAutoStack != 0) ? 1 : 0);
    writeInt("timer_offset_x", std::clamp(g_timerOffX, -1000, 1000));
    writeInt("timer_offset_y", std::clamp(g_timerOffY, -1000, 1000));
    writeInt("prism_counter_offset_x", std::clamp(g_prismOffX, -1000, 1000));
    writeInt("prism_counter_offset_y", std::clamp(g_prismOffY, -1000, 1000));
    writeInt("minimap_offset_x", std::clamp(g_minimapOffX, -1000, 1000));
    writeInt("minimap_offset_y", std::clamp(g_minimapOffY, -1000, 1000));
    writeInt("minimap_offset_x_override", (g_minimapOffXOverride != 0) ? 1 : 0);
    writeInt("minimap_offset_y_override", (g_minimapOffYOverride != 0) ? 1 : 0);
    writeInt("minimap_offset_x_ini", (g_lastIniMinimapOffX != kIniMinimapOffUnset) ? g_lastIniMinimapOffX : g_iniMinimapOffX);
    writeInt("minimap_offset_y_ini", (g_lastIniMinimapOffY != kIniMinimapOffUnset) ? g_lastIniMinimapOffY : g_iniMinimapOffY);
    writeInt("speedometer_offset_x", std::clamp(g_speedometerOffX, -1000, 1000));
    writeInt("speedometer_offset_y", std::clamp(g_speedometerOffY, -1000, 1000));
    CustomCatIni_AppendToIni(&out);

    wchar_t tmpPath[MAX_PATH + 16]{};
    if (std::swprintf(tmpPath, MAX_PATH + 16, L"%ls.tmp", iniPath) <= 0) return;

    HANDLE hFile = CreateFileW(
        tmpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) return;

    const char* ptr = out.data();
    size_t remaining = out.size();
    bool writeOk = true;
    while (remaining > 0) {
        DWORD chunk = static_cast<DWORD>((std::min)(remaining, static_cast<size_t>(65536)));
        DWORD written = 0;
        if (!WriteFile(hFile, ptr, chunk, &written, nullptr) || written != chunk) {
            writeOk = false;
            break;
        }
        ptr += written;
        remaining -= written;
    }
    CloseHandle(hFile);

    if (!writeOk) {
        DeleteFileW(tmpPath);
        return;
    }

    bool moved = false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (MoveFileExW(tmpPath, iniPath, MOVEFILE_REPLACE_EXISTING)) {
            moved = true;
            break;
        }
        Sleep(5);
    }
    if (!moved) {
        DeleteFileW(tmpPath);
    }
}

struct LegacyTtsavSnapshot {
    bool hasUiScale = false;      double uiScale = 1.0;
    bool hasUiScaleIni = false;   double uiScaleIni = 0.0;
    bool hasUiAuto = false;       double uiAuto = 1.0;
    bool hasUiAutoIni = false;    double uiAutoIni = -1.0;
    bool hasCamDist = false;      double camDist = 1.0;
    bool hasCamDistIni = false;   double camDistIni = 0.0;
    bool hasCamFov = false;       double camFov = -1.0;
    bool hasCamFovIni = false;    double camFovIni = -99.0;
    bool hasTimeFmt = false;      double timeFmt = 0.0;
    bool hasSkipIntro = false;    double skipIntro = 0.0;
    bool hasMusicStart = false;   double musicStart = 0.0;
    bool hasMusicPlaylist = false;double musicPlaylist = 0.0;
    bool hasPrismVfx = false;     double prismVfx = 1.0;
    bool hasChromaAb = false;     double chromaAb = 1.0;
    bool hasAaSamples = false;    double aaSamples = 8.0;
    bool hasFinishEffect = false; double finishEffect = 0.0;
    bool hasFinishPlatform = false;double finishPlatform = 0.0;
    bool hasColorTheme = false;   double colorTheme = 0.0;
    bool hasTimerMode = false;    double timerMode = 3.0;
    bool hasTimerSize = false;    double timerSize = 1.0;
    bool hasTimerPos = false;     double timerPos = 1.0;
    bool hasEdgeTimer = false;    double edgeTimer = 0.0;
};

LegacyTtsavSnapshot g_legacySnap{};
bool g_legacyTtsavCaptured = false;

static bool LoadModSettingsFromIni(bool* outNeedsResave) {
    if (outNeedsResave != nullptr) *outNeedsResave = true;

    wchar_t iniPath[MAX_PATH]{};
    if (!GetModSettingsPathW(iniPath, MAX_PATH, false)) return false;

    HANDLE hFile = CreateFileW(
        iniPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart < 0 || fileSize.QuadPart > 1048576) {
        CloseHandle(hFile);
        return false;
    }

    std::string data(static_cast<size_t>(fileSize.QuadPart), '\0');
    size_t totalRead = 0;
    while (totalRead < data.size()) {
        DWORD toRead = static_cast<DWORD>((std::min)(data.size() - totalRead, static_cast<size_t>(65536)));
        DWORD got = 0;
        if (!ReadFile(hFile, &data[totalRead], toRead, &got, nullptr) || got == 0) break;
        totalRead += got;
    }
    CloseHandle(hFile);
    data.resize(totalRead);

    // Strip UTF-8 BOM if user edited the INI in Notepad
    size_t pos = 0;
    if (data.size() >= 3 &&
        static_cast<uint8_t>(data[0]) == 0xEF &&
        static_cast<uint8_t>(data[1]) == 0xBB &&
        static_cast<uint8_t>(data[2]) == 0xBF) {
        pos = 3;
    }

    enum ModIniSec { MOD_INI_NONE = 0, MOD_INI_EDGEMOD, MOD_INI_CUSTOM_LAST_IDX };
    ModIniSec curSec = MOD_INI_NONE;
    CustomCatIni_ResetLoaded();
    int32_t schemaVer = 0;
    uint64_t seenMask = 0;
    uint64_t seenMask2 = 0;
    constexpr uint64_t kAllModKeysMask = (1ull << 54) - 1ull;
    constexpr uint64_t kAllModKeysMask2 = (1ull << 53) - 1ull;
    uint8_t legacyColorTheme = 0;
    bool hasThemeMode = false;

    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        size_t lineEnd = (nl == std::string::npos) ? data.size() : nl;
        const char* p = data.data() + pos;
        const char* end = data.data() + lineEnd;
        pos = (nl == std::string::npos) ? data.size() : (nl + 1);

        TrimAsciiInPlace(p, end);
        if (p >= end || *p == ';' || *p == '#') continue;

        if (*p == '[') {
            const char* close = static_cast<const char*>(std::memchr(p + 1, ']', static_cast<size_t>(end - (p + 1))));
            if (close != nullptr) {
                const char* secP = p + 1;
                const char* secE = close;
                TrimAsciiInPlace(secP, secE);
                if (AsciiEqIc(secP, secE, "edgemod")) curSec = MOD_INI_EDGEMOD;
                else if (AsciiEqIc(secP, secE, "custom_last_idx")) curSec = MOD_INI_CUSTOM_LAST_IDX;
                else curSec = MOD_INI_NONE;
            }
            continue;
        }

        if (curSec == MOD_INI_NONE) continue;

        const char* eq = static_cast<const char*>(std::memchr(p, '=', static_cast<size_t>(end - p)));
        if (eq == nullptr) continue;

        const char* kP = p;
        const char* kE = eq;
        TrimAsciiInPlace(kP, kE);
        const char* vP = eq + 1;
        const char* vE = end;
        TrimAsciiInPlace(vP, vE);
        if (kP >= kE) continue;

        if (curSec == MOD_INI_CUSTOM_LAST_IDX) {
            int32_t iv = 0;
            if (ParseAsciiInt(vP, vE, &iv)) {
                CustomCatIni_SetLastIdx(kP, static_cast<size_t>(kE - kP), iv);
            }
            continue;
        }

        double dv = 0.0;
        int32_t iv = 0;

        if (AsciiEqIc(kP, kE, "last_custom_cat")) {
            CustomCatIni_SetLastCat(vP, static_cast<size_t>(vE - vP));
            continue;
        }
        if (AsciiEqIc(kP, kE, "schema_version")) {
            if (ParseAsciiInt(vP, vE, &iv)) schemaVer = iv;
        } else if (AsciiEqIc(kP, kE, "ui_scale")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (ClampUiScale(&fv)) { g_uiScale = fv; seenMask |= (1u << 0); }
            }
        } else if (AsciiEqIc(kP, kE, "ui_scale_ini")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (std::isfinite(fv)) { g_lastIniScale = fv; seenMask |= (1u << 1); }
            }
        } else if (AsciiEqIc(kP, kE, "ui_auto")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_autoScale = (iv != 0) ? 1u : 0u;
                seenMask |= (1u << 2);
            }
        } else if (AsciiEqIc(kP, kE, "ui_auto_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && (iv == -1 || iv == 0 || iv == 1)) {
                g_lastIniAuto = static_cast<int8_t>(iv);
                seenMask |= (1u << 3);
            }
        } else if (AsciiEqIc(kP, kE, "cam_dist")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (IsValidCamValue(kDistDesc, fv)) { g_camDist = fv; seenMask |= (1u << 4); }
            }
        } else if (AsciiEqIc(kP, kE, "cam_dist_ini")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (fv == kDistDesc.unsetFlt || IsValidCamValue(kDistDesc, fv)) {
                    g_lastIniDist = fv;
                    seenMask |= (1u << 5);
                }
            }
        } else if (AsciiEqIc(kP, kE, "cam_fov")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (IsValidCamValue(kFovDesc, fv)) { g_camFov = fv; seenMask |= (1u << 6); }
            }
        } else if (AsciiEqIc(kP, kE, "cam_fov_ini")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (fv == kFovDesc.unsetFlt || IsValidCamValue(kFovDesc, fv)) {
                    g_lastIniFov = fv;
                    seenMask |= (1u << 7);
                }
            }
        } else if (AsciiEqIc(kP, kE, "time_fmt")) {
            if (ParseAsciiInt(vP, vE, &iv) && (iv == 0 || iv == 1)) {
                g_timeFmt = static_cast<uint8_t>(iv);
                seenMask |= (1u << 8);
            }
        } else if (AsciiEqIc(kP, kE, "skip_intro")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_skipIntro = (iv != 0) ? 1u : 0u;
                seenMask |= (1u << 9);
            }
        } else if (AsciiEqIc(kP, kE, "turbo_mode")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_turboMode = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 19);
            }
        } else if (AsciiEqIc(kP, kE, "music_start")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_musicStart = (iv != 0) ? 1u : 0u;
                seenMask |= (1u << 10);
            }
        } else if (AsciiEqIc(kP, kE, "music_playlist")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_musicPlaylist = (iv != 0) ? 1u : 0u;
                seenMask |= (1u << 11);
            }
        } else if (AsciiEqIc(kP, kE, "mute_unfocused")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_muteUnfocused = (iv != 0) ? 1u : 0u;
                seenMask |= (1u << 22);
            }
        } else if (AsciiEqIc(kP, kE, "prism_vfx")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 3) {
                g_prismVfx = static_cast<uint8_t>(iv);
                seenMask |= (1u << 12);
            }
        } else if (AsciiEqIc(kP, kE, "chroma_ab")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_chromaAb = (iv != 0) ? 1u : 0u;
                seenMask |= (1u << 13);
            }
        } else if (AsciiEqIc(kP, kE, "aa_samples")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 16) {
                g_aaSamples = iv;
                seenMask |= (1u << 14);
            }
        } else if (AsciiEqIc(kP, kE, "finish_effect")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_finishEffect = static_cast<uint8_t>(iv);
                seenMask |= (1u << 15);
            }
        } else if (AsciiEqIc(kP, kE, "finish_platform")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_finishPlatform = static_cast<uint8_t>(iv);
                seenMask |= (1u << 16);
            }
        } else if (AsciiEqIc(kP, kE, "color_theme")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                legacyColorTheme = static_cast<uint8_t>(iv);
                if (!hasThemeMode) g_colorTheme = legacyColorTheme;
                seenMask |= (1u << 17);
            }
        } else if (AsciiEqIc(kP, kE, "theme_mode")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 3) {
                g_colorTheme = static_cast<uint8_t>(iv);
                hasThemeMode = true;
                seenMask2 |= (1ull << 0);
            }
        } else if (AsciiEqIc(kP, kE, "theme_custom_inited")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_customThemeInited = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 1);
            }
        } else if (AsciiEqIc(kP, kE, "theme_custom_terrain")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.terrain = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 2); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_wall_gradient")) {
            if (ParseAsciiInt(vP, vE, &iv)) { g_customTheme.wallGradient = (iv != 0) ? 1u : 0u; seenMask2 |= (1ull << 3); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_planets")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.planets = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 4); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_stars")) {
            if (ParseAsciiInt(vP, vE, &iv)) { g_customTheme.stars = (iv != 0) ? 1u : 0u; seenMask2 |= (1ull << 5); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_player_cube")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.playerCube = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 6); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_dark_cube")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.darkCube = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 7); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_cube_distortion")) {
            if (ParseAsciiInt(vP, vE, &iv)) { g_customTheme.cubeDistortion = (iv != 0) ? 1u : 0u; seenMask2 |= (1ull << 8); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_prisms")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.prisms = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 9); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_moving_platforms")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.movingPlatforms = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 10); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_platform_borders")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.platformBorders = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 11); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_falling_platforms")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.fallingPlatforms = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 12); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_bumpers")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.bumpers = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 13); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_switches")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.switches = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 14); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_hint_tile")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.hintTile = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 20); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_hint_ghost")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.hintGhost = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 21); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_cube_shatter")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.cubeShatter = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 22); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_overlap_effect")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.overlapEffect = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 49); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_shrinkers")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.shrinkers = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 15); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_finish_platform")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.finishPlatform = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 16); }
        } else if (AsciiEqIc(kP, kE, "theme_custom_finish_effect")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) { g_customTheme.finishEffect = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 17); }
        } else if (AsciiEqIc(kP, kE, "preview_level_theme")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 3) { g_previewLevelTheme = static_cast<uint8_t>(iv); seenMask2 |= (1ull << 18); }
        } else if (AsciiEqIc(kP, kE, "timer_mode")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 3) {
                g_timerMode = static_cast<uint8_t>(iv);
                seenMask |= (1u << 18);
            }
        } else if (AsciiEqIc(kP, kE, "timer_size")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (fv < 0.25f) fv = 0.25f;
                if (fv > 2.0f) fv = 2.0f;
                g_timerSize = g_timerSizePresets[NearestTimerSizeIdx(fv)];
                seenMask |= (1u << 19);
            }
        } else if (AsciiEqIc(kP, kE, "timer_pos")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv < static_cast<int>(HUD_POS_COUNT)) {
                g_timerPos = static_cast<uint8_t>(iv);
                seenMask |= (1u << 20);
            }
        } else if (AsciiEqIc(kP, kE, "edge_timer")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_edgeTimerMode = static_cast<uint8_t>(iv);
                seenMask |= (1u << 21);
            }
        } else if (AsciiEqIc(kP, kE, "prism_counter_type")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_prismCounterType = static_cast<uint8_t>(iv);
                seenMask |= (1u << 23);
            }
        } else if (AsciiEqIc(kP, kE, "prism_counter_size")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (fv < 0.25f) fv = 0.25f;
                if (fv > 2.0f) fv = 2.0f;
                g_prismCounterSize = g_timerSizePresets[NearestTimerSizeIdx(fv)];
                seenMask |= (1u << 29);
            }
        } else if (AsciiEqIc(kP, kE, "prism_counter_pos")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv < static_cast<int>(HUD_POS_COUNT)) {
                g_prismCounterPos = static_cast<uint8_t>(iv);
                seenMask |= (1u << 24);
            }
        } else if (AsciiEqIc(kP, kE, "timer_bg_opacity")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 100) {
                g_timerBgOpacity = std::clamp(((iv + 5) / 10) * 10, 0, 100);
                seenMask |= (1u << 25);
            }
        } else if (AsciiEqIc(kP, kE, "prism_bg_opacity")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 100) {
                g_prismBgOpacity = std::clamp(((iv + 5) / 10) * 10, 0, 100);
                seenMask |= (1u << 26);
            }
        } else if (AsciiEqIc(kP, kE, "timer_shadow_opacity")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 100) {
                g_timerShadowOpacity = std::clamp(((iv + 5) / 10) * 10, 0, 100);
                seenMask |= (1u << 27);
            }
        } else if (AsciiEqIc(kP, kE, "prism_shadow_opacity")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 100) {
                g_prismShadowOpacity = std::clamp(((iv + 5) / 10) * 10, 0, 100);
                seenMask |= (1u << 28);
            }
        } else if (AsciiEqIc(kP, kE, "cube_distortion")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_cubeDistortion = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 30);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_width")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = std::clamp(static_cast<float>(dv), 0.5f, 2.5f);
                g_minimapWidth = g_uiScalePresets[NearestMinimapPresetIdx(fv)];
                seenMask |= (1ull << 31);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_width_override")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapWidthOverride = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 32);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_width_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv > 0) {
                g_lastIniMinimapWidth = iv;
                seenMask |= (1ull << 33);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_height")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = std::clamp(static_cast<float>(dv), 0.5f, 2.5f);
                g_minimapHeight = g_uiScalePresets[NearestMinimapPresetIdx(fv)];
                seenMask |= (1ull << 34);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_height_override")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapHeightOverride = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 35);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_height_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv > 0) {
                g_lastIniMinimapHeight = iv;
                seenMask |= (1ull << 36);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_range")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = std::clamp(static_cast<float>(dv), 0.5f, 2.5f);
                g_minimapRange = g_uiScalePresets[NearestMinimapPresetIdx(fv)];
                seenMask |= (1ull << 37);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_range_override")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapRangeOverride = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 38);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_cell_w_ini")) {
            if (ParseAsciiDouble(vP, vE, &dv) && dv > 0.0) {
                g_lastIniMinimapCellW = static_cast<float>(dv);
                seenMask |= (1ull << 39);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_cell_h_ini")) {
            if (ParseAsciiDouble(vP, vE, &dv) && dv > 0.0) {
                g_lastIniMinimapCellH = static_cast<float>(dv);
                seenMask |= (1ull << 40);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_bg_opacity")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 100) {
                g_minimapBgOpacity = std::clamp(((iv + 5) / 10) * 10, 0, 100);
                seenMask |= (1ull << 41);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_enable")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapEnable = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 42);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_enable_override")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapEnableOverride = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 43);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_visible_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && (iv == -1 || iv == 0 || iv == 1)) {
                g_lastIniMinimapVisible = static_cast<int8_t>(iv);
                seenMask |= (1ull << 44);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_pos")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv < static_cast<int>(HUD_POS_COUNT)) {
                g_minimapPos = static_cast<uint8_t>(iv);
                seenMask |= (1ull << 45);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_pos_override")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapPosOverride = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 46);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_align_x_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && (iv == -1 || (iv >= 0 && iv <= 2))) {
                g_lastIniMinimapAlignX = iv;
                seenMask |= (1ull << 47);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_align_y_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && (iv == -1 || (iv >= 0 && iv <= 2))) {
                g_lastIniMinimapAlignY = iv;
                seenMask |= (1ull << 48);
            }
        } else if (AsciiEqIc(kP, kE, "speedometer_enable")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_speedometerEnable = (iv != 0) ? 1u : 0u;
                seenMask |= (1ull << 49);
            }
        } else if (AsciiEqIc(kP, kE, "speedometer_size")) {
            if (ParseAsciiDouble(vP, vE, &dv)) {
                float fv = static_cast<float>(dv);
                if (fv < 0.25f) fv = 0.25f;
                if (fv > 2.0f) fv = 2.0f;
                g_speedometerSize = g_timerSizePresets[NearestTimerSizeIdx(fv)];
                seenMask |= (1ull << 50);
            }
        } else if (AsciiEqIc(kP, kE, "speedometer_bg_opacity")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 100) {
                g_speedometerBgOpacity = std::clamp(((iv + 5) / 10) * 10, 0, 100);
                seenMask |= (1ull << 51);
            }
        } else if (AsciiEqIc(kP, kE, "speedometer_shadow_opacity")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 100) {
                g_speedometerShadowOpacity = std::clamp(((iv + 5) / 10) * 10, 0, 100);
                seenMask |= (1ull << 52);
            }
        } else if (AsciiEqIc(kP, kE, "speedometer_pos")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv < static_cast<int>(HUD_POS_COUNT)) {
                g_speedometerPos = static_cast<uint8_t>(iv);
                seenMask |= (1ull << 53);
            }
        } else if (AsciiEqIc(kP, kE, "display_mode")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_displayMode = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 23);
            }
        } else if (AsciiEqIc(kP, kE, "window_width")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0) {
                g_customWinW = iv;
                seenMask2 |= (1ull << 24);
            }
        } else if (AsciiEqIc(kP, kE, "window_height")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0) {
                g_customWinH = iv;
                seenMask2 |= (1ull << 25);
            }
        } else if (AsciiEqIc(kP, kE, "window_width_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1) {
                g_lastIniWinW = iv;
                seenMask2 |= (1ull << 26);
            }
        } else if (AsciiEqIc(kP, kE, "window_height_ini")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1) {
                g_lastIniWinH = iv;
                seenMask2 |= (1ull << 27);
            }
        } else if (AsciiEqIc(kP, kE, "motion_blur")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 3) {
                g_motionBlur = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 28);
            }
        } else if (AsciiEqIc(kP, kE, "blur_mode")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_blurMode = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 29);
            }
        } else if (AsciiEqIc(kP, kE, "winter_theme")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_winterTheme = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 52);
            }
        } else if (AsciiEqIc(kP, kE, "camera_follow")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 2) {
                g_camFollow = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 30);
            } else if (ParseAsciiInt(vP, vE, &iv) && iv == 3) {
                g_camFollow = 2u; // migrate removed value -> tight (resaves cleanly)
            }
        } else if (AsciiEqIc(kP, kE, "roll_cancel")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_rollCancel = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 31);
            }
        } else if (AsciiEqIc(kP, kE, "checkpoint_notif")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 3) {
                g_checkpointNotif = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 51);
            }
        } else if (AsciiEqIc(kP, kE, "hud_avoid_overlap")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_hudAutoStack = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 32);
            }
        } else if (AsciiEqIc(kP, kE, "hud_auto_stack")) {
            if (ParseAsciiInt(vP, vE, &iv) && (seenMask2 & (1ull << 32)) == 0) {
                g_hudAutoStack = (iv != 0) ? 1u : 0u;
            }
        } else if (AsciiEqIc(kP, kE, "timer_offset_x")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_timerOffX = iv;
                seenMask2 |= (1ull << 33);
            }
        } else if (AsciiEqIc(kP, kE, "timer_offset_y")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_timerOffY = iv;
                seenMask2 |= (1ull << 34);
            }
        } else if (AsciiEqIc(kP, kE, "prism_counter_offset_x")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_prismOffX = iv;
                seenMask2 |= (1ull << 35);
            }
        } else if (AsciiEqIc(kP, kE, "prism_counter_offset_y")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_prismOffY = iv;
                seenMask2 |= (1ull << 36);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_offset_x")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_minimapOffX = iv;
                seenMask2 |= (1ull << 37);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_offset_y")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_minimapOffY = iv;
                seenMask2 |= (1ull << 38);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_offset_x_override")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapOffXOverride = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 39);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_offset_y_override")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_minimapOffYOverride = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 40);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_offset_x_ini")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_lastIniMinimapOffX = iv;
                seenMask2 |= (1ull << 41);
            }
        } else if (AsciiEqIc(kP, kE, "minimap_offset_y_ini")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_lastIniMinimapOffY = iv;
                seenMask2 |= (1ull << 42);
            }
        } else if (AsciiEqIc(kP, kE, "speedometer_offset_x")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_speedometerOffX = iv;
                seenMask2 |= (1ull << 43);
            }
        } else if (AsciiEqIc(kP, kE, "speedometer_offset_y")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= -1000 && iv <= 1000) {
                g_speedometerOffY = iv;
                seenMask2 |= (1ull << 44);
            }
        } else if (AsciiEqIc(kP, kE, "ghost_pb")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 4) {
                g_ghostPb = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 45);
            }
        } else if (AsciiEqIc(kP, kE, "ghost_edge_timer")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_ghostEdgeTimer = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 46);
            }
        } else if (AsciiEqIc(kP, kE, "ghost_indicator")) {
            if (ParseAsciiInt(vP, vE, &iv)) {
                g_ghostIndicator = (iv != 0) ? 1u : 0u;
                seenMask2 |= (1ull << 50);
            }
        } else if (AsciiEqIc(kP, kE, "ghost_any_pct")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 4) {
                g_ghostAnyPct = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 47);
            }
        } else if (AsciiEqIc(kP, kE, "ghost_100_pct")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 4) {
                g_ghost100Pct = static_cast<uint8_t>(iv);
                seenMask2 |= (1ull << 48);
            }
        } else if (AsciiEqIc(kP, kE, "ghost_mode")) {
            if (ParseAsciiInt(vP, vE, &iv) && iv >= 0 && iv <= 3) {
                if ((seenMask2 & ((1ull << 45) | (1ull << 47) | (1ull << 48))) == 0) {
                    g_ghostPb     = (iv == 1) ? 1u : 0u;
                    g_ghostAnyPct = (iv == 2) ? 1u : 0u;
                    g_ghost100Pct = (iv == 3) ? 1u : 0u;
                }
            }
        } else if (AsciiEqIc(kP, kE, "pb_ghost")) {
            if (ParseAsciiInt(vP, vE, &iv) && (seenMask2 & (1ull << 45)) == 0) {
                g_ghostPb = (iv != 0) ? 1u : 0u;
            }
        }
    }

    if (!hasThemeMode) {
        g_customTheme = MakePresetThemeSettings(legacyColorTheme);
        g_customTheme.finishEffect   = (g_finishEffect <= 2u) ? g_finishEffect : 0u;
        g_customTheme.finishPlatform = (g_finishPlatform <= 2u) ? g_finishPlatform : 0u;
        g_customTheme.cubeDistortion = (g_cubeDistortion != 0) ? 1u : 0u;
        bool isExactPc     = (legacyColorTheme == 0u && g_customTheme.finishEffect == 0u && g_customTheme.finishPlatform == 0u && g_customTheme.cubeDistortion == 0u);
        bool isExactMobile = (legacyColorTheme == 1u && g_customTheme.finishEffect == 1u && g_customTheme.finishPlatform == 1u && g_customTheme.cubeDistortion == 0u);
        bool isExactJava   = (legacyColorTheme == 2u && g_customTheme.finishEffect == 2u && g_customTheme.finishPlatform == 2u && g_customTheme.cubeDistortion == 1u);
        if (isExactPc || isExactMobile || isExactJava) {
            g_colorTheme = legacyColorTheme;
            g_customThemeInited = 0;
        } else {
            g_colorTheme = 3u;
            g_customThemeInited = 1u;
        }
    } else {
        if ((seenMask2 & (1ull << 20)) == 0) {
            g_customTheme.hintTile = g_customTheme.switches;
        }
    }

    if (outNeedsResave != nullptr) {
        *outNeedsResave = (schemaVer != kModIniSchemaVersion) || (seenMask != kAllModKeysMask) || (seenMask2 != kAllModKeysMask2);
    }
    return true;
}

static void ApplyLegacyTtsavSnapshot() {
    if (!g_legacyTtsavCaptured) return;
    const auto& s = g_legacySnap;

    if (s.hasUiScale) {
        float fv = static_cast<float>(s.uiScale);
        if (ClampUiScale(&fv)) g_uiScale = fv;
    }
    if (s.hasUiScaleIni) {
        float fv = static_cast<float>(s.uiScaleIni);
        if (std::isfinite(fv)) g_lastIniScale = fv;
    }
    if (s.hasUiAuto) {
        g_autoScale = (static_cast<int>(std::lrint(s.uiAuto)) != 0) ? 1u : 0u;
    }
    if (s.hasUiAutoIni) {
        int iv = static_cast<int>(std::lrint(s.uiAutoIni));
        if (iv == 0 || iv == 1) g_lastIniAuto = static_cast<int8_t>(iv);
    }
    if (s.hasCamDist) {
        float fv = static_cast<float>(s.camDist);
        if (IsValidCamValue(kDistDesc, fv)) g_camDist = fv;
    }
    if (s.hasCamDistIni) {
        float fv = static_cast<float>(s.camDistIni);
        if (IsValidCamValue(kDistDesc, fv)) g_lastIniDist = fv;
    }
    if (s.hasCamFov) {
        float fv = static_cast<float>(s.camFov);
        if (IsValidCamValue(kFovDesc, fv)) g_camFov = fv;
    }
    if (s.hasCamFovIni) {
        float fv = static_cast<float>(s.camFovIni);
        if (IsValidCamValue(kFovDesc, fv)) g_lastIniFov = fv;
    }
    if (s.hasTimeFmt) {
        int iv = static_cast<int>(std::lrint(s.timeFmt));
        if (iv == 0 || iv == 1) g_timeFmt = static_cast<uint8_t>(iv);
    }
    if (s.hasSkipIntro) {
        g_skipIntro = (static_cast<int>(std::lrint(s.skipIntro)) != 0) ? 1u : 0u;
    }
    if (s.hasMusicStart) {
        g_musicStart = (static_cast<int>(std::lrint(s.musicStart)) != 0) ? 1u : 0u;
    }
    if (s.hasMusicPlaylist) {
        g_musicPlaylist = (static_cast<int>(std::lrint(s.musicPlaylist)) != 0) ? 1u : 0u;
    }
    if (s.hasPrismVfx) {
        int iv = static_cast<int>(std::lrint(s.prismVfx));
        if (iv >= 0 && iv <= 3) g_prismVfx = static_cast<uint8_t>(iv);
    }
    if (s.hasChromaAb) {
        g_chromaAb = (static_cast<int>(std::lrint(s.chromaAb)) != 0) ? 1u : 0u;
    }
    if (s.hasAaSamples) {
        int iv = static_cast<int>(std::lrint(s.aaSamples));
        if (iv >= 0 && iv <= 16) g_aaSamples = iv;
    }
    if (s.hasFinishEffect) {
        int iv = static_cast<int>(std::lrint(s.finishEffect));
        if (iv >= 0 && iv <= 2) g_finishEffect = static_cast<uint8_t>(iv);
    }
    if (s.hasFinishPlatform) {
        int iv = static_cast<int>(std::lrint(s.finishPlatform));
        if (iv >= 0 && iv <= 2) g_finishPlatform = static_cast<uint8_t>(iv);
    }
    if (s.hasColorTheme) {
        int iv = static_cast<int>(std::lrint(s.colorTheme));
        if (iv >= 0 && iv <= 2) g_colorTheme = static_cast<uint8_t>(iv);
    }
    if (s.hasTimerMode) {
        int iv = static_cast<int>(std::lrint(s.timerMode));
        if (iv >= 0 && iv <= 3) g_timerMode = static_cast<uint8_t>(iv);
    }
    if (s.hasTimerSize) {
        float fv = static_cast<float>(s.timerSize);
        if (fv < 0.25f) fv = 0.25f;
        if (fv > 2.0f) fv = 2.0f;
        g_timerSize = g_timerSizePresets[NearestTimerSizeIdx(fv)];
    }
    if (s.hasTimerPos) {
        int iv = static_cast<int>(std::lrint(s.timerPos));
        if (iv >= 0 && iv < static_cast<int>(HUD_POS_COUNT)) g_timerPos = static_cast<uint8_t>(iv);
    }
    if (s.hasEdgeTimer) {
        int iv = static_cast<int>(std::lrint(s.edgeTimer));
        if (iv >= 0 && iv <= 2) g_edgeTimerMode = static_cast<uint8_t>(iv);
    }
}

static bool ReconcileCamIniOverride(const CamIniDesc& d) {
    bool changed = false;
    if (*d.gIni != d.unsetFlt) {
        if (std::fabs(*d.gIni - *d.gLastIni) > 0.0005f) {
            *d.gLastIni = *d.gIni;
            *d.gVal = *d.gIni;
            changed = true;
        }
    } else if (*d.gLastIni != d.unsetFlt) {
        *d.gLastIni = d.unsetFlt;
        changed = true;
    }
    return changed;
}

static uint8_t __cdecl CaptureLegacyTtsav_Impl(void* saveObj, const char* nextKey) {
    if (saveObj == nullptr) return 0;

    if (!ModSettingsFileExists() &&
        *reinterpret_cast<const uint8_t*>(static_cast<const uint8_t*>(saveObj) + 8) == 7) {
        LegacyTtsavSnapshot snap{};
        snap.hasUiScale       = ReadTtsavDouble(saveObj, "uiScaleF", &snap.uiScale);
        snap.hasUiScaleIni    = ReadTtsavDouble(saveObj, "uiScaleFIni", &snap.uiScaleIni);
        snap.hasUiAuto        = ReadTtsavDouble(saveObj, "uiAuto", &snap.uiAuto);
        snap.hasUiAutoIni     = ReadTtsavDouble(saveObj, "uiAutoIni", &snap.uiAutoIni);
        snap.hasCamDist       = ReadTtsavDouble(saveObj, "camDist", &snap.camDist);
        snap.hasCamDistIni    = ReadTtsavDouble(saveObj, "camDistIni", &snap.camDistIni);
        snap.hasCamFov        = ReadTtsavDouble(saveObj, "camFov", &snap.camFov);
        snap.hasCamFovIni     = ReadTtsavDouble(saveObj, "camFovIni", &snap.camFovIni);
        snap.hasTimeFmt       = ReadTtsavDouble(saveObj, "timeFmt", &snap.timeFmt);
        snap.hasSkipIntro     = ReadTtsavDouble(saveObj, "skipIntro", &snap.skipIntro);
        snap.hasMusicStart    = ReadTtsavDouble(saveObj, "musicStart", &snap.musicStart);
        snap.hasMusicPlaylist = ReadTtsavDouble(saveObj, "musicPlaylist", &snap.musicPlaylist);
        snap.hasPrismVfx      = ReadTtsavDouble(saveObj, "prismVfx", &snap.prismVfx);
        snap.hasChromaAb      = ReadTtsavDouble(saveObj, "chromaAb", &snap.chromaAb);
        snap.hasAaSamples     = ReadTtsavDouble(saveObj, "aaSamples", &snap.aaSamples);
        snap.hasFinishEffect  = ReadTtsavDouble(saveObj, "finishEffect", &snap.finishEffect);
        snap.hasFinishPlatform= ReadTtsavDouble(saveObj, "finishPlatform", &snap.finishPlatform);
        snap.hasColorTheme    = ReadTtsavDouble(saveObj, "colorTheme", &snap.colorTheme);
        snap.hasTimerMode     = ReadTtsavDouble(saveObj, "timerMode", &snap.timerMode);
        snap.hasTimerSize     = ReadTtsavDouble(saveObj, "timerSize", &snap.timerSize);
        snap.hasTimerPos      = ReadTtsavDouble(saveObj, "timerPos", &snap.timerPos);
        snap.hasEdgeTimer     = ReadTtsavDouble(saveObj, "edgeTimer", &snap.edgeTimer);
        g_legacySnap = snap;
        g_legacyTtsavCaptured = true;
    }

    return reinterpret_cast<uint8_t(__thiscall*)(void*, const char*)>(0x51c660)(saveObj, nextKey);
}

static void __declspec(naked) hk_loadTtsav() {
    // At 0x492558: stack has [esp+4] = nextKey ("fullScreen" pushed at 0x492553), esi = saveObj
    __asm {
        push DWORD PTR [esp + 4]
        push esi
        call CaptureLegacyTtsav_Impl
        add esp, 8
        ret 4
    }
}

static void LoadModSettingsOnStartup_Impl(uint8_t* userSettings) {
    uint8_t legacyFx = (userSettings != nullptr) ? userSettings[0x1d] : 1u;

    g_uiScale       = 1.0f;
    g_lastIniScale  = 0.0f;
    g_autoScale     = 1;
    g_lastIniAuto   = -1;
    g_camDist       = kDistDesc.defFlt;
    g_lastIniDist   = kDistDesc.unsetFlt;
    g_camFov        = kFovDesc.defFlt;
    g_lastIniFov    = kFovDesc.unsetFlt;
    g_timeFmt       = 0;
    g_skipIntro     = 0;
    g_rollCancel     = 0;
    g_checkpointNotif = 0;
    g_ghostPb        = 0;
    g_ghostAnyPct    = 0;
    g_ghost100Pct    = 0;
    g_ghostEdgeTimer = 1;
    g_ghostIndicator = 1;
    g_turboMode      = 0;
    g_musicStart    = 0;
    g_musicPlaylist = 0;
    g_muteUnfocused = 0;
    g_prismVfx      = legacyFx ? 1u : 0u;
    g_chromaAb      = legacyFx ? 1u : 0u;
    g_aaSamples     = GetLegacyDefaultAa(legacyFx);
    g_finishEffect  = 0;
    g_finishPlatform= 0;
    g_colorTheme    = 0;
    g_cubeDistortion= 0;
    g_customTheme   = MakePresetThemeSettings(0);
    g_customThemeInited = 0;
    g_hudAutoStack  = 1;
    g_timerMode     = 3;
    g_timerSize     = 1.0f;
    g_timerPos      = HUD_POS_TR;
    g_timerOffX     = 0;
    g_timerOffY     = 0;
    g_edgeTimerMode = 0;
    g_prismCounterType   = 2;
    g_prismCounterSize   = 1.0f;
    g_prismCounterPos    = HUD_POS_TR;
    g_prismOffX          = 0;
    g_prismOffY          = 0;
    g_timerBgOpacity     = 70;
    g_prismBgOpacity     = 70;
    g_timerShadowOpacity = 0;
    g_prismShadowOpacity = 0;
    g_speedometerEnable        = 0;
    g_speedometerSize          = 1.0f;
    g_speedometerBgOpacity     = 70;
    g_speedometerShadowOpacity = 0;
    g_speedometerPos           = HUD_POS_BR;
    g_speedometerOffX          = 0;
    g_speedometerOffY          = 0;
    g_minimapEnable         = 1;
    g_minimapEnableOverride = 0;
    g_minimapWidth          = 1.0f;
    g_minimapHeight         = 1.0f;
    g_minimapRange          = 1.0f;
    g_minimapWidthOverride  = 0;
    g_minimapHeightOverride = 0;
    g_minimapRangeOverride  = 0;
    g_minimapBgOpacity      = 70;
    g_minimapPos            = HUD_POS_TL;
    g_minimapPosOverride    = 0;
    g_minimapOffX           = 0;
    g_minimapOffY           = 0;
    g_minimapOffXOverride   = 0;
    g_minimapOffYOverride   = 0;
    g_lastIniMinimapVisible = -1;
    g_lastIniMinimapWidth   = 0;
    g_lastIniMinimapHeight  = 0;
    g_lastIniMinimapCellW   = 0.0f;
    g_lastIniMinimapCellH   = 0.0f;
    g_lastIniMinimapAlignX  = -1;
    g_lastIniMinimapAlignY  = -1;
    g_lastIniMinimapOffX    = kIniMinimapOffUnset;
    g_lastIniMinimapOffY    = kIniMinimapOffUnset;
    g_displayMode           = (userSettings != nullptr && userSettings[0x1e] == 0)
                                ? DISPLAY_MODE_WINDOWED
                                : DISPLAY_MODE_FULLSCREEN;
    g_customWinW            = 0;
    g_customWinH            = 0;
    g_lastIniWinW           = -1;
    g_lastIniWinH           = -1;

    bool needsResave = true;
    bool fileExisted = LoadModSettingsFromIni(&needsResave);
    bool dirty = !fileExisted || needsResave;

    if (!fileExisted && g_legacyTtsavCaptured) {
        ApplyLegacyTtsavSnapshot();
        g_customTheme = MakePresetThemeSettings((g_colorTheme <= 2u) ? g_colorTheme : 0u);
        g_customTheme.finishEffect   = (g_finishEffect <= 2u) ? g_finishEffect : 0u;
        g_customTheme.finishPlatform = (g_finishPlatform <= 2u) ? g_finishPlatform : 0u;
        g_customTheme.cubeDistortion = (g_cubeDistortion != 0) ? 1u : 0u;
        bool isExactPc     = (g_colorTheme == 0u && g_customTheme.finishEffect == 0u && g_customTheme.finishPlatform == 0u && g_customTheme.cubeDistortion == 0u);
        bool isExactMobile = (g_colorTheme == 1u && g_customTheme.finishEffect == 1u && g_customTheme.finishPlatform == 1u && g_customTheme.cubeDistortion == 0u);
        bool isExactJava   = (g_colorTheme == 2u && g_customTheme.finishEffect == 2u && g_customTheme.finishPlatform == 2u && g_customTheme.cubeDistortion == 1u);
        if (!isExactPc && !isExactMobile && !isExactJava) {
            g_colorTheme = 3u;
            g_customThemeInited = 1u;
        }
        dirty = true;
    }

    if (g_iniUiScale == 0.0f) {
        if (g_lastIniScale != 0.0f) {
            g_lastIniScale = 0.0f;
            dirty = true;
        }
    } else if (std::fabs(g_iniUiScale - g_lastIniScale) > 0.0005f) {
        g_uiScale = g_iniUiScale;
        g_lastIniScale = g_iniUiScale;
        dirty = true;
    }

    if (g_iniAutoScale < 0) {
        if (g_lastIniAuto != -1) {
            g_lastIniAuto = -1;
            dirty = true;
        }
    } else if (g_iniAutoScale != g_lastIniAuto) {
        g_autoScale = static_cast<uint32_t>(g_iniAutoScale);
        g_lastIniAuto = g_iniAutoScale;
        dirty = true;
    }

    if (ReconcileCamIniOverride(kDistDesc)) dirty = true;
    if (ReconcileCamIniOverride(kFovDesc))  dirty = true;

    {
        const uint8_t* st = *reinterpret_cast<const uint8_t* const*>(0x5f9058);
        float stCellW  = (st != nullptr) ? *reinterpret_cast<const float*>(st + 0x24) : 0.0f;
        float stCellH  = (st != nullptr) ? *reinterpret_cast<const float*>(st + 0x28) : 0.0f;
        int32_t stW    = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x2c) : 0;
        int32_t stH    = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x30) : 0;
        int32_t stOffX = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x34) : 0;
        int32_t stOffY = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x38) : 0;
        int32_t stAlX  = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x3c) : 0;
        int32_t stAlY  = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x40) : 0;
        int8_t  stVis  = (st != nullptr) ? (st[0x45] != 0 ? 1 : 0) : 1;

        g_iniMinimapCellW  = (std::isfinite(stCellW) && stCellW > 0.001f) ? stCellW : kDefMinimapCellW;
        g_iniMinimapCellH  = (std::isfinite(stCellH) && stCellH > 0.001f) ? stCellH : kDefMinimapCellH;
        g_iniMinimapWidth  = (stW > 0) ? stW : kDefMinimapWidth;
        g_iniMinimapHeight = (stH > 0) ? stH : kDefMinimapHeight;
        g_iniMinimapOffX   = stOffX;
        g_iniMinimapOffY   = stOffY;
        g_iniMinimapAlignX = (stAlX >= 0 && stAlX <= 2) ? stAlX : 0;
        g_iniMinimapAlignY = (stAlY >= 0 && stAlY <= 2) ? stAlY : 0;
        g_iniMinimapVisible = stVis;

        if (g_lastIniMinimapVisible < 0) {
            g_lastIniMinimapVisible = g_iniMinimapVisible;
            dirty = true;
        } else if (g_iniMinimapVisible != g_lastIniMinimapVisible) {
            g_minimapEnableOverride = 0;
            g_lastIniMinimapVisible = g_iniMinimapVisible;
            dirty = true;
        }

        if (g_lastIniMinimapWidth <= 0) {
            g_lastIniMinimapWidth = g_iniMinimapWidth;
            dirty = true;
        } else if (g_iniMinimapWidth != g_lastIniMinimapWidth) {
            g_minimapWidthOverride = 0;
            g_lastIniMinimapWidth = g_iniMinimapWidth;
            dirty = true;
        }

        if (g_lastIniMinimapHeight <= 0) {
            g_lastIniMinimapHeight = g_iniMinimapHeight;
            dirty = true;
        } else if (g_iniMinimapHeight != g_lastIniMinimapHeight) {
            g_minimapHeightOverride = 0;
            g_lastIniMinimapHeight = g_iniMinimapHeight;
            dirty = true;
        }

        if (g_lastIniMinimapCellW <= 0.0f || g_lastIniMinimapCellH <= 0.0f) {
            g_lastIniMinimapCellW = g_iniMinimapCellW;
            g_lastIniMinimapCellH = g_iniMinimapCellH;
            dirty = true;
        } else if (std::fabs(g_iniMinimapCellW - g_lastIniMinimapCellW) > 0.0005f ||
                   std::fabs(g_iniMinimapCellH - g_lastIniMinimapCellH) > 0.0005f) {
            g_minimapRangeOverride = 0;
            g_lastIniMinimapCellW = g_iniMinimapCellW;
            g_lastIniMinimapCellH = g_iniMinimapCellH;
            dirty = true;
        }

        if (g_lastIniMinimapAlignX < 0 || g_lastIniMinimapAlignY < 0) {
            g_lastIniMinimapAlignX = g_iniMinimapAlignX;
            g_lastIniMinimapAlignY = g_iniMinimapAlignY;
            dirty = true;
        } else if (g_iniMinimapAlignX != g_lastIniMinimapAlignX || g_iniMinimapAlignY != g_lastIniMinimapAlignY) {
            g_minimapPosOverride = 0;
            g_lastIniMinimapAlignX = g_iniMinimapAlignX;
            g_lastIniMinimapAlignY = g_iniMinimapAlignY;
            dirty = true;
        }

        if (g_lastIniMinimapOffX == kIniMinimapOffUnset) {
            g_lastIniMinimapOffX = g_iniMinimapOffX;
            dirty = true;
        } else if (g_iniMinimapOffX != g_lastIniMinimapOffX) {
            g_minimapOffXOverride = 0;
            g_lastIniMinimapOffX = g_iniMinimapOffX;
            dirty = true;
        }

        if (g_lastIniMinimapOffY == kIniMinimapOffUnset) {
            g_lastIniMinimapOffY = g_iniMinimapOffY;
            dirty = true;
        } else if (g_iniMinimapOffY != g_lastIniMinimapOffY) {
            g_minimapOffYOverride = 0;
            g_lastIniMinimapOffY = g_iniMinimapOffY;
            dirty = true;
        }

        int32_t iniWinW = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x08) : 0;
        int32_t iniWinH = (st != nullptr) ? *reinterpret_cast<const int32_t*>(st + 0x0c) : 0;
        if (g_lastIniWinW < 0 || g_lastIniWinH < 0) {
            g_lastIniWinW = iniWinW;
            g_lastIniWinH = iniWinH;
            dirty = true;
        } else if (iniWinW != g_lastIniWinW || iniWinH != g_lastIniWinH) {
            g_customWinW = 0;
            g_customWinH = 0;
            g_lastIniWinW = iniWinW;
            g_lastIniWinH = iniWinH;
            dirty = true;
        }
    }

    g_graphicsLoaded = 1;
    SyncEffectiveThemeGlobals();

    if (dirty) {
        SaveModSettings();
    }

    EnsureMusicPlaylistReady();
    EnsureTurboScoresLoaded();
    OnColorThemeChanged();
    if (userSettings != nullptr) {
        ApplyUiScale(userSettings - 0x298);
    }
}

static uint8_t __cdecl LoadUserSettingsLocal_Impl(uint8_t* userSettings) {
    g_legacyTtsavCaptured = false;
    g_legacySnap = {};
    uint8_t ok = reinterpret_cast<uint8_t(__thiscall*)(void*)>(0x4923f0)(userSettings);
    LoadModSettingsOnStartup_Impl(userSettings);
    return ok;
}

static void __declspec(naked) hk_loadUserSettingsLocal() {
    // At 0x492ef6: ecx = userSettings (replaces `call 0x4923f0`)
    __asm {
        push ecx
        call LoadUserSettingsLocal_Impl
        add esp, 4
        ret
    }
}


} // namespace

namespace edgemod {

void __cdecl SaveModSettingsPublic() {
    SaveModSettings();
}

void __cdecl GetEffectiveMinimapMetrics(EffectiveMinimapMetrics* out) {
    if (out == nullptr) return;
    int32_t iniW = (g_iniMinimapWidth > 0) ? g_iniMinimapWidth : kDefMinimapWidth;
    int32_t iniH = (g_iniMinimapHeight > 0) ? g_iniMinimapHeight : kDefMinimapHeight;
    float   iniCW = (g_iniMinimapCellW > 0.001f) ? g_iniMinimapCellW : kDefMinimapCellW;
    float   iniCH = (g_iniMinimapCellH > 0.001f) ? g_iniMinimapCellH : kDefMinimapCellH;

    uint8_t* sm = GetScreenMgr();
    int32_t virtH = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x28) : 720;
    if (virtH <= 0) virtH = 720;
    float pxPerUnit = static_cast<float>(virtH) / 100.0f;

    out->enabled = GetMinimapDisplayEnabled();
    out->width  = (g_minimapWidthOverride != 0)
        ? std::round(static_cast<float>(kDefMinimapWidth) * g_minimapWidth)
        : static_cast<float>(iniW);
    out->height = (g_minimapHeightOverride != 0)
        ? std::round(static_cast<float>(kDefMinimapHeight) * g_minimapHeight)
        : static_cast<float>(iniH);
    out->cellW  = (g_minimapRangeOverride != 0)
        ? (kDefMinimapCellW / g_minimapRange)
        : iniCW;
    out->cellH  = (g_minimapRangeOverride != 0)
        ? (kDefMinimapCellH / g_minimapRange)
        : iniCH;
    out->posCorner = GetMinimapDisplayPos();
    if (g_minimapPosOverride != 0) {
        HudPosToAlignXY(out->posCorner, &out->alignX, &out->alignY);
    } else {
        out->alignX = g_iniMinimapAlignX;
        out->alignY = g_iniMinimapAlignY;
    }

    if (g_minimapOffXOverride != 0) {
        out->offX = static_cast<int32_t>(std::lround(static_cast<float>(g_minimapOffX) * pxPerUnit));
    } else if (g_minimapPosOverride != 0) {
        out->offX = 0;
    } else {
        out->offX = g_iniMinimapOffX;
    }

    if (g_minimapOffYOverride != 0) {
        out->offY = static_cast<int32_t>(std::lround(static_cast<float>(g_minimapOffY) * pxPerUnit));
    } else if (g_minimapPosOverride != 0) {
        out->offY = 0;
    } else {
        out->offY = g_iniMinimapOffY;
    }
}

void __cdecl ResolveMinimapPreviewAlignAndOffset(
    const EffectiveMinimapMetrics& eff, uint8_t previewPos, bool hoveringPosPopup,
    int32_t* outAlignX, int32_t* outAlignY, int32_t* outOffX, int32_t* outOffY
) {
    int32_t ax = eff.alignX;
    int32_t ay = eff.alignY;
    int32_t ox = eff.offX;
    int32_t oy = eff.offY;
    if (hoveringPosPopup) {
        int32_t hovAx = 0, hovAy = 0;
        HudPosToAlignXY(previewPos, &hovAx, &hovAy);
        if (hovAx != ax) ox = 0;
        if (hovAy != ay) oy = 0;
        ax = hovAx;
        ay = hovAy;
    }
    if (outAlignX != nullptr) *outAlignX = ax;
    if (outAlignY != nullptr) *outAlignY = ay;
    if (outOffX != nullptr)   *outOffX   = ox;
    if (outOffY != nullptr)   *outOffY   = oy;
}

void __cdecl SyncLiveWorldMinimapFields() {
    EffectiveMinimapMetrics eff{};
    GetEffectiveMinimapMetrics(&eff);
    uint8_t* ws = GetWorldScreen();
    if (ws != nullptr && ws[0x2120] != 0) {
        ws[0x2110] = eff.enabled ? 1u : 0u;
        if (!eff.enabled) {
            *reinterpret_cast<int32_t*>(ws + 0x2108) = 0;
        }
        *reinterpret_cast<int32_t*>(ws + 0x1a0) = eff.offX;
        *reinterpret_cast<int32_t*>(ws + 0x1a4) = eff.offY;
        *reinterpret_cast<int32_t*>(ws + 0x1a8) = eff.alignX;
        *reinterpret_cast<int32_t*>(ws + 0x1ac) = eff.alignY;
        *reinterpret_cast<float*>(ws + 0x2114) = eff.width;
        *reinterpret_cast<float*>(ws + 0x2118) = eff.height;
        *reinterpret_cast<float*>(ws + 0x1b0)  = eff.cellW;
        *reinterpret_cast<float*>(ws + 0x1b4)  = eff.cellH;
    }
}


} // namespace edgemod

void RegisterSettingsIo() {
    using namespace edgemod;

        const uint8_t exIni[5] = {0xe8, 0xd1, 0xe8, 0xfc, 0xff};
        RegRelCall(0x476fea, exIni, 5, 5, &hk_readIniSettings);

        const uint8_t exLoad[7] = {0x8b, 0xce, 0xe8, 0x01, 0xa1, 0x08, 0x00};
        RegRelCall(0x492558, exLoad, 7, 7, &hk_loadTtsav);

        const uint8_t exLoadLocal[5] = {0xe8, 0xf5, 0xf4, 0xff, 0xff};
        RegRelCall(0x492ef6, exLoadLocal, 5, 5, &hk_loadUserSettingsLocal);
}
