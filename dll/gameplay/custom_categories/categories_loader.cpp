#include "gameplay/custom_categories/categories_internal.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <unordered_set>
#include <utility>

namespace edgemod {

std::vector<CustomCategoryData> g_customCategories;
std::vector<int32_t>            g_vanillaLevelNos[3];
std::vector<std::string>        g_vanillaLevelCompletes[3];
std::vector<std::string>        g_vanillaFilenamesForPlaylist[3];
std::string                     g_vanillaCatComplete[3];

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

std::wstring GetCustomCatExeDirW() {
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

    std::wstring exeDir = GetCustomCatExeDirW();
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

void LoadCustomCategoriesFromDisk(uint8_t* levelList) {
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

    std::wstring exeDir = GetCustomCatExeDirW();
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

} // namespace edgemod
