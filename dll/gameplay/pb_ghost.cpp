#include "config/mod_state.h"
#include "menus/smooth/smooth_shared.h"
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <vector>

namespace {

using namespace edgemod;

constexpr uint32_t kGhostMagic     = 0x47504445u; // 'EDPG'
constexpr uint16_t kGhostVersionV1 = 1u;
constexpr uint16_t kGhostVersion   = 2u;
constexpr uint32_t kMaxGhostFrames = 72000u;      // 40 minutes at 30 Hz
constexpr float    kPiF            = 3.14159265358979323846f;
constexpr double   kPiD            = 3.14159265358979323846;

constexpr uint8_t kFrameFlagNoInterp      = 1u << 0;
constexpr uint8_t kFrameFlagEdgeTime      = 1u << 1;
constexpr uint8_t kFrameFlagHidden        = 1u << 2;
constexpr uint8_t kFrameFlagEdgeDirFlag   = 1u << 3;
constexpr uint8_t kFrameEdgeDirCodeMask   = 0x30u; // bits 4..5: 0..3 for 3D edge timer plane/side
constexpr uint8_t kFrameEdgeDirCodeShift  = 4u;

#pragma pack(push, 1)
struct PbGhostHeaderV1 {
    uint32_t magic;
    uint16_t version;
    uint16_t flags;      // bit 0: turbo
    int32_t  levelId;
    uint32_t scoreTicks;
    int32_t  prisms;
    uint32_t frameCount;
};

struct PbGhostHeaderV2 {
    uint32_t magic;
    uint16_t version;
    uint16_t flags;      // bit 0: turbo
    int32_t  levelId;
    uint32_t scoreTicks; // ws+0x110 (rank score ticks)
    int32_t  prisms;     // ws+0x11c (collected prisms)
    uint32_t frameCount;
    uint32_t levelTicks; // ws+0x10c (raw elapsed level time ticks)
    int32_t  totalPrisms;// level+0x7c
};

struct PbGhostFrameV1 {
    float    px, py, pz;
    int16_t  qx, qy, qz, qw;
    uint16_t halfQ; // worldHalf * 256
    uint8_t  flags;
    uint8_t  pad;
};

struct PbGhostFrame {
    float    px, py, pz;
    int16_t  qx, qy, qz, qw;
    uint16_t halfQ;     // worldHalf * 256
    uint8_t  flags;
    uint8_t  edgeRise;  // ws+0x80 clamped 0..255
    uint16_t edgeTicks; // ws+0x78 clamped 0..65535
};
#pragma pack(pop)

static_assert(sizeof(PbGhostHeaderV1) == 24, "PbGhostHeaderV1 must be 24 bytes");
static_assert(sizeof(PbGhostHeaderV2) == 32, "PbGhostHeaderV2 must be 32 bytes");
static_assert(sizeof(PbGhostFrameV1)  == 24, "PbGhostFrameV1 must be 24 bytes");
static_assert(sizeof(PbGhostFrame)    == 26, "PbGhostFrame must be 26 bytes");

struct PbGhostVert {
    float    x, y, z;
    D3DCOLOR diffuse;
};
constexpr DWORD kPbGhostFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE;

struct GhostReplaySlot {
    bool                      loaded = false;
    std::vector<PbGhostFrame> frames;
};

// Active level recording & playback state
std::vector<PbGhostFrame> g_recordFrames;
GhostReplaySlot           g_replaySlots[3]{}; // 0=PB, 1=Any%, 2=100%
int32_t  g_levelTickCount    = 0;
int32_t  g_replayCursor      = -1;
int32_t  g_activeLevelId     = 0;
bool     g_activeTurbo       = false;
bool     g_recordingActive   = false;
bool     g_recordedWinTick   = false;
uint8_t  g_recordEdgeDirCode = 255u;
float    g_lastRenderAlpha   = 0.0f;

constexpr int32_t kGhostFinishAnimTicks = 14; // ~0.47s smooth finish ascend & fade

struct OffscreenGhostSample {
    uint8_t mode;
    bool    isEdgeTime;
    float   center[3];
    float   finishAlpha;
};

D3DMATRIX            g_lastGhostView{};
D3DMATRIX            g_lastGhostProj{};
bool                 g_hasLastGhostVP = false;
OffscreenGhostSample g_lastOffscreenGhosts[3]{};
int                  g_lastOffscreenGhostCount = 0;

constexpr uint8_t kSlotIdxToMode[3] = {
    GHOST_MODE_PB, GHOST_MODE_ANY_PERCENT, GHOST_MODE_100_PERCENT
};
// Priority order when two enabled ghosts overlap identically: PB > 100% > Any%
constexpr int kGhostPriorityOrder[3] = {0, 2, 1};

uint8_t GetGhostSlotStyle(int slotIdx) {
    uint8_t st = 0u;
    if (slotIdx == 0) st = g_ghostPb;
    else if (slotIdx == 1) st = g_ghostAnyPct;
    else if (slotIdx == 2) st = g_ghost100Pct;
    return (st <= GHOST_STYLE_JAVA_HINT) ? st : GHOST_STYLE_OFF;
}

bool IsGhostSlotEnabled(int slotIdx) {
    return GetGhostSlotStyle(slotIdx) != GHOST_STYLE_OFF;
}

bool AnyGhostEnabled() {
    return IsGhostSlotEnabled(0) || IsGhostSlotEnabled(1) || IsGhostSlotEnabled(2);
}

// Cached player cube local mesh bounds (derived once per level from Cube+0x1fc SubMesh)
bool     g_cubeBoundsCached  = false;
float    g_cubeLocalCenter[3] = {0.0f, 0.0f, 0.0f};
float    g_cubeLocalHalf     = 0.5f;

// 24 proper cube rotation matrices SO(3)_cube (det = +1) for wrap-free 90-degree alignment
struct CubeSymTable {
    float m[24][3][3];
};

const CubeSymTable& GetCubeSymTable() {
    static CubeSymTable tbl{};
    static bool inited = false;
    if (!inited) {
        int idx = 0;
        static const int kPerms[6][3] = {
            {0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}
        };
        static const int kPermSign[6] = {1, -1, -1, 1, 1, -1};
        for (int p = 0; p < 6; ++p) {
            for (int s0 = -1; s0 <= 1; s0 += 2) {
                for (int s1 = -1; s1 <= 1; s1 += 2) {
                    for (int s2 = -1; s2 <= 1; s2 += 2) {
                        if (kPermSign[p] * s0 * s1 * s2 != 1) continue;
                        float (&mat)[3][3] = tbl.m[idx++];
                        std::memset(mat, 0, sizeof(mat));
                        mat[0][kPerms[p][0]] = static_cast<float>(s0);
                        mat[1][kPerms[p][1]] = static_cast<float>(s1);
                        mat[2][kPerms[p][2]] = static_cast<float>(s2);
                    }
                }
            }
        }
        inited = true;
    }
    return tbl;
}

double GetPbGhostClockSec() {
    static LARGE_INTEGER s_freq{};
    static LARGE_INTEGER s_t0{};
    if (s_freq.QuadPart == 0) {
        QueryPerformanceFrequency(&s_freq);
        QueryPerformanceCounter(&s_t0);
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (s_freq.QuadPart <= 0) return 0.0;
    return static_cast<double>(now.QuadPart - s_t0.QuadPart) / static_cast<double>(s_freq.QuadPart);
}

inline void TransformPoint(const D3DMATRIX& m, float x, float y, float z, float out[3]) {
    out[0] = x * m._11 + y * m._21 + z * m._31 + m._41;
    out[1] = x * m._12 + y * m._22 + z * m._32 + m._42;
    out[2] = x * m._13 + y * m._23 + z * m._33 + m._43;
}

inline void TransformRot3(const float r[3][3], float x, float y, float z, float out[3]) {
    out[0] = x * r[0][0] + y * r[1][0] + z * r[2][0];
    out[1] = x * r[0][1] + y * r[1][1] + z * r[2][1];
    out[2] = x * r[0][2] + y * r[1][2] + z * r[2][2];
}

// Convert orthonormal row-vector rotation matrix R (det = +1) to unit quaternion (x, y, z, w)
// Matching TransformRot3(R, v) == v * R.
void Rot3ToQuat(const float r[3][3], float q[4]) {
    // Transpose into standard column-vector convention M = R^T for Shepperd's method
    float m00 = r[0][0], m01 = r[1][0], m02 = r[2][0];
    float m10 = r[0][1], m11 = r[1][1], m12 = r[2][1];
    float m20 = r[0][2], m21 = r[1][2], m22 = r[2][2];

    float tr = m00 + m11 + m22;
    if (tr > 0.0f) {
        float s = std::sqrt(tr + 1.0f) * 2.0f;
        q[3] = 0.25f * s;
        q[0] = (m21 - m12) / s;
        q[1] = (m02 - m20) / s;
        q[2] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q[3] = (m21 - m12) / s;
        q[0] = 0.25f * s;
        q[1] = (m01 + m10) / s;
        q[2] = (m02 + m20) / s;
    } else if (m11 > m22) {
        float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q[3] = (m02 - m20) / s;
        q[0] = (m01 + m10) / s;
        q[1] = 0.25f * s;
        q[2] = (m12 + m21) / s;
    } else {
        float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q[3] = (m10 - m01) / s;
        q[0] = (m02 + m20) / s;
        q[1] = (m12 + m21) / s;
        q[2] = 0.25f * s;
    }

    float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (len > 1e-6f) {
        float inv = 1.0f / len;
        q[0] *= inv;
        q[1] *= inv;
        q[2] *= inv;
        q[3] *= inv;
    } else {
        q[0] = q[1] = q[2] = 0.0f;
        q[3] = 1.0f;
    }
}

void QuatToRot3(const float q[4], float r[3][3]) {
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float xx = x * x, yy = y * y, zz = z * z;
    float xy = x * y, xz = x * z, yz = y * z;
    float wx = w * x, wy = w * y, wz = w * z;

    // Row-vector convention (transpose of standard column-vector matrix)
    r[0][0] = 1.0f - 2.0f * (yy + zz);
    r[1][0] = 2.0f * (xy - wz);
    r[2][0] = 2.0f * (xz + wy);

    r[0][1] = 2.0f * (xy + wz);
    r[1][1] = 1.0f - 2.0f * (xx + zz);
    r[2][1] = 2.0f * (yz - wx);

    r[0][2] = 2.0f * (xz - wy);
    r[1][2] = 2.0f * (yz + wx);
    r[2][2] = 1.0f - 2.0f * (xx + yy);
}

void QuatSlerp(const float q0[4], const float q1[4], float t, float out[4]) {
    float a[4] = {q0[0], q0[1], q0[2], q0[3]};
    float b[4] = {q1[0], q1[1], q1[2], q1[3]};
    float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (dot < 0.0f) {
        dot = -dot;
        b[0] = -b[0];
        b[1] = -b[1];
        b[2] = -b[2];
        b[3] = -b[3];
    }
    float w0 = 1.0f - t;
    float w1 = t;
    if (dot < 0.9995f) {
        float theta = std::acos(std::clamp(dot, -1.0f, 1.0f));
        float sinT = std::sin(theta);
        if (sinT > 1e-5f) {
            w0 = std::sin((1.0f - t) * theta) / sinT;
            w1 = std::sin(t * theta) / sinT;
        }
    }
    out[0] = a[0] * w0 + b[0] * w1;
    out[1] = a[1] * w0 + b[1] * w1;
    out[2] = a[2] * w0 + b[2] * w1;
    out[3] = a[3] * w0 + b[3] * w1;
    float len = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    if (len > 1e-6f) {
        float inv = 1.0f / len;
        out[0] *= inv;
        out[1] *= inv;
        out[2] *= inv;
        out[3] *= inv;
    } else {
        out[0] = out[1] = out[2] = 0.0f;
        out[3] = 1.0f;
    }
}

inline int16_t PackQuatComp(float v) {
    float c = std::clamp(v, -1.0f, 1.0f);
    int iv = static_cast<int>(std::lround(c * 32767.0f));
    return static_cast<int16_t>(std::clamp(iv, -32767, 32767));
}

inline void UnpackQuat(const PbGhostFrame& f, float out[4]) {
    constexpr float kInv = 1.0f / 32767.0f;
    out[0] = static_cast<float>(f.qx) * kInv;
    out[1] = static_cast<float>(f.qy) * kInv;
    out[2] = static_cast<float>(f.qz) * kInv;
    out[3] = static_cast<float>(f.qw) * kInv;
    float len = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    if (len > 1e-6f) {
        float inv = 1.0f / len;
        out[0] *= inv;
        out[1] *= inv;
        out[2] *= inv;
        out[3] *= inv;
    } else {
        out[0] = out[1] = out[2] = 0.0f;
        out[3] = 1.0f;
    }
}

bool TryFindSubMeshBounds(const uint8_t* node, int depth, int* visitBudget, float outCenter[3], float* outHalf) {
    if (node == nullptr || depth > 12 || *visitBudget <= 0) return false;
    --(*visitBudget);

    // SceneNode: [+0x1d0..+0x1d4] SubMesh vector (stride 0xa8), [+0xec] child, [+0xf4] sibling
    const uint8_t* smBegin = *reinterpret_cast<const uint8_t* const*>(node + 0x1d0);
    const uint8_t* smEnd   = *reinterpret_cast<const uint8_t* const*>(node + 0x1d4);
    if (smBegin != nullptr && smEnd > smBegin) {
        size_t bytes = static_cast<size_t>(smEnd - smBegin);
        size_t count = bytes / 0xa8u;
        if (count > 0 && count <= 16u && (bytes % 0xa8u) == 0u) {
            bool any = false;
            float minX = 1e30f, maxX = -1e30f;
            float minY = 1e30f, maxY = -1e30f;
            float minZ = 1e30f, maxZ = -1e30f;
            for (size_t i = 0; i < count; ++i) {
                const uint8_t* sm = smBegin + i * 0xa8u;
                const float* pBeg = *reinterpret_cast<const float* const*>(sm + 0x10);
                const float* pEnd = *reinterpret_cast<const float* const*>(sm + 0x14);
                if (pBeg == nullptr || pEnd <= pBeg) continue;
                size_t nv = static_cast<size_t>(pEnd - pBeg) / 3u;
                if (nv < 8u || nv > 10000u) continue;
                for (size_t v = 0; v < nv; ++v) {
                    float vx = pBeg[v * 3u + 0u];
                    float vy = pBeg[v * 3u + 1u];
                    float vz = pBeg[v * 3u + 2u];
                    if (vx < minX) minX = vx;
                    if (vx > maxX) maxX = vx;
                    if (vy < minY) minY = vy;
                    if (vy > maxY) maxY = vy;
                    if (vz < minZ) minZ = vz;
                    if (vz > maxZ) maxZ = vz;
                }
                any = true;
            }
            if (any) {
                float hx = 0.5f * (maxX - minX);
                float hy = 0.5f * (maxY - minY);
                float hz = 0.5f * (maxZ - minZ);
                float h = (hx + hy + hz) / 3.0f;
                if (std::isfinite(h) && h > 0.01f && h < 100.0f) {
                    outCenter[0] = 0.5f * (minX + maxX);
                    outCenter[1] = 0.5f * (minY + maxY);
                    outCenter[2] = 0.5f * (minZ + maxZ);
                    *outHalf = h;
                    return true;
                }
            }
        }
    }

    const uint8_t* child = *reinterpret_cast<const uint8_t* const*>(node + 0xec);
    if (TryFindSubMeshBounds(child, depth + 1, visitBudget, outCenter, outHalf)) return true;
    const uint8_t* sib = *reinterpret_cast<const uint8_t* const*>(node + 0xf4);
    if (TryFindSubMeshBounds(sib, depth + 1, visitBudget, outCenter, outHalf)) return true;
    return false;
}

void EnsureCubeLocalBounds(const uint8_t* cube) {
    if (g_cubeBoundsCached || cube == nullptr) return;
    g_cubeLocalCenter[0] = 0.0f;
    g_cubeLocalCenter[1] = 0.0f;
    g_cubeLocalCenter[2] = 0.0f;
    g_cubeLocalHalf = 0.5f;

    const uint8_t* model = *reinterpret_cast<const uint8_t* const*>(cube + 0x1fc);
    if (model == nullptr) model = *reinterpret_cast<const uint8_t* const*>(cube + 0x1f4);
    if (model != nullptr) {
        const uint8_t* root = *reinterpret_cast<const uint8_t* const*>(model);
        int budget = 32;
        float c[3]{};
        float h = 15.0f;
        if (TryFindSubMeshBounds(root, 0, &budget, c, &h)) {
            g_cubeLocalCenter[0] = c[0];
            g_cubeLocalCenter[1] = c[1];
            g_cubeLocalCenter[2] = c[2];
            g_cubeLocalHalf = h;
        }
    }
    g_cubeBoundsCached = true;
}

bool ExtractModelWorldMatrix(const uint8_t* model, D3DMATRIX* outMat) {
    if (model == nullptr || outMat == nullptr) return false;
    const uint8_t* node = *reinterpret_cast<const uint8_t* const*>(model);
    if (node != nullptr) {
        uint32_t idx = *reinterpret_cast<const uint32_t*>(node + 0x19c);
        const auto* begin = *reinterpret_cast<const D3DMATRIX* const*>(model + 0x94);
        const auto* end   = *reinterpret_cast<const D3DMATRIX* const*>(model + 0x98);
        if (begin != nullptr && end > begin && idx < static_cast<uint32_t>(end - begin)) {
            *outMat = begin[idx];
            return true;
        }
    }
    *outMat = *reinterpret_cast<const D3DMATRIX*>(model);
    return true;
}

int32_t ResolveCurrentLevelId() {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return 0;
    int32_t levelType = *reinterpret_cast<const int32_t*>(sm + 0x1e0);
    int32_t levelIdx  = *reinterpret_cast<const int32_t*>(sm + 0x1c0);
    if (levelIdx < 0 || levelType < 0) return 0;
    void* levelList = sm + 0x24c;
    using HasLevelFn     = uint8_t(__thiscall*)(void*, int32_t, int32_t);
    using GetLevelInfoFn = uint8_t*(__thiscall*)(void*, int32_t, int32_t);
    if (!reinterpret_cast<HasLevelFn>(0x4a45d0)(levelList, levelType, levelIdx)) return 0;
    uint8_t* info = reinterpret_cast<GetLevelInfoFn>(0x4a4620)(levelList, levelType, levelIdx);
    if (info == nullptr) return 0;
    return *reinterpret_cast<const int32_t*>(info + 0x3c);
}

const wchar_t* GhostModeSubdirW(uint8_t ghostMode) {
    switch (ghostMode) {
    case GHOST_MODE_PB:          return L"pb";
    case GHOST_MODE_ANY_PERCENT: return L"any";
    case GHOST_MODE_100_PERCENT: return L"100";
    default:                     return nullptr;
    }
}

bool GetGhostModeRootDirPathW(bool turbo, wchar_t* outDir, size_t cap, bool createDirs) {
    if (outDir == nullptr || cap == 0) return false;
    outDir[0] = L'\0';
    const wchar_t* modeSub = turbo ? L"turbo" : L"normal";

    wchar_t base[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        while (n > 0 && (base[n - 1] == L'\\' || base[n - 1] == L'/')) {
            base[--n] = L'\0';
        }
        wchar_t d1[MAX_PATH]{}, d2[MAX_PATH]{}, d3[MAX_PATH]{};
        int r1 = std::swprintf(d1, MAX_PATH, L"%ls\\Two Tribes", base);
        int r2 = std::swprintf(d2, MAX_PATH, L"%ls\\Two Tribes\\EDGE", base);
        int r3 = std::swprintf(d3, MAX_PATH, L"%ls\\Two Tribes\\EDGE\\ghosts", base);
        int r4 = std::swprintf(outDir, cap, L"%ls\\Two Tribes\\EDGE\\ghosts\\%ls", base, modeSub);
        if (r1 > 0 && r2 > 0 && r3 > 0 && r4 > 0 && static_cast<size_t>(r4) < cap) {
            if (createDirs) {
                CreateDirectoryW(d1, nullptr);
                CreateDirectoryW(d2, nullptr);
                CreateDirectoryW(d3, nullptr);
                CreateDirectoryW(outDir, nullptr);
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
            wchar_t d3[MAX_PATH]{};
            int r3 = std::swprintf(d3, MAX_PATH, L"%ls\\ghosts", base);
            int r4 = std::swprintf(outDir, cap, L"%ls\\ghosts\\%ls", base, modeSub);
            if (r3 > 0 && r4 > 0 && static_cast<size_t>(r4) < cap) {
                if (createDirs) {
                    CreateDirectoryW(d3, nullptr);
                    CreateDirectoryW(outDir, nullptr);
                }
                return true;
            }
        }
    }
    outDir[0] = L'\0';
    return false;
}

bool GetGhostCategoryDirPathW(bool turbo, uint8_t ghostMode, wchar_t* outDir, size_t cap, bool createDirs) {
    const wchar_t* catSub = GhostModeSubdirW(ghostMode);
    if (catSub == nullptr) return false;
    wchar_t rootDir[MAX_PATH]{};
    if (!GetGhostModeRootDirPathW(turbo, rootDir, MAX_PATH, createDirs)) return false;
    int r = std::swprintf(outDir, cap, L"%ls\\%ls", rootDir, catSub);
    if (r <= 0 || static_cast<size_t>(r) >= cap) {
        outDir[0] = L'\0';
        return false;
    }
    if (createDirs) {
        CreateDirectoryW(outDir, nullptr);
    }
    return true;
}

bool GetGhostFilePathW(int32_t levelId, bool turbo, uint8_t ghostMode, wchar_t* outPath, size_t cap, bool createDirs) {
    wchar_t dir[MAX_PATH]{};
    if (!GetGhostCategoryDirPathW(turbo, ghostMode, dir, MAX_PATH, createDirs)) return false;
    int r = std::swprintf(outPath, cap, L"%ls\\ghost_%d.edgeghost", dir, levelId);
    return (r > 0 && static_cast<size_t>(r) < cap);
}

bool GetLegacyPbGhostFilePathW(int32_t levelId, bool turbo, wchar_t* outPath, size_t cap) {
    wchar_t dir[MAX_PATH]{};
    if (!GetGhostModeRootDirPathW(turbo, dir, MAX_PATH, false)) return false;
    int r = std::swprintf(outPath, cap, L"%ls\\ghost_%d.edgeghost", dir, levelId);
    return (r > 0 && static_cast<size_t>(r) < cap);
}

void NormalizeEdgeDirCodes(std::vector<PbGhostFrame>& frames, bool isV1) {
    const size_t n = frames.size();
    size_t i = 0;
    while (i < n) {
        if ((frames[i].flags & kFrameFlagEdgeTime) == 0u) {
            ++i;
            continue;
        }
        size_t j = i;
        while (j + 1u < n &&
               (frames[j + 1u].flags & kFrameFlagEdgeTime) != 0u &&
               (frames[j + 1u].flags & kFrameFlagNoInterp) == 0u) {
            ++j;
        }

        // Measure which horizontal world axis (X vs Z) has a cube basis vector locked to it:
        // rotating around world X => climbing along Z (dirCode 2 or 3);
        // rotating around world Z => climbing along X (dirCode 0 or 1).
        float errX = 0.0f;
        float errZ = 0.0f;
        for (size_t k = i; k <= j; ++k) {
            float q[4]{};
            UnpackQuat(frames[k], q);
            float R[3][3]{};
            QuatToRot3(q, R);
            float mx = (std::max)((std::max)(std::fabs(R[0][0]), std::fabs(R[0][1])), std::fabs(R[0][2]));
            float mz = (std::max)((std::max)(std::fabs(R[2][0]), std::fabs(R[2][1])), std::fabs(R[2][2]));
            errX += (1.0f - mx);
            errZ += (1.0f - mz);
        }

        size_t s0 = (i > 0u && (frames[i].flags & kFrameFlagNoInterp) == 0u) ? (i - 1u) : i;
        float dx = frames[j].px - frames[s0].px;
        float dz = frames[j].pz - frames[s0].pz;

        bool strongQuatAxis = (std::fabs(errX - errZ) > 0.15f);
        bool wantZAxis = false;
        if (errX + 0.05f < errZ) {
            wantZAxis = true;
        } else if (errZ + 0.05f < errX) {
            wantZAxis = false;
        } else {
            wantZAxis = (std::fabs(dz) > std::fabs(dx));
        }

        uint8_t inferredDc = wantZAxis ? ((dz < 0.0f) ? 2u : 3u) : ((dx < 0.0f) ? 0u : 1u);
        bool inferredDf = wantZAxis ? (dz > 0.0f) : (dx < 0.0f);

        for (size_t k = i; k <= j; ++k) {
            uint8_t curDc = static_cast<uint8_t>((frames[k].flags & kFrameEdgeDirCodeMask) >> kFrameEdgeDirCodeShift);
            bool curIsZAxis = (curDc == 2u || curDc == 3u);
            if (isV1 || (strongQuatAxis && curIsZAxis != wantZAxis)) {
                frames[k].flags = static_cast<uint8_t>(
                    (frames[k].flags & ~(kFrameEdgeDirCodeMask | kFrameFlagEdgeDirFlag)) |
                    ((inferredDc & 3u) << kFrameEdgeDirCodeShift) |
                    (inferredDf ? kFrameFlagEdgeDirFlag : 0u)
                );
            }
        }
        i = j + 1u;
    }
}

bool LoadGhostTrackFromPathW(const wchar_t* path, std::vector<PbGhostFrame>& outFrames) {
    outFrames.clear();
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fsz{};
    bool ok = false;
    if (GetFileSizeEx(h, &fsz) && fsz.QuadPart >= static_cast<LONGLONG>(sizeof(PbGhostHeaderV1))) {
        PbGhostHeaderV1 hdr1{};
        DWORD got = 0;
        if (ReadFile(h, &hdr1, sizeof(hdr1), &got, nullptr) && got == sizeof(hdr1) &&
            hdr1.magic == kGhostMagic &&
            hdr1.frameCount >= 2u && hdr1.frameCount <= kMaxGhostFrames) {
            if (hdr1.version == kGhostVersion &&
                fsz.QuadPart >= static_cast<LONGLONG>(sizeof(PbGhostHeaderV2))) {
                uint32_t extra[2]{};
                DWORD gotExtra = 0;
                LONGLONG expectedBytes = static_cast<LONGLONG>(sizeof(PbGhostHeaderV2)) +
                    static_cast<LONGLONG>(hdr1.frameCount) * static_cast<LONGLONG>(sizeof(PbGhostFrame));
                if (fsz.QuadPart == expectedBytes &&
                    ReadFile(h, extra, sizeof(extra), &gotExtra, nullptr) && gotExtra == sizeof(extra)) {
                    outFrames.resize(hdr1.frameCount);
                    DWORD payloadBytes = hdr1.frameCount * static_cast<DWORD>(sizeof(PbGhostFrame));
                    DWORD readPayload = 0;
                    if (ReadFile(h, outFrames.data(), payloadBytes, &readPayload, nullptr) &&
                        readPayload == payloadBytes) {
                        NormalizeEdgeDirCodes(outFrames, false);
                        ok = true;
                    } else {
                        outFrames.clear();
                    }
                }
            } else if (hdr1.version == kGhostVersionV1) {
                LONGLONG expectedBytes = static_cast<LONGLONG>(sizeof(PbGhostHeaderV1)) +
                    static_cast<LONGLONG>(hdr1.frameCount) * static_cast<LONGLONG>(sizeof(PbGhostFrameV1));
                if (fsz.QuadPart == expectedBytes) {
                    std::vector<PbGhostFrameV1> v1(hdr1.frameCount);
                    DWORD payloadBytes = hdr1.frameCount * static_cast<DWORD>(sizeof(PbGhostFrameV1));
                    DWORD readPayload = 0;
                    if (ReadFile(h, v1.data(), payloadBytes, &readPayload, nullptr) &&
                        readPayload == payloadBytes) {
                        outFrames.resize(hdr1.frameCount);
                        uint16_t synthEdgeTicks = 0u;
                        for (size_t i = 0; i < v1.size(); ++i) {
                            const PbGhostFrameV1& s = v1[i];
                            PbGhostFrame& d = outFrames[i];
                            d.px    = s.px;
                            d.py    = s.py;
                            d.pz    = s.pz;
                            d.qx    = s.qx;
                            d.qy    = s.qy;
                            d.qz    = s.qz;
                            d.qw    = s.qw;
                            d.halfQ = (s.halfQ > 4096u) ? static_cast<uint16_t>(15u * 256u) : s.halfQ;
                            d.flags = s.flags & (kFrameFlagNoInterp | kFrameFlagEdgeTime | kFrameFlagHidden);
                            if ((d.flags & kFrameFlagEdgeTime) != 0u) {
                                if (synthEdgeTicks < 65535u) ++synthEdgeTicks;
                                d.edgeTicks = synthEdgeTicks;
                                d.edgeRise  = static_cast<uint8_t>((std::min<uint16_t>)(synthEdgeTicks, 30u));
                            } else {
                                synthEdgeTicks = 0u;
                                d.edgeTicks = 0u;
                                d.edgeRise  = 0u;
                            }
                        }
                        NormalizeEdgeDirCodes(outFrames, true);
                        ok = true;
                    }
                }
            }
        }
    }
    CloseHandle(h);
    return ok;
}

bool LoadGhostTrackFile(int32_t levelId, bool turbo, uint8_t ghostMode, std::vector<PbGhostFrame>& outFrames) {
    outFrames.clear();
    if (levelId == 0 || ghostMode == GHOST_MODE_OFF) return false;

    wchar_t path[MAX_PATH]{};
    if (GetGhostFilePathW(levelId, turbo, ghostMode, path, MAX_PATH, false)) {
        if (LoadGhostTrackFromPathW(path, outFrames)) return true;
    }
    // Backwards compatibility: check legacy root ghosts\<normal|turbo>\ghost_<id>.edgeghost for PB
    if (ghostMode == GHOST_MODE_PB && GetLegacyPbGhostFilePathW(levelId, turbo, path, MAX_PATH)) {
        if (LoadGhostTrackFromPathW(path, outFrames)) return true;
    }
    return false;
}

bool ReadGhostBestLevelTicks(int32_t levelId, bool turbo, uint8_t ghostMode, uint32_t* outLevelTicks) {
    if (outLevelTicks != nullptr) *outLevelTicks = 0u;
    if (levelId == 0 || ghostMode == GHOST_MODE_OFF) return false;
    wchar_t path[MAX_PATH]{};
    if (!GetGhostFilePathW(levelId, turbo, ghostMode, path, MAX_PATH, false)) return false;

    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    PbGhostHeaderV2 hdr{};
    DWORD got = 0;
    bool ok = ReadFile(h, &hdr, sizeof(hdr), &got, nullptr) &&
              got == sizeof(hdr) &&
              hdr.magic == kGhostMagic &&
              hdr.version == kGhostVersion &&
              hdr.frameCount >= 2u && hdr.frameCount <= kMaxGhostFrames &&
              hdr.levelTicks > 0u;
    CloseHandle(h);
    if (ok && outLevelTicks != nullptr) {
        *outLevelTicks = hdr.levelTicks;
    }
    return ok;
}

bool ReadGhostBestScoreTicksFromPathW(const wchar_t* path, uint32_t* outScoreTicks) {
    if (path == nullptr || path[0] == L'\0') return false;
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    PbGhostHeaderV1 hdr{};
    DWORD got = 0;
    bool ok = ReadFile(h, &hdr, sizeof(hdr), &got, nullptr) &&
              got == sizeof(hdr) &&
              hdr.magic == kGhostMagic &&
              (hdr.version == kGhostVersionV1 || hdr.version == kGhostVersion) &&
              hdr.frameCount >= 2u && hdr.frameCount <= kMaxGhostFrames;
    CloseHandle(h);
    if (ok && outScoreTicks != nullptr) {
        *outScoreTicks = hdr.scoreTicks;
    }
    return ok;
}

bool ReadGhostBestScoreTicks(int32_t levelId, bool turbo, uint8_t ghostMode, uint32_t* outScoreTicks) {
    if (outScoreTicks != nullptr) *outScoreTicks = 0u;
    if (levelId == 0 || ghostMode == GHOST_MODE_OFF) return false;
    wchar_t path[MAX_PATH]{};
    if (GetGhostFilePathW(levelId, turbo, ghostMode, path, MAX_PATH, false)) {
        if (ReadGhostBestScoreTicksFromPathW(path, outScoreTicks)) return true;
    }
    if (ghostMode == GHOST_MODE_PB && GetLegacyPbGhostFilePathW(levelId, turbo, path, MAX_PATH)) {
        if (ReadGhostBestScoreTicksFromPathW(path, outScoreTicks)) return true;
    }
    return false;
}

bool SaveGhostTrackFile(
    int32_t levelId, bool turbo, uint8_t ghostMode,
    uint32_t scoreTicks, uint32_t levelTicks, int32_t prisms, int32_t totalPrisms,
    const std::vector<PbGhostFrame>& frames
) {
    if (levelId == 0 || ghostMode == GHOST_MODE_OFF || frames.size() < 3u || frames.size() > kMaxGhostFrames) return false;
    wchar_t path[MAX_PATH]{};
    if (!GetGhostFilePathW(levelId, turbo, ghostMode, path, MAX_PATH, true)) return false;

    wchar_t tmpPath[MAX_PATH]{};
    int rt = std::swprintf(tmpPath, MAX_PATH, L"%ls.tmp", path);
    if (rt <= 0 || static_cast<size_t>(rt) >= MAX_PATH) return false;

    HANDLE h = CreateFileW(tmpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    PbGhostHeaderV2 hdr{};
    hdr.magic       = kGhostMagic;
    hdr.version     = kGhostVersion;
    hdr.flags       = turbo ? 1u : 0u;
    hdr.levelId     = levelId;
    hdr.scoreTicks  = scoreTicks;
    hdr.prisms      = prisms;
    hdr.frameCount  = static_cast<uint32_t>(frames.size());
    hdr.levelTicks  = levelTicks;
    hdr.totalPrisms = totalPrisms;

    DWORD written = 0;
    DWORD payloadBytes = hdr.frameCount * static_cast<DWORD>(sizeof(PbGhostFrame));
    bool ok = WriteFile(h, &hdr, sizeof(hdr), &written, nullptr) && written == sizeof(hdr);
    if (ok) {
        DWORD w2 = 0;
        ok = WriteFile(h, frames.data(), payloadBytes, &w2, nullptr) && w2 == payloadBytes;
    }
    CloseHandle(h);

    if (!ok) {
        DeleteFileW(tmpPath);
        return false;
    }
    if (!MoveFileExW(tmpPath, path, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmpPath);
        return false;
    }
    return true;
}

uint8_t ResolveRecordEdgeDirCode(const uint8_t* ws, const uint8_t* cube, uint8_t prevDir) {
    int32_t axis = *reinterpret_cast<const int32_t*>(cube + 0x18c);
    int32_t dir  = *reinterpret_cast<const int32_t*>(cube + 0x190);
    if (axis != 1 && axis != 2) {
        axis = *reinterpret_cast<const int32_t*>(cube + 0x184);
        dir  = *reinterpret_cast<const int32_t*>(cube + 0x188);
    }
    if (axis == 2) return (dir < 0) ? 0u : 1u;
    if (axis == 1) return (dir > 0) ? 2u : 3u;
    if (prevDir <= 3u) return prevDir;
    int32_t dirFlag = *reinterpret_cast<const int32_t*>(ws + 0x70);
    return (dirFlag == 0) ? 2u : 0u;
}

void GetGhostModeRgb(uint8_t ghostMode, bool isEdgeTime, float* outR, float* outG, float* outB) {
    double s = 0.5 + 0.5 * std::sin(GetPbGhostClockSec() * 2.0 * kPiD * 1.15);
    if (isEdgeTime) {
        s = 0.75 + 0.25 * s;
    }
    float t = static_cast<float>(s);
    float r = 255.0f, g = 215.0f, b = 0.0f;
    switch (ghostMode) {
    case GHOST_MODE_ANY_PERCENT:
        // Electric cyan (#38D9FF <-> #B4F2FF)
        r = 56.0f  + (180.0f - 56.0f)  * t;
        g = 217.0f + (242.0f - 217.0f) * t;
        b = 255.0f;
        break;
    case GHOST_MODE_100_PERCENT:
        // Prismatic magenta-violet (#EA6BFF <-> #FFC2FF)
        r = 234.0f + (255.0f - 234.0f) * t;
        g = 107.0f + (194.0f - 107.0f) * t;
        b = 255.0f;
        break;
    case GHOST_MODE_PB:
    default:
        // PB Golden-Yellow matching HUD Timer's kRankPB (#FFD700 <-> #FFF2A8)
        r = 255.0f;
        g = 215.0f + (242.0f - 215.0f) * t;
        b = 168.0f * t;
        break;
    }
    if (outR) *outR = r;
    if (outG) *outG = g;
    if (outB) *outB = b;
}

bool ComputeInterpolatedGhostPose(
    const std::vector<PbGhostFrame>& frames,
    float alpha, float outCenter[3], float* outHalf, float outRot[3][3],
    float* outFinishAlpha = nullptr
) {
    if (outFinishAlpha != nullptr) *outFinishAlpha = 1.0f;
    if (frames.empty() || g_replayCursor < 0) return false;

    const int32_t nFrames = static_cast<int32_t>(frames.size());
    if (g_replayCursor >= nFrames) {
        // Smooth post-finish ascend & fade instead of abruptly vanishing on the final tick
        int32_t overTicks = g_replayCursor - (nFrames - 1);
        if (overTicks > kGhostFinishAnimTicks) return false;
        float ft = std::clamp(
            (static_cast<float>(overTicks - 1) + alpha) / static_cast<float>(kGhostFinishAnimTicks),
            0.0f, 1.0f
        );
        float smoothFade = 1.0f - (ft * ft * (3.0f - 2.0f * ft));
        if (smoothFade <= 0.004f) return false;

        int32_t refIdx = nFrames - 1;
        for (int back = 0; back < 8 && refIdx > 0; ++back) {
            if ((frames[static_cast<size_t>(refIdx)].flags & kFrameFlagHidden) == 0u) break;
            --refIdx;
        }
        const PbGhostFrame& lastFr = frames[static_cast<size_t>(refIdx)];
        if ((lastFr.flags & kFrameFlagHidden) != 0u) return false;

        float half = static_cast<float>(lastFr.halfQ) / 256.0f;
        if (half < 0.5f) return false;
        float easeLift = 1.0f - (1.0f - ft) * (1.0f - ft);
        if (outCenter != nullptr) {
            outCenter[0] = lastFr.px;
            outCenter[1] = lastFr.py + 28.0f * easeLift;
            outCenter[2] = lastFr.pz;
        }
        if (outHalf != nullptr) {
            *outHalf = half * (1.0f - 0.18f * ft);
        }
        if (outRot != nullptr) {
            float qLast[4]{};
            UnpackQuat(lastFr, qLast);
            QuatToRot3(qLast, outRot);
        }
        if (outFinishAlpha != nullptr) *outFinishAlpha = smoothFade;
        return true;
    }

    const PbGhostFrame& curr = frames[static_cast<size_t>(g_replayCursor)];
    if ((curr.flags & kFrameFlagHidden) != 0u) return false;

    float center[3] = {curr.px, curr.py, curr.pz};
    float half = static_cast<float>(curr.halfQ) / 256.0f;
    float qCurr[4]{};
    UnpackQuat(curr, qCurr);
    float rotInterp[3][3]{};
    QuatToRot3(qCurr, rotInterp);

    if (g_replayCursor > 0 && (curr.flags & kFrameFlagNoInterp) == 0u) {
        const PbGhostFrame& prev = frames[static_cast<size_t>(g_replayCursor - 1)];
        float dx = curr.px - prev.px;
        float dy = curr.py - prev.py;
        float dz = curr.pz - prev.pz;
        float distSq = dx * dx + dy * dy + dz * dz;
        if ((prev.flags & kFrameFlagHidden) == 0u && distSq <= 90.0f * 90.0f) {
            center[0] = prev.px + dx * alpha;
            center[1] = prev.py + dy * alpha;
            center[2] = prev.pz + dz * alpha;
            float prevHalf = static_cast<float>(prev.halfQ) / 256.0f;
            half = prevHalf + (half - prevHalf) * alpha;

            if (outRot != nullptr) {
                float qPrev[4]{};
                UnpackQuat(prev, qPrev);
                float rPrev[3][3]{}, rCurr[3][3]{};
                QuatToRot3(qPrev, rPrev);
                QuatToRot3(qCurr, rCurr);

                const CubeSymTable& tbl = GetCubeSymTable();
                int bestIdx = 0;
                float bestTrace = -1e9f;
                for (int k = 0; k < 24; ++k) {
                    const auto& S = tbl.m[k];
                    float tr = 0.0f;
                    for (int i = 0; i < 3; ++i) {
                        for (int j = 0; j < 3; ++j) {
                            float sr = S[i][0] * rPrev[0][j] + S[i][1] * rPrev[1][j] + S[i][2] * rPrev[2][j];
                            tr += rCurr[i][j] * sr;
                        }
                    }
                    if (tr > bestTrace) {
                        bestTrace = tr;
                        bestIdx = k;
                    }
                }

                float rPrevAligned[3][3]{};
                const auto& bestS = tbl.m[bestIdx];
                for (int i = 0; i < 3; ++i) {
                    for (int j = 0; j < 3; ++j) {
                        rPrevAligned[i][j] =
                            bestS[i][0] * rPrev[0][j] +
                            bestS[i][1] * rPrev[1][j] +
                            bestS[i][2] * rPrev[2][j];
                    }
                }
                float qPrevAligned[4]{};
                Rot3ToQuat(rPrevAligned, qPrevAligned);

                float qOut[4]{};
                QuatSlerp(qPrevAligned, qCurr, alpha, qOut);
                QuatToRot3(qOut, rotInterp);
            }
        }
    }

    if (half < 0.5f) return false;
    if (outCenter != nullptr) {
        outCenter[0] = center[0];
        outCenter[1] = center[1];
        outCenter[2] = center[2];
    }
    if (outHalf != nullptr) *outHalf = half;
    if (outRot != nullptr) std::memcpy(outRot, rotInterp, sizeof(rotInterp));
    return true;
}

void DeleteEdgeGhostsInDirW(const wchar_t* dir) {
    if (dir == nullptr || dir[0] == L'\0') return;
    wchar_t pattern[MAX_PATH]{};
    int r = std::swprintf(pattern, MAX_PATH, L"%ls\\*.edgeghost", dir);
    if (r <= 0 || static_cast<size_t>(r) >= MAX_PATH) return;

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
        wchar_t fpath[MAX_PATH]{};
        int rf = std::swprintf(fpath, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
        if (rf > 0 && static_cast<size_t>(rf) < MAX_PATH) {
            DeleteFileW(fpath);
        }
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
}

struct SavedPbGhostD3DState {
    D3DMATRIX savedWorld{};
    DWORD rsLighting   = 0;
    DWORD rsCull       = 0;
    DWORD rsZEnable    = 0;
    DWORD rsZWrite     = 0;
    DWORD rsAlphaBlend = 0;
    DWORD rsSrcBlend   = 0;
    DWORD rsDstBlend   = 0;
    DWORD rsAlphaTest  = 0;
    DWORD rsFog        = 0;
    DWORD rsSpecular   = 0;
    DWORD rsColorVert  = 0;
    DWORD rsDiffuseSrc = 0;
    DWORD rsShadeMode  = 0;
    DWORD rsDepthBias  = 0;
    DWORD tss0ColorOp  = 0;
    DWORD tss0ColorArg = 0;
    DWORD tss0AlphaOp  = 0;
    DWORD tss0AlphaArg = 0;
    DWORD tss1ColorOp  = 0;
    DWORD tss1AlphaOp  = 0;
    DWORD savedFvf     = 0;
    IDirect3DVertexDeclaration9* savedDecl = nullptr;
    IDirect3DBaseTexture9*       savedTex0 = nullptr;
    IDirect3DPixelShader9*       savedPs   = nullptr;
    IDirect3DVertexShader9*      savedVs   = nullptr;

    IDirect3DDevice9* dev = nullptr;

    explicit SavedPbGhostD3DState(IDirect3DDevice9* d) : dev(d) {
        if (dev == nullptr) return;
        dev->GetTransform(D3DTS_WORLD, &savedWorld);
        dev->GetRenderState(D3DRS_LIGHTING, &rsLighting);
        dev->GetRenderState(D3DRS_CULLMODE, &rsCull);
        dev->GetRenderState(D3DRS_ZENABLE, &rsZEnable);
        dev->GetRenderState(D3DRS_ZWRITEENABLE, &rsZWrite);
        dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &rsAlphaBlend);
        dev->GetRenderState(D3DRS_SRCBLEND, &rsSrcBlend);
        dev->GetRenderState(D3DRS_DESTBLEND, &rsDstBlend);
        dev->GetRenderState(D3DRS_ALPHATESTENABLE, &rsAlphaTest);
        dev->GetRenderState(D3DRS_FOGENABLE, &rsFog);
        dev->GetRenderState(D3DRS_SPECULARENABLE, &rsSpecular);
        dev->GetRenderState(D3DRS_COLORVERTEX, &rsColorVert);
        dev->GetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, &rsDiffuseSrc);
        dev->GetRenderState(D3DRS_SHADEMODE, &rsShadeMode);
        dev->GetRenderState(D3DRS_DEPTHBIAS, &rsDepthBias);
        dev->GetTextureStageState(0, D3DTSS_COLOROP, &tss0ColorOp);
        dev->GetTextureStageState(0, D3DTSS_COLORARG1, &tss0ColorArg);
        dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &tss0AlphaOp);
        dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &tss0AlphaArg);
        dev->GetTextureStageState(1, D3DTSS_COLOROP, &tss1ColorOp);
        dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &tss1AlphaOp);
        dev->GetFVF(&savedFvf);
        dev->GetVertexDeclaration(&savedDecl);
        dev->GetTexture(0, &savedTex0);
        dev->GetPixelShader(&savedPs);
        dev->GetVertexShader(&savedVs);

        D3DMATRIX ident{};
        ident._11 = ident._22 = ident._33 = ident._44 = 1.0f;
        dev->SetTransform(D3DTS_WORLD, &ident);
        dev->SetTexture(0, nullptr);
        dev->SetPixelShader(nullptr);
        dev->SetVertexShader(nullptr);
        dev->SetFVF(kPbGhostFvf);
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
        dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
        dev->SetRenderState(D3DRS_COLORVERTEX, TRUE);
        dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, D3DMCS_COLOR1);
        dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    }

    ~SavedPbGhostD3DState() {
        if (dev == nullptr) return;
        dev->SetTransform(D3DTS_WORLD, &savedWorld);
        dev->SetRenderState(D3DRS_LIGHTING, rsLighting);
        dev->SetRenderState(D3DRS_CULLMODE, rsCull);
        dev->SetRenderState(D3DRS_ZENABLE, rsZEnable);
        dev->SetRenderState(D3DRS_ZWRITEENABLE, rsZWrite);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, rsAlphaBlend);
        dev->SetRenderState(D3DRS_SRCBLEND, rsSrcBlend);
        dev->SetRenderState(D3DRS_DESTBLEND, rsDstBlend);
        dev->SetRenderState(D3DRS_ALPHATESTENABLE, rsAlphaTest);
        dev->SetRenderState(D3DRS_FOGENABLE, rsFog);
        dev->SetRenderState(D3DRS_SPECULARENABLE, rsSpecular);
        dev->SetRenderState(D3DRS_COLORVERTEX, rsColorVert);
        dev->SetRenderState(D3DRS_DIFFUSEMATERIALSOURCE, rsDiffuseSrc);
        dev->SetRenderState(D3DRS_SHADEMODE, rsShadeMode);
        dev->SetRenderState(D3DRS_DEPTHBIAS, rsDepthBias);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, tss0ColorOp);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, tss0ColorArg);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, tss0AlphaOp);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, tss0AlphaArg);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, tss1ColorOp);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, tss1AlphaOp);
        if (savedFvf != 0) {
            dev->SetFVF(savedFvf);
        } else if (savedDecl != nullptr) {
            dev->SetVertexDeclaration(savedDecl);
        }
        if (savedDecl != nullptr) savedDecl->Release();
        dev->SetTexture(0, savedTex0);
        if (savedTex0 != nullptr) savedTex0->Release();
        dev->SetPixelShader(savedPs);
        if (savedPs != nullptr) savedPs->Release();
        dev->SetVertexShader(savedVs);
        if (savedVs != nullptr) savedVs->Release();
        uint32_t* tcache = *reinterpret_cast<uint32_t**>(0x5f87cc);
        if (tcache != nullptr) *tcache = 0;
    }
};

void EmitPbGhostCubeFaces(
    PbGhostVert* outVerts, int* outVertCount,
    const float center[3], const float rot[3][3], float half,
    const D3DMATRIX& view, const D3DMATRIX& proj,
    float baseR, float baseG, float baseB, float alpha,
    bool solidShading = false
) {
    struct FaceDef {
        float n[3];
        float v[4][3];
    };
    const float h = half;
    const FaceDef kFaces[6] = {
        {{ 1.f,  0.f,  0.f}, {{ h, -h,  h}, { h, -h, -h}, { h,  h, -h}, { h,  h,  h}}},
        {{-1.f,  0.f,  0.f}, {{-h, -h, -h}, {-h, -h,  h}, {-h,  h,  h}, {-h,  h, -h}}},
        {{ 0.f,  1.f,  0.f}, {{-h,  h,  h}, { h,  h,  h}, { h,  h, -h}, {-h,  h, -h}}},
        {{ 0.f, -1.f,  0.f}, {{-h, -h, -h}, { h, -h, -h}, { h, -h,  h}, {-h, -h,  h}}},
        {{ 0.f,  0.f,  1.f}, {{-h, -h,  h}, { h, -h,  h}, { h,  h,  h}, {-h,  h,  h}}},
        {{ 0.f,  0.f, -1.f}, {{ h, -h, -h}, {-h, -h, -h}, {-h,  h, -h}, { h,  h, -h}}},
    };

    const bool isOrtho = (std::fabs(proj._44) > 0.5f);
    // In RH view matrix, +Z_view (column 2 of view) points from scene toward the camera.
    float orthoToCam[3] = {view._13, view._23, view._33};
    float camPos[3] = {
        -(view._41 * view._11 + view._42 * view._12 + view._43 * view._13),
        -(view._41 * view._21 + view._42 * view._22 + view._43 * view._23),
        -(view._41 * view._31 + view._42 * view._32 + view._43 * view._33),
    };

    // Android CGeomCube::RenderAsGhostCube directional light
    constexpr float kLx = 0.43273109f;
    constexpr float kLy = 0.72121847f;
    constexpr float kLz = 0.54091382f;

    int ai = std::clamp(static_cast<int>(std::lround(alpha * 255.0f)), 0, 255);
    int vc = 0;

    for (int f = 0; f < 6; ++f) {
        float wn[3]{};
        TransformRot3(rot, kFaces[f].n[0], kFaces[f].n[1], kFaces[f].n[2], wn);

        float fc[3] = {
            center[0] + wn[0] * h,
            center[1] + wn[1] * h,
            center[2] + wn[2] * h,
        };
        float toCam[3] = {
            isOrtho ? orthoToCam[0] : (camPos[0] - fc[0]),
            isOrtho ? orthoToCam[1] : (camPos[1] - fc[1]),
            isOrtho ? orthoToCam[2] : (camPos[2] - fc[2]),
        };
        if (wn[0] * toCam[0] + wn[1] * toCam[1] + wn[2] * toCam[2] <= 0.0f) {
            continue; // Front-face only so the translucent cube has clean 3-face shading
        }

        float ndotl = (std::max)(0.0f, wn[0] * kLx + wn[1] * kLy + wn[2] * kLz);
        float shade = solidShading ? (0.36f + 0.64f * ndotl) : (0.58f + 0.42f * ndotl);
        float hiR   = solidShading ? (ndotl * 20.0f) : (ndotl * 28.0f);
        float hiG   = solidShading ? (ndotl * 18.0f) : (ndotl * 24.0f);
        float hiB   = solidShading ? (ndotl * 14.0f) : (ndotl * 18.0f);
        int ri = std::clamp(static_cast<int>(std::lround(baseR * shade + hiR)), 0, 255);
        int gi = std::clamp(static_cast<int>(std::lround(baseG * shade + hiG)), 0, 255);
        int bi = std::clamp(static_cast<int>(std::lround(baseB * shade + hiB)), 0, 255);
        D3DCOLOR col = D3DCOLOR_ARGB(ai, ri, gi, bi);

        float wp[4][3]{};
        for (int i = 0; i < 4; ++i) {
            float rv[3]{};
            TransformRot3(rot, kFaces[f].v[i][0], kFaces[f].v[i][1], kFaces[f].v[i][2], rv);
            wp[i][0] = center[0] + rv[0];
            wp[i][1] = center[1] + rv[1];
            wp[i][2] = center[2] + rv[2];
        }

        outVerts[vc++] = {wp[0][0], wp[0][1], wp[0][2], col};
        outVerts[vc++] = {wp[1][0], wp[1][1], wp[1][2], col};
        outVerts[vc++] = {wp[2][0], wp[2][1], wp[2][2], col};
        outVerts[vc++] = {wp[0][0], wp[0][1], wp[0][2], col};
        outVerts[vc++] = {wp[2][0], wp[2][1], wp[2][2], col};
        outVerts[vc++] = {wp[3][0], wp[3][1], wp[3][2], col};
    }

    *outVertCount = vc;
}

} // namespace

namespace edgemod {

void __cdecl ResetPbGhostState() {
    g_recordFrames.clear();
    for (int i = 0; i < 3; ++i) {
        g_replaySlots[i].loaded = false;
        g_replaySlots[i].frames.clear();
    }
    g_levelTickCount    = 0;
    g_replayCursor      = -1;
    g_activeLevelId     = 0;
    g_activeTurbo       = false;
    g_recordingActive   = false;
    g_recordedWinTick   = false;
    g_recordEdgeDirCode = 255u;
    g_lastRenderAlpha   = 0.0f;
    g_cubeBoundsCached  = false;
    g_hasLastGhostVP          = false;
    g_lastOffscreenGhostCount = 0;
}

void __cdecl OnPbGhostModeChanged() {
    if (IsGraphicsPreviewActive() || g_activeLevelId == 0) {
        for (int i = 0; i < 3; ++i) {
            if (!IsGhostSlotEnabled(i)) {
                g_replaySlots[i].loaded = false;
                g_replaySlots[i].frames.clear();
            }
        }
        return;
    }
    for (int i = 0; i < 3; ++i) {
        if (!IsGhostSlotEnabled(i)) {
            g_replaySlots[i].loaded = false;
            g_replaySlots[i].frames.clear();
        } else if (!g_replaySlots[i].loaded) {
            g_replaySlots[i].frames.clear();
            LoadGhostTrackFile(g_activeLevelId, g_activeTurbo, kSlotIdxToMode[i], g_replaySlots[i].frames);
            g_replaySlots[i].loaded = true;
        }
    }
    g_replayCursor = g_levelTickCount - 1;
}

void __cdecl OnPbGhostLevelStart() {
    if (IsGraphicsPreviewActive()) return;

    int32_t nextLevelId = ResolveCurrentLevelId();
    bool    nextTurbo   = (g_turboMode != 0u);
    bool    sameLevel   = (nextLevelId != 0 && nextLevelId == g_activeLevelId && nextTurbo == g_activeTurbo);

    g_recordFrames.clear();
    g_recordFrames.reserve(4096u);
    if (!sameLevel) {
        for (int i = 0; i < 3; ++i) {
            g_replaySlots[i].loaded = false;
            g_replaySlots[i].frames.clear();
        }
    }
    g_levelTickCount    = 0;
    g_replayCursor      = -1;
    g_recordedWinTick   = false;
    g_recordEdgeDirCode = 255u;
    g_lastRenderAlpha   = 0.0f;
    g_cubeBoundsCached  = false;
    g_hasLastGhostVP          = false;
    g_lastOffscreenGhostCount = 0;

    g_activeLevelId   = nextLevelId;
    g_activeTurbo     = nextTurbo;
    g_recordingActive = (g_activeLevelId != 0);

    if (g_activeLevelId != 0) {
        for (int i = 0; i < 3; ++i) {
            if (IsGhostSlotEnabled(i) && !g_replaySlots[i].loaded) {
                g_replaySlots[i].frames.clear();
                LoadGhostTrackFile(g_activeLevelId, g_activeTurbo, kSlotIdxToMode[i], g_replaySlots[i].frames);
                g_replaySlots[i].loaded = true;
            }
        }
    }
}

void __cdecl OnPbGhostUpdateTick(uint8_t* ws) {
    if (IsGraphicsPreviewActive() || ws == nullptr || ws[0x2120] == 0) return;
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (state != 0x11u) return;

    // 1. Record current tick's player cube & Edge Time state (always runs so any PB / speedrun is captured)
    if (g_recordingActive && !g_recordedWinTick && g_recordFrames.size() < kMaxGhostFrames) {
        const uint8_t* cube = *reinterpret_cast<const uint8_t* const*>(ws + 0x34);
        if (cube != nullptr) {
            EnsureCubeLocalBounds(cube);
            const uint8_t* model = *reinterpret_cast<const uint8_t* const*>(cube + 0x1f4);
            if (model == nullptr) model = *reinterpret_cast<const uint8_t* const*>(cube + 0x1fc);

            D3DMATRIX m{};
            if (ExtractModelWorldMatrix(model, &m)) {
                float sx = std::sqrt(m._11 * m._11 + m._12 * m._12 + m._13 * m._13);
                float sy = std::sqrt(m._21 * m._21 + m._22 * m._22 + m._23 * m._23);
                float sz = std::sqrt(m._31 * m._31 + m._32 * m._32 + m._33 * m._33);
                float scale = (sx + sy + sz) / 3.0f;

                float r[3][3] = {
                    {1.0f, 0.0f, 0.0f},
                    {0.0f, 1.0f, 0.0f},
                    {0.0f, 0.0f, 1.0f}
                };
                if (sx > 1e-4f && sy > 1e-4f && sz > 1e-4f) {
                    r[0][0] = m._11 / sx; r[0][1] = m._12 / sx; r[0][2] = m._13 / sx;
                    r[1][0] = m._21 / sy; r[1][1] = m._22 / sy; r[1][2] = m._23 / sy;
                    r[2][0] = m._31 / sz; r[2][1] = m._32 / sz; r[2][2] = m._33 / sz;
                    float det =
                        r[0][0] * (r[1][1] * r[2][2] - r[1][2] * r[2][1]) -
                        r[0][1] * (r[1][0] * r[2][2] - r[1][2] * r[2][0]) +
                        r[0][2] * (r[1][0] * r[2][1] - r[1][1] * r[2][0]);
                    if (det < 0.0f) {
                        r[0][0] = -r[0][0]; r[0][1] = -r[0][1]; r[0][2] = -r[0][2];
                    }
                }

                float q[4]{};
                Rot3ToQuat(r, q);

                float worldCenter[3]{};
                TransformPoint(m, g_cubeLocalCenter[0], g_cubeLocalCenter[1], g_cubeLocalCenter[2], worldCenter);

                uint8_t flags = 0u;
                if (g_recordFrames.empty() || (g_recordFrames.back().flags & kFrameFlagHidden) != 0u) {
                    flags |= kFrameFlagNoInterp;
                } else {
                    const uint8_t* lvl = GetLevel();
                    if (lvl != nullptr) {
                        uint32_t curBufIdx = *reinterpret_cast<const uint32_t*>(lvl + 0xa4);
                        if (curBufIdx <= 1u) {
                            const uint8_t* buf = *reinterpret_cast<const uint8_t* const*>(lvl + 0xa8 + curBufIdx * 4);
                            if (buf != nullptr && buf[0x0c] != 0u) {
                                flags |= kFrameFlagNoInterp;
                            }
                        }
                    }
                }

                uint16_t edgeTicks = 0u;
                uint8_t  edgeRise  = 0u;
                if (ws[0x6c] != 0u) {
                    flags |= kFrameFlagEdgeTime;
                    int32_t rawEt   = *reinterpret_cast<const int32_t*>(ws + 0x78);
                    int32_t rawRise = *reinterpret_cast<const int32_t*>(ws + 0x80);
                    int32_t dirFlag = *reinterpret_cast<const int32_t*>(ws + 0x70);
                    if (dirFlag != 0) flags |= kFrameFlagEdgeDirFlag;
                    if (rawEt <= 1 || g_recordEdgeDirCode > 3u) {
                        g_recordEdgeDirCode = ResolveRecordEdgeDirCode(ws, cube, 255u);
                    } else {
                        g_recordEdgeDirCode = ResolveRecordEdgeDirCode(ws, cube, g_recordEdgeDirCode);
                    }
                    flags |= static_cast<uint8_t>((g_recordEdgeDirCode & 3u) << kFrameEdgeDirCodeShift);
                    edgeTicks = static_cast<uint16_t>(std::clamp(rawEt, 0, 65535));
                    edgeRise  = static_cast<uint8_t>(std::clamp(rawRise, 0, 255));
                } else {
                    g_recordEdgeDirCode = 255u;
                }

                float worldHalf = g_cubeLocalHalf * (std::max)(0.0f, scale);
                if (cube[0x171] != 0u || worldHalf < 0.5f) flags |= kFrameFlagHidden;

                PbGhostFrame fr{};
                fr.px        = worldCenter[0];
                fr.py        = worldCenter[1];
                fr.pz        = worldCenter[2];
                fr.qx        = PackQuatComp(q[0]);
                fr.qy        = PackQuatComp(q[1]);
                fr.qz        = PackQuatComp(q[2]);
                fr.qw        = PackQuatComp(q[3]);
                int hq       = static_cast<int>(std::lround(std::clamp(worldHalf, 0.0f, 255.0f) * 256.0f));
                fr.halfQ     = static_cast<uint16_t>(std::clamp(hq, 0, 65535));
                fr.flags     = flags;
                fr.edgeRise  = edgeRise;
                fr.edgeTicks = edgeTicks;
                g_recordFrames.push_back(fr);

                if (ws[0xb5] != 0u) {
                    g_recordedWinTick = true;
                }
            }
        }
    }

    // 2. Advance elapsed level tick counter & replay cursor in lockstep with the 30 Hz level loop
    if (g_levelTickCount < static_cast<int32_t>(kMaxGhostFrames)) {
        ++g_levelTickCount;
    }
    g_replayCursor = g_levelTickCount - 1;
}

void __cdecl OnPbGhostLevelCompleted(const uint8_t* ws) {
    if (IsGraphicsPreviewActive() || ws == nullptr || !g_recordingActive) return;
    if (g_activeLevelId == 0 || g_recordFrames.size() < 3u) return;

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;

    uint32_t scoreTicks  = *reinterpret_cast<const uint32_t*>(ws + 0x110);
    uint32_t levelTicks  = *reinterpret_cast<const uint32_t*>(ws + 0x10c);
    int32_t  prisms      = *reinterpret_cast<const int32_t*>(ws + 0x11c);
    const uint8_t* level = GetLevel();
    int32_t  totalPrisms = (level != nullptr) ? static_cast<int32_t>(*reinterpret_cast<const int16_t*>(level + 0x7c)) : 0;
    if (totalPrisms < 0) totalPrisms = 0;

    // 1. Personal Best ghost: saved on any new PB (sm+0x2e8), or seeded on first completion if no PB ghost exists yet,
    //    or whenever beating the currently stored PB ghost's rank scoreTicks.
    uint32_t prevPbScoreTicks = 0u;
    bool hasPb = ReadGhostBestScoreTicks(g_activeLevelId, g_activeTurbo, GHOST_MODE_PB, &prevPbScoreTicks);
    if (sm[0x2e8] != 0u || !hasPb || (scoreTicks > 0u && prevPbScoreTicks > 0u && scoreTicks < prevPbScoreTicks)) {
        SaveGhostTrackFile(
            g_activeLevelId, g_activeTurbo, GHOST_MODE_PB,
            scoreTicks, levelTicks, prisms, totalPrisms, g_recordFrames
        );
        g_replaySlots[0].loaded = false;
        g_replaySlots[0].frames.clear();
    }

    // 2. Any% Speedrun ghost: saved on strictly faster raw level time (ws+0x10c)
    if (levelTicks > 0u) {
        uint32_t prevAnyTicks = 0u;
        bool hasAny = ReadGhostBestLevelTicks(g_activeLevelId, g_activeTurbo, GHOST_MODE_ANY_PERCENT, &prevAnyTicks);
        if (!hasAny || levelTicks < prevAnyTicks) {
            SaveGhostTrackFile(
                g_activeLevelId, g_activeTurbo, GHOST_MODE_ANY_PERCENT,
                scoreTicks, levelTicks, prisms, totalPrisms, g_recordFrames
            );
            g_replaySlots[1].loaded = false;
            g_replaySlots[1].frames.clear();
        }

        // 3. 100% Speedrun ghost: saved on strictly faster raw level time with all prisms collected
        if (prisms >= totalPrisms) {
            uint32_t prev100Ticks = 0u;
            bool has100 = ReadGhostBestLevelTicks(g_activeLevelId, g_activeTurbo, GHOST_MODE_100_PERCENT, &prev100Ticks);
            if (!has100 || levelTicks < prev100Ticks) {
                SaveGhostTrackFile(
                    g_activeLevelId, g_activeTurbo, GHOST_MODE_100_PERCENT,
                    scoreTicks, levelTicks, prisms, totalPrisms, g_recordFrames
                );
                g_replaySlots[2].loaded = false;
                g_replaySlots[2].frames.clear();
            }
        }
    }
}

struct GhostDrawItem {
    int     slotIdx;
    uint8_t mode;
    uint8_t style;
    bool    isEdgeTime;
    float   finishAlpha;
    float   center[3];
    float   half;
    float   rot[3][3];
};

// Preview ghost showcase tiles directly NE of the finish pad (11, 12, 1) on the 3x3 white corridor (x=10..12, z=8..10, y=1):
// Left-to-right non-overlapping anti-diagonal: PB gold (10,10,1), Any% cyan (11,9,1), 100% magenta (12,8,1).
static constexpr float kPreviewGhostPos[3][3] = {
    { 10.0f * 30.0f + 15.0f, 1.0f * 30.0f + 15.0f, 10.0f * 30.0f + 15.0f }, // (315, 45, 315)
    { 11.0f * 30.0f + 15.0f, 1.0f * 30.0f + 15.0f,  9.0f * 30.0f + 15.0f }, // (345, 45, 285)
    { 12.0f * 30.0f + 15.0f, 1.0f * 30.0f + 15.0f,  8.0f * 30.0f + 15.0f }, // (375, 45, 255)
};

static int BuildGameplayGhostDraws(const uint8_t* ws, uint32_t state, GhostDrawItem outDraws[3]) {
    if (ws == nullptr || !AnyGhostEnabled() || g_replayCursor < 0) return 0;
    if (state != 0x11u && state != 0x12u && state != 0x13u) return 0;

    bool needSync = false;
    for (int i = 0; i < 3; ++i) {
        if (IsGhostSlotEnabled(i) && !g_replaySlots[i].loaded) {
            needSync = true;
            break;
        }
    }
    if (needSync) OnPbGhostModeChanged();

    float alpha = 1.0f;
    if (state == 0x11u) {
        alpha = std::clamp(g_uiAlpha, 0.0f, 1.0f);
        g_lastRenderAlpha = alpha;
    } else if (state == 0x12u) {
        alpha = g_lastRenderAlpha;
    }

    int drawCount = 0;
    for (int pi = 0; pi < 3; ++pi) {
        int slotIdx = kGhostPriorityOrder[pi];
        uint8_t style = GetGhostSlotStyle(slotIdx);
        if (style == GHOST_STYLE_OFF) continue;
        const auto& frames = g_replaySlots[slotIdx].frames;
        if (frames.empty()) continue;
        if (g_replayCursor >= static_cast<int32_t>(frames.size()) + kGhostFinishAnimTicks) continue;

        float center[3]{};
        float half = 0.0f;
        float rot[3][3]{};
        float finishAlpha = 1.0f;
        if (!ComputeInterpolatedGhostPose(frames, alpha, center, &half, rot, &finishAlpha)) continue;

        // Avoid stacked additive white-out when two enabled ghosts occupy the exact same pose
        bool dup = false;
        for (int k = 0; k < drawCount; ++k) {
            float dx = center[0] - outDraws[k].center[0];
            float dy = center[1] - outDraws[k].center[1];
            float dz = center[2] - outDraws[k].center[2];
            if (dx * dx + dy * dy + dz * dz < 0.25f && std::fabs(half - outDraws[k].half) < 0.25f) {
                dup = true;
                break;
            }
        }
        if (dup) continue;

        size_t flagIdx = (g_replayCursor < static_cast<int32_t>(frames.size()))
            ? static_cast<size_t>(g_replayCursor)
            : (frames.size() - 1u);

        GhostDrawItem& item = outDraws[drawCount++];
        item.slotIdx     = slotIdx;
        item.mode        = kSlotIdxToMode[slotIdx];
        item.style       = style;
        item.isEdgeTime  = (frames[flagIdx].flags & kFrameFlagEdgeTime) != 0u;
        item.finishAlpha = finishAlpha;
        item.center[0]   = center[0];
        item.center[1]   = center[1];
        item.center[2]   = center[2];
        item.half        = half;
        std::memcpy(item.rot, rot, sizeof(rot));
    }
    return drawCount;
}

static void DrawGhostItems(
    IDirect3DDevice9* dev, const uint8_t* ws, const GhostDrawItem* draws, int drawCount,
    bool applyOverlap
) {
    if (dev == nullptr || ws == nullptr) return;
    if (draws == nullptr || drawCount <= 0) return;

    D3DMATRIX view{}, proj{};
    if (FAILED(dev->GetTransform(D3DTS_VIEW, &view))) return;
    if (FAILED(dev->GetTransform(D3DTS_PROJECTION, &proj))) return;

    if (applyOverlap) {
        g_lastGhostView = view;
        g_lastGhostProj = proj;
        g_hasLastGhostVP = true;
    }

    const uint8_t overlapMode = GetEffectiveTheme().overlapEffect;

    const uint8_t* playerCube = *reinterpret_cast<const uint8_t* const*>(ws + 0x34);
    float playerCenter[3]{}, playerHalf = 15.0f;
    bool havePlayer = applyOverlap && ExtractCubeWorldPose(playerCube, playerCenter, nullptr, &playerHalf);

    // Precompute per-draw solid overlap state (0=opaque, 1=alpha-faded solid, 2=mobile dissolve, 3=skip)
    uint8_t solidAction[3]   = {0, 0, 0};
    float   solidAlpha[3]    = {1.0f, 1.0f, 1.0f};
    float   solidDissolve[3] = {1.0f, 1.0f, 1.0f};

    for (int d = 0; d < drawCount; ++d) {
        const GhostDrawItem& item = draws[d];
        if (item.style != GHOST_STYLE_SOLID) continue;

        float fa = std::clamp(item.finishAlpha, 0.0f, 1.0f);
        if (!havePlayer) {
            solidAlpha[d] = fa;
            solidAction[d] = (fa <= 0.004f) ? 3u : ((fa < 0.999f) ? 1u : 0u);
            continue;
        }
        if (overlapMode == 0u) {
            float af = ComputePcOverlapAlpha(playerCenter, item.center) * fa;
            solidAlpha[d] = af;
            if (af <= 0.004f) solidAction[d] = 3u;
            else if (af < 0.999f) solidAction[d] = 1u;
            else solidAction[d] = 0u;
        } else if (overlapMode == 1u) {
            float effDiss = ComputeMobileOverlapFactor(item.center, item.half, playerCenter, playerHalf) * fa;
            solidDissolve[d] = effDiss;
            if (effDiss <= 0.004f) solidAction[d] = 3u;
            else if (effDiss < 0.999f) solidAction[d] = 2u;
            else solidAction[d] = 0u;
        } else {
            // Java: always opaque while active; smoothly alpha-fade during post-finish ascend
            solidAlpha[d] = fa;
            if (fa <= 0.004f) solidAction[d] = 3u;
            else if (fa < 0.999f) solidAction[d] = 1u;
            else solidAction[d] = 0u;
        }
    }

    auto packRgbU32 = [](float r, float g, float b) -> uint32_t {
        uint32_t ri = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(r)), 0, 255));
        uint32_t gi = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(g)), 0, 255));
        uint32_t bi = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(b)), 0, 255));
        return (ri << 16) | (gi << 8) | bi;
    };

    auto makeWorldMat = [](const float center[3], const float rot[3][3]) -> D3DMATRIX {
        D3DMATRIX m{};
        m._11 = rot[0][0]; m._12 = rot[0][1]; m._13 = rot[0][2]; m._14 = 0.0f;
        m._21 = rot[1][0]; m._22 = rot[1][1]; m._23 = rot[1][2]; m._24 = 0.0f;
        m._31 = rot[2][0]; m._32 = rot[2][1]; m._33 = rot[2][2]; m._34 = 0.0f;
        m._41 = center[0]; m._42 = center[1]; m._43 = center[2]; m._44 = 1.0f;
        return m;
    };

    auto computeProxDim = [&](const float center[3]) -> float {
        if (!havePlayer) return 1.0f;
        float dx = playerCenter[0] - center[0];
        float dy = playerCenter[1] - center[1];
        float dz = playerCenter[2] - center[2];
        float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist >= 30.0f) return 1.0f;
        float t = std::clamp(dist / 30.0f, 0.0f, 1.0f);
        t = t * t * (3.0f - 2.0f * t);
        return 0.38f + 0.62f * t;
    };

    float solidBiasF = -2.0e-5f;
    DWORD solidBiasDw = 0;
    std::memcpy(&solidBiasDw, &solidBiasF, sizeof(solidBiasDw));

    // Pass 1: Opaque 'solid' ghosts (Z-write ON, alpha blend OFF, exact item.half + depth bias)
    bool hasOpaqueSolid = false;
    for (int d = 0; d < drawCount; ++d) {
        if (draws[d].style == GHOST_STYLE_SOLID && solidAction[d] == 0u) {
            hasOpaqueSolid = true;
            break;
        }
    }
    if (hasOpaqueSolid) {
        SavedPbGhostD3DState saved(dev);
        PbGhostVert verts[36]{};
        dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        dev->SetRenderState(D3DRS_DEPTHBIAS, solidBiasDw);
        for (int d = drawCount - 1; d >= 0; --d) {
            const GhostDrawItem& item = draws[d];
            if (item.style != GHOST_STYLE_SOLID || solidAction[d] != 0u) continue;

            float baseR = 255.0f, baseG = 215.0f, baseB = 0.0f;
            GetGhostModeRgb(item.mode, item.isEdgeTime, &baseR, &baseG, &baseB);

            int vc = 0;
            EmitPbGhostCubeFaces(verts, &vc, item.center, item.rot, item.half, view, proj, baseR, baseG, baseB, 1.0f, true);
            if (vc > 0) {
                dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vc / 3), verts, sizeof(PbGhostVert));
            }
        }
    }

    // Pass 2: All translucent ghosts sorted back-to-front by camera depth (RH view +Z toward camera)
    struct TranspOrder {
        int   idx;
        float depth;
    };
    TranspOrder order[3]{};
    int transpCnt = 0;
    float vx = view._13, vy = view._23, vz = view._33;
    for (int d = 0; d < drawCount; ++d) {
        const GhostDrawItem& item = draws[d];
        if (item.style == GHOST_STYLE_SOLID && (solidAction[d] == 0u || solidAction[d] == 3u)) continue;
        float depth = item.center[0] * vx + item.center[1] * vy + item.center[2] * vz;
        order[transpCnt++] = {d, depth};
    }
    std::sort(order, order + transpCnt, [](const TranspOrder& a, const TranspOrder& b) {
        return a.depth < b.depth; // farthest first
    });

    std::optional<SavedPbGhostD3DState> batchSaved;
    DWORD savedBiasDw = 0;
    for (int oi = 0; oi < transpCnt; ++oi) {
        int d = order[oi].idx;
        const GhostDrawItem& item = draws[d];

        float baseR = 255.0f, baseG = 215.0f, baseB = 0.0f;
        GetGhostModeRgb(item.mode, item.isEdgeTime, &baseR, &baseG, &baseB);

        if (item.style == GHOST_STYLE_SOLID && solidAction[d] == 1u) {
            if (!batchSaved.has_value()) {
                batchSaved.emplace(dev);
                savedBiasDw = batchSaved->rsDepthBias;
                dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
                dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            }
            PbGhostVert verts[36]{};
            dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
            dev->SetRenderState(D3DRS_DEPTHBIAS, solidBiasDw);
            int vc = 0;
            EmitPbGhostCubeFaces(verts, &vc, item.center, item.rot, item.half, view, proj, baseR, baseG, baseB, solidAlpha[d], true);
            if (vc > 0) {
                dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vc / 3), verts, sizeof(PbGhostVert));
            }
        } else if (item.style == GHOST_STYLE_SOLID && solidAction[d] == 2u) {
            batchSaved.reset();
            RenderMobileOverlapCube(dev, item.center, item.rot, item.half, solidDissolve[d], false, baseR, baseG, baseB);
        } else if (item.style == GHOST_STYLE_DEFAULT) {
            float opMul = computeProxDim(item.center) * std::clamp(item.finishAlpha, 0.0f, 1.0f);
            if (opMul <= 0.004f) continue;
            if (!batchSaved.has_value()) {
                batchSaved.emplace(dev);
                savedBiasDw = batchSaved->rsDepthBias;
                dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
                dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            }
            dev->SetRenderState(D3DRS_DEPTHBIAS, savedBiasDw);
            PbGhostVert verts[36]{};
            float drawHalf = item.half * 1.005f;
            int vc = 0;
            EmitPbGhostCubeFaces(verts, &vc, item.center, item.rot, drawHalf, view, proj, baseR, baseG, baseB, 0.36f * opMul, false);
            if (vc > 0) {
                dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
                dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vc / 3), verts, sizeof(PbGhostVert));

                uint32_t a2 = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(0.18f * opMul * 255.0f)), 0, 255)) << 24;
                for (int vi = 0; vi < vc; ++vi) {
                    verts[vi].diffuse = (verts[vi].diffuse & 0x00ffffffu) | a2;
                }
                dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
                dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vc / 3), verts, sizeof(PbGhostVert));
            }
        } else if (item.style == GHOST_STYLE_ANDROID_HINT || item.style == GHOST_STYLE_JAVA_HINT) {
            float opMul = computeProxDim(item.center) * std::clamp(item.finishAlpha, 0.0f, 1.0f);
            if (opMul <= 0.004f) continue;
            batchSaved.reset();
            uint32_t rgb = packRgbU32(baseR, baseG, baseB);
            D3DMATRIX worldMat = makeWorldMat(item.center, item.rot);
            uint8_t hintStyle = (item.style == GHOST_STYLE_ANDROID_HINT) ? 1u : 2u;
            RenderColoredHintGhostCube(dev, &worldMat, item.half * 1.005f, ws, hintStyle, rgb, opMul);
        }
    }
}

void __cdecl RenderSolidGhostShadowsIfActive(void* d3dDev, const uint8_t* ws) {
    if (d3dDev == nullptr || ws == nullptr || ws[0x2120] == 0u) return;

    // 1. Main Menu Options -> Gameplay -> Ghost live preview
    if (IsGraphicsPreviewActive()) {
        if (!IsGraphicsPreviewGhostActive()) return;
        float ident[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int slotIdx = 0; slotIdx < 3; ++slotIdx) {
            if (GetEffectiveGhostSlotStyle(slotIdx) != GHOST_STYLE_SOLID) continue;
            RenderCubeStencilShadowVolume(d3dDev, kPreviewGhostPos[slotIdx], ident, 15.0f, 1.0f);
        }
        return;
    }

    bool hasSolidSlot = false;
    for (int s = 0; s < 3; ++s) {
        if (GetEffectiveGhostSlotStyle(s) == GHOST_STYLE_SOLID) {
            hasSolidSlot = true;
            break;
        }
    }
    if (!hasSolidSlot) return;

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    GhostDrawItem draws[3]{};
    int drawCount = BuildGameplayGhostDraws(ws, state, draws);
    if (drawCount <= 0) return;

    const uint8_t overlapMode = GetEffectiveTheme().overlapEffect;
    const uint8_t* playerCube = *reinterpret_cast<const uint8_t* const*>(ws + 0x34);
    float playerCenter[3]{}, playerHalf = 15.0f;
    bool havePlayer = ExtractCubeWorldPose(playerCube, playerCenter, nullptr, &playerHalf);

    for (int d = 0; d < drawCount; ++d) {
        const GhostDrawItem& item = draws[d];
        if (item.style != GHOST_STYLE_SOLID) continue;
        float shadowAlpha = std::clamp(item.finishAlpha, 0.0f, 1.0f);
        if (havePlayer) {
            if (overlapMode == 0u) {
                shadowAlpha *= ComputePcOverlapAlpha(playerCenter, item.center);
            } else if (overlapMode == 1u) {
                shadowAlpha *= ComputeMobileOverlapFactor(item.center, item.half, playerCenter, playerHalf);
            }
        }
        if (shadowAlpha > 0.005f) {
            RenderCubeStencilShadowVolume(d3dDev, item.center, item.rot, item.half, shadowAlpha);
        }
    }
}

void __cdecl RenderPbGhostIfActive() {
    uint8_t* ws = GetWorldScreen();
    uint8_t* renderer = *reinterpret_cast<uint8_t**>(0x5f8770);
    if (ws == nullptr || ws[0x2120] == 0u || renderer == nullptr) {
        g_lastOffscreenGhostCount = 0;
        return;
    }
    IDirect3DDevice9* dev = *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc);
    if (dev == nullptr) {
        g_lastOffscreenGhostCount = 0;
        return;
    }

    // Main Menu Options -> Gameplay -> Ghost live preview
    if (IsGraphicsPreviewActive()) {
        g_lastOffscreenGhostCount = 0;
        if (!IsGraphicsPreviewGhostActive()) return;
        bool previewEdgeTime = (IsGraphicsPreviewHoveringGhostEdgeTimer() && g_ghostEdgeTimer != 0u);
        GhostDrawItem draws[3]{};
        int drawCount = 0;
        for (int slotIdx = 0; slotIdx < 3; ++slotIdx) {
            uint8_t style = GetEffectiveGhostSlotStyle(slotIdx);
            if (style == GHOST_STYLE_OFF) continue;
            GhostDrawItem& item = draws[drawCount++];
            item.slotIdx     = slotIdx;
            item.mode        = kSlotIdxToMode[slotIdx];
            item.style       = style;
            item.isEdgeTime  = previewEdgeTime;
            item.finishAlpha = 1.0f;
            item.center[0]   = kPreviewGhostPos[slotIdx][0];
            item.center[1]   = kPreviewGhostPos[slotIdx][1];
            item.center[2]   = kPreviewGhostPos[slotIdx][2];
            item.half        = 15.0f;
            std::memset(item.rot, 0, sizeof(item.rot));
            item.rot[0][0] = item.rot[1][1] = item.rot[2][2] = 1.0f;
        }
        DrawGhostItems(dev, ws, draws, drawCount, false);
        return;
    }

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) {
        g_lastOffscreenGhostCount = 0;
        return;
    }
    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    GhostDrawItem draws[3]{};
    int drawCount = BuildGameplayGhostDraws(ws, state, draws);

    // Cache live ghost samples for the 2D off-screen directional indicator pass
    g_lastOffscreenGhostCount = 0;
    if (state == 0x11u) {
        for (int d = 0; d < drawCount && g_lastOffscreenGhostCount < 3; ++d) {
            auto& s = g_lastOffscreenGhosts[g_lastOffscreenGhostCount++];
            s.mode        = draws[d].mode;
            s.isEdgeTime  = draws[d].isEdgeTime;
            s.center[0]   = draws[d].center[0];
            s.center[1]   = draws[d].center[1];
            s.center[2]   = draws[d].center[2];
            s.finishAlpha = draws[d].finishAlpha;
        }
    }

    if (drawCount <= 0) return;
    DrawGhostItems(dev, ws, draws, drawCount, true);
}

void __cdecl RenderOffscreenGhostIndicators(uint8_t* renderer, uint8_t* ws) {
    if (g_ghostIndicator == 0u || !g_hasLastGhostVP || g_lastOffscreenGhostCount <= 0) return;
    if (IsGraphicsPreviewActive() || renderer == nullptr || ws == nullptr || ws[0x2120] == 0u) return;

    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (state != 0x11u) return;

    IDirect3DDevice9* dev = *reinterpret_cast<IDirect3DDevice9**>(renderer + 0xcc);
    if (dev == nullptr) return;

    D3DVIEWPORT9 vp{};
    if (FAILED(dev->GetViewport(&vp)) || vp.Width < 32u || vp.Height < 32u) return;

    const float vpX = static_cast<float>(vp.X);
    const float vpY = static_cast<float>(vp.Y);
    const float vpW = static_cast<float>(vp.Width);
    const float vpH = static_cast<float>(vp.Height);
    const float scale = std::clamp(vpH / 720.0f, 0.75f, 2.5f);
    const float margin = 24.0f * scale;
    const float halfW = (std::max)(8.0f, vpW * 0.5f - margin);
    const float halfH = (std::max)(8.0f, vpH * 0.5f - margin);
    const float cx = vpX + vpW * 0.5f;
    const float cy = vpY + vpH * 0.5f;

    // Combine view * proj (row-vector D3D9 convention)
    auto mulM4 = [](const D3DMATRIX& a, const D3DMATRIX& b) -> D3DMATRIX {
        D3DMATRIX r{};
        const float* fa = &a._11;
        const float* fb = &b._11;
        float* fr = &r._11;
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 4; ++col) {
                fr[row * 4 + col] =
                    fa[row * 4 + 0] * fb[0 * 4 + col] +
                    fa[row * 4 + 1] * fb[1 * 4 + col] +
                    fa[row * 4 + 2] * fb[2 * 4 + col] +
                    fa[row * 4 + 3] * fb[3 * 4 + col];
            }
        }
        return r;
    };
    const D3DMATRIX vpMat = mulM4(g_lastGhostView, g_lastGhostProj);

    struct ArrowDraw {
        float    ax, ay;
        float    dirX, dirY;
        float    alpha;
        uint8_t  mode;
        bool     isEdgeTime;
    };
    ArrowDraw arrows[3]{};
    int arrowCnt = 0;

    for (int i = 0; i < g_lastOffscreenGhostCount; ++i) {
        const auto& g = g_lastOffscreenGhosts[i];
        if (g.finishAlpha <= 0.01f) continue;

        float x = g.center[0], y = g.center[1], z = g.center[2];
        float clipX = x * vpMat._11 + y * vpMat._21 + z * vpMat._31 + vpMat._41;
        float clipY = x * vpMat._12 + y * vpMat._22 + z * vpMat._32 + vpMat._42;
        float clipW = x * vpMat._14 + y * vpMat._24 + z * vpMat._34 + vpMat._44;

        bool behind = (clipW < 0.0f);
        float invW = (std::fabs(clipW) > 1e-5f) ? (1.0f / std::fabs(clipW)) : 1e5f;
        float ndcX = clipX * invW * (behind ? -1.0f : 1.0f);
        float ndcY = clipY * invW * (behind ? -1.0f : 1.0f);

        float sx = vpX + (ndcX * 0.5f + 0.5f) * vpW;
        float sy = vpY + (0.5f - ndcY * 0.5f) * vpH;

        // Compute distance outside the visible viewport
        float overX = (sx < vpX) ? (vpX - sx) : ((sx > vpX + vpW) ? (sx - (vpX + vpW)) : 0.0f);
        float overY = (sy < vpY) ? (vpY - sy) : ((sy > vpY + vpH) ? (sy - (vpY + vpH)) : 0.0f);
        float overDist = behind ? 999.0f : std::sqrt(overX * overX + overY * overY);
        if (overDist <= 1.0f) continue; // on-screen

        float edgeFade = std::clamp(overDist / (24.0f * scale), 0.0f, 1.0f);
        float dx = sx - cx;
        float dy = sy - cy;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-3f) {
            dx = 0.0f;
            dy = -1.0f;
            len = 1.0f;
        }
        float ux = dx / len;
        float uy = dy / len;

        // Intersect ray (cx, cy) + t*(ux, uy) with padded viewport box [-halfW, +halfW] x [-halfH, +halfH]
        float tx = (std::fabs(ux) > 1e-5f) ? (halfW / std::fabs(ux)) : 1e9f;
        float ty = (std::fabs(uy) > 1e-5f) ? (halfH / std::fabs(uy)) : 1e9f;
        float tHit = (std::min)(tx, ty);

        ArrowDraw& ad = arrows[arrowCnt++];
        ad.ax         = cx + ux * tHit;
        ad.ay         = cy + uy * tHit;
        ad.dirX       = ux;
        ad.dirY       = uy;
        ad.alpha      = edgeFade * g.finishAlpha;
        ad.mode       = g.mode;
        ad.isEdgeTime = g.isEdgeTime;
    }
    if (arrowCnt <= 0) return;

    // Separate nearly overlapping edge chevrons slightly along the tangent so all stay legible
    const float sepMin = 24.0f * scale;
    for (int i = 1; i < arrowCnt; ++i) {
        for (int j = 0; j < i; ++j) {
            float ddx = arrows[i].ax - arrows[j].ax;
            float ddy = arrows[i].ay - arrows[j].ay;
            float dd = std::sqrt(ddx * ddx + ddy * ddy);
            if (dd < sepMin) {
                float tanX = -arrows[i].dirY;
                float tanY =  arrows[i].dirX;
                float side = (i == 1) ? 1.0f : -1.0f;
                arrows[i].ax = std::clamp(arrows[i].ax + tanX * sepMin * side, vpX + margin, vpX + vpW - margin);
                arrows[i].ay = std::clamp(arrows[i].ay + tanY * sepMin * side, vpY + margin, vpY + vpH - margin);
            }
        }
    }

    struct ArrowVert2D {
        float    x, y, z, rhw;
        D3DCOLOR col;
    };
    constexpr DWORD kArrowFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;

    ArrowVert2D verts[3 * 12]{};
    int vc = 0;

    auto emitChevron = [&](float px, float py, float dx, float dy, float sz, D3DCOLOR col) {
        float nx = -dy, ny = dx; // perpendicular
        // Sleek geometric chevron (2 triangles: left wing + right wing meeting at sharp tip + notched tail)
        float tipX   = px + dx * (sz * 0.95f);
        float tipY   = py + dy * (sz * 0.95f);
        float tailX  = px - dx * (sz * 0.35f);
        float tailY  = py - dy * (sz * 0.35f);
        float wingLX = px - dx * (sz * 0.85f) + nx * (sz * 0.78f);
        float wingLY = py - dy * (sz * 0.85f) + ny * (sz * 0.78f);
        float wingRX = px - dx * (sz * 0.85f) - nx * (sz * 0.78f);
        float wingRY = py - dy * (sz * 0.85f) - ny * (sz * 0.78f);

        verts[vc++] = {tipX,   tipY,   0.0f, 1.0f, col};
        verts[vc++] = {wingLX, wingLY, 0.0f, 1.0f, col};
        verts[vc++] = {tailX,  tailY,  0.0f, 1.0f, col};

        verts[vc++] = {tipX,   tipY,   0.0f, 1.0f, col};
        verts[vc++] = {tailX,  tailY,  0.0f, 1.0f, col};
        verts[vc++] = {wingRX, wingRY, 0.0f, 1.0f, col};
    };

    const float baseSz = 10.5f * scale;
    for (int i = arrowCnt - 1; i >= 0; --i) {
        const auto& a = arrows[i];
        float r = 255.0f, g = 215.0f, b = 0.0f;
        GetGhostModeRgb(a.mode, a.isEdgeTime, &r, &g, &b);
        int ri = std::clamp(static_cast<int>(std::lround(r)), 0, 255);
        int gi = std::clamp(static_cast<int>(std::lround(g)), 0, 255);
        int bi = std::clamp(static_cast<int>(std::lround(b)), 0, 255);
        int bgA = std::clamp(static_cast<int>(std::lround(a.alpha * 185.0f)), 0, 255);
        int fgA = std::clamp(static_cast<int>(std::lround(a.alpha * 235.0f)), 0, 255);

        // Dark outline chevron backing + bright colored chevron foreground
        emitChevron(a.ax, a.ay, a.dirX, a.dirY, baseSz + 2.5f * scale, D3DCOLOR_ARGB(bgA, 14, 16, 22));
        emitChevron(a.ax, a.ay, a.dirX, a.dirY, baseSz,                D3DCOLOR_ARGB(fgA, ri, gi, bi));
    }

    if (vc < 3) return;

    SavedPbGhostD3DState saved(dev);
    dev->SetFVF(kArrowFvf);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vc / 3), verts, sizeof(ArrowVert2D));
}

int __cdecl GetGhostEdgeTimerStates(GhostEdgeTimerState outStates[3]) {
    if (outStates == nullptr) return 0;

    // Main Menu Options -> Gameplay -> Ghost: preview Ghost Edge Timers when hovering 'edge timer'
    if (IsGraphicsPreviewActive()) {
        if (!IsGraphicsPreviewHoveringGhostEdgeTimer() || g_ghostEdgeTimer == 0u) return 0;

        bool slotVis[3] = {
            GetEffectiveGhostSlotStyle(0) != GHOST_STYLE_OFF,
            GetEffectiveGhostSlotStyle(1) != GHOST_STYLE_OFF,
            GetEffectiveGhostSlotStyle(2) != GHOST_STYLE_OFF
        };
        bool midHasNeighbor = slotVis[1] && (slotVis[0] || slotVis[2]);

        int32_t curTicks = GetGraphicsPreviewGhostEdgeTimerTicks();
        float alpha = std::clamp(g_uiAlpha, 0.0f, 1.0f);
        float effTicks = static_cast<float>(curTicks) + alpha;
        float t = effTicks + 0.0001f;
        int32_t sec = static_cast<int32_t>(t / 22.0f);
        float rem = t - static_cast<float>(sec) * 22.0f;
        if (rem < 0.0f) rem = 0.0f;

        int count = 0;
        for (int slotIdx = 0; slotIdx < 3; ++slotIdx) {
            if (!slotVis[slotIdx]) continue;
            float r = 255.0f, g = 215.0f, b = 0.0f;
            GetGhostModeRgb(kSlotIdxToMode[slotIdx], true, &r, &g, &b);
            if (curTicks > 10 && rem < 1.0f) {
                float w = 1.0f - rem;
                r = r + (255.0f - r) * w;
                g = g + (255.0f - g) * w;
                b = b + (255.0f - b) * w;
            }
            uint32_t ir = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(r)), 0, 255));
            uint32_t ig = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(g)), 0, 255));
            uint32_t ib = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(b)), 0, 255));

            GhostEdgeTimerState& out = outStates[count++];
            std::memset(&out, 0, sizeof(out));
            out.active      = true;
            out.worldPos[0] = kPreviewGhostPos[slotIdx][0];
            out.worldPos[1] = kPreviewGhostPos[slotIdx][1];
            out.worldPos[2] = kPreviewGhostPos[slotIdx][2];
            out.isNormal    = true;
            out.dirFlag     = (slotIdx == 0) ? 0 : 1;
            out.dirCode     = 2u; // XY plane facing camera cleanly
            out.curTicks    = curTicks;
            out.effTicks    = effTicks;
            out.effRise     = (slotIdx == 1 && midHasNeighbor) ? 62.0f : 30.0f;
            out.rgb         = (ir << 16) | (ig << 8) | ib;
            out.opacity     = 0.58f;
        }
        return count;
    }

    if (!AnyGhostEnabled() || g_ghostEdgeTimer == 0u) return 0;
    if (g_replayCursor < 0) return 0;

    uint8_t* ws = GetWorldScreen();
    uint8_t* sm = GetScreenMgr();
    if (ws == nullptr || ws[0x2120] == 0u || sm == nullptr) return 0;

    uint32_t state = *reinterpret_cast<const uint32_t*>(sm + 0x50);
    if (state != 0x11u && state != 0x12u) return 0;

    bool needSync = false;
    for (int i = 0; i < 3; ++i) {
        if (IsGhostSlotEnabled(i) && !g_replaySlots[i].loaded) {
            needSync = true;
            break;
        }
    }
    if (needSync) OnPbGhostModeChanged();

    float alpha = (state == 0x11u) ? std::clamp(g_uiAlpha, 0.0f, 1.0f) : g_lastRenderAlpha;
    int count = 0;

    for (int pi = 0; pi < 3; ++pi) {
        int slotIdx = kGhostPriorityOrder[pi];
        if (!IsGhostSlotEnabled(slotIdx)) continue;
        const auto& frames = g_replaySlots[slotIdx].frames;
        if (frames.empty() || g_replayCursor >= static_cast<int32_t>(frames.size())) continue;

        const PbGhostFrame& curr = frames[static_cast<size_t>(g_replayCursor)];
        if ((curr.flags & kFrameFlagHidden) != 0u || (curr.flags & kFrameFlagEdgeTime) == 0u) continue;
        if (curr.edgeTicks == 0u) continue;

        float center[3]{};
        float half = 0.0f;
        if (!ComputeInterpolatedGhostPose(frames, alpha, center, &half, nullptr)) continue;

        float effTicks = static_cast<float>(curr.edgeTicks);
        float effRise  = static_cast<float>(curr.edgeRise);
        if (g_replayCursor > 0 && (curr.flags & kFrameFlagNoInterp) == 0u) {
            const PbGhostFrame& prev = frames[static_cast<size_t>(g_replayCursor - 1)];
            if ((prev.flags & kFrameFlagEdgeTime) != 0u) {
                int32_t dTicks = static_cast<int32_t>(curr.edgeTicks) - static_cast<int32_t>(prev.edgeTicks);
                if (dTicks >= 0 && dTicks <= 2) {
                    effTicks = static_cast<float>(prev.edgeTicks) + static_cast<float>(dTicks) * alpha;
                }
                int32_t dRise = static_cast<int32_t>(curr.edgeRise) - static_cast<int32_t>(prev.edgeRise);
                if (dRise >= -2 && dRise <= 2) {
                    effRise = static_cast<float>(prev.edgeRise) + static_cast<float>(dRise) * alpha;
                }
            }
        }

        // Deduplicate exact overlapping Edge Timers when two enabled ghosts are on the same run
        bool dup = false;
        for (int k = 0; k < count; ++k) {
            float dx = center[0] - outStates[k].worldPos[0];
            float dy = center[1] - outStates[k].worldPos[1];
            float dz = center[2] - outStates[k].worldPos[2];
            if (dx * dx + dy * dy + dz * dz < 1.0f && std::fabs(effTicks - outStates[k].effTicks) < 0.5f) {
                dup = true;
                break;
            }
        }
        if (dup) continue;

        float r = 255.0f, g = 215.0f, b = 0.0f;
        GetGhostModeRgb(kSlotIdxToMode[slotIdx], true, &r, &g, &b);

        // Subtle whole-second white flash matching player Edge Timer feel
        float t = effTicks + 0.0001f;
        int32_t sec = static_cast<int32_t>(t / 22.0f);
        float rem = t - static_cast<float>(sec) * 22.0f;
        if (rem < 0.0f) rem = 0.0f;
        if (curr.edgeTicks > 10u && rem < 1.0f) {
            float w = 1.0f - rem;
            r = r + (255.0f - r) * w;
            g = g + (255.0f - g) * w;
            b = b + (255.0f - b) * w;
        }

        uint32_t ir = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(r)), 0, 255));
        uint32_t ig = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(g)), 0, 255));
        uint32_t ib = static_cast<uint32_t>(std::clamp(static_cast<int>(std::lround(b)), 0, 255));

        GhostEdgeTimerState& out = outStates[count++];
        std::memset(&out, 0, sizeof(out));
        out.active      = true;
        out.worldPos[0] = center[0];
        out.worldPos[1] = center[1];
        out.worldPos[2] = center[2];
        out.isNormal    = (half >= 10.0f);
        out.dirFlag     = ((curr.flags & kFrameFlagEdgeDirFlag) != 0u) ? 1 : 0;
        out.dirCode     = static_cast<uint8_t>((curr.flags & kFrameEdgeDirCodeMask) >> kFrameEdgeDirCodeShift);
        out.curTicks    = static_cast<int32_t>(curr.edgeTicks);
        out.effTicks    = effTicks;
        out.effRise     = effRise;
        out.rgb         = (ir << 16) | (ig << 8) | ib;
        out.opacity     = 0.58f;
    }

    return count;
}

void __cdecl DeleteAllPbGhosts(bool turbo) {
    wchar_t dir[MAX_PATH]{};
    // Clear legacy root dir (v1 PB ghosts)
    if (GetGhostModeRootDirPathW(turbo, dir, MAX_PATH, false)) {
        DeleteEdgeGhostsInDirW(dir);
    }
    // Clear all 3 ghost categories: pb, any, 100
    static const uint8_t kModes[3] = {
        GHOST_MODE_PB, GHOST_MODE_ANY_PERCENT, GHOST_MODE_100_PERCENT
    };
    for (uint8_t m : kModes) {
        if (GetGhostCategoryDirPathW(turbo, m, dir, MAX_PATH, false)) {
            DeleteEdgeGhostsInDirW(dir);
        }
    }

    if (g_activeTurbo == turbo) {
        for (int i = 0; i < 3; ++i) {
            g_replaySlots[i].loaded = false;
            g_replaySlots[i].frames.clear();
        }
        g_replayCursor = -1;
    }
}

} // namespace edgemod
