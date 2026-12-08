#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace edgemod {

// Camera follow reset (gameplay/camera.cpp)
void ResetCamFollowState();

// Checkpoint notification (gameplay/checkpoint_notif.cpp)
void __cdecl ResetCheckpointNotifState();
bool __cdecl IsCheckpointArrowActive();
void __cdecl RenderCheckpointArrow3D();

// Reset normal scores (gameplay/misc_gameplay.cpp)
void ResetNormalScores_Impl();

// Personal Best & Speedrun Ghosts (gameplay/pb_ghost.cpp)
enum GhostMode : uint8_t {
    GHOST_MODE_OFF         = 0,
    GHOST_MODE_PB          = 1,
    GHOST_MODE_ANY_PERCENT = 2,
    GHOST_MODE_100_PERCENT = 3
};

enum GhostStyle : uint8_t {
    GHOST_STYLE_OFF          = 0,
    GHOST_STYLE_DEFAULT      = 1,
    GHOST_STYLE_SOLID        = 2,
    GHOST_STYLE_ANDROID_HINT = 3,
    GHOST_STYLE_JAVA_HINT    = 4
};

struct GhostEdgeTimerState {
    bool     active;
    float    worldPos[3];
    bool     isNormal;
    int32_t  dirFlag;   // 0 or 1 (2D side)
    uint8_t  dirCode;   // 0..3 (3D plane & side)
    int32_t  curTicks;
    float    effTicks;
    float    effRise;
    uint32_t rgb;       // 0xRRGGBB
    float    opacity;   // 0..1
};

void __cdecl ResetPbGhostState();
void __cdecl OnPbGhostLevelStart();
void __cdecl OnPbGhostModeChanged();
void __cdecl OnPbGhostUpdateTick(uint8_t* ws);
void __cdecl OnPbGhostLevelCompleted(const uint8_t* ws);
void __cdecl RenderPbGhostIfActive();
void __cdecl RenderSolidGhostShadowsIfActive(void* d3dDev, const uint8_t* ws);
void __cdecl RenderOffscreenGhostIndicators(uint8_t* renderer, uint8_t* ws);
int  __cdecl GetGhostEdgeTimerStates(GhostEdgeTimerState outStates[3]);
void __cdecl DeleteAllPbGhosts(bool turbo);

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
