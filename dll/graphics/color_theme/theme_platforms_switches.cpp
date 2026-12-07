#include "graphics/color_theme/theme_shared.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace edgemod {

static inline IDirect3DDevice9* GetD3DDevice() {
    return GetThemeD3DDevice();
}


struct BumperOccCache {
    const uint8_t*        lvl = nullptr;
    const uint8_t* const* bumpersPtr = nullptr;
    int16_t               bumperCount = 0;
    bool                  useGrid = false;
    int                   minX = 0, minL = 0, minZ = 0;
    int                   dimX = 0, dimL = 0, dimZ = 0;
    std::vector<uint8_t>  grid;

    void Clear() {
        lvl = nullptr;
        bumpersPtr = nullptr;
        bumperCount = 0;
        useGrid = false;
        grid.clear();
    }
};

static BumperOccCache s_bumperOcc;

static void EnsureBumperOccCache(const uint8_t* lvl) {
    int16_t bumperCount = *reinterpret_cast<const int16_t*>(lvl + 0x0c);
    uint8_t* const* bumpers = *reinterpret_cast<uint8_t* const* const*>(lvl + 0x10);
    if (s_bumperOcc.lvl == lvl && s_bumperOcc.bumpersPtr == bumpers && s_bumperOcc.bumperCount == bumperCount) {
        return;
    }
    s_bumperOcc.lvl = lvl;
    s_bumperOcc.bumpersPtr = bumpers;
    s_bumperOcc.bumperCount = bumperCount;
    s_bumperOcc.useGrid = false;
    s_bumperOcc.grid.clear();
    if (bumperCount <= 0 || bumpers == nullptr) return;

    int minX = 0x7fffffff, maxX = -0x7fffffff;
    int minL = 0x7fffffff, maxL = -0x7fffffff;
    int minZ = 0x7fffffff, maxZ = -0x7fffffff;
    int validCount = 0;
    for (int i = 0; i < bumperCount; ++i) {
        const uint8_t* b = bumpers[i];
        if (b == nullptr) continue;
        int bx = *reinterpret_cast<const int32_t*>(b + 0x08);
        int bz = *reinterpret_cast<const int32_t*>(b + 0x0c);
        int by = *reinterpret_cast<const int32_t*>(b + 0x10);
        if ((bx % 30) != 0 || (bz % 30) != 0 || (by % 30) != 0) {
            return; // Non-grid-aligned bumper: keep exact linear fallback
        }
        int gx = bx / 30;
        int gz = bz / 30;
        int gl = by / 30 + 1;
        if (gx < minX) minX = gx;
        if (gx > maxX) maxX = gx;
        if (gl < minL) minL = gl;
        if (gl > maxL) maxL = gl;
        if (gz < minZ) minZ = gz;
        if (gz > maxZ) maxZ = gz;
        ++validCount;
    }
    if (validCount == 0) return;
    int64_t dx = static_cast<int64_t>(maxX) - minX + 1;
    int64_t dl = static_cast<int64_t>(maxL) - minL + 1;
    int64_t dz = static_cast<int64_t>(maxZ) - minZ + 1;
    if (dx <= 0 || dl <= 0 || dz <= 0 || dx * dl * dz > 262144) {
        return; // Huge sparse spread: keep exact linear fallback
    }
    s_bumperOcc.minX = minX;
    s_bumperOcc.minL = minL;
    s_bumperOcc.minZ = minZ;
    s_bumperOcc.dimX = static_cast<int>(dx);
    s_bumperOcc.dimL = static_cast<int>(dl);
    s_bumperOcc.dimZ = static_cast<int>(dz);
    s_bumperOcc.grid.assign(static_cast<size_t>(dx * dl * dz), 0u);
    for (int i = 0; i < bumperCount; ++i) {
        const uint8_t* b = bumpers[i];
        if (b == nullptr) continue;
        int gx = *reinterpret_cast<const int32_t*>(b + 0x08) / 30 - minX;
        int gz = *reinterpret_cast<const int32_t*>(b + 0x0c) / 30 - minZ;
        int gl = *reinterpret_cast<const int32_t*>(b + 0x10) / 30 + 1 - minL;
        s_bumperOcc.grid[static_cast<size_t>((gl * s_bumperOcc.dimZ + gz) * s_bumperOcc.dimX + gx)] = 1u;
    }
    s_bumperOcc.useGrid = true;
}

static bool IsLevelCellSolidOrBumper(const uint8_t* lvl, int gx, int layer, int gz) {
    if (lvl == nullptr) return false;
    int sizeX = static_cast<int>(*reinterpret_cast<const int16_t*>(lvl + 0x72));
    int sizeZ = static_cast<int>(*reinterpret_cast<const int16_t*>(lvl + 0x74));
    int heightTiles = static_cast<int>(lvl[0x70]);
    if (gx >= 0 && gx < sizeX && gz >= 0 && gz < sizeZ && layer >= 1 && layer <= heightTiles) {
        uint8_t* const* grid = *reinterpret_cast<uint8_t* const* const*>(lvl + 0x58);
        if (grid != nullptr && grid[layer] != nullptr && grid[layer][gz * sizeX + gx] != 0u) {
            return true;
        }
    }
    EnsureBumperOccCache(lvl);
    if (s_bumperOcc.useGrid) {
        int rx = gx - s_bumperOcc.minX;
        int rl = layer - s_bumperOcc.minL;
        int rz = gz - s_bumperOcc.minZ;
        if (static_cast<unsigned>(rx) < static_cast<unsigned>(s_bumperOcc.dimX)
            && static_cast<unsigned>(rl) < static_cast<unsigned>(s_bumperOcc.dimL)
            && static_cast<unsigned>(rz) < static_cast<unsigned>(s_bumperOcc.dimZ)) {
            return s_bumperOcc.grid[static_cast<size_t>((rl * s_bumperOcc.dimZ + rz) * s_bumperOcc.dimX + rx)] != 0u;
        }
        return false;
    }
    int16_t bumperCount = *reinterpret_cast<const int16_t*>(lvl + 0x0c);
    uint8_t* const* bumpers = *reinterpret_cast<uint8_t* const* const*>(lvl + 0x10);
    if (bumperCount > 0 && bumpers != nullptr) {
        int wantX = gx * 30;
        int wantZ = gz * 30;
        int wantY = (layer - 1) * 30;
        for (int i = 0; i < bumperCount; ++i) {
            const uint8_t* b = bumpers[i];
            if (b == nullptr) continue;
            if (*reinterpret_cast<const int32_t*>(b + 0x08) == wantX
                && *reinterpret_cast<const int32_t*>(b + 0x0c) == wantZ
                && *reinterpret_cast<const int32_t*>(b + 0x10) == wantY) {
                return true;
            }
        }
    }
    return false;
}

AxisPad6 ComputeBumperSidePad(const uint8_t* lvl, const uint8_t* bumper, int sideIdx) {
    AxisPad6 p{};
    if (lvl == nullptr || bumper == nullptr) return p;
    int gx    = *reinterpret_cast<const int32_t*>(bumper + 0x08) / 30;
    int gz    = *reinterpret_cast<const int32_t*>(bumper + 0x0c) / 30;
    int layer = *reinterpret_cast<const int32_t*>(bumper + 0x10) / 30 + 1;
    bool solidAbove = IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz);
    bool solidBelow = IsLevelCellSolidOrBumper(lvl, gx, layer - 1, gz);
    if (sideIdx == 0 || sideIdx == 1) {
        int outX = (sideIdx == 1) ? (gx + 1) : (gx - 1);
        p.posY = solidAbove ? kCutoutSeamPad : 0.0f;
        p.negY = (solidBelow || IsLevelCellSolidOrBumper(lvl, outX, layer - 1, gz)) ? kCutoutSeamPad : 0.0f;
        p.posZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz + 1) ? kCutoutSeamPad : 0.0f;
        p.negZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz - 1) ? kCutoutSeamPad : 0.0f;
    } else if (sideIdx == 2 || sideIdx == 3) {
        int outZ = (sideIdx == 2) ? (gz + 1) : (gz - 1);
        p.posY = solidAbove ? kCutoutSeamPad : 0.0f;
        p.negY = (solidBelow || IsLevelCellSolidOrBumper(lvl, gx, layer - 1, outZ)) ? kCutoutSeamPad : 0.0f;
        p.posX = IsLevelCellSolidOrBumper(lvl, gx + 1, layer, gz) ? kCutoutSeamPad : 0.0f;
        p.negX = IsLevelCellSolidOrBumper(lvl, gx - 1, layer, gz) ? kCutoutSeamPad : 0.0f;
    }
    return p;
}

AxisPad6 ComputeBumperRoofPad(const uint8_t* lvl, const uint8_t* bumper) {
    AxisPad6 p{};
    if (lvl == nullptr || bumper == nullptr) return p;
    int gx    = *reinterpret_cast<const int32_t*>(bumper + 0x08) / 30;
    int gz    = *reinterpret_cast<const int32_t*>(bumper + 0x0c) / 30;
    int layer = *reinterpret_cast<const int32_t*>(bumper + 0x10) / 30 + 1;
    p.negX = (IsLevelCellSolidOrBumper(lvl, gx - 1, layer, gz)
           || IsLevelCellSolidOrBumper(lvl, gx - 1, layer + 1, gz)) ? kCutoutSeamPad : 0.0f;
    p.posX = (IsLevelCellSolidOrBumper(lvl, gx + 1, layer, gz)
           || IsLevelCellSolidOrBumper(lvl, gx + 1, layer + 1, gz)) ? kCutoutSeamPad : 0.0f;
    p.negZ = (IsLevelCellSolidOrBumper(lvl, gx, layer, gz - 1)
           || IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz - 1)) ? kCutoutSeamPad : 0.0f;
    p.posZ = (IsLevelCellSolidOrBumper(lvl, gx, layer, gz + 1)
           || IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz + 1)) ? kCutoutSeamPad : 0.0f;
    return p;
}

void BeginParkedMovingPlatPad(ScopedWorldBoxPad& pad, const uint8_t* plat, int32_t state) {
    if (plat == nullptr || state < 0 || state > 1) return;
    const uint8_t* mpBody = *reinterpret_cast<const uint8_t* const*>(plat + state * 8 + 0x50);
    uint8_t* lvl = GetLevel();
    if (mpBody == nullptr || lvl == nullptr) return;

    float cx = *reinterpret_cast<const float*>(mpBody + 0x30);
    float cy = *reinterpret_cast<const float*>(mpBody + 0x34);
    float cz = *reinterpret_cast<const float*>(mpBody + 0x38);
    float sx = std::fabs(*reinterpret_cast<const float*>(mpBody + 0x48));
    float sy = std::fabs(*reinterpret_cast<const float*>(mpBody + 0x4c));
    float sz = std::fabs(*reinterpret_cast<const float*>(mpBody + 0x50));
    if (sx < 1.0f || sy < 1.0f || sz < 1.0f) return;

    int gx    = static_cast<int>(std::lround((cx - 15.0f) / 30.0f));
    int layer = static_cast<int>(std::lround((cy - 15.0f) / 30.0f)) + 1;
    int gz    = static_cast<int>(std::lround((cz - 15.0f) / 30.0f));
    bool aligned = std::fabs(cx - (static_cast<float>(gx) * 30.0f + 15.0f)) < 0.05f
                && std::fabs(cy - (static_cast<float>(layer - 1) * 30.0f + 15.0f)) < 0.05f
                && std::fabs(cz - (static_cast<float>(gz) * 30.0f + 15.0f)) < 0.05f;
    if (!aligned) return;

    int32_t sizeKind = *reinterpret_cast<const int32_t*>(plat + 0x44);
    AxisPad6 pp{};
    pp.negX = IsLevelCellSolidOrBumper(lvl, gx - 1, layer, gz) ? kCutoutSeamPad : 0.0f;
    pp.posX = IsLevelCellSolidOrBumper(lvl, gx + 1, layer, gz) ? kCutoutSeamPad : 0.0f;
    pp.negZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz - 1) ? kCutoutSeamPad : 0.0f;
    pp.posZ = IsLevelCellSolidOrBumper(lvl, gx, layer, gz + 1) ? kCutoutSeamPad : 0.0f;
    pp.posY = IsLevelCellSolidOrBumper(lvl, gx, layer + 1, gz) ? kCutoutSeamPad : 0.0f;
    pp.negY = (sizeKind != 0 && IsLevelCellSolidOrBumper(lvl, gx, layer - 1, gz)) ? kCutoutSeamPad : 0.0f;
    float y0 = (sizeKind == 0) ? cy : (cy - 0.5f * sy);
    float y1 = cy + 0.5f * sy;
    pad.Begin(cx - 0.5f * sx, cx + 0.5f * sx, y0, y1, cz - 0.5f * sz, cz + 0.5f * sz, pp);
}

struct CachedPlatEdgeSubMesh {
    IDirect3DVertexBuffer9* vb = nullptr;
    uint32_t numVerts = 0;
    uint32_t stride = 0;
    uint32_t uvOff = 0;
    bool appliedCustom = false;
    std::vector<uint8_t> faceKind; // 0=top, 1=left (+Z), 2=right (+X)
    std::vector<float> origU;
    std::vector<float> origV;
};

static IDirect3DDevice9* s_platEdgeCacheDev = nullptr;
static int s_modifiedPlatEdgeCount = 0;
static std::vector<CachedPlatEdgeSubMesh> s_platEdgeSubMeshes;

static void ReadPlatEdgeSubMeshData(CachedPlatEdgeSubMesh& info, const uint8_t* basePtr) {
    info.faceKind.resize(info.numVerts, 0);
    info.origU.resize(info.numVerts);
    info.origV.resize(info.numVerts);
    for (uint32_t i = 0; i < info.numVerts; ++i) {
        const uint8_t* vptr = basePtr + i * info.stride;
        info.origU[i] = *reinterpret_cast<const float*>(vptr + info.uvOff);
        info.origV[i] = *reinterpret_cast<const float*>(vptr + info.uvOff + 4u);
    }
    for (uint32_t t = 0; t + 2 < info.numVerts; t += 3) {
        bool allTop = true;
        bool allLeft = true;
        bool allRight = true;
        for (uint32_t k = 0; k < 3; ++k) {
            const uint8_t* vptr = basePtr + (t + k) * info.stride;
            float vx = *reinterpret_cast<const float*>(vptr + 0u);
            float vy = *reinterpret_cast<const float*>(vptr + 4u);
            float vz = *reinterpret_cast<const float*>(vptr + 8u);
            if (std::fabs(vy - 0.5f) >= 1e-3f) allTop = false;
            if (std::fabs(vz - 0.5f) >= 1e-3f) allLeft = false;
            if (std::fabs(vx - 0.5f) >= 1e-3f) allRight = false;
        }
        uint8_t kind = allTop ? 0u : (allLeft ? 1u : (allRight ? 2u : 0u));
        info.faceKind[t]     = kind;
        info.faceKind[t + 1] = kind;
        info.faceKind[t + 2] = kind;
    }
}

static void SyncMovingPlatEdgeUVs(uint8_t* nodePtr, bool customTheme) {
    if (nodePtr == nullptr) return;
    uint8_t* node = *reinterpret_cast<uint8_t**>(nodePtr);
    while (node != nullptr) {
        using GetMeshFn = uint8_t*(__thiscall*)(void*);
        uint8_t* meshObj = (*reinterpret_cast<GetMeshFn**>(node))[1](node);
        if (meshObj != nullptr) {
            uint8_t* sm = *reinterpret_cast<uint8_t**>(meshObj + 0x1d0);
            uint8_t* smEnd = *reinterpret_cast<uint8_t**>(meshObj + 0x1d4);
            while (sm != nullptr && sm < smEnd) {
                uint8_t* mat = *reinterpret_cast<uint8_t**>(sm + 0x04);
                if (mat != nullptr) {
                    uint8_t** texBegin = *reinterpret_cast<uint8_t***>(mat + 0x0c);
                    uint8_t** texEnd   = *reinterpret_cast<uint8_t***>(mat + 0x10);
                    if (texBegin != nullptr && texBegin < texEnd && texBegin[0] != nullptr) {
                        const uint8_t* tex = texBegin[0];
                        uint32_t h1 = *reinterpret_cast<const uint32_t*>(tex + 0x08);
                        uint32_t h0 = *reinterpret_cast<const uint32_t*>(tex + 0x04);
                        if (h1 == kTexturesFolderHash && h0 == kRainbowCubeHash) {
                            auto* vb = *reinterpret_cast<IDirect3DVertexBuffer9**>(sm + 0xa0);
                            uint32_t flags  = *reinterpret_cast<const uint32_t*>(sm + 0x80);
                            uint32_t stride = *reinterpret_cast<const uint32_t*>(sm + 0x84);
                            const uint8_t* p0 = *reinterpret_cast<const uint8_t* const*>(sm + 0x10);
                            const uint8_t* p1 = *reinterpret_cast<const uint8_t* const*>(sm + 0x14);
                            uint32_t numVerts = (p1 > p0) ? static_cast<uint32_t>((p1 - p0) / 12) : 0;
                            uint32_t uvOff = 12u + ((flags & 1u) ? 12u : 0u) + ((flags & 2u) ? 4u : 0u);
                            if (vb != nullptr && numVerts >= 3 && (numVerts % 3u) == 0 && (flags & 4u) != 0 && uvOff + 8u <= stride) {
                                CachedPlatEdgeSubMesh* entry = nullptr;
                                for (auto& cached : s_platEdgeSubMeshes) {
                                    if (cached.vb == vb && cached.numVerts == numVerts) {
                                        entry = &cached;
                                        break;
                                    }
                                }
                                if (entry == nullptr) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(vb->Lock(0, 0, &ptr, D3DLOCK_READONLY)) && ptr != nullptr) {
                                        CachedPlatEdgeSubMesh info;
                                        info.vb = vb;
                                        info.numVerts = numVerts;
                                        info.stride = stride;
                                        info.uvOff = uvOff;
                                        ReadPlatEdgeSubMeshData(info, static_cast<const uint8_t*>(ptr));
                                        if (info.origU[0] < 0.005f) {
                                            info.appliedCustom = true;
                                            ++s_modifiedPlatEdgeCount;
                                        }
                                        vb->Unlock();
                                        s_platEdgeSubMeshes.push_back(std::move(info));
                                        entry = &s_platEdgeSubMeshes.back();
                                    }
                                }
                                if (entry != nullptr && entry->appliedCustom != customTheme) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(entry->vb->Lock(0, 0, &ptr, 0)) && ptr != nullptr) {
                                        uint8_t* basePtr = static_cast<uint8_t*>(ptr);
                                        for (uint32_t i = 0; i < entry->numVerts; ++i) {
                                            float outU = entry->origU[i];
                                            float outV = entry->origV[i];
                                            if (customTheme) {
                                                uint8_t kind = entry->faceKind[i];
                                                outU = 0.5f / 256.0f;
                                                outV = (kind == 0u) ? 0.16f : ((kind == 1u) ? 0.50f : 0.84f);
                                            }
                                            *reinterpret_cast<float*>(basePtr + i * entry->stride + entry->uvOff)      = outU;
                                            *reinterpret_cast<float*>(basePtr + i * entry->stride + entry->uvOff + 4u) = outV;
                                        }
                                        entry->vb->Unlock();
                                        bool wasCustom = entry->appliedCustom;
                                        entry->appliedCustom = customTheme;
                                        if (customTheme && !wasCustom) {
                                            ++s_modifiedPlatEdgeCount;
                                        } else if (!customTheme && wasCustom && s_modifiedPlatEdgeCount > 0) {
                                            --s_modifiedPlatEdgeCount;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        SyncMovingPlatEdgeUVs(node + 0xec, customTheme);
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
}

struct MovingPlatDepthPlan {
    bool skip = false;
    uint8_t layer = 0;
};

struct MovingPlatEntry {
    uint16_t index = 0;
    uint8_t valid = 0;
    uint8_t state = 0;
    int32_t sizeKind = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;
    float hx = 0.0f, hy = 0.0f, hz = 0.0f;
};

static std::vector<MovingPlatDepthPlan> s_mpDepthPlan;
static std::vector<MovingPlatEntry>     s_mpEntries;
static std::vector<uint16_t>            s_mpOrder;
static std::vector<uint16_t>            s_mpKept;
static uint8_t*                         s_mpPlanLevel = nullptr;
static int                              s_mpRenderCursor = 0;

static void PrepareMovingPlatformDepthPlan(uint8_t* lvl) {
    int16_t count = *reinterpret_cast<const int16_t*>(lvl + 0x04);
    uint8_t** arr = *reinterpret_cast<uint8_t***>(lvl + 0x08);
    if (count <= 0 || arr == nullptr) {
        s_mpDepthPlan.clear();
        s_mpPlanLevel = lvl;
        s_mpRenderCursor = 0;
        return;
    }

    const size_t n = static_cast<size_t>(count);
    s_mpDepthPlan.assign(n, MovingPlatDepthPlan{});
    s_mpEntries.resize(n);
    s_mpOrder.resize(n);
    s_mpKept.clear();
    if (s_mpKept.capacity() < n) {
        s_mpKept.reserve(n);
    }

    for (int i = 0; i < count; ++i) {
        const size_t idx = static_cast<size_t>(i);
        s_mpOrder[idx] = static_cast<uint16_t>(i);
        MovingPlatEntry& e = s_mpEntries[idx];
        e = MovingPlatEntry{};
        e.index = static_cast<uint16_t>(i);

        uint8_t* plat = arr[i];
        if (plat == nullptr) continue;
        int32_t st = *reinterpret_cast<const int32_t*>(plat + 0x6c);
        if (st != 0 && st != 1) continue;
        const uint8_t* bodyModel = *reinterpret_cast<const uint8_t* const*>(plat + st * 8 + 0x50);
        if (bodyModel == nullptr) continue;

        e.valid = 1;
        e.state = static_cast<uint8_t>(st);
        e.sizeKind = *reinterpret_cast<const int32_t*>(plat + 0x44);
        e.x = *reinterpret_cast<const float*>(bodyModel + 0x30);
        e.y = *reinterpret_cast<const float*>(bodyModel + 0x34);
        e.z = *reinterpret_cast<const float*>(bodyModel + 0x38);
        e.sx = *reinterpret_cast<const float*>(bodyModel + 0x48);
        e.sy = *reinterpret_cast<const float*>(bodyModel + 0x4c);
        e.sz = *reinterpret_cast<const float*>(bodyModel + 0x50);
        e.hx = std::fabs(e.sx) * 0.5f;
        e.hy = std::fabs(e.sy) * 0.5f;
        e.hz = std::fabs(e.sz) * 0.5f;
    }

    // Active platforms (rainbow edges) take visual precedence over inactive ones, then earlier index.
    bool hasMixedStates = false;
    uint8_t firstState = s_mpEntries[0].state;
    for (size_t i = 1; i < n; ++i) {
        if (s_mpEntries[i].state != firstState) {
            hasMixedStates = true;
            break;
        }
    }
    if (hasMixedStates) {
        std::sort(s_mpOrder.begin(), s_mpOrder.end(), [](uint16_t a, uint16_t b) {
            const uint8_t sa = s_mpEntries[a].state;
            const uint8_t sb = s_mpEntries[b].state;
            if (sa != sb) return sa > sb;
            return a < b;
        });
    }

    for (uint16_t idx : s_mpOrder) {
        const MovingPlatEntry& a = s_mpEntries[idx];
        if (!a.valid) continue;

        bool skip = false;
        uint32_t usedMask = 0;
        for (uint16_t prev : s_mpKept) {
            const MovingPlatEntry& b = s_mpEntries[prev];
            float dx = std::fabs(a.x - b.x);
            if (dx >= (a.hx + b.hx) - 0.05f) continue;
            float dy = std::fabs(a.y - b.y);
            if (dy >= (a.hy + b.hy) - 0.05f) continue;
            float dz = std::fabs(a.z - b.z);
            if (dz >= (a.hz + b.hz) - 0.05f) continue;

            if (dx < 0.05f && dy < 0.05f && dz < 0.05f
                && a.sizeKind == b.sizeKind
                && std::fabs(a.sx - b.sx) < 0.05f
                && std::fabs(a.sy - b.sy) < 0.05f
                && std::fabs(a.sz - b.sz) < 0.05f) {
                skip = true;
                break;
            }
            usedMask |= (1u << s_mpDepthPlan[prev].layer);
        }

        if (skip) {
            s_mpDepthPlan[idx].skip = true;
            continue;
        }

        uint8_t layer = 0;
        while (layer < kMaxOverlapLayer && (usedMask & (1u << layer)) != 0u) {
            ++layer;
        }
        s_mpDepthPlan[idx].layer = layer;
        s_mpKept.push_back(idx);
    }

    s_mpPlanLevel = lvl;
    s_mpRenderCursor = 0;
}

static MovingPlatDepthPlan ResolveMovingPlatformDepthPlan(uint8_t* plat) {
    uint8_t* lvl = GetLevel();
    if (lvl == nullptr || plat == nullptr) return {};
    int16_t count = *reinterpret_cast<const int16_t*>(lvl + 0x04);
    uint8_t** arr = *reinterpret_cast<uint8_t***>(lvl + 0x08);
    if (count <= 0 || arr == nullptr) return {};

    if (plat == arr[0] || lvl != s_mpPlanLevel || static_cast<int>(s_mpDepthPlan.size()) != count) {
        PrepareMovingPlatformDepthPlan(lvl);
    }

    int idx = -1;
    if (s_mpRenderCursor >= 0 && s_mpRenderCursor < count && arr[s_mpRenderCursor] == plat) {
        idx = s_mpRenderCursor;
        ++s_mpRenderCursor;
    } else {
        for (int i = 0; i < count; ++i) {
            if (arr[i] == plat) {
                idx = i;
                s_mpRenderCursor = i + 1;
                break;
            }
        }
    }
    if (idx < 0 || static_cast<size_t>(idx) >= s_mpDepthPlan.size()) return {};
    return s_mpDepthPlan[static_cast<size_t>(idx)];
}

static void __fastcall Hook_MovingPlatformRender(uint8_t* plat) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x483fd0);
    MotionBlurEntityScope mbScope(plat, true);
    if (plat == nullptr) {
        orig(plat);
        return;
    }

    IDirect3DDevice9* curDev = g_cachedDev;
    if (curDev != s_platEdgeCacheDev) {
        s_platEdgeSubMeshes.clear();
        s_platEdgeCacheDev = curDev;
        s_modifiedPlatEdgeCount = 0;
    }

    const CustomThemeSettings eff = GetEffectiveTheme();
    uint8_t bodyStyle = eff.movingPlatforms;
    uint8_t borderStyle = eff.platformBorders;

    MovingPlatDepthPlan plan = ResolveMovingPlatformDepthPlan(plat);
    if (plan.skip) {
        if (borderStyle == 0u && s_modifiedPlatEdgeCount > 0) {
            uint8_t* edgeModel = *reinterpret_cast<uint8_t**>(plat + 0x60);
            if (edgeModel != nullptr) {
                SyncMovingPlatEdgeUVs(edgeModel, false);
            }
        }
        return;
    }

    float bias = static_cast<float>(1u + plan.layer) * kPlatformDepthBiasStep;
    ScopedDepthBias depthGuard(GetD3DDevice(), bias);

    int32_t state = *reinterpret_cast<const int32_t*>(plat + 0x6c);
    ScopedWorldBoxPad platPad;
    BeginParkedMovingPlatPad(platPad, plat, state);

    if (bodyStyle == 0u && borderStyle == 0u && eff.terrain == 0u && eff.wallGradient == 0u) {
        if (s_modifiedPlatEdgeCount > 0) {
            uint8_t* edgeModel = *reinterpret_cast<uint8_t**>(plat + 0x60);
            if (edgeModel != nullptr) {
                SyncMovingPlatEdgeUVs(edgeModel, false);
            }
        }
        int32_t origTick = *reinterpret_cast<int32_t*>(plat + 0x68);
        *reinterpret_cast<int32_t*>(plat + 0x68) = origTick + static_cast<int32_t>(std::floor(GetPauseExtraTicks()));
        orig(plat);
        *reinterpret_cast<int32_t*>(plat + 0x68) = origTick;
        return;
    }

    using DrawMeshFn   = void(__thiscall*)(void*, int);
    using SetUvMatFn   = void(__cdecl*)(void*, const float*);

    if (state >= 0 && state <= 1) {
        uint8_t* bodyModel = *reinterpret_cast<uint8_t**>(plat + state * 8 + 0x50);
        if (bodyModel != nullptr) {
            double yVal = static_cast<double>(*reinterpret_cast<const float*>(bodyModel + 0x34))
                        - *reinterpret_cast<const double*>(0x585020);
            int yInt = static_cast<int>(yVal);
            const bool needPlatTexFlush = (bodyStyle != eff.terrain) || (bodyStyle == 2u) || IsGraphicsPreviewActive();
            if (needPlatTexFlush) OnColorThemeChanged();
            g_wallDrawTarget = WALL_TARGET_MOVING_PLAT;
            Hook_SetHeightUV(bodyModel, yInt);
            reinterpret_cast<DrawMeshFn>(0x421460)(bodyModel, 0);
            g_wallDrawTarget = WALL_TARGET_TERRAIN;
            if (needPlatTexFlush) OnColorThemeChanged();
        }
    }

    uint8_t* edgeModel = *reinterpret_cast<uint8_t**>(plat + 0x60);
    if (state == 1 && edgeModel != nullptr) {
        int32_t animTick = *reinterpret_cast<const int32_t*>(plat + 0x68);
        if (borderStyle == 0u) {
            if (s_modifiedPlatEdgeCount > 0) {
                SyncMovingPlatEdgeUVs(edgeModel, false);
            }
            int32_t visTick = animTick + static_cast<int32_t>(std::floor(GetPauseExtraTicks()));
            reinterpret_cast<void(__cdecl*)(void*, int32_t, int)>(0x495c50)(edgeModel, visTick, 0xd);
            reinterpret_cast<DrawMeshFn>(0x421460)(edgeModel, 0);
        } else {
            SyncMovingPlatEdgeUVs(edgeModel, true);

            float visTick = GetVisualEntityTick(GetWorldScreen(), animTick);
            float ticksPerColor = (borderStyle == 2u) ? 2.7f : 1.0f;
            float phase = std::fmod(visTick / (9.0f * ticksPerColor), 1.0f);
            if (phase < 0.0f) phase += 1.0f;

            float mat[16] = {
                1.0f, 0.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f, 0.0f,
                phase, 0.0f, 1.0f, 0.0f,
                phase, 0.0f, 0.0f, 1.0f
            };
            reinterpret_cast<SetUvMatFn>(0x495a70)(edgeModel, mat);

            OnColorThemeChanged();
            g_inMovingPlatEdgeRender = true;
            reinterpret_cast<DrawMeshFn>(0x421460)(edgeModel, 0);
            g_inMovingPlatEdgeRender = false;
            OnColorThemeChanged();
        }
    }
}

static bool IsSwitchTexHash(uint32_t hash0) {
    return hash0 == 0x301C8879u || hash0 == 0xB2446CF3u;
}

struct CachedSwitchSubMesh {
    IDirect3DVertexBuffer9* vb = nullptr;
    uint32_t numVerts = 0;
    uint32_t stride = 0;
    uint32_t colorOff = 0;
    uint8_t appliedTheme = 0;
    bool hasSideVerts = false;
    std::vector<uint8_t> faceKind; // 0=top/other, 1=left (+Z), 2=right (+X)
    std::vector<uint32_t> origColors;
};

static IDirect3DDevice9* s_switchCacheDev = nullptr;
static int s_modifiedSwitchCount = 0;
static std::vector<CachedSwitchSubMesh> s_switchSubMeshes;

static void SyncSwitchModelVertexColors(uint8_t* nodePtr, uint8_t targetTheme) {
    if (nodePtr == nullptr) return;
    uint8_t* node = *reinterpret_cast<uint8_t**>(nodePtr);
    while (node != nullptr) {
        using GetMeshFn = uint8_t*(__thiscall*)(void*);
        uint8_t* meshObj = (*reinterpret_cast<GetMeshFn**>(node))[1](node);
        if (meshObj != nullptr) {
            uint8_t* sm = *reinterpret_cast<uint8_t**>(meshObj + 0x1d0);
            uint8_t* smEnd = *reinterpret_cast<uint8_t**>(meshObj + 0x1d4);
            while (sm != nullptr && sm < smEnd) {
                uint8_t* mat = *reinterpret_cast<uint8_t**>(sm + 0x04);
                if (mat != nullptr) {
                    uint8_t** texBegin = *reinterpret_cast<uint8_t***>(mat + 0x0c);
                    uint8_t** texEnd   = *reinterpret_cast<uint8_t***>(mat + 0x10);
                    if (texBegin != nullptr && texBegin < texEnd && texBegin[0] != nullptr) {
                        const uint8_t* tex = texBegin[0];
                        uint32_t h1 = *reinterpret_cast<const uint32_t*>(tex + 0x08);
                        uint32_t h0 = *reinterpret_cast<const uint32_t*>(tex + 0x04);
                        if (h1 == kTexturesFolderHash && IsSwitchTexHash(h0)) {
                            auto* vb = *reinterpret_cast<IDirect3DVertexBuffer9**>(sm + 0xa0);
                            uint32_t flags  = *reinterpret_cast<const uint32_t*>(sm + 0x80);
                            uint32_t stride = *reinterpret_cast<const uint32_t*>(sm + 0x84);
                            const uint8_t* p0 = *reinterpret_cast<const uint8_t* const*>(sm + 0x10);
                            const uint8_t* p1 = *reinterpret_cast<const uint8_t* const*>(sm + 0x14);
                            uint32_t numVerts = (p1 > p0) ? static_cast<uint32_t>((p1 - p0) / 12) : 0;
                            constexpr uint32_t colorOff = 24u;
                            if (vb != nullptr && numVerts > 0 && (flags & 3u) == 3u && stride >= 28u) {
                                CachedSwitchSubMesh* entry = nullptr;
                                for (auto& cached : s_switchSubMeshes) {
                                    if (cached.vb == vb && cached.numVerts == numVerts) {
                                        entry = &cached;
                                        break;
                                    }
                                }
                                if (entry == nullptr) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(vb->Lock(0, 0, &ptr, D3DLOCK_READONLY)) && ptr != nullptr) {
                                        CachedSwitchSubMesh info;
                                        info.vb = vb;
                                        info.numVerts = numVerts;
                                        info.stride = stride;
                                        info.colorOff = colorOff;
                                        info.faceKind.resize(numVerts);
                                        info.origColors.resize(numVerts);
                                        uint8_t initialApplied = 0;
                                        const uint8_t* basePtr = static_cast<const uint8_t*>(ptr);
                                        for (uint32_t i = 0; i < numVerts; ++i) {
                                            const uint8_t* vptr = basePtr + i * stride;
                                            float nx = *reinterpret_cast<const float*>(vptr + 12u);
                                            float nz = *reinterpret_cast<const float*>(vptr + 20u);
                                            uint32_t col = *reinterpret_cast<const uint32_t*>(vptr + colorOff);
                                            uint8_t kind = 0;
                                            if (nz > 0.5f) {
                                                kind = 1;
                                            } else if (nx > 0.5f) {
                                                kind = 2;
                                            }
                                            info.faceKind[i] = kind;
                                            if (kind == 1 || kind == 2) {
                                                info.hasSideVerts = true;
                                            }
                                            if (kind == 1 && col == kAndroidSwitchLeftVCol) {
                                                info.origColors[i] = kPcSwitchLeftVCol;
                                                initialApplied = 1u;
                                            } else if (kind == 2 && col == kAndroidSwitchRightVCol) {
                                                info.origColors[i] = kPcSwitchRightVCol;
                                                initialApplied = 1u;
                                            } else if (kind == 1 && col == kJavaSwitchLeftVCol) {
                                                info.origColors[i] = kPcSwitchLeftVCol;
                                                initialApplied = 2u;
                                            } else if (kind == 2 && col == kJavaSwitchRightVCol) {
                                                info.origColors[i] = kPcSwitchRightVCol;
                                                initialApplied = 2u;
                                            } else {
                                                info.origColors[i] = col;
                                            }
                                        }
                                        vb->Unlock();
                                        info.appliedTheme = initialApplied;
                                        if (initialApplied != 0u) {
                                            ++s_modifiedSwitchCount;
                                        }
                                        s_switchSubMeshes.push_back(std::move(info));
                                        entry = &s_switchSubMeshes.back();
                                    }
                                }
                                if (entry != nullptr && entry->hasSideVerts && entry->appliedTheme != targetTheme) {
                                    void* ptr = nullptr;
                                    if (SUCCEEDED(entry->vb->Lock(0, 0, &ptr, 0)) && ptr != nullptr) {
                                        uint8_t* basePtr = static_cast<uint8_t*>(ptr);
                                        for (uint32_t i = 0; i < entry->numVerts; ++i) {
                                            uint8_t kind = entry->faceKind[i];
                                            uint32_t outCol = entry->origColors[i];
                                            if (targetTheme == 1u) {
                                                if (kind == 1) outCol = kAndroidSwitchLeftVCol;
                                                else if (kind == 2) outCol = kAndroidSwitchRightVCol;
                                            } else if (targetTheme == 2u) {
                                                if (kind == 1) outCol = kJavaSwitchLeftVCol;
                                                else if (kind == 2) outCol = kJavaSwitchRightVCol;
                                            }
                                            *reinterpret_cast<uint32_t*>(basePtr + i * entry->stride + entry->colorOff) = outCol;
                                        }
                                        entry->vb->Unlock();
                                        uint8_t prevApplied = entry->appliedTheme;
                                        entry->appliedTheme = targetTheme;
                                        if (targetTheme != 0u && prevApplied == 0u) {
                                            ++s_modifiedSwitchCount;
                                        } else if (targetTheme == 0u && prevApplied != 0u && s_modifiedSwitchCount > 0) {
                                            --s_modifiedSwitchCount;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        SyncSwitchModelVertexColors(node + 0xec, targetTheme);
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
}

static void __fastcall Hook_SwitchRender(uint8_t* sw) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x485c30);
    MotionBlurEntityScope mbScope(sw, true);
    if (sw == nullptr) {
        orig(sw);
        return;
    }

    IDirect3DDevice9* curDev = g_cachedDev;
    if (curDev != s_switchCacheDev) {
        s_switchSubMeshes.clear();
        s_switchCacheDev = curDev;
        s_modifiedSwitchCount = 0;
    }

    uint8_t targetTheme = GetEffectiveTheme().switches;
    if (targetTheme == 0u && s_modifiedSwitchCount == 0) {
        orig(sw);
        return;
    }

    uint8_t* model = *reinterpret_cast<uint8_t**>(sw + 0x30);
    if (model != nullptr) {
        SyncSwitchModelVertexColors(model, targetTheme);
    }
    orig(sw);
}

struct SavedHoloTexMatAnim {
    uint8_t* entry;
    void*    savedAnim;
};

static void ApplyHoloSwitchSmoothUV(
    uint8_t* nodePtr, float phase,
    SavedHoloTexMatAnim* saved, int& savedCount, int maxSaved
) {
    if (nodePtr == nullptr) return;
    uint8_t* node = *reinterpret_cast<uint8_t**>(nodePtr);
    while (node != nullptr) {
        using GetMeshFn = uint8_t*(__thiscall*)(void*);
        uint8_t* meshObj = (*reinterpret_cast<GetMeshFn**>(node))[1](node);
        if (meshObj != nullptr) {
            uint8_t* sm = *reinterpret_cast<uint8_t**>(meshObj + 0x1d0);
            uint8_t* smEnd = *reinterpret_cast<uint8_t**>(meshObj + 0x1d4);
            while (sm != nullptr && sm < smEnd) {
                uint8_t* mat = *reinterpret_cast<uint8_t**>(sm + 0x04);
                if (mat != nullptr) {
                    uint8_t** texBegin = *reinterpret_cast<uint8_t***>(mat + 0x0c);
                    uint8_t** texEnd   = *reinterpret_cast<uint8_t***>(mat + 0x10);
                    if (texBegin != nullptr && texBegin < texEnd && texBegin[0] != nullptr) {
                        const uint8_t* tex = texBegin[0];
                        uint32_t h1 = *reinterpret_cast<const uint32_t*>(tex + 0x08);
                        uint32_t h0 = *reinterpret_cast<const uint32_t*>(tex + 0x04);
                        if (h1 == kTexturesFolderHash && h0 == kRainbowCubeHash) {
                            uint8_t* tm = *reinterpret_cast<uint8_t**>(mat + 0x2c);
                            uint8_t* tmEnd = *reinterpret_cast<uint8_t**>(mat + 0x30);
                            while (tm != nullptr && tm < tmEnd) {
                                if (savedCount < maxSaved) {
                                    saved[savedCount++] = {
                                        tm,
                                        *reinterpret_cast<void**>(tm + 0x40)
                                    };
                                }
                                *reinterpret_cast<void**>(tm + 0x40) = nullptr;
                                float uvMat[16] = {
                                    1.0f, 0.0f, 0.0f, 0.0f,
                                    0.0f, 1.0f, 0.0f, 0.0f,
                                    phase, 0.0f, 1.0f, 0.0f,
                                    phase, 0.0f, 0.0f, 1.0f
                                };
                                std::memcpy(tm, uvMat, sizeof(uvMat));
                                tm += 0x48;
                            }
                        }
                    }
                }
                sm += 0xa8;
            }
        }
        ApplyHoloSwitchSmoothUV(node + 0xec, phase, saved, savedCount, maxSaved);
        node = *reinterpret_cast<uint8_t**>(node + 0xf4);
    }
}

static void __fastcall Hook_HoloSwitchRender(uint8_t* holo) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x486150);
    MotionBlurEntityScope mbScope(holo, false);
    if (holo == nullptr) {
        orig(holo);
        return;
    }

    uint8_t holoStyle = GetEffectiveTheme().hintTile;
    uint8_t* ws = *reinterpret_cast<uint8_t**>(0x5f9064);
    float smoothFrame = (ws != nullptr) ? GetVisualWsFrame(ws) : 0.0f;
    float phase = 0.0f;
    if (holoStyle == 0u) {
        // PC: 13 pastel colors over 65 ticks (5 ticks/color, matching holoswitch.ema)
        phase = std::fmod(smoothFrame / 65.0f, 1.0f);
        if (phase < 0.0f) phase += 1.0f;
    } else if (holoStyle == 1u) {
        // Android: max(0, ((tick / 2) % (8 + 2)) - 2) @ 30 Hz (20 ticks total: 4-tick #78a8e8 hold + 16-tick 8-color sweep)
        float step = std::fmod(smoothFrame / 2.0f, 10.0f);
        if (step < 0.0f) step += 10.0f;
        phase = (step > 2.0f) ? ((step - 2.0f) / 8.0f) : 0.0f;
    } else {
        // Java: max(0, ((as / 2) % (4 + 2)) - 2) @ 22 Hz (12 Java ticks = 16.36 PC ticks: 2-step #78a8e8 hold + 4-step 4-color sweep)
        constexpr float kJavaStepTicks = 2.0f * 30.0f / 22.0f;
        float step = std::fmod(smoothFrame / kJavaStepTicks, 6.0f);
        if (step < 0.0f) step += 6.0f;
        phase = (step > 2.0f) ? ((step - 2.0f) / 4.0f) : 0.0f;
    }
    // Compensate for holoswitch.rmdl vertex U midpoint (~0.0342) so phase=0 samples exact color[0]
    constexpr float kHoloSwitchBaseU = 0.0342f;
    phase = std::fmod(phase - kHoloSwitchBaseU, 1.0f);
    if (phase < 0.0f) phase += 1.0f;

    SavedHoloTexMatAnim saved[16]{};
    int savedCount = 0;
    uint8_t* model = *reinterpret_cast<uint8_t**>(holo + 0x28);
    if (model != nullptr) {
        ApplyHoloSwitchSmoothUV(model, phase, saved, savedCount, 16);
    }

    OnColorThemeChanged();
    g_inHoloSwitchRender = true;
    orig(holo);
    g_inHoloSwitchRender = false;
    OnColorThemeChanged();

    for (int i = 0; i < savedCount; ++i) {
        *reinterpret_cast<void**>(saved[i].entry + 0x40) = saved[i].savedAnim;
    }
}

static void EmitTopQuad(
    BumperFlashVert* out, float x0, float x1, float z0, float z1, float y, D3DCOLOR col
) {
    out[0] = {x0, y, z0, col};
    out[1] = {x1, y, z0, col};
    out[2] = {x1, y, z1, col};
    out[3] = {x0, y, z0, col};
    out[4] = {x1, y, z1, col};
    out[5] = {x0, y, z1, col};
}

static int EmitTopRing(
    BumperFlashVert* out, float cx, float cz, float y, float halfOuter, float halfInner, D3DCOLOR col
) {
    if (halfInner <= 0.001f) {
        EmitTopQuad(out, cx - halfOuter, cx + halfOuter, cz - halfOuter, cz + halfOuter, y, col);
        return 6;
    }
    const float ox[4] = {cx - halfOuter, cx + halfOuter, cx + halfOuter, cx - halfOuter};
    const float oz[4] = {cz - halfOuter, cz - halfOuter, cz + halfOuter, cz + halfOuter};
    const float ix[4] = {cx - halfInner, cx + halfInner, cx + halfInner, cx - halfInner};
    const float iz[4] = {cz - halfInner, cz - halfInner, cz + halfInner, cz + halfInner};
    for (int k = 0; k < 4; ++k) {
        int kn = (k + 1) & 3;
        BumperFlashVert* dst = out + k * 6;
        dst[0] = {ox[k],  y, oz[k],  col};
        dst[1] = {ox[kn], y, oz[kn], col};
        dst[2] = {ix[kn], y, iz[kn], col};
        dst[3] = {ox[k],  y, oz[k],  col};
        dst[4] = {ix[kn], y, iz[kn], col};
        dst[5] = {ix[k],  y, iz[k],  col};
    }
    return 24;
}

static void RenderMobileShrinker(
    IDirect3DDevice9* dev, const uint8_t* shrinker, const uint8_t* lvl, const uint8_t* ws
) {
    float cx   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x04)) + 15.0f;
    float cz   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x08)) + 15.0f;
    float topY = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x0c)) + 0.03f;
    bool isToBig = (*reinterpret_cast<const int32_t*>(shrinker + 0x14) != 0);

    float smoothFrame = (ws != nullptr) ? GetVisualWsFrame(ws) : 0.0f;
    float u = std::fmod(smoothFrame, 50.0f) / 50.0f;
    if (u < 0.0f) u += 1.0f;
    float raw = isToBig ? u : (1.0f - u);
    float s1 = (std::max)(raw * 1.1f, 0.3f);

    float alpha = 1.0f;
    float scale = s1;
    if (s1 > 1.0f) {
        alpha = std::clamp((1.1f - s1) / 0.1f, 0.0f, 1.0f);
        scale = 1.0f;
    } else if (s1 < 0.4f) {
        alpha = std::clamp((s1 - 0.3f) / 0.1f, 0.0f, 1.0f);
    }
    int alphaByte = std::clamp(static_cast<int>(std::lround(alpha * 255.0f)), 0, 255);
    if (alphaByte <= 0) return;

    uint8_t themeIdx = (lvl != nullptr) ? (lvl[0x6c] & 3u) : 0u;
    float cPhase = std::fmod(smoothFrame, 9.0f);
    if (cPhase < 0.0f) cPhase += 9.0f;
    int i0 = static_cast<int>(cPhase) % 9;
    int i1 = (i0 + 1) % 9;
    float frac = cPhase - std::floor(cPhase);
    Rgb8 rgb = LerpRgb8(kAndroidPlatEdgePalette[themeIdx][i0][1], kAndroidPlatEdgePalette[themeIdx][i1][1], frac);
    D3DCOLOR col = PackArgb(static_cast<uint8_t>(alphaByte), rgb);

    float halfOuter = scale * 15.0f + 0.002f;
    float thick = scale * 4.0f + 1.0f;
    float halfInner = (std::max)(0.0f, halfOuter - thick);

    BumperFlashVert verts[24];
    int vertCount = EmitTopRing(verts, cx, cz, topY, halfOuter, halfInner, col);
    ScopedBumperFlashD3DState guard(dev);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vertCount / 3), verts, sizeof(BumperFlashVert));
}

static void RenderJavaShrinker(IDirect3DDevice9* dev, const uint8_t* shrinker, const uint8_t* ws) {
    float cx   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x04)) + 15.0f;
    float cz   = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x08)) + 15.0f;
    float topY = static_cast<float>(*reinterpret_cast<const int32_t*>(shrinker + 0x0c)) + 0.03f;
    bool isToBig = (*reinterpret_cast<const int32_t*>(shrinker + 0x14) != 0);

    constexpr float kJavaFullHalf = 15.002f;
    constexpr float kJavaCoreHalf = kJavaFullHalf * (14.0f / 50.0f);
    static const Rgb8 kJavaShrinkerDark = {0x00, 0x1d, 0x54};
    static const Rgb8 kJavaShrinkerMid  = {0x37, 0x62, 0x8b};
    static const Rgb8 kJavaFlashOuter[4] = {
        {0x88, 0xaf, 0xbf}, {0x6d, 0x98, 0xaf}, {0x52, 0x81, 0x9f}, {0x1c, 0x42, 0x76}
    };
    static const Rgb8 kJavaFlashInner[4] = {
        {0x37, 0x62, 0x8b}, {0x29, 0x52, 0x80}, {0x1c, 0x42, 0x76}, {0x00, 0x22, 0x61}
    };
    static const float kJavaShrinkScales[5] = {
        42.0f / 50.0f, 36.0f / 50.0f, 30.0f / 50.0f, 22.0f / 50.0f, 14.0f / 50.0f
    };

    float smoothFrame = (ws != nullptr) ? GetVisualWsFrame(ws) : 0.0f;
    float t = std::fmod(smoothFrame * (22.0f / 30.0f), 22.0f);
    if (t < 0.0f) t += 22.0f;
    float tEff = isToBig ? (22.0f - t) : t;
    if (tEff >= 22.0f) tEff -= 22.0f;

    BumperFlashVert verts[30];
    int vertCount = 0;
    if (tEff < 4.0f) {
        EmitTopQuad(
            verts, cx - kJavaFullHalf, cx + kJavaFullHalf, cz - kJavaFullHalf, cz + kJavaFullHalf,
            topY, PackArgb(0xffu, kJavaShrinkerDark)
        );
        vertCount = 6;
    } else if (tEff < 14.0f) {
        float pos = ((tEff - 4.0f) / 10.0f) * 4.0f;
        int idx = std::clamp(static_cast<int>(pos), 0, 3);
        float frac = std::clamp(pos - static_cast<float>(idx), 0.0f, 1.0f);
        float sc = kJavaShrinkScales[idx] + (kJavaShrinkScales[idx + 1] - kJavaShrinkScales[idx]) * frac;
        float h = sc * kJavaFullHalf;
        EmitTopQuad(verts, cx - h, cx + h, cz - h, cz + h, topY, PackArgb(0xffu, kJavaShrinkerMid));
        vertCount = 6;
    } else {
        float pos = ((tEff - 14.0f) / 8.0f) * 3.0f;
        int idx = std::clamp(static_cast<int>(pos), 0, 2);
        float frac = std::clamp(pos - static_cast<float>(idx), 0.0f, 1.0f);
        D3DCOLOR cOuter = PackArgb(0xffu, LerpRgb8(kJavaFlashOuter[idx], kJavaFlashOuter[idx + 1], frac));
        D3DCOLOR cInner = PackArgb(0xffu, LerpRgb8(kJavaFlashInner[idx], kJavaFlashInner[idx + 1], frac));
        vertCount = EmitTopRing(verts, cx, cz, topY, kJavaFullHalf, kJavaCoreHalf, cOuter);
        EmitTopQuad(
            verts + vertCount, cx - kJavaCoreHalf, cx + kJavaCoreHalf, cz - kJavaCoreHalf, cz + kJavaCoreHalf,
            topY, cInner
        );
        vertCount += 6;
    }

    ScopedBumperFlashD3DState guard(dev);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vertCount / 3), verts, sizeof(BumperFlashVert));
}

static void SyncShrinkerNodeTimer(const uint8_t* shrinker) {
    if (shrinker == nullptr) return;
    uint8_t* model = *reinterpret_cast<uint8_t* const*>(shrinker + 0x18);
    if (model == nullptr) return;
    uint8_t* rootNode = *reinterpret_cast<uint8_t* const*>(model + 0x00);
    if (rootNode == nullptr) return;
    rootNode[0x1ad] = 0; // clear Node::updateTimer updated-this-frame guard (0x42539d / 0x425721)
    uint8_t* nodeTimer = *reinterpret_cast<uint8_t* const*>(rootNode + 0xdc);
    if (nodeTimer != nullptr) {
        *reinterpret_cast<float*>(nodeTimer + 0x10) = *reinterpret_cast<const float*>(model + 0x20);
    }
}

static void __fastcall Hook_ShrinkerRender(uint8_t* shrinker) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x486f50);
    MotionBlurEntityScope mbScope(shrinker, false);
    if (shrinker != nullptr) {
        SyncShrinkerNodeTimer(shrinker);
    }
    uint8_t shrinkerStyle = GetEffectiveTheme().shrinkers;
    if (shrinkerStyle == 0u || shrinker == nullptr) {
        orig(shrinker);
        return;
    }
    if (shrinker[0x10] == 0) return;

    const uint8_t* model = *reinterpret_cast<const uint8_t* const*>(shrinker + 0x18);
    if (model != nullptr && ((*reinterpret_cast<const uint32_t*>(model + 0x2c) & 0x800u) != 0u)) {
        return;
    }

    IDirect3DDevice9* dev = GetD3DDevice();
    if (dev == nullptr) {
        orig(shrinker);
        return;
    }

    uint8_t* ws = GetWorldScreen();
    if (shrinkerStyle == 1u) {
        RenderMobileShrinker(dev, shrinker, GetLevel(), ws);
    } else {
        RenderJavaShrinker(dev, shrinker, ws);
    }
}

static void __fastcall Hook_FallingPlatformRender(uint8_t* plat) {
    using OrigFn = void(__thiscall*)(void*);
    auto orig = reinterpret_cast<OrigFn>(0x486b20);
    MotionBlurEntityScope mbScope(plat, true);
    if (plat == nullptr) {
        orig(plat);
        return;
    }

    ScopedDepthBias depthGuard(GetD3DDevice(), kFallingPlatformDepthBias);
    if (GetEffectiveTheme().fallingPlatforms != 1u) {
        orig(plat);
        return;
    }

    int hTiles = GetLevelHeightTiles();
    float H = (static_cast<float>(hTiles) - 0.5f) * 30.0f;
    if (H < 30.0f) H = 30.0f;
    int32_t y = *reinterpret_cast<const int32_t*>(plat + 0x0c);
    float t = std::clamp(1.0f - (static_cast<float>(y) + 13.0f) / H, 0.0f, 1.0f);
    int bucket = std::clamp(static_cast<int>(std::lround(t * 15.0f)), 0, 15);

    OnColorThemeChanged();
    g_mobileFallingBucket = bucket;
    orig(plat);
    g_mobileFallingBucket = -1;
    OnColorThemeChanged();
}

void ResetThemeEntityCaches() {
    ResetThemeBumperCaches();
    s_bumperOcc.Clear();

    s_platEdgeSubMeshes.clear();
    s_modifiedPlatEdgeCount = 0;

    s_switchSubMeshes.clear();
    s_modifiedSwitchCount = 0;

    s_mpDepthPlan.clear();
    s_mpEntries.clear();
    s_mpOrder.clear();
    s_mpKept.clear();
    s_mpPlanLevel = nullptr;
    s_mpRenderCursor = 0;
}

} // namespace edgemod

void RegisterColorThemePlatformsSwitches() {
    using namespace edgemod;


    // 13. WorldScreen::render MovingPlatform::render (0x47b2aa, 5B)
    static const uint8_t exMovingPlatRender[5] = {0xe8, 0x21, 0x8d, 0x00, 0x00};
    RegRelCall(0x47b2aa, exMovingPlatRender, 5, 5, &Hook_MovingPlatformRender);


    // 18. WorldScreen::render Switch::render (0x47b309, 5B)
    static const uint8_t exSwitchRender[5] = {0xe8, 0x22, 0xa9, 0x00, 0x00};
    RegRelCall(0x47b309, exSwitchRender, 5, 5, &Hook_SwitchRender);

    // 19. WorldScreen::render HoloSwitch::render (0x47b330, 5B)
    static const uint8_t exHoloSwitchRender[5] = {0xe8, 0x1b, 0xae, 0x00, 0x00};
    RegRelCall(0x47b330, exHoloSwitchRender, 5, 5, &Hook_HoloSwitchRender);

    // 20. WorldScreen::render Shrinker::render (0x47b359, 5B)
    static const uint8_t exShrinkerRender[5] = {0xe8, 0xf2, 0xbb, 0x00, 0x00};
    RegRelCall(0x47b359, exShrinkerRender, 5, 5, &Hook_ShrinkerRender);

    // 21. WorldScreen::render FallingPlatform::render (0x47b2da, 5B)
    static const uint8_t exFallingPlatRender[5] = {0xe8, 0x41, 0xb8, 0x00, 0x00};
    RegRelCall(0x47b2da, exFallingPlatRender, 5, 5, &Hook_FallingPlatformRender);

}
