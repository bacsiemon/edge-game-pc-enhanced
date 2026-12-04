#pragma once

#include "config/mod_state.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace edgemod {

// Exact vanilla LevelMappingEntry / EdgeLevelInfo layout (0x74 = 116 bytes)
struct EdgeLevelInfo {
    EdgeString  filename;      // +0x00 (28B)
    EdgeString  nameSfx;       // +0x1c (28B)
    int32_t     leaderboardId; // +0x38
    int32_t     levelId;       // +0x3c
    EdgeWString levelName;     // +0x40 (24B)
    uint32_t    pad58;         // +0x58 (4B)
    uint32_t    rankTimes[5];  // +0x5c (20B)
    int16_t     prismCount;    // +0x70
    uint16_t    pad72;         // +0x72
};

static_assert(sizeof(EdgeLevelInfo) == 0x74, "EdgeLevelInfo must be 116 bytes");
static_assert(offsetof(EdgeLevelInfo, nameSfx) == 0x1c, "nameSfx offset");
static_assert(offsetof(EdgeLevelInfo, leaderboardId) == 0x38, "leaderboardId offset");
static_assert(offsetof(EdgeLevelInfo, levelId) == 0x3c, "levelId offset");
static_assert(offsetof(EdgeLevelInfo, levelName) == 0x40, "levelName offset");
static_assert(offsetof(EdgeLevelInfo, rankTimes) == 0x5c, "rankTimes offset");
static_assert(offsetof(EdgeLevelInfo, prismCount) == 0x70, "prismCount offset");

struct EdgeLevelInfoDeleter {
    void operator()(EdgeLevelInfo* p) const {
        if (p != nullptr) {
            reinterpret_cast<void(__thiscall*)(void*)>(0x4a4f70)(p);
            delete p;
        }
    }
};

using EdgeLevelInfoPtr = std::unique_ptr<EdgeLevelInfo, EdgeLevelInfoDeleter>;

struct CustomCategoryData {
    std::string                   nameUtf8;
    std::string                   lowerName;
    std::wstring                  nameW;
    std::wstring                  shortNameW;
    std::string                   levelComplete;
    std::vector<EdgeLevelInfoPtr> levels;
    std::vector<int32_t>          levelNos;
    std::vector<std::string>      levelCompletes;
    int32_t                       totalPrisms = 0;
};

// Shared state defined in categories_loader.cpp
extern std::vector<CustomCategoryData> g_customCategories;
extern std::vector<int32_t>            g_vanillaLevelNos[3];
extern std::vector<std::string>        g_vanillaLevelCompletes[3];
extern std::vector<std::string>        g_vanillaFilenamesForPlaylist[3];
extern std::string                     g_vanillaCatComplete[3];

inline const CustomCategoryData* GetCustomCategoryPtr(int32_t levelType) {
    if (levelType < 3) return nullptr;
    size_t idx = static_cast<size_t>(levelType - 3);
    if (idx >= g_customCategories.size()) return nullptr;
    return &g_customCategories[idx];
}

inline void AssignEdgeString(EdgeString* es, const std::string& s) {
    reinterpret_cast<void(__thiscall*)(EdgeString*, const char*, uint32_t)>(0x4013e0)(
        es, s.c_str(), static_cast<uint32_t>(s.size())
    );
}

inline std::string ToLowerAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c | 0x20);
    }
    return out;
}

inline std::string TrimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

inline std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (wlen <= 0) {
        std::wstring fallback;
        fallback.reserve(utf8.size());
        for (unsigned char c : utf8) fallback.push_back(static_cast<wchar_t>(c));
        return fallback;
    }
    std::wstring out(static_cast<size_t>(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &out[0], wlen);
    return out;
}

// Defined in categories_loader.cpp
std::wstring GetCustomCatExeDirW();
void         LoadCustomCategoriesFromDisk(uint8_t* levelList);

// Defined in categories_hooks.cpp
void ClearPendingEndingState();

} // namespace edgemod
