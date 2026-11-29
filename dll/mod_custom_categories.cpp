#include "mod_state.h"
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#pragma warning(push, 0)
#include "third_party/dr_wav.h"
#include "third_party/dr_mp3.h"
#include "third_party/dr_flac.h"
#pragma warning(pop)

namespace edgemod {

namespace {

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

struct RawXmlLevel {
    std::string filename;
    std::string nameSfx;
    int32_t     explicitId   = -1;
    int32_t     levelNo      = -1;
    std::string levelComplete;
    bool        hasPos       = false;
    int32_t     pos          = 0;
    std::string before;
    std::string after;
    uint32_t    placementSeq = 0;
};

struct RawXmlCategory {
    std::string              name;
    std::string              shortName;
    std::string              levelComplete;
    std::vector<RawXmlLevel> levels;
};

struct RawVanillaCategory {
    std::string              levelComplete;
    std::vector<RawXmlLevel> levels;
};

static std::vector<CustomCategoryData> g_customCategories;
static std::vector<int32_t>            g_vanillaLevelNos[3];
static std::vector<std::string>        g_vanillaLevelCompletes[3];
static std::vector<std::string>        g_vanillaFilenamesForPlaylist[3];
static std::string  g_vanillaCatComplete[3];
static std::string  g_pendingCustomEndingLevel;
static bool         g_pendingEndingUseCustomAllPrisms = false;
static bool         g_pendingEndingAllPrisms          = false;
static bool         g_pendingEndingUseCustomText      = false;
static std::wstring g_pendingEndingCustomTextW;
static int32_t g_pendingCustomLevelSelectType = -1;
static int32_t g_pendingCustomScoresType      = -1;

static void ClearPendingEndingState() {
    g_pendingCustomEndingLevel.clear();
    g_pendingEndingUseCustomAllPrisms = false;
    g_pendingEndingAllPrisms          = false;
    g_pendingEndingUseCustomText      = false;
    g_pendingEndingCustomTextW.clear();
}

// Normal-mode custom "continue" / last-played state (persisted in edgemod_settings.ini)
static std::string g_normalLastCustomCat;
static std::unordered_map<std::string, int32_t> g_normalCustomLastIdx;

// Fallback ID persistence (%LocalAppData%\Two Tribes\EDGE\edgemod_custom_ids.ini)
static std::unordered_map<std::string, int32_t> g_savedCustomIds;
static bool g_savedCustomIdsLoaded = false;

static void InitEdgeLevelInfo(EdgeLevelInfo* info) {
    std::memset(info, 0, sizeof(*info));
    info->filename.cap  = 15;
    info->nameSfx.cap   = 15;
    info->leaderboardId = -1;
    info->levelId       = -1;
    info->levelName.cap = 7;
}

static void AssignEdgeString(EdgeString* es, const std::string& s) {
    reinterpret_cast<void(__thiscall*)(EdgeString*, const char*, uint32_t)>(0x4013e0)(
        es, s.c_str(), static_cast<uint32_t>(s.size())
    );
}

static std::string ToLowerAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c | 0x20);
    }
    return out;
}

static std::string TrimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

static std::wstring Utf8ToWide(const std::string& utf8) {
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

static std::wstring GetExeDirW() {
    wchar_t exePath[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L".";
    wchar_t* slash = std::wcsrchr(exePath, L'\\');
    wchar_t* fslash = std::wcsrchr(exePath, L'/');
    if (fslash != nullptr && (slash == nullptr || fslash > slash)) slash = fslash;
    if (slash != nullptr) *slash = L'\0';
    return std::wstring(exePath);
}

static bool ReadWholeFileBytes(const std::wstring& path, std::string* out) {
    out->clear();
    HANDLE hFile = CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(hFile, &sz) || sz.QuadPart < 0 || sz.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(hFile);
        return false;
    }
    out->resize(static_cast<size_t>(sz.QuadPart));
    size_t total = 0;
    while (total < out->size()) {
        DWORD chunk = static_cast<DWORD>((std::min)(out->size() - total, static_cast<size_t>(65536)));
        DWORD got = 0;
        if (!ReadFile(hFile, &(*out)[total], chunk, &got, nullptr) || got == 0) break;
        total += got;
    }
    CloseHandle(hFile);
    out->resize(total);
    return true;
}

static bool WriteWholeFileAtomicW(const wchar_t* path, const std::string& content) {
    wchar_t tmpPath[MAX_PATH + 16]{};
    if (std::swprintf(tmpPath, MAX_PATH + 16, L"%ls.tmp", path) <= 0) return false;

    HANDLE hFile = CreateFileW(
        tmpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) return false;

    const char* ptr = content.data();
    size_t remaining = content.size();
    bool ok = true;
    while (remaining > 0) {
        DWORD chunk = static_cast<DWORD>((std::min)(remaining, static_cast<size_t>(65536)));
        DWORD written = 0;
        if (!WriteFile(hFile, ptr, chunk, &written, nullptr) || written != chunk) {
            ok = false;
            break;
        }
        ptr += written;
        remaining -= written;
    }
    if (ok) FlushFileBuffers(hFile);
    CloseHandle(hFile);
    if (!ok) {
        DeleteFileW(tmpPath);
        return false;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (MoveFileExW(tmpPath, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return true;
        }
        Sleep(5);
    }
    DeleteFileW(tmpPath);
    return false;
}

static bool ReadXmlFileToUtf8(const std::wstring& path, std::string* outUtf8) {
    outUtf8->clear();
    std::string raw;
    if (!ReadWholeFileBytes(path, &raw) || raw.empty()) return false;

    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(raw.data());
    bool isUtf16Le = false;
    size_t startOff = 0;
    if (raw.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE) {
        isUtf16Le = true;
        startOff = 2;
    } else if (raw.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
        startOff = 3;
    } else if (raw.size() >= 4 && bytes[0] == '<' && bytes[1] == 0x00 && bytes[3] == 0x00) {
        isUtf16Le = true;
    }

    if (isUtf16Le) {
        size_t wcharCount = (raw.size() - startOff) / 2;
        if (wcharCount == 0) return false;
        const wchar_t* wptr = reinterpret_cast<const wchar_t*>(raw.data() + startOff);
        int u8Len = WideCharToMultiByte(CP_UTF8, 0, wptr, static_cast<int>(wcharCount), nullptr, 0, nullptr, nullptr);
        if (u8Len <= 0) return false;
        outUtf8->resize(static_cast<size_t>(u8Len));
        WideCharToMultiByte(CP_UTF8, 0, wptr, static_cast<int>(wcharCount), &(*outUtf8)[0], u8Len, nullptr, nullptr);
        return true;
    }

    *outUtf8 = raw.substr(startOff);
    return true;
}

static std::string DecodeXmlEntities(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            if (s.compare(i, 5, "&amp;") == 0)       { out.push_back('&');  i += 4; continue; }
            if (s.compare(i, 4, "&lt;") == 0)        { out.push_back('<');  i += 3; continue; }
            if (s.compare(i, 4, "&gt;") == 0)        { out.push_back('>');  i += 3; continue; }
            if (s.compare(i, 6, "&quot;") == 0)      { out.push_back('"');  i += 5; continue; }
            if (s.compare(i, 6, "&apos;") == 0)      { out.push_back('\''); i += 5; continue; }
        }
        out.push_back(s[i]);
    }
    return out;
}

static std::string StripXmlComments(const std::string& xml) {
    std::string out;
    out.reserve(xml.size());
    size_t pos = 0;
    while (pos < xml.size()) {
        size_t cStart = xml.find("<!--", pos);
        if (cStart == std::string::npos) {
            out.append(xml, pos, xml.size() - pos);
            break;
        }
        out.append(xml, pos, cStart - pos);
        size_t cEnd = xml.find("-->", cStart + 4);
        if (cEnd == std::string::npos) break;
        pos = cEnd + 3;
    }
    return out;
}

static void ParseXmlAttributes(const std::string& tagBody, std::vector<std::pair<std::string, std::string>>* out) {
    out->clear();
    size_t i = 0;
    size_t n = tagBody.size();
    while (i < n) {
        while (i < n && (tagBody[i] == ' ' || tagBody[i] == '\t' || tagBody[i] == '\r' || tagBody[i] == '\n' || tagBody[i] == '/')) ++i;
        if (i >= n) break;
        size_t kStart = i;
        while (i < n && tagBody[i] != '=' && tagBody[i] != ' ' && tagBody[i] != '\t' && tagBody[i] != '\r' && tagBody[i] != '\n' && tagBody[i] != '/') ++i;
        std::string key = ToLowerAscii(tagBody.substr(kStart, i - kStart));
        while (i < n && (tagBody[i] == ' ' || tagBody[i] == '\t' || tagBody[i] == '\r' || tagBody[i] == '\n')) ++i;
        if (i >= n || tagBody[i] != '=') continue;
        ++i;
        while (i < n && (tagBody[i] == ' ' || tagBody[i] == '\t' || tagBody[i] == '\r' || tagBody[i] == '\n')) ++i;
        if (i >= n) break;
        std::string val;
        if (tagBody[i] == '"' || tagBody[i] == '\'') {
            char q = tagBody[i++];
            size_t vStart = i;
            while (i < n && tagBody[i] != q) ++i;
            val = DecodeXmlEntities(tagBody.substr(vStart, i - vStart));
            if (i < n) ++i;
        } else {
            size_t vStart = i;
            while (i < n && tagBody[i] != ' ' && tagBody[i] != '\t' && tagBody[i] != '\r' && tagBody[i] != '\n' && tagBody[i] != '/') ++i;
            val = DecodeXmlEntities(tagBody.substr(vStart, i - vStart));
        }
        if (!key.empty()) out->emplace_back(std::move(key), std::move(val));
    }
}

static const std::string* FindAttr(const std::vector<std::pair<std::string, std::string>>& attrs, const char* key) {
    for (const auto& kv : attrs) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

static bool ParseNonNegativeInt32(const std::string& s, int32_t* out) {
    std::string t = TrimAscii(s);
    if (t.empty()) return false;
    int64_t val = 0;
    for (char c : t) {
        if (c < '0' || c > '9') return false;
        val = val * 10 + (c - '0');
        if (val > 0x7fffffffLL) return false;
    }
    *out = static_cast<int32_t>(val);
    return true;
}

static bool ParsePositiveInt32(const std::string& s, int32_t* out) {
    int32_t val = 0;
    if (!ParseNonNegativeInt32(s, &val) || val <= 0) return false;
    *out = val;
    return true;
}

static bool ParseSignedInt32(const std::string& s, int32_t* out) {
    std::string t = TrimAscii(s);
    if (t.empty()) return false;
    size_t i = 0;
    bool neg = false;
    if (t[i] == '-') {
        neg = true;
        ++i;
    } else if (t[i] == '+') {
        ++i;
    }
    if (i >= t.size()) return false;
    int64_t val = 0;
    const int64_t limit = neg ? 0x80000000LL : 0x7fffffffLL;
    for (; i < t.size(); ++i) {
        char c = t[i];
        if (c < '0' || c > '9') return false;
        val = val * 10 + (c - '0');
        if (val > limit) return false;
    }
    *out = neg ? static_cast<int32_t>(-val) : static_cast<int32_t>(val);
    return true;
}

static std::string NormalizeTargetFilename(const std::string& raw) {
    std::string low = ToLowerAscii(TrimAscii(raw));
    if (low.size() > 4 && low.compare(low.size() - 4, 4, ".bin") == 0) {
        low.resize(low.size() - 4);
    }
    return low;
}

static bool HasExplicitPlacement(const RawXmlLevel& rl) {
    return rl.hasPos || !rl.before.empty() || !rl.after.empty();
}

static size_t ResolvePosIndex(int32_t pos, size_t curSize) {
    if (pos < 0) {
        int64_t idx = static_cast<int64_t>(curSize) + 1 + static_cast<int64_t>(pos);
        if (idx < 0) return 0;
        if (idx > static_cast<int64_t>(curSize)) return curSize;
        return static_cast<size_t>(idx);
    }
    if (pos <= 1) return 0;
    size_t idx = static_cast<size_t>(pos - 1);
    return (idx < curSize) ? idx : curSize;
}

struct PlacementItem {
    std::string lowerFn;
    bool        hasPos = false;
    int32_t     pos = 0;
    std::string beforeLower;
    std::string afterLower;
    uint32_t    placementSeq = 0;
};

static std::vector<size_t> ResolveCategoryOrder(const std::vector<PlacementItem>& items) {
    const size_t n = items.size();
    std::vector<size_t> result;
    result.reserve(n);
    std::vector<size_t> pending;
    for (size_t i = 0; i < n; ++i) {
        const auto& it = items[i];
        if (!it.hasPos && it.beforeLower.empty() && it.afterLower.empty()) {
            result.push_back(i);
        } else {
            pending.push_back(i);
        }
    }
    if (pending.empty()) return result;

    std::stable_sort(pending.begin(), pending.end(), [&](size_t a, size_t b) {
        return items[a].placementSeq < items[b].placementSeq;
    });

    std::vector<uint8_t> placed(pending.size(), 0);
    size_t remaining = pending.size();
    std::unordered_map<std::string, std::string> afterAnchorTail;

    auto findInResult = [&](const std::string& fn) -> ptrdiff_t {
        for (size_t k = 0; k < result.size(); ++k) {
            if (items[result[k]].lowerFn == fn) return static_cast<ptrdiff_t>(k);
        }
        return -1;
    };
    auto isPendingUnplaced = [&](const std::string& fn, size_t skipPos) -> bool {
        for (size_t j = 0; j < pending.size(); ++j) {
            if (j != skipPos && !placed[j] && items[pending[j]].lowerFn == fn) return true;
        }
        return false;
    };

    while (remaining > 0) {
        bool progressed = false;
        for (size_t p = 0; p < pending.size(); ++p) {
            if (placed[p]) continue;
            const size_t itemIdx = pending[p];
            const auto& it = items[itemIdx];

            if (!it.beforeLower.empty()) {
                ptrdiff_t idx = findInResult(it.beforeLower);
                if (idx >= 0) {
                    result.insert(result.begin() + idx, itemIdx);
                    placed[p] = 1;
                    --remaining;
                    progressed = true;
                    continue;
                }
                if (isPendingUnplaced(it.beforeLower, p)) continue;
            }

            if (!it.afterLower.empty()) {
                ptrdiff_t anchorIdx = findInResult(it.afterLower);
                if (anchorIdx >= 0) {
                    size_t insertIdx = static_cast<size_t>(anchorIdx) + 1;
                    auto tailIt = afterAnchorTail.find(it.afterLower);
                    if (tailIt != afterAnchorTail.end()) {
                        ptrdiff_t tailIdx = findInResult(tailIt->second);
                        if (tailIdx >= 0) insertIdx = static_cast<size_t>(tailIdx) + 1;
                    }
                    result.insert(result.begin() + static_cast<ptrdiff_t>(insertIdx), itemIdx);
                    afterAnchorTail[it.afterLower] = it.lowerFn;
                    placed[p] = 1;
                    --remaining;
                    progressed = true;
                    continue;
                }
                if (isPendingUnplaced(it.afterLower, p)) continue;
            }

            if (it.hasPos) {
                size_t insertIdx = ResolvePosIndex(it.pos, result.size());
                result.insert(result.begin() + static_cast<ptrdiff_t>(insertIdx), itemIdx);
            } else {
                result.push_back(itemIdx);
            }
            placed[p] = 1;
            --remaining;
            progressed = true;
        }

        if (!progressed) {
            for (size_t p = 0; p < pending.size(); ++p) {
                if (placed[p]) continue;
                const size_t itemIdx = pending[p];
                const auto& it = items[itemIdx];
                if (it.hasPos) {
                    size_t insertIdx = ResolvePosIndex(it.pos, result.size());
                    result.insert(result.begin() + static_cast<ptrdiff_t>(insertIdx), itemIdx);
                } else {
                    result.push_back(itemIdx);
                }
                placed[p] = 1;
                --remaining;
                break;
            }
        }
    }

    return result;
}

static bool IsXmlSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool HasXmlExtensionW(const wchar_t* fileName) {
    if (fileName == nullptr) return false;
    size_t len = std::wcslen(fileName);
    return len >= 4 && _wcsicmp(fileName + len - 4, L".xml") == 0;
}

static bool IsTagPrefix(const std::string& lowerXml, size_t pos, const char* tag) {
    size_t len = std::strlen(tag);
    if (pos + len > lowerXml.size()) return false;
    if (lowerXml.compare(pos, len, tag) != 0) return false;
    if (pos + len == lowerXml.size()) return true;
    char next = lowerXml[pos + len];
    return IsXmlSpace(next) || next == '>' || next == '/';
}

static size_t FindTagCloseQuoteAware(const std::string& s, size_t start) {
    char quote = '\0';
    for (size_t i = start; i < s.size(); ++i) {
        char c = s[i];
        if (quote != '\0') {
            if (c == quote) quote = '\0';
        } else {
            if (c == '"' || c == '\'') quote = c;
            else if (c == '>') return i;
        }
    }
    return std::string::npos;
}

static bool ExtractLevelsRootBody(
    const std::string& rawXml,
    std::string* outBody,
    std::string* outLowerBody
) {
    outBody->clear();
    outLowerBody->clear();
    if (rawXml.empty()) return false;

    std::string xml = StripXmlComments(rawXml);
    std::string lowerXml = ToLowerAscii(xml);

    size_t pos = 0;
    const size_t n = xml.size();
    while (pos < n) {
        while (pos < n && IsXmlSpace(xml[pos])) ++pos;
        if (pos >= n) return false;

        if (xml.compare(pos, 2, "<?") == 0) {
            size_t piEnd = xml.find("?>", pos + 2);
            if (piEnd == std::string::npos) return false;
            pos = piEnd + 2;
            continue;
        }

        if (xml.compare(pos, 2, "<!") == 0) {
            char quote = '\0';
            int bracketDepth = 0;
            size_t i = pos + 2;
            bool closed = false;
            for (; i < n; ++i) {
                char c = xml[i];
                if (quote != '\0') {
                    if (c == quote) quote = '\0';
                } else {
                    if (c == '"' || c == '\'') quote = c;
                    else if (c == '[') ++bracketDepth;
                    else if (c == ']' && bracketDepth > 0) --bracketDepth;
                    else if (c == '>' && bracketDepth == 0) {
                        pos = i + 1;
                        closed = true;
                        break;
                    }
                }
            }
            if (!closed) return false;
            continue;
        }

        break;
    }

    if (pos >= n || !IsTagPrefix(lowerXml, pos, "<levels")) return false;
    size_t openEnd = FindTagCloseQuoteAware(xml, pos + 7);
    if (openEnd == std::string::npos) return false;

    for (size_t k = openEnd; k > pos + 7; --k) {
        char c = xml[k - 1];
        if (IsXmlSpace(c)) continue;
        if (c == '/') return false;
        break;
    }

    size_t closeStart = std::string::npos;
    size_t searchEnd = n;
    while (searchEnd > openEnd + 1) {
        size_t cand = lowerXml.rfind("</levels", searchEnd - 1);
        if (cand == std::string::npos || cand <= openEnd) break;
        size_t j = cand + 8;
        while (j < n && IsXmlSpace(xml[j])) ++j;
        if (j < n && xml[j] == '>') {
            closeStart = cand;
            break;
        }
        searchEnd = cand;
    }
    if (closeStart == std::string::npos || closeStart <= openEnd) return false;

    *outBody = xml.substr(openEnd + 1, closeStart - (openEnd + 1));
    *outLowerBody = lowerXml.substr(openEnd + 1, closeStart - (openEnd + 1));
    return true;
}

static bool ParseLevelTagIntoRaw(
    const std::vector<std::pair<std::string, std::string>>& lvlAttrs,
    uint32_t* nextPlacementSeq,
    RawXmlLevel* outLvl
) {
    const std::string* pFn = FindAttr(lvlAttrs, "filename");
    std::string fn = (pFn != nullptr) ? TrimAscii(*pFn) : std::string();
    if (fn.empty()) return false;

    const std::string* pSfx    = FindAttr(lvlAttrs, "name_sfx");
    const std::string* pId     = FindAttr(lvlAttrs, "id");
    const std::string* pNo     = FindAttr(lvlAttrs, "levelno");
    const std::string* pLC     = FindAttr(lvlAttrs, "levelcomplete");
    const std::string* pPos    = FindAttr(lvlAttrs, "pos");
    const std::string* pBefore = FindAttr(lvlAttrs, "before");
    const std::string* pAfter  = FindAttr(lvlAttrs, "after");

    RawXmlLevel lvl{};
    lvl.filename = std::move(fn);
    if (pSfx != nullptr) lvl.nameSfx = TrimAscii(*pSfx);
    if (pId != nullptr) ParsePositiveInt32(*pId, &lvl.explicitId);
    if (pNo != nullptr) ParseNonNegativeInt32(*pNo, &lvl.levelNo);
    if (pLC != nullptr) lvl.levelComplete = TrimAscii(*pLC);
    if (pPos != nullptr) {
        int32_t parsedPos = 0;
        if (ParseSignedInt32(*pPos, &parsedPos)) {
            lvl.hasPos = true;
            lvl.pos    = parsedPos;
        }
    }
    if (pBefore != nullptr) lvl.before = NormalizeTargetFilename(*pBefore);
    if (pAfter != nullptr)  lvl.after  = NormalizeTargetFilename(*pAfter);
    if (HasExplicitPlacement(lvl) && nextPlacementSeq != nullptr) {
        lvl.placementSeq = ++(*nextPlacementSeq);
    }

    *outLvl = std::move(lvl);
    return true;
}

static void ParseCustomCategoriesFromXmlText(
    const std::string& xml,
    const std::string& lowerXml,
    std::vector<RawXmlCategory>* outCats,
    uint32_t* nextPlacementSeq
) {
    if (xml.empty()) return;

    size_t pos = 0;
    while (pos < xml.size()) {
        size_t lt = lowerXml.find("<custom", pos);
        if (lt == std::string::npos) break;
        if (!IsTagPrefix(lowerXml, lt, "<custom")) {
            pos = lt + 7;
            continue;
        }
        size_t gt = FindTagCloseQuoteAware(xml, lt + 7);
        if (gt == std::string::npos) break;

        bool selfClosing = false;
        for (size_t k = gt; k > lt + 7; --k) {
            char c = xml[k - 1];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
            if (c == '/') selfClosing = true;
            break;
        }

        std::vector<std::pair<std::string, std::string>> catAttrs;
        ParseXmlAttributes(xml.substr(lt + 7, gt - (lt + 7)), &catAttrs);

        if (selfClosing) {
            pos = gt + 1;
            continue;
        }

        size_t closeTag = lowerXml.find("</custom>", gt + 1);
        if (closeTag == std::string::npos) {
            pos = gt + 1;
            continue;
        }

        const std::string* pName      = FindAttr(catAttrs, "name");
        const std::string* pShortName = FindAttr(catAttrs, "shortname");
        const std::string* pComplete  = FindAttr(catAttrs, "levelcomplete");
        std::string catName     = (pName != nullptr) ? TrimAscii(*pName) : std::string();
        std::string catShort    = (pShortName != nullptr) ? TrimAscii(*pShortName) : std::string();
        std::string catComplete = (pComplete != nullptr) ? TrimAscii(*pComplete) : std::string();

        if (!catName.empty()) {
            RawXmlCategory* target = nullptr;
            std::string lowerName = ToLowerAscii(catName);
            for (auto& existing : *outCats) {
                if (ToLowerAscii(existing.name) == lowerName) {
                    target = &existing;
                    if (target->shortName.empty() && !catShort.empty()) {
                        target->shortName = catShort;
                    }
                    if (!catComplete.empty()) {
                        target->levelComplete = catComplete;
                    }
                    break;
                }
            }
            if (target == nullptr) {
                RawXmlCategory rc{};
                rc.name          = std::move(catName);
                rc.shortName     = std::move(catShort);
                rc.levelComplete = std::move(catComplete);
                outCats->push_back(std::move(rc));
                target = &outCats->back();
            }

            size_t innerPos = gt + 1;
            while (innerPos < closeTag) {
                size_t lStart = lowerXml.find("<level", innerPos);
                if (lStart == std::string::npos || lStart >= closeTag) break;
                if (!IsTagPrefix(lowerXml, lStart, "<level")) {
                    innerPos = lStart + 6;
                    continue;
                }
                size_t lEnd = FindTagCloseQuoteAware(xml, lStart + 6);
                if (lEnd == std::string::npos || lEnd > closeTag) break;

                std::vector<std::pair<std::string, std::string>> lvlAttrs;
                ParseXmlAttributes(xml.substr(lStart + 6, lEnd - (lStart + 6)), &lvlAttrs);

                RawXmlLevel lvl{};
                if (ParseLevelTagIntoRaw(lvlAttrs, nextPlacementSeq, &lvl)) {
                    target->levels.push_back(std::move(lvl));
                }
                innerPos = lEnd + 1;
            }
        }
        pos = closeTag + 9;
    }
}

static void ParseVanillaCategoriesFromXmlText(
    const std::string& xml,
    const std::string& lowerXml,
    RawVanillaCategory outVanilla[3],
    uint32_t* nextPlacementSeq
) {
    if (xml.empty()) return;

    static const char* const kOpenTags[3]  = {"<standard", "<extended", "<bonus"};
    static const char* const kCloseTags[3] = {"</standard>", "</extended>", "</bonus>"};

    for (int type = 0; type <= 2; ++type) {
        size_t tagLen = std::strlen(kOpenTags[type]);
        size_t pos = 0;

        while (pos < xml.size()) {
            size_t lt = lowerXml.find(kOpenTags[type], pos);
            if (lt == std::string::npos) break;
            if (!IsTagPrefix(lowerXml, lt, kOpenTags[type])) {
                pos = lt + tagLen;
                continue;
            }
            size_t gt = FindTagCloseQuoteAware(xml, lt + tagLen);
            if (gt == std::string::npos) break;

            bool selfClosing = false;
            for (size_t k = gt; k > lt + tagLen; --k) {
                char c = xml[k - 1];
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
                if (c == '/') selfClosing = true;
                break;
            }
            if (selfClosing) {
                pos = gt + 1;
                continue;
            }

            size_t closeTag = lowerXml.find(kCloseTags[type], gt + 1);
            if (closeTag == std::string::npos) break;

            std::vector<std::pair<std::string, std::string>> catAttrs;
            ParseXmlAttributes(xml.substr(lt + tagLen, gt - (lt + tagLen)), &catAttrs);
            const std::string* pCatComplete = FindAttr(catAttrs, "levelcomplete");
            if (pCatComplete != nullptr) {
                std::string cc = TrimAscii(*pCatComplete);
                if (!cc.empty()) outVanilla[type].levelComplete = std::move(cc);
            }

            size_t innerPos = gt + 1;
            while (innerPos < closeTag) {
                size_t lStart = lowerXml.find("<level", innerPos);
                if (lStart == std::string::npos || lStart >= closeTag) break;
                if (!IsTagPrefix(lowerXml, lStart, "<level")) {
                    innerPos = lStart + 6;
                    continue;
                }
                size_t lEnd = FindTagCloseQuoteAware(xml, lStart + 6);
                if (lEnd == std::string::npos || lEnd > closeTag) break;

                std::vector<std::pair<std::string, std::string>> lvlAttrs;
                ParseXmlAttributes(xml.substr(lStart + 6, lEnd - (lStart + 6)), &lvlAttrs);

                RawXmlLevel lvl{};
                if (ParseLevelTagIntoRaw(lvlAttrs, nextPlacementSeq, &lvl)) {
                    outVanilla[type].levels.push_back(std::move(lvl));
                }
                innerPos = lEnd + 1;
            }
            pos = closeTag + std::strlen(kCloseTags[type]);
        }
    }
}

static bool GetCustomIdsPathW(wchar_t* outPath, size_t cap, bool createDirs) {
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
        int r3 = std::swprintf(outPath, cap, L"%ls\\Two Tribes\\EDGE\\edgemod_custom_ids.ini", base);
        if (r1 > 0 && r2 > 0 && r3 > 0 && static_cast<size_t>(r3) < cap) {
            if (createDirs) {
                CreateDirectoryW(dir1, nullptr);
                CreateDirectoryW(dir2, nullptr);
            }
            return true;
        }
    }

    std::wstring exeDir = GetExeDirW();
    int r = std::swprintf(outPath, cap, L"%ls\\edgemod_custom_ids.ini", exeDir.c_str());
    return (r > 0 && static_cast<size_t>(r) < cap);
}

static void EnsureCustomIdsLoaded() {
    if (g_savedCustomIdsLoaded) return;
    g_savedCustomIdsLoaded = true;
    g_savedCustomIds.clear();

    wchar_t iniPath[MAX_PATH]{};
    if (!GetCustomIdsPathW(iniPath, MAX_PATH, false)) return;

    std::string data;
    if (!ReadWholeFileBytes(iniPath, &data) || data.empty()) return;

    size_t pos = 0;
    if (data.size() >= 3 &&
        static_cast<uint8_t>(data[0]) == 0xEF &&
        static_cast<uint8_t>(data[1]) == 0xBB &&
        static_cast<uint8_t>(data[2]) == 0xBF) {
        pos = 3;
    }

    bool inIdsSec = false;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        size_t lineEnd = (nl == std::string::npos) ? data.size() : nl;
        std::string line = TrimAscii(data.substr(pos, lineEnd - pos));
        pos = (nl == std::string::npos) ? data.size() : (nl + 1);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            size_t close = line.find(']');
            if (close != std::string::npos) {
                std::string sec = ToLowerAscii(TrimAscii(line.substr(1, close - 1)));
                inIdsSec = (sec == "custom_level_ids");
            }
            continue;
        }
        if (!inIdsSec) continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = ToLowerAscii(TrimAscii(line.substr(0, eq)));
        std::string val = TrimAscii(line.substr(eq + 1));
        int32_t id = -1;
        if (!key.empty() && ParsePositiveInt32(val, &id)) {
            g_savedCustomIds[key] = id;
        }
    }
}

static void SaveCustomIdsToIni() {
    wchar_t iniPath[MAX_PATH + 16]{};
    if (!GetCustomIdsPathW(iniPath, MAX_PATH, true)) return;

    std::vector<std::pair<std::string, int32_t>> sorted(g_savedCustomIds.begin(), g_savedCustomIds.end());
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    std::string out;
    out.reserve(512 + sorted.size() * 32);
    out += "; EDGE PC Mod auto-assigned custom level IDs (keeps saved scores stable)\r\n";
    out += "[custom_level_ids]\r\n";
    char buf[32]{};
    for (const auto& kv : sorted) {
        std::snprintf(buf, sizeof(buf), "%d", kv.second);
        out += kv.first;
        out += " = ";
        out += buf;
        out += "\r\n";
    }
    WriteWholeFileAtomicW(iniPath, out);
}

static void CollectSortedXmlFilesInDir(
    const std::wstring& dirPath,
    const wchar_t* skipFileName,
    std::vector<std::wstring>* outFullPaths
) {
    std::vector<std::wstring> fileNames;
    WIN32_FIND_DATAW fd{};
    std::wstring pattern = dirPath + L"\\*.xml";
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
            if (!HasXmlExtensionW(fd.cFileName)) continue;
            if (skipFileName != nullptr && _wcsicmp(fd.cFileName, skipFileName) == 0) continue;
            fileNames.emplace_back(fd.cFileName);
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    std::sort(fileNames.begin(), fileNames.end(), [](const std::wstring& a, const std::wstring& b) {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    });
    for (const auto& fn : fileNames) {
        outFullPaths->push_back(dirPath + L"\\" + fn);
    }
}

static void LoadCustomCategoriesFromDisk(uint8_t* levelList) {
    g_customCategories.clear();
    for (int t = 0; t < 3; ++t) {
        g_vanillaLevelNos[t].clear();
        g_vanillaLevelCompletes[t].clear();
        g_vanillaFilenamesForPlaylist[t].clear();
        g_vanillaCatComplete[t].clear();
    }
    ClearPendingEndingState();
    if (levelList == nullptr) return;

    EnsureCustomIdsLoaded();

    std::wstring exeDir = GetExeDirW();
    std::wstring levelsDir = exeDir + L"\\levels";
    std::vector<RawXmlCategory> rawCats;
    RawVanillaCategory rawVanilla[3]{};
    uint32_t nextPlacementSeq = 0;

    auto tryParseXmlFile = [&](const std::wstring& path) {
        std::string xmlUtf8;
        std::string levelsBody;
        std::string lowerLevelsBody;
        if (ReadXmlFileToUtf8(path, &xmlUtf8) &&
            ExtractLevelsRootBody(xmlUtf8, &levelsBody, &lowerLevelsBody)) {
            ParseVanillaCategoriesFromXmlText(levelsBody, lowerLevelsBody, rawVanilla, &nextPlacementSeq);
            ParseCustomCategoriesFromXmlText(levelsBody, lowerLevelsBody, &rawCats, &nextPlacementSeq);
        }
    };

    tryParseXmlFile(levelsDir + L"\\mapping.xml");

    std::vector<std::wstring> extraXmlFiles;
    CollectSortedXmlFilesInDir(levelsDir, L"mapping.xml", &extraXmlFiles);
    CollectSortedXmlFilesInDir(levelsDir + L"\\custom", nullptr, &extraXmlFiles);
    for (const auto& path : extraXmlFiles) {
        tryParseXmlFile(path);
    }

    // Collect all vanilla level IDs (types 0..2) mapped to their owning filename so
    // distinct .bin files never share an ID, while the same filename across categories can.
    std::unordered_map<int32_t, std::string> idOwnerFilename;
    for (int type = 0; type <= 2; ++type) {
        const auto* beginPtr = *reinterpret_cast<const EdgeLevelInfo* const*>(levelList + 0x4 + type * 16);
        const auto* endPtr   = *reinterpret_cast<const EdgeLevelInfo* const*>(levelList + 0x8 + type * 16);
        if (beginPtr == nullptr || endPtr == nullptr || endPtr < beginPtr) continue;
        for (const EdgeLevelInfo* it = beginPtr; it < endPtr; ++it) {
            const char* fn = it->filename.c_str();
            if (it->levelId > 0) {
                idOwnerFilename.emplace(it->levelId, (fn != nullptr) ? ToLowerAscii(fn) : std::string());
            }
        }
    }

    std::random_device rd;
    uint64_t seed = (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(GetTickCount64());
    std::mt19937 rng(static_cast<uint32_t>(seed ^ (seed >> 32)));
    std::uniform_int_distribution<int32_t> idDist(100000000, 999999999);

    auto loadBinHeader = reinterpret_cast<uint8_t(__cdecl*)(EdgeString*, EdgeLevelInfo*)>(0x475270);
    auto vecPushBack   = reinterpret_cast<void(__thiscall*)(void*, const EdgeLevelInfo*)>(0x4a5550);
    bool idsDirty = false;

    auto resolveLevelId = [&](const std::string& catLowerName,
                              const std::string& lowerFn,
                              const RawXmlLevel& rl,
                              int32_t binHeaderId,
                              const std::unordered_set<int32_t>& catUsedIds) -> int32_t {
        auto canUseId = [&](int32_t id) -> bool {
            if (id <= 0 || catUsedIds.count(id) != 0) return false;
            auto ownerIt = idOwnerFilename.find(id);
            return (ownerIt == idOwnerFilename.end() || ownerIt->second == lowerFn);
        };

        int32_t chosenId = -1;
        if (canUseId(rl.explicitId)) {
            chosenId = rl.explicitId;
        } else if (canUseId(binHeaderId)) {
            chosenId = binHeaderId;
        } else {
            std::string catKey = catLowerName + "|" + lowerFn;
            auto catSavedIt = g_savedCustomIds.find(catKey);
            auto legSavedIt = g_savedCustomIds.find(lowerFn);
            if (catSavedIt != g_savedCustomIds.end() && canUseId(catSavedIt->second)) {
                chosenId = catSavedIt->second;
            } else if (legSavedIt != g_savedCustomIds.end() && canUseId(legSavedIt->second)) {
                chosenId = legSavedIt->second;
            } else {
                for (int attempt = 0; attempt < 256; ++attempt) {
                    int32_t cand = idDist(rng);
                    if (idOwnerFilename.count(cand) == 0 && catUsedIds.count(cand) == 0) {
                        chosenId = cand;
                        break;
                    }
                }
                if (chosenId > 0) {
                    std::string storeKey = (g_savedCustomIds.count(lowerFn) == 0) ? lowerFn : catKey;
                    g_savedCustomIds[storeKey] = chosenId;
                    idsDirty = true;
                }
            }
        }
        return chosenId;
    };

    static const char* const kVanillaCatKeys[3] = {"standard", "extended", "bonus"};
    struct VanillaEntryMeta {
        size_t      vecIdx = 0;
        std::string filename;
        std::string lowerFn;
        int32_t     levelNo = -1;
        std::string levelComplete;
        bool        hasPos = false;
        int32_t     pos = 0;
        std::string beforeLower;
        std::string afterLower;
        uint32_t    placementSeq = 0;
    };

    for (int type = 0; type <= 2; ++type) {
        g_vanillaCatComplete[type] = rawVanilla[type].levelComplete;
        uint8_t* vecPtr = levelList + 0x4 + type * 16;
        EdgeLevelInfo* beginPtr = *reinterpret_cast<EdgeLevelInfo**>(vecPtr);
        EdgeLevelInfo* endPtr   = *reinterpret_cast<EdgeLevelInfo**>(vecPtr + 0x4);
        size_t curCount = (beginPtr != nullptr && endPtr != nullptr && endPtr >= beginPtr)
            ? static_cast<size_t>(endPtr - beginPtr)
            : 0;

        std::vector<VanillaEntryMeta> metaList;
        metaList.reserve(curCount + rawVanilla[type].levels.size());
        std::unordered_map<std::string, size_t> metaIdxByFn;
        std::unordered_set<int32_t> catUsedIds;

        for (size_t i = 0; i < curCount; ++i) {
            const char* rawFn = beginPtr[i].filename.c_str();
            std::string fnStr = (rawFn != nullptr) ? std::string(rawFn) : std::string();
            std::string lowerFn = ToLowerAscii(fnStr);
            if (beginPtr[i].levelId > 0) {
                catUsedIds.insert(beginPtr[i].levelId);
            }
            VanillaEntryMeta m{};
            m.vecIdx   = i;
            m.filename = std::move(fnStr);
            m.lowerFn  = lowerFn;
            if (!lowerFn.empty()) {
                metaIdxByFn.emplace(std::move(lowerFn), metaList.size());
            }
            metaList.push_back(std::move(m));
        }

        for (const auto& rl : rawVanilla[type].levels) {
            std::string lowerFn = ToLowerAscii(rl.filename);
            if (lowerFn.empty()) continue;

            auto existingIt = metaIdxByFn.find(lowerFn);
            if (existingIt != metaIdxByFn.end()) {
                VanillaEntryMeta& m = metaList[existingIt->second];
                if (rl.levelNo >= 0) m.levelNo = rl.levelNo;
                if (!rl.levelComplete.empty()) m.levelComplete = rl.levelComplete;
                if (HasExplicitPlacement(rl)) {
                    m.hasPos       = rl.hasPos;
                    m.pos          = rl.pos;
                    m.beforeLower  = rl.before;
                    m.afterLower   = rl.after;
                    m.placementSeq = rl.placementSeq;
                }
                continue;
            }

            EdgeLevelInfoPtr info(new EdgeLevelInfo());
            InitEdgeLevelInfo(info.get());
            AssignEdgeString(&info->filename, rl.filename);
            if (!rl.nameSfx.empty()) {
                AssignEdgeString(&info->nameSfx, rl.nameSfx);
            }
            if (loadBinHeader(&info->filename, info.get()) == 0) {
                continue;
            }

            int32_t chosenId = resolveLevelId(kVanillaCatKeys[type], lowerFn, rl, info->levelId, catUsedIds);
            if (chosenId <= 0) continue;

            info->levelId       = chosenId;
            info->leaderboardId = -1;
            vecPushBack(vecPtr, info.get());

            catUsedIds.insert(chosenId);
            idOwnerFilename.emplace(chosenId, lowerFn);

            VanillaEntryMeta m{};
            m.vecIdx        = curCount++;
            m.filename      = rl.filename;
            m.lowerFn       = lowerFn;
            m.levelNo       = rl.levelNo;
            m.levelComplete = rl.levelComplete;
            m.hasPos        = rl.hasPos;
            m.pos           = rl.pos;
            m.beforeLower   = rl.before;
            m.afterLower    = rl.after;
            m.placementSeq  = rl.placementSeq;
            metaIdxByFn.emplace(std::move(lowerFn), metaList.size());
            metaList.push_back(std::move(m));
        }

        beginPtr = *reinterpret_cast<EdgeLevelInfo**>(vecPtr);
        endPtr   = *reinterpret_cast<EdgeLevelInfo**>(vecPtr + 0x4);
        size_t finalCount = (beginPtr != nullptr && endPtr != nullptr && endPtr >= beginPtr)
            ? static_cast<size_t>(endPtr - beginPtr)
            : 0;
        if (finalCount == 0 || finalCount != metaList.size()) continue;

        std::vector<PlacementItem> placements;
        placements.reserve(finalCount);
        for (const auto& m : metaList) {
            PlacementItem pi{};
            pi.lowerFn      = m.lowerFn;
            pi.hasPos       = m.hasPos;
            pi.pos          = m.pos;
            pi.beforeLower  = m.beforeLower;
            pi.afterLower   = m.afterLower;
            pi.placementSeq = m.placementSeq;
            placements.push_back(std::move(pi));
        }

        std::vector<size_t> order = ResolveCategoryOrder(placements);
        if (order.size() != finalCount) continue;

        bool changed = false;
        for (size_t i = 0; i < finalCount; ++i) {
            if (metaList[order[i]].vecIdx != i) {
                changed = true;
                break;
            }
        }
        if (changed) {
            std::vector<uint8_t> tmp(finalCount * sizeof(EdgeLevelInfo));
            for (size_t i = 0; i < finalCount; ++i) {
                const size_t srcIdx = metaList[order[i]].vecIdx;
                std::memcpy(tmp.data() + i * sizeof(EdgeLevelInfo), &beginPtr[srcIdx], sizeof(EdgeLevelInfo));
            }
            std::memcpy(beginPtr, tmp.data(), finalCount * sizeof(EdgeLevelInfo));
        }

        g_vanillaLevelNos[type].reserve(finalCount);
        g_vanillaLevelCompletes[type].reserve(finalCount);
        g_vanillaFilenamesForPlaylist[type].reserve(finalCount);
        for (size_t i = 0; i < finalCount; ++i) {
            const auto& m = metaList[order[i]];
            g_vanillaLevelNos[type].push_back(m.levelNo);
            g_vanillaLevelCompletes[type].push_back(m.levelComplete);
            if (!m.filename.empty()) {
                g_vanillaFilenamesForPlaylist[type].push_back(m.filename);
            }
        }
    }

    for (const auto& rc : rawCats) {
        CustomCategoryData cat{};
        cat.nameUtf8      = rc.name;
        cat.lowerName     = ToLowerAscii(rc.name);
        cat.nameW         = Utf8ToWide(rc.name);
        cat.shortNameW    = Utf8ToWide(rc.shortName.empty() ? rc.name : rc.shortName);
        cat.levelComplete = rc.levelComplete;
        if (cat.nameW.empty()) continue;

        std::vector<RawXmlLevel> mergedLevels;
        mergedLevels.reserve(rc.levels.size());
        std::unordered_map<std::string, size_t> mergedIdxByFn;
        for (const auto& rl : rc.levels) {
            std::string lowerFn = ToLowerAscii(rl.filename);
            if (lowerFn.empty()) continue;
            auto it = mergedIdxByFn.find(lowerFn);
            if (it != mergedIdxByFn.end()) {
                RawXmlLevel& dst = mergedLevels[it->second];
                if (!rl.nameSfx.empty()) dst.nameSfx = rl.nameSfx;
                if (rl.explicitId > 0) dst.explicitId = rl.explicitId;
                if (rl.levelNo >= 0) dst.levelNo = rl.levelNo;
                if (!rl.levelComplete.empty()) dst.levelComplete = rl.levelComplete;
                if (HasExplicitPlacement(rl)) {
                    dst.hasPos       = rl.hasPos;
                    dst.pos          = rl.pos;
                    dst.before       = rl.before;
                    dst.after        = rl.after;
                    dst.placementSeq = rl.placementSeq;
                }
            } else {
                mergedIdxByFn.emplace(std::move(lowerFn), mergedLevels.size());
                mergedLevels.push_back(rl);
            }
        }

        std::unordered_set<int32_t> catUsedIds;
        std::vector<EdgeLevelInfoPtr>   loadedInfos;
        std::vector<const RawXmlLevel*> loadedMeta;
        std::vector<PlacementItem>      placements;
        loadedInfos.reserve(mergedLevels.size());
        loadedMeta.reserve(mergedLevels.size());
        placements.reserve(mergedLevels.size());

        for (const auto& rl : mergedLevels) {
            std::string lowerFn = ToLowerAscii(rl.filename);

            EdgeLevelInfoPtr info(new EdgeLevelInfo());
            InitEdgeLevelInfo(info.get());
            AssignEdgeString(&info->filename, rl.filename);
            if (!rl.nameSfx.empty()) {
                AssignEdgeString(&info->nameSfx, rl.nameSfx);
            }

            if (loadBinHeader(&info->filename, info.get()) == 0) {
                continue;
            }

            int32_t chosenId = resolveLevelId(cat.lowerName, lowerFn, rl, info->levelId, catUsedIds);
            if (chosenId <= 0) continue;

            info->levelId       = chosenId;
            info->leaderboardId = -1;
            catUsedIds.insert(chosenId);
            idOwnerFilename.emplace(chosenId, lowerFn);

            PlacementItem pi{};
            pi.lowerFn      = std::move(lowerFn);
            pi.hasPos       = rl.hasPos;
            pi.pos          = rl.pos;
            pi.beforeLower  = rl.before;
            pi.afterLower   = rl.after;
            pi.placementSeq = rl.placementSeq;

            loadedInfos.push_back(std::move(info));
            loadedMeta.push_back(&rl);
            placements.push_back(std::move(pi));
        }

        if (loadedInfos.empty()) continue;

        std::vector<size_t> order = ResolveCategoryOrder(placements);
        cat.levels.reserve(order.size());
        cat.levelNos.reserve(order.size());
        cat.levelCompletes.reserve(order.size());
        for (size_t idx : order) {
            cat.totalPrisms += static_cast<int32_t>(loadedInfos[idx]->prismCount);
            cat.levels.push_back(std::move(loadedInfos[idx]));
            cat.levelNos.push_back(loadedMeta[idx]->levelNo);
            cat.levelCompletes.push_back(loadedMeta[idx]->levelComplete);
        }

        g_customCategories.push_back(std::move(cat));
    }

    if (idsDirty) {
        SaveCustomIdsToIni();
    }
}

static const CustomCategoryData* GetCustomCategoryPtr(int32_t levelType) {
    if (levelType < 3) return nullptr;
    size_t idx = static_cast<size_t>(levelType - 3);
    if (idx >= g_customCategories.size()) return nullptr;
    return &g_customCategories[idx];
}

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
        const std::wstring levelsDir = GetExeDirW() + L"\\levels\\";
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

// ------------------------------------------------------------------
// 5. Loose sfx/ Level Voice Fallback Player (for custom levels)
// ------------------------------------------------------------------

struct SharedCuePtr {
    void* ptr;
    void* ref;
};

struct WinmmWaveOutApi {
    HMODULE mod = nullptr;
    bool    initAttempted = false;
    MMRESULT (WINAPI* openFn)(LPHWAVEOUT, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD) = nullptr;
    MMRESULT (WINAPI* prepareFn)(HWAVEOUT, LPWAVEHDR, UINT) = nullptr;
    MMRESULT (WINAPI* writeFn)(HWAVEOUT, LPWAVEHDR, UINT) = nullptr;
    MMRESULT (WINAPI* unprepareFn)(HWAVEOUT, LPWAVEHDR, UINT) = nullptr;
    MMRESULT (WINAPI* resetFn)(HWAVEOUT) = nullptr;
    MMRESULT (WINAPI* closeFn)(HWAVEOUT) = nullptr;
};

static WinmmWaveOutApi g_winmmWaveOut;
static std::mutex        g_voiceMutex;
static std::thread       g_voiceThread;
static std::atomic<bool> g_voiceStop{false};
static std::atomic<bool> g_voicePlaying{false};

static bool EnsureWinmmWaveOutLoaded() {
    if (g_winmmWaveOut.initAttempted) {
        return g_winmmWaveOut.openFn != nullptr;
    }
    g_winmmWaveOut.initAttempted = true;
    HMODULE mod = LoadLibraryW(L"winmm.dll");
    if (mod == nullptr) return false;
    g_winmmWaveOut.mod = mod;
    g_winmmWaveOut.openFn      = reinterpret_cast<decltype(g_winmmWaveOut.openFn)>(GetProcAddress(mod, "waveOutOpen"));
    g_winmmWaveOut.prepareFn   = reinterpret_cast<decltype(g_winmmWaveOut.prepareFn)>(GetProcAddress(mod, "waveOutPrepareHeader"));
    g_winmmWaveOut.writeFn     = reinterpret_cast<decltype(g_winmmWaveOut.writeFn)>(GetProcAddress(mod, "waveOutWrite"));
    g_winmmWaveOut.unprepareFn = reinterpret_cast<decltype(g_winmmWaveOut.unprepareFn)>(GetProcAddress(mod, "waveOutUnprepareHeader"));
    g_winmmWaveOut.resetFn     = reinterpret_cast<decltype(g_winmmWaveOut.resetFn)>(GetProcAddress(mod, "waveOutReset"));
    g_winmmWaveOut.closeFn     = reinterpret_cast<decltype(g_winmmWaveOut.closeFn)>(GetProcAddress(mod, "waveOutClose"));
    if (g_winmmWaveOut.openFn == nullptr ||
        g_winmmWaveOut.prepareFn == nullptr ||
        g_winmmWaveOut.writeFn == nullptr ||
        g_winmmWaveOut.unprepareFn == nullptr ||
        g_winmmWaveOut.resetFn == nullptr ||
        g_winmmWaveOut.closeFn == nullptr) {
        g_winmmWaveOut.openFn = nullptr;
        return false;
    }
    return true;
}

static bool IsSafeCueFileName(const char* cueName) {
    if (cueName == nullptr || cueName[0] == '\0') return false;
    for (const char* p = cueName; *p != '\0'; ++p) {
        char c = *p;
        if (c == '/' || c == '\\' || c == ':') return false;
        if (c == '.' && p[1] == '.') return false;
    }
    return true;
}

static bool DecodeLooseVoiceFile(
    const std::wstring& path, int extKind,
    std::vector<int16_t>* outPcm, uint32_t* outRate, uint16_t* outCh
) {
    outPcm->clear();
    *outRate = 0;
    *outCh   = 0;

    uint32_t rate = 0;
    uint32_t ch   = 0;
    std::vector<int16_t> raw;

    if (extKind == 0) {
        drwav wav{};
        if (!drwav_init_file_w(&wav, path.c_str(), nullptr)) return false;
        rate = wav.sampleRate;
        ch   = wav.channels;
        if (rate < 8000u || rate > 192000u || ch == 0u || ch > 8u) {
            drwav_uninit(&wav);
            return false;
        }
        uint64_t maxFrames = static_cast<uint64_t>(rate) * 30u;
        uint64_t capFrames = (wav.totalPCMFrameCount > 0 && wav.totalPCMFrameCount < maxFrames)
            ? wav.totalPCMFrameCount
            : maxFrames;
        raw.resize(static_cast<size_t>(capFrames) * ch);
        drwav_uint64 got = drwav_read_pcm_frames_s16(&wav, capFrames, raw.data());
        drwav_uninit(&wav);
        raw.resize(static_cast<size_t>(got) * ch);
    } else if (extKind == 1) {
        drmp3 mp3{};
        if (!drmp3_init_file_w(&mp3, path.c_str(), nullptr)) return false;
        rate = mp3.sampleRate;
        ch   = mp3.channels;
        if (rate < 8000u || rate > 192000u || ch == 0u || ch > 8u) {
            drmp3_uninit(&mp3);
            return false;
        }
        uint64_t maxFrames = static_cast<uint64_t>(rate) * 30u;
        constexpr uint64_t kChunk = 4096u;
        std::vector<int16_t> tmp(static_cast<size_t>(kChunk) * ch);
        uint64_t totalFrames = 0;
        while (totalFrames < maxFrames) {
            uint64_t toRead = (std::min)(kChunk, maxFrames - totalFrames);
            drmp3_uint64 got = drmp3_read_pcm_frames_s16(&mp3, toRead, tmp.data());
            if (got == 0) break;
            raw.insert(raw.end(), tmp.data(), tmp.data() + static_cast<size_t>(got) * ch);
            totalFrames += got;
        }
        drmp3_uninit(&mp3);
    } else if (extKind == 2) {
        drflac* flac = drflac_open_file_w(path.c_str(), nullptr);
        if (flac == nullptr) return false;
        rate = flac->sampleRate;
        ch   = flac->channels;
        if (rate < 8000u || rate > 192000u || ch == 0u || ch > 8u) {
            drflac_close(flac);
            return false;
        }
        uint64_t maxFrames = static_cast<uint64_t>(rate) * 30u;
        constexpr uint64_t kChunk = 4096u;
        std::vector<int16_t> tmp(static_cast<size_t>(kChunk) * ch);
        uint64_t totalFrames = 0;
        while (totalFrames < maxFrames) {
            uint64_t toRead = (std::min)(kChunk, maxFrames - totalFrames);
            drflac_uint64 got = drflac_read_pcm_frames_s16(flac, toRead, tmp.data());
            if (got == 0) break;
            raw.insert(raw.end(), tmp.data(), tmp.data() + static_cast<size_t>(got) * ch);
            totalFrames += got;
        }
        drflac_close(flac);
    } else {
        return false;
    }

    if (raw.empty()) return false;

    if (ch > 2u) {
        size_t frames = raw.size() / ch;
        outPcm->resize(frames * 2u);
        for (size_t f = 0; f < frames; ++f) {
            (*outPcm)[f * 2u + 0u] = raw[f * ch + 0u];
            (*outPcm)[f * 2u + 1u] = raw[f * ch + 1u];
        }
        *outCh = 2u;
    } else {
        *outPcm = std::move(raw);
        *outCh  = static_cast<uint16_t>(ch);
    }
    *outRate = rate;
    return true;
}

static float QueryLiveSfxGain() {
    // Vanilla XACT3 levelsfx_* cues in audio/sfx.xsb use volByte=90 (-11.94 dB = 0.2529x linear).
    constexpr float kVanillaXactSfxBaseGain = 0.2529f;
    if (IsGameAudioMutedByFocus()) return 0.0f;
    const uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return kVanillaXactSfxBaseGain;
    int32_t vol = std::clamp(*reinterpret_cast<const int32_t*>(sm + 0x2b0), 0, 100);
    return kVanillaXactSfxBaseGain * (static_cast<float>(vol) / 100.0f);
}

static void StopCustomLevelVoice() {
    std::lock_guard<std::mutex> lock(g_voiceMutex);
    g_voiceStop.store(true, std::memory_order_release);
    if (g_voiceThread.joinable()) {
        g_voiceThread.join();
    }
    g_voicePlaying.store(false, std::memory_order_release);
}

static void VoicePlaybackWorker(std::vector<int16_t> pcm, uint32_t sampleRate, uint16_t channels) {
    struct PlayingResetGuard {
        ~PlayingResetGuard() {
            g_voicePlaying.store(false, std::memory_order_release);
        }
    } guard;

    HANDLE hEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (hEvent == nullptr) return;

    WAVEFORMATEX wfx{};
    wfx.wFormatTag      = WAVE_FORMAT_PCM;
    wfx.nChannels       = channels;
    wfx.nSamplesPerSec  = sampleRate;
    wfx.wBitsPerSample  = 16;
    wfx.nBlockAlign     = static_cast<WORD>(channels * 2u);
    wfx.nAvgBytesPerSec = sampleRate * wfx.nBlockAlign;

    HWAVEOUT hwo = nullptr;
    if (g_winmmWaveOut.openFn(&hwo, WAVE_MAPPER, &wfx, reinterpret_cast<DWORD_PTR>(hEvent), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(hEvent);
        return;
    }

    const size_t totalFrames = pcm.size() / channels;
    const size_t chunkFrames = std::clamp<size_t>(sampleRate / 20u, 256u, 8192u);
    std::vector<int16_t> buf0(chunkFrames * channels);
    std::vector<int16_t> buf1(chunkFrames * channels);

    WAVEHDR hdr[2]{};
    bool prepared[2] = {false, false};
    bool inFlight[2] = {false, false};
    std::vector<int16_t>* bufs[2] = {&buf0, &buf1};

    size_t frameCursor = 0;

    auto submitSlot = [&](int slot) -> bool {
        if (g_voiceStop.load(std::memory_order_acquire) || frameCursor >= totalFrames) {
            return false;
        }
        size_t nFrames = (std::min)(chunkFrames, totalFrames - frameCursor);
        size_t nSamples = nFrames * channels;
        const float gain = QueryLiveSfxGain();
        const int16_t* src = pcm.data() + frameCursor * channels;
        int16_t* dst = bufs[slot]->data();
        if (gain >= 0.999f) {
            std::memcpy(dst, src, nSamples * sizeof(int16_t));
        } else if (gain <= 0.001f) {
            std::memset(dst, 0, nSamples * sizeof(int16_t));
        } else {
            for (size_t i = 0; i < nSamples; ++i) {
                long s = std::lround(static_cast<float>(src[i]) * gain);
                dst[i] = static_cast<int16_t>(std::clamp<long>(s, -32768, 32767));
            }
        }
        frameCursor += nFrames;

        if (prepared[slot]) {
            g_winmmWaveOut.unprepareFn(hwo, &hdr[slot], sizeof(WAVEHDR));
            prepared[slot] = false;
        }
        std::memset(&hdr[slot], 0, sizeof(WAVEHDR));
        hdr[slot].lpData         = reinterpret_cast<LPSTR>(dst);
        hdr[slot].dwBufferLength = static_cast<DWORD>(nSamples * sizeof(int16_t));
        if (g_winmmWaveOut.prepareFn(hwo, &hdr[slot], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            return false;
        }
        prepared[slot] = true;
        if (g_winmmWaveOut.writeFn(hwo, &hdr[slot], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            g_winmmWaveOut.unprepareFn(hwo, &hdr[slot], sizeof(WAVEHDR));
            prepared[slot] = false;
            return false;
        }
        inFlight[slot] = true;
        return true;
    };

    submitSlot(0);
    submitSlot(1);

    while ((inFlight[0] || inFlight[1])) {
        if (g_voiceStop.load(std::memory_order_acquire)) {
            g_winmmWaveOut.resetFn(hwo);
            break;
        }
        for (int s = 0; s < 2; ++s) {
            if (inFlight[s] && (hdr[s].dwFlags & WHDR_DONE) != 0) {
                inFlight[s] = false;
                if (!g_voiceStop.load(std::memory_order_acquire)) {
                    submitSlot(s);
                }
            }
        }
        if (!inFlight[0] && !inFlight[1]) break;
        WaitForSingleObject(hEvent, 25);
    }

    for (int s = 0; s < 2; ++s) {
        if (prepared[s]) {
            g_winmmWaveOut.unprepareFn(hwo, &hdr[s], sizeof(WAVEHDR));
            prepared[s] = false;
        }
    }
    g_winmmWaveOut.closeFn(hwo);
    CloseHandle(hEvent);
}

static void TryPlayLooseLevelVoice(const char* cueName) {
    if (!IsSafeCueFileName(cueName) || !EnsureWinmmWaveOutLoaded()) return;

    std::wstring exeDir = GetExeDirW();
    std::vector<std::wstring> stems;
    stems.reserve(2);
    stems.push_back(exeDir + L"\\sfx\\" + Utf8ToWide(cueName));
    if (_strnicmp(cueName, "levelsfx_", 9) == 0 && cueName[9] != '\0') {
        stems.push_back(exeDir + L"\\sfx\\" + Utf8ToWide(cueName + 9));
    }

    static const wchar_t* const kExts[3] = {L".wav", L".mp3", L".flac"};
    std::vector<int16_t> pcm;
    uint32_t sampleRate = 0;
    uint16_t channels   = 0;
    bool decoded        = false;

    for (const auto& stem : stems) {
        for (int k = 0; k < 3; ++k) {
            std::wstring fullPath = stem + kExts[k];
            DWORD attrs = GetFileAttributesW(fullPath.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                continue;
            }
            if (DecodeLooseVoiceFile(fullPath, k, &pcm, &sampleRate, &channels)) {
                decoded = true;
                break;
            }
        }
        if (decoded) break;
    }

    if (!decoded || pcm.empty()) return;

    StopCustomLevelVoice();
    std::lock_guard<std::mutex> lock(g_voiceMutex);
    g_voiceStop.store(false, std::memory_order_release);
    g_voicePlaying.store(true, std::memory_order_release);
    g_voiceThread = std::thread(VoicePlaybackWorker, std::move(pcm), sampleRate, channels);
}

static SharedCuePtr* __cdecl PlayCueInstance_Impl(
    uint8_t* ap, SharedCuePtr* outPtr, const EdgeString* cueName
) {
    StopCustomLevelVoice();
    if (outPtr == nullptr) return nullptr;
    outPtr->ptr = nullptr;
    outPtr->ref = nullptr;

    if (ap != nullptr && cueName != nullptr) {
        void* soundSys = *reinterpret_cast<void**>(ap + 0xc);
        if (soundSys != nullptr) {
            void** vt = *reinterpret_cast<void***>(soundSys);
            using PlayCueFn = void(__thiscall*)(void*, SharedCuePtr*, const EdgeString*);
            reinterpret_cast<PlayCueFn>(vt[0x0c / 4])(soundSys, outPtr, cueName);
        }
        if (outPtr->ptr == nullptr && !IsGraphicsPreviewActive()) {
            TryPlayLooseLevelVoice(cueName->c_str());
        }
    }
    return outPtr;
}

static uint8_t __cdecl IsCustomLevelVoicePlaying_Impl() {
    return g_voicePlaying.load(std::memory_order_acquire) ? 1 : 0;
}

static void __cdecl StopCustomLevelVoice_Impl() {
    StopCustomLevelVoice();
}

static void __declspec(naked) hk_audioPlayCueInstance() {
    __asm {
        push DWORD PTR [esp + 8] // cueName
        push DWORD PTR [esp + 8] // outPtr
        push ecx                 // AudioPlayer*
        call PlayCueInstance_Impl
        add esp, 12
        ret 8
    }
}

static void __declspec(naked) hk_levelIsVoiceDone() {
    __asm {
        push ecx
        call IsCustomLevelVoicePlaying_Impl
        pop ecx
        test al, al
        jz lv_vanilla
        xor eax, eax
        ret
    lv_vanilla:
        mov ecx, DWORD PTR [ecx + 0x9c]
        mov eax, 0x474906
        jmp eax
    }
}

static void __declspec(naked) hk_audioPlayerShutdown() {
    __asm {
        call StopCustomLevelVoice_Impl
        mov ecx, DWORD PTR ds:[0x5f903c]
        mov eax, 0x4746f6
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

    // 5. Loose sfx/ level name voice fallback (0x474090, 0x474900, 0x4746f0)
    static const uint8_t exPlayCue[7] = {0x55, 0x8b, 0xec, 0x83, 0x79, 0x0c, 0x00};
    RegRelJmp(0x474090, exPlayCue, sizeof(exPlayCue), sizeof(exPlayCue), &hk_audioPlayCueInstance, 0x90);

    static const uint8_t exVoiceDone[6] = {0x8b, 0x89, 0x9c, 0x00, 0x00, 0x00};
    RegRelJmp(0x474900, exVoiceDone, sizeof(exVoiceDone), sizeof(exVoiceDone), &hk_levelIsVoiceDone, 0x90);

    static const uint8_t exApShut[6] = {0x8b, 0x0d, 0x3c, 0x90, 0x5f, 0x00};
    RegRelJmp(0x4746f0, exApShut, sizeof(exApShut), sizeof(exApShut), &hk_audioPlayerShutdown, 0x90);
}
