#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace edgemod {

// Camera follow reset (gameplay/camera.cpp)
void ResetCamFollowState();

// Reset normal scores (gameplay/misc_gameplay.cpp)
void ResetNormalScores_Impl();

// Steam leaderboard mapping & Debrief button visibility (gameplay/leaderboards.cpp)
bool    __cdecl DebriefHasLeaderboard();
int32_t __cdecl GetDebriefButtonCount();

// Turbo Mode score/prism persistence (gameplay/turbo_mode.cpp)
void __cdecl EnsureTurboScoresLoaded();
void __cdecl SaveTurboScores();
void __cdecl ResetTurboScores();
void __cdecl OnTurboCustomLevelStart(int32_t levelType, int32_t levelIdx);

// Custom level categories (gameplay/custom_categories.cpp)
int32_t        __cdecl GetCustomCategoryCount();
bool           __cdecl IsCustomLevelType(int32_t levelType);
const wchar_t* __cdecl GetCustomCategoryNameW(int32_t levelType);
const wchar_t* __cdecl GetCustomCategoryShortNameW(int32_t levelType);
std::string    GetCustomCategoryNameUtf8(int32_t levelType);
int32_t        __cdecl FindCustomCategoryTypeByNameUtf8(const std::string& name);
int32_t        __cdecl GetCustomCategoryLevelCount(int32_t levelType);
int32_t        __cdecl GetDisplayLevelNumber(int32_t levelType, int32_t levelIdx);
std::vector<std::pair<std::string, std::vector<std::string>>> GetCustomCategoriesForPlaylist();
std::vector<std::string> GetVanillaCategoryForPlaylist(int32_t levelType);
void           __cdecl SetPendingCustomLevelSelectType(int32_t levelType);
void           __cdecl SetPendingCustomScoresType(int32_t levelType);
int32_t        __cdecl GetPendingCustomLevelSelectType();
int32_t        __cdecl GetPendingCustomScoresType();
int32_t        __cdecl GetNormalCustomLastPlayedType();
int32_t        __cdecl GetNormalCustomLastPlayedIdx(int32_t levelType);
void           __cdecl SetNormalCustomLastPlayed(int32_t levelType, int32_t levelIdx, bool save);
void           __cdecl ClearNormalCustomLastPlayedType(bool save);
void           __cdecl ResetNormalCustomLastPlayed(bool save);
void           __cdecl CustomCatIni_ResetLoaded();
void           __cdecl CustomCatIni_SetLastCat(const char* val, size_t len);
void           __cdecl CustomCatIni_SetLastIdx(const char* catName, size_t catLen, int32_t idx);
void           __cdecl CustomCatIni_AppendToIni(std::string* outIni);

} // namespace edgemod
