#include "gameplay/custom_categories/categories_internal.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace edgemod {

static std::string  g_pendingCustomEndingLevel;
static bool         g_pendingEndingUseCustomAllPrisms = false;
static bool         g_pendingEndingAllPrisms          = false;
static bool         g_pendingEndingUseCustomText      = false;
static std::wstring g_pendingEndingCustomTextW;
static int32_t g_pendingCustomLevelSelectType = -1;
static int32_t g_pendingCustomScoresType      = -1;

void ClearPendingEndingState() {
    g_pendingCustomEndingLevel.clear();
    g_pendingEndingUseCustomAllPrisms = false;
    g_pendingEndingAllPrisms          = false;
    g_pendingEndingUseCustomText      = false;
    g_pendingEndingCustomTextW.clear();
}

// Normal-mode custom "continue" / last-played state (persisted in edgemod_settings.ini)
static std::string g_normalLastCustomCat;
static std::unordered_map<std::string, int32_t> g_normalCustomLastIdx;


namespace {

static void __cdecl ClearCustomCategories_Impl() {
    g_customCategories.clear();
    for (int t = 0; t < 3; ++t) {
        g_vanillaLevelNos[t].clear();
        g_vanillaLevelCompletes[t].clear();
        g_vanillaFilenamesForPlaylist[t].clear();
        g_vanillaCatComplete[t].clear();
    }
    ClearPendingEndingState();
    g_pendingCustomLevelSelectType = -1;
    g_pendingCustomScoresType = -1;
}

static void __cdecl PostLevelListLoad_Impl(uint8_t* levelList) {
    LoadCustomCategoriesFromDisk(levelList);
}

static int32_t __cdecl GetCustomTotalPrisms_Impl(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    return (cat != nullptr) ? cat->totalPrisms : 0;
}

static int32_t __cdecl GetCustomCount_Impl(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    return (cat != nullptr) ? static_cast<int32_t>(cat->levels.size()) : 0;
}

static uint8_t __cdecl HasCustomLevel_Impl(int32_t levelType, int32_t idx) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    if (cat == nullptr || idx < 0) return 0;
    return (static_cast<size_t>(idx) < cat->levels.size()) ? 1 : 0;
}

static EdgeLevelInfo* __cdecl GetCustomEntry_Impl(int32_t levelType, int32_t idx) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    if (cat == nullptr || idx < 0) return nullptr;
    if (static_cast<size_t>(idx) >= cat->levels.size()) return nullptr;
    return cat->levels[static_cast<size_t>(idx)].get();
}

static void __cdecl AppendCustomLevelIdsToSet_Impl(void* idSet) {
    if (idSet == nullptr) return;
    using SetInsertFn = void*(__thiscall*)(void*, void*, const int32_t*, uint8_t);
    auto setInsert = reinterpret_cast<SetInsertFn>(0x4a50b0);
    uint32_t dummyPair[2] = {};
    for (const auto& cat : g_customCategories) {
        for (const auto& lv : cat.levels) {
            if (lv && lv->levelId > 0) {
                int32_t lid = lv->levelId;
                setInsert(idSet, dummyPair, &lid, 0);
            }
        }
    }
}

static uint8_t __cdecl CustomHasAllPrisms_Impl(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    uint8_t* sm = GetScreenMgr();
    if (cat == nullptr || sm == nullptr) return 0;
    auto getSaveInfo = reinterpret_cast<const uint8_t*(__thiscall*)(void*, int32_t)>(0x4920e0);
    for (const auto& lv : cat->levels) {
        const uint8_t* save = getSaveInfo(sm + 0x298, lv->levelId);
        if (save == nullptr) return 0;
        if (*reinterpret_cast<const int32_t*>(save + 0x8) < static_cast<int32_t>(lv->prismCount)) {
            return 0;
        }
    }
    return 1;
}

static int32_t __cdecl CustomGetCollectedPrisms_Impl(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    uint8_t* sm = GetScreenMgr();
    if (cat == nullptr || sm == nullptr) return 0;
    auto getSaveInfo = reinterpret_cast<const uint8_t*(__thiscall*)(void*, int32_t)>(0x4920e0);
    int32_t sum = 0;
    for (const auto& lv : cat->levels) {
        const uint8_t* save = getSaveInfo(sm + 0x298, lv->levelId);
        if (save != nullptr) {
            sum += *reinterpret_cast<const int32_t*>(save + 0x8);
        }
    }
    return sum;
}

static uint8_t __cdecl CustomHasAnyCompleted_Impl(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    uint8_t* sm = GetScreenMgr();
    if (cat == nullptr || sm == nullptr) return 0;
    auto getSaveInfo = reinterpret_cast<const uint8_t*(__thiscall*)(void*, int32_t)>(0x4920e0);
    for (const auto& lv : cat->levels) {
        const uint8_t* save = getSaveInfo(sm + 0x298, lv->levelId);
        if (save != nullptr && save[0] != 0) return 1;
    }
    return 0;
}

static uint8_t __cdecl CustomIsAllCompleted_Impl(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    uint8_t* sm = GetScreenMgr();
    if (cat == nullptr || sm == nullptr) return 0;
    auto getSaveInfo = reinterpret_cast<const uint8_t*(__thiscall*)(void*, int32_t)>(0x4920e0);
    for (const auto& lv : cat->levels) {
        const uint8_t* save = getSaveInfo(sm + 0x298, lv->levelId);
        if (save == nullptr || save[0] == 0) return 0;
    }
    return 1;
}

static int32_t __cdecl GetLevelNoOverride_Impl(int32_t levelType, int32_t levelIdx) {
    if (levelIdx < 0) return levelIdx + 1;
    if (levelType >= 3) {
        const auto* cat = GetCustomCategoryPtr(levelType);
        if (cat != nullptr && static_cast<size_t>(levelIdx) < cat->levelNos.size() && cat->levelNos[static_cast<size_t>(levelIdx)] >= 0) {
            return cat->levelNos[static_cast<size_t>(levelIdx)];
        }
    } else if (levelType >= 0 && levelType <= 2) {
        const auto& nos = g_vanillaLevelNos[levelType];
        if (static_cast<size_t>(levelIdx) < nos.size() && nos[static_cast<size_t>(levelIdx)] >= 0) {
            return nos[static_cast<size_t>(levelIdx)];
        }
    }
    return levelIdx + 1;
}

static int32_t __cdecl GetCurrentLevelDisplayNumber_Impl() {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return 1;
    int32_t mode = *reinterpret_cast<const int32_t*>(sm + 0x1e0);
    int32_t idx  = *reinterpret_cast<const int32_t*>(sm + 0x1c0);
    return GetLevelNoOverride_Impl(mode, idx);
}

static void AssignEdgeWString(EdgeWString* dst, const std::wstring& src) {
    reinterpret_cast<EdgeWString*(__thiscall*)(EdgeWString*, const wchar_t*, uint32_t)>(0x451130)(
        dst, src.c_str(), static_cast<uint32_t>(src.size())
    );
}

static int MeasureEndingLineWidth(const std::wstring& line) {
    if (line.empty()) return 0;
    EdgeWString tmp{};
    tmp.set_literal(line.c_str(), static_cast<uint32_t>(line.size()));
    return MeasureTextWidth(&tmp, 0x1800, 1);
}

static std::wstring WrapEndingTextLine(const std::wstring& text, int maxWidthPx) {
    if (text.empty()) return std::wstring();
    std::vector<std::wstring> words;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && (text[i] == L' ' || text[i] == L'\t')) ++i;
        if (i >= text.size()) break;
        size_t j = i;
        while (j < text.size() && text[j] != L' ' && text[j] != L'\t') ++j;
        words.push_back(text.substr(i, j - i));
        i = j;
    }
    if (words.empty()) return std::wstring();

    std::wstring out;
    std::wstring cur;
    for (const auto& w : words) {
        std::wstring cand = cur.empty() ? w : (cur + L' ' + w);
        if (MeasureEndingLineWidth(cand) <= maxWidthPx) {
            cur = std::move(cand);
            continue;
        }
        if (!cur.empty()) {
            if (!out.empty()) out.push_back(L'\n');
            out += cur;
            cur.clear();
        }
        if (MeasureEndingLineWidth(w) <= maxWidthPx) {
            cur = w;
        } else {
            // Word itself exceeds box width; break char-by-char.
            for (wchar_t ch : w) {
                std::wstring charCand = cur + ch;
                if (!cur.empty() && MeasureEndingLineWidth(charCand) > maxWidthPx) {
                    if (!out.empty()) out.push_back(L'\n');
                    out += cur;
                    cur.assign(1, ch);
                } else {
                    cur = std::move(charCand);
                }
            }
        }
    }
    if (!cur.empty()) {
        if (!out.empty()) out.push_back(L'\n');
        out += cur;
    }
    return out;
}

static std::wstring BuildCustomCategoryCompleteText(const std::wstring& categoryNameW, bool allPrisms) {
    const std::wstring name = categoryNameW.empty() ? L"custom levels" : categoryNameW;
    if (!allPrisms) {
        return L"Well done!\nYou have finished\n" +
               WrapEndingTextLine(name, 292) +
               L"\n\nCollect all the prisms\nto truly finish\n" +
               WrapEndingTextLine(name + L"!", 292);
    }
    return L"Well done!\nYou have finished\n" +
           WrapEndingTextLine(name, 292) +
           L"\n\nAll prisms collected!\nthanks for playing!";
}

static int32_t __cdecl ResolveEndingStateForCompletedCategory_Impl(int32_t mode) {
    ClearPendingEndingState();

    uint8_t* sm = GetScreenMgr();
    int32_t levelIdx = (sm != nullptr) ? *reinterpret_cast<const int32_t*>(sm + 0x1c0) : -1;

    std::string spec;
    const CustomCategoryData* cat = nullptr;
    if (mode >= 3) {
        cat = GetCustomCategoryPtr(mode);
        if (cat != nullptr) {
            if (levelIdx >= 0 && static_cast<size_t>(levelIdx) < cat->levelCompletes.size()) {
                spec = cat->levelCompletes[static_cast<size_t>(levelIdx)];
            }
            if (spec.empty()) {
                spec = cat->levelComplete;
            }
        }
    } else if (mode >= 0 && mode <= 2) {
        if (levelIdx >= 0 && static_cast<size_t>(levelIdx) < g_vanillaLevelCompletes[mode].size()) {
            spec = g_vanillaLevelCompletes[mode][static_cast<size_t>(levelIdx)];
        }
        if (spec.empty()) {
            spec = g_vanillaCatComplete[mode];
        }
    }

    if (spec.empty() && mode < 3) {
        return -1;
    }

    std::string low = ToLowerAscii(spec);
    if (low == "none") {
        return 0;
    }

    bool allComplete = false;
    bool allPrisms   = false;
    if (sm != nullptr) {
        if (mode >= 3) {
            allComplete = (CustomIsAllCompleted_Impl(mode) != 0);
            allPrisms   = (CustomHasAllPrisms_Impl(mode) != 0);
        } else if (mode >= 0 && mode <= 2) {
            allComplete = (reinterpret_cast<uint8_t(__thiscall*)(void*, int32_t)>(0x494a50)(sm + 0x2e8, mode) != 0);
            allPrisms   = (reinterpret_cast<uint8_t(__thiscall*)(void*, int32_t)>(0x494330)(sm + 0x2e8, mode) != 0);
        }
    }

    std::wstring catNameW;
    if (mode >= 3 && cat != nullptr) {
        catNameW = cat->nameW;
    } else if (mode == 0) {
        catNameW = L"normal levels";
    } else if (mode == 1) {
        catNameW = L"extended levels";
    } else if (mode == 2) {
        catNameW = L"bonus levels";
    }

    int32_t state = 0x15;
    std::string endingFilename;
    if (spec.empty() || low == "category" || low == "custom") {
        endingFilename = allPrisms ? "ending_bonus_allcomplete" : "ending_bonus";
        state = 0x15;
        g_pendingEndingUseCustomAllPrisms = true;
        g_pendingEndingAllPrisms          = allPrisms;
        g_pendingEndingUseCustomText      = true;
        g_pendingEndingCustomTextW        = BuildCustomCategoryCompleteText(catNameW, allPrisms);
    } else if (low == "normal" || low == "standard") {
        bool done = (mode >= 3) ? allPrisms : allComplete;
        endingFilename = done ? "ending_normal_allcomplete" : "ending_normal";
        state = 0x14;
        if (mode >= 3) {
            g_pendingEndingUseCustomAllPrisms = true;
            g_pendingEndingAllPrisms          = done;
        }
    } else if (low == "bonus") {
        endingFilename = allPrisms ? "ending_bonus_allcomplete" : "ending_bonus";
        state = 0x15;
        if (mode >= 3) {
            g_pendingEndingUseCustomAllPrisms = true;
            g_pendingEndingAllPrisms          = allPrisms;
        }
    } else if (low == "extended") {
        bool done = (mode >= 3) ? allPrisms : allComplete;
        endingFilename = done ? "ending_extended_allcomplete" : "ending_extended";
        state = 0x16;
        if (mode >= 3) {
            g_pendingEndingUseCustomAllPrisms = true;
            g_pendingEndingAllPrisms          = done;
        }
    } else {
        std::string stem = spec;
        if (low.size() > 4 && low.compare(low.size() - 4, 4, ".bin") == 0) {
            stem.resize(stem.size() - 4);
            low.resize(low.size() - 4);
        }
        if (stem.empty()) return 0;
        const std::wstring levelsDir = GetCustomCatExeDirW() + L"\\levels\\";
        bool resolvedAllCompleteFile = false;
        if (allPrisms) {
            std::wstring allBinPath = levelsDir + Utf8ToWide(stem + "_allcomplete") + L".bin";
            DWORD allAttrs = GetFileAttributesW(allBinPath.c_str());
            if (allAttrs != INVALID_FILE_ATTRIBUTES && (allAttrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                endingFilename = stem + "_allcomplete";
                resolvedAllCompleteFile = true;
            }
        }
        if (!resolvedAllCompleteFile) {
            std::wstring binPath = levelsDir + Utf8ToWide(stem) + L".bin";
            DWORD attrs = GetFileAttributesW(binPath.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                return 0;
            }
            endingFilename = std::move(stem);
        }
        if (low.rfind("ending_extended", 0) == 0) state = 0x16;
        else if (low.rfind("ending_bonus", 0) == 0) state = 0x15;
        else state = (mode >= 3) ? 0x15 : 0x14;
        if (mode >= 3) {
            g_pendingEndingUseCustomAllPrisms = true;
            g_pendingEndingAllPrisms          = allPrisms;
            if (low.rfind("ending_normal", 0) != 0 &&
                low.rfind("ending_extended", 0) != 0 &&
                low.rfind("ending_bonus", 0) != 0) {
                g_pendingEndingUseCustomText = true;
                g_pendingEndingCustomTextW   = BuildCustomCategoryCompleteText(catNameW, allPrisms);
            }
        }
    }

    g_pendingCustomEndingLevel = std::move(endingFilename);
    return state;
}

static uint8_t __cdecl TryFillPendingEndingLevelName_Impl(EdgeString* outStr) {
    if (outStr == nullptr || g_pendingCustomEndingLevel.empty()) return 0;
    outStr->cap    = 15;
    outStr->size   = 0;
    outStr->buf[0] = '\0';
    AssignEdgeString(outStr, g_pendingCustomEndingLevel);
    g_pendingCustomEndingLevel.clear();
    return 1;
}

static void __cdecl OnVanillaLevelStart_Impl() {
    if (g_turboMode == 0 && !IsGraphicsPreviewActive()) {
        ClearNormalCustomLastPlayedType(true);
    }
}

static void __cdecl OnCustomLevelStart_Impl(int32_t levelType, int32_t levelIdx) {
    if (IsGraphicsPreviewActive()) return;
    if (HasCustomLevel_Impl(levelType, levelIdx) == 0) return;
    if (g_turboMode != 0) {
        OnTurboCustomLevelStart(levelType, levelIdx);
    } else {
        SetNormalCustomLastPlayed(levelType, levelIdx, true);
    }
}

static void __cdecl RecordCustomLevelCompletion_Impl(
    uint8_t* pm, int32_t levelType, int32_t levelIdx,
    int32_t prisms, uint32_t timeTicks, int32_t rank
) {
    if (pm == nullptr) return;
    pm[0] = 0;

    uint8_t* sm = GetScreenMgr();
    const CustomCategoryData* cat = GetCustomCategoryPtr(levelType);
    if (sm == nullptr || cat == nullptr || levelIdx < 0 || static_cast<size_t>(levelIdx) >= cat->levels.size()) {
        pm[0] = 1;
        return;
    }

    int32_t levelId = cat->levels[static_cast<size_t>(levelIdx)]->levelId;
    auto getSaveMut = reinterpret_cast<uint8_t*(__thiscall*)(void*, int32_t)>(0x4920a0);
    uint8_t* saveInfo = getSaveMut(sm + 0x298, levelId);
    if (saveInfo == nullptr && g_turboMode == 0) {
        auto mapOpBracket = reinterpret_cast<uint8_t*(__thiscall*)(void*, const int32_t*)>(0x494190);
        saveInfo = mapOpBracket(sm + 0x298 + 0x4, &levelId);
    }
    if (saveInfo == nullptr) return;

    bool dirty = false;
    if (saveInfo[0] == 0) {
        saveInfo[0] = 1;
        dirty = true;
    }

    int32_t&  bestPrisms = *reinterpret_cast<int32_t*>(saveInfo + 0x8);
    uint32_t& bestTicks  = *reinterpret_cast<uint32_t*>(saveInfo + 0x4);
    int32_t&  bestRank   = *reinterpret_cast<int32_t*>(saveInfo + 0xc);

    if (prisms > bestPrisms) {
        bestPrisms = prisms;
        bestTicks  = timeTicks;
        bestRank   = rank;
        pm[0]      = 1;
        dirty      = true;
    } else if (prisms == bestPrisms) {
        if (bestTicks == 0 || (timeTicks < bestTicks && rank >= bestRank)) {
            bestPrisms = prisms;
            bestTicks  = timeTicks;
            bestRank   = rank;
            pm[0]      = 1;
            dirty      = true;
        }
    }

    auto findNextAvail = reinterpret_cast<int32_t(__thiscall*)(void*, int32_t, int32_t)>(0x494930);
    int32_t nextIdx = findNextAvail(pm, levelType, levelIdx);
    if (nextIdx != -1) {
        auto setLastIdx = reinterpret_cast<void(__thiscall*)(void*, int32_t, int32_t)>(0x492080);
        setLastIdx(sm + 0x298, levelType, nextIdx);
        dirty = true;
    }

    if (dirty || nextIdx != -1) {
        if (g_turboMode != 0) {
            SaveTurboScores();
        } else {
            Game_SaveUserSettings(sm + 0x298);
            SaveModSettingsPublic();
        }
    }
    // Note: Intentionally skips vanilla 0x494c60 so custom categories never trigger Steam achievements.
}

static int32_t __cdecl GetLevelSelectStateForMode_Impl(const uint8_t* sm) {
    if (sm == nullptr) return 2;
    int32_t mode = *reinterpret_cast<const int32_t*>(sm + 0x1e0);
    if (mode >= 3 && IsCustomLevelType(mode)) {
        g_pendingCustomLevelSelectType = mode;
        return 5;
    }
    if (mode == 0) return 4;
    if (mode == 1) return 6;
    if (mode == 2) {
        g_pendingCustomLevelSelectType = 2;
        return 5;
    }
    return 2;
}

static void __cdecl PrepareLevelSelectMenuForEntry_Impl(uint8_t* ls) {
    if (ls == nullptr) return;
    int32_t curType = *reinterpret_cast<const int32_t*>(ls + 0x14);
    if (curType < 2) return; // Keep standard (0) and extended (1) untouched

    int32_t targetType = (g_pendingCustomLevelSelectType >= 3 && IsCustomLevelType(g_pendingCustomLevelSelectType))
        ? g_pendingCustomLevelSelectType
        : 2;
    g_pendingCustomLevelSelectType = targetType;

    uint8_t* sm = GetScreenMgr();
    int32_t newCount = 0;
    if (targetType == 2) {
        if (sm != nullptr) {
            newCount = reinterpret_cast<int32_t(__thiscall*)(void*, int32_t)>(0x4a4550)(sm + 0x24c, 2);
        }
    } else {
        newCount = GetCustomCategoryLevelCount(targetType);
    }

    void* oldFlags = *reinterpret_cast<void**>(ls + 0x4c);
    if (oldFlags != nullptr) {
        reinterpret_cast<void(__cdecl*)(void*)>(0x4baac2)(oldFlags);
        *reinterpret_cast<void**>(ls + 0x4c) = nullptr;
    }

    *reinterpret_cast<int32_t*>(ls + 0x14) = targetType;
    *reinterpret_cast<int32_t*>(ls + 0x18) = newCount;
    *reinterpret_cast<int32_t*>(ls + 0x1c) = 0x2c;
    *reinterpret_cast<int32_t*>(ls + 0x20) = (targetType == 2) ? 0x36 : 0x15;

    if (newCount > 0) {
        size_t bytes = static_cast<size_t>(newCount) * 2u;
        void* buf = reinterpret_cast<void*(__cdecl*)(size_t)>(0x4ba506)(bytes);
        if (buf != nullptr) {
            std::memset(buf, 0, bytes);
        }
        *reinterpret_cast<void**>(ls + 0x4c) = buf;
    }
}

static void WriteEngineWStringInt(EdgeWString* dst, int32_t value) {
    dst->free_if_heap();
    wchar_t buf[32]{};
    int len = std::swprintf(buf, 32, L"%d", value);
    if (len < 0) len = 0;
    if (len < 8) {
        std::memcpy(dst->buf, buf, static_cast<size_t>(len + 1) * sizeof(wchar_t));
        dst->size = static_cast<uint32_t>(len);
        dst->cap  = 7;
    } else {
        size_t allocSz = static_cast<size_t>(len + 1) * sizeof(wchar_t);
        wchar_t* heap = reinterpret_cast<wchar_t*>(reinterpret_cast<void*(__cdecl*)(size_t)>(0x4ba640)(allocSz));
        if (heap != nullptr) {
            std::memcpy(heap, buf, allocSz);
            dst->ptr  = heap;
            dst->size = static_cast<uint32_t>(len);
            dst->cap  = static_cast<uint32_t>(len);
        }
    }
}

static void __cdecl PrepareScoresMenuForEntry_Impl(uint8_t* scoresMenu) {
    if (scoresMenu == nullptr) return;
    int32_t curType = *reinterpret_cast<const int32_t*>(scoresMenu + 0x14);
    if (curType < 2) return; // Keep standard (0) and extended (1) untouched

    int32_t targetType = (g_pendingCustomScoresType >= 3 && IsCustomLevelType(g_pendingCustomScoresType))
        ? g_pendingCustomScoresType
        : 2;
    g_pendingCustomScoresType = targetType;

    uint8_t* sm = GetScreenMgr();
    int32_t newCount = 0;
    int32_t totalPrisms = 0;
    if (targetType == 2) {
        if (sm != nullptr) {
            newCount    = reinterpret_cast<int32_t(__thiscall*)(void*, int32_t)>(0x4a4550)(sm + 0x24c, 2);
            totalPrisms = reinterpret_cast<int32_t(__thiscall*)(void*, int32_t)>(0x4a4530)(sm + 0x24c, 2);
        }
    } else {
        newCount    = GetCustomCategoryLevelCount(targetType);
        totalPrisms = GetCustomTotalPrisms_Impl(targetType);
    }

    // Destroy and free old 0x80-byte card array at +0x54 using engine's exact array-dtor helper
    reinterpret_cast<void(__cdecl*)(void*)>(0x4b1880)(scoresMenu + 0x54);

    *reinterpret_cast<int32_t*>(scoresMenu + 0x14) = targetType;
    *reinterpret_cast<int32_t*>(scoresMenu + 0x18) = newCount;
    *reinterpret_cast<int32_t*>(scoresMenu + 0x58) = 0x37;
    *reinterpret_cast<int32_t*>(scoresMenu + 0x5c) = (targetType == 2) ? 0x36 : 0x15;

    WriteEngineWStringInt(reinterpret_cast<EdgeWString*>(scoresMenu + 0x38), totalPrisms);

    uint8_t* arrBase = nullptr;
    if (newCount > 0) {
        size_t totalBytes = static_cast<size_t>(newCount) * 0x80u + 4u;
        uint8_t* raw = reinterpret_cast<uint8_t*>(reinterpret_cast<void*(__cdecl*)(size_t)>(0x4ba506)(totalBytes));
        if (raw != nullptr) {
            *reinterpret_cast<int32_t*>(raw) = newCount;
            arrBase = raw + 4;
            std::memset(arrBase, 0, static_cast<size_t>(newCount) * 0x80u);
            for (int32_t i = 0; i < newCount; ++i) {
                uint8_t* card = arrBase + static_cast<size_t>(i) * 0x80u;
                *reinterpret_cast<uint32_t*>(card + 0x1c) = 7;
                *reinterpret_cast<uint32_t*>(card + 0x38) = 7;
                *reinterpret_cast<uint32_t*>(card + 0x54) = 7;
                *reinterpret_cast<uint32_t*>(card + 0x70) = 7;
            }
        }
    }
    *reinterpret_cast<uint8_t**>(scoresMenu + 0x54) = arrBase;
}

// ------------------------------------------------------------------
// Naked Hook Stubs
// ------------------------------------------------------------------

static void __declspec(naked) hk_levelListPostLoad() {
    // At 0x4a4e75: esi = [ebp - 0xe0] = LevelList*, returns to 0x4a4e7b
    __asm {
        mov esi, DWORD PTR [ebp - 0xe0]
        push esi
        call PostLevelListLoad_Impl
        add esp, 4
        mov eax, 0x4a4e7b
        jmp eax
    }
}

static void __declspec(naked) hk_levelListClear() {
    __asm {
        pushad
        call ClearCustomCategories_Impl
        popad
        push ebp
        mov ebp, esp
        push ecx
        push ebx
        push esi
        mov eax, 0x4a4946
        jmp eax
    }
}

static void __declspec(naked) hk_levelListGetTotalPrisms() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl ll_tot_vanilla
        push eax
        call GetCustomTotalPrisms_Impl
        add esp, 4
        ret 4
    ll_tot_vanilla:
        push ebp
        mov ebp, esp
        mov eax, DWORD PTR [ebp + 8]
        mov edx, 0x4a4536
        jmp edx
    }
}

static void __declspec(naked) hk_levelListGetCount() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl ll_cnt_vanilla
        push eax
        call GetCustomCount_Impl
        add esp, 4
        ret 4
    ll_cnt_vanilla:
        push ebp
        mov ebp, esp
        mov eax, DWORD PTR [ebp + 8]
        mov edx, 0x4a4556
        jmp edx
    }
}

static void __declspec(naked) hk_levelListGetUnlockedCount() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl ll_ucnt_vanilla
        push eax
        call GetCustomCount_Impl
        add esp, 4
        ret 4
    ll_ucnt_vanilla:
        push ebp
        mov ebp, esp
        push edi
        mov edi, DWORD PTR [ebp + 8]
        mov eax, 0x4a4597
        jmp eax
    }
}

static void __declspec(naked) hk_levelListHasLevel() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl ll_has_vanilla
        push DWORD PTR [esp + 8]
        push eax
        call HasCustomLevel_Impl
        add esp, 8
        ret 8
    ll_has_vanilla:
        push ebp
        mov ebp, esp
        mov eax, DWORD PTR [ebp + 8]
        mov edx, 0x4a45d6
        jmp edx
    }
}

static void __declspec(naked) hk_levelListGetEntry() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl ll_ent_vanilla
        push DWORD PTR [esp + 8]
        push eax
        call GetCustomEntry_Impl
        add esp, 8
        ret 8
    ll_ent_vanilla:
        push ebp
        mov ebp, esp
        mov eax, DWORD PTR [ebp + 8]
        mov edx, 0x4a4626
        jmp edx
    }
}

static void __declspec(naked) hk_levelListGetAllIds() {
    // At 0x4a48c7: edi = out std::set<int32_t>*.
    // Original 5 bytes (8b c7 5f 5e 5b): mov eax, edi; pop edi; pop esi; pop ebx; falls through to 0x4a48cc.
    __asm {
        push edi
        call AppendCustomLevelIdsToSet_Impl
        add esp, 4
        mov eax, edi
        pop edi
        pop esi
        pop ebx
        mov edx, 0x4a48cc
        jmp edx
    }
}

static void __declspec(naked) hk_progressHasAllPrisms() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_hap_vanilla
        push eax
        call CustomHasAllPrisms_Impl
        add esp, 4
        ret 4
    pm_hap_vanilla:
        push ebp
        mov ebp, esp
        sub esp, 8
        push edi
        mov eax, 0x494337
        jmp eax
    }
}

static void __declspec(naked) hk_progressGetCollectedPrisms() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_gcp_vanilla
        push eax
        call CustomGetCollectedPrisms_Impl
        add esp, 4
        ret 4
    pm_gcp_vanilla:
        push ebp
        mov ebp, esp
        sub esp, 8
        push ebx
        mov eax, 0x4943d7
        jmp eax
    }
}

static void __declspec(naked) hk_progressHasAnyCompleted() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_hac_vanilla
        push eax
        call CustomHasAnyCompleted_Impl
        add esp, 4
        ret 4
    pm_hac_vanilla:
        push ebp
        mov ebp, esp
        push ecx
        push ebx
        mov ebx, DWORD PTR [ebp + 8]
        mov eax, 0x494458
        jmp eax
    }
}

static void __declspec(naked) hk_progressIsUnlocked() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_unl_vanilla
        push DWORD PTR [esp + 8]
        push eax
        call HasCustomLevel_Impl
        add esp, 8
        ret 8
    pm_unl_vanilla:
        push ebp
        mov ebp, esp
        push ebx
        push esi
        mov esi, DWORD PTR [ebp + 8]
        mov eax, 0x4944d8
        jmp eax
    }
}

static void __declspec(naked) hk_progressIsAllCompleted() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_iac_vanilla
        push eax
        call CustomIsAllCompleted_Impl
        add esp, 4
        ret 4
    pm_iac_vanilla:
        push ebp
        mov ebp, esp
        push ecx
        push ebx
        mov ebx, DWORD PTR [ebp + 8]
        mov eax, 0x494568
        jmp eax
    }
}

static void __declspec(naked) hk_progressOnLevelStart() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_ols_vanilla
        push DWORD PTR [esp + 8]
        push eax
        call OnCustomLevelStart_Impl
        add esp, 8
        ret 8
    pm_ols_vanilla:
        pushad
        call OnVanillaLevelStart_Impl
        popad
        push ebp
        mov ebp, esp
        push edi
        mov edi, DWORD PTR [ebp + 8]
        mov eax, 0x494787
        jmp eax
    }
}

static void __declspec(naked) hk_progressIsLevelAvailable() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_ila_vanilla
        push DWORD PTR [esp + 8]
        push eax
        call HasCustomLevel_Impl
        add esp, 8
        ret 8
    pm_ila_vanilla:
        push ebp
        mov ebp, esp
        sub esp, 8
        push ebx
        mov DWORD PTR [ebp - 8], ecx
        mov eax, 0x494999
        jmp eax
    }
}

static void __declspec(naked) hk_progressIsLastLevelAvailable() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_illa_vanilla
        push eax
        call GetCustomCount_Impl
        add esp, 4
        test eax, eax
        setg al
        ret 4
    pm_illa_vanilla:
        push ebp
        mov ebp, esp
        push esi
        mov esi, DWORD PTR [ebp + 8]
        mov eax, 0x494a57
        jmp eax
    }
}

static void __declspec(naked) hk_progressRecordCompletion() {
    __asm {
        mov eax, DWORD PTR [esp + 4]
        cmp eax, 3
        jl pm_rec_vanilla
        push DWORD PTR [esp + 20] // rank
        push DWORD PTR [esp + 20] // timeTicks
        push DWORD PTR [esp + 20] // prisms
        push DWORD PTR [esp + 20] // levelIdx
        push eax                  // levelType
        push ecx                  // ProgressMgr*
        call RecordCustomLevelCompletion_Impl
        add esp, 24
        ret 0x14
    pm_rec_vanilla:
        push ebp
        mov ebp, esp
        push ecx
        mov eax, DWORD PTR [ebp + 8]
        push esi
        mov edx, 0x495158
        jmp edx
    }
}

static void __declspec(naked) hk_getLevelSelectStateForMode() {
    __asm {
        push ecx
        call GetLevelSelectStateForMode_Impl
        add esp, 4
        ret
    }
}

static void __declspec(naked) hk_debriefOnNextLevelLastCheck() {
    // At 0x4a966e: eax = nextIdx, esi = mode, edi = DebriefMenu* (edi & esi pushed on stack).
    __asm {
        cmp eax, -1
        je deb_no_next
        mov ecx, 0x4a96ab
        jmp ecx
    deb_no_next:
        push esi
        call ResolveEndingStateForCompletedCategory_Impl
        add esp, 4
        test eax, eax
        js deb_vanilla_ending
        jz deb_return_ls
        mov edx, 0x4a969c
        jmp edx
    deb_return_ls:
        pop esi
        mov ecx, edi
        pop edi
        mov eax, 0x4a96d0
        jmp eax
    deb_vanilla_ending:
        test esi, esi
        mov eax, 0x4a9676
        jmp eax
    }
}

static void __declspec(naked) hk_getEndingLevelName() {
    __asm {
        push DWORD PTR [esp + 4] // EdgeString* out
        call TryFillPendingEndingLevelName_Impl
        add esp, 4
        test al, al
        jz gel_vanilla
        mov eax, DWORD PTR [esp + 4]
        ret
    gel_vanilla:
        push ebp
        mov ebp, esp
        mov eax, DWORD PTR [ebp + 0xc]
        mov edx, 0x4a1f46
        jmp edx
    }
}

static uint8_t __cdecl hk_endingMenuCheckAllComplete(int32_t vanillaLevelType) {
    if (g_pendingEndingUseCustomAllPrisms) {
        g_pendingEndingUseCustomAllPrisms = false;
        return g_pendingEndingAllPrisms ? 1 : 0;
    }
    return reinterpret_cast<uint8_t(__cdecl*)(int32_t)>(0x4a1810)(vanillaLevelType);
}

static EdgeWString* __cdecl hk_endingMenuGetText(EdgeWString* outWstr, int32_t locId) {
    if (g_pendingEndingUseCustomText && outWstr != nullptr) {
        g_pendingEndingUseCustomText = false;
        outWstr->clear_sso();
        AssignEdgeWString(outWstr, g_pendingEndingCustomTextW);
        g_pendingEndingCustomTextW.clear();
        return outWstr;
    }
    return reinterpret_cast<EdgeWString*(__cdecl*)(EdgeWString*, int32_t)>(0x49fd70)(outWstr, locId);
}

static void __declspec(naked) hk_levelSelectTileNum() {
    __asm {
        push ebx                    // arg2 = levelIdx (0-based)
        push DWORD PTR [edi + 0x14] // arg1 = levelType
        call GetDisplayLevelNumber
        add esp, 8
        inc ebx                     // advance loop counter for 0x4b83f0
        lea ecx, [ebp - 0x3c]
        push eax                    // displayNum
        push ecx                    // &outStr
        mov edx, 0x4b839d
        jmp edx
    }
}

static void __declspec(naked) hk_levelSelectCardNumFmt() {
    __asm {
        mov ecx, DWORD PTR [ebp - 0x98]
        push DWORD PTR [ecx + 0x38]
        push DWORD PTR [ecx + 0x14]
        call GetDisplayLevelNumber
        add esp, 8
        push eax
        mov edx, 0x4b6f82
        jmp edx
    }
}

static void __declspec(naked) hk_levelSelectCardNumInt() {
    __asm {
        push edx                    // DrawText x coordinate (original 0x4b7178)
        push DWORD PTR [eax + 0x38]
        push DWORD PTR [eax + 0x14]
        call GetDisplayLevelNumber
        add esp, 8
        push eax
        mov edx, 0x4b717b
        jmp edx
    }
}

static void __declspec(naked) hk_scoresCardNum() {
    __asm {
        push DWORD PTR [ebp - 0xc0]
        push DWORD PTR [esi + 0x14]
        call GetDisplayLevelNumber
        add esp, 8
        push eax
        mov edx, 0x4b1639
        jmp edx
    }
}

static void __declspec(naked) hk_debriefHeaderNum() {
    __asm {
        call GetCurrentLevelDisplayNumber_Impl
        push eax
        lea ecx, [ebp - 0x84]
        mov edx, 0x4a98a0
        jmp edx
    }
}

static void __declspec(naked) hk_pauseHeaderNum1() {
    __asm {
        call GetCurrentLevelDisplayNumber_Impl
        push eax
        lea edx, [ebp - 0x84]
        mov ecx, 0x4ae4a9
        jmp ecx
    }
}

static void __declspec(naked) hk_pauseHeaderNum2() {
    __asm {
        call GetCurrentLevelDisplayNumber_Impl
        push eax
        mov edx, 0x4aec4b
        jmp edx
    }
}

static void __declspec(naked) hk_levelSelectOnEnter() {
    __asm {
        push ecx
        call PrepareLevelSelectMenuForEntry_Impl
        pop ecx
        push ebp
        mov ebp, esp
        sub esp, 0x20
        mov eax, 0x4b6a66
        jmp eax
    }
}

static void __declspec(naked) hk_scoresMenuOnEnter() {
    __asm {
        push ecx
        call PrepareScoresMenuForEntry_Impl
        pop ecx
        push ebp
        mov ebp, esp
        sub esp, 0xd0
        mov eax, 0x4b1409
        jmp eax
    }
}



} // namespace

int32_t __cdecl GetCustomCategoryCount() {
    return static_cast<int32_t>(g_customCategories.size());
}

bool __cdecl IsCustomLevelType(int32_t levelType) {
    return GetCustomCategoryPtr(levelType) != nullptr;
}

const wchar_t* __cdecl GetCustomCategoryNameW(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    return (cat != nullptr) ? cat->nameW.c_str() : L"";
}

const wchar_t* __cdecl GetCustomCategoryShortNameW(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    return (cat != nullptr) ? cat->shortNameW.c_str() : L"";
}

std::string GetCustomCategoryNameUtf8(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    return (cat != nullptr) ? cat->nameUtf8 : std::string();
}

int32_t __cdecl FindCustomCategoryTypeByNameUtf8(const std::string& name) {
    if (name.empty()) return -1;
    // Fast path when input is already trimmed lowercase ASCII (e.g. g_turboLastCustomCat / g_normalLastCustomCat).
    bool needsNorm = (static_cast<unsigned char>(name.front()) <= 0x20u || static_cast<unsigned char>(name.back()) <= 0x20u);
    if (!needsNorm) {
        for (unsigned char c : name) {
            if (c >= 'A' && c <= 'Z') {
                needsNorm = true;
                break;
            }
        }
    }
    if (!needsNorm) {
        for (size_t i = 0; i < g_customCategories.size(); ++i) {
            if (g_customCategories[i].lowerName == name) {
                return static_cast<int32_t>(3 + i);
            }
        }
        return -1;
    }
    std::string low = ToLowerAscii(TrimAscii(name));
    if (low.empty()) return -1;
    for (size_t i = 0; i < g_customCategories.size(); ++i) {
        if (g_customCategories[i].lowerName == low) {
            return static_cast<int32_t>(3 + i);
        }
    }
    return -1;
}

int32_t __cdecl GetCustomCategoryLevelCount(int32_t levelType) {
    return GetCustomCount_Impl(levelType);
}

int32_t __cdecl GetDisplayLevelNumber(int32_t levelType, int32_t levelIdx) {
    return GetLevelNoOverride_Impl(levelType, levelIdx);
}

std::vector<std::pair<std::string, std::vector<std::string>>> GetCustomCategoriesForPlaylist() {
    std::vector<std::pair<std::string, std::vector<std::string>>> out;
    out.reserve(g_customCategories.size());
    for (const auto& cat : g_customCategories) {
        if (cat.levels.empty()) continue;
        std::vector<std::string> names;
        names.reserve(cat.levels.size());
        for (const auto& lv : cat.levels) {
            const char* fn = lv->filename.c_str();
            if (fn != nullptr && fn[0] != '\0') {
                names.emplace_back(fn);
            }
        }
        if (!names.empty()) {
            out.emplace_back(cat.nameUtf8, std::move(names));
        }
    }
    return out;
}

std::vector<std::string> GetVanillaCategoryForPlaylist(int32_t levelType) {
    if (levelType < 0 || levelType > 2) return {};
    return g_vanillaFilenamesForPlaylist[levelType];
}

void __cdecl SetPendingCustomLevelSelectType(int32_t levelType) {
    g_pendingCustomLevelSelectType = (levelType >= 3 && IsCustomLevelType(levelType)) ? levelType : 2;
}

void __cdecl SetPendingCustomScoresType(int32_t levelType) {
    g_pendingCustomScoresType = (levelType >= 3 && IsCustomLevelType(levelType)) ? levelType : 2;
}

int32_t __cdecl GetPendingCustomLevelSelectType() {
    return g_pendingCustomLevelSelectType;
}

int32_t __cdecl GetPendingCustomScoresType() {
    return g_pendingCustomScoresType;
}

int32_t __cdecl GetNormalCustomLastPlayedType() {
    if (g_normalLastCustomCat.empty()) return -1;
    return FindCustomCategoryTypeByNameUtf8(g_normalLastCustomCat);
}

int32_t __cdecl GetNormalCustomLastPlayedIdx(int32_t levelType) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    if (cat == nullptr) return 0;
    auto it = g_normalCustomLastIdx.find(cat->lowerName);
    if (it == g_normalCustomLastIdx.end()) return 0;
    int32_t cnt = static_cast<int32_t>(cat->levels.size());
    return (cnt > 0) ? std::clamp(it->second, 0, cnt - 1) : 0;
}

void __cdecl SetNormalCustomLastPlayed(int32_t levelType, int32_t levelIdx, bool save) {
    const auto* cat = GetCustomCategoryPtr(levelType);
    if (cat == nullptr) return;
    int32_t cnt = static_cast<int32_t>(cat->levels.size());
    int32_t clamped = (cnt > 0) ? std::clamp(levelIdx, 0, cnt - 1) : 0;
    g_normalLastCustomCat = cat->lowerName;
    g_normalCustomLastIdx[cat->lowerName] = clamped;
    if (save) {
        SaveModSettingsPublic();
    }
}

void __cdecl ClearNormalCustomLastPlayedType(bool save) {
    if (!g_normalLastCustomCat.empty()) {
        g_normalLastCustomCat.clear();
        if (save) {
            SaveModSettingsPublic();
        }
    }
}

void __cdecl ResetNormalCustomLastPlayed(bool save) {
    g_normalLastCustomCat.clear();
    g_normalCustomLastIdx.clear();
    if (save) {
        SaveModSettingsPublic();
    }
}

void __cdecl CustomCatIni_ResetLoaded() {
    g_normalLastCustomCat.clear();
    g_normalCustomLastIdx.clear();
}

void __cdecl CustomCatIni_SetLastCat(const char* val, size_t len) {
    g_normalLastCustomCat = ToLowerAscii(TrimAscii(std::string(val, len)));
}

void __cdecl CustomCatIni_SetLastIdx(const char* catName, size_t catLen, int32_t idx) {
    std::string key = ToLowerAscii(TrimAscii(std::string(catName, catLen)));
    if (!key.empty()) {
        g_normalCustomLastIdx[key] = (idx >= 0) ? idx : 0;
    }
}

void __cdecl CustomCatIni_AppendToIni(std::string* outIni) {
    if (outIni == nullptr) return;
    *outIni += "last_custom_cat = ";
    *outIni += g_normalLastCustomCat;
    *outIni += "\r\n";
    if (!g_normalCustomLastIdx.empty()) {
        std::vector<std::pair<std::string, int32_t>> items(
            g_normalCustomLastIdx.begin(), g_normalCustomLastIdx.end()
        );
        std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });
        *outIni += "\r\n[custom_last_idx]\r\n";
        char buf[24]{};
        for (const auto& kv : items) {
            std::snprintf(buf, sizeof(buf), "%d", kv.second);
            *outIni += kv.first;
            *outIni += " = ";
            *outIni += buf;
            *outIni += "\r\n";
        }
    }
}

} // namespace edgemod

void RegisterCustomCategories() {
    using namespace edgemod;

    // 1. LevelList::load post-parse (0x4a4e75) & LevelList::clear (0x4a4940)
    static const uint8_t exLlPost[6] = {0x8b, 0xb5, 0x20, 0xff, 0xff, 0xff};
    RegRelJmp(0x4a4e75, exLlPost, sizeof(exLlPost), sizeof(exLlPost), &hk_levelListPostLoad, 0x90);

    static const uint8_t exLlClr[6] = {0x55, 0x8b, 0xec, 0x51, 0x53, 0x56};
    RegRelJmp(0x4a4940, exLlClr, sizeof(exLlClr), sizeof(exLlClr), &hk_levelListClear, 0x90);

    // 2. LevelList queries (0x4a4530, 0x4a4550, 0x4a4590, 0x4a45d0, 0x4a4620)
    static const uint8_t exLlTot[6] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08};
    RegRelJmp(0x4a4530, exLlTot, sizeof(exLlTot), sizeof(exLlTot), &hk_levelListGetTotalPrisms, 0x90);

    static const uint8_t exLlCnt[6] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08};
    RegRelJmp(0x4a4550, exLlCnt, sizeof(exLlCnt), sizeof(exLlCnt), &hk_levelListGetCount, 0x90);

    static const uint8_t exLlUcnt[7] = {0x55, 0x8b, 0xec, 0x57, 0x8b, 0x7d, 0x08};
    RegRelJmp(0x4a4590, exLlUcnt, sizeof(exLlUcnt), sizeof(exLlUcnt), &hk_levelListGetUnlockedCount, 0x90);

    static const uint8_t exLlHas[6] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08};
    RegRelJmp(0x4a45d0, exLlHas, sizeof(exLlHas), sizeof(exLlHas), &hk_levelListHasLevel, 0x90);

    static const uint8_t exLlEnt[6] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08};
    RegRelJmp(0x4a4620, exLlEnt, sizeof(exLlEnt), sizeof(exLlEnt), &hk_levelListGetEntry, 0x90);

    static const uint8_t exLlAllIds[5] = {0x8b, 0xc7, 0x5f, 0x5e, 0x5b};
    RegRelJmp(0x4a48c7, exLlAllIds, sizeof(exLlAllIds), sizeof(exLlAllIds), &hk_levelListGetAllIds, 0x90);

    // 3. ProgressMgr queries & completion (0x494330, 0x4943d0, 0x494450, 0x4944d0, 0x494560, 0x494780, 0x494990, 0x494a50, 0x495150)
    static const uint8_t exPmHap[7] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x57};
    RegRelJmp(0x494330, exPmHap, sizeof(exPmHap), sizeof(exPmHap), &hk_progressHasAllPrisms, 0x90);

    static const uint8_t exPmGcp[7] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x53};
    RegRelJmp(0x4943d0, exPmGcp, sizeof(exPmGcp), sizeof(exPmGcp), &hk_progressGetCollectedPrisms, 0x90);

    static const uint8_t exPmHac[8] = {0x55, 0x8b, 0xec, 0x51, 0x53, 0x8b, 0x5d, 0x08};
    RegRelJmp(0x494450, exPmHac, sizeof(exPmHac), sizeof(exPmHac), &hk_progressHasAnyCompleted, 0x90);

    static const uint8_t exPmUnl[8] = {0x55, 0x8b, 0xec, 0x53, 0x56, 0x8b, 0x75, 0x08};
    RegRelJmp(0x4944d0, exPmUnl, sizeof(exPmUnl), sizeof(exPmUnl), &hk_progressIsUnlocked, 0x90);

    static const uint8_t exPmIac[8] = {0x55, 0x8b, 0xec, 0x51, 0x53, 0x8b, 0x5d, 0x08};
    RegRelJmp(0x494560, exPmIac, sizeof(exPmIac), sizeof(exPmIac), &hk_progressIsAllCompleted, 0x90);

    static const uint8_t exPmOls[7] = {0x55, 0x8b, 0xec, 0x57, 0x8b, 0x7d, 0x08};
    RegRelJmp(0x494780, exPmOls, sizeof(exPmOls), sizeof(exPmOls), &hk_progressOnLevelStart, 0x90);

    static const uint8_t exPmIla[9] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x53, 0x89, 0x4d};
    RegRelJmp(0x494990, exPmIla, sizeof(exPmIla), sizeof(exPmIla), &hk_progressIsLevelAvailable, 0x90);

    static const uint8_t exPmIlla[7] = {0x55, 0x8b, 0xec, 0x56, 0x8b, 0x75, 0x08};
    RegRelJmp(0x494a50, exPmIlla, sizeof(exPmIlla), sizeof(exPmIlla), &hk_progressIsLastLevelAvailable, 0x90);

    static const uint8_t exPmRec[8] = {0x55, 0x8b, 0xec, 0x51, 0x8b, 0x45, 0x08, 0x56};
    RegRelJmp(0x495150, exPmRec, sizeof(exPmRec), sizeof(exPmRec), &hk_progressRecordCompletion, 0x90);

    // 4. ScreenMgr::getLevelSelectStateForMode (0x481620), Debrief last-level (0x4a966e), LevelSelect::onEnter (0x4b6a60), ScoresMenu::onEnter (0x4b1400)
    static const uint8_t exLsState[6] = {0x8b, 0x81, 0xe0, 0x01, 0x00, 0x00};
    RegRelJmp(0x481620, exLsState, sizeof(exLsState), sizeof(exLsState), &hk_getLevelSelectStateForMode, 0x90);

    static const uint8_t exDebNext[8] = {0x83, 0xf8, 0xff, 0x75, 0x38, 0x83, 0xee, 0x00};
    RegRelJmp(0x4a966e, exDebNext, sizeof(exDebNext), sizeof(exDebNext), &hk_debriefOnNextLevelLastCheck, 0x90);

    static const uint8_t exLsEnter[6] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x20};
    RegRelJmp(0x4b6a60, exLsEnter, sizeof(exLsEnter), sizeof(exLsEnter), &hk_levelSelectOnEnter, 0x90);

    static const uint8_t exSmEnter[9] = {0x55, 0x8b, 0xec, 0x81, 0xec, 0xd0, 0x00, 0x00, 0x00};
    RegRelJmp(0x4b1400, exSmEnter, sizeof(exSmEnter), sizeof(exSmEnter), &hk_scoresMenuOnEnter, 0x90);

    // 4b. Level number display overrides & custom levelcomplete ending hooks
    static const uint8_t exGetEnd[6] = {0x55, 0x8b, 0xec, 0x8b, 0x45, 0x0c};
    RegRelJmp(0x4a1f40, exGetEnd, sizeof(exGetEnd), sizeof(exGetEnd), &hk_getEndingLevelName, 0x90);

    static const uint8_t exEndAll[5] = {0xe8, 0x83, 0xdd, 0xff, 0xff};
    RegRelCall(0x4a3a88, exEndAll, sizeof(exEndAll), sizeof(exEndAll),
               reinterpret_cast<void*>(&hk_endingMenuCheckAllComplete));

    static const uint8_t exEndTxt[5] = {0xe8, 0x7b, 0xc2, 0xff, 0xff};
    RegRelCall(0x4a3af0, exEndTxt, sizeof(exEndTxt), sizeof(exEndTxt),
               reinterpret_cast<void*>(&hk_endingMenuGetText));

    static const uint8_t exLsTileNum[6] = {0x43, 0x8d, 0x45, 0xc4, 0x53, 0x50};
    RegRelJmp(0x4b8397, exLsTileNum, sizeof(exLsTileNum), sizeof(exLsTileNum), &hk_levelSelectTileNum, 0x90);

    static const uint8_t exLsCardFmt[11] = {0x8b, 0x8d, 0x68, 0xff, 0xff, 0xff, 0x8b, 0x51, 0x38, 0x42, 0x52};
    RegRelJmp(0x4b6f77, exLsCardFmt, sizeof(exLsCardFmt), sizeof(exLsCardFmt), &hk_levelSelectCardNumFmt, 0x90);

    static const uint8_t exLsCardInt[6] = {0x8b, 0x48, 0x38, 0x52, 0x41, 0x51};
    RegRelJmp(0x4b7175, exLsCardInt, sizeof(exLsCardInt), sizeof(exLsCardInt), &hk_levelSelectCardNumInt, 0x90);

    static const uint8_t exScoresNum[8] = {0x8b, 0x85, 0x40, 0xff, 0xff, 0xff, 0x40, 0x50};
    RegRelJmp(0x4b1631, exScoresNum, sizeof(exScoresNum), sizeof(exScoresNum), &hk_scoresCardNum, 0x90);

    static const uint8_t exDebNum[8] = {0x47, 0x57, 0x8d, 0x8d, 0x7c, 0xff, 0xff, 0xff};
    RegRelJmp(0x4a9898, exDebNum, sizeof(exDebNum), sizeof(exDebNum), &hk_debriefHeaderNum, 0x90);

    static const uint8_t exPauseNum1[8] = {0x47, 0x57, 0x8d, 0x95, 0x7c, 0xff, 0xff, 0xff};
    RegRelJmp(0x4ae4a1, exPauseNum1, sizeof(exPauseNum1), sizeof(exPauseNum1), &hk_pauseHeaderNum1, 0x90);

    static const uint8_t exPauseNum2[8] = {0x8b, 0x8f, 0xc0, 0x01, 0x00, 0x00, 0x41, 0x51};
    RegRelJmp(0x4aec43, exPauseNum2, sizeof(exPauseNum2), sizeof(exPauseNum2), &hk_pauseHeaderNum2, 0x90);

}
